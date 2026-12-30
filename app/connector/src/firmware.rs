//! The radio's firmware from our own page inside Dashboard. The page hands the image over in pieces and a finger starts it; this
//! program checks it, keeps a copy, and writes it on a thread of its own (openpmr_link::update), with the cable to itself. The
//! page's words, in `page` messages:
//!
//!   from it  {"image": {"size", "sha256", "model", "release", "stock", "erase"}}, {"piece": n, "data": base64}, {"write": sha256}
//!   to it    {"image": true}, {"piece": n}, {"update": {"step", "done", "total"}}, {"update": {"end", "why"}}
//!
//! From the radio's erase on it is finished, though Dashboard, the page or the session goes (`run_out` in main.rs). A start of
//! this program that finds a copy carries on with it before anything else has the cable.
use super::*;
use openpmr_link::update::{self, End, Flags, Job, Known, Radio, Step, Taker, Writer, KEEP_ON};
use std::sync::atomic::{AtomicBool, Ordering};

mod known { use super::Known; include!(concat!(env!("OUT_DIR"), "/known.rs")); }

/// A flash is on: a signal doesn't end this program 4 s later (`ends`).
pub static FLASHING: AtomicBool = AtomicBool::new(false);
/// How long it may go on with nobody there: `Times::alone`, and a little for its last step.
pub const ALONE: Duration = Duration::from_secs(620);
const BUSY_AGAIN: Duration = Duration::from_secs(3);
const STEP_AGAIN: Duration = Duration::from_millis(1000);
const NOT_HERE: &str = "The radio's firmware is written only at the computer that has the radio's cable, and not by a program that may only listen.";
const RESTARTS: &str = "The radio restarts for its update.";
const ELSEWHERE: &str = "The radio's firmware is being written, by another start of this program. Leave the radio on, and wait until that is done.";

#[derive(Default)]
pub struct Firm {
    taker: Taker,
    run: Option<Run>,
    /// This start has carried on once, or tried: not again by itself.
    tried: bool,
    /// Why the last one ended without a firmware, for a radio that still waits for one.
    last: String,
}
struct Run {
    flags: Arc<Flags>,
    step: Step,
    busy_at: Option<Instant>,
    told_at: Option<Instant>,
}

impl Con {
    fn firm_folder(&self) -> Option<PathBuf> { self.set.folder.as_ref().filter(|_| self.whole()).map(|f| f.join("firmware")) }
    pub fn flashing(&self) -> bool { self.firm.run.is_some() }
    /// The radio on this cable, if it can take a firmware over it.
    pub fn firm_radio(&self) -> Option<Radio> {
        self.up.as_ref().filter(|_| self.whole()).and_then(|u| Radio::read(&u.ack)).filter(Radio::writes)
    }
    /// For the page: this program can write the radio's firmware now.
    pub fn firm_can(&self) -> bool { self.firm_folder().is_some() && self.firm_radio().is_some() }
    /// The radio's own writer answered, not a firmware: it waits for one.
    pub fn firm_waits(&mut self) {
        let words = if self.firm.last.is_empty() { format!("The radio waits for a firmware. {KEEP_ON} Pick one on the OpenPMR page and write it.") } else { self.firm.last.clone() };
        if self.why != words {
            self.why = words;
            self.say_radio();
            self.page_word();
        }
    }

    /// Before the road is opened: true when an update that didn't finish has the cable, here or in another start of this program.
    pub fn firm_first(&mut self) -> bool {
        let Some(dir) = self.firm_folder() else { return false };
        let Some(held) = update::hold(&dir) else {
            self.down(later(ELSEWHERE));
            return true;
        };
        if self.firm.tried {
            return false;
        }
        self.firm.tried = true;
        let Some((job, image)) = update::kept(&dir) else { return false };
        self.firm_run(dir, held, job, image, false, None);
        true
    }

    /// A word of the page's. False: it is none of these.
    pub fn firm_said(&mut self, o: &Map<String, Value>) -> bool {
        let say = |c: &Con, r: Result<Value, String>| c.tell(json!({"type": "page", "data": r.unwrap_or_else(|why| json!({"update": {"end": "refused", "why": why}}))}));
        let text = |v: &Value, k: &str| v.get(k).and_then(Value::as_str).unwrap_or("").to_string();
        let ready = || if !self.firm_can() || self.flashing() { Err(if self.whole() { "There is no radio now that takes a firmware over its cable." } else { NOT_HERE }.to_string()) } else { Ok(()) };
        if let Some(i) = o.get("image") {
            let n = |k: &str| i.get(k).and_then(Value::as_u64).unwrap_or(u64::MAX);
            let yes = |k: &str| i.get(k) == Some(&Value::Bool(true));
            let job = Job {
                size: usize::try_from(n("size")).unwrap_or(0), sha256: text(i, "sha256"), model: u8::try_from(n("model")).unwrap_or(u8::MAX), release: text(i, "release").chars().take(32).collect(),
                stock: yes("stock"), erase: yes("stock") && yes("erase"), ended: false, radio: None,
            };
            let r = ready().and_then(|_| self.firm.taker.start(job).map_err(String::from));
            say(self, r.map(|_| json!({"image": true})));
        } else if let Some(n) = o.get("piece") {
            let b = o.get("data").and_then(Value::as_str).and_then(page::unbase64).unwrap_or_default();
            let r = ready().and_then(|_| self.firm.taker.piece(n.as_u64().unwrap_or(u64::MAX), &b).map_err(String::from));
            say(self, r.map(|_| json!({"piece": n})));
        } else if let Some(sha) = o.get("write") {
            if let Err(why) = ready().and_then(|_| self.firm_write(sha.as_str().unwrap_or(""))) {
                say(self, Err(why));
            }
        } else {
            return false;
        }
        true
    }

    /// The start: with a finger, at a radio that neither sends nor has something on that could, and with an image that is right.
    fn firm_write(&mut self, sha: &str) -> Result<(), String> {
        const NOTHING: &str = "Nothing was written.";
        let (Some(dir), Some(radio)) = (self.firm_folder(), self.firm_radio()) else { return Err(NOT_HERE.into()) };
        if !self.page.touched_now() {
            return Err(format!("A firmware is written only with a finger on the page. Tap the key again. {NOTHING}"));
        }
        if !radio.updater() { // the radio's writer has no code that sends
            if self.now().map_or(true, |n| n.sending) || self.key.is_some() {
                return Err(format!("The radio is sending. {NOTHING}"));
            }
            if let Some(no) = self.up.as_ref().and_then(|u| u.road.hub.in_way()) {
                return Err(format!("{} {NOTHING}", hub::near(hub::busy(no))));
            }
        }
        let Some((mut job, image)) = self.firm.taker.whole(sha) else { return Err(format!("The firmware didn't get here whole. {NOTHING} Try again.")) };
        update::check(&image, &job, &radio, known::KNOWN)?;
        let Some(held) = update::hold(&dir) else { return Err(ELSEWHERE.into()) };
        let list = serial::list_radios().unwrap_or_default();
        job.radio = list.iter().find(|f| self.set.port.is_empty() || f.path == self.set.port).and_then(|f| f.serial.clone());
        update::keep(&dir, &job, &image)?;
        self.firm.tried = true;
        for p in std::mem::take(&mut self.pend) {
            self.over(&p, RESTARTS);
        }
        let hub = self.up.take().map(|u| u.road.hub);
        self.gen += 1; // whatever that road still says is over
        self.rows.clear();
        self.firm_run(dir, held, job, image, true, hub);
        Ok(())
    }

    fn firm_run(&mut self, dir: PathBuf, held: update::Held, job: Job, image: Vec<u8>, fresh: bool, hub: Option<Arc<Hub>>) {
        let (flags, tx, port, radio) = (Arc::new(Flags::default()), self.tx.clone(), self.set.port.clone(), job.radio.clone());
        self.firm.last.clear();
        self.firm.run = Some(Run { flags: flags.clone(), step: Step::Confirm, busy_at: None, told_at: None });
        FLASHING.store(true, Ordering::Relaxed);
        self.try_at = None;
        self.why = RESTARTS.into();
        self.page_down();
        self.say_radio();
        self.firm_tick();
        std::thread::spawn(move || {
            if let Some(h) = hub {
                h.close();
            }
            let open = || -> Result<Box<dyn update::Port>, String> {
                let path = update::place(&port, radio.as_deref(), &serial::list_radios()?)?;
                let p = road::open_port(&path, 115_200, true, false).map_err(|e| format!("The radio's cable can't be opened: {e}. If the OpenPMR app is using the radio, close it."))?;
                Ok(Box::new(p))
            };
            let steps = tx.clone();
            let end = Writer {
                job, image, fresh, dir: &dir, flags: &flags, known: known::KNOWN, times: Default::default(), open: Box::new(open),
                say: Box::new(move |s| drop(steps.send(Ev::Firm(s)))),
            }.run();
            drop(held);
            let _ = tx.send(Ev::Wrote(end));
        });
    }

    pub fn firm_step(&mut self, s: Step) {
        let Some(r) = &mut self.firm.run else { return };
        let same = std::mem::discriminant(&r.step) == std::mem::discriminant(&s);
        r.step = s;
        if !same {
            (r.busy_at, r.told_at) = (None, None);
        }
    }
    /// What Dashboard and the page hear while it runs.
    pub fn firm_tick(&mut self) {
        let Some(r) = &mut self.firm.run else { return };
        let due = |a: &mut Option<Instant>, every: Duration| {
            let yes = a.map_or(true, |a| a.elapsed() >= every);
            if yes {
                *a = Some(Instant::now());
            }
            yes
        };
        let (busy, told) = (due(&mut r.busy_at, BUSY_AGAIN), due(&mut r.told_at, STEP_AGAIN));
        let (step, done, total) = match &r.step {
            Step::Confirm => ("confirm", 0, 0),
            Step::Erase(a, b) => ("erase", *a, *b),
            Step::Write(a, b) => ("write", *a, *b),
            Step::Check => ("check", 0, 0),
            Step::Restart => ("restart", 0, 0),
            Step::Gone(_) => ("gone", 0, 0),
        };
        // with the cable out, or before the radio began, cutting this program off harms nothing
        let gone = if let Step::Gone(why) = &r.step { Some(format!("The radio waits for the rest of its firmware. {why} {KEEP_ON}")) } else { None };
        let harm = gone.is_none() && r.flags.begun.load(Ordering::Relaxed);
        if busy {
            let mut b = json!({"type": "busy", "on": true, "why": gone.clone().unwrap_or_else(|| "The radio's firmware is being written.".into()), "interrupt": !harm});
            if step == "write" && total > 0 {
                b["part"] = json!(done as f64 / total as f64);
            }
            self.tell(b);
        }
        if told && self.page.spoke() {
            self.tell(json!({"type": "page", "data": {"update": {"step": step, "done": done, "total": total, "why": gone.unwrap_or_default()}}}));
        }
    }
    /// It is over. The radio's road is opened again, but never to a stock firmware, which would read a HELLO as commands.
    pub fn firm_over(&mut self, e: End) {
        self.firm.run = None;
        FLASHING.store(false, Ordering::Relaxed);
        let (kind, why, off) = match e {
            End::Done { release, stock: false } => ("done", format!("The radio runs {}.", if release.is_empty() { "its new firmware" } else { &release }), false),
            End::Done { release, stock: true } => ("done", format!("{} is on the radio, which starts it now. This program can't speak with it. The way back to OpenPMR is the USB stick (see the install guide).", if release.is_empty() { "The stock firmware" } else { &release }), true),
            End::Refused(w) => ("refused", w, false),
            End::Stopped(w) => ("stopped", w, false),
            End::Waiting(w) => ("waiting", w, false),
            End::Unsure(w) => ("unsure", w, true),
        };
        if matches!(kind, "stopped" | "waiting") {
            self.firm.last = why.clone();
        }
        self.tell(json!({"type": "busy", "on": false}));
        if self.page.spoke() {
            self.tell(json!({"type": "page", "data": {"update": {"end": kind, "why": why}}}));
        }
        if off {
            return self.down(never(why)); // its note says why
        }
        self.tell(json!({"type": "note", "text": why}));
        self.open();
    }
    /// Dashboard is gone, or the session ends: before the radio's erase the update ends too, after it goes on to its end.
    pub fn firm_leave(&self) {
        if let Some(r) = &self.firm.run {
            r.flags.leave.store(true, Ordering::Relaxed);
        }
    }
}

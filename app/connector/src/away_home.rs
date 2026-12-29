// openpmr-away-home: the computer at home in the first test from away, without a window, on a pretended radio, or with
// --real on the real one (../../link/src/real.rs). It is
// started by ../tests/away_test.py, which plays that radio, and is in no program that anybody is given: it needs the
// feature `away-test` (../../link/src/far/once.rs).
//
//   openpmr-away-home PORT FOLDER MINUTES [--round] [--search] [--again [--real]] [--hours=N]
//
// It prints the one-time text, and then a line for each thing that happens. It ends after MINUTES, or after N hours (0: not by itself), or when its standard
// input closes, or when the radio goes; a real one also when its TX lock isn't read as on. No address is ever printed.
use openpmr_link::far::many::ASKED;
use openpmr_link::far::once::{Fate, MARK};
use openpmr_link::hub::{frame, t, Decoder, Delivery, Role};
use openpmr_link::real::{self, Real};
use openpmr_link::remote::Remotes;
use openpmr_link::road;
use std::collections::HashMap;
use std::io::{Read, Write};
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::channel;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

fn unix() -> i64 { SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64) }
fn hour(s: i64) -> String { format!("{:02}:{:02}:{:02}", s / 3600 % 24, s / 60 % 60, s % 60) }
fn say(what: &str) {
    let mut o = std::io::stdout().lock();
    let _ = writeln!(o, "{} {what}", hour(unix())).and_then(|_| o.flush());
}

fn main() {
    if let Err(e) = run() {
        say(&format!("FAILED: {e}"));
        std::process::exit(1);
    }
}

fn run() -> Result<(), String> {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let (words, places): (Vec<&String>, Vec<&String>) = args.iter().partition(|a| a.starts_with("--"));
    let has = |w: &str| words.iter().any(|x| *x == w);
    let [port, folder, minutes] = places[..] else { return Err("PORT FOLDER MINUTES [--round] [--search] [--again [--real]] [--hours=N]".into()) };
    let (dir, minutes) = (PathBuf::from(folder), minutes.parse::<f64>().map_err(|_| "MINUTES is a number")?);
    say(&format!("{MARK}. Times are UTC."));
    let r = Remotes::default();
    let hours = words.iter().find_map(|w| w.strip_prefix("--hours=")).map(|h| h.parse::<f64>().map_err(|_| "--hours is a number")).transpose()?;
    let length = real::may(&dir, minutes, hours, has("--real"), has("--again"), if has("--real") { r.status(&dir)?.devices.len() } else { 0 })?;

    let held = if has("--real") { Some(Real::open(port)?) } else { None };
    let pretended = if held.is_none() { Some(road::cable(port, 115_200, true, false)?) } else { None };
    let radio = held.as_ref().map(|h| &h.road).or(pretended.as_ref()).ok_or("no radio")?;
    if held.is_some() {
        say("A REAL RADIO. Its TX lock is on, and is read every 2 s. A device may listen and tune, and nothing else");
    }
    let (tx, tuned) = channel();
    let dec = Mutex::new(Decoder::default());
    let page = radio.hub.attach(Role::Local, Box::new(move |d| {
        let Delivery::Bytes(b) = d else { return true };
        for f in dec.lock().unwrap_or_else(|e| e.into_inner()).feed(&b, Instant::now()) {
            if f.ty == t::STATE && f.payload.len() >= 4 {
                let _ = tx.send(u32::from_le_bytes([f.payload[0], f.payload[1], f.payload[2], f.payload[3]]));
            }
        }
        true
    }));
    radio.hub.from_client(page, &frame(t::HELLO, 1, &[1, 6, 0, 4, 0]));
    let t0 = Instant::now();
    while !radio.hub.session_open() {
        if t0.elapsed() > Duration::from_secs(5) {
            return Err("the radio is silent".into());
        }
        std::thread::sleep(Duration::from_millis(10));
    }
    radio.hub.from_client(page, &frame(t::STATE_GET, 2, &[]));

    ASKED.store(has("--search"), Ordering::Relaxed);
    // on this computer alone: the only way in is the line from away
    r.switch(Arc::new(Mutex::new(Some(radio.hub.clone()))), &dir, ([127, 0, 0, 1], 0).into(), true)?;
    // Begun anew with each run, for the device of the run before too: its folder may be of a build that knew no such time.
    // It never ends before the run does, and the run's end is what holds.
    r.stay(&dir, real::stays(length))?;
    let st = r.status(&dir)?;
    if !st.trouble.is_empty() || st.away != "ready" {
        return Err(format!("the line from away could not start. {}", st.trouble));
    }
    r.go_round(&dir, has("--round"))?;
    say(&format!("options: round a VPN {}, search for the device's port {}", if has("--round") { "ON" } else { "off" }, if has("--search") { "ON" } else { "off" }));
    let end = length.map(|l| Instant::now() + l);
    let over = Arc::new(AtomicBool::new(false));
    {
        let over = over.clone();
        std::thread::spawn(move || {
            let mut b = [0; 64];
            while matches!(std::io::stdin().read(&mut b), Ok(1..)) {}
            over.store(true, Ordering::Relaxed);
        });
    }

    let mut once = None;
    if has("--again") {
        say(&format!("no new text: {} device(s) of the last run may call", st.devices.len()));
    } else {
        let o = r.once()?;
        say(&format!("the text, once, until {} UTC:", hour(o.until())));
        println!("{}", o.text.write());
        once = Some(o);
    }
    say(&match length {
        Some(l) => format!("ends by itself at {} UTC, in {:.1} hours", hour(unix() + l.as_secs() as i64), l.as_secs_f64() / 3600.0),
        None => "doesn't end by itself: it runs until it is stopped".into(),
    });

    let (mut placed, mut calls, mut called, mut fate, mut hz) = (false, 0, None, None, None);
    let mut round = None;
    let mut names: HashMap<String, (bool, Option<Instant>)> = HashMap::new(); // is its line up, since when is it gone
    names.extend(st.devices.iter().map(|d| (d.rec.key_hash.clone(), (false, None))));
    let (mut told, mut looked) = (Instant::now(), Instant::now());
    let mut wrong = None;
    while end.map_or(true, |e| Instant::now() < e) && !over.load(Ordering::Relaxed) {
        std::thread::sleep(Duration::from_millis(100));
        let gone = radio.end.lock().unwrap_or_else(|e| e.into_inner()).as_ref().map(|f| format!("the radio is gone. {}", f.why));
        wrong = gone.or_else(|| held.as_ref().and_then(|h| h.watch().err()));
        if let Some(w) = &wrong {
            say(&format!("OVER: {w}"));
            break;
        }
        if let Some(o) = &once {
            if !placed && o.placed.load(Ordering::SeqCst) {
                placed = true;
                say("ready: the device can find this computer now");
            }
            if !placed && fate.is_none() && told.elapsed() > Duration::from_secs(60) {
                told = Instant::now();
                say("not ready: the public lookup network has not taken this computer's note yet");
            }
            let n = o.calls.load(Ordering::SeqCst);
            if n > calls {
                calls = n;
                let first: &mut Instant = called.get_or_insert_with(Instant::now);
                say(&format!("called with the text (call {n}, {:.0} s after the first)", first.elapsed().as_secs_f32()));
            }
            if r.once_round() != round && r.once_round().is_some() {
                round = r.once_round();
                say(&format!("round the VPN, for the text: {round:?}"));
            }
            let f = o.fate();
            if f != fate {
                fate = f;
                if f == Some(Fate::Expired) {
                    say("the text is dead: its time is over");
                }
            }
        }
        for d in r.status(&dir)?.devices {
            let (key, name) = (&d.rec.key_hash, &d.rec.name);
            let s = names.entry(key.clone()).or_insert_with(|| {
                say(&format!("paired: \"{name}\", {:.1} s after its first call. The text is used up", called.map_or(0.0, |c| c.elapsed().as_secs_f32())));
                (false, None)
            });
            let line = r.line(key).filter(|_| d.here);
            match (s.0, line) {
                (false, Some((rtt, searched, past))) => {
                    let way = match past {
                        Some(p) => format!(", round the VPN: {p:?}"),
                        None => String::new(),
                    };
                    let way = format!("{}{way}", if searched { "straight, its port found by the search" } else { "straight" });
                    let back = s.1.map_or(String::new(), |t| format!(", back after {:.1} s", t.elapsed().as_secs_f32()));
                    say(&format!("line up: \"{name}\", {} ms there and back, {way}{back}", rtt.as_millis()));
                    *s = (true, None);
                }
                (true, None) => {
                    say(&format!("line gone: \"{name}\""));
                    *s = (false, Some(Instant::now()));
                }
                _ => {}
            }
        }
        // the answer to a device's tune goes to that device: this end asks for itself
        if looked.elapsed() >= Duration::from_millis(500) {
            looked = Instant::now();
            radio.hub.from_client(page, &frame(t::STATE_GET, 3, &[]));
        }
        while let Ok(n) = tuned.try_recv() {
            if hz.replace(n).map_or(false, |was| was != n) {
                say(&format!("tuned to {:.6} MHz", f64::from(n) / 1e6));
            }
        }
    }
    say("ending");
    if let Some(o) = &once {
        r.once_over(o);
    }
    r.stop();
    radio.hub.close();
    std::thread::sleep(Duration::from_millis(300));
    say("ended");
    wrong.map_or(Ok(()), Err)
}

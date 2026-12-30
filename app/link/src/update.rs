//! The radio's firmware, written by this program over the cable (docs/serial-update.md; the app's own writer is
//! web/serial-update.js). The radio's writer (firmware/fwwriter) has every flash rule and erases sector 1 first, so from the
//! erase on the image must arrive whole: `run` finishes it on a thread of its own, whoever goes away meanwhile. A note beside
//! the image says what is being written; a later start of the program finds it (`kept`) and carries on where the radio is.
//!
//! The image is checked here too (`check`), not only by whoever hands it over. Offsets count from sector 1 and end with
//! sector 11: no message made here can name sector 0, or 12 to 15.
use crate::hub::{frame, t, Decoder, Frame, CONTROL};
use crate::serial::Found;
use serde::{Deserialize, Serialize};
use std::collections::VecDeque;
use std::fs::{self, File, OpenOptions};
use std::io::{ErrorKind, Read, Write};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};

const UPDATE_STATE: u8 = 0xB9;
const BASE: u32 = 0x0802_0000;
/// Sectors 1 to 9, and 1 to 11 on a radio that says so with bit 31.
const NINE: usize = 0x12_0000;
pub const MOST: usize = 0x16_0000;
const CHUNK: usize = 992;
const WINDOW: usize = 16;
const TRIES: u32 = 5;
pub const UPDATER: &str = "updater";
const CAP_UPDATE: u32 = 28;
const CAP_STORE: u32 = 30;
const CAP_WIDE: u32 = 31;

/// UPDATE_STATE's states (enum fw_state, firmware/fwwriter/fwwriter.h).
mod st {
    pub const IDLE: u8 = 0;
    pub const CONFIRM: u8 = 1;
    pub const REFUSED: u8 = 2;
    pub const ERASING: u8 = 3;
    pub const RECEIVING: u8 = 4;
    pub const CHECKING: u8 = 5;
    pub const VECTORS: u8 = 6;
    pub const DONE: u8 = 7;
    pub const FAILED: u8 = 8;
    pub const WAITING: u8 = 9;
}

pub const KEEP_ON: &str = "Leave the radio on and don't take its battery out: if it goes off now, it may start only from the USB stick.";
const STICK: &str = "use the USB stick (FW-NEW.bin, see the install guide)";
const STOCK_LOST: &str = "The link went before the radio said the stock firmware was written. If the radio now starts the stock firmware, it is done: the radio checks the whole image before it restarts. If it switches off at power-on, write the stock file with the USB stick (FW-NEW.bin, see the install guide).";

/// UPDATE_STATE's reasons, as the person reads them: REASON in web/serial-update.js.
fn reason(r: u8) -> &'static str {
    match r {
        1 => "it is transmitting. Stop transmitting, then try again",
        2 => "a TX request is waiting. Let it go, then try again",
        3 => "its battery is under the low-battery warning level. Charge it, then try again",
        4 => "its battery is too low for an update. Charge it, then try again",
        5 => "this firmware is for another model of radio",
        6 => "the firmware file didn't pass the radio's checks. Use another file",
        7 => "the radio's flash gave an error. Write again; if it happens again, use the USB stick",
        8 => "the firmware didn't arrive whole. Write again, or write your backup",
        10 => "this is a stock firmware file, which the radio takes only through \"Go back to the stock firmware\"",
        _ => "for a reason this program doesn't know",
    }
}

/// The maker's releases, from web/stockimage.js.
pub struct Known {
    pub model: u8,
    pub name: &'static str,
    pub size: usize,
    pub sha256: &'static str,
}

/// What is to be written, and the note about it.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Job {
    pub size: usize,
    /// Of the image, padded to 32 bytes, in hex.
    pub sha256: String,
    pub model: u8,
    /// The release name the new firmware should report; "" when not known.
    #[serde(default)]
    pub release: String,
    #[serde(default)]
    pub stock: bool,
    /// With `stock`: OpenPMR's channels, settings and keys go too.
    #[serde(default)]
    pub erase: bool,
    /// The radio was told that all of it is sent.
    #[serde(default)]
    pub ended: bool,
    /// The radio's USB serial number, so that it is found again among others.
    #[serde(default)]
    pub radio: Option<String>,
}

/// What the radio's HELLO_ACK says.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Radio {
    pub model: u8,
    pub caps: u32,
    pub release: String,
    pub max: usize,
}
impl Radio {
    pub fn read(p: &[u8]) -> Option<Radio> {
        if p.len() < 11 {
            return None;
        }
        let n = p.get(11).copied().unwrap_or(0) as usize;
        Some(Radio {
            model: p[4],
            caps: u32le(p, 6),
            release: p.get(12..12 + n).map(|b| String::from_utf8_lossy(b).into_owned()).unwrap_or_default(),
            max: u16::from_le_bytes([p[2], p[3]]) as usize,
        })
    }
    /// The radio's writer answers, not its firmware.
    pub fn updater(&self) -> bool { self.release == UPDATER }
    pub fn writes(&self) -> bool { self.has(CAP_UPDATE) }
    fn has(&self, bit: u32) -> bool { self.caps >> bit & 1 != 0 }
}

fn u32le(p: &[u8], i: usize) -> u32 { u32::from_le_bytes([p[i], p[i + 1], p[i + 2], p[i + 3]]) }
pub fn sha256(b: &[u8]) -> String { ring::digest::digest(&ring::digest::SHA256, b).as_ref().iter().map(|x| format!("{x:02x}")).collect() }
fn unhex(s: &str) -> Option<[u8; 32]> {
    let mut out = [0u8; 32];
    if s.len() != 64 || !s.is_ascii() {
        return None;
    }
    for (i, o) in out.iter_mut().enumerate() {
        *o = u8::from_str_radix(&s[2 * i..2 * i + 2], 16).ok()?;
    }
    Some(out)
}
/// zlib's CRC-32.
pub fn crc32(b: &[u8]) -> u32 {
    !b.iter().fold(!0u32, |c, x| (0..8).fold(c ^ *x as u32, |c, _| if c & 1 != 0 { c >> 1 ^ 0xEDB8_8320 } else { c >> 1 }))
}

/// Why this image must not go to this radio, or nothing. An image with no model mark is refused, where the app asks.
pub fn check(image: &[u8], job: &Job, radio: &Radio, known: &[Known]) -> Result<(), String> {
    let no = |why: &str| Err(format!("This firmware can't be written: {why}. Nothing was written."));
    if !radio.writes() {
        return Err("The firmware on the radio can't write a new one over the cable. Use the USB stick (see the install guide).".into());
    }
    if image.len() != job.size || sha256(image) != job.sha256 {
        return no("it didn't arrive whole");
    }
    if image.len() < 64 || image.len() % 32 != 0 || image.len() > MOST {
        return no("its size is wrong");
    }
    let (sp, reset) = (u32le(image, 0), u32le(image, 4));
    if !(sp > 0x2400_0000 && sp < 0x2410_0000) || reset & 1 == 0 || !(BASE..BASE + image.len() as u32).contains(&(reset & !1)) {
        return no("the radio couldn't start it");
    }
    let stock = known.iter().find(|k| {
        k.size <= image.len() && image[k.size..].iter().all(|b| *b == 0xFF) && sha256(&image[..k.size]) == k.sha256
    });
    if job.stock {
        return match stock {
            Some(k) if k.model == radio.model && k.model == job.model && k.size.div_ceil(32) * 32 == image.len() => Ok(()),
            _ => no("it isn't a stock release that this program knows for this radio"),
        };
    }
    if let Some(k) = stock {
        return no(&format!("it is {}, the stock firmware, which goes only through \"Go back to the stock firmware\"", k.name));
    }
    let mark = u32le(image, 0x1C); // "OPM" above a set of model ids (firmware/fwwriter/fw_mark.h)
    if mark >> 8 != 0x4D_504F {
        return no("it doesn't say which model of radio it is for. The OpenPMR app can write it");
    }
    if radio.model > 7 || mark >> radio.model & 1 == 0 || job.model != radio.model {
        return no("it is for another model of radio");
    }
    if image.len() > NINE && !radio.has(CAP_WIDE) {
        return no("it is too big for the firmware on the radio to write. Put a release on the radio first that can write bigger ones");
    }
    if image.len() > NINE && !radio.updater() && !radio.has(CAP_STORE) {
        return no("it goes where the radio may still keep its settings and keys. Switch the radio off and on, then try again");
    }
    Ok(())
}

/// An image as it comes, piece after piece. One that is missing or wrong: all of it is dropped.
#[derive(Default)]
pub struct Taker {
    job: Option<Job>,
    got: Vec<u8>,
    next: u64,
}
impl Taker {
    pub fn start(&mut self, job: Job) -> Result<(), &'static str> {
        *self = Taker::default();
        if job.size == 0 || job.size > MOST || job.size % 32 != 0 || unhex(&job.sha256).is_none() {
            return Err("That is no firmware for this radio. Nothing was written.");
        }
        self.job = Some(job);
        Ok(())
    }
    pub fn piece(&mut self, n: u64, b: &[u8]) -> Result<(), &'static str> {
        let size = self.job.as_ref().map_or(0, |j| j.size);
        if n != self.next || b.is_empty() || self.got.len() + b.len() > size {
            *self = Taker::default();
            return Err("The firmware didn't get here whole. Nothing was written. Try again.");
        }
        self.got.extend_from_slice(b);
        self.next += 1;
        Ok(())
    }
    /// The whole of the image named `sha`, once.
    pub fn whole(&mut self, sha: &str) -> Option<(Job, Vec<u8>)> {
        let ok = self.job.as_ref().map_or(false, |j| j.sha256 == sha && j.size == self.got.len()) && sha256(&self.got) == sha;
        let all = std::mem::take(self);
        all.job.filter(|_| ok).map(|j| (j, all.got))
    }
}

// ---- the note
const NOTE: &str = "update.json";
const IMAGE: &str = "update.bin";

fn put(dir: &Path, name: &str, b: &[u8]) -> std::io::Result<()> {
    let new = dir.join(format!("{name}.new"));
    let done = File::create(&new).and_then(|mut f| f.write_all(b).and_then(|_| f.sync_all())).and_then(|_| fs::rename(&new, dir.join(name)));
    if done.is_err() {
        let _ = fs::remove_file(&new);
    }
    done
}
fn put_note(dir: &Path, job: &Job) -> std::io::Result<()> { put(dir, NOTE, &serde_json::to_vec(job)?) }
/// The image, then the note: with either missing nothing is carried on. On an error nothing may start.
pub fn keep(dir: &Path, job: &Job, image: &[u8]) -> Result<(), String> {
    forget(dir);
    fs::create_dir_all(dir).and_then(|_| put(dir, IMAGE, image)).and_then(|_| put_note(dir, job)).map_err(|e| {
        forget(dir);
        format!("This computer couldn't keep a copy of the firmware ({e}), and without one an update that is cut off can't carry on. Nothing was written.")
    })
}
/// The update that didn't finish. A note whose image isn't whole counts as none, and goes.
pub fn kept(dir: &Path) -> Option<(Job, Vec<u8>)> {
    let job: Job = serde_json::from_slice(&fs::read(dir.join(NOTE)).ok()?).ok().unwrap_or(Job {
        size: 0, sha256: String::new(), model: 0, release: String::new(), stock: false, erase: false, ended: false, radio: None,
    });
    let image = fs::read(dir.join(IMAGE)).unwrap_or_default();
    if job.size == 0 || image.len() != job.size || job.size > MOST || sha256(&image) != job.sha256 {
        forget(dir);
        return None;
    }
    Some((job, image))
}
pub fn forget(dir: &Path) {
    for f in [NOTE, IMAGE] {
        let _ = fs::remove_file(dir.join(f));
    }
}

/// Held by the one program that writes; the system lets it go when that program ends, however it ends.
pub struct Held(#[allow(dead_code)] File);
/// None: another program of ours is writing.
pub fn hold(dir: &Path) -> Option<Held> {
    let _ = fs::create_dir_all(dir);
    let mut o = OpenOptions::new();
    o.create(true).truncate(false).write(true);
    #[cfg(windows)]
    std::os::windows::fs::OpenOptionsExt::share_mode(&mut o, 0);
    let f = o.open(dir.join("update.lock")).ok()?;
    #[cfg(target_os = "linux")]
    if unsafe { libc::flock(std::os::fd::AsRawFd::as_raw_fd(&f), libc::LOCK_EX | libc::LOCK_NB) } != 0 {
        return None;
    }
    Some(Held(f))
}

// ---- the port
pub trait Port: Read + Write + Send {}
impl<T: Read + Write + Send> Port for T {}

/// The radio among `list`: by its serial number when that is known, for its restart may give the port another name. `path`: the
/// port named in the settings, if one is.
pub fn place(path: &str, serial: Option<&str>, list: &[Found]) -> Result<String, String> {
    const NONE: &str = "The radio's cable is out, or the radio is off. Plug the cable in and leave the radio on.";
    if let Some(s) = serial {
        if let Some(f) = list.iter().find(|f| f.serial.as_deref() == Some(s)) {
            return Ok(f.path.clone());
        }
    }
    let other = |f: &&Found| serial.is_some() && f.serial.is_some();
    if !path.is_empty() {
        return match list.iter().find(|f| f.path == path) {
            Some(f) if other(&f) => Err(NONE.into()),
            _ if Path::new(path).exists() => Ok(path.into()),
            _ => Err(NONE.into()),
        };
    }
    match list {
        [f] if !other(&f) => Ok(f.path.clone()),
        [_, _, ..] if serial.is_none() => Err("More than one radio is connected. Leave only the one with the update.".into()),
        _ => Err(NONE.into()),
    }
}

/// What `run` is told, and what it tells.
#[derive(Default)]
pub struct Flags {
    /// The radio has erased, or is about to: from here on the update is finished.
    pub begun: AtomicBool,
    /// Whoever asked for it is gone.
    pub leave: AtomicBool,
}
#[derive(Clone, Debug, PartialEq)]
pub enum Step {
    /// The radio shows its notice, or the stock firmware's question.
    Confirm,
    Erase(usize, usize),
    Write(usize, usize),
    Check,
    Restart,
    /// The radio can't be reached; why.
    Gone(String),
}
#[derive(Clone, Debug, PartialEq)]
pub enum End {
    Done { release: String, stock: bool },
    /// Nothing on the radio changed.
    Refused(String),
    /// It ended, and what to do. The radio may need a new firmware.
    Stopped(String),
    /// The note stays: the next start carries on.
    Waiting(String),
    /// The stock firmware may run now, unseen: nothing may go out to the radio.
    Unsure(String),
}

/// Times, shorter in the tests.
#[derive(Clone)]
pub struct Times {
    pub answer: Duration,
    pub ack: Duration,
    pub confirm: Duration,
    /// How long the radio may take to come back with its new firmware.
    pub back: Duration,
    /// With nobody there any more: at the longest, and with the radio gone.
    pub alone: Duration,
    pub alone_gone: Duration,
    /// How long the radio may be out of reach before that is said: it is for a moment at each restart.
    pub quiet: Duration,
}
impl Default for Times {
    fn default() -> Times {
        let s = Duration::from_secs;
        Times { answer: s(4), ack: s(3), confirm: s(45), back: s(120), alone: s(600), alone_gone: s(60), quiet: s(5) }
    }
}

struct State {
    state: u8,
    reason: u8,
    next: usize,
    size: usize,
    sha: Vec<u8>,
    erased: usize,
    to_erase: usize,
}
fn state(p: &[u8]) -> Option<State> {
    (p.len() == 46).then(|| State {
        state: p[0], reason: p[1], next: u32le(p, 2) as usize, size: u32le(p, 6) as usize, sha: p[10..42].to_vec(), erased: p[42] as usize, to_erase: p[43] as usize,
    })
}

struct Line {
    port: Box<dyn Port>,
    dec: Decoder,
    came: VecDeque<Frame>,
    seq: u8,
    pinged: Instant,
}
/// The port went.
struct Lost;
impl Line {
    /// The number it went out with, which its answer has too.
    fn send(&mut self, ty: u8, p: &[u8]) -> Result<u8, Lost> {
        self.seq = self.seq.wrapping_add(1);
        let (n, b) = (self.seq, frame(ty, self.seq, p));
        let (mut at, end) = (0, Instant::now() + Duration::from_secs(5));
        while at < b.len() {
            match self.port.write(&b[at..]) {
                Ok(0) => return Err(Lost),
                Ok(n) => at += n,
                Err(e) if matches!(e.kind(), ErrorKind::TimedOut | ErrorKind::Interrupted | ErrorKind::WouldBlock) && Instant::now() < end => {
                    std::thread::sleep(Duration::from_millis(2));
                }
                Err(_) => return Err(Lost),
            }
        }
        Ok(n)
    }
    /// The next frame, or None after `most`. The session needs a sign of life every 5 s.
    fn next(&mut self, most: Duration) -> Result<Option<Frame>, Lost> {
        let end = Instant::now() + most;
        let mut buf = [0u8; 4096];
        loop {
            if self.pinged.elapsed() > Duration::from_secs(2) {
                self.pinged = Instant::now();
                self.send(t::PING, &[0; 4])?;
            }
            if let Some(f) = self.came.pop_front() {
                return Ok(Some(f));
            }
            if Instant::now() >= end {
                return Ok(None);
            }
            match self.port.read(&mut buf) {
                Ok(0) => return Err(Lost),
                Ok(n) => self.came.extend(self.dec.feed(&buf[..n], Instant::now())),
                Err(e) if matches!(e.kind(), ErrorKind::TimedOut | ErrorKind::Interrupted | ErrorKind::WouldBlock) => {}
                Err(_) => return Err(Lost),
            }
        }
    }
    /// The first frame of a type in `want` within `most`.
    fn wait(&mut self, want: &[u8], most: Duration) -> Result<Option<Frame>, Lost> {
        let end = Instant::now() + most;
        loop {
            match self.next(end.saturating_duration_since(Instant::now()))? {
                Some(f) if want.contains(&f.ty) => return Ok(Some(f)),
                Some(_) => {}
                None => return Ok(None),
            }
        }
    }
    /// The answer to the message with the number `n`: the radio's writer says its state unasked too, at a HELLO for one, and
    /// that is how it was before.
    fn answer(&mut self, n: u8, want: &[u8], most: Duration) -> Result<Option<Frame>, Lost> {
        let end = Instant::now() + most;
        while let Some(f) = self.wait(want, end.saturating_duration_since(Instant::now()))? {
            if f.seq == n {
                return Ok(Some(f));
            }
        }
        Ok(None)
    }
}

pub struct Writer<'a> {
    pub job: Job,
    pub image: Vec<u8>,
    /// A finger started it now. False: it carries on with a kept one, and never begins at a radio whose firmware runs.
    pub fresh: bool,
    pub dir: &'a Path,
    pub flags: &'a Flags,
    pub known: &'a [Known],
    pub times: Times,
    pub open: Box<dyn FnMut() -> Result<Box<dyn Port>, String> + 'a>,
    pub say: Box<dyn FnMut(Step) + 'a>,
}

enum Next {
    /// The link went, or must be opened again after the radio's restart.
    Again,
    Over(End),
}

impl Writer<'_> {
    pub fn run(mut self) -> End {
        let end = self.go();
        if matches!(end, End::Done { .. } | End::Refused(_) | End::Unsure(_)) {
            forget(self.dir);
        }
        end
    }
    fn begun(&self) -> bool { self.flags.begun.load(Ordering::Relaxed) }
    fn left(&self) -> bool { self.flags.leave.load(Ordering::Relaxed) }
    fn wait_words(&self) -> End { End::Waiting(format!("The radio waits for the rest of its firmware. {KEEP_ON} Connect its cable: the update carries on by itself.")) }

    fn go(&mut self) -> End {
        let start = Instant::now();
        let (mut left, mut gone, mut back) = (None::<Instant>, None::<Instant>, None::<Instant>);
        let mut begins = 0;
        if !self.fresh {
            self.flags.begun.store(true, Ordering::Relaxed);
        }
        loop {
            if self.left() {
                if !self.begun() {
                    return End::Refused("The update ended before it began. Nothing was changed.".into());
                }
                let l = *left.get_or_insert_with(Instant::now);
                if l.elapsed() > self.times.alone || gone.map_or(false, |g| g.max(l).elapsed() > self.times.alone_gone) {
                    return self.wait_words();
                }
            }
            if self.job.stock && self.job.ended {
                return End::Unsure(STOCK_LOST.into()); // the stock firmware may run now: nothing goes out to it
            }
            if self.job.ended && back.get_or_insert_with(Instant::now).elapsed() > self.times.back {
                return End::Waiting("The radio hasn't come back after the update. Turn it off and on, and connect its cable again.".into());
            }
            let (mut l, radio) = match self.greet() {
                Ok(x) => x,
                Err(why) => {
                    if !self.begun() && start.elapsed() > self.times.answer * 2 {
                        return End::Refused(format!("{why} Nothing was written."));
                    }
                    let out = gone.get_or_insert_with(Instant::now).elapsed();
                    if self.job.ended {
                        (self.say)(Step::Restart);
                    } else if !self.fresh || out >= self.times.quiet {
                        (self.say)(Step::Gone(why));
                    }
                    std::thread::sleep(Duration::from_millis(300));
                    continue;
                }
            };
            gone = None;
            match self.drive(&mut l, &radio, &mut begins) {
                Ok(Next::Over(e)) => return e,
                Ok(Next::Again) | Err(Lost) => {
                    // the radio took the update, and its firmware lets go of the cable as it hands over to its writer
                    self.flags.begun.fetch_or(begins > 0, Ordering::Relaxed);
                    // no start went out: the same end as a radio out of reach (above), and not again and again
                    if !self.begun() && !radio.updater() && start.elapsed() > self.times.answer * 2 {
                        return End::Refused("The link to the radio broke before the update began. Nothing was written.".into());
                    }
                    std::thread::sleep(self.times.answer.min(Duration::from_millis(500)));
                }
            }
        }
    }

    /// The port opened and the radio's HELLO_ACK.
    fn greet(&mut self) -> Result<(Line, Radio), String> {
        const SILENT: &str = "The radio does not answer.";
        let port = (self.open)()?;
        let mut l = Line { port, dec: Decoder::default(), came: VecDeque::new(), seq: 0, pinged: Instant::now() };
        let name = b"Dashboard connector";
        let mut p = vec![1, 6, 0, 4, name.len() as u8];
        p.extend_from_slice(name);
        l.send(t::HELLO, &p).map_err(|_| SILENT)?;
        let ack = l.wait(&[t::HELLO_ACK], self.times.answer).map_err(|_| SILENT)?.ok_or(SILENT)?;
        let radio = Radio::read(&ack.payload).ok_or(SILENT)?;
        Ok((l, radio))
    }

    fn ours(&self, s: &State) -> bool { s.size == self.job.size && Some(&s.sha[..]) == unhex(&self.job.sha256).as_ref().map(|h| &h[..]) }

    /// One link, until it goes or the update is over.
    fn drive(&mut self, l: &mut Line, radio: &Radio, begins: &mut u32) -> Result<Next, Lost> {
        let over = |e| Ok(Next::Over(e));
        if !radio.updater() && (self.job.ended || self.begun()) {
            return self.verify(l, radio);
        }
        let mut now = if radio.updater() {
            l.send(t::UPDATE_GET, &[])?;
            match l.wait(&[UPDATE_STATE], self.times.answer)?.and_then(|f| state(&f.payload)) {
                Some(s) if self.ours(&s) && !matches!(s.state, st::IDLE | st::REFUSED | st::FAILED) => s,
                Some(_) => match self.begin(l, radio, begins)? {
                    Ok(s) => s,
                    Err(e) => return over(e),
                },
                None => return Ok(Next::Again),
            }
        } else {
            l.send(t::CONTROL, &[1])?;
            match l.wait(&[t::ACCESS], self.times.answer)? {
                Some(f) if f.payload.first() == Some(&CONTROL) => {}
                _ => return over(End::Refused("The radio did not give this program control. Nothing was written.".into())),
            }
            match self.begin(l, radio, begins)? {
                Ok(s) => s,
                Err(e) => return over(e),
            }
        };
        let confirm = Instant::now() + self.times.confirm * if self.job.stock { 2 } else { 1 };
        let mut told = None::<Instant>; // UPDATE_END went out on this link
        loop {
            if matches!(now.state, st::ERASING..=st::DONE | st::WAITING) {
                self.flags.begun.store(true, Ordering::Relaxed);
            }
            match now.state {
                st::CONFIRM if self.left() && !self.begun() => {
                    let _ = l.send(t::BYE, &[]); // its notice goes away with the link
                    return over(End::Refused("The update ended before it began. Nothing was changed.".into()));
                }
                st::CONFIRM if Instant::now() > confirm => return over(End::Refused("The radio didn't start the update, so nothing changed.".into())),
                st::CONFIRM => (self.say)(Step::Confirm),
                st::IDLE if self.job.ended => {}
                st::IDLE => return over(End::Refused("The update was cancelled on the radio. Nothing changed.".into())),
                st::REFUSED => return over(self.refused(&now, radio)),
                st::ERASING => (self.say)(Step::Erase(now.erased, now.to_erase)),
                st::RECEIVING | st::WAITING => {
                    if !self.ours(&now) {
                        return Ok(Next::Again);
                    }
                    // still waiting 3 s after UPDATE_END: that was lost on its way
                    if now.next < self.job.size || told.map_or(true, |a| a.elapsed() > Duration::from_secs(3)) {
                        if now.next < self.job.size {
                            self.set_ended(false);
                            if let Some(e) = self.send(l, radio, now.next)? {
                                return over(e);
                            }
                        }
                        self.set_ended(true); // before it is said: from here on the stock firmware may start
                        l.send(t::UPDATE_END, &[])?;
                        told = Some(Instant::now());
                    }
                    (self.say)(Step::Check);
                }
                st::CHECKING | st::VECTORS => (self.say)(Step::Check),
                st::DONE if self.ours(&now) => {
                    self.set_ended(true);
                    if self.job.stock {
                        return over(End::Done { release: self.job.release.clone(), stock: true });
                    }
                    (self.say)(Step::Restart);
                    std::thread::sleep(self.times.answer.min(Duration::from_millis(1500)));
                    return Ok(Next::Again);
                }
                st::FAILED => {
                    self.set_ended(false);
                    let words = format!("The update stopped: {}. {KEEP_ON} Disconnect the radio in Dashboard and connect it again to write it once more; if it stops again, {STICK}.", reason(now.reason));
                    return over(End::Stopped(words));
                }
                _ => return Ok(Next::Again),
            }
            now = match l.wait(&[UPDATE_STATE], Duration::from_millis(500))? {
                Some(f) => state(&f.payload).unwrap_or(now),
                None => {
                    l.send(t::UPDATE_GET, &[])?;
                    match l.wait(&[UPDATE_STATE], self.times.answer)?.and_then(|f| state(&f.payload)) {
                        Some(s) => s,
                        None => return Ok(Next::Again), // silent: opened anew
                    }
                }
            };
        }
    }

    fn set_ended(&mut self, on: bool) {
        if self.job.ended != on {
            self.job.ended = on;
            let _ = put_note(self.dir, &self.job);
        }
    }

    /// UPDATE_BEGIN, twice at the most for each start of this: with one that fails again and again the flash would only wear.
    fn begin(&mut self, l: &mut Line, radio: &Radio, begins: &mut u32) -> Result<Result<State, End>, Lost> {
        if *begins >= 2 {
            return Ok(Err(End::Stopped(format!("The radio began the update again and again. {KEEP_ON} If it happens again, {STICK}."))));
        }
        if let Err(why) = check(&self.image, &self.job, radio, self.known) {
            return Ok(Err(if radio.updater() { End::Stopped(why) } else { End::Refused(why) }));
        }
        if !radio.updater() { // the radio's own word, now: what it pushed before may be old, or was lost on its way
            let n = l.send(t::STATE_GET, &[])?;
            match l.answer(n, &[t::STATE, t::ERROR], self.times.answer)? {
                Some(f) if f.ty == t::STATE && f.payload.get(9).map_or(false, |b| b & 1 == 0) => {}
                Some(f) if f.ty == t::STATE => return Ok(Err(End::Refused("The radio is sending. Nothing was written.".into()))),
                _ => return Ok(Err(End::Refused("The radio didn't say whether it is sending. Nothing was written.".into()))),
            }
        }
        let mut p = (self.job.size as u32).to_le_bytes().to_vec();
        p.extend_from_slice(&unhex(&self.job.sha256).unwrap_or_default());
        p.extend_from_slice(&[self.job.model, 0xFF]);
        p.extend_from_slice(&(chunk(radio) as u16).to_le_bytes());
        p.extend_from_slice(&self.image[..32]);
        if self.job.stock {
            p.push(1 | (self.job.erase as u8) << 1);
        }
        *begins += 1; // from here on it may have begun, whatever becomes of the link
        let n = l.send(t::UPDATE_BEGIN, &p)?;
        let f = l.answer(n, &[UPDATE_STATE, t::ERROR], self.times.answer)?.ok_or(Lost)?;
        if f.ty == t::ERROR {
            let code = f.payload.first().copied().unwrap_or(0);
            return Ok(Err(End::Refused(format!("The radio didn't take the update (error {code}). Nothing was written."))));
        }
        state(&f.payload).map(Ok).ok_or(Lost)
    }

    fn refused(&self, s: &State, radio: &Radio) -> End {
        if !radio.updater() {
            return End::Refused(format!("The radio said no: {}. Nothing changed.", reason(s.reason)));
        }
        if s.reason == 4 {
            return End::Waiting(format!("The radio said no: its battery is too low to write again. {KEEP_ON} Connect 12 V power to its DC input (not the charger jack), then disconnect the radio in Dashboard and connect it again."));
        }
        End::Stopped(format!("The radio said no: {}. {KEEP_ON} Pick another firmware, or {STICK}.", reason(s.reason)))
    }

    /// The chunks from `from` on, a window of them unanswered. One that is refused is sent again from where the radio is.
    fn send(&mut self, l: &mut Line, radio: &Radio, from: usize) -> Result<Option<End>, Lost> {
        let (size, step) = (self.image.len(), chunk(radio));
        let (mut next, mut sent, mut tries, mut worst) = (from, from, 0, from);
        let mut flying: VecDeque<bool> = VecDeque::new(); // stale: sent before the one that was refused
        while next < size {
            while sent < size && flying.len() < WINDOW {
                let data = &self.image[sent..(sent + step).min(size)];
                let mut p = (sent as u32).to_le_bytes().to_vec();
                p.extend_from_slice(&crc32(data).to_le_bytes());
                p.extend_from_slice(data);
                l.send(t::UPDATE_CHUNK, &p)?;
                flying.push_back(false);
                sent += data.len();
            }
            let again = match l.wait(&[t::UPDATE_ACK], self.times.ack)? {
                None => {
                    flying.clear();
                    next
                }
                Some(f) if f.payload.len() == 5 => {
                    let (at, stale) = (u32le(&f.payload, 0) as usize, flying.pop_front().unwrap_or(true));
                    if f.payload[4] == 0 {
                        next = next.max(at.min(size));
                        sent = sent.max(next);
                        (self.say)(Step::Write(next, size));
                        continue;
                    }
                    if stale {
                        continue;
                    }
                    at.min(size)
                }
                Some(_) => continue,
            };
            tries = if again > worst { 1 } else { tries + 1 };
            worst = worst.max(again);
            if tries >= TRIES {
                return Ok(Some(End::Waiting(format!("The radio couldn't take the firmware at {}% after {tries} tries: the link is too noisy. {KEEP_ON} Try another USB cable or port, then disconnect the radio in Dashboard and connect it again.", 100 * again / size))));
            }
            flying.iter_mut().for_each(|s| *s = true);
            (next, sent) = (again, again);
        }
        Ok(None)
    }

    /// The radio runs a firmware: is it the one that was sent?
    fn verify(&mut self, l: &mut Line, radio: &Radio) -> Result<Next, Lost> {
        (self.say)(Step::Check);
        let n = l.send(t::UPDATE_GET, &(self.job.size as u32).to_le_bytes())?;
        let done = Next::Over(End::Done { release: radio.release.clone(), stock: false });
        let f = l.answer(n, &[UPDATE_STATE, t::ERROR], self.times.answer.max(Duration::from_secs(10)))?;
        match f {
            Some(f) if f.ty == UPDATE_STATE => {
                if state(&f.payload).map_or(false, |s| self.ours(&s)) && !self.job.stock {
                    return Ok(done);
                }
                let runs = if radio.release.is_empty() { "a firmware".to_string() } else { radio.release.clone() };
                Ok(Next::Over(if self.job.ended {
                    forget(self.dir);
                    End::Stopped(format!("The radio restarted, but its flash doesn't match the firmware that was sent. It runs {runs}. Write again, or write your backup."))
                } else {
                    End::Refused(format!("The radio runs {runs}, so the update that didn't finish was dropped."))
                }))
            }
            // a firmware without UPDATE_GET: the radio's writer checked it twice
            Some(f) if f.payload.first() == Some(&1) && self.job.ended => Ok(done),
            _ => Ok(Next::Again),
        }
    }
}

/// Data bytes a chunk: what fits in the radio's longest payload, in whole flash words.
fn chunk(radio: &Radio) -> usize { ((radio.max.max(64) - 8) & !31).clamp(32, CHUNK) }

#[cfg(test)]
#[path = "update_tests.rs"]
mod tests;

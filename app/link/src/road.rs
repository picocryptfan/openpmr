//! The two roads to a radio, each with a hub at this end: the cable on this computer, and a line to the app on the
//! computer at home that has the radio (remote.rs is its other end). The app's page and the connector for Dashboard
//! (connector.rs) are clients of the hub on either, so they don't care which it is. The hub's PING every 2 s keeps a
//! line alive, and its answer shows that the other end is there. What a device may do is decided at home, never here.
use crate::hub::{guests, t, Hub, Level, HEADER, PING_EVERY, STREAM_AUDIO};
use crate::far;
use crate::near;
use crate::remote::{Answer, hex, lan, sha256, write_private, Own, Remote, IDLE, NO_AWAY, PORT};
use crate::sound::{Player, MARK};
use serde::{Deserialize, Serialize};
use std::io::{ErrorKind, Read, Write};
use std::net::{SocketAddr, TcpStream, ToSocketAddrs};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{channel, Receiver, TryRecvError};
use std::sync::{Arc, Mutex, MutexGuard};
use std::time::{Duration, Instant};

const HOMES: &str = "remote-homes.json";
/// How long a computer may take to answer at one address.
pub(crate) const KNOCK: Duration = Duration::from_secs(4);

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

/// Why a road is closed, in words for the person, and whether trying again by itself makes sense.
#[derive(Clone, Debug, PartialEq, Eq, Serialize)]
pub struct Fault {
    pub why: String,
    pub again: bool,
}
pub fn later(why: impl Into<String>) -> Fault { Fault { why: why.into(), again: true } }
pub fn never(why: impl Into<String>) -> Fault { Fault { why: why.into(), again: false } }

/// A hub on an open road. `end` says why the road closed, and is set before the hub's clients hear of it.
pub struct Road {
    pub hub: Arc<Hub>,
    pub end: Arc<Mutex<Option<Fault>>>,
    /// What plays the radio's sound from the line; none on a cable, where the radio's frames come by themselves.
    #[allow(dead_code)] // the connector's
    pub sound: Option<Arc<Player>>,
    /// It is the direct line from away (reach.rs).
    #[allow(dead_code)] // the connector's
    pub away: bool,
    /// The line's own thread is through, its last frames and its last word with it.
    #[allow(dead_code)] // the connector's
    pub done: Arc<AtomicBool>,
    /// When something last came over the line; none on a cable.
    flow: Option<Arc<Flow>>,
}
impl Road {
    /// Nothing has come from home for `STILL`: the line stands still, though nobody has given it up.
    pub fn still(&self, now: Instant) -> bool { self.flow.as_ref().map_or(false, |f| f.still(now)) }
}

/// A line that carries nothing for `QUIET` is asked for a sign of life, and has a second for the answer.
const QUIET: Duration = Duration::from_secs(1);
pub const STILL: Duration = Duration::from_secs(2);
struct Flow(Mutex<(Instant, Option<Instant>)>);
impl Flow {
    fn new(now: Instant) -> Flow { Flow(Mutex::new((now, None))) }
    fn heard(&self, now: Instant) { *lock(&self.0) = (now, None) }
    fn still(&self, now: Instant) -> bool { now.saturating_duration_since(lock(&self.0).0) >= STILL }
    /// Whether to ask now: once a second while nothing comes.
    fn asks(&self, now: Instant) -> bool {
        let mut g = lock(&self.0);
        let due = now.saturating_duration_since(g.1.unwrap_or(g.0)) >= QUIET;
        if due {
            g.1 = Some(now);
        }
        due
    }
}

fn thread(name: &str, f: impl FnOnce() + Send + 'static) -> Result<(), String> {
    std::thread::Builder::new().name(name.into()).spawn(f).map(|_| ()).map_err(|e| e.to_string())
}

/// The hub's clock: its PING, and the end of a key-up whose repeats stopped.
fn ticks(hub: &Arc<Hub>, stop: &Arc<AtomicBool>) -> Result<(), String> {
    let (h, s) = (hub.clone(), stop.clone());
    thread("hub-tick", move || {
        while !s.load(Ordering::Relaxed) {
            h.tick();
            std::thread::sleep(Duration::from_millis(50));
        }
    })
}

/// The port at `path`, and nobody else's while it is open. RTS then DTR are set before any byte (the RTS rule,
/// docs/protocol.md §6.5). A pseudo-terminal, which is what a simulated radio has on Linux, has neither line.
pub fn open_port(path: &str, baud: u32, dtr: bool, rts: bool) -> Result<Box<dyn serialport::SerialPort>, String> {
    let mut port = serialport::new(path, baud).timeout(Duration::from_millis(100)).open().map_err(|e| format!("{path}: {e}"))?;
    if !std::fs::canonicalize(path).map_or(false, |p| p.starts_with("/dev/pts")) {
        port.write_request_to_send(rts).map_err(|e| format!("{path}: RTS: {e}"))?;
        port.write_data_terminal_ready(dtr).map_err(|e| format!("{path}: DTR: {e}"))?;
    }
    Ok(port)
}

/// The radio on this computer's cable.
pub fn cable(path: &str, baud: u32, dtr: bool, rts: bool) -> Result<Road, String> {
    let port = open_port(path, baud, dtr, rts)?;
    let reader = port.try_clone().map_err(|e| format!("{path}: {e}"))?;
    let port = Arc::new(Mutex::new(port));
    let w = port.clone();
    let hub = Hub::new(
        Box::new(move |b: &[u8]| {
            let mut p = lock(&w);
            p.write_all(b).and_then(|_| p.flush()).is_ok()
        }),
        Arc::new(Instant::now),
        Box::new(guests),
    );
    let stop = Arc::new(AtomicBool::new(false));
    {
        let (stop, port) = (stop.clone(), port.clone());
        hub.set_closer(Box::new(move || {
            stop.store(true, Ordering::Relaxed);
            let mut p = lock(&port);
            let _ = p.write_data_terminal_ready(false);
            let _ = p.write_request_to_send(false);
        }));
    }
    let end = Arc::new(Mutex::new(None));
    read_port(&hub, reader, &stop, &end)?;
    ticks(&hub, &stop)?;
    Ok(Road { hub, end, sound: None, away: false, done: Arc::new(AtomicBool::new(true)), flow: None })
}

fn read_port(hub: &Arc<Hub>, reader: impl Read + Send + 'static, stop: &Arc<AtomicBool>, end: &Arc<Mutex<Option<Fault>>>) -> Result<(), String> {
    let (h, s, e) = (hub.clone(), stop.clone(), end.clone());
    thread("hub-read", move || {
        let over = crate::serial::pump(reader, &s, |b| {
            h.from_radio(&b);
            true
        });
        if let crate::serial::Ending::Lost(why) = over {
            *lock(&e) = Some(later("The radio's cable or its power went away."));
            s.store(true, Ordering::Relaxed);
            h.lost(why);
        }
    })
}

/// "host", "host:port", "192.168.1.20", "[fd00::1]:7171" to what TCP can try. A name is looked up, which may take seconds.
fn places(address: &str) -> Result<Vec<SocketAddr>, Fault> {
    let a = address.trim();
    if a.is_empty() {
        return Err(never("Type the address of the computer at home first."));
    }
    let bare = a.trim_start_matches('[').trim_end_matches(']');
    if let Ok(ip) = bare.parse::<std::net::IpAddr>() {
        return Ok(vec![SocketAddr::new(ip, PORT)]);
    }
    let whole = if a.rsplit_once(':').map_or(false, |(_, p)| p.parse::<u16>().is_ok()) { a.to_string() } else { format!("{a}:{PORT}") };
    match whole.to_socket_addrs() {
        Ok(l) => {
            let l: Vec<SocketAddr> = l.collect();
            if l.is_empty() { Err(later(format!("No computer called {a} was found."))) } else { Ok(l) }
        }
        Err(_) => Err(later(format!("No computer called {a} was found. Is this computer on the same network?"))),
    }
}

/// The home app takes connections from private networks only, so nothing is sent to an address outside them.
fn private(address: &str) -> Result<Vec<SocketAddr>, Fault> {
    let near: Vec<SocketAddr> = places(address)?.into_iter().filter(|a| lan(a.ip())).collect();
    if near.is_empty() {
        return Err(never(OPEN));
    }
    Ok(near)
}
fn silent(e: std::io::Error) -> Fault {
    later(match e.kind() {
        ErrorKind::ConnectionRefused => "The computer at home is there, but its OpenPMR app doesn't let other devices in. Is the app open, and its switch on?",
        ErrorKind::TimedOut => "The computer at home did not answer in time. Is it on, and is this computer on the same network?",
        _ => "The computer at home can't be reached. Is this computer on the same network?",
    })
}
/// TCP to the first place that answers.
fn knock(address: &str) -> Result<TcpStream, Fault> {
    let mut last = later("The computer at home did not answer.");
    for a in private(address)? {
        match TcpStream::connect_timeout(&a, KNOCK) {
            Ok(t) => return Ok(t),
            Err(e) => last = silent(e),
        }
    }
    Err(last)
}
/// The first computer at `address` that shows `pin`: another one that answers there is passed by. The fault is one that
/// another try may mend, if any of them is.
pub(crate) fn at_home(address: &str, pin: &str, own: &Own, dial: &dyn Fn(&SocketAddr) -> std::io::Result<TcpStream>) -> Result<Remote, Fault> {
    first_of(private(address)?, pin, own, dial)
}
pub(crate) fn first_of(l: Vec<SocketAddr>, pin: &str, own: &Own, dial: &dyn Fn(&SocketAddr) -> std::io::Result<TcpStream>) -> Result<Remote, Fault> {
    let mut why: Option<Fault> = None;
    for a in l {
        match dial(&a).map_err(silent).and_then(|t| Remote::over(t, Some(pin), own).map_err(after_knock)) {
            Ok(r) => return Ok(r),
            Err(f) if f.again || why.is_none() => why = Some(f),
            Err(_) => {}
        }
    }
    Err(why.unwrap_or_else(|| later("The computer at home did not answer.")))
}

/// An error in TLS or after it, in words.
pub(crate) fn after_knock(e: String) -> Fault {
    if e.contains("pin mismatch") {
        never(ANOTHER)
    } else if e.contains("fatal alert") {
        never(if e.starts_with(crate::remote::SHOWN) { UNKNOWN } else { STRANGER })
    } else {
        later("The line broke while connecting.")
    }
}
const ANOTHER: &str = "Another computer answers at that address than the one this device was paired with. Pair again if it is yours.";
/// It broke off before it had shown who it is.
const STRANGER: &str = "The computer that answers at that address refuses the connection and doesn't show that it is yours. Is the address right?";
const OPEN: &str = "That address is on the open internet. Use the home network's own, or that of a private network between your devices.";
/// Whether it only says who is at home's address here. On another network that is somebody else, or a name leads elsewhere.
pub(crate) fn elsewhere(f: &Fault) -> bool { [ANOTHER, STRANGER, OPEN].contains(&f.why.as_str()) }
/// Said by the computer with the right pin alone.
pub(crate) const UNKNOWN: &str = "The computer at home doesn't know this device, or has removed it. Pair it at home, with a new code.";

/// The home end's last word (`remote::Answer::why`).
pub fn last_word(why: &str) -> Fault {
    match why {
        "cut" => never("You were cut off at the computer at home. Someone there must let this device back in."),
        "removed" => never(UNKNOWN),
        "off" => never("Sharing the radio was turned off at the computer at home."),
        "closing" => later("The app on the computer at home was closed."),
        "tick" => later("This device may now connect from away as well. The line begins again by itself."),
        "again" => never("This device connected a second time, and the newer connection has the line."),
        "not saved" => never("The computer at home could not save the pairing. Is its disk full?"),
        "no radio" => later("The computer at home has no radio connected."),
        "full" => later("Too many devices use the radio at home already."),
        "wait" => later("The computer at home wants a pause after a wrong code. Try again in a few minutes."),
        "slow" => later("The line is too slow for what was asked, and was dropped."),
        _ => later(BROKE),
    }
}
pub const BROKE: &str = "The line to the other computer broke.";
const STALLED: &str = "The computer at home stopped answering.";

/// Pairs this device by the code on the home computer's screen, on the home network only: the computer's pin, and what this
/// device may do. `dir`: where the secret for the line from away is kept, if the home hands one. The last: that one of the
/// two ends could not keep it, in words; without it the pairing stands, and only the line from away isn't there.
pub fn pair(address: &str, code: &str, me: &str, own: &Own, dir: &Path) -> Result<(String, Level, Option<&'static str>), Fault> {
    let digits: String = code.chars().filter(|c| !c.is_whitespace() && *c != '-').collect();
    if digits.len() != 8 || !digits.bytes().all(|b| b.is_ascii_digit()) {
        return Err(never("The code has 8 digits. The app on the computer at home shows it."));
    }
    let wrong = "The code was not taken. It works once, for five minutes and three tries, and only with both devices on the same home network: show a new one at the computer at home.";
    let tcp = knock(address)?;
    if !near::reached(&tcp) {
        return Err(never(near::APART));
    }
    let mut r = Remote::over(tcp, None, own).map_err(|e| if e.contains("fatal alert") { never(wrong) } else { after_knock(e) })?;
    let mut kept = true;
    let mut keep = |pin: &str, a: &Answer| {
        kept = far::allowed().map_or(true, |ok| far::book::keep(&ok, dir, pin, a.far.clone()).is_ok() || a.far.is_none());
        kept
    };
    match r.pair_and(&digits, me, &mut keep) {
        Ok((pin, a)) => {
            r.close();
            let note = if !kept { Some(NOT_KEPT_HERE) } else { (a.why == NO_AWAY && far::allowed().is_some()).then_some(NOT_KEPT_AT_HOME) };
            Ok((pin, a.level.unwrap_or(Level::Listen), note))
        }
        // The home end closes without a reason after a wrong code, so that nobody can learn from it.
        Err(e) if e == "wait" || e == "not saved" => Err(Fault { again: false, ..last_word(&e) }),
        Err(_) => Err(never(wrong)),
    }
}

pub const NOT_KEPT_HERE: &str = "Paired, for the home network only: this device could not save what it needs to connect from away. Is its disk full? Make room, then pair it again at home.";
pub const NOT_KEPT_AT_HOME: &str = "Paired, for the home network only: the computer at home could not save what this device needs to connect from away. Is its disk full? Make room there, then pair again at home.";

/// A line to the computer at home, which must show `pin`, with a hub at this end.
pub fn line(address: &str, pin: &str, own: &Own) -> Result<Road, Fault> { line_idle(address, pin, own, IDLE) }

pub fn line_idle(address: &str, pin: &str, own: &Own, idle: Duration) -> Result<Road, Fault> {
    let mut r = at_home(address, pin, own, &|a| TcpStream::connect_timeout(a, KNOCK))?;
    let a = r.hello().map_err(after_knock)?;
    if !a.ok {
        return Err(last_word(&a.why));
    }
    carried(r, None, idle)
}

/// The hub on a line past its hello. `away`: the direct line under it, let go after the link inside has said its last word.
pub(crate) fn carried(mut r: Remote, away: Option<far::device::Line>, idle: Duration) -> Result<Road, Fault> {
    let (is_away, done) = (away.is_some(), Arc::new(AtomicBool::new(false)));
    let (tx, rx) = channel::<Vec<u8>>();
    let hub = Hub::new(Box::new(move |b: &[u8]| tx.send(b.to_vec()).is_ok()), Arc::new(Instant::now), Box::new(guests));
    hub.set_far();
    let stop = Arc::new(AtomicBool::new(false));
    let s = stop.clone();
    hub.set_closer(Box::new(move || s.store(true, Ordering::Relaxed)));
    let end = Arc::new(Mutex::new(None));
    let player = Player::start(&hub).map_err(later)?;
    let flow = Arc::new(Flow::new(Instant::now()));
    let (h, s, e, p, d, w) = (hub.clone(), stop.clone(), end.clone(), player.clone(), done.clone(), flow.clone());
    thread("line", move || {
        let why = carry(&mut r, &rx, &h, &p, &s, idle, &w);
        p.close();
        s.store(true, Ordering::Relaxed);
        if let Some(f) = why {
            *lock(&e) = Some(f.clone());
            h.lost(f.why);
        }
        r.close();
        if let Some(l) = away {
            l.over();
        }
        d.store(true, Ordering::Relaxed);
    })
    .map_err(later)?;
    ticks(&hub, &stop).map_err(later)?;
    Ok(Road { hub, end, sound: Some(player), away: is_away, done, flow: Some(flow) })
}

/// Frames both ways until the hub closes (None) or the line does. The hub writes one whole frame a time, and each goes
/// as one message, which is what the home end takes.
fn carry(r: &mut Remote, from_hub: &Receiver<Vec<u8>>, hub: &Hub, player: &Player, stop: &AtomicBool, idle: Duration, flow: &Flow) -> Option<Fault> {
    let mut heard = Instant::now();
    debug_assert!(idle > PING_EVERY);
    loop {
        let over = stop.load(Ordering::Relaxed);
        loop {
            match from_hub.try_recv() {
                Ok(b) => {
                    if r.raw(b).is_err() {
                        return if over { None } else { Some(later(BROKE)) };
                    }
                }
                Err(TryRecvError::Empty | TryRecvError::Disconnected) => break,
            }
        }
        if over {
            return None;
        }
        let next = r.next(Duration::from_millis(20));
        if std::mem::take(&mut r.came) {
            flow.heard(Instant::now());
        } else if flow.asks(Instant::now()) && r.ping().is_err() {
            return Some(later(BROKE));
        }
        match next {
            Ok(Some(b)) => {
                heard = Instant::now();
                if b[0] == MARK {
                    player.put(&b);
                    continue;
                }
                if b[4] == t::SUBSCRIBED && b[HEADER..].starts_with(&[STREAM_AUDIO, 0]) {
                    player.stop(); // before the hub's clients hear that the sound is off
                }
                hub.from_radio(&b);
            }
            Ok(None) => {}
            Err(()) => return Some(last_word(&r.why)),
        }
        if heard.elapsed() >= idle {
            return Some(later(STALLED));
        }
    }
}

/// A computer at home that this device is paired with.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct Home {
    pub name: String,
    pub address: String,
    /// SHA-256 of its certificate, hex.
    pub pin: String,
    /// SHA-256 of the code that paired it, so that a settings page that still holds it doesn't pair again.
    #[serde(default)]
    pub code: String,
}
#[allow(dead_code)] // the connector's
pub fn code_mark(code: &str) -> String { hex(&sha256(code.trim().as_bytes())) }

/// The homes this device knows. A file that can't be read is an error, not an empty list.
pub fn homes(dir: &Path) -> Result<Vec<Home>, String> {
    match std::fs::read(dir.join(HOMES)) {
        Ok(b) => serde_json::from_slice(&b).map_err(|_| format!("{HOMES} can't be read")),
        Err(e) if e.kind() == ErrorKind::NotFound => Ok(Vec::new()),
        Err(e) => Err(format!("{HOMES}: {e}")),
    }
}
/// Keeps `h`, in place of one of the same name or the same computer.
pub fn keep_home(dir: &Path, h: Home) -> Result<(), String> {
    let mut l = homes(dir)?;
    l.retain(|x| x.name != h.name && x.pin != h.pin);
    l.push(h);
    save_homes(dir, &l)
}
/// Another address for a home this device is paired with, as on a private network between the two. Its pin stays, so only
/// that computer is spoken to there.
pub fn move_home(dir: &Path, name: &str, address: &str) -> Result<(), String> {
    let mut l = homes(dir)?;
    let h = l.iter_mut().find(|h| h.name == name).ok_or("This device isn't paired with a computer of that name: type its code too.")?;
    if address.trim().is_empty() {
        return Err("Type the address of the computer at home first.".into());
    }
    h.address = address.trim().into();
    save_homes(dir, &l)
}
pub fn forget_home(dir: &Path, name: &str) -> Result<(), String> {
    let mut l = homes(dir)?;
    l.retain(|x| x.name != name);
    save_homes(dir, &l)
}
fn save_homes(dir: &Path, l: &[Home]) -> Result<(), String> {
    if far::allowed().is_some() {
        // a home that is forgotten takes its secret with it
        let r = far::book::Book::load(dir, far::book::HOMES).and_then(|mut b| {
            let had = b.pairs().len();
            b.only(|k| l.iter().any(|h| h.pin == k)).map(|_| b.pairs().len() < had)
        });
        if r.map_err(|e| e.to_string())? {
            far::tries::clear(dir); // it says when that home was called
        }
    }
    serde_json::to_vec_pretty(l).map_err(|e| e.to_string()).and_then(|b| write_private(&dir.join(HOMES), &b).map_err(|e| format!("{HOMES}: {e}")))
}

/// This computer's name, for the list at home.
pub fn my_name() -> String {
    let n = std::env::var("COMPUTERNAME").ok().or_else(|| std::fs::read_to_string("/etc/hostname").ok()).unwrap_or_default();
    let n = n.trim();
    if n.is_empty() { "another computer".into() } else { n.into() }
}

#[cfg(test)]
#[path = "road_tests.rs"]
mod tests;

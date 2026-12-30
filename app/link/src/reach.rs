//! The device's way to a radio at home: the addresses at home first, and 1.5 s later the direct line from away as well
//! (far/), if this device was handed a secret for it. The first computer that shows the pin gets this device's hello; the
//! other way ends there, before it has said one, since a second hello from one device ends the first line at home.
//!
//! While `far::FAR` is false this is `road::line` and nothing else: no file of the other road is looked for.
use crate::far::{self, book, device, device::No, record::Say, Allowed};
use crate::remote::{Answer, Own, Remote, IDLE};
use crate::road::{self, last_word, later, never, Fault, Home, Road};
use std::io;
use std::net::{SocketAddr, TcpStream};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{channel, Receiver, Sender};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

/// How long the addresses at home are tried alone.
pub const AHEAD: Duration = Duration::from_millis(1500);
const LOOK: Duration = Duration::from_millis(20);
/// While it is looked for from away, the addresses at home are tried again so long after each miss: its app may only have
/// been started again.
const ANEW: Duration = Duration::from_secs(3);

/// Set by whoever ends the attempt: the person, or the program as it closes. Nothing of it goes on after that.
pub type Stop = Arc<AtomicBool>;

/// What is done just now, and how long it lasts at the most.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Step {
    Home(Duration),
    Away(Duration),
}

pub const LOOKING: &str = "Not found on this network yet. Looking for the computer at home from away, which takes about a minute at the most.";
const STOPPED: &str = "Stopped.";
const UNREAD: &str = "This device can't read the file it needs to connect from away.";
/// Home off, sharing off and the tick off look the same from here.
pub const NOWHERE: &str = "The computer at home was not found, on this network or from away. From here nobody can tell why. It may be off or asleep, its app closed, sharing switched off, or \"May connect from away\" not ticked for this device. Some networks also let no such line through. And the date and time must be about right on both.";
pub const NO_LOOKUP: &str = "The computer at home was not found on this network, and the public lookup network that finds it from away did not answer. Is this device on the internet? Some networks block it.";
const NOT_KEPT: &str = "This device can't write the file it needs to connect from away. Is its disk full?";
pub const TURNED_OFF: &str = "Connecting from away was turned off at the computer at home: sharing the radio, or \"May connect from away\" for this device, or the time it was set for is over. Someone there can turn it on again.";

/// Why there is no line from away, in words.
fn missed(no: No) -> Fault {
    match no {
        No::Pair => later(NOT_KEPT),
        No::Lookup => later(NO_LOOKUP),
        No::Said(Say::Cut) => last_word("cut"),
        No::Said(Say::Removed) => last_word("removed"),
        No::Said(_) => never(TURNED_OFF),
        No::Line => later(NOWHERE),
        No::Stopped => never(STOPPED),
    }
}

/// The right to look for this home from away, and whether the person there has set this device's tick, as home last said. None:
/// the road is switched off, or this home handed no secret.
fn way(dir: &Path, pin: &str) -> io::Result<Option<(Allowed, bool)>> {
    let Some(ok) = far::allowed() else { return Ok(None) };
    Ok(book::Book::load(dir, book::HOMES)?.get(pin).map(|p| (ok, p.away)))
}
/// Whether this device looks for that home from away too.
pub fn has(dir: &Path, pin: &str) -> bool { matches!(way(dir, pin), Ok(Some((_, true)))) }

/// One of the two ways, and its end from outside: its sockets close, and it opens no more.
#[derive(Default)]
struct Halt {
    gone: AtomicBool,
    socks: Mutex<Vec<TcpStream>>,
}
impl Halt {
    fn is(&self) -> bool { self.gone.load(Ordering::SeqCst) }
    fn end(&self) {
        let l = self.socks.lock().unwrap_or_else(|e| e.into_inner());
        self.gone.store(true, Ordering::SeqCst);
        l.iter().for_each(|t| drop(t.shutdown(std::net::Shutdown::Both)));
    }
    /// From now on `end` closes this one too.
    fn hold(&self, t: TcpStream) -> io::Result<TcpStream> {
        let mut l = self.socks.lock().unwrap_or_else(|e| e.into_inner());
        if self.is() {
            return Err(io::ErrorKind::Interrupted.into());
        }
        l.push(t.try_clone()?);
        Ok(t)
    }
}

/// TCP to one address at home, given up at once when the attempt ends; the system's own call can't be.
fn dial(a: &SocketAddr, halt: &Halt) -> io::Result<TcpStream> {
    let rt = tokio::runtime::Builder::new_current_thread().enable_all().build()?;
    let t = rt.block_on(async {
        let over = async {
            while !halt.is() {
                tokio::time::sleep(LOOK).await;
            }
        };
        tokio::select! {
            r = tokio::time::timeout(road::KNOCK, tokio::net::TcpStream::connect(*a)) => r.map_err(|_| io::Error::from(io::ErrorKind::TimedOut))?,
            _ = over => Err(io::ErrorKind::Interrupted.into()),
        }
    })?;
    let t = t.into_std()?;
    t.set_nonblocking(false)?;
    halt.hold(t)
}

type Open = (Remote, Option<device::Line>);
type Find = Box<dyn FnOnce(&Halt) -> Result<Open, Fault> + Send>;
enum News {
    /// The pin is right. No hello yet.
    Open(usize),
    Miss(usize, Fault),
    Hello(Box<(Open, Result<Answer, String>)>),
}
struct Side {
    halt: Arc<Halt>,
    /// "Say hello." Dropped: the other way was first.
    go: Option<Sender<()>>,
}
impl Side {
    fn end(&mut self) {
        self.go = None;
        self.halt.end();
    }
}
/// Whatever becomes of the attempt, nothing of it is left when it returns.
struct Both([Side; 2]);
impl Drop for Both {
    fn drop(&mut self) { self.0.iter_mut().filter(|s| s.go.is_some()).for_each(Side::end) }
}
const HOME: usize = 0;
const AWAY: usize = 1;

fn begin(who: usize, side: &mut Side, tx: &Sender<News>, find: Find) -> Result<(), Fault> {
    let (go, wait): (Sender<()>, Receiver<()>) = channel();
    side.go = Some(go);
    let (tx, halt) = (tx.clone(), side.halt.clone());
    let run = move || {
        let mut l = match find(&halt) {
            Ok(l) => l,
            Err(f) => return drop(tx.send(News::Miss(who, f))),
        };
        if tx.send(News::Open(who)).is_err() || wait.recv().is_err() {
            return;
        }
        let a = l.0.hello();
        let _ = tx.send(News::Hello(Box::new((l, a))));
    };
    std::thread::Builder::new().name("reach".into()).spawn(run).map(|_| ()).map_err(|e| later(e.to_string()))
}

/// A line to `h` with a hub at this end, by whichever way it is there first. `step` hears what is being done, only if
/// this device may look from away. `away`: false tries the addresses at home alone.
pub fn reach(h: &Home, own: &Own, dir: &Path, away: bool, stop: &Stop, step: &dyn Fn(Step)) -> Result<Road, Fault> {
    let (ok, may) = match way(dir, &h.pin) {
        // without the tick only home's address is tried, and what home says to the hello may change that
        Ok(Some((ok, may))) if away && (may || !h.address.trim().is_empty()) => (ok, may),
        Ok(_) => return road::line(&h.address, &h.pin, own),
        Err(_) => return road::line(&h.address, &h.pin, own).map_err(|f| if f.again { later(format!("{} {UNREAD}", f.why)) } else { f }),
    };
    // paired by a text and never at home: there is no address to look at first
    let none = h.address.trim().is_empty();
    if !none && may {
        step(Step::Home(AHEAD));
    }
    let (tx, rx) = channel();
    let side = || Side { halt: Arc::default(), go: None };
    let mut both = Both([side(), side()]);
    let at_home = || -> Find {
        let (h, own) = (h.clone(), own.clone());
        Box::new(move |halt| Ok((road::at_home(&h.address, &h.pin, &own, &|a| dial(a, halt))?, None)))
    };
    if !none {
        begin(HOME, &mut both.0[HOME], &tx, at_home())?;
    }
    let mut anew: Option<Instant> = None;
    let began = Instant::now();
    let (mut looks, mut first, mut faults): (bool, Option<usize>, [Option<Fault>; 2]) = (false, None, [none.then(|| later(NOWHERE)), None]);
    loop {
        if stop.load(Ordering::SeqCst) {
            return Err(never(STOPPED));
        }
        if may && !looks && first.is_none() && (began.elapsed() >= AHEAD || faults[HOME].is_some()) {
            looks = true;
            step(Step::Away(device::longest()));
            let (ok, dir, pin, own) = (ok.clone(), dir.to_path_buf(), h.pin.clone(), own.clone());
            begin(AWAY, &mut both.0[AWAY], &tx, Box::new(move |halt| {
                let mut l = device::call_until(&ok, &dir, &pin, &own, Duration::ZERO, &halt.gone).map_err(missed)?;
                let tcp = l.tcp.take().ok_or(std::io::ErrorKind::NotConnected.into()).and_then(|t| halt.hold(t)).map_err(|_| later(road::BROKE))?;
                Ok((Remote::over(tcp, Some(&pin), &own).map_err(road::after_knock)?, Some(l)))
            }))?;
        }
        if first.is_none() && anew.map_or(false, |t| Instant::now() >= t) {
            anew = None;
            begin(HOME, &mut both.0[HOME], &tx, at_home())?;
        }
        match rx.recv_timeout(LOOK) {
            Ok(News::Open(who)) if first.is_none() => {
                first = Some(who);
                both.0[1 - who].end();
                if let Some(go) = &both.0[who].go {
                    let _ = go.send(());
                }
            }
            Ok(News::Hello(b)) => {
                let ((r, line), a) = *b;
                let a = a.map_err(road::after_knock)?;
                if !a.ok {
                    return Err(last_word(&a.why));
                }
                if let Some(now) = a.away.filter(|now| *now != may) {
                    // what can't be written now is said again at the next hello
                    let _ = book::Book::load(dir, book::HOMES).and_then(|mut b| b.set(&h.pin, |p| p.away = now));
                }
                both.0.iter_mut().for_each(|s| s.go = None); // the line is the road's now
                return road::carried(r, line, IDLE);
            }
            // the right computer, and it doesn't know this device any more
            Ok(News::Miss(HOME, f)) if first.is_none() && (!may || f.why == road::UNKNOWN) => return Err(f),
            // A wrong computer at an address of home's, or none, says nothing about the other way
            Ok(News::Miss(who, f)) if first.is_none() => {
                if who == HOME {
                    anew = Some(Instant::now() + ANEW);
                }
                faults[who] = Some(f);
                if let [Some(_), Some(f)] = &faults {
                    return Err(f.clone());
                }
            }
            _ => {}
        }
    }
}

/// After so many tries in a row without a line, the public lookup network is asked only this often: each time costs about
/// 0.2 MB, on a device that may be on mobile data. The addresses at home are tried every time. A try in which nobody of
/// that network answered is counted by itself: after so many of those in a row the rest is a minute, then two, and so on up to
/// the same five, as the network may be back by then. Another network, or one again after none, ends every rest at once.
const TRIES: u32 = 5;
const REST: Duration = Duration::from_secs(300);
const REST_SILENT: Duration = Duration::from_secs(60);

#[derive(Default)]
struct Past {
    misses: u32,
    /// Tries in a row in which no lookup node answered, though this device had a network.
    silent: u32,
    last: Option<Instant>,
    /// This device's own address at the last try: another one is another network.
    from: Option<std::net::IpAddr>,
    why: Option<Fault>,
}
impl Past {
    /// A try from away brought no line.
    fn missed(&mut self, f: &Fault, from: Option<std::net::IpAddr>) {
        (self.from, self.why) = (from, Some(f.clone()));
        if f.why != NO_LOOKUP {
            (self.misses, self.silent) = (self.misses.saturating_add(1), 0);
        } else if from.is_none() {
            return; // without a network a try costs nothing, and there is nothing to rest from
        } else {
            self.silent = self.silent.saturating_add(1);
        }
        self.last = Some(Instant::now());
    }
}
/// How long the lookup network rests after so many tries of either kind.
fn rest(misses: u32, silent: u32) -> Duration {
    if misses >= TRIES {
        REST
    } else if silent >= TRIES {
        (REST_SILENT * (1 << (silent - TRIES).min(3))).min(REST)
    } else {
        Duration::ZERO
    }
}
#[test]
fn the_rest_after_tries_that_nobody_answered_grows_to_five_minutes() {
    assert_eq!([(4, 4), (5, 0), (0, 5), (0, 6), (0, 7), (0, 8), (0, u32::MAX), (u32::MAX, 0)].map(|(m, s)| rest(m, s).as_secs()), [0, 300, 60, 120, 240, 300, 300, 300]);
}
/// On a network that lets no question through a device asks less and less often. Another network, or one again after none, is
/// tried at once.
#[test]
fn tries_that_nobody_answers_rest_too_until_the_network_is_another_one() {
    let pace = Pace::default();
    let net = |n: u8| Some(std::net::IpAddr::from([10, 0, 0, n]));
    let go = |from, why: &str| {
        let tries = !pace.rests(from);
        if tries {
            pace.now().missed(&later(why), from);
        }
        tries
    };
    assert_eq!([0; 7].map(|_| go(None, NO_LOOKUP)), [true; 7], "without a network nothing is counted");
    assert_eq!([0; 7].map(|_| go(net(1), NO_LOOKUP)), [true, true, true, true, true, false, false], "five in a row, then it rests");
    assert_eq!([0; 3].map(|_| go(net(2), NO_LOOKUP)), [true, false, false], "another network is tried at once");
    assert_eq!([go(None, NO_LOOKUP), go(net(2), NO_LOOKUP), go(net(2), NO_LOOKUP)], [true, true, false], "and so is the same one again");
    pace.anew();
    assert_eq!([0; 4].map(|_| go(net(2), NO_LOOKUP)), [true; 4], "a person asks");
    assert!(go(net(2), NOWHERE));
    assert_eq!([0; 5].map(|_| go(net(2), NO_LOOKUP)), [true; 5], "one that was answered begins that count anew");
}
/// The pace of tries that follow each other by themselves.
#[derive(Default)]
pub struct Pace(Mutex<Past>);
impl Pace {
    fn now(&self) -> std::sync::MutexGuard<'_, Past> { self.0.lock().unwrap_or_else(|e| e.into_inner()) }
    /// A person asks: at once.
    pub fn anew(&self) { *self.now() = Past::default(); }
    fn rests(&self, from: Option<std::net::IpAddr>) -> bool {
        let p = self.now();
        p.from == from && p.last.map_or(false, |t| t.elapsed() < rest(p.misses, p.silent))
    }
    /// `reach`, from away only when it is time for that. When it isn't, the last try from away says why there is no line.
    pub fn reach(&self, h: &Home, own: &Own, dir: &Path, stop: &Stop, step: &dyn Fn(Step)) -> Result<Road, Fault> {
        let from = far::allowed().and_then(|_| crate::remote::own_address());
        let away = !self.rests(from);
        let r = reach(h, own, dir, away, stop, step);
        let mut p = self.now();
        match &r {
            Ok(_) => *p = Past::default(),
            Err(f) if away && (f.why == NO_LOOKUP || has(dir, &h.pin)) => p.missed(f, from),
            // At home's address alone, and this may be another network, with another computer there: only home itself ends it.
            Err(f) if !away && (f.again || road::elsewhere(f)) => return Err(Fault { again: true, ..p.why.clone().unwrap_or(f.clone()) }),
            Err(_) => {}
        }
        r
    }
}

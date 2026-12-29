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
        #[cfg(feature = "away-test")]
        No::Said(Say::Used) => never(USED),
        #[cfg(feature = "away-test")]
        No::Said(Say::Expired) => never(EXPIRED),
        No::Said(_) => never(TURNED_OFF),
        No::Line => later(NOWHERE),
        No::Stopped => never(STOPPED),
    }
}

#[cfg(feature = "away-test")]
const USED: &str = "That text was used already: it works once. Ask for a new one at the computer at home.";
#[cfg(feature = "away-test")]
const EXPIRED: &str = "That text no longer holds: it works for a quarter of an hour, and only while the program that made it runs. Ask for a new one at the computer at home.";
#[cfg(feature = "away-test")]
pub const CUT_SHORT: &str = "That text isn't whole. Copy it again, from its first letter to its last.";

/// The first test from away: pairs with the one-time `text` as `me`, and gives the home's pin. No address: a home paired so
/// is only looked for from away.
#[cfg(feature = "away-test")]
pub fn once(text: &str, me: &str, own: &Own, dir: &Path, tries: &far::once::Tries, stop: &Stop, step: &dyn Fn(Step)) -> Result<String, Fault> {
    let t = far::once::Text::read(text).ok_or_else(|| never(CUT_SHORT))?;
    let ok = far::allowed().ok_or_else(|| never(STOPPED))?;
    if tries.over(text) {
        return Err(never(EXPIRED));
    }
    if t.search {
        far::many::ASKED.store(true, Ordering::Relaxed);
    }
    step(Step::Away(device::longest()));
    device::once_until(&ok, dir, &t, me, own, stop).map_err(missed)?;
    Ok(crate::remote::hex(&t.home))
}

/// The right to look for this home from away. None: the road is switched off, or this home handed no secret.
fn way(dir: &Path, pin: &str) -> io::Result<Option<Allowed>> {
    let Some(ok) = far::allowed() else { return Ok(None) };
    let b = book::Book::load(dir, book::HOMES)?;
    #[cfg(feature = "away-test")]
    if b.get(pin).map_or(false, |p| p.many) {
        far::many::ASKED.store(true, Ordering::Relaxed);
    }
    Ok(b.get(pin).map(|_| ok))
}
/// Whether this device looks for that home from away too.
pub fn has(dir: &Path, pin: &str) -> bool { matches!(way(dir, pin), Ok(Some(_))) }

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
    let ok = match way(dir, &h.pin) {
        Ok(Some(ok)) if away => ok,
        Ok(_) => return road::line(&h.address, &h.pin, own),
        Err(_) => return road::line(&h.address, &h.pin, own).map_err(|f| if f.again { later(format!("{} {UNREAD}", f.why)) } else { f }),
    };
    // paired by a text and never at home: there is no address to look at first
    let none = h.address.trim().is_empty();
    if !none {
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
        if !looks && first.is_none() && (began.elapsed() >= AHEAD || faults[HOME].is_some()) {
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
                both.0.iter_mut().for_each(|s| s.go = None); // the line is the road's now
                return road::carried(r, line, IDLE);
            }
            // the right computer, and it doesn't know this device any more
            Ok(News::Miss(HOME, f)) if first.is_none() && f.why == road::UNKNOWN => return Err(f),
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
/// that network answered doesn't count: nothing came in, and a device that was long without a network must not wait
/// once it has one again.
const TRIES: u32 = 5;
const REST: Duration = Duration::from_secs(300);

#[derive(Default)]
struct Past {
    misses: u32,
    last: Option<Instant>,
    why: Option<Fault>,
}
/// The pace of tries that follow each other by themselves.
#[derive(Default)]
pub struct Pace(Mutex<Past>);
impl Pace {
    fn now(&self) -> std::sync::MutexGuard<'_, Past> { self.0.lock().unwrap_or_else(|e| e.into_inner()) }
    /// A person asks: at once.
    pub fn anew(&self) { *self.now() = Past::default(); }
    fn rests(&self) -> bool {
        let p = self.now();
        p.misses >= TRIES && p.last.map_or(false, |t| t.elapsed() < REST)
    }
    /// `reach`, from away only when it is time for that. When it isn't, the last try from away says why there is no line.
    pub fn reach(&self, h: &Home, own: &Own, dir: &Path, stop: &Stop, step: &dyn Fn(Step)) -> Result<Road, Fault> {
        let away = !self.rests();
        let r = reach(h, own, dir, away, stop, step);
        let mut p = self.now();
        match &r {
            Ok(_) => *p = Past::default(),
            Err(f) if away && f.why == NO_LOOKUP => p.why = Some(f.clone()),
            Err(f) if away && has(dir, &h.pin) => *p = Past { misses: p.misses + 1, last: Some(Instant::now()), why: Some(f.clone()) },
            // At home's address alone, and this may be another network, with another computer there: only home itself ends it.
            // (a home paired from away has no address to try in the meantime)
            Err(f) if !away && (f.again || h.address.trim().is_empty() || road::elsewhere(f)) => return Err(Fault { again: true, ..p.why.clone().unwrap_or(f.clone()) }),
            Err(_) => {}
        }
        r
    }
}

//! What each end keeps on disk for this road: a pair's secret, whether it may be used, the numbers of its notes, and
//! where the two meet. A number is on disk before the note goes out or counts, so that a restart can't use one twice.
use crate::remote::write_private;
use serde::{Deserialize, Serialize};
use std::io;
use std::net::SocketAddrV4;
use std::path::{Path, PathBuf};

/// At home: the devices. On the device: its homes.
pub const DEVICES: &str = "remote-far.json";
pub const HOMES: &str = "remote-far-homes.json";
/// How many lookup nodes are kept, so that a later start needs nobody's name.
pub const KNOWN: usize = 200;

#[derive(Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Pair {
    /// SHA-256 of the other end's certificate, hex: a device's `key_hash`, a home's `pin`.
    pub key: String,
    pub secret: [u8; 32],
    /// "May connect from away", ticked by the person at home. Off until then.
    #[serde(default)]
    pub away: bool,
    /// The number of the last note sent, and of the last one from the other end that counted.
    #[serde(default)]
    pub sent: i64,
    #[serde(default)]
    pub heard: i64,
    /// The lookup nodes where the two meet next, chosen by the home.
    #[serde(default)]
    pub meet: Vec<SocketAddrV4>,
    /// The day they were chosen for: on another one they aren't asked, and never told of the new place.
    #[serde(default)]
    pub meet_day: i64,
    /// The other end's outside address on the last line, and when that line was last there (Unix s).
    #[serde(default)]
    pub last: Option<SocketAddrV4>,
    #[serde(default)]
    pub last_s: i64,
    /// A one-time text's own (once.rs): never on disk.
    #[cfg(feature = "away-test")]
    #[serde(skip)]
    pub once: bool,
    /// Its home searches for this device's port.
    #[cfg(feature = "away-test")]
    #[serde(default)]
    pub many: bool,
}
/// Never the secret in a message or a log.
impl std::fmt::Debug for Pair {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { f.write_str("Pair") }
}
impl Pair {
    pub fn new(key: &str) -> io::Result<Pair> {
        Ok(Pair { key: key.into(), secret: super::random()?, away: false, sent: 0, heard: 0, meet: Vec::new(), meet_day: 0, last: None, last_s: 0,
            #[cfg(feature = "away-test")]
            once: false,
            #[cfg(feature = "away-test")]
            many: false,
        })
    }
}

/// What the home hands a device at its pairing, in the session the code has just proven. In the link's answer.
#[derive(Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Handed {
    pub secret: [u8; 32],
    /// Lookup nodes the home knows.
    #[serde(default)]
    pub nodes: Vec<SocketAddrV4>,
}
/// Never the secret in a message or a log.
impl std::fmt::Debug for Handed {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { f.write_str("Handed") }
}
/// How many nodes are handed over.
pub const HAND: usize = 16;

/// On the device, after a pairing: this home's secret in place of any earlier one. A home that handed none has no road.
pub fn keep(_: &super::Allowed, dir: &Path, pin: &str, got: Option<Handed>) -> io::Result<()> {
    let mut b = Book::load(dir, HOMES)?;
    let Some(h) = got else { return b.only(|k| k != pin) };
    b.put(Pair { secret: h.secret, ..Pair::new(pin)? })?;
    b.keep_known(h.nodes.into_iter().take(HAND).filter(|a| super::outside(*a)))
}

#[derive(Default, Serialize, Deserialize)]
struct Page {
    pairs: Vec<Pair>,
    #[serde(default)]
    known: Vec<SocketAddrV4>,
    /// At home: this road may go round a VPN. Off until the person there ticks it.
    #[serde(default)]
    round: bool,
    /// At home. None: nobody was ever ticked, and nobody gets in.
    #[serde(default)]
    stay: Option<Stay>,
}

/// "Stay reachable from away", at home and for all ticked devices together: until when they get in. It goes by the clock, so
/// it holds over a restart of the app and of the computer, and it never lasts longer than was asked.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct Stay {
    /// 0: always.
    pub hours: u32,
    /// Unix s.
    pub until: i64,
    /// The latest time seen while it ran: a clock that is set back doesn't make it longer.
    seen: i64,
}
/// What a person may choose, and what holds until they do.
pub const STAYS: [u32; 4] = [6, 24, 168, 0];
pub const STAY: u32 = 24;
/// A clock may be put right by so much, in s, and the time is written down so often.
const BACK: i64 = 300;
const SEEN: i64 = 600;
impl Stay {
    pub fn new(hours: u32, now: i64) -> io::Result<Stay> {
        if !STAYS.contains(&hours) {
            return Err(io::Error::other("no such time"));
        }
        Ok(Stay { hours, until: if hours == 0 { 0 } else { now + i64::from(hours) * 3600 }, seen: now })
    }
    pub fn open(&self, now: i64) -> bool { self.hours == 0 || (now >= self.seen - BACK && now < self.until) }
}

pub struct Book {
    path: PathBuf,
    page: Page,
}
/// One change at a time in this program. A line, a call, a pairing and a "forget" each have a `Book` of their own for one
/// file, so each change begins with what is on disk: written from an older copy, a forgotten secret would come back.
static WRITES: std::sync::Mutex<()> = std::sync::Mutex::new(());

fn read(p: &Path) -> io::Result<Page> {
    match std::fs::read(p) {
        Ok(b) => serde_json::from_slice(&b).map_err(|_| io::Error::other(format!("{} can't be read", p.file_name().unwrap_or_default().to_string_lossy()))),
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(Page::default()),
        Err(e) => Err(e),
    }
}

impl Book {
    /// A file that can't be read is an error, never an empty book: its numbers would start again.
    pub fn load(dir: &Path, name: &str) -> io::Result<Book> {
        let path = dir.join(name);
        let page = read(&path)?;
        // a file that came back from a backup may be open to others
        #[cfg(unix)]
        {
            use std::os::unix::fs::PermissionsExt;
            if std::fs::metadata(&path).is_ok_and(|m| m.permissions().mode() & 0o077 != 0) {
                std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o600))?;
            }
        }
        Ok(Book { page, path })
    }
    pub fn dir(&self) -> &Path { self.path.parent().unwrap_or(Path::new("")) }
    pub fn pairs(&self) -> &[Pair] { &self.page.pairs }
    pub fn get(&self, key: &str) -> Option<&Pair> { self.page.pairs.iter().find(|p| p.key == key) }
    pub fn known(&self) -> &[SocketAddrV4] { &self.page.known }
    pub fn round(&self) -> bool { self.page.round }
    pub fn stay(&self) -> Option<Stay> { self.page.stay }
    /// Whether a ticked device gets in now.
    pub fn open(&self, now: i64) -> bool { self.page.stay.map_or(false, |s| s.open(now)) }
    /// Whether the home looks out for anybody now: a ticked device in that time, or a one-time text's, which has its own.
    pub fn waits(&self, now: i64) -> bool {
        #[cfg(feature = "away-test")]
        if self.page.pairs.iter().any(|p| p.once) {
            return true;
        }
        self.open(now) && self.page.pairs.iter().any(|p| p.away)
    }
    /// The time begins now.
    pub fn set_stay(&mut self, hours: u32, now: i64) -> io::Result<()> {
        let s = Stay::new(hours, now)?;
        self.change(|p| Ok(p.stay = Some(s)))
    }
    /// Time goes on: written down now and then.
    pub fn saw(&mut self, now: i64) -> io::Result<()> {
        match self.page.stay {
            Some(s) if s.hours != 0 && s.open(now) && now >= s.seen + SEEN => self.change(|p| Ok(p.stay.iter_mut().for_each(|s| s.seen = s.seen.max(now)))),
            _ => Ok(()),
        }
    }
    /// The tick "May connect from away". The first one begins the time, as last chosen, and so does one after its end; one
    /// more while it runs makes it no longer.
    pub fn tick(&mut self, key: &str, on: bool, now: i64) -> io::Result<()> {
        self.set(key, |p| p.away = on)?;
        if on && !self.open(now) {
            let hours = self.page.stay.map_or(STAY, |s| s.hours);
            if let Err(e) = self.set_stay(hours, now) {
                self.page.pairs.iter_mut().filter(|p| p.key == key).for_each(|p| p.away = false);
                return Err(e);
            }
        }
        Ok(())
    }
    pub fn set_round(&mut self, on: bool) -> io::Result<()> { self.change(|p| Ok(p.round = on)) }

    /// Changes the book on disk first; when that fails nothing has changed.
    fn change<T>(&mut self, f: impl FnOnce(&mut Page) -> io::Result<T>) -> io::Result<T> {
        let _one = super::lock(&WRITES);
        let mut next = read(&self.path)?;
        // a one-time text's pair is in this book's memory alone
        #[cfg(feature = "away-test")]
        next.pairs.extend(self.page.pairs.iter().filter(|p| p.once).cloned());
        let r = f(&mut next)?;
        #[cfg(feature = "away-test")]
        let next = {
            let kept = Page { pairs: next.pairs.iter().filter(|p| !p.once).cloned().collect(), known: next.known.clone(), round: next.round, stay: next.stay };
            write_private(&self.path, &serde_json::to_vec(&kept).map_err(io::Error::other)?)?;
            next
        };
        #[cfg(not(feature = "away-test"))]
        write_private(&self.path, &serde_json::to_vec(&next).map_err(io::Error::other)?)?;
        self.page = next;
        Ok(r)
    }
    /// A change to a pair as this book knows it: not to one that is gone from the disk, or that was paired anew since.
    fn one<T>(&mut self, key: &str, f: impl FnOnce(&mut Pair) -> io::Result<T>) -> io::Result<T> {
        let mine = self.get(key).map(|p| p.secret);
        self.change(|p| f(p.pairs.iter_mut().find(|x| x.key == key && Some(x.secret) == mine).ok_or_else(|| io::Error::other("no such pair"))?))
    }
    pub fn set(&mut self, key: &str, f: impl FnOnce(&mut Pair)) -> io::Result<()> { self.one(key, |p| Ok(f(p))) }
    pub fn put(&mut self, pair: Pair) -> io::Result<()> {
        self.change(|p| {
            p.pairs.retain(|x| x.key != pair.key);
            p.pairs.push(pair);
            Ok(())
        })
    }
    /// Forgets the pair, and its secret with it.
    pub fn remove(&mut self, key: &str) -> io::Result<()> { self.change(|p| Ok(p.pairs.retain(|x| x.key != key))) }
    /// Forgets every pair but these. Writes only when one goes.
    pub fn only(&mut self, stays: impl Fn(&str) -> bool) -> io::Result<()> {
        if self.page.pairs.iter().all(|p| stays(&p.key)) {
            return Ok(());
        }
        self.change(|p| Ok(p.pairs.retain(|x| stays(&x.key))))
    }
    pub fn keep_known(&mut self, l: impl IntoIterator<Item = SocketAddrV4>) -> io::Result<()> {
        self.change(|p| {
            let mut n: Vec<SocketAddrV4> = l.into_iter().collect();
            n.extend(&p.known);
            let mut had = std::collections::HashSet::new();
            n.retain(|a| had.insert(*a));
            n.truncate(KNOWN);
            p.known = n;
            Ok(())
        })
    }

    /// The number of the next note: the clock's, and always above every one sent, or seen in the network under this
    /// end's own name (`seen`: a folder that came back from a backup).
    pub fn next(&mut self, key: &str, now: i64, seen: i64) -> io::Result<i64> {
        self.one(key, |p| {
            p.sent = p.sent.max(seen).checked_add(1).ok_or_else(|| io::Error::other("no number left"))?.max(now);
            Ok(p.sent)
        })
    }
    /// Whether a note with this number counts: once, and only above the last.
    pub fn counts(&mut self, key: &str, number: i64) -> io::Result<bool> {
        match self.get(key) {
            Some(p) if number > p.heard => self.set(key, |p| p.heard = number).map(|_| true),
            _ => Ok(false),
        }
    }
}

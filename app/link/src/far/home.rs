//! The home end. For each device that may connect from away it keeps a note in the lookup network ("I am here"), and asks
//! one lookup node every 3.3 s whether the device has left a call. Only a call that is sealed with the pair's secret and
//! carries a higher number than any before makes it send anything to anyone but a lookup node.
use super::book::{Book, Handed, Pair, DEVICES, HAND};
use super::lookup::Lookup;
use super::many::{self, Search, Turn};
use super::port::{choose, expect, places, Got, Meet, Port};
use super::tries::Tale;
use super::record::{Keys, Note, Say, Side, Way};
use super::{day, gate, lock, pipe, quic, Allowed, Clock};
use crate::remote::Own;
use std::collections::HashMap;
use std::io;
use std::net::{SocketAddr, SocketAddrV4, TcpStream};
use std::path::Path;
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
use tokio::sync::mpsc;
use tokio::task::{AbortHandle, JoinSet};

/// One node every so often.
pub const ASK_EVERY: Duration = Duration::from_millis(3300);
const NOTE_EVERY: Duration = Duration::from_secs(3600);
/// A device for which no socket can be opened is tried again after so long.
const SOCKET_AGAIN: Duration = Duration::from_secs(if cfg!(test) { 2 } else { 30 });
/// A call whose number can't be written, as on a full disk, is read again after so long, then after twice that, and so on.
const DISK_AGAIN: Duration = Duration::from_secs(5);
/// How often a word goes out in a call, and how long a call is tried.
pub const WORD_EVERY: Duration = Duration::from_millis(250);
pub const CALL: Duration = Duration::from_secs(40);
/// Without a line by then the home takes another port and speaks first from it: a home router that lets strangers'
/// packets into its own system gives the first port away when the device's packets come before the home's.
const RENEW: Duration = Duration::from_secs(4);
/// Until then, or until the device is heard there, the home's words from that second port are short ones (gate.rs): the
/// device's router may be of the same kind, and must hear its own end first.
const SHY: Duration = Duration::from_secs(20);
/// The same for the first port, for as long as a device may take to read where the home is. A full word that comes before the
/// device has spoken makes such a router send all of the device's later words from another port, those to the home's second
/// port too, and no note names that one.
const SHY_FIRST: Duration = Duration::from_secs(12);
/// While the device was heard so lately, a search waits: its handshake is on the way.
const HEARD: Duration = Duration::from_secs(3);
/// The device's last address stays open this long after its line.
const AFTER: Duration = Duration::from_secs(600);
/// Going round a VPN: how long the lookup nodes may take to answer there, when it is tried again after nothing came, and
/// after it was no help.
const ROUND: Duration = Duration::from_secs(8);
/// So many are asked there, every 2 s until two have said the address: about 2 in 5 do.
const PAST: usize = 16;
const ROUND_AGAIN: Duration = Duration::from_secs(60);
const ROUND_LATER: Duration = Duration::from_secs(600);

/// So many notes of its own in an hour go out at once, and each further one so long after the last: lookup nodes that name
/// two addresses in turn would have it write one after the other.
const NOTES: usize = 6;
const NOTES_THEN: Duration = Duration::from_secs(90);
/// After midnight (UTC) the place of the day before is asked too, for so long: for a device that calls just then, or whose
/// clock is slow.
const OVER: Duration = Duration::from_secs(600);
/// The app closes: the lines have so long to get their last word out.
const LAST: Duration = Duration::from_millis(700);

/// What came of the tick "round the VPN", for a device's line, or why it has none.
#[derive(Clone, Copy, Debug, PartialEq, Eq, serde::Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Round {
    /// The line goes past the VPN, by the real network card.
    Past,
    /// The ordinary way out changes the port, and nothing comes back past the VPN: it blocks everything but itself. That
    /// is left as it is, and no line can be had while it is on.
    Blocked,
    /// Past the VPN the port changes too.
    NoHelp,
    /// No network card was found, or the system doesn't let a program choose one.
    NoCard,
    /// With or without that tick: no socket could be opened for this device. It is tried again.
    NoSocket,
}

/// Hands a line to the link: the socket, and the key the device showed outside.
pub type Inlet = Arc<dyn Fn(TcpStream, [u8; 32]) + Send + Sync>;

struct Shared {
    ok: Allowed,
    own: Own,
    book: Mutex<Book>,
    inlet: Inlet,
    clock: Clock,
    /// The lookup library, a new one for each day: it has a name of its own in every question. Two for a while after midnight.
    looks: tokio::sync::Mutex<Vec<(i64, Arc<Lookup>)>>,
    /// Many ports (many.rs): whether this home tries them, and its one turn.
    many: bool,
    turn: Arc<AtomicBool>,
    round: Mutex<HashMap<String, Round>>,
    /// Lines that carry something now.
    lines: Arc<AtomicUsize>,
    #[cfg(feature = "away-test")]
    once: Mutex<Option<Arc<super::once::Once>>>,
    /// The lines that stand, and whether the device's port was searched for: what the test's command tells.
    #[cfg(feature = "away-test")]
    stands: Mutex<HashMap<String, (quinn::Connection, bool)>>,
    /// Last words on their way.
    words: Arc<AtomicUsize>,
    /// A test has the system give no socket.
    #[cfg(test)]
    shut: AtomicBool,
}

/// Counts a line, or a last word, for as long as it is kept.
struct Counted(Arc<AtomicUsize>);
impl Counted {
    fn new(n: &Arc<AtomicUsize>) -> Counted {
        n.fetch_add(1, Ordering::AcqRel);
        Counted(n.clone())
    }
}
impl Drop for Counted {
    fn drop(&mut self) { self.0.fetch_sub(1, Ordering::AcqRel); }
}

pub struct Home {
    sh: Arc<Shared>,
    rt: Option<tokio::runtime::Runtime>,
    pairs: Mutex<HashMap<String, AbortHandle>>,
}

impl Home {
    pub fn start(ok: Allowed, dir: &Path, own: Own, inlet: Inlet) -> io::Result<Home> {
        let book = Book::load(dir, DEVICES)?;
        let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).thread_name("far-home").enable_all().build()?;
        let away: Vec<String> = book.pairs().iter().filter(|p| p.away).map(|p| p.key.clone()).collect();
        let sh = Arc::new(Shared { ok, own, book: Mutex::new(book), inlet, clock: Clock::new(), looks: tokio::sync::Mutex::default(), many: many::on(), turn: Arc::default(), round: Mutex::default(), lines: Arc::default(), words: Arc::default(),
            #[cfg(feature = "away-test")]
            once: Mutex::default(),
            #[cfg(feature = "away-test")]
            stands: Mutex::default(),
            #[cfg(test)]
            shut: AtomicBool::new(false) });
        let h = Home { sh, rt: Some(rt), pairs: Mutex::default() };
        away.iter().for_each(|k| h.begin(k));
        Ok(h)
    }
    /// A device has just been paired: a new secret for it alone, in place of any earlier one, whose line ends here. The
    /// tick is off again: the person at home sets it for this pairing.
    pub fn paired(&self, key: &str) -> io::Result<Handed> {
        self.halt(key);
        let p = Pair::new(key)?;
        let mut b = lock(&self.sh.book);
        b.put(p.clone())?;
        if let Some(rt) = &self.rt {
            let sh = self.sh.clone();
            rt.spawn(async move { rest(&sh).await });
        }
        Ok(Handed { secret: p.secret, nodes: b.known().iter().copied().take(HAND).collect() })
    }
    /// A one-time text (once.rs), in place of any before it.
    #[cfg(feature = "away-test")]
    pub fn once(&self, adopt: super::once::Adopt) -> io::Result<Arc<super::once::Once>> {
        use super::once;
        self.halt(once::KEY);
        let home: [u8; 32] = crate::remote::unhex(&self.sh.own.pin()).and_then(|b| b.try_into().ok()).ok_or(io::ErrorKind::InvalidData)?;
        let o = Arc::new(once::Once::new(home, self.sh.many, adopt)?);
        lock(&self.sh.book).put(o.text.pair())?;
        *lock(&self.sh.once) = Some(o.clone());
        self.begin(once::KEY);
        Ok(o)
    }
    /// A device that a text has just let in.
    #[cfg(feature = "away-test")]
    pub fn adopt(&self, p: Pair) -> io::Result<()> {
        let key = p.key.clone();
        {
            // as the tick does it: the time begins now if it wasn't running, and without it nobody would get in
            let mut b = lock(&self.sh.book);
            b.put(Pair { away: false, ..p })?;
            if let Err(e) = b.tick(&key, true, self.sh.clock.now()) {
                let _ = b.remove(&key);
                return Err(e);
            }
        }
        self.begin(&key); // no `halt`: this may be the thread that would have to end what runs
        Ok(())
    }
    /// A line that stands: how long there and back, and whether the device's port was searched for.
    #[cfg(feature = "away-test")]
    pub fn line(&self, key: &str) -> Option<(Duration, bool)> { lock(&self.sh.stands).get(key).map(|(c, s)| (c.rtt(), *s)) }
    /// The ticks, by key.
    pub fn ticks(&self) -> HashMap<String, bool> { lock(&self.sh.book).pairs().iter().map(|p| (p.key.clone(), p.away)).collect() }
    /// Ends what runs for a pair, and returns when it has ended. No `block_on`: a press may come from inside a runtime.
    fn halt(&self, key: &str) {
        let t = lock(&self.pairs).remove(key);
        over(t.into_iter().collect());
    }
    fn begin(&self, key: &str) {
        let Some(rt) = &self.rt else { return };
        let (sh, k) = (self.sh.clone(), key.to_string());
        let a = rt.spawn(async move { while_open(sh, k).await }).abort_handle();
        if let Some(old) = lock(&self.pairs).insert(key.into(), a) {
            old.abort();
        }
    }
    /// The tick "May connect from away".
    pub fn away(&self, key: &str, on: bool) -> io::Result<()> {
        if !on {
            return self.end(key, Say::Off);
        }
        let mut b = lock(&self.sh.book);
        let was = b.get(key).map_or(false, |p| p.away);
        b.tick(key, true, self.sh.clock.now())?;
        drop(b);
        if !was || !lock(&self.pairs).contains_key(key) {
            self.begin(key);
        }
        Ok(())
    }
    /// The tick "round the VPN", for all devices: it is off until set. A change ends the lines that stand, which then come
    /// back by the other way.
    pub fn go_round(&self, on: bool) -> io::Result<()> {
        let mut b = lock(&self.sh.book);
        if b.round() == on {
            return Ok(());
        }
        // the disk first when it goes on; when it goes off the lines past the VPN end whatever the disk says
        let done = b.set_round(on);
        drop(b);
        if on && done.is_err() {
            return done;
        }
        let keys: Vec<String> = lock(&self.pairs).keys().cloned().collect();
        keys.iter().for_each(|k| self.halt(k));
        lock(&self.sh.round).clear();
        if done.is_ok() {
            keys.iter().for_each(|k| self.begin(k));
        }
        done
    }
    /// "Stay reachable from away", from now on: hours, 0 for always. The devices' tasks see it within a second.
    pub fn set_stay(&self, hours: u32) -> io::Result<()> { lock(&self.sh.book).set_stay(hours, self.sh.clock.now()) }
    pub fn stay(&self) -> (Option<super::book::Stay>, bool) {
        let b = lock(&self.sh.book);
        (b.stay(), b.open(self.sh.clock.now()))
    }
    pub fn round_on(&self) -> bool { lock(&self.sh.book).round() }
    /// A device that has just been paired could not keep its secret: gone here too, with nothing to tell it.
    pub fn forget(&self, key: &str) -> io::Result<()> {
        self.halt(key);
        lock(&self.sh.book).remove(key)
    }
    /// The tick goes off for a device that has it; for another one there is nothing to do.
    pub fn untick(&self, key: &str) -> io::Result<()> {
        let on = lock(&self.sh.book).get(key).map_or(false, |p| p.away);
        if on { self.end(key, Say::Off) } else { Ok(()) }
    }
    /// What came of that tick for a device; None while the ordinary way out is good enough, or nobody has looked yet.
    pub fn round(&self, key: &str) -> Option<Round> { lock(&self.sh.round).get(key).copied() }
    /// Ends the pair's line, its socket and its question before it returns, and the secret too, unless only the tick went
    /// off. The last word for the device goes out after that.
    pub fn end(&self, key: &str, say: Say) -> io::Result<()> {
        // the running part first: it ends also when the disk then says no
        self.halt(key);
        let on_its_way = Counted::new(&self.sh.words);
        let word = {
            let mut b = lock(&self.sh.book);
            let p = b.get(key).cloned();
            let n = b.next(key, self.sh.clock.now(), 0);
            if say == Say::Off { b.set(key, |p| p.away = false) } else { b.remove(key) }?;
            p.zip(n.ok())
        };
        if let Some(rt) = &self.rt {
            let sh = self.sh.clone();
            rt.spawn(async move {
                if let Some((p, n)) = word {
                    last_word(&sh, &p.secret, say, n).await;
                }
                drop(on_its_way);
                rest(&sh).await;
            });
        }
        Ok(())
    }
    /// Sharing goes off, or the app closes: every device's line, socket and question end before it returns. The ticks and
    /// the secrets stay. Then each device gets the last word, for 5 s at most, while this has returned already. With
    /// nothing to `say` the app closes: the link has said so on its lines, which end by themselves once that is out.
    pub fn stop(&mut self, say: Option<Say>) {
        let Some(rt) = self.rt.take() else { return };
        let t0 = Instant::now();
        while say.is_none() && self.sh.lines.load(Ordering::Acquire) > 0 && t0.elapsed() < LAST {
            std::thread::sleep(Duration::from_millis(5));
        }
        over(lock(&self.pairs).drain().map(|(_, t)| t).collect());
        let mut l: Vec<([u8; 32], i64, Say)> = Vec::new();
        // a text dies with the home, whatever is said to the devices
        #[cfg(feature = "away-test")]
        if let Some(o) = lock(&self.sh.once).as_ref().filter(|o| o.fate().is_none()) {
            o.end();
            let n = lock(&self.sh.book).next(super::once::KEY, self.sh.clock.now(), 0);
            l.extend(n.ok().map(|n| (o.text.pair().secret, n, Say::Expired)));
        }
        #[cfg(feature = "away-test")]
        let _ = lock(&self.sh.book).remove(super::once::KEY);
        if let Some(say) = say {
            let mut b = lock(&self.sh.book);
            let away: Vec<Pair> = b.pairs().iter().filter(|p| p.away).cloned().collect();
            l.extend(away.iter().filter_map(|p| Some((p.secret, b.next(&p.key, self.sh.clock.now(), 0).ok()?, say))));
        }
        if l.is_empty() {
            return rt.shutdown_background();
        }
        let sh = self.sh.clone();
        let _ = std::thread::Builder::new().name("far-last".into()).spawn(move || {
            rt.block_on(async {
                let mut all = JoinSet::new();
                for (secret, n, say) in l {
                    let sh = sh.clone();
                    all.spawn(async move { last_word(&sh, &secret, say, n).await });
                }
                let _ = tokio::time::timeout(Duration::from_secs(5), async { while all.join_next().await.is_some() {} }).await;
            });
            rt.shutdown_background();
        });
    }
}

/// The network card for the way past a VPN.
fn way_out() -> Option<u32> {
    #[cfg(any(test, feature = "away-test"))]
    if let Some(no) = std::env::var("FAR_CARD").ok().and_then(|v| v.parse().ok()) {
        return Some(no); // the sealed lab's cards aren't hardware
    }
    crate::near::way_out()
}

/// Ends these and waits until they have ended.
fn over(l: Vec<AbortHandle>) {
    l.iter().for_each(|t| t.abort());
    while l.iter().any(|t| !t.is_finished()) {
        std::thread::sleep(Duration::from_millis(1));
    }
}

/// When nobody may connect from away any more, and every last word is out, the lookup library ends, and with it its
/// greetings to the nodes. The next tick starts a new one (`look`).
async fn rest(sh: &Shared) {
    let mut l = sh.looks.lock().await;
    if sh.words.load(Ordering::Acquire) == 0 && !lock(&sh.book).waits(sh.clock.now()) {
        l.clear();
    }
}

async fn last_word(sh: &Shared, secret: &[u8; 32], say: Say, n: i64) {
    let Some((at, l)) = sh.looks.lock().await.iter().max_by_key(|l| l.0).cloned() else { return };
    let k = Keys::of(secret, Side::Home, at);
    if let Ok(b) = k.seal(&Note { say, ways: vec![] }, n) {
        // the library refuses it while the note before it is still on its way out
        for _ in 0..5 {
            if l.leave(&k, &b, n).await.is_ok() {
                return;
            }
            tokio::time::sleep(Duration::from_secs(1)).await;
        }
    }
}

impl Drop for Home {
    fn drop(&mut self) { self.stop(None); }
}

/// When a note went out, by both clocks: the first stands still while a Linux or macOS computer sleeps, the second jumps
/// when somebody sets it. The nodes may drop a note after two hours of their time.
#[derive(Clone, Copy)]
struct Since(Instant, i64);
impl Since {
    fn old(self, now: Instant, s: i64) -> bool { now.duration_since(self.0) >= NOTE_EVERY || s.abs_diff(self.1) >= NOTE_EVERY.as_secs() }
}

/// What a node rang for.
#[derive(Debug)]
enum Rung {
    Call(i64, Note),
    /// No call, or none that counts: the node rang falsely.
    Falsely,
    /// A true call, whose number can't be written, as on a full disk. It opens nothing, and the node did no wrong.
    Unwritten,
}
fn weigh(book: &Mutex<Book>, key: &str, keys: &Keys, found: Option<(i64, Vec<u8>)>) -> Rung { weigh_by(book, key, |v, n| keys.open(v, n), found) }
/// `open`: a one-time text's calls are sealed once more (once.rs).
fn weigh_by(book: &Mutex<Book>, key: &str, open: impl Fn(&[u8], i64) -> Option<Note>, found: Option<(i64, Vec<u8>)>) -> Rung {
    let call = found.and_then(|(n, v)| open(&v, n).filter(|x| x.say == Say::Call).map(|x| (n, x)));
    let Some((n, x)) = call else { return Rung::Falsely };
    match lock(book).counts(key, n) {
        Ok(true) => Rung::Call(n, x),
        Ok(false) => Rung::Falsely,
        Err(_) => Rung::Unwritten,
    }
}

struct Call {
    number: i64,
    ways: Vec<Way>,
    began: Instant,
    until: Instant,
    renewed: bool,
    /// The second port, while its words are short ones, and the ports at which the device was heard.
    shy: Option<u32>,
    heard: Vec<u32>,
    /// The try's line in the file, and how many ports were tried.
    tale: Tale,
    tried: u32,
}
impl Call {
    fn over(mut self, why: &str) {
        if self.tried > 0 {
            self.tale.say(format!("{} ports of the device tried", self.tried));
        }
        self.tale.over(why);
    }
    /// Whether port `no`, whose way is `mine`, speaks so that only this end's router hears it. An end whose port changes gets
    /// full words at once: there nothing is lost by them, and they may be the only ones that get in.
    fn short(&self, no: u32, mine: Option<&Way>, now: Instant) -> bool {
        let keep = mine.map_or(true, |w| w.kept) && self.ways.iter().all(|w| w.kept);
        !self.heard.contains(&no) && (self.shy == Some(no) || (keep && now.duration_since(self.began) < SHY_FIRST))
    }
}

enum News {
    Port(Got),
    /// The nodes nearest to the place of the device's calls on that day.
    Near(i64, Vec<SocketAddrV4>),
    /// What the library found at the place of these keys when `rung` said that there is a newer note.
    Note { of: Arc<Keys>, rung: SocketAddrV4, found: Option<(i64, Vec<u8>)> },
    /// The home's own note of that day is in place, or isn't.
    Left(i64, bool),
    Line { no: u32, c: quinn::Connection, send: quinn::SendStream, recv: quinn::RecvStream },
    Over { id: usize },
}

/// The library of that day.
async fn look(sh: &Shared, at: i64) -> Arc<Lookup> {
    loop {
        {
            let mut l = sh.looks.lock().await;
            if let Some((_, x)) = l.iter().find(|(d, _)| *d == at) {
                return x.clone();
            }
            let known = lock(&sh.book).known().to_vec();
            let known = if known.is_empty() { lock(&sh.book).pairs().iter().flat_map(|p| p.meet.clone()).collect() } else { known };
            if let Ok(n) = Lookup::start_fresh(&sh.ok, &known).await {
                let n = Arc::new(n);
                l.retain(|(d, _)| (d - at).abs() == 1);
                l.push((at, n.clone()));
                return n;
            }
        }
        tokio::time::sleep(Duration::from_secs(30)).await;
    }
}

/// The place of the day before, for a while after midnight, and the nodes that hold it. They never hear of the new one.
struct Before {
    theirs: Arc<Keys>,
    meet: Meet,
    until: Instant,
}

/// Everything for one device, until it is aborted: what it owns closes with it.
/// A ticked device's task: `pair` for as long as this home stays reachable. At the end of that time the line, the socket and
/// the question end as if the tick went off, and the device is told; the tick stays, for when the time is begun again.
async fn while_open(sh: Arc<Shared>, key: String) {
    // a one-time text has a time of its own, a quarter of an hour, whatever was chosen for the devices
    #[cfg(feature = "away-test")]
    if key == super::once::KEY {
        return pair(sh, key).await;
    }
    let turn = || tokio::time::sleep(Duration::from_secs(1));
    let open = || lock(&sh.book).open(sh.clock.now());
    loop {
        while !open() {
            turn().await;
        }
        let over = async {
            while open() {
                // a full disk: the time is known until the app ends
                let _ = lock(&sh.book).saw(sh.clock.now());
                turn().await;
            }
        };
        tokio::select! {
            _ = pair(sh.clone(), key.clone()) => return,
            _ = over => {}
        }
        lock(&sh.round).remove(&key);
        #[cfg(feature = "away-test")]
        lock(&sh.stands).remove(&key);
        let on_its_way = Counted::new(&sh.words);
        let word = {
            let mut b = lock(&sh.book);
            b.next(&key, sh.clock.now(), 0).ok().and_then(|n| Some((b.get(&key)?.secret, n)))
        };
        if let Some((secret, n)) = word {
            last_word(&sh, &secret, Say::Off, n).await;
        }
        drop(on_its_way);
        rest(&sh).await;
    }
}

async fn pair(sh: Arc<Shared>, key: String) {
    let Some(p) = lock(&sh.book).get(&key).cloned() else { return };
    let of_day = |d| (Arc::new(Keys::of(&p.secret, Side::Home, d)), Arc::new(Keys::of(&p.secret, Side::Device, d)));
    let mut today = day(sh.clock.now());
    let (mut mine, mut theirs) = of_day(today);
    let mut before: Option<Before> = None;
    let (tx, mut rx) = mpsc::channel::<News>(64);
    let mut jobs: JoinSet<()> = JoinSet::new();
    let (ptx, mut prx) = mpsc::channel::<Got>(64);
    {
        let tx = tx.clone();
        jobs.spawn(async move {
            while let Some(g) = prx.recv().await {
                if tx.send(News::Port(g)).await.is_err() {
                    return;
                }
            }
        });
    }
    #[cfg(feature = "away-test")]
    let once = lock(&sh.once).clone().filter(|_| key == super::once::KEY);
    let mut made = 0;
    let open = |made: &mut u32, card: Option<u32>| -> io::Result<Port> {
        #[cfg(test)]
        if sh.shut.load(Ordering::Acquire) {
            return Err(io::Error::other("no socket for a test"));
        }
        *made += 1;
        let (s2, k2) = (sh.clone(), key.clone());
        #[cfg(feature = "away-test")]
        let o2 = once.clone();
        let may: quic::May = Arc::new(move |h: &str| {
            #[cfg(feature = "away-test")]
            if let Some(o) = &o2 {
                return o.allows(h);
            }
            h == k2 && lock(&s2.book).get(h).map_or(false, |p| p.away)
        });
        let mut p = Port::open(gate::socket(&sh.ok, card)?, *made, ptx.clone(), |d| quic::at_home(&sh.ok, d, &sh.own, may))?;
        p.card = card;
        let (no, end, door, tx, k) = (*made, p.end.clone(), p.door.clone(), tx.clone(), key.clone());
        p.tasks.spawn(async move { accept(no, end, door, k, tx).await });
        Ok(p)
    };
    let mut ports = loop {
        match open(&mut made, None) {
            Ok(p) => break vec![p],
            Err(_) => {
                lock(&sh.round).insert(key.clone(), Round::NoSocket);
                tokio::time::sleep(SOCKET_AGAIN).await;
            }
        }
    };
    lock(&sh.round).retain(|k, r| *k != key || *r != Round::NoSocket);
    let mut meet = Meet::new(if p.meet_day == today { p.meet.clone() } else { Vec::new() });
    let (mut near, mut answered) = (Vec::new(), HashMap::new());
    let (mut walking, mut choosing): (bool, Option<Instant>) = (false, None);
    let (mut walks, mut next_walk) = (0u32, Instant::now());
    let (mut heard, mut fetching) = (p.heard, false);
    let (mut full, mut next_fetch) = (0u32, Instant::now());
    let mut call: Option<Call> = None;
    // the third: ends when nothing of the line is left
    let mut line: Option<(usize, quinn::Connection, tokio::sync::oneshot::Receiver<()>)> = None;
    let mut search: Option<(u32, Search)> = None;
    let mut rest: Vec<(std::net::Ipv4Addr, Instant)> = Vec::new();
    let mut wrote: Vec<Instant> = Vec::new();
    let round = lock(&sh.book).round();
    let (mut past, mut next_past, mut lost): (Option<(Port, Instant)>, Instant, Option<Instant>) = (None, Instant::now(), None);
    let mut ask_past = Instant::now();
    let mut pace = tokio::time::interval(many::PACE);
    pace.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
    let mut note: Option<(Way, Since)> = None;
    let mut leaving: Option<Way> = None;
    let mut asked: Option<Instant> = None;
    let mut tick = tokio::time::interval(WORD_EVERY);
    tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
    meet.nodes.iter().for_each(|n| ports[0].ask(*n, &theirs, heard));
    loop {
        let news = tokio::select! {
            n = rx.recv() => n,
            _ = tick.tick() => None,
            _ = pace.tick(), if search.is_some() => {
                let now = Instant::now();
                if let Some((no, s)) = &mut search {
                    let door = ports.iter().find(|p| p.no == *no).map(|p| p.door.clone());
                    // it was heard: a line is on its way
                    if door.as_ref().and_then(|d| d.quiet(&key)).map_or(false, |q| q < HEARD) {
                        continue;
                    }
                    match (door, s.next(now), &mut call) {
                        (Some(d), Some(a), Some(c)) => {
                            c.tried += 1;
                            d.send(a, &mine.word(c.number));
                        }
                        _ => {
                            say!("search over after {:?}", s.began().elapsed());
                            rest.push((s.ip(), s.began()));
                            search = None;
                        }
                    }
                }
                continue;
            }
        };
        let now = Instant::now();
        match news {
            Some(News::Port(Got::Answer { no, from, a })) => {
                say!("port {no}: {from} answers {a:?}");
                let old = before.as_mut().filter(|b| b.meet.nodes.contains(&from) && !meet.nodes.contains(&from));
                let of = old.map_or(theirs.clone(), |b| {
                    b.meet.answered(from);
                    b.theirs.clone()
                });
                meet.answered(from);
                if choosing.is_some() {
                    answered.insert(from, a.me.is_some());
                }
                if let Some(p) = ports.iter().chain(past.iter().map(|p| &p.0)).find(|p| p.no == no) {
                    p.heard(from, &a);
                }
                if a.note.map_or(false, |n| n > heard) && !fetching && now >= next_fetch {
                    fetching = true;
                    let (sh, tx, above) = (sh.clone(), tx.clone(), heard);
                    jobs.spawn(async move {
                        let found = look(&sh, of.day).await.newer(&of, above).await;
                        let _ = tx.send(News::Note { of, rung: from, found }).await;
                    });
                }
            }
            // the device at its last address, or in a call: it hears the same number back, no more than it sent
            Some(News::Port(Got::Word { no, from, number })) => {
                say!("port {no}: word {number} from {from}");
                if let Some(c) = call.as_mut().filter(|c| !c.heard.contains(&no)) {
                    c.tale.step("device heard at");
                    c.heard.push(no);
                }
                if let Some(p) = ports.iter().find(|p| p.no == no) {
                    p.door.send(from, &mine.word(number));
                }
            }
            Some(News::Near(at, _) | News::Left(at, _)) if at != today => {} // the day before's
            Some(News::Near(_, mut l)) => {
                say!("near {}", l.len());
                walking = false;
                answered.clear();
                l.retain(|n| meet.honest(n));
                l.iter().for_each(|n| ports[0].ask(*n, &theirs, heard));
                (near, choosing) = (l, Some(now));
                let (sh, at) = (sh.clone(), today);
                jobs.spawn(async move {
                    let l = look(&sh, at).await.known().await;
                    let _ = lock(&sh.book).keep_known(l);
                });
            }
            Some(News::Note { of: keys, rung, found }) => {
                say!("rung by {rung}, found {:?}", found.as_ref().map(|f| f.0));
                fetching = false;
                #[cfg(feature = "away-test")]
                let what = match &once {
                    Some(o) => weigh_by(&sh.book, &key, |v, n| o.open_call(&keys, v, n), found),
                    None => weigh(&sh.book, &key, &keys, found),
                };
                #[cfg(not(feature = "away-test"))]
                let what = weigh(&sh.book, &key, &keys, found);
                match what {
                    Rung::Call(n, x) => {
                        say!("call {n} {:?}", x.ways);
                        (heard, full) = (n, 0);
                        let mut l = places(&x.ways);
                        // the line that stands goes on until the new one is there
                        l.extend(line.iter().filter_map(|(_, c, _)| of(c.remote_address())));
                        ports.iter().for_each(|p| expect(p, &key, &theirs, l.clone(), Some(CALL + Duration::from_secs(5))));
                        // Another call from there has other sockets, so none of the ports the nodes saw before. The one
                        // before it is over: the search that runs is for this one now, and gets no longer by it.
                        let ports = |l: &[Way]| l.iter().flat_map(|w| w.ports.clone()).collect::<Vec<u16>>();
                        let (had, has) = (call.as_ref().map(|c| ports(&c.ways)).unwrap_or_default(), ports(&x.ways));
                        if let (Some((_, s)), Some(w), false) = (&mut search, x.ways.first(), had.iter().any(|p| has.contains(p))) {
                            say!("the search is this call's now");
                            s.take_over(w);
                        }
                        // a device that has heard nothing leaves its call again: from the same address that is one call
                        let same = |c: &Call| c.ways.iter().map(|w| w.ip).eq(x.ways.iter().map(|w| w.ip));
                        let was = match call.take() {
                            Some(c) if same(&c) => Some(c),
                            Some(c) => {
                                c.over("the device calls from another place: ended");
                                None
                            }
                            None => None,
                        };
                        // the device is somewhere else now: nobody is left at the old address
                        if let Some((_, s)) = search.take_if(|(_, s)| x.ways.iter().all(|w| w.ip != s.ip())) {
                            rest.push((s.ip(), s.began()));
                        }
                        let mut c = was.unwrap_or_else(|| Call { number: n, ways: vec![], began: now, until: now, renewed: false, shy: None, heard: vec![],
                            tale: Tale::new(lock(&sh.book).dir(), "home: a device calls", sh.clock.now()), tried: 0 });
                        if !x.ways.iter().all(|w| w.kept) {
                            c.tale.step("the device's port changes, seen at");
                        }
                        (c.number, c.ways, c.until) = (n, x.ways, now + CALL);
                        call = Some(c);
                    }
                    Rung::Unwritten => {
                        say!("a call that can't be written down");
                        next_fetch = now + DISK_AGAIN * (1 << full);
                        full = (full + 1).min(6);
                    }
                    Rung::Falsely if keys.day == today => meet.false_alarm(rung),
                    Rung::Falsely => before.iter_mut().for_each(|b| b.meet.false_alarm(rung)),
                }
            }
            Some(News::Left(_, good)) => {
                say!("own note {leaving:?} {good}");
                if let Some(w) = leaving.take().filter(|_| good) {
                    #[cfg(feature = "away-test")]
                    once.iter().for_each(|o| o.placed.store(true, std::sync::atomic::Ordering::SeqCst));
                    note = Some((w, Since(now, sh.clock.now())));
                }
            }
            // over a one-time text nothing but the pairing runs. The device then calls again with its own secret
            #[cfg(feature = "away-test")]
            Some(News::Line { no: _, c, mut send, mut recv }) if once.is_some() => {
                // the call stays: it may be another device's, at the same address
                call.iter_mut().for_each(|c| c.tale.step("a line for the pairing by the text at"));
                rest.extend(search.take().map(|(_, s)| (s.ip(), now)));
                let nodes = lock(&sh.book).known().iter().copied().take(HAND).collect();
                if let (Some(o), Some(shown)) = (once.clone(), quic::shown(&c)) {
                    jobs.spawn(async move {
                        let _done = o.pairing(shown, nodes, &mut send, &mut recv).await;
                        say!("pairing by the text: {}", _done.is_some());
                        c.close(0u32.into(), b"");
                    });
                }
            }
            Some(News::Line { no, c, send, recv }) => {
                #[cfg(feature = "away-test")]
                lock(&sh.stands).insert(key.clone(), (c.clone(), search.is_some()));
                say!("line at port {no} from {}", c.remote_address());
                call.take().into_iter().for_each(|c| c.over("a line"));
                search = None;
                rest.clear();
                let before = line.take().map(|(_, old, gone)| {
                    old.close(0u32.into(), b"");
                    gone
                });
                ports.retain(|p| p.no == no); // the other one, if there is one, closes
                let (id, from) = (c.stable_id(), c.remote_address());
                if let Some(p) = ports.first() {
                    expect(p, &key, &theirs, of(from).into_iter().collect(), None);
                }
                let _ = lock(&sh.book).set(&key, |p| (p.last, p.last_s) = (v4(from), sh.clock.now()));
                let (left, gone) = tokio::sync::oneshot::channel::<()>();
                line = Some((id, c.clone(), gone));
                tell(&mut jobs, &c, today, &meet.nodes);
                let (sh, tx, k) = (sh.clone(), tx.clone(), key.clone());
                jobs.spawn(async move {
                    // nothing of the old line is left before the new one carries anything
                    if let Some(gone) = before {
                        let _ = gone.await;
                    }
                    if let (Ok((link, tcp)), Some(shown)) = (pipe::halves().await, quic::shown(&c)) {
                        if crate::remote::hex(&shown) == k {
                            let _on = Counted::new(&sh.lines);
                            (sh.inlet)(link, shown);
                            pipe::carry(&c, send, recv, tcp, || pipe::frames(&c)).await;
                        }
                    }
                    c.close(0u32.into(), b"");
                    drop(left);
                    let _ = tx.send(News::Over { id }).await;
                });
            }
            Some(News::Over { id }) => {
                if let Some((_, c, _)) = line.take_if(|(i, _, _)| *i == id) {
                    #[cfg(feature = "away-test")]
                    lock(&sh.stands).remove(&key);
                    // either end's address may have changed: this end's is asked for at once
                    if let Some(p) = ports.first() {
                        p.ask_anew();
                        asked = None;
                    }
                    if call.is_none() {
                        if let Some(p) = ports.first() {
                            expect(p, &key, &theirs, of(c.remote_address()).into_iter().collect(), Some(AFTER));
                        }
                    }
                    let _ = lock(&sh.book).set(&key, |p| p.last_s = sh.clock.now());
                }
            }
            None => {
                // a dead text: one last word in its place, and the question for it ends
                #[cfg(feature = "away-test")]
                if let Some(o) = &once {
                    if let Some(f) = o.fate().filter(|_| o.busy.load(std::sync::atomic::Ordering::SeqCst) == 0) {
                        let n = lock(&sh.book).next(&key, sh.clock.now(), 0);
                        let _ = lock(&sh.book).remove(&key);
                        let on_its_way = Counted::new(&sh.words);
                        let (sh, say) = (sh.clone(), f.say());
                        tokio::spawn(async move {
                            if let Ok(n) = n {
                                last_word(&sh, &p.secret, say, n).await;
                            }
                            drop(on_its_way);
                            self::rest(&sh).await;
                        });
                        return;
                    }
                }
                let d = day(sh.clock.now());
                if d != today {
                    say!("a new day: {d}");
                    let (m, t) = of_day(d);
                    before = Some(Before { theirs: std::mem::replace(&mut theirs, t), meet: std::mem::take(&mut meet), until: now + OVER });
                    (mine, today) = (m, d);
                    (near, choosing, walking, walks, next_walk) = (Vec::new(), None, false, 0, now);
                    (note, leaving) = (None, None);
                }
                if before.as_ref().map_or(false, |b| now >= b.until) {
                    // its library ends with it; when somebody has the lock, at the next turn
                    if let Ok(mut l) = sh.looks.try_lock() {
                        l.retain(|(d, _)| *d == today);
                        before = None;
                    }
                }
                if let Some(c) = &mut call {
                    let old = now.duration_since(c.began);
                    c.tale.port(ports[0].way().as_ref());
                    if now >= c.until {
                        rest.extend(search.take().map(|(_, s)| (s.ip(), s.began())));
                        call.take().into_iter().for_each(|c| c.over("the device was not reached: given up"));
                        ports.truncate(1);
                    } else {
                        // another port here is no help to a device whose own port changes, and would mislead its many
                        let tries = sh.many && c.ways.iter().all(|w| !w.kept);
                        let steady = ports[0].way().map_or(false, |w| w.kept);
                        rest.retain(|(_, t)| now.duration_since(*t) < many::REST);
                        let rested = |w: &&Way| rest.iter().all(|(ip, _)| *ip != w.ip);
                        if let Some(w) = c.ways.first().filter(|_| tries && steady && search.is_none()).filter(rested) {
                            search = Turn::take(&sh.turn).and_then(|t| Search::new(w, t, now).ok()).map(|s| (ports[0].no, s));
                            say!("search begins: {}", search.is_some());
                            if search.is_some() {
                                c.tale.step("search begun at");
                            }
                        }
                        if old >= RENEW && !c.renewed && !tries {
                            c.renewed = true;
                            if let Ok(p) = open(&mut made, ports[0].card) {
                                expect(&p, &key, &theirs, places(&c.ways), Some(CALL));
                                c.shy = Some(p.no);
                                ports.insert(0, p); // it speaks to the device below, before any note names it
                                asked = None;
                            }
                        }
                        if old >= SHY {
                            c.shy = None;
                        }
                        let w = mine.word(c.number);
                        // eight ports in all, each once, however often the note names them
                        let mut to: Vec<SocketAddrV4> = Vec::new();
                        c.ways.iter().flat_map(|w| w.places()).for_each(|a| if to.len() < super::record::PORTS && !to.contains(&a) { to.push(a) });
                        for a in to {
                            ports.iter().for_each(|p| if c.short(p.no, p.way().as_ref(), now) { p.door.send_short(a, &w) } else { p.door.send(a, &w) });
                        }
                    }
                }
                let mut way = ports[0].way();
                if round {
                    let changes = way.as_ref().map_or(false, |w| !w.kept);
                    if ports[0].card.is_none() && changes && past.is_none() && line.is_none() && now >= next_past {
                        past = way_out().and_then(|c| open(&mut made, Some(c)).ok()).map(|p| (p, now));
                        ask_past = now;
                        if past.is_none() {
                            next_past = now + ROUND_LATER;
                            lock(&sh.round).insert(key.clone(), Round::NoCard);
                        }
                    }
                    if let Some((p, began)) = past.take() {
                        if now >= ask_past {
                            ask_past = now + Duration::from_secs(2);
                            // before the meeting nodes are chosen, those near the place
                            let l = if meet.nodes.is_empty() { &near } else { &meet.nodes };
                            l.iter().take(PAST).for_each(|n| p.ask(*n, &theirs, heard));
                        }
                        match p.way() {
                            Some(w) if w.kept => {
                                say!("past the VPN: {w:?}");
                                if let Some(c) = &call {
                                    expect(&p, &key, &theirs, places(&c.ways), Some(CALL));
                                }
                                ports.insert(0, p);
                                if call.is_none() && line.is_none() {
                                    ports.truncate(1);
                                }
                                (way, asked) = (Some(w), Some(now));
                                lock(&sh.round).insert(key.clone(), Round::Past);
                            }
                            w if w.is_some() || now.duration_since(began) >= ROUND => {
                                let (what, wait) = if w.is_some() { (Round::NoHelp, ROUND_LATER) } else { (Round::Blocked, ROUND_AGAIN) };
                                say!("past the VPN: {what:?}");
                                next_past = now + wait;
                                lock(&sh.round).insert(key.clone(), what);
                            }
                            _ => past = Some((p, began)),
                        }
                    }
                    // the card went away, or the VPN now blocks it: the ordinary way again
                    if ports[0].card.is_some() && way.is_none() && line.is_none() && call.is_none() {
                        if lost.get_or_insert(now).elapsed() >= ROUND_AGAIN {
                            if let Ok(p) = open(&mut made, None) {
                                (ports, lost, asked) = (vec![p], None, None);
                            }
                        }
                    } else {
                        lost = None;
                    }
                }
                // a new socket asks all of them at once, then one after the other
                if way.is_none() && asked.is_none() {
                    meet.nodes.iter().for_each(|n| ports[0].ask(*n, &theirs, heard));
                }
                if asked.map_or(true, |t| now.duration_since(t) >= ASK_EVERY) {
                    asked = Some(now);
                    if let Some(n) = meet.next() {
                        ports[0].ask(n, &theirs, heard);
                    }
                    if let Some((n, b)) = before.as_mut().and_then(|b| Some((b.meet.next()?, b))) {
                        ports[0].ask(n, &b.theirs, heard);
                    }
                }
                if meet.worn() && !walking && choosing.is_none() && now >= next_walk {
                    // where the lookup doesn't work it is tried less and less often, every 5 minutes in the end
                    walks = (walks + 1).min(10);
                    next_walk = now + Duration::from_secs(u64::from(walks) * 30);
                    walking = true;
                    let (sh, tx, at, place) = (sh.clone(), tx.clone(), today, theirs.place());
                    jobs.spawn(async move {
                        let _ = tx.send(News::Near(at, look(&sh, at).await.near(place).await)).await;
                    });
                }
                if choosing.map_or(false, |t| now.duration_since(t) >= super::gate::PATIENCE) {
                    choosing = None;
                    let l = choose(&near, &answered);
                    if l.len() >= 3 {
                        walks = 0;
                        meet.renew(l);
                        // a socket that was opened before there were nodes to ask asks them all now
                        if ports[0].way().is_none() {
                            asked = None;
                        }
                        let _ = lock(&sh.book).set(&key, |p| (p.meet, p.meet_day) = (meet.nodes.clone(), today));
                        line.iter().for_each(|(_, c, _)| tell(&mut jobs, c, today, &meet.nodes));
                    }
                }
                let stale = |w: &Way| note.as_ref().map_or(true, |(o, t)| t.old(now, sh.clock.now()) || o.ip != w.ip || o.kept != w.kept || (w.kept && o.ports != w.ports));
                wrote.retain(|t| t.elapsed() < Duration::from_secs(3600));
                let paced = wrote.len() < NOTES || wrote.last().map_or(true, |t| t.elapsed() >= NOTES_THEN);
                if let Some(w) = way.filter(|w| paced && leaving.is_none() && stale(w)) {
                    wrote.push(now);
                    leaving = Some(w.clone());
                    let (sh, tx, keys, k) = (sh.clone(), tx.clone(), mine.clone(), key.clone());
                    jobs.spawn(async move {
                        let l = look(&sh, keys.day).await;
                        let n = lock(&sh.book).next(&k, sh.clock.now(), 0);
                        let sealed = n.and_then(|n| Ok((n, keys.seal(&Note { say: Say::Here, ways: vec![w] }, n)?)));
                        let good = if let Ok((n, b)) = sealed { l.leave(&keys, &b, n).await.is_ok() } else { false };
                        if !good {
                            // a number in the network above ours, after a backup: the next one goes above it
                            if let Some((n, _)) = l.newer(&keys, sh.clock.now()).await {
                                let _ = lock(&sh.book).next(&k, sh.clock.now(), n);
                            }
                            tokio::time::sleep(Duration::from_secs(5)).await;
                        }
                        let _ = tx.send(News::Left(keys.day, good)).await;
                    });
                }
            }
        }
        while jobs.try_join_next().is_some() {}
    }
}

fn v4(a: SocketAddr) -> Option<SocketAddrV4> { if let SocketAddr::V4(a) = a { Some(a) } else { None } }
fn of(a: SocketAddr) -> Option<super::gate::Place> { v4(a).map(|a| super::gate::Place { ip: *a.ip(), port: Some(a.port()) }) }

/// Tells the device where the two meet next, and on which day.
fn tell(jobs: &mut JoinSet<()>, c: &quinn::Connection, today: i64, nodes: &[SocketAddrV4]) {
    let c = c.clone();
    let b: Vec<u8> = today.to_be_bytes().into_iter().chain(nodes.iter().flat_map(|n| [&n.ip().octets()[..], &n.port().to_be_bytes()].concat())).collect();
    jobs.spawn(async move {
        if let Ok(mut s) = c.open_uni().await {
            let _ = s.write_all(&b).await;
            let _ = s.finish();
            let _ = s.stopped().await;
        }
    });
}

/// Takes the device's handshakes, each only so long, and side by side: somebody else at the device's address may begin some
/// and say nothing more.
async fn accept(no: u32, end: quinn::Endpoint, door: Arc<super::gate::Door>, key: String, tx: mpsc::Sender<News>) {
    let mut all: JoinSet<()> = JoinSet::new();
    while let Some(i) = end.accept().await {
        while all.try_join_next().is_some() {}
        if all.len() > gate::GUESTS || !door.who(i.remote_address()).contains(&key) {
            i.ignore();
            continue;
        }
        let tx = tx.clone();
        all.spawn(async move {
            let shake = async {
                let c = i.await.ok()?;
                let (send, recv) = c.accept_bi().await.ok()?;
                Some(News::Line { no, c, send, recv })
            };
            if let Ok(Some(n)) = tokio::time::timeout(quic::SHAKE, shake).await {
                let _ = tx.send(n).await;
            }
        });
    }
}

#[cfg(test)]
#[path = "home_tests.rs"]
mod tests;

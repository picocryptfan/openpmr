//! The wrapper in front of QUIC. Every packet that arrives is looked at here first, and only one kind reaches QUIC: a
//! packet from an address that a sealed note, or a line that stands, has named. The answer of a lookup node that was
//! asked goes to the question's code, a word of the pair's to the call's. Everything else is dropped, without an answer.
//! Nothing goes out to any other address either.
use super::record::{Keys, WORD};
use super::{lock, Allowed};
use quinn::udp::{RecvMeta, Transmit};
use quinn::{AsyncUdpSocket, Runtime, TokioRuntime, UdpPoller};
use std::collections::HashMap;
use std::io::{self, IoSliceMut};
use std::net::{Ipv4Addr, SocketAddr, SocketAddrV4};
use std::pin::Pin;
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::{Arc, Mutex};
use std::task::{ready, Context, Poll};
use std::time::{Duration, Instant};
use tokio::sync::mpsc;

/// Callers at most, those with a line included.
pub const GUESTS: usize = 16;
/// Questions open at a time, and how long a node may take to answer.
const ASKED: usize = 256;
pub const PATIENCE: Duration = Duration::from_secs(4);
/// The biggest answer looked at: a note, eight nodes and a token come to under 1 kB.
const ANSWER: usize = 1500;
/// What the call's code has not read yet, at most.
const EVENTS: usize = 128;
/// WSAENETRESET: at the next read Windows says that a packet sent before passed its last router, as every short one does.
const NET_RESET: i32 = 10052;
/// So many such errors with nothing between them, not even an empty read, are the socket's own.
const FAULTS: u32 = 1000;
/// How many routers a short packet passes: the home's own, and a second one behind it. It ends at the next, in the
/// provider's network, long before the other end's router.
pub(super) const SHORT: u32 = 3;

#[derive(Debug, PartialEq, Eq)]
pub enum Event {
    Answer { from: SocketAddrV4, no: u32, bytes: Vec<u8> },
    /// A word of the pair `key`, with its call's number.
    Word { key: String, from: SocketAddrV4, number: i64 },
}

/// Where a pair's other end may send from.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Place {
    pub ip: Ipv4Addr,
    /// None while the other end's network changes the port with every destination: then the address alone must match.
    pub port: Option<u16>,
}
impl Place {
    fn has(&self, a: SocketAddr) -> bool { a.ip() == self.ip && self.port.map_or(true, |p| p == a.port()) }
}

struct Guest {
    key: String,
    words: Arc<Keys>,
    places: Vec<Place>,
    /// None while its line stands.
    until: Option<Instant>,
    heard: Option<Instant>,
}
impl Guest {
    fn in_time(&self, now: Instant) -> bool { self.until.map_or(true, |t| now < t) }
}

#[derive(Default)]
struct Table {
    guests: Vec<Guest>,
    asked: HashMap<SocketAddr, (u32, Instant)>,
    dropped: u64,
}

#[derive(Debug, PartialEq, Eq)]
enum Verdict {
    Quic,
    Tell(Event),
    Drop,
}

impl Table {
    /// One look at the table a packet.
    /// `heard` is set by a word alone: anybody can make up a packet with QUIC's bit and the other end's address.
    fn judge(&mut self, from: SocketAddr, b: &[u8], now: Instant) -> Verdict {
        let SocketAddr::V4(v4) = from else { return Verdict::Drop };
        if b.first() == Some(&b'd') {
            if let Some((no, until)) = self.asked.get(&from).copied() {
                if now < until && b.len() <= ANSWER && super::question::read(b, no).is_some() {
                    self.asked.remove(&from); // one answer a question
                    return Verdict::Tell(Event::Answer { from: v4, no, bytes: b.to_vec() });
                }
            }
        }
        let mut here = self.guests.iter_mut().filter(|g| g.in_time(now) && g.places.iter().any(|p| p.has(from))).peekable();
        if here.peek().is_none() {
            return Verdict::Drop;
        }
        // QUIC sets this bit in every packet (neither end greases it, quic.rs)
        if b.first().map_or(false, |x| x & 0x40 != 0) {
            return Verdict::Quic;
        }
        if b.len() == WORD {
            // two devices may share an address, never the words
            for g in here {
                if let Some(number) = g.words.is_word(b) {
                    g.heard = Some(now);
                    return Verdict::Tell(Event::Word { key: g.key.clone(), from: v4, number });
                }
            }
        }
        Verdict::Drop
    }
    fn may_send(&self, to: SocketAddr, now: Instant) -> bool {
        self.asked.contains_key(&to) || self.guests.iter().any(|g| g.in_time(now) && g.places.iter().any(|p| p.has(to)))
    }
}

/// One socket of this road, and who may speak through it.
pub struct Door {
    inner: Arc<dyn AsyncUdpSocket>,
    /// The same socket, for what goes out past QUIC.
    raw: std::net::UdpSocket,
    /// How many routers a packet may pass, as the system set it.
    full: u32,
    table: Mutex<Table>,
    events: mpsc::Sender<Event>,
    /// Errors passed over since the last read that was none.
    faults: AtomicU32,
}
impl std::fmt::Debug for Door {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { f.write_str("Door") }
}

/// A socket at a port the system picks. `card`: it sends by that network card and no other way (near.rs).
pub fn socket(_: &Allowed, card: Option<u32>) -> io::Result<std::net::UdpSocket> {
    let at = if cfg!(test) && std::env::var_os("FAR_LAB").is_none() { Ipv4Addr::LOCALHOST } else { Ipv4Addr::UNSPECIFIED };
    let s = std::net::UdpSocket::bind((at, 0))?;
    if let Some(c) = card {
        crate::near::keep_to(&s, c)?;
    }
    s.set_nonblocking(true)?;
    Ok(s)
}

impl Door {
    #[cfg(test)]
    pub fn open(ok: &Allowed) -> io::Result<(Arc<Door>, mpsc::Receiver<Event>)> { Door::around(socket(ok, None)?) }
    pub fn around(s: std::net::UdpSocket) -> io::Result<(Arc<Door>, mpsc::Receiver<Event>)> {
        let (raw, full) = (s.try_clone()?, s.ttl()?);
        let (events, rx) = mpsc::channel(EVENTS);
        Ok((Arc::new(Door { inner: TokioRuntime.wrap_udp_socket(s)?, raw, full, table: Mutex::default(), events, faults: AtomicU32::new(0) }), rx))
    }

    /// Lets the pair's other end in from `places` for `life`, or for as long as its line stands (None). False when 16
    /// others are there.
    pub fn expect(&self, key: &str, words: &Arc<Keys>, places: Vec<Place>, life: Option<Duration>) -> bool {
        let now = Instant::now();
        let mut t = lock(&self.table);
        let heard = t.guests.iter().find(|g| g.key == key).and_then(|g| g.heard);
        t.guests.retain(|g| g.key != key && g.in_time(now));
        if t.guests.len() >= GUESTS {
            return false;
        }
        t.guests.push(Guest { key: key.into(), words: words.clone(), places, until: life.map(|l| now + l), heard });
        true
    }
    /// From here on the pair's other end is a stranger like any other.
    pub fn forget(&self, key: &str) { lock(&self.table).guests.retain(|g| g.key != key) }
    /// The pairs that may send from this address.
    pub fn who(&self, from: SocketAddr) -> Vec<String> {
        let now = Instant::now();
        lock(&self.table).guests.iter().filter(|g| g.in_time(now) && g.places.iter().any(|p| p.has(from))).map(|g| g.key.clone()).collect()
    }
    /// How long ago the pair's other end last said a word.
    pub fn quiet(&self, key: &str) -> Option<Duration> { lock(&self.table).guests.iter().find(|g| g.key == key)?.heard.map(|t| t.elapsed()) }
    pub fn dropped(&self) -> u64 { lock(&self.table).dropped }

    /// Asks a lookup node, and lets its one answer in.
    pub fn ask(&self, node: SocketAddrV4, no: u32, b: &[u8]) {
        let now = Instant::now();
        {
            let mut t = lock(&self.table);
            t.asked.retain(|_, (_, until)| now < *until);
            if t.asked.len() >= ASKED {
                return;
            }
            t.asked.insert(node.into(), (no, now + PATIENCE));
        }
        self.send(node, b);
    }
    /// One packet past QUIC. A lost one is like any lost packet.
    pub fn send(&self, to: SocketAddrV4, b: &[u8]) {
        if lock(&self.table).may_send(to.into(), Instant::now()) {
            let _ = self.raw.send_to(b, to);
        }
    }
    /// The same, but the packet opens this end's router and never gets to the other one: a router that lets strangers in
    /// gives its port away to a packet that comes before its own end has spoken. Each road has one worker thread, so no
    /// packet of QUIC's goes out in between.
    pub fn send_short(&self, to: SocketAddrV4, b: &[u8]) {
        if self.raw.set_ttl(SHORT).is_ok() {
            self.send(to, b);
        }
        let _ = self.raw.set_ttl(self.full);
    }

    /// Sorts what one read brought: a buffer may hold several packets of `stride` bytes from one address, the last one
    /// maybe shorter. What QUIC may read moves to the front; the rest is gone when this returns.
    fn sort(&self, buf: &mut [u8], m: &mut RecvMeta) -> bool {
        let now = Instant::now();
        let stride = m.stride.max(1);
        let (mut kept, mut at) = (0, 0);
        let len = m.len.min(buf.len());
        let mut t = lock(&self.table);
        while at < len {
            let end = (at + stride).min(len);
            match t.judge(m.addr, &buf[at..end], now) {
                Verdict::Quic => {
                    buf.copy_within(at..end, kept);
                    kept += end - at;
                }
                Verdict::Tell(e) => drop(self.events.try_send(e)), // full: the sender says it again
                Verdict::Drop => t.dropped += 1,
            }
            at = end;
        }
        m.len = kept;
        kept > 0
    }
}

impl AsyncUdpSocket for Door {
    fn create_io_poller(self: Arc<Self>) -> Pin<Box<dyn UdpPoller>> { self.inner.clone().create_io_poller() }
    fn try_send(&self, t: &Transmit) -> io::Result<()> {
        if !lock(&self.table).may_send(t.destination, Instant::now()) {
            return Ok(()); // QUIC takes it for lost
        }
        self.inner.try_send(t)
    }
    fn poll_recv(&self, cx: &mut Context, bufs: &mut [IoSliceMut<'_>], meta: &mut [RecvMeta]) -> Poll<io::Result<usize>> {
        // a flood gives the other tasks their turn after so many reads
        for _ in 0..32 {
            let r = self.inner.poll_recv(cx, bufs, meta);
            let n = match r {
                // about one packet sent before, not about this socket: QUIC would take the second for its end
                Poll::Ready(Err(e)) if e.kind() == io::ErrorKind::ConnectionReset || e.raw_os_error() == Some(NET_RESET) => {
                    if self.faults.fetch_add(1, Ordering::Relaxed) < FAULTS {
                        continue;
                    }
                    // one that stays; by its own name QUIC would read on and on without a pause
                    return Poll::Ready(Err(io::Error::other(e)));
                }
                r => {
                    self.faults.store(0, Ordering::Relaxed);
                    ready!(r)?
                }
            };
            let mut kept = 0;
            for i in 0..n {
                if self.sort(&mut bufs[i], &mut meta[i]) {
                    bufs.swap(kept, i);
                    meta.swap(kept, i);
                    kept += 1;
                }
            }
            if kept > 0 {
                return Poll::Ready(Ok(kept));
            }
        }
        cx.waker().wake_by_ref();
        Poll::Pending
    }
    fn local_addr(&self) -> io::Result<SocketAddr> { self.inner.local_addr() }
    fn max_transmit_segments(&self) -> usize { self.inner.max_transmit_segments() }
    fn max_receive_segments(&self) -> usize { self.inner.max_receive_segments() }
    fn may_fragment(&self) -> bool { self.inner.may_fragment() }
}

#[cfg(test)]
#[path = "gate_tests.rs"]
mod tests;

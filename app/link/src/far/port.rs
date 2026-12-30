//! One socket of a pair, with its gate, its QUIC end and what the lookup nodes said of its outside address. A pair has
//! sockets of its own, so nobody else's packets, not even another paired device's, are let in at it.
use super::gate::{Door, Event, Place};
use super::question::{self, Answer, Told};
use super::record::{Keys, Way};
use super::lock;
use std::collections::HashMap;
use std::io;
use std::net::SocketAddrV4;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
use tokio::sync::mpsc;
use tokio::task::JoinSet;

/// What a socket brings to its pair's task. `no` tells the sockets apart.
pub enum Got {
    Answer { no: u32, from: SocketAddrV4, a: Answer },
    Word { no: u32, from: SocketAddrV4, number: i64 },
}

pub struct Port {
    pub no: u32,
    /// The network card it is held to, round a VPN.
    pub card: Option<u32>,
    pub door: Arc<Door>,
    pub end: quinn::Endpoint,
    pub told: Mutex<Told>,
    /// Ends with the port.
    pub tasks: JoinSet<()>,
}

impl Port {
    pub fn open(s: std::net::UdpSocket, no: u32, tell: mpsc::Sender<Got>, quic: impl FnOnce(&Arc<Door>) -> io::Result<quinn::Endpoint>) -> io::Result<Port> {
        let (door, mut events) = Door::around(s)?;
        let end = quic(&door)?;
        let mut tasks = JoinSet::new();
        tasks.spawn(async move {
            while let Some(e) = events.recv().await {
                let g = match e {
                    Event::Answer { from, no: q, bytes } => question::read(&bytes, q).map(|a| Got::Answer { no, from, a }),
                    Event::Word { from, number, .. } => Some(Got::Word { no, from, number }),
                };
                if let Some(g) = g {
                    if tell.send(g).await.is_err() {
                        return;
                    }
                }
            }
        });
        Ok(Port { no, card: None, door, end, told: Mutex::default(), tasks })
    }
    /// Is there a note above `heard` at the place of these keys? Nothing in the question is the same on another day: its
    /// number is a new random one each time, and the rest follows from the day's keys.
    pub fn ask(&self, node: SocketAddrV4, of: &Keys, heard: i64) {
        let Ok(q) = super::random().map(u32::from_be_bytes) else { return };
        self.door.ask(node, q, &question::ask(&of.marks, of.place().as_bytes(), of.above(heard), q));
    }
    pub fn heard(&self, from: SocketAddrV4, a: &Answer) {
        if let Some(me) = a.me {
            lock(&self.told).add(from, me, Instant::now());
        }
    }
    /// Its outside address may be another one by now: what the nodes said before counts no more.
    pub fn ask_anew(&self) { *lock(&self.told) = Told::default() }
    pub fn way(&self) -> Option<Way> { lock(&self.told).way(Instant::now()) }
}
impl Drop for Port {
    fn drop(&mut self) { self.end.close(0u32.into(), b""); }
}

/// Where the other end may send from, as its note says.
pub fn places(ways: &[Way]) -> Vec<Place> { ways.iter().map(|w| Place { ip: w.ip, port: w.kept.then(|| w.ports[0]) }).collect() }

pub fn expect(p: &Port, key: &str, words: &Arc<Keys>, l: Vec<Place>, life: Option<Duration>) {
    // a pair's own socket never holds sixteen others
    let _ = p.door.expect(key, words, l, life);
}

/// The nodes where a pair meets: how they answered.
#[derive(Default)]
pub struct Meet {
    pub nodes: Vec<SocketAddrV4>,
    /// Asked and not heard since; false alarms.
    silent: HashMap<SocketAddrV4, u8>,
    wrong: HashMap<SocketAddrV4, (u8, Instant)>,
    turn: usize,
}
pub const MEET: usize = 8;
/// A node that rang falsely twice is left out for so long, also when nodes are chosen anew.
const LIAR: Duration = Duration::from_secs(3600);

impl Meet {
    pub fn new(nodes: Vec<SocketAddrV4>) -> Meet { Meet { nodes, ..Meet::default() } }
    pub fn next(&mut self) -> Option<SocketAddrV4> {
        self.turn = (self.turn + 1) % self.nodes.len().max(1);
        let n = *self.nodes.get(self.turn)?;
        let s = self.silent.entry(n).or_default();
        *s = s.saturating_add(1); // one that is gone for good is asked for days
        Some(n)
    }
    pub fn answered(&mut self, n: SocketAddrV4) { self.silent.remove(&n); }
    /// Other nodes, and what is known of the false ones stays.
    pub fn renew(&mut self, nodes: Vec<SocketAddrV4>) { *self = Meet { nodes, wrong: std::mem::take(&mut self.wrong), ..Meet::default() } }
    /// This node said there is a newer note, and there was none. The second time it is left out.
    pub fn false_alarm(&mut self, n: SocketAddrV4) {
        let now = Instant::now();
        self.wrong.retain(|_, (_, t)| now.duration_since(*t) < LIAR);
        let w = self.wrong.entry(n).or_insert((0, now));
        *w = (w.0.saturating_add(1), now);
        self.nodes.retain(|x| self.wrong.get(x).map_or(true, |w| w.0 < 2));
    }
    pub fn honest(&self, n: &SocketAddrV4) -> bool { self.wrong.get(n).map_or(true, |(w, t)| *w < 2 || t.elapsed() >= LIAR) }
    /// Fewer than 3 of them still answer.
    pub fn worn(&self) -> bool { self.nodes.iter().filter(|n| self.silent.get(n).map_or(true, |s| *s < 3)).count() < 3 }
}

/// Eight of those that answered, nearest first, four of them nodes that say what address they see.
pub fn choose(near: &[SocketAddrV4], answered: &HashMap<SocketAddrV4, bool>) -> Vec<SocketAddrV4> {
    let l: Vec<SocketAddrV4> = near.iter().copied().filter(|n| answered.contains_key(n)).collect();
    let mut out: Vec<SocketAddrV4> = l.iter().copied().filter(|n| answered[n]).take(MEET / 2).collect();
    let rest: Vec<SocketAddrV4> = l.into_iter().filter(|n| !out.contains(n)).collect();
    out.extend(rest.into_iter().take(MEET - out.len()));
    out
}

//! Many ports: the way in when the device's network gives it another port for every address it talks to, as a phone's
//! hotspot does. The device opens 256 sockets towards the home's one port, and the home tries the ports of that one
//! address until a word lands on one of them (docs/reports/own-road.md, step 6). To a provider the home's words look like a short port scan
//! of a single address, so this has a switch of its own.
use super::record::{Keys, Way, WORD};
use super::Allowed;
use std::net::{Ipv4Addr, SocketAddr, SocketAddrV4};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::{Duration, Instant};
use tokio::sync::{mpsc, watch};
use tokio::task::JoinSet;

/// Off: the owner hasn't been asked yet. Off at both ends, so the device opens no 256 sockets that nobody looks for.
pub const MANY: bool = false;

pub fn on() -> bool {
    #[cfg(test)]
    if ON_HERE.get() || std::env::var_os("FAR_MANY").is_some() {
        return true;
    }
    #[cfg(feature = "away-test")]
    if ASKED.load(Ordering::Relaxed) {
        return true;
    }
    MANY
}
/// The option of the first test from away: set at home by its command, and at the device by the text (once.rs).
#[cfg(feature = "away-test")]
pub static ASKED: AtomicBool = AtomicBool::new(false);
#[cfg(test)]
thread_local! {
    pub(crate) static ON_HERE: std::cell::Cell<bool> = const { std::cell::Cell::new(false) };
}

/// The device's sockets.
pub const OPEN: usize = 256;
/// Each says its word again after this: a network forgets a port that is silent.
const AGAIN: Duration = Duration::from_secs(10);
/// The home's tries: so many, for so long, one each time.
pub const TRIES: usize = 3500;
pub const SEARCH: Duration = Duration::from_secs(35);
pub const PACE: Duration = Duration::from_millis(10);
/// An address that was searched in vain is not searched again for this long.
pub const REST: Duration = Duration::from_secs(60);

/// The home's one turn to search: whoever holds it searches, and no other device's search begins before it is dropped.
pub struct Turn(Arc<AtomicBool>);
impl Turn {
    pub fn take(of: &Arc<AtomicBool>) -> Option<Turn> { (!of.swap(true, Ordering::AcqRel)).then(|| Turn(of.clone())) }
}
impl Drop for Turn {
    fn drop(&mut self) { self.0.store(false, Ordering::Release) }
}

/// One search. It knows one address, and gives each of its ports out once.
pub struct Search {
    ip: Ipv4Addr,
    ports: std::vec::IntoIter<u16>,
    began: Instant,
    _turn: Turn,
}

impl Search {
    pub fn new(way: &Way, turn: Turn, now: Instant) -> std::io::Result<Search> {
        let seed = u64::from_ne_bytes(super::random()?);
        Ok(Search { ip: way.ip, ports: order(&way.ports, seed).into_iter(), began: now, _turn: turn })
    }
    pub fn ip(&self) -> Ipv4Addr { self.ip }
    pub fn began(&self) -> Instant { self.began }
    /// The next address to say a word to; None when the search is over.
    pub fn next(&mut self, now: Instant) -> Option<SocketAddrV4> {
        if now.duration_since(self.began) >= SEARCH {
            return None;
        }
        self.ports.next().map(|p| SocketAddrV4::new(self.ip, p))
    }
}

/// The ports to try, in order: first between the ones the note names and an eighth of their spread around them, every
/// second one anywhere when those lie close together (a network that deals out blocks, or counts up and has moved on),
/// then the rest.
fn order(named: &[u16], seed: u64) -> Vec<u16> {
    let mut dice = seed;
    let mut mixed = |mut l: Vec<u16>| {
        for i in (1..l.len()).rev() {
            // splitmix64: a good spread, no secret
            dice = dice.wrapping_add(0x9e37_79b9_7f4a_7c15);
            let mut z = dice;
            z = (z ^ (z >> 30)).wrapping_mul(0xbf58_476d_1ce4_e5b9);
            z = (z ^ (z >> 27)).wrapping_mul(0x94d0_49bb_1331_11eb);
            l.swap(i, ((z ^ (z >> 31)) % (i as u64 + 1)) as usize);
        }
        l
    };
    let mut any = mixed((1024..=u16::MAX).collect()).into_iter();
    let mut l = Vec::new();
    if let (Some(lo), Some(hi), true) = (named.iter().min(), named.iter().max(), named.len() > 2) {
        let m = ((hi - lo) / 8).max(512);
        for p in mixed((lo.saturating_sub(m).max(1024)..=hi.saturating_add(m)).collect()) {
            l.push(p);
            if hi - lo < 4096 {
                l.extend(any.next());
            }
        }
    }
    l.extend(any);
    let mut had = std::collections::HashSet::new();
    l.retain(|p| had.len() < TRIES && had.insert(*p));
    l
}

/// The device's socket that a word of the home's came to, and from where.
pub struct Hit(pub std::net::UdpSocket, pub SocketAddrV4);

/// Opens the device's sockets, as many as the system gives, each saying `word` to the home's address `to`, to the new one
/// at once when it changes. Whichever hears the home is told; the others close when what is returned is dropped.
pub fn open(ok: &Allowed, to: watch::Receiver<SocketAddrV4>, word: [u8; WORD], theirs: &Arc<Keys>, tell: mpsc::Sender<Hit>) -> JoinSet<()> {
    let mut all = JoinSet::new();
    for i in 0..OPEN {
        let Ok(s) = super::gate::socket(ok, None).and_then(tokio::net::UdpSocket::from_std) else { break };
        let (to, theirs, tell) = (to.clone(), theirs.clone(), tell.clone());
        all.spawn(async move {
            // not all in one burst
            tokio::time::sleep(Duration::from_millis(2 * i as u64)).await;
            if let Some(from) = listen(&s, to, &word, &theirs).await {
                if let Ok(s) = s.into_std() {
                    let _ = tell.send(Hit(s, from)).await;
                }
            }
        });
    }
    all
}

async fn listen(s: &tokio::net::UdpSocket, mut to: watch::Receiver<SocketAddrV4>, word: &[u8], theirs: &Keys) -> Option<SocketAddrV4> {
    loop {
        let home = *to.borrow_and_update();
        let _ = s.send_to(word, home).await;
        let heard = async {
            let mut b = [0; 2 * WORD];
            loop {
                // an error here is a router's "no such port": the next word may still land
                match s.recv_from(&mut b).await {
                    Ok((n, from)) if from == SocketAddr::V4(home) && theirs.is_word(&b[..n]).is_some() => return,
                    Ok(_) => {}
                    Err(_) => tokio::time::sleep(Duration::from_millis(50)).await,
                }
            }
        };
        tokio::select! {
            _ = heard => return Some(home),
            c = to.changed() => if c.is_err() { return None },
            _ = tokio::time::sleep(AGAIN) => {}
        }
    }
}

#[cfg(test)]
#[path = "many_tests.rs"]
mod tests;

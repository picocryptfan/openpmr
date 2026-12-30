//! This road's client of BitTorrent's public lookup network. It asks and leaves notes; it answers nobody, also when the
//! library turns into a server by itself, which it does after a quarter of an hour where strangers can reach it.
use super::{outside, record::Keys, Allowed};
use mainline::{async_dht::AsyncDht, Config, Dht, Id, MutableItem, RequestFilter, RequestSpecific, ServerSettings};
use std::io;
use std::net::{SocketAddr, SocketAddrV4};
use std::time::Duration;

/// First contacts of two open-source projects, asked for only while no node is known.
pub const NAMES: [(&str, u16); 2] = [("dht.libtorrent.org", 25401), ("dht.transmissionbt.com", 6881)];

#[derive(Clone, Debug)]
struct Nobody;
impl RequestFilter for Nobody {
    fn allow_request(&self, _: &RequestSpecific, _: SocketAddrV4) -> bool { false }
}

fn settings(first: Vec<SocketAddrV4>) -> Config {
    Config {
        bootstrap: Some(first), // never the library's own list
        port: Some(0),          // never 6881, which it takes unless told
        server_mode: false,
        server_settings: ServerSettings { filter: Box::new(Nobody), ..ServerSettings::default() },
        allow: outside, // of the addresses that strangers name, only those on the open internet are asked
        ..Config::default()
    }
}

pub struct Lookup(AsyncDht);
/// So many nodes start the library (`some`). It asks all it was started with again in every walk until it knows as many
/// others: each costs about 1 kB, and the answers of 180 at once are more than a socket holds.
pub const FIRST: usize = 16;
/// The first eight, and eight picked anew each time from all the others. The library lists those nearest to its own name
/// first, and a stranger can choose to be there: started with sixteen of one stranger's and nobody else, it would hear of
/// no others, and put them first in the book for the next day too.
pub fn some(l: &[SocketAddrV4]) -> Vec<SocketAddrV4> {
    let (first, rest) = l.split_at(l.len().min(FIRST / 2));
    let (mut out, mut rest) = (first.to_vec(), rest.to_vec());
    while out.len() < FIRST && !rest.is_empty() {
        let Ok(n) = super::random().map(u32::from_ne_bytes) else { break };
        out.push(rest.swap_remove(n as usize % rest.len()));
    }
    out
}
/// So many of the new nodes start the day's library, which asks them all again in every walk until it knows more.
const FRESH: usize = 16;

impl Lookup {
    /// `known`: nodes from earlier. With none, the two names.
    pub async fn start(_: &Allowed, known: &[SocketAddrV4]) -> io::Result<Lookup> {
        let mut first: Vec<SocketAddrV4> = known.iter().copied().filter(|a| outside(*a)).collect();
        if first.is_empty() {
            for n in NAMES {
                let found = tokio::time::timeout(Duration::from_secs(5), tokio::net::lookup_host(n)).await;
                first.extend(found.into_iter().flatten().flatten().filter_map(|a| if let SocketAddr::V4(a) = a { Some(a) } else { None }).filter(|a| outside(*a)));
            }
        }
        if first.is_empty() {
            // with an empty list the library would take in any stranger that asks it
            return Err(io::Error::new(io::ErrorKind::NotFound, "no lookup node is known"));
        }
        Ok(Lookup(Dht::new(settings(first))?.as_async()))
    }
    /// The same for a new day. The known nodes were asked for another day's place, from the same address perhaps. So they
    /// are asked for a place that means nothing, and only nodes that they name ever hear of today's. Where they name too
    /// few (a network of a few nodes), they have to do.
    pub async fn start_fresh(ok: &Allowed, known: &[SocketAddrV4]) -> io::Result<Lookup> {
        let known: Vec<SocketAddrV4> = known.iter().copied().filter(|a| outside(*a)).collect();
        let mut a = Lookup::start(ok, &some(&known)).await?;
        let up = |a: &Lookup| {
            let a = a.0.clone();
            async move { tokio::time::timeout(Duration::from_secs(8), a.bootstrapped()).await.unwrap_or(false) }
        };
        // those may all be gone by now: then all there are
        if !up(&a).await && known.len() > FIRST {
            a = Lookup::start(ok, &known).await?;
            up(&a).await;
        }
        let mut new: Vec<SocketAddrV4> = a.known().await.into_iter().filter(|n| !known.contains(n)).collect();
        if new.len() < super::port::MEET {
            return Ok(a);
        }
        new.truncate(FRESH);
        Ok(Lookup(Dht::new(settings(new))?.as_async()))
    }

    /// The nodes nearest to a place that answered, nearest first.
    pub async fn near(&self, place: Id) -> Vec<SocketAddrV4> {
        let mut l = self.0.get_closest_nodes(place).await.to_vec();
        l.sort_by_key(|n| *n.id().xor(&place).as_bytes());
        l.iter().map(|n| n.address()).filter(|a| outside(*a)).collect()
    }
    /// Signs the sealed note and leaves it with the nodes nearest to its place.
    pub async fn leave(&self, keys: &Keys, sealed: &[u8], number: i64) -> Result<(), String> {
        self.0.put_mutable(MutableItem::new(keys.sign.clone(), sealed, number, None), None).await.map(|_| ()).map_err(|e| e.to_string())
    }
    /// The first note above `above` that the library found and checked, with its number.
    pub async fn newer(&self, k: &Keys, above: i64) -> Option<(i64, Vec<u8>)> {
        use futures_core::Stream;
        let mut l = Box::pin(self.0.get_mutable(&k.public(), None, Some(k.above(above).max(0))));
        loop {
            let i = std::future::poll_fn(|cx| l.as_mut().poll_next(cx)).await?;
            if i.seq() > above {
                return Some((i.seq(), i.value().to_vec()));
            }
        }
    }
    /// The newest note from `heard` on: a newer one at once, the one with that very number only when the whole walk found no
    /// newer.
    pub async fn latest(&self, k: &Keys, heard: i64) -> Option<(i64, Vec<u8>)> {
        use futures_core::Stream;
        let mut l = Box::pin(self.0.get_mutable(&k.public(), None, Some(k.above(heard).saturating_sub(1).max(0))));
        let mut same = None;
        while let Some(i) = std::future::poll_fn(|cx| l.as_mut().poll_next(cx)).await {
            if i.seq() > heard {
                return Some((i.seq(), i.value().to_vec()));
            }
            if i.seq() == heard {
                same = Some((i.seq(), i.value().to_vec()));
            }
        }
        same
    }
    /// Nodes that answered lately, for the next start.
    pub async fn known(&self) -> Vec<SocketAddrV4> { self.0.to_bootstrap().await.iter().filter_map(|a| a.parse().ok()).filter(|a| outside(*a)).collect() }
}

#[cfg(test)]
#[path = "lookup_tests.rs"]
pub(crate) mod tests;

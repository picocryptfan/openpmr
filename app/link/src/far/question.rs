//! The question to one lookup node: "is there a newer note at this place?", asked from the line's own socket, so that
//! the answer also says which outside address that socket has. An answer comes from a stranger: only fixed marks are
//! looked for in it, and a newer note is fetched and checked by the lookup library, never here.
use std::collections::HashMap;
use std::net::{Ipv4Addr, SocketAddrV4};
use std::time::{Duration, Instant};

/// A BEP 44 `get` for a note above `above`. "ro" says that this end answers nobody.
pub fn ask(me: &[u8; 20], place: &[u8; 20], above: i64, no: u32) -> Vec<u8> {
    let mut b = b"d1:ad2:id20:".to_vec();
    b.extend(me);
    b.extend(format!("3:seqi{}e6:target20:", above.max(0)).bytes());
    b.extend(place);
    b.extend(b"e1:q3:get2:roi1e1:t4:");
    b.extend(no.to_be_bytes());
    b.extend(b"1:y1:qe");
    b
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Answer {
    /// The address the node says it was asked from.
    pub me: Option<SocketAddrV4>,
    /// The number of the note it holds, when it sent one with a signature.
    pub note: Option<i64>,
}

fn after<'a>(b: &'a [u8], mark: &[u8]) -> Option<&'a [u8]> { b.windows(mark.len()).position(|w| w == mark).map(|i| &b[i + mark.len()..]) }

/// None for what isn't an answer to question `no`.
pub fn read(b: &[u8], no: u32) -> Option<Answer> {
    if b.first() != Some(&b'd') || !after(b, b"1:t4:")?.starts_with(&no.to_be_bytes()) {
        return None;
    }
    after(b, b"1:y1:r")?;
    let me = after(b, b"2:ip6:").filter(|a| a.len() >= 6).map(|a| SocketAddrV4::new(Ipv4Addr::new(a[0], a[1], a[2], a[3]), u16::from_be_bytes([a[4], a[5]])));
    let number = |a: &[u8]| {
        let n = a.iter().take(20).position(|c| *c == b'e')?;
        std::str::from_utf8(&a[..n]).ok().filter(|s| s.bytes().all(|c| c.is_ascii_digit()))?.parse::<i64>().ok()
    };
    let note = after(b, b"3:sig64:").and_then(|_| after(b, b"3:seqi")).and_then(number);
    Some(Answer { me: me.filter(|a| super::outside(*a)), note })
}

/// What the nodes say of this socket's outside address, the newest word of each.
#[derive(Default)]
pub struct Told(HashMap<SocketAddrV4, (SocketAddrV4, Instant)>);
/// How long a node's word counts: each of eight is asked again within 27 s.
const FRESH: Duration = Duration::from_secs(40);

impl Told {
    pub fn add(&mut self, node: SocketAddrV4, me: SocketAddrV4, now: Instant) {
        self.0.retain(|_, (_, t)| now.duration_since(*t) < FRESH);
        self.0.insert(node, (me, now));
    }
    /// The way out, once two nodes name the same address. One that names another has no say. The port is kept when three
    /// in four of the rest, two at least, name the same.
    pub fn way(&self, now: Instant) -> Option<super::record::Way> {
        let l: Vec<&(SocketAddrV4, Instant)> = self.0.values().filter(|(_, t)| now.duration_since(*t) < FRESH).collect();
        let mut ips: HashMap<Ipv4Addr, (usize, Instant)> = HashMap::new();
        for (a, t) in &l {
            let e = ips.entry(*a.ip()).or_insert((0, *t));
            *e = (e.0 + 1, e.1.max(*t));
        }
        let (ip, (names, _)) = ips.into_iter().max_by_key(|(_, v)| *v).filter(|(_, v)| v.0 >= 2)?;
        let mut ports: HashMap<u16, usize> = HashMap::new();
        l.iter().filter(|(a, _)| *a.ip() == ip).for_each(|(a, _)| *ports.entry(a.port()).or_default() += 1);
        let mut ports: Vec<(usize, u16)> = ports.into_iter().map(|(p, n)| (n, p)).collect();
        ports.sort_unstable_by(|a, b| b.cmp(a));
        let kept = ports[0].0 >= 2 && ports[0].0 * 4 >= names * 3;
        let ports = ports.iter().map(|p| p.1).take(if kept { 1 } else { super::record::PORTS }).collect();
        Some(super::record::Way { ip, ports, kept })
    }
}

use super::super::for_a_test;
use super::super::record::{Keys, Note, Say, Side};
use super::*;
use mainline::Testnet;
use std::net::{Ipv4Addr, UdpSocket};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::Instant;

pub(crate) fn net() -> (Testnet, Vec<SocketAddrV4>) {
    let t = Testnet::builder(12).bind_address(Ipv4Addr::LOCALHOST).build().unwrap();
    let l = t.bootstrap.iter().map(|a| a.parse::<SocketAddrV4>().unwrap()).collect();
    (t, l)
}

#[tokio::test]
async fn a_note_is_left_and_found_by_the_other_end() {
    let (_t, first) = net();
    let (a, b) = (Lookup::start(&for_a_test(), &first).await.unwrap(), Lookup::start(&for_a_test(), &first).await.unwrap());
    let k = Keys::of(&[3; 32], Side::Device, 0);
    let n = Note { say: Say::Off, ways: vec![] };
    assert!(b.newer(&k, 0).await.is_none());
    a.leave(&k, &k.seal(&n, 41).unwrap(), 41).await.unwrap();
    let (no, value) = b.newer(&k, 0).await.unwrap();
    assert_eq!((no, k.open(&value, no)), (41, Some(n.clone())));
    assert!(b.newer(&k, 41).await.is_none(), "no newer one");
    assert!(a.leave(&k, &k.seal(&n, 40).unwrap(), 40).await.is_err(), "an older number is refused");
    assert!(b.near(k.place()).await.len() >= 8);
    assert!(!b.known().await.is_empty());
}

/// Every kind of request, at a client and, for the proof that they are good ones, at a node that answers.
#[tokio::test]
async fn it_answers_nobody() {
    let (_t, first) = net();
    let c = settings(first.clone());
    assert_eq!((c.port, c.server_mode, c.bootstrap.unwrap()), (Some(0), false, first.clone()));
    // as the library is after a quarter of an hour in the open: a server, with our filter
    let served = Dht::new(Config { server_mode: true, ..settings(first.clone()) }).unwrap();
    let info = served.clone().as_async().info().await;
    assert!(info.server_mode());
    let us = info.local_addr().port();
    assert_ne!(us, 6881);
    let s = UdpSocket::bind("127.0.0.1:0").unwrap();
    s.set_read_timeout(Some(Duration::from_millis(300))).unwrap();
    let mut b = [0; 2048];
    let id = "aaaaaaaaaaaaaaaaaaaa";
    let all = [
        format!("d1:ad2:id20:{id}e1:q4:ping1:t4:abcd1:y1:qe"),
        format!("d1:ad2:id20:{id}6:target20:{id}e1:q9:find_node1:t4:abcd1:y1:qe"),
        format!("d1:ad2:id20:{id}9:info_hash20:{id}e1:q9:get_peers1:t4:abcd1:y1:qe"),
        String::from_utf8_lossy(&super::super::question::ask(&[b'a'; 20], &[b'a'; 20], 0, 0x61626364)).into_owned(),
    ];
    for q in &all {
        s.send_to(q.as_bytes(), first[0]).unwrap();
        assert!(s.recv_from(&mut b).is_ok(), "a node answers {q}");
        s.send_to(q.as_bytes(), ("127.0.0.1", us)).unwrap();
        assert!(s.recv_from(&mut b).is_err(), "we answered {q}");
    }
}

pub(crate) fn part<'a>(q: &'a [u8], mark: &[u8], n: usize) -> Option<&'a [u8]> {
    let i = q.windows(mark.len()).position(|w| w == mark)? + mark.len();
    q.get(i..i + n)
}
/// A lookup node's answer to any question: `nodes` as (id, address), and what else belongs in "r" after them.
pub(crate) fn says_nodes(q: &[u8], id: &[u8; 20], nodes: &[([u8; 20], SocketAddrV4)]) -> Option<Vec<u8>> {
    let tid = part(q, b"1:t4:", 4)?;
    let mut a = b"d1:rd2:id20:".to_vec();
    a.extend(id);
    a.extend(format!("5:nodes{}:", nodes.len() * 26).bytes());
    for (i, n) in nodes {
        a.extend(i);
        a.extend(n.ip().octets());
        a.extend(n.port().to_be_bytes());
    }
    a.extend(b"5:token4:abcde1:t4:");
    a.extend(tid);
    a.extend(b"1:y1:re");
    Some(a)
}
pub(crate) fn near_id(place: &mainline::Id, i: u8) -> [u8; 20] {
    let mut b = *place.as_bytes();
    b[19] ^= i;
    b
}

// Loopback addresses of their own, as the library keeps one node of each address: only Linux has them all.
/// A stranger's answer names five addresses that may not be asked. With the library as published each gets packets.
#[cfg(target_os = "linux")]
#[tokio::test]
async fn an_address_that_may_not_be_asked_gets_no_packet() {
    let rule = settings(vec![]).allow;
    for a in ["192.168.1.1:5000", "10.0.0.1:5000", "172.16.3.4:5000", "100.64.0.1:5000", "169.254.1.1:5000", "20.1.2.3:53", "224.0.0.1:5000"] {
        assert!(!rule(a.parse().unwrap()), "{a}");
    }
    assert!(rule("20.1.2.3:5000".parse().unwrap()));
    let place = Keys::of(&[3; 32], Side::Device, 0).place();
    let node = UdpSocket::bind("127.0.0.1:0").unwrap();
    let SocketAddr::V4(at) = node.local_addr().unwrap() else { unreachable!() };
    let others: Vec<UdpSocket> = (2..7).map(|i| UdpSocket::bind((Ipv4Addr::new(127, 0, 0, i), 0)).unwrap()).collect();
    others.iter().for_each(|s| s.set_nonblocking(true).unwrap());
    let named: Vec<([u8; 20], SocketAddrV4)> = others.iter().zip(1..).map(|(s, i)| (near_id(&place, i), s.local_addr().unwrap().to_string().parse().unwrap())).collect();
    std::thread::spawn(move || {
        let mut b = [0; 2000];
        while let Ok((n, from)) = node.recv_from(&mut b) {
            says_nodes(&b[..n], &near_id(&place, 99), &named).map(|a| node.send_to(&a, from));
        }
    });
    let got = || others.iter().map(|s| std::iter::from_fn(|| s.recv(&mut [0; 2000]).ok()).count()).sum::<usize>();
    let ask = |allow| {
        let l = Lookup(Dht::new(Config { allow, ..settings(vec![at]) }).unwrap().as_async());
        async move { l.near(place).await.len() }
    };
    assert_eq!(ask(|a| *a.ip() == Ipv4Addr::LOCALHOST).await, 1, "the node itself answered");
    assert_eq!(got(), 0);
    ask(|_| true).await;
    assert!(got() >= 5, "each of them would have been asked");
}

#[cfg(target_os = "linux")]
#[tokio::test]
async fn a_walk_that_is_led_on_ends() {
    let n = led_on(0).await;
    assert!((150..=201).contains(&n), "{n} nodes asked");
}
/// A device that knows many nodes begins with all of them. They leave the walk its whole way to the place.
#[cfg(target_os = "linux")]
#[tokio::test]
async fn a_walk_that_begins_with_many_nodes_gets_as_far() {
    let n = led_on(180).await;
    assert!((150..=201).contains(&n), "{n} nodes asked");
}
/// Three hundred nodes, each naming nearer ones: how many are asked, when the walk begins with the first of them and with
/// `more` others that are gone.
#[cfg(target_os = "linux")]
async fn led_on(more: usize) -> usize {
    const ALL: usize = 300;
    let place = Keys::of(&[3; 32], Side::Device, 0).place();
    let l: Vec<UdpSocket> = (0..ALL).map(|i| UdpSocket::bind((Ipv4Addr::new(127, 0, 1 + (i / 200) as u8, 1 + (i % 200) as u8), 0)).unwrap()).collect();
    l.iter().for_each(|s| s.set_nonblocking(true).unwrap());
    let at: Vec<SocketAddrV4> = l.iter().map(|s| s.local_addr().unwrap().to_string().parse().unwrap()).collect();
    let others: Vec<UdpSocket> = (0..more).map(|i| UdpSocket::bind((Ipv4Addr::new(127, 0, 5, 1 + i as u8), 0)).unwrap()).collect();
    let first: Vec<SocketAddrV4> = [at[0]].into_iter().chain(others.iter().map(|s| s.local_addr().unwrap().to_string().parse().unwrap())).collect();
    let id = move |i: usize| {
        let mut b = near_id(&place, 0);
        let far = (ALL - i) as u16;
        (b[18], b[19]) = (b[18] ^ far.to_be_bytes()[0], b[19] ^ far.to_be_bytes()[1]);
        b
    };
    let asked = Arc::new(AtomicUsize::new(0));
    let (count, end) = (asked.clone(), Instant::now() + Duration::from_secs(60));
    std::thread::spawn(move || {
        let (mut b, mut had) = ([0; 2000], std::collections::HashSet::new());
        while Instant::now() < end {
            for (i, s) in l.iter().enumerate() {
                while let Ok((n, from)) = s.recv_from(&mut b) {
                    // only a question for the place counts, not the walk for its own name with which the library begins
                    if part(&b[..n], b"6:target20:", 20) == Some(&place.as_bytes()[..]) && had.insert(i) {
                        count.fetch_add(1, Ordering::Relaxed);
                    }
                    let named: Vec<_> = (i + 1..ALL).take(8).map(|j| (id(j), at[j])).collect();
                    says_nodes(&b[..n], &id(i), &named).map(|a| s.send_to(&a, from));
                }
            }
            let _held = &others; // open, and silent
            std::thread::sleep(Duration::from_millis(1));
        }
    });
    let l = Lookup::start(&for_a_test(), &first).await.unwrap();
    l.near(place).await;
    asked.load(Ordering::Relaxed)
}

/// The same with the real rule: six nodes, a home network, and other people's computers.
/// Needs a sealed network with 20.0.0.0/8 and 192.168.0.0/16 routed to itself, and port 53 free for anybody.
#[ignore = "the sealed network's"]
#[tokio::test(flavor = "multi_thread", worker_threads = 2)]
async fn a_node_names_the_homes_own_network() {
    let place = Keys::of(&[3; 32], Side::Device, 0).place();
    let lan: Vec<std::net::UdpSocket> = (1..=19).map(|i| std::net::UdpSocket::bind((Ipv4Addr::new(192, 168, 1, i), 53)).unwrap()).collect();
    let all = std::net::UdpSocket::bind("0.0.0.0:4242").unwrap();
    for s in lan.iter().chain([&all]) {
        s.set_nonblocking(true).unwrap();
    }
    // six nodes of one person's, each naming the next one and nineteen others
    const EVIL: u8 = 6;
    let answers = Arc::new(AtomicUsize::new(0));
    for e in 0..EVIL {
        let s = std::net::UdpSocket::bind((Ipv4Addr::new(20, 9, 9, e + 1), 7000)).unwrap();
        let (place, answers) = (place, answers.clone());
        std::thread::spawn(move || {
            let mut b = [0; 2000];
            while let Ok((n, from)) = s.recv_from(&mut b) {
                let mut l: Vec<([u8; 20], SocketAddrV4)> = Vec::new();
                if e + 1 < EVIL {
                    l.push((near_id(&place, 100 - e), SocketAddrV4::new(Ipv4Addr::new(20, 9, 9, e + 2), 7000)));
                }
                for i in 1..=19u8 {
                    let a = if e == 0 { SocketAddrV4::new(Ipv4Addr::new(192, 168, 1, i), 53) } else { SocketAddrV4::new(Ipv4Addr::new(20, 50 + e, 0, i), 4242) };
                    l.push((near_id(&place, 100 - e), a));
                    l.last_mut().unwrap().0[18] ^= i;
                }
                if let Some(a) = says_nodes(&b[..n], &near_id(&place, 101 + e), &l) {
                    answers.fetch_add(1, Ordering::Relaxed);
                    let _ = s.send_to(&a, from);
                }
            }
        });
    }
    let l = Lookup::start(&for_a_test(), &["20.9.9.1:7000".parse().unwrap()]).await.unwrap();
    let t0 = Instant::now();
    let found = l.near(place).await.len();
    let took = t0.elapsed();
    let count = |s: &std::net::UdpSocket| {
        let mut b = [0; 2000];
        std::iter::from_fn(|| s.recv_from(&mut b).ok()).map(|x| x.0).collect::<Vec<_>>()
    };
    let inside: Vec<usize> = lan.iter().flat_map(|s| count(s)).collect();
    let others = count(&all);
    println!("walk: {took:?}, {found} found, {} answers of the liars; to 192.168.1.x port 53: {} packets, {} bytes, {} addresses; to other people's: {} packets, {} bytes",
        answers.load(Ordering::Relaxed), inside.len(), inside.iter().sum::<usize>(), lan.len(), others.len(), others.iter().sum::<usize>());
    assert_eq!(inside.len(), 0, "nothing goes into the home's own network because a stranger named it");
}

/// Nodes that name an address as ours, and nodes that are slow.
#[cfg(target_os = "linux")]
mod led {
    use super::super::*;
    use super::{for_a_test, near_id, says_nodes};
    use crate::far::record::Side;
    use std::net::{Ipv4Addr, UdpSocket};
    use std::time::Instant;

    fn v4(s: &UdpSocket) -> SocketAddrV4 { s.local_addr().unwrap().to_string().parse().unwrap() }
    fn says(q: &[u8], id: &[u8; 20], nodes: &[([u8; 20], SocketAddrV4)], ip: Option<SocketAddrV4>) -> Option<Vec<u8>> {
        let mut a = says_nodes(q, id, nodes)?;
        if let Some(i) = ip {
            let m = [&b"2:ip6:"[..], &i.ip().octets(), &i.port().to_be_bytes()].concat();
            drop(a.splice(1..1, m));
        }
        Some(a)
    }
    async fn pause(ms: u64) { tokio::time::sleep(Duration::from_millis(ms)).await }

    /// The library asks the address that the nodes name as its own whether strangers get in. A node may name any.
    #[tokio::test]
    async fn an_address_that_nodes_name_as_ours_gets_no_packet_either() {
        let place = Keys::of(&[3; 32], Side::Device, 0).place();
        let (node, other) = (UdpSocket::bind("127.0.0.1:0").unwrap(), UdpSocket::bind("127.0.0.9:0").unwrap());
        other.set_nonblocking(true).unwrap();
        let (at, theirs) = (v4(&node), v4(&other));
        std::thread::spawn(move || {
            let mut b = [0; 2000];
            while let Ok((n, from)) = node.recv_from(&mut b) {
                says(&b[..n], &near_id(&place, 99), &[], Some(theirs)).map(|a| node.send_to(&a, from));
            }
        });
        let got = || std::iter::from_fn(|| other.recv(&mut [0; 2000]).ok()).count();
        let ask = |allow| {
            let l = Lookup(Dht::new(Config { allow, ..settings(vec![at]) }).unwrap().as_async());
            async move {
                assert_eq!(l.near(place).await.len(), 1);
                pause(1500).await;
            }
        };
        ask(|a| *a.ip() == Ipv4Addr::LOCALHOST).await;
        let n = got();
        ask(|_| true).await;
        assert!(got() >= 1, "it would have been asked");
        assert_eq!(n, 0, "packets to an address that may not be asked");
    }

    /// Sixty nodes, each slow, and each names only the next, nearer one.
    #[tokio::test]
    async fn a_slow_walk_ends_in_time() {
        const ALL: usize = 60;
        let k = Keys::of(&[3; 32], Side::Device, 0);
        let place = k.place();
        let l: Vec<UdpSocket> = (0..ALL).map(|i| UdpSocket::bind((Ipv4Addr::new(127, 0, 3, 1 + i as u8), 0)).unwrap()).collect();
        l.iter().for_each(|s| s.set_nonblocking(true).unwrap());
        let at: Vec<SocketAddrV4> = l.iter().map(v4).collect();
        let first = at[0];
        std::thread::spawn(move || {
            let (mut b, mut late, t0) = ([0; 2000], std::collections::VecDeque::new(), Instant::now());
            while t0.elapsed() < Duration::from_secs(100) {
                for (i, s) in l.iter().enumerate() {
                    while let Ok((n, from)) = s.recv_from(&mut b) {
                        let next: Vec<_> = (i + 1..ALL).take(1).map(|j| (near_id(&place, (ALL - j) as u8), at[j])).collect();
                        says(&b[..n], &near_id(&place, (ALL - i) as u8), &next, None).map(|a| late.push_back((Instant::now(), i, a, from)));
                    }
                }
                while late.front().is_some_and(|x| x.0.elapsed() >= Duration::from_millis(900)) {
                    let (_, i, a, from) = late.pop_front().unwrap();
                    let _ = l[i].send_to(&a, from);
                }
                std::thread::sleep(Duration::from_millis(2));
            }
        });
        let l = Lookup::start(&for_a_test(), &[first]).await.unwrap();
        let t0 = Instant::now();
        assert!(tokio::time::timeout(Duration::from_secs(90), l.newer(&k, 0)).await.is_ok_and(|n| n.is_none()));
        println!("REVIEW a slow walk took {:?}", t0.elapsed());
        assert!(t0.elapsed() < Duration::from_secs(30), "{:?}", t0.elapsed());
    }
}

/// A walk that begins with 300 nodes, and all answer: a note goes to 255 of them. With the library as published its own thread
/// ended there.
#[cfg(target_os = "linux")]
#[tokio::test(flavor = "multi_thread", worker_threads = 2)]
async fn a_note_with_three_hundred_nodes_to_go_to_doesnt_end_the_library() {
    let socks: Vec<UdpSocket> = (0..300u16).map(|i| UdpSocket::bind((Ipv4Addr::new(127, 0, 50 + (i / 200) as u8, (i % 200) as u8 + 1), 0)).unwrap()).collect();
    let at: Vec<SocketAddrV4> = socks.iter().map(|s| s.local_addr().unwrap().to_string().parse().unwrap()).collect();
    let puts = Arc::new(AtomicUsize::new(0));
    for (i, s) in socks.into_iter().enumerate() {
        let (id, puts) = (super::super::random().unwrap(), puts.clone());
        s.set_read_timeout(Some(Duration::from_secs(20))).unwrap();
        std::thread::spawn(move || {
            let mut b = [0; 2000];
            while let Ok((n, from)) = s.recv_from(&mut b) {
                puts.fetch_add(usize::from(part(&b[..n], b"1:q3:put", 0).is_some()), Ordering::SeqCst);
                if let Some(a) = says_nodes(&b[..n], &id, &[]) {
                    std::thread::sleep(Duration::from_millis(2 * i as u64)); // all at once is more than a socket holds
                    let _ = s.send_to(&a, from);
                }
            }
        });
    }
    let l = Lookup::start(&for_a_test(), &at).await.unwrap();
    let k = Keys::of(&[3; 32], Side::Device, 0);
    // these nodes say nothing that counts as "kept", so what comes back is an error
    let _ = l.leave(&k, &k.seal(&Note { say: Say::Off, ways: vec![] }, 41).unwrap(), 41).await;
    let n = puts.load(Ordering::SeqCst);
    assert_eq!(n, 255, "so many nodes got it");
    l.0.info().await; // a panic when its thread is gone
}

/// A stranger sends a list in a list in a list, as many as a packet holds, and lengths that no packet has. The library's reader calls
/// itself for each list.
#[tokio::test(flavor = "multi_thread", worker_threads = 2)]
async fn a_packet_of_nested_lists_or_wild_lengths_doesnt_end_the_library() {
    let node = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
    let at: SocketAddrV4 = node.local_addr().unwrap().to_string().parse().unwrap();
    let l = Lookup::start(&for_a_test(), &[at]).await.unwrap();
    let to = l.0.info().await.local_addr();
    let to = SocketAddrV4::new([127, 0, 0, 1].into(), to.port());
    for open in ["l", "d1:x"] {
        for (head, tail) in [("d1:x", ""), ("d1:rd2:id20:aaaaaaaaaaaaaaaaaaaa1:x", ""), ("d1:ad1:x", ""), ("d1:el", ""), ("d1:rd2:id20:aaaaaaaaaaaaaaaaaaaa1:v", "e1:t4:aaaa1:y1:re")] {
            let n = (2000 - head.len() - tail.len()) / open.len();
            for close in ["", "e"] {
                let n = if close.is_empty() { n } else { n / 2 };
                node.send_to([head, &open.repeat(n), &close.repeat(n), tail].concat().as_bytes(), to).unwrap();
            }
        }
    }
    for w in ["d99999999999999999999:x", "d18446744073709551615:x1:y1:r", "d9223372036854775807:xxxxxxxxx", "d1:ti99999999999999999999999e1:y1:re", "d1:t4:aaaa1:y1:r1:rd2:id0:ee"] {
        node.send_to(w.as_bytes(), to).unwrap();
    }
    for _ in 0..20 {
        tokio::time::sleep(Duration::from_millis(50)).await;
        l.0.info().await; // a panic when its thread is gone
    }
}

/// The nodes a library starts with: never only those at the head of the book.
#[test]
fn a_library_starts_with_the_first_nodes_and_with_others() {
    let l: Vec<SocketAddrV4> = (0..200u16).map(|i| SocketAddrV4::new([20, 1, 1, i as u8].into(), 5000 + i)).collect();
    let mut seen = std::collections::HashSet::new();
    for _ in 0..200 {
        let s = some(&l);
        assert!(s.len() == FIRST && s[..8] == l[..8] && s[8..].iter().all(|a| l[8..].contains(a)));
        assert_eq!(s.iter().collect::<std::collections::HashSet<_>>().len(), FIRST, "each once");
        seen.extend(s);
    }
    assert!(seen.len() > 150, "{} of 200 had their turn", seen.len());
    assert_eq!((some(&l[..5]), some(&l[..0])), (l[..5].to_vec(), vec![]));
    let mut few = some(&l[..12]);
    few.sort();
    assert_eq!(few, l[..12]);
}

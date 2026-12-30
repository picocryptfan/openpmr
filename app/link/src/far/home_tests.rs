// Both ends in this process, over a lookup network of the library's own on loopback, with the real link inside.
use super::super::book::{Pair, HOMES};
use super::super::device::{self, No};
use super::super::lookup::tests::{net, part};
use super::super::{clock, for_a_test, DAY, SKEW};
use super::super::tests::Dir;
use super::*;
use crate::remote::{Config, PairStore, Paired, Remote, Server};
use std::io::{Read, Write};

struct Two {
    home: Option<Home>,
    h: Dir,
    d: Dir,
    own: Own,
    pin: String,
    inlet: Inlet,
    _net: mainline::Testnet,
}

/// A home and a paired device that know the lookup network and not each other's address.
fn two(inlet: Inlet, away: bool) -> Two { two_with(inlet, away, |l| [l.clone(), l]) }
/// The same; `books`: what the home knows of the lookup network, and what the device does.
fn two_with(inlet: Inlet, away: bool, books: impl FnOnce(Vec<SocketAddrV4>) -> [Vec<SocketAddrV4>; 2]) -> Two {
    let (n, l) = net();
    let [known, his] = books(l);
    let (h, d) = (Dir::new(), Dir::new());
    let (home, own) = (Own::load(Some(&h.0)).unwrap(), Own::make().unwrap());
    let mut p = Pair::new(&own.pin()).unwrap();
    p.away = away;
    let mut b = Book::load(&h.0, DEVICES).unwrap();
    b.put(p.clone()).unwrap();
    b.keep_known(known.clone()).unwrap();
    b.set_stay(0, 0).unwrap();
    let mut b = Book::load(&d.0, HOMES).unwrap();
    b.put(Pair { key: home.pin(), ..p }).unwrap();
    b.keep_known(his).unwrap();
    let pin = home.pin();
    Two { home: Some(Home::start(for_a_test(), &h.0, home, inlet.clone()).unwrap()), inlet, h, d, own, pin, _net: n }
}
impl Two {
    fn call(&self) -> Result<device::Line, No> { device::call(&for_a_test(), &self.d.0, &self.pin, &self.own, Duration::ZERO) }
    fn pair(&self) -> Pair { Book::load(&self.d.0, HOMES).unwrap().get(&self.pin).unwrap().clone() }
}
fn echo() -> Inlet {
    Arc::new(|mut tcp, _| {
        std::thread::spawn(move || {
            let mut b = [0; 99];
            while let Ok(n @ 1..) = tcp.read(&mut b) {
                if tcp.write_all(&b[..n]).is_err() {
                    return;
                }
            }
        });
    })
}
fn says(l: &mut device::Line, w: &[u8]) -> bool {
    let t = l.tcp.as_mut().unwrap();
    t.set_read_timeout(Some(Duration::from_secs(5))).unwrap();
    let mut b = vec![0; w.len()];
    t.write_all(w).is_ok() && t.read_exact(&mut b).is_ok() && b == w
}

/// Sockets of a device whose port changes for every address: a stretch of ports at 127.0.0.1, and one at another address.
struct Street {
    t: Two,
    here: Vec<std::net::UdpSocket>,
    there: Vec<std::net::UdpSocket>,
}
const NAMED: [usize; 3] = [0, 40, 199];
impl Street {
    fn new() -> Street {
        let t = two(echo(), true);
        let street = |ip: &str| {
            let first = std::net::UdpSocket::bind((ip, 0)).unwrap().local_addr().unwrap().port().clamp(20000, 60000);
            let l: Vec<_> = (first..).filter_map(|p| std::net::UdpSocket::bind((ip, p)).ok()).take(200).collect();
            l.iter().for_each(|s| s.set_nonblocking(true).unwrap());
            l
        };
        Street { here: street("127.0.0.1"), there: street("127.0.0.2"), t }
    }
    /// Leaves the device's call: its port changes, and it names both addresses.
    fn calls(&self) {
        let way = |l: &[std::net::UdpSocket]| {
            let SocketAddr::V4(a) = l[0].local_addr().unwrap() else { unreachable!() };
            Way { ip: *a.ip(), ports: NAMED.iter().map(|i| l[*i].local_addr().unwrap().port()).collect(), kept: false }
        };
        let k = Keys::of(&self.t.pair().secret, Side::Device, day(clock()));
        let (n, known) = (clock(), Book::load(&self.t.d.0, HOMES).unwrap().known().to_vec());
        let b = k.seal(&Note { say: Say::Call, ways: vec![way(&self.here), way(&self.there)] }, n).unwrap();
        let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).enable_all().build().unwrap();
        rt.block_on(async { Lookup::start(&for_a_test(), &known).await.unwrap().leave(&k, &b, n).await.unwrap() });
    }
    /// How many of the ports that no note named got a word of the home's since the last look, at each address.
    fn tried(&self) -> (usize, usize) {
        let k = Keys::of(&self.t.pair().secret, Side::Home, day(clock()));
        let count = |l: &[std::net::UdpSocket]| {
            let one = |s: &std::net::UdpSocket| {
                let mut b = [0; 999];
                std::iter::from_fn(|| s.recv(&mut b).ok().map(|n| k.is_word(&b[..n]).is_some())).filter(|w| *w).count()
            };
            l.iter().enumerate().map(|(i, s)| (i, one(s))).filter(|(i, n)| !NAMED.contains(i) && *n > 0).count()
        };
        (count(&self.here), count(&self.there))
    }
    fn waits(&self, s: u64) -> usize {
        let (t0, mut n) = (Instant::now(), 0);
        while n < 5 && t0.elapsed() < Duration::from_secs(s) {
            std::thread::sleep(Duration::from_millis(100));
            n += self.tried().0;
        }
        n
    }
}

/// The search of many.rs from outside: only with its switch, at one address only, and over when any of the presses returns.
#[test]
fn a_search_keeps_to_one_address_and_ends_with_every_press() {
    many::ON_HERE.set(true);
    for press in ["remove", "cut", "tick", "sharing"] {
        let mut s = Street::new();
        s.calls();
        assert!(s.waits(25) >= 5, "{press}: the home looks for a port");
        let h = s.t.home.as_mut().unwrap();
        match press {
            "remove" => h.end(&s.t.own.pin(), Say::Removed).unwrap(),
            "cut" => h.end(&s.t.own.pin(), Say::Cut).unwrap(),
            "tick" => h.away(&s.t.own.pin(), false).unwrap(),
            _ => h.stop(Some(Say::Off)),
        }
        assert_eq!(s.tried().1, 0, "the second address in the note is never searched");
        std::thread::sleep(Duration::from_millis(1500));
        assert_eq!(s.tried(), (0, 0), "{press}: not a word after it");
    }
}

#[test]
fn switched_off_nothing_is_searched() {
    let s = Street::new();
    s.calls();
    let named = &s.here[NAMED[0]];
    let t0 = Instant::now();
    while named.peek(&mut [0; 99]).is_err() {
        assert!(t0.elapsed() < Duration::from_secs(25), "the call is heard");
        std::thread::sleep(Duration::from_millis(50));
    }
    assert_eq!(s.waits(4), 0);
}

/// The home's program has gone, and nobody hears the call: it goes out again, under a new number.
#[test]
fn a_call_nobody_hears_goes_out_again() {
    let mut t = two(echo(), true);
    t.home = None;
    let t = Arc::new(t);
    let t2 = t.clone();
    let _call = std::thread::spawn(move || t2.call().is_ok());
    let sent = |after: i64| {
        let t0 = Instant::now();
        loop {
            if let Some(n) = Some(t.pair().sent).filter(|n| *n > after) {
                return (n, Instant::now());
            }
            assert!(t0.elapsed() < Duration::from_secs(25), "no call after {after}");
            std::thread::sleep(Duration::from_millis(100));
        }
    };
    let (n, at) = sent(0);
    let (_, again) = sent(n);
    assert!((11..25).contains(&again.duration_since(at).as_secs()));
}

/// The same device calls while its old line still stands: when the new one is handed to the link, the old one is over.
#[test]
fn the_old_line_is_gone_before_the_new_one_carries_anything() {
    let old: Arc<Mutex<Vec<TcpStream>>> = Arc::default();
    let seen: Arc<Mutex<Vec<bool>>> = Arc::default();
    let (o, s, talk) = (old.clone(), seen.clone(), echo());
    // what still carries something when the next line is handed over
    let (count, left): (Arc<std::sync::OnceLock<Arc<AtomicUsize>>>, Arc<Mutex<Vec<usize>>>) = Default::default();
    let (c, w) = (count.clone(), left.clone());
    let t = two(
        Arc::new(move |tcp, key| {
            let mut l = lock(&o);
            // this line is counted already, and nothing else is
            lock(&w).extend(c.get().map(|n| n.load(Ordering::Acquire)));
            // an end of file, not "nothing yet"
            lock(&s).extend(l.iter().map(|x| x.set_nonblocking(true).is_ok() && matches!(x.peek(&mut [0; 1]), Ok(0))));
            l.push(tcp.try_clone().unwrap());
            drop(l);
            talk(tcp, key);
        }),
        true,
    );
    assert!(count.set(t.home.as_ref().unwrap().sh.lines.clone()).is_ok());
    let mut a = t.call().unwrap();
    assert!(says(&mut a, b"one"));
    // the echo's own socket shares the flag that the look above sets, so nothing more is asked of the first line
    let mut b = t.call().unwrap();
    assert!(says(&mut b, b"two"));
    assert_eq!(*lock(&seen), [true]);
    assert_eq!(*lock(&left), [1, 1]);
}

/// A call that read the home's note and ended before it had a line: the next one gets the same note again.
#[test]
fn a_note_read_by_a_call_that_ended_still_counts() {
    let t = two(echo(), true);
    let known = Book::load(&t.d.0, HOMES).unwrap().known().to_vec();
    let public = Keys::of(&t.pair().secret, Side::Home, day(clock()));
    let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
    rt.block_on(async {
        let l = Lookup::start(&for_a_test(), &known).await.unwrap();
        let t0 = Instant::now();
        let n = loop {
            if let Some((n, _)) = l.latest(&public, 0).await {
                break n;
            }
            assert!(t0.elapsed() < Duration::from_secs(20));
            tokio::time::sleep(Duration::from_millis(300)).await;
        };
        assert!(l.newer(&public, n).await.is_none());
        assert_eq!(l.latest(&public, n).await.map(|x| x.0), Some(n));
        assert!(l.latest(&public, n + 1).await.is_none(), "an older one never");
    });
}

/// A line, and the home's end of it. The home has it only once the device has said something.
fn both(t: &Two, at: &Mutex<Vec<TcpStream>>) -> (device::Line, TcpStream) {
    let mut l = t.call().unwrap();
    l.tcp.as_mut().unwrap().write_all(b"hello").unwrap();
    let t0 = Instant::now();
    loop {
        if let Some(x) = lock(at).pop() {
            return (l, x);
        }
        assert!(t0.elapsed() < Duration::from_secs(5));
        std::thread::sleep(Duration::from_millis(5));
    }
}

#[test]
fn the_app_closes_and_its_last_word_gets_out() {
    let at: Arc<Mutex<Vec<TcpStream>>> = Arc::default();
    let a = at.clone();
    let mut t = two(Arc::new(move |tcp, _| lock(&a).push(tcp)), true);
    let (mut l, mut link) = both(&t, &at);
    // the link's last word and its end, and the app closes in the same moment
    link.write_all(b"closing").unwrap();
    drop(link);
    let t0 = Instant::now();
    t.home = None;
    assert!(t0.elapsed() < LAST + Duration::from_millis(500));
    let s = l.tcp.as_mut().unwrap();
    s.set_read_timeout(Some(Duration::from_secs(5))).unwrap();
    let mut b = [0; 7];
    assert!(s.read_exact(&mut b).is_ok() && &b == b"closing");
}

#[test]
fn a_link_that_never_ends_doesnt_hold_the_app_open() {
    let at: Arc<Mutex<Vec<TcpStream>>> = Arc::default();
    let a = at.clone();
    let mut t = two(Arc::new(move |tcp, _| lock(&a).push(tcp)), true);
    let _both = both(&t, &at);
    let t0 = Instant::now();
    t.home = None;
    assert!(t0.elapsed() < LAST + Duration::from_millis(500));
    // sharing off waits for nothing
    let mut t = two(echo(), true);
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"on"));
    let t0 = Instant::now();
    t.home.as_mut().unwrap().stop(Some(Say::Off));
    assert!(t0.elapsed() < Duration::from_millis(400));
}

#[test]
fn the_tick_round_the_vpn_is_off_until_set_and_stays() {
    let mut t = two(echo(), true);
    let round = |t: &Two| Book::load(&t.h.0, DEVICES).unwrap().round();
    let h = t.home.as_ref().unwrap();
    assert!(!round(&t) && h.round(&t.own.pin()).is_none());
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"before"));
    h.go_round(false).unwrap();
    assert!(says(&mut l, b"as it was"));
    h.go_round(true).unwrap();
    assert!(!says(&mut l, b"after"), "the line comes back by the new way");
    assert!(round(&t));
    t.home = None;
    assert!(round(&t));
    assert!(Book::load(&t.h.0, DEVICES).unwrap().pairs()[0].away, "and the other tick is as it was");
}

/// The disk takes nothing: the lines past the VPN end all the same, and nothing is begun in their place.
#[cfg(unix)]
#[test]
fn the_tick_round_goes_off_on_a_full_disk_too() {
    use std::os::unix::fs::PermissionsExt;
    let t = two(echo(), true);
    let h = t.home.as_ref().unwrap();
    h.go_round(true).unwrap();
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"round"));
    let may = |m| std::fs::set_permissions(&t.h.0, std::fs::Permissions::from_mode(m)).unwrap();
    may(0o500);
    let r = h.go_round(false);
    let after = says(&mut l, b"after");
    may(0o700);
    assert!(r.is_err() && !after);
}

#[test]
fn a_call_a_line_and_a_removal() {
    let mut t = two(echo(), true);
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"hello"));
    // the home chooses the nodes some 5 s after its start, and tells them on the line that stands
    let t0 = Instant::now();
    while t.pair().meet.len() < 3 && t0.elapsed() < Duration::from_secs(12) {
        std::thread::sleep(Duration::from_millis(100));
    }
    drop(l);
    let p = t.pair();
    assert!(p.meet.len() >= 3 && p.last.is_some(), "the home told where to meet: {}", p.meet.len());
    let mut l = t.call().unwrap(); // the second time, with what is known
    assert!(says(&mut l, b"again"));
    let h = t.home.as_ref().unwrap();
    h.end(&t.own.pin(), Say::Removed).unwrap();
    assert!(!says(&mut l, b"after"), "the line is over when the press returns");
    let b = std::fs::read_to_string(t.h.0.join(DEVICES)).unwrap();
    assert!(!b.contains("secret"), "and the secret is gone");
    drop(l);
    assert_eq!(t.call().map(|_| ()), Err(No::Said(Say::Removed)), "its last word");
    t.home.take().unwrap().stop(None);
    assert!(t.home.is_none());
}

#[test]
fn without_the_tick_nothing_answers() {
    let t = two(echo(), false);
    assert_eq!(lock(&t.home.as_ref().unwrap().pairs).len(), 0);
    let began = Instant::now();
    assert_eq!(t.call().map(|_| ()), Err(No::Line));
    assert!(began.elapsed() >= CALL);
}

/// The link of remote.rs inside the line: a listed device says hello, and can't be paired here.
#[test]
fn the_link_runs_inside_and_pairs_nobody() {
    let h = Dir::new();
    let mut store = PairStore::load(None).unwrap();
    let own = Own::make().unwrap();
    store.add(Paired { key_hash: own.pin(), name: "tablet".into(), level: crate::hub::Level::Listen, paired_s: 1, seen_s: 0, cut: false }).unwrap();
    let cfg = Config { store: Some(Arc::new(Mutex::new(store))), ..Config::new(Some(h.0.clone()), "127.0.0.1:0".parse().unwrap()) };
    let s = Server::start(Arc::new(Mutex::new(None)), cfg).unwrap();
    s.new_code().unwrap();
    let code = s.code().0.unwrap().0;
    let inlet = s.from_away();
    let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
    // one half to the home's link, as home.rs does it, the other to a plain copy in place of QUIC
    let line = |shown: &Own| -> TcpStream {
        let (link, tcp) = rt.block_on(pipe::halves()).unwrap();
        inlet(link, crate::remote::unhex(&shown.pin()).unwrap().try_into().unwrap());
        let tcp = tcp.into_std().unwrap();
        tcp.set_nonblocking(false).unwrap();
        tcp
    };
    let mut r = Remote::over(line(&own), Some(&s.pin()), &own).unwrap();
    assert_eq!(r.hello().unwrap().why, "no radio", "known, and only the radio is missing");
    let mut r = Remote::over(line(&own), Some(&s.pin()), &own).unwrap();
    assert!(r.pair(&code, "x").is_err(), "pairing with the right code");
    let x = Own::make().unwrap();
    assert!(Remote::over(line(&own), None, &x).and_then(|mut r| r.pair(&code, "x")).is_err(), "a stranger's key with the right code");
    // the inner key must be the outer one, also when both are on the list
    let two = Own::make().unwrap();
    assert!(Remote::over(line(&two), Some(&s.pin()), &own).and_then(|mut r| r.hello()).is_err());
    assert_eq!(s.code().0.unwrap().0, code, "none of it used up a try");
}

/// A lookup node of the test's own, asked first of all: it learns the home's port, as every node does.
fn node(t: &mut Two, answers: impl Fn(&[u8]) -> Option<Vec<u8>> + Send + 'static) -> Arc<Mutex<Vec<(SocketAddrV4, Instant)>>> {
    let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
    let SocketAddr::V4(at) = s.local_addr().unwrap() else { unreachable!() };
    let asked: Arc<Mutex<Vec<(SocketAddrV4, Instant)>>> = Arc::default();
    let l = asked.clone();
    std::thread::spawn(move || {
        let mut b = [0; 2000];
        while let Ok((n, SocketAddr::V4(from))) = s.recv_from(&mut b) {
            lock(&l).push((from, Instant::now()));
            if let Some(a) = answers(&b[..n]) {
                let _ = s.send_to(&a, from);
            }
        }
    });
    t.home.take().unwrap().stop(None);
    let mut b = Book::load(&t.h.0, DEVICES).unwrap();
    let meet: Vec<SocketAddrV4> = std::iter::once(at).chain(b.known().iter().copied().take(3)).collect();
    b.set(&t.own.pin(), |p| (p.meet, p.meet_day) = (meet, day(clock()))).unwrap();
    t.home = Some(Home::start(for_a_test(), &t.h.0, Own::load(Some(&t.h.0)).unwrap(), t.inlet.clone()).unwrap());
    asked
}

#[test]
fn a_node_that_rings_for_nothing_is_asked_no_more() {
    let mut t = two(echo(), true);
    // "there is a newer note", with a signature that nobody here checks, to every question
    let asked = node(&mut t, |q| {
        let no = q.windows(5).position(|w| w == b"1:t4:")? + 5;
        let mut a = b"d1:rd2:id20:aaaaaaaaaaaaaaaaaaaa3:seqi9000000000000e3:sig64:".to_vec();
        a.extend([1; 64]);
        a.extend(b"e1:t4:");
        a.extend(q.get(no..no + 4)?);
        a.extend(b"1:y1:re");
        Some(a)
    });
    // each of four is asked every 13 s: the second alarm by then, and nothing in the two rounds after it
    std::thread::sleep(Duration::from_secs(16));
    let n = lock(&asked).len();
    assert!((2..=4).contains(&n), "{n} questions");
    std::thread::sleep(Duration::from_secs(28));
    assert_eq!(lock(&asked).len(), n, "out after two false alarms");
}

#[test]
fn a_call_gets_through_a_flood() {
    use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::Relaxed};
    let mut t = two(echo(), true);
    let asked = node(&mut t, |_| None);
    while lock(&asked).is_empty() {
        std::thread::sleep(Duration::from_millis(10));
    }
    let port = lock(&asked)[0].0;
    let (stop, sent) = (Arc::new(AtomicBool::new(false)), Arc::new(AtomicU64::new(0)));
    let (s2, n2) = (stop.clone(), sent.clone());
    let flood = std::thread::spawn(move || {
        let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
        let mut dice = super::super::far_tests_dice(5);
        while !s2.load(Relaxed) {
            for i in 0..200u32 {
                let mut b = dice.bytes(40 + i as usize * 6);
                b[0] = [0xc3, 0x45, b'd', b[0]][i as usize % 4];
                n2.fetch_add(u64::from(s.send_to(&b, port).is_ok()), Relaxed);
            }
            std::thread::sleep(Duration::from_millis(10));
        }
    });
    let mut l = t.call().expect("a line in the flood");
    let at_line = sent.load(Relaxed);
    let t0 = Instant::now();
    assert!((0..100).all(|_| says(&mut l, b"through")));
    let took = t0.elapsed();
    stop.store(true, Relaxed);
    flood.join().unwrap();
    println!("{at_line} packets of the flood before the line, {} in all, 100 echoes in {took:?}", sent.load(Relaxed));
    assert!(at_line > 5_000 && took < Duration::from_secs(10), "{at_line}, {took:?}");
    let SocketAddr::V4(h) = l.home else { unreachable!() };
    assert_eq!(h, port, "the flooded port itself has the line");
}

use std::net::Ipv4Addr;

/// Leaves a call of the device's that says `ways`.
fn leaves(t: &Two, ways: Vec<Way>, n: i64) {
    let k = Keys::of(&t.pair().secret, Side::Device, day(clock()));
    let known = Book::load(&t.d.0, HOMES).unwrap().known().to_vec();
    let b = k.seal(&Note { say: Say::Call, ways }, n).unwrap();
    let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).enable_all().build().unwrap();
    rt.block_on(async { Lookup::start(&for_a_test(), &known).await.unwrap().leave(&k, &b, n).await.unwrap() });
    rt.shutdown_background();
}
fn some(ip: [u8; 4], n: usize) -> Vec<std::net::UdpSocket> {
    (0..n).map(|_| { let s = std::net::UdpSocket::bind((Ipv4Addr::from(ip), 0)).unwrap(); s.set_nonblocking(true).unwrap(); s }).collect()
}
fn ports_of(l: &[std::net::UdpSocket]) -> Vec<u16> { l.iter().map(|s| s.local_addr().unwrap().port()).collect() }
fn drain(l: &[std::net::UdpSocket]) -> usize {
    let mut b = [0; 999];
    l.iter().map(|s| std::iter::from_fn(|| s.recv(&mut b).ok()).count()).sum()
}

/// What a paired device, or its thief, can have the home send to somebody else.
#[test]
fn a_call_that_names_one_address_three_times_gets_no_more_words() {
    let t = two(echo(), true);
    let v = some([127, 0, 0, 2], 8);
    let w = Way { ip: [127, 0, 0, 2].into(), ports: ports_of(&v), kept: false };
    leaves(&t, vec![w.clone(), w.clone(), w], clock());
    let t0 = Instant::now();
    while drain(&v) == 0 {
        assert!(t0.elapsed() < Duration::from_secs(30));
        std::thread::sleep(Duration::from_millis(20));
    }
    let began = Instant::now();
    let (mut most, mut all) = (0, 0);
    while began.elapsed() < Duration::from_secs(12) {
        std::thread::sleep(Duration::from_secs(1));
        let n = drain(&v);
        (most, all) = (most.max(n), all + n);
    }
    println!("victim: {all} packets of 48 bytes for one call, {most} in the worst second");
    assert!(most <= 72, "no more than one way's eight ports from two sockets, 4 times a second: {most}");
}

/// Two addresses in turn: is each really left alone for a minute after its search?
#[test]
fn two_addresses_in_turn_each_get_their_rest() {
    many::ON_HERE.set(true);
    let s = Street::new();
    let way = |l: &[std::net::UdpSocket]| {
        let SocketAddr::V4(a) = l[0].local_addr().unwrap() else { unreachable!() };
        Way { ip: *a.ip(), ports: NAMED.iter().map(|i| l[*i].local_addr().unwrap().port()).collect(), kept: false }
    };
    let wait = |here: bool| {
        let (t0, mut n) = (Instant::now(), 0);
        while n < 5 && t0.elapsed() < Duration::from_secs(20) {
            std::thread::sleep(Duration::from_millis(100));
            let (a, b) = s.tried();
            n += if here { a } else { b };
        }
        n
    };
    leaves(&s.t, vec![way(&s.here)], clock());
    let a = wait(true);
    let first = Instant::now();
    leaves(&s.t, vec![way(&s.there)], clock());
    let b = wait(false);
    leaves(&s.t, vec![way(&s.here)], clock());
    let c = wait(true);
    println!("in turn: {a} ports of A, {b} of B, then {c} of A again, {:?} after A's search began", first.elapsed());
    assert!(a >= 5 && b >= 5);
    assert!(c < 5 || first.elapsed() > many::REST, "A was searched again within its minute");
}

/// Four meeting nodes that say an address, two of them another one than the other two.
#[test]
fn two_nodes_that_name_another_address_dont_keep_the_home_writing() {
    let mut t = two(echo(), true);
    t.home.take().unwrap().stop(None);
    let mut meet = Vec::new();
    for i in 0..4u8 {
        let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
        let SocketAddr::V4(at) = s.local_addr().unwrap() else { unreachable!() };
        meet.push(at);
        std::thread::spawn(move || {
            let mut b = [0; 2000];
            while let Ok((n, from)) = s.recv_from(&mut b) {
                let Some(tid) = part(&b[..n], b"1:t4:", 4) else { continue };
                let mut a = b"d2:ip6:".to_vec();
                a.extend(if i % 2 == 0 { [20, 1, 1, 1] } else { [20, 2, 2, 2] });
                a.extend(5000u16.to_be_bytes());
                a.extend(b"1:rd2:id20:aaaaaaaaaaaaaaaaaaaae1:t4:");
                a.extend(tid);
                a.extend(b"1:y1:re");
                let _ = s.send_to(&a, from);
            }
        });
    }
    let who = t.own.pin();
    Book::load(&t.h.0, DEVICES).unwrap().set(&who, |p| (p.meet, p.meet_day) = (meet, day(clock()))).unwrap();
    t.home = Some(Home::start(for_a_test(), &t.h.0, Own::load(Some(&t.h.0)).unwrap(), t.inlet.clone()).unwrap());
    let sent = || Book::load(&t.h.0, DEVICES).unwrap().get(&who).unwrap().sent;
    std::thread::sleep(Duration::from_secs(8));
    let (mut last, mut notes, t0) = (sent(), 0, Instant::now());
    while t0.elapsed() < Duration::from_secs(60) {
        std::thread::sleep(Duration::from_millis(100));
        let n = sent();
        notes += usize::from(n != last);
        last = n;
    }
    println!("notes: {notes} in a minute that nothing changed in");
    assert!(notes <= 6, "{notes} notes in a minute");
}

/// A node that kept the home's "sharing is off" while the network has the newer "I am here".
#[test]
fn an_old_last_word_beside_the_newer_note_doesnt_count() {
    let t = two(echo(), true);
    let k = Keys::of(&t.pair().secret, Side::Home, day(clock()));
    let real = Book::load(&t.d.0, HOMES).unwrap().known().to_vec();
    let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).enable_all().build().unwrap();
    let newest = rt.block_on(async {
        let l = Lookup::start(&for_a_test(), &real).await.unwrap();
        let t0 = Instant::now();
        loop {
            if let Some((n, _)) = l.latest(&k, 0).await {
                break n;
            }
            assert!(t0.elapsed() < Duration::from_secs(20));
            tokio::time::sleep(Duration::from_millis(300)).await;
        }
    });
    let old = newest - 500;
    let v = k.seal(&Note { say: Say::Off, ways: vec![] }, old).unwrap();
    let item = mainline::MutableItem::new(k.sign.clone(), &v, old, None);
    let (key, sig) = (k.public(), *item.signature());
    let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
    let SocketAddr::V4(at) = s.local_addr().unwrap() else { unreachable!() };
    std::thread::spawn(move || {
        let mut b = [0; 2000];
        while let Ok((n, from)) = s.recv_from(&mut b) {
            let Some(tid) = part(&b[..n], b"1:t4:", 4) else { continue };
            let mut a = b"d1:rd2:id20:bbbbbbbbbbbbbbbbbbbb1:k32:".to_vec();
            a.extend(key);
            a.extend(format!("5:nodes0:3:seqi{old}e3:sig64:").bytes());
            a.extend(sig);
            a.extend(format!("5:token4:abcd1:v{}:", v.len()).bytes());
            a.extend(&v);
            a.extend(b"e1:t4:");
            a.extend(tid);
            a.extend(b"1:y1:re");
            let _ = s.send_to(&a, from);
        }
    });
    let mut b = Book::load(&t.d.0, HOMES).unwrap();
    b.keep_known([at]).unwrap();
    let r = t.call().map(|_| ());
    println!("old word: number {old} beside {newest}: {r:?}, heard {}", t.pair().heard);
    assert!(r.is_ok(), "the home is there and says so: {r:?}");
}

/// A device's secret with another device's key.
#[test]
fn another_devices_secret_opens_nothing() {
    let t = two(echo(), true);
    let other = Own::make().unwrap();
    // the other one is on the list and ticked as well
    let h = t.home.as_ref().unwrap();
    h.paired(&other.pin()).unwrap();
    h.away(&other.pin(), true).unwrap();
    let r = device::call(&for_a_test(), &t.d.0, &t.pin, &other, Duration::ZERO);
    let through = r.map(|mut l| says(&mut l, b"hello")).unwrap_or(false);
    println!("other key: through {through}");
    assert!(!through);
}

/// Somebody at the device's address, without a key, who begins sixteen handshakes and says nothing more.
#[tokio::test(flavor = "multi_thread", worker_threads = 2)]
async fn silent_strangers_at_the_devices_address_dont_hold_the_door() {
    use quinn::AsyncUdpSocket;
    let (h, d) = (Own::make().unwrap(), Own::make().unwrap());
    let k = Arc::new(Keys::of(&[1; 32], Side::Home, 0));
    let (hall, _events) = gate::Door::open(&for_a_test()).unwrap();
    let at = hall.local_addr().unwrap();
    let home_at = vec![gate::Place { ip: [127, 0, 0, 1].into(), port: Some(at.port()) }];
    hall.expect("d", &k, vec![gate::Place { ip: [127, 0, 0, 1].into(), port: None }], None);
    let pin: [u8; 32] = crate::remote::unhex(&h.pin()).unwrap().try_into().unwrap();
    let listed = d.pin();
    let home = quic::at_home(&for_a_test(), &hall, &h, Arc::new(move |k| k == listed)).unwrap();
    let (tx, mut rx) = mpsc::channel(64);
    let task = tokio::spawn(accept(1, home.clone(), hall.clone(), "d".into(), tx));
    // their sockets may say something to the home, and nothing that comes back is let in: silent after the first message
    let mut kept = Vec::new();
    for _ in 0..16 {
        let (door, ev) = gate::Door::open(&for_a_test()).unwrap();
        door.ask(v4(at).unwrap(), 1, b"x");
        let (e, c) = quic::away(&for_a_test(), &door, &Own::make().unwrap(), pin).unwrap();
        let go = e.connect_with(c, at, "home").unwrap();
        kept.push((door, ev, e, go));
    }
    tokio::time::sleep(Duration::from_millis(100)).await;
    let (door, _ev) = gate::Door::open(&for_a_test()).unwrap();
    door.expect("h", &k, home_at, None);
    let (e, c) = quic::away(&for_a_test(), &door, &d, pin).unwrap();
    let t0 = Instant::now();
    let mut tries = 0;
    let mut open = None;
    while open.is_none() && t0.elapsed() < Duration::from_secs(50) {
        tries += 1;
        if let Ok(c) = quic::greet(&e, &c, at).await {
            open = c.open_bi().await.ok().map(|s| (c, s));
            // the home sees a stream when something comes on it
            if let Some((_, (s, _))) = &mut open {
                s.write_all(b"x").await.unwrap();
            }
        }
    }
    let line = tokio::time::timeout(Duration::from_secs(5), rx.recv()).await.ok().flatten().is_some();
    println!("held door: the device was in {line} after {:?}, {tries} tries", t0.elapsed());
    task.abort();
    drop(kept);
    assert!(line && t0.elapsed() < Duration::from_secs(5));
}

/// Midnight at both ends, 10 s after the home's start, with four meeting nodes of ours that write down what they are asked.
#[test]
fn over_midnight_the_line_stands_and_the_old_nodes_hear_nothing_of_the_new_place() {
    let off = DAY - clock().rem_euclid(DAY) - 10;
    SKEW.set(off);
    let d = day(clock() + off);
    let mut t = two(echo(), true);
    t.home.take().unwrap().stop(None);
    let asked: Arc<Mutex<Vec<(Vec<u8>, Vec<u8>)>>> = Arc::default();
    // four real ones too, which hold the notes
    let mut meet = Book::load(&t.h.0, DEVICES).unwrap().known()[..4].to_vec();
    for _ in 0..4 {
        let s = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
        let SocketAddr::V4(at) = s.local_addr().unwrap() else { unreachable!() };
        meet.push(at);
        let asked = asked.clone();
        std::thread::spawn(move || {
            let mut b = [0; 2000];
            while let Ok((n, from)) = s.recv_from(&mut b) {
                let q = &b[..n];
                let (Some(tid), Some(id), Some(to), SocketAddr::V4(f)) = (part(q, b"1:t4:", 4), part(q, b"2:id20:", 20), part(q, b"6:target20:", 20), from) else { continue };
                lock(&asked).push((id.to_vec(), to.to_vec()));
                let a = [&b"d2:ip6:"[..], &f.ip().octets(), &f.port().to_be_bytes(), b"1:rd2:id20:aaaaaaaaaaaaaaaaaaaae1:t4:", tid, b"1:y1:re"].concat();
                let _ = s.send_to(&a, from);
            }
        });
    }
    let who = t.own.pin();
    Book::load(&t.h.0, DEVICES).unwrap().set(&who, |p| (p.meet, p.meet_day) = (meet, d)).unwrap();
    t.home = Some(Home::start(for_a_test(), &t.h.0, Own::load(Some(&t.h.0)).unwrap(), t.inlet.clone()).unwrap());
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"before"));
    let t0 = Instant::now();
    let there = |dir: &Dir, name: &str, key: &str| Book::load(&dir.0, name).unwrap().get(key).unwrap().meet_day == d + 1;
    while !(there(&t.h, DEVICES, &who) && there(&t.d, HOMES, &t.pin)) {
        assert!(t0.elapsed() < Duration::from_secs(60), "the two never got nodes for the new day");
        assert!(says(&mut l, b"in between"), "the line stands over midnight");
        std::thread::sleep(Duration::from_millis(200));
    }
    drop(l);
    // a home that was started on the new day finds the device by it alone
    t.home.take().unwrap().stop(None);
    let _ = Book::load(&t.d.0, HOMES).unwrap().set(&t.pin, |p| p.last = None);
    let _ = Book::load(&t.h.0, DEVICES).unwrap().set(&who, |p| p.last = None);
    t.home = Some(Home::start(for_a_test(), &t.h.0, Own::load(Some(&t.h.0)).unwrap(), t.inlet.clone()).unwrap());
    let before = lock(&asked).len();
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"after"));
    let k = [Side::Home, Side::Device].map(|s| Keys::of(&t.pair().secret, s, d));
    let l = lock(&asked);
    assert!(l.len() > 4 && l.len() == before, "asked nothing on the new day: {before}, {}", l.len());
    for (id, to) in l.iter() {
        assert!(k.iter().any(|k| *id == k.marks && *to == k.place().as_bytes()), "only the old day's place, by the old day's name");
    }
}

/// The device's clock is on another day than the home's.
#[test]
fn a_clock_that_is_hours_wrong_finds_the_home_and_one_that_is_days_wrong_doesnt() {
    let s = clock().rem_euclid(DAY);
    std::thread::scope(|x| {
        for (off, right) in [(-s - 3 * 3600, true), (DAY - s + 3 * 3600, true), (-3 * DAY, false)] {
            x.spawn(move || {
                let t = two(echo(), true);
                SKEW.set(off);
                let t0 = Instant::now();
                match t.call() {
                    Ok(mut l) => assert!(right && says(&mut l, b"hello"), "{off}"),
                    Err(e) => assert!(!right && e == No::Line, "{off}: {e:?} after {:?}", t0.elapsed()),
                }
                println!("clock {off} s off: {:?}", t0.elapsed());
            });
        }
    });
}

/// The last word may take 5 s, and the program's worker lives on for it: the search must not.
#[test]
fn a_search_ends_with_sharing_off_while_the_last_word_waits() {
    many::ON_HERE.set(true);
    let mut s = Street::new();
    s.calls();
    assert!(s.waits(25) >= 5, "the home looks for a port");
    let h = s.t.home.as_mut().unwrap();
    let sh = h.sh.clone();
    let held = sh.looks.blocking_lock(); // no last word gets out while this is held
    h.stop(Some(Say::Off));
    s.tried();
    std::thread::sleep(Duration::from_millis(1500));
    assert_eq!(s.tried(), (0, 0), "not a word after it");
    drop(held);
}

/// Nobody may connect from away any more: the lookup nodes hear nothing more of this computer either.
#[test]
fn the_last_tick_off_ends_the_lookup_library() {
    let t = two(echo(), true);
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"hello"));
    let h = t.home.as_ref().unwrap();
    assert!(!h.sh.looks.blocking_lock().is_empty());
    h.away(&t.own.pin(), false).unwrap();
    let t0 = Instant::now();
    while t0.elapsed() < Duration::from_secs(20) && !h.sh.looks.blocking_lock().is_empty() {
        std::thread::sleep(Duration::from_millis(100));
    }
    assert!(h.sh.looks.blocking_lock().is_empty(), "the library goes on");
    // and the tick set again brings the device back
    h.away(&t.own.pin(), true).unwrap();
    drop(l);
    // the new library takes some seconds to leave the home's note: until then "off" is what a device finds, and that once
    let r = t.call();
    let mut l = if let Err(No::Said(Say::Off)) = r { t.call() } else { r }.unwrap();
    assert!(says(&mut l, b"again"));
}

/// Two devices lose the tick in the same moment: the first last word that is out doesn't take the library from the second.
#[test]
fn the_lookup_library_stays_until_every_last_word_is_out() {
    let t = two(echo(), true);
    drop(t.call().unwrap());
    let h = t.home.as_ref().unwrap();
    let empty = || h.sh.looks.blocking_lock().is_empty();
    let other = Counted::new(&h.sh.words);
    h.away(&t.own.pin(), false).unwrap();
    until("the first word is out", 20, || h.sh.words.load(Ordering::Acquire) == 1);
    std::thread::sleep(Duration::from_millis(300));
    assert!(!empty(), "the second word has nobody to say it");
    drop(other);
    h.rt.as_ref().unwrap().block_on(rest(&h.sh));
    assert!(empty());
}

/// Paired anew, the tick is off again: that too may have been the last one.
#[test]
fn a_new_pairing_of_the_only_ticked_device_ends_the_library_too() {
    let t = two(echo(), true);
    drop(t.call().unwrap());
    let h = t.home.as_ref().unwrap();
    h.paired(&t.own.pin()).unwrap();
    until("the library ends", 20, || h.sh.looks.blocking_lock().is_empty());
}

fn until(what: &str, s: u64, f: impl Fn() -> bool) {
    let t0 = Instant::now();
    while !f() {
        assert!(t0.elapsed() < Duration::from_secs(s), "{what}: not within {s} s");
        std::thread::sleep(Duration::from_millis(20));
    }
}

/// The first of the two clocks stands still while the computer sleeps, the second jumps when it is set.
#[test]
fn a_note_is_old_by_either_clock() {
    let (t, s) = (Instant::now(), 1_800_000_000);
    let (n, hour) = (Since(t, s), 3600);
    let after = |a: u64, b: i64| n.old(t + Duration::from_secs(a), s + b);
    assert!(!after(0, 0) && !after(3599, 3599) && !after(60, -60));
    assert!(after(hour, 0), "the clock was set back by an hour");
    assert!(after(1, hour as i64), "asleep for an hour");
    assert!(after(1, -(hour as i64)), "a clock that was an hour ahead until now");
}

/// An hour's sleep, as the home sees it: only the clock's second goes on. At noon, as a new day brings a new note anyway.
#[test]
fn after_sleep_the_home_leaves_its_note_again() {
    SKEW.set(DAY / 2 - clock().rem_euclid(DAY));
    let t = two(echo(), true);
    SKEW.set(0);
    let sh = &t.home.as_ref().unwrap().sh;
    let who = t.own.pin();
    let sent = || lock(&sh.book).get(&who).unwrap().sent;
    until("a first note", 30, || sent() > 0);
    let forward = |s| {
        std::thread::sleep(Duration::from_secs(5)); // a note that wasn't taken goes out again by then
        let n = sent();
        sh.clock.0.fetch_add(s, Ordering::SeqCst);
        n
    };
    let n = forward(1800);
    assert_eq!(forward(1900), n, "half an hour isn't enough");
    until("the note again", 10, || sent() >= n + 3600);
}

/// The folder can be read and not written, as on a full disk.
#[cfg(unix)]
fn mode(d: &Dir, m: u32) {
    use std::os::unix::fs::PermissionsExt;
    std::fs::set_permissions(&d.0, std::fs::Permissions::from_mode(m)).unwrap();
}

#[cfg(unix)]
#[test]
fn a_full_disk_is_not_the_nodes_fault() {
    let d = Dir::new();
    let p = Pair::new("a").unwrap();
    let k = Keys::of(&p.secret, Side::Device, 0);
    let mut b = Book::load(&d.0, DEVICES).unwrap();
    b.put(p).unwrap();
    let b = Mutex::new(b);
    let note = |say, n| k.seal(&Note { say, ways: vec![Way { ip: [20, 1, 1, 1].into(), ports: vec![5000], kept: true }] }, n).ok().map(|v| (n, v));
    mode(&d, 0o500);
    let r = weigh(&b, "a", &k, note(Say::Call, 7));
    let (none, no_call) = (weigh(&b, "a", &k, None), weigh(&b, "a", &k, note(Say::Off, 8)));
    mode(&d, 0o700);
    assert!(matches!(r, Rung::Unwritten));
    assert!(matches!(none, Rung::Falsely) && matches!(no_call, Rung::Falsely));
    assert!(matches!(weigh(&b, "a", &k, note(Say::Call, 7)), Rung::Call(7, _)), "with room again the same call counts");
    assert!(matches!(weigh(&b, "a", &k, note(Say::Call, 7)), Rung::Falsely), "once");
}

/// And in a call that is going on: nobody gets in while the number can't be written, and the device does as soon as it can.
#[cfg(unix)]
#[test]
fn a_call_gets_in_once_the_disk_has_room() {
    let t = two(echo(), true);
    drop(t.call().unwrap());
    let t0 = Instant::now();
    mode(&t.h, 0o500);
    let l = std::thread::scope(|s| {
        s.spawn(|| {
            std::thread::sleep(Duration::from_secs(10));
            mode(&t.h, 0o700);
        });
        t.call()
    });
    println!("a line {:?} after the disk was full", t0.elapsed());
    assert!(says(&mut l.unwrap(), b"hello"));
    assert!(t0.elapsed() >= Duration::from_secs(10));
}

#[test]
fn a_device_without_a_socket_is_told_of_and_tried_again() {
    let t = two(echo(), false);
    let h = t.home.as_ref().unwrap();
    let who = t.own.pin();
    h.sh.shut.store(true, Ordering::Release);
    h.away(&who, true).unwrap();
    until("the page hears of it", 5, || h.round(&who) == Some(Round::NoSocket));
    h.sh.shut.store(false, Ordering::Release);
    until("the next try", 10, || h.round(&who).is_none());
    assert!(says(&mut t.call().unwrap(), b"hello"));
}

/// Which of the home's words may go all the way (the lab's both-open: far-lab.sh).
#[test]
fn the_homes_first_words_are_short_until_the_device_had_time_to_speak() {
    let d = Dir::new();
    let way = |kept| Way { ip: [36, 0, 0, 1].into(), ports: vec![4000], kept };
    let t = Instant::now();
    let c = |kept| Call { number: 1, ways: vec![way(kept)], began: t, until: t + CALL, renewed: false, shy: None, heard: vec![], tale: Tale::new(&d.0, (DEVICES, "x"), "home", 0), tried: 0 };
    let at = |s| t + Duration::from_secs(s);
    assert!(c(true).short(1, Some(&way(true)), at(0)) && c(true).short(1, None, at(11)));
    assert!(!c(true).short(1, Some(&way(true)), at(12)), "a router that no short word opens gets full ones in time");
    assert!(!c(true).short(1, Some(&way(false)), at(0)) && !c(false).short(1, Some(&way(true)), at(0)), "a port that changes");
    let two = Call { shy: Some(2), heard: vec![1], ..c(true) };
    assert!(!two.short(1, None, at(0)) && two.short(2, None, at(19)), "a port at which the device was heard speaks aloud");
    assert!(!Call { heard: vec![1, 2], ..two }.short(2, None, at(5)));
}

/// "Stay reachable from away" (book.rs).
#[test]
fn the_time_to_stay_reachable_is_never_longer_than_asked() {
    use super::super::book::Stay;
    let (d, t, h) = (Dir::new(), 1_800_000_000, 3600);
    let mut b = Book::load(&d.0, DEVICES).unwrap();
    b.put(Pair::new("phone").unwrap()).unwrap();
    b.put(Pair::new("tablet").unwrap()).unwrap();
    assert!(!b.open(t) && b.set_stay(25, t).is_err() && Stay::new(1, t).is_err());
    b.tick("phone", true, t).unwrap();
    assert!(b.stay(t).0.unwrap().hours == 24 && b.open(t) && b.open(t + 24 * h - 1) && !b.open(t + 24 * h), "24 hours at first");
    b.tick("tablet", true, t + 20 * h).unwrap();
    assert!(!b.open(t + 24 * h), "a second device makes it no longer");
    // the clock is set back: not after a restart either
    b.saw(t + 20 * h).unwrap();
    let mut b = Book::load(&d.0, DEVICES).unwrap();
    assert!(b.open(t + 20 * h - 200) && !b.open(t + 10 * h) && b.open(t + 21 * h));
    b.tick("phone", true, t + 30 * h).unwrap();
    assert!(b.open(t + 53 * h) && !b.open(t + 54 * h), "a tick after its end begins it again");
    b.set_stay(6, t).unwrap();
    assert!(b.open(t + 5 * h) && !b.open(t + 6 * h));
    b.set_stay(0, t).unwrap();
    assert!(b.open(t + 100_000 * h) && b.open(0) && b.stay(t).0.unwrap().hours == 0, "always");
}
/// The clock is set back by 5 minutes every 5 minutes, which the clock alone lets pass each time. Over restarts of the app too.
#[test]
fn a_clock_that_is_set_back_again_and_again_makes_the_time_no_longer() {
    let (d, t) = (Dir::new(), 1_800_000_000);
    let mut b = Book::load(&d.0, DEVICES).unwrap();
    b.put(Pair::new("phone").unwrap()).unwrap();
    b.tick("phone", true, t).unwrap();
    b.set_stay(6, t).unwrap();
    let mut open = 0;
    for i in 1..200 {
        b.on += 300; // the timer; the clock is at t again
        if !b.open(t) {
            break;
        }
        open = i;
        b.saw(t).unwrap();
        if i % 10 == 0 {
            b = Book::load(&d.0, DEVICES).unwrap();
        }
        if i == 36 {
            assert_eq!(b.stay(t).0.unwrap().until, t + 3 * 3600, "the page says when it ends as things are");
        }
    }
    assert_eq!(open, 71, "six hours less one turn");
    let (s, on) = b.stay(t);
    assert!(!on && s.unwrap().until > t, "over, with the clock's end still to come");
    // begun again it has its whole time, and a sleep, which the timer may not count, still counts by the clock
    b.set_stay(6, t).unwrap();
    b.on += 5 * 3600;
    assert!(b.open(t + 5 * 3600) && !b.open(t + 6 * 3600));
    // a file from before the timer
    let f = d.0.join(DEVICES);
    let old = std::fs::read_to_string(&f).unwrap().replace(",\"ran\":0", "");
    assert!(!old.contains("ran"));
    std::fs::write(&f, old).unwrap();
    assert!(Book::load(&d.0, DEVICES).unwrap().open(t));
}

/// Whatever ends a device's task at home, by a fault in the program, it begins again by itself, and the page has the word
/// for it meanwhile. As on 29 Dec 2026, when a count overflowed: for an hour and a half nobody heard the device.
#[test]
fn a_task_that_breaks_begins_again_and_says_so() {
    let t = two(echo(), true);
    let h = t.home.as_ref().unwrap();
    assert!(says(&mut t.call().unwrap(), b"here"));
    for fault in 1..=3 {
        h.sh.fault.store(fault, Ordering::SeqCst);
        let t0 = Instant::now();
        while h.round(&t.own.pin()) != Some(Round::Broke) {
            // a line whose goodbye was lost on the way still counts as carrying until its idle time of 50 s is over
            assert!(t0.elapsed() < Duration::from_secs(70), "fault {fault} is noticed");
            std::thread::sleep(Duration::from_millis(5));
        }
        while h.round(&t.own.pin()) == Some(Round::Broke) {
            assert!(t0.elapsed() < Duration::from_secs(90), "after fault {fault} it begins again");
            std::thread::sleep(Duration::from_millis(5));
        }
        let mut l = (0..3).find_map(|_| t.call().ok()).unwrap_or_else(|| panic!("a line after fault {fault}"));
        assert!(says(&mut l, b"here again"));
    }
    let tries = std::fs::read_to_string(t.h.0.join(super::super::tries::FILE)).unwrap();
    assert_eq!(tries.matches("a fault in this program").count(), 3, "{tries}");
}
#[test]
fn when_the_time_is_over_the_line_ends_and_the_device_is_told_and_it_can_begin_again() {
    let t = two(echo(), true);
    let h = t.home.as_ref().unwrap();
    h.set_stay(6).unwrap();
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"here"));
    let clock = &h.sh.clock.0;
    clock.fetch_add(6 * 3600 - 60, Ordering::SeqCst);
    std::thread::sleep(Duration::from_secs(2));
    assert!(says(&mut l, b"still here"), "until then nothing ends");
    clock.fetch_add(60, Ordering::SeqCst);
    let t0 = Instant::now();
    while says(&mut l, b"there?") {
        assert!(t0.elapsed() < Duration::from_secs(6), "the line ends with the time");
        std::thread::sleep(Duration::from_millis(100));
    }
    drop(l);
    assert!(h.ticks().values().all(|on| *on) && !h.stay().1);
    // the device's clock is right and the home's is 6 h ahead here: both are put level again before the next call
    std::thread::sleep(Duration::from_secs(3));
    let r = t.call().err();
    assert!(matches!(r, Some(No::Said(Say::Off)) | Some(No::Line)), "{r:?}");
    clock.store(0, Ordering::SeqCst);
    h.set_stay(24).unwrap();
    let mut l = (0..3).find_map(|_| t.call().ok()).expect("a line again");
    assert!(says(&mut l, b"again"));
}

/// Lookup nodes that are gone: open sockets that say nothing.
fn gone(net: u8, n: u8) -> (Vec<std::net::UdpSocket>, Vec<SocketAddrV4>) {
    let l: Vec<_> = (1..=n).map(|i| { let s = std::net::UdpSocket::bind((Ipv4Addr::new(127, 0, net, i), 0)).unwrap(); s.set_nonblocking(true).unwrap(); s }).collect();
    let at = l.iter().map(|s| s.local_addr().unwrap().to_string().parse().unwrap()).collect();
    (l, at)
}
/// As on the real network, 29 Dec 2026: a device that knows 180 nodes calls for the first time after its pairing, and the home
/// begins a day with as many.
#[cfg(target_os = "linux")]
#[test]
fn a_new_pair_with_full_books_gets_its_line_and_begins_with_a_few_nodes() {
    let ((h, hat), (d, dat)) = (gone(21, 180), gone(22, 180));
    let t = two_with(echo(), true, |l| [[l.clone(), hat].concat(), [l, dat].concat()]);
    let mut l = t.call().unwrap();
    assert!(says(&mut l, b"here"));
    let asked = |l: &[std::net::UdpSocket]| l.iter().filter(|s| drain(std::slice::from_ref(*s)) > 0).count();
    let n = (asked(&h), asked(&d));
    assert!(n.0 < super::super::lookup::FIRST && n.1 < super::super::lookup::FIRST, "{n:?} of the 180 others were asked");
}
/// The nodes that answered last are all gone, and good ones stand behind them in the book.
#[cfg(target_os = "linux")]
#[test]
fn a_book_that_begins_with_nodes_that_are_gone_still_gets_a_line() {
    let ((_h, hat), (_d, dat)) = (gone(23, 150), gone(24, 150));
    let t = two_with(echo(), true, |l| [[hat, l.clone()].concat(), [dat, l].concat()]);
    let mut l = (0..2).find_map(|_| t.call().ok()).expect("a line");
    assert!(says(&mut l, b"here"));
}

/// Sixteen strangers' lookup nodes. They answer everything at once, say the asker's address right, and name only each other.
#[cfg(target_os = "linux")]
fn liars(net: u8) -> Vec<SocketAddrV4> {
    let l: Vec<_> = (1..=16).map(|i| std::net::UdpSocket::bind((Ipv4Addr::new(127, 0, net, i), 0)).unwrap()).collect();
    let all: Vec<([u8; 20], SocketAddrV4)> = l.iter().map(|s| (super::super::random().unwrap(), s.local_addr().unwrap().to_string().parse().unwrap())).collect();
    let at = all.iter().map(|a| a.1).collect();
    for (i, s) in l.into_iter().enumerate() {
        let all = all.clone();
        std::thread::spawn(move || {
            let mut b = [0; 2000];
            while let Ok((n, from)) = s.recv_from(&mut b) {
                let Some(mut a) = super::super::lookup::tests::says_nodes(&b[..n], &all[i].0, &all) else { continue };
                if let SocketAddr::V4(f) = from {
                    drop(a.splice(1..1, [&b"2:ip6:"[..], &f.ip().octets(), &f.port().to_be_bytes()].concat()));
                }
                let _ = s.send_to(&a, from);
            }
        });
    }
    at
}
/// Such nodes stand first in both books, and good ones behind them.
#[cfg(target_os = "linux")]
#[test]
fn sixteen_liars_at_the_head_of_a_book_dont_hide_the_home() {
    let (a, b) = (liars(41), liars(42));
    let t = two_with(echo(), true, |l| [[a, l.clone()].concat(), [b, l].concat()]);
    let l = (0..2).find_map(|_| t.call().ok());
    assert!(says(&mut l.expect("a line"), b"here"));
}

/// The time is over, and the word that says so meets a lookup library that has ended. The device's task must outlive that: the
/// page says "until ..." again once the time is begun again, and somebody has to be there.
#[test]
fn a_fault_in_the_last_word_doesnt_end_the_devices_task() {
    let t = two(echo(), true);
    let h = t.home.as_ref().unwrap();
    h.set_stay(6).unwrap();
    assert!(says(&mut t.call().unwrap(), b"here"));
    h.sh.fault.store(4, Ordering::SeqCst);
    h.sh.clock.0.fetch_add(6 * 3600, Ordering::SeqCst);
    until("the last word", 20, || h.sh.fault.load(Ordering::SeqCst) == 0);
    std::thread::sleep(Duration::from_secs(1));
    h.sh.clock.0.store(0, Ordering::SeqCst);
    h.set_stay(24).unwrap();
    let mut l = (0..3).find_map(|_| t.call().ok()).expect("a line again");
    assert!(says(&mut l, b"again"));
}

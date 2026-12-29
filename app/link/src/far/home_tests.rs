// Both ends in this process, over a lookup network of the library's own on loopback, with the real link inside.
use super::super::book::{Pair, HOMES};
use super::super::device::{self, No};
use super::super::for_a_test;
use super::super::lookup::tests::net;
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
fn two(inlet: Inlet, away: bool) -> Two {
    let (n, known) = net();
    let (h, d) = (Dir::new(), Dir::new());
    let (home, own) = (Own::load(Some(&h.0)).unwrap(), Own::make().unwrap());
    let mut p = Pair::new(&own.pin()).unwrap();
    p.away = away;
    let mut b = Book::load(&h.0, DEVICES).unwrap();
    b.put(p.clone()).unwrap();
    b.keep_known(known.clone()).unwrap();
    let mut b = Book::load(&d.0, HOMES).unwrap();
    b.put(Pair { key: home.pin(), ..p }).unwrap();
    b.keep_known(known).unwrap();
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
        let k = Keys::of(&self.t.pair().secret, Side::Device);
        let (n, known) = (clock(), Book::load(&self.t.d.0, HOMES).unwrap().known().to_vec());
        let b = k.seal(&Note { say: Say::Call, ways: vec![way(&self.here), way(&self.there)] }, n).unwrap();
        let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).enable_all().build().unwrap();
        rt.block_on(async { Lookup::start(&for_a_test(), &known).await.unwrap().leave(&k, &b, n).await.unwrap() });
    }
    /// How many of the ports that no note named got a word of the home's since the last look, at each address.
    fn tried(&self) -> (usize, usize) {
        let k = Keys::of(&self.t.pair().secret, Side::Home);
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
    let public = Keys::of(&t.pair().secret, Side::Home).public();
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
    b.set(&t.own.pin(), |p| p.meet = meet).unwrap();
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

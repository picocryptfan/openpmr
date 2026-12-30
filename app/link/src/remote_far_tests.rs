// The line from away as the rest of the program uses it (far/): the secret at the pairing, the tick, and the three presses
// that end it. Each test turns the road on for its own thread; the lookup network is the library's own, on loopback.
use super::*;
use crate::far::book::{Pair, HOMES};
use crate::far::device::{self, Line, No};
use crate::far::{lookup::tests::net, tests::Dir, ON_HERE};

struct Pairing {
    r: Remotes,
    rig: Rig,
    h: Dir,
    d: Dir,
    own: Own,
    pin: String,
    _net: mainline::Testnet,
}
fn book(d: &Dir, name: &str) -> Vec<Pair> { FarBook::load(&d.0, name).unwrap().pairs().to_vec() }

impl Pairing {
    /// A home with sharing on, and a device that has just been paired with it.
    fn new() -> Pairing {
        ON_HERE.set(true);
        let (n, known) = net();
        let (h, d) = (Dir::new(), Dir::new());
        FarBook::load(&h.0, DEVICES).unwrap().keep_known(known).unwrap();
        let own = Own::load(Some(&d.0)).unwrap();
        let mut p = Pairing { r: Remotes::default(), rig: Rig::new(), h, d, own, pin: String::new(), _net: n };
        p.share(true);
        p.pin = p.pair();
        p
    }
    fn share(&self, on: bool) {
        self.r.switch(self.rig.slot(), &self.h.0, "127.0.0.1:0".parse().unwrap(), on).unwrap();
        assert_eq!(*lock(&self.r.trouble), "");
    }
    fn pair(&self) -> String {
        self.r.code(true).unwrap();
        let s = self.r.status(&self.h.0).unwrap();
        let (pin, _, note) = crate::road::pair(&format!("127.0.0.1:{}", s.port), &s.code, "tablet", &self.own, &self.d.0).unwrap_or_else(|f| panic!("{}", f.why));
        assert_eq!(note, None);
        pin
    }
    fn who(&self) -> String { self.own.pin() }
    fn tick(&self) -> Option<bool> { self.r.status(&self.h.0).unwrap().devices.first().and_then(|d| d.away) }
    fn call(&self) -> Result<Line, No> { device::call(&crate::far::for_a_test(), &self.d.0, &self.pin, &self.own, Duration::ZERO) }
    /// The link inside the line, past its hello.
    fn talk(&self, l: &mut Line) -> Remote {
        let mut r = Remote::over(l.tcp.take().unwrap(), Some(&self.pin), &self.own).unwrap();
        assert!(r.hello().unwrap().ok);
        r
    }
    /// A press as the app makes it: from inside a runtime, where waiting for another one is a panic.
    fn press<T>(&self, f: impl FnOnce(&Remotes, &Path) -> T) -> T {
        let rt = tokio::runtime::Builder::new_current_thread().build().unwrap();
        let t0 = Instant::now();
        let r = rt.block_on(async { f(&self.r, &self.h.0) });
        assert!(t0.elapsed() < Duration::from_secs(2), "{:?}", t0.elapsed());
        r
    }
}
/// The device's side of a line that is over.
fn is_over(mut r: Remote) -> bool {
    let t0 = Instant::now();
    while t0.elapsed() < Duration::from_secs(3) {
        if r.next(Duration::from_millis(100)).is_err() {
            return true;
        }
    }
    false
}

#[test]
fn a_pairing_hands_the_secret_and_remove_ends_everything() {
    let p = Pairing::new();
    let (a, b) = (book(&p.h, DEVICES), book(&p.d, HOMES));
    assert!(a.len() == 1 && b.len() == 1 && a[0].secret == b[0].secret && a[0].secret != [0; 32]);
    assert_eq!((a[0].key.clone(), b[0].key.clone()), (p.who(), p.pin.clone()));
    assert!(!FarBook::load(&p.d.0, HOMES).unwrap().known().is_empty(), "and nodes to start from");
    assert_eq!(p.tick(), Some(false), "off until the person at home sets it");
    p.press(|r, d| r.away(d, &p.who(), true)).unwrap();
    assert_eq!(p.tick(), Some(true));
    let mut l = p.call().unwrap();
    let r = p.talk(&mut l);
    assert!(p.r.status(&p.h.0).unwrap().devices[0].here && p.r.status(&p.h.0).unwrap().devices[0].far, "and the page says from where");
    let called = p.h.0.join(crate::far::tries::FILE).exists();
    p.press(|r, d| r.remove(d, &p.who())).unwrap();
    assert!(book(&p.h, DEVICES).is_empty(), "its secret is gone when the press returns");
    assert!(called && !p.h.0.join(crate::far::tries::FILE).exists(), "and the lines that say when it called");
    assert!(is_over(r));
    drop(l);
    assert_eq!(p.call().map(|_| ()), Err(No::Said(Say::Removed)));
    assert!(p.r.away(&p.h.0, &p.who(), true).is_err(), "no tick for one that isn't on the list");
}

#[test]
fn cut_off_it_has_to_be_paired_again_at_home() {
    let p = Pairing::new();
    p.r.away(&p.h.0, &p.who(), true).unwrap();
    let mut l = p.call().unwrap();
    let r = p.talk(&mut l);
    p.press(|r, d| r.cut(d)).unwrap();
    assert!(book(&p.h, DEVICES).is_empty());
    assert!(is_over(r));
    drop(l);
    assert_eq!(p.call().map(|_| ()), Err(No::Said(Say::Cut)));
    assert_eq!(p.r.away(&p.h.0, &p.who(), true), Err("cut".into()));
    p.r.let_in(&p.h.0, &p.who()).unwrap();
    assert!(p.r.away(&p.h.0, &p.who(), true).is_err() && p.tick().is_none(), "let in again at home, and not from away");
    // paired again: another secret, and the tick is off
    let old = book(&p.d, HOMES)[0].secret;
    p.pair();
    let new = book(&p.h, DEVICES);
    assert!(new[0].secret != old && new[0].secret == book(&p.d, HOMES)[0].secret && !new[0].away);
}

#[test]
fn sharing_off_ends_the_line_and_keeps_the_tick() {
    let p = Pairing::new();
    p.r.away(&p.h.0, &p.who(), true).unwrap();
    let mut l = p.call().unwrap();
    let r = p.talk(&mut l);
    p.press(|r, d| r.switch(p.rig.slot(), d, "127.0.0.1:0".parse().unwrap(), false)).unwrap();
    assert!(is_over(r));
    drop(l);
    assert_eq!((p.tick(), book(&p.h, DEVICES).len()), (Some(true), 1));
    assert_eq!(p.call().map(|_| ()), Err(No::Said(Say::Off)));
    p.share(true);
    let mut l = p.call().expect("on again, and it calls as before");
    p.talk(&mut l);
    drop(l);
    // paired again while it may connect: the old secret opens nothing any more, and the tick is off
    let old = book(&p.h, DEVICES)[0].secret;
    p.pair();
    assert!(book(&p.h, DEVICES)[0].secret != old && p.tick() == Some(false));
    // removed while sharing is off: the file alone
    p.share(false);
    p.r.away(&p.h.0, &p.who(), true).unwrap();
    assert_eq!(p.tick(), Some(true), "the tick can be set while sharing is off");
    p.r.remove(&p.h.0, &p.who()).unwrap();
    assert!(book(&p.h, DEVICES).is_empty());
}

/// A press that could write only one of the two files: the next start puts it right before anything is opened.
#[test]
fn a_device_that_is_not_on_the_list_loses_its_secret_at_the_start() {
    let p = Pairing::new();
    p.share(false);
    FarBook::load(&p.h.0, DEVICES).unwrap().put(Pair { away: true, ..Pair::new("somebody").unwrap() }).unwrap();
    p.share(true);
    assert_eq!(book(&p.h, DEVICES).iter().map(|x| x.key.clone()).collect::<Vec<_>>(), [p.who()]);
    // and the device forgets a home's secret with the home
    crate::road::forget_home(&p.d.0, "any").unwrap();
    assert!(book(&p.d, HOMES).is_empty());
}

// ---- the device's way home (reach.rs) and the words at both ends

use crate::reach::{self, Step, Stop};
use crate::road::{self, Fault, Road};
use std::net::TcpListener;

/// What an attempt said, and when.
type Steps = Vec<(f32, Step)>;
impl Pairing {
    fn ticked() -> Pairing {
        let p = Pairing::new();
        p.r.away(&p.h.0, &p.who(), true).unwrap();
        closed(p.reach(&p.here(), &Stop::default()).0.unwrap_or_else(|f| panic!("{f:?}"))); // it hears of its tick
        p
    }
    fn at(&self, address: &str) -> road::Home { road::Home { name: "House".into(), address: address.into(), pin: self.pin.clone(), code: String::new() } }
    fn here(&self) -> String { format!("127.0.0.1:{}", self.r.status(&self.h.0).unwrap().port) }
    fn reach(&self, address: &str, stop: &Stop) -> (Result<Road, Fault>, Steps, f32) {
        let (t0, l) = (Instant::now(), std::cell::RefCell::new(Vec::new()));
        let r = reach::reach(&self.at(address), &self.own, &self.d.0, true, stop, &|s| l.borrow_mut().push((t0.elapsed().as_secs_f32(), s)));
        (r, l.into_inner(), t0.elapsed().as_secs_f32())
    }
}
fn why<T>(r: Result<T, Fault>) -> Fault { r.err().expect("no line") }
fn closed(r: Road) {
    r.hub.close();
    let t0 = Instant::now();
    while !r.done.load(Ordering::Relaxed) {
        assert!(t0.elapsed() < Duration::from_secs(4), "the line's thread ends");
        std::thread::sleep(Duration::from_millis(10));
    }
}
/// An address where nobody listens.
fn nobody() -> String { TcpListener::bind("127.0.0.1:0").unwrap().local_addr().unwrap().to_string() }

#[test]
fn the_addresses_at_home_come_first_and_then_the_line_from_away() {
    let p = Pairing::ticked();
    let (r, steps, _) = p.reach(&p.here(), &Stop::default());
    let r = r.unwrap_or_else(|f| panic!("{f:?}"));
    assert!(!r.away && steps == [(steps[0].0, Step::Home(reach::AHEAD))], "at home nothing goes out from away: {steps:?}");
    closed(r);
    // nobody at that address: from away, at once
    let (r, steps, _) = p.reach(&nobody(), &Stop::default());
    let r = r.unwrap_or_else(|f| panic!("{f:?}"));
    assert!(r.away && steps.len() == 2 && steps[1].1 == Step::Away(device::longest()) && steps[1].0 < 1.0, "{steps:?}");
    assert!(p.r.status(&p.h.0).unwrap().devices[0].here, "the link inside is past its hello");
    closed(r);
    // paired by a text, it has no address at home: nobody is told of a look there
    let (r, steps, _) = p.reach("", &Stop::default());
    let r = r.unwrap_or_else(|f| panic!("{f:?}"));
    assert!(r.away && steps == [(steps[0].0, Step::Away(device::longest()))], "{steps:?}");
    closed(r);
    let told = |who: &str| std::fs::read_to_string(if who == "home" { &p.h.0 } else { &p.d.0 }.join(crate::far::tries::FILE)).unwrap();
    for who in ["home", "device"] {
        let l = told(who);
        assert!(l.lines().count() == 2 && l.lines().all(|l| l.contains("; a line after ")) && !l.contains("127.0"), "{who}: {l}");
    }
    // somebody there who says nothing: 1.5 s ahead, no more
    let mute = TcpListener::bind("127.0.0.1:0").unwrap();
    let (r, steps, _) = p.reach(&mute.local_addr().unwrap().to_string(), &Stop::default());
    assert!(r.as_ref().map_or(false, |r| r.away) && (1.4..3.0).contains(&steps[1].0), "{steps:?}");
    closed(r.ok().unwrap());
}

/// Another network has a computer of its own at the address of the one at home.
#[test]
fn a_wrong_computer_at_the_address_is_passed_by() {
    let p = Pairing::ticked();
    let (other, x) = (Remotes::default(), Dir::new());
    other.switch(p.rig.slot(), &x.0, "127.0.0.1:0".parse().unwrap(), true).unwrap();
    let wrong = format!("127.0.0.1:{}", other.status(&x.0).unwrap().port);
    let two = |a: &str, b: &str| road::first_of(vec![a.parse().unwrap(), b.parse().unwrap()], &p.pin, &p.own, &|a| TcpStream::connect(a)).map(|r| r.close());
    two(&wrong, &p.here()).unwrap_or_else(|f| panic!("{f:?}"));
    assert!(why(two(&wrong, &nobody())).again && why(two(&nobody(), &wrong)).again, "one of them may be there later");
    assert!(!why(two(&wrong, &wrong)).again);
    let (r, _, _) = p.reach(&wrong, &Stop::default());
    let r = r.unwrap_or_else(|f| panic!("{f:?}"));
    assert!(r.away);
    closed(r);
}

/// A road to the home that lets the first `most` bytes of the device's through and then nothing more; what came.
fn dead_end(to: &str, most: usize) -> (String, Arc<AtomicU64>) {
    let (l, to, came) = (TcpListener::bind("127.0.0.1:0").unwrap(), to.to_string(), Arc::new(AtomicU64::new(0)));
    let (at, n) = (l.local_addr().unwrap().to_string(), came.clone());
    std::thread::spawn(move || {
        let (mut d, _) = l.accept().unwrap();
        let mut h = TcpStream::connect(to).unwrap();
        let (mut d2, mut h2) = (d.try_clone().unwrap(), h.try_clone().unwrap());
        std::thread::spawn(move || std::io::copy(&mut h2, &mut d2));
        let mut b = [0; 4096];
        while let Ok(k @ 1..) = d.read(&mut b) {
            if (n.fetch_add(k as u64, Ordering::SeqCst) as usize) < most {
                let _ = h.write_all(&b[..k]);
            }
        }
    });
    (at, came)
}

#[test]
fn a_stop_ends_every_phase_at_once() {
    let p = Pairing::ticked();
    // how much a device says until the pin is shown and the hello is next
    let (at, came) = dead_end(&p.here(), usize::MAX);
    let r = Remote::over(TcpStream::connect(&at).unwrap(), Some(&p.pin), &p.own).unwrap();
    std::thread::sleep(Duration::from_millis(100));
    let before = came.load(Ordering::SeqCst) as usize;
    r.close();
    let mute = TcpListener::bind("127.0.0.1:0").unwrap();
    let mute = mute.local_addr().map(|a| a.to_string()).unwrap();
    let (hello, said) = dead_end(&p.here(), before - 10); // a signature's length differs by a few bytes
    p.r.away(&p.h.0, &p.who(), false).unwrap();
    for (what, at, after, looks) in [("at home", &mute, 0.5, 1), ("at its hello", &hello, 1.0, 1), ("from away", &nobody(), 3.0, 2)] {
        let stop = Stop::default();
        let s = stop.clone();
        let th = std::thread::spawn(move || {
            std::thread::sleep(Duration::from_secs_f32(after));
            s.store(true, Ordering::SeqCst);
        });
        let (r, steps, took) = p.reach(at, &stop);
        th.join().unwrap();
        let f = why(r);
        assert!(!f.again && f.why == "Stopped." && steps.len() == looks, "{what}: {f:?} {steps:?}");
        assert!((after..after + 0.7).contains(&took), "{what}: {took}");
    }
    assert!(said.load(Ordering::SeqCst) as usize > before, "that one did stop at the hello");
}

#[test]
fn a_stopped_call_returns_at_once() {
    let p = Pairing::ticked();
    p.r.away(&p.h.0, &p.who(), false).unwrap();
    let stop = Stop::default();
    let s = stop.clone();
    let th = std::thread::spawn(move || {
        std::thread::sleep(Duration::from_millis(1500));
        s.store(true, Ordering::SeqCst);
    });
    let t0 = Instant::now();
    let r = device::call_until(&crate::far::for_a_test(), &p.d.0, &p.pin, &p.own, Duration::ZERO, &stop);
    th.join().unwrap();
    assert_eq!(r.map(|_| ()), Err(No::Stopped));
    assert!(t0.elapsed() < Duration::from_millis(2300), "{:?}", t0.elapsed());
}

/// The last word of the home, and the silence that has many reasons.
#[test]
fn what_the_device_says_when_there_is_no_line() {
    let p = Pairing::ticked();
    closed(p.reach(&nobody(), &Stop::default()).0.unwrap_or_else(|f| panic!("{f:?}"))); // the home has its places to say it
    p.share(false);
    let (r, _, _) = p.reach(&nobody(), &Stop::default());
    let f = why(r);
    assert!(!f.again && f.why == reach::TURNED_OFF, "{f:?}");
    // a home that says nothing: this device's own guess is not passed off as knowledge
    let (r, _, took) = p.reach(&nobody(), &Stop::default());
    let f = why(r);
    assert!(f.again && f.why == reach::NOWHERE, "{f:?}");
    assert!(took < device::longest().as_secs_f32() + 5.0, "{took}");
    for w in ["nobody can tell why", "off or asleep", "app closed", "sharing switched off", "not ticked"] {
        assert!(f.why.contains(w), "{w}");
    }
    p.share(true);
    closed(p.reach(&nobody(), &Stop::default()).0.unwrap_or_else(|f| panic!("{f:?}")));
    p.press(|r, d| r.remove(d, &p.who())).unwrap();
    let f = why(p.reach(&nobody(), &Stop::default()).0);
    assert!(!f.again && f.why.contains("has removed it"), "{f:?}");
}

#[test]
fn tries_in_a_row_ask_the_public_network_less_often() {
    let p = Pairing::ticked();
    p.r.away(&p.h.0, &p.who(), false).unwrap();
    let (pace, steps, stop) = (reach::Pace::default(), std::cell::Cell::new(0), Stop::default());
    stop.store(true, Ordering::SeqCst); // each try is over at once
    let go = |a: &str| pace.reach(&p.at(a), &p.own, &p.d.0, &stop, &|_| steps.set(steps.get() + 1)).map(closed);
    for i in 1..=5 {
        assert_eq!((why(go(&nobody())).why.as_str(), steps.get()), ("Stopped.", i));
    }
    assert_eq!((why(go(&nobody())).why.as_str(), steps.get()), ("Stopped.", 5), "now at home alone, and the last word from away stands");
    assert!(go(&p.here()).is_ok(), "the addresses at home are tried every time");
    let _ = go(&nobody());
    assert_eq!(steps.get(), 6, "a line starts the count anew");
    for _ in 0..6 {
        let _ = go(&nobody());
    }
    let n = steps.get();
    pace.anew();
    let _ = go(&nobody());
    assert_eq!(steps.get(), n + 1, "and so does a person");
}

/// The nodes known from before are silent, as they are without a network: that try is none of the five.
#[test]
fn a_try_that_no_lookup_node_answered_does_not_count() {
    ON_HERE.set(true);
    let d = Dir::new();
    let own = Own::load(Some(&d.0)).unwrap();
    let h = road::Home { name: "House".into(), address: nobody(), pin: "ab".repeat(32), code: String::new() };
    let silent: Vec<std::net::UdpSocket> = (0..4).map(|_| std::net::UdpSocket::bind("127.0.0.1:0").unwrap()).collect();
    let known = silent.iter().map(|s| if let std::net::SocketAddr::V4(a) = s.local_addr().unwrap() { a } else { unreachable!() });
    let mut b = FarBook::load(&d.0, HOMES).unwrap();
    b.put(Pair { away: true, ..Pair::new(&h.pin).unwrap() }).unwrap();
    b.keep_known(known).unwrap();
    let (pace, steps, stop) = (reach::Pace::default(), std::cell::Cell::new(0), Stop::default());
    let go = |stopped: bool| {
        stop.store(stopped, Ordering::SeqCst); // a stopped try is over at once, and counts
        let f = why(pace.reach(&h, &own, &d.0, &stop, &|s| if stopped || matches!(s, Step::Away(_)) { steps.set(steps.get() + 1) }));
        (f.why, steps.get())
    };
    for i in 1..=4 {
        assert_eq!(go(true), ("Stopped.".to_string(), i));
    }
    assert_eq!(go(false), (reach::NO_LOOKUP.to_string(), 5));
    assert_eq!(go(true), ("Stopped.".to_string(), 6), "the fifth that counts is still to come");
    assert_eq!(go(true).1, 6, "and after it the lookup network rests");
}

#[test]
fn a_pairing_that_could_not_keep_its_secret_says_so_at_both_ends() {
    let p = Pairing::new();
    let pair = |own: &Own, d: &Dir| {
        p.r.code(true).unwrap();
        let s = p.r.status(&p.h.0).unwrap();
        let (_, _, note) = road::pair(&format!("127.0.0.1:{}", s.port), &s.code, "phone", own, &d.0).unwrap_or_else(|f| panic!("{}", f.why));
        let t0 = Instant::now(); // the name comes after the answer
        while p.r.status(&p.h.0).unwrap().code_fate == "used" && t0.elapsed() < Duration::from_secs(1) {
            std::thread::sleep(Duration::from_millis(10));
        }
        let s = p.r.status(&p.h.0).unwrap();
        (note, s.code_fate.clone(), s.devices.iter().find(|x| x.rec.key_hash == own.pin()).expect("the pairing stands").away)
    };
    // the device's disk
    let d = Dir::new();
    let own = Own::load(Some(&d.0)).unwrap();
    std::fs::create_dir(d.0.join(HOMES)).unwrap();
    assert_eq!(pair(&own, &d), (Some(road::NOT_KEPT_HERE), "half".into(), None));
    assert!(!book(&p.h, DEVICES).iter().any(|x| x.key == own.pin()), "and no secret waits at home for a device that hasn't got it");
    // the home's
    let d = Dir::new();
    let own = Own::load(Some(&d.0)).unwrap();
    std::fs::remove_file(p.h.0.join(DEVICES)).unwrap();
    std::fs::create_dir(p.h.0.join(DEVICES)).unwrap();
    assert_eq!(pair(&own, &d), (Some(road::NOT_KEPT_AT_HOME), "half".into(), None));
    std::fs::remove_dir(p.h.0.join(DEVICES)).unwrap();
    let d = Dir::new();
    assert_eq!(pair(&Own::load(Some(&d.0)).unwrap(), &d), (None, "used".into(), Some(false)));
}

#[test]
fn the_page_gets_the_refusals_and_the_tick_round_a_vpn() {
    let p = Pairing::new();
    assert_eq!(p.r.away(&p.h.0, "nobody", true), Err("no such pair".into()));
    let round = || p.r.status(&p.h.0).unwrap().round;
    assert_ne!(round(), Some(true));
    p.press(|r, d| r.go_round(d, true)).unwrap();
    assert_eq!(round(), Some(true), "a tick that is on is always shown");
    p.share(false);
    assert_eq!(round(), Some(true));
    p.r.go_round(&p.h.0, false).unwrap();
    assert!(!FarBook::load(&p.h.0, DEVICES).unwrap().round());
    assert_eq!(p.r.status(&p.h.0).unwrap().away, "ready");
    std::fs::write(p.h.0.join(DEVICES), "not a list").unwrap();
    p.share(true);
    assert_eq!(p.r.status(&p.h.0).unwrap().away, "trouble");
}

/// `FAR` false, as every program is: the files of this road lie there and can't be read, and nobody notices.
#[test]
fn switched_off_nothing_of_it_is_read_said_or_shown() {
    ON_HERE.set(false);
    let (h, d, rig, r) = (Dir::new(), Dir::new(), Rig::new(), Remotes::default());
    for (at, name) in [(&h, DEVICES), (&d, HOMES)] {
        std::fs::write(at.0.join(name), "not a list").unwrap();
    }
    r.switch(rig.slot(), &h.0, "127.0.0.1:0".parse().unwrap(), true).unwrap();
    r.code(true).unwrap();
    let s = r.status(&h.0).unwrap();
    let (own, at) = (Own::load(Some(&d.0)).unwrap(), format!("127.0.0.1:{}", s.port));
    let (pin, _, note) = road::pair(&at, &s.code, "tablet", &own, &d.0).unwrap_or_else(|f| panic!("{}", f.why));
    assert_eq!(note, None);
    let s = r.status(&h.0).unwrap();
    assert_eq!((s.code_fate.as_str(), s.devices.len()), ("used", 1));
    let json = serde_json::to_string(&s).unwrap();
    assert!(!json.contains("\"away\"") && !json.contains("\"round\""), "{json}");
    assert_eq!((r.away(&h.0, &own.pin(), true), r.go_round(&h.0, true)), (Err("off".into()), Err("off".into())));
    let home = |a: &str| road::Home { name: "House".into(), address: a.into(), pin: pin.clone(), code: String::new() };
    let go = |a: &str| reach::Pace::default().reach(&home(a), &own, &d.0, &Stop::default(), &|s| panic!("{s:?}"));
    closed(go(&at).unwrap_or_else(|f| panic!("{f:?}")));
    let f = why(go(&nobody()));
    assert!(f.again && !f.why.contains("away"), "{f:?}");
    for (at, name) in [(&h, DEVICES), (&d, HOMES)] {
        assert_eq!(std::fs::read_to_string(at.0.join(name)).unwrap(), "not a list");
    }
}

/// The device forgets the home while its line stands: does the secret stay gone?
#[test]
fn a_forgotten_homes_secret_stays_forgotten() {
    let p = Pairing::new();
    p.r.away(&p.h.0, &p.who(), true).unwrap();
    let mut l = p.call().unwrap();
    let r = p.talk(&mut l);
    crate::road::forget_home(&p.d.0, "any").unwrap();
    assert!(book(&p.d, HOMES).is_empty(), "gone when the press returns");
    let tries = p.d.0.join(crate::far::tries::FILE);
    assert!(!tries.exists());
    r.close();
    l.over();
    std::thread::sleep(Duration::from_millis(1500));
    let back = book(&p.d, HOMES).len();
    assert!(!tries.exists(), "nor does the line's end write there");
    println!("forgotten: {back} secrets in the file after the line ended");
    assert_eq!(back, 0);
}

/// Paired anew at home while a call with the old secret still runs by itself: the call goes out again after that, and
/// writes its number.
#[test]
fn a_new_secret_survives_a_running_call() {
    let p = Pairing::new();
    let (dir, pin, own) = (p.d.0.clone(), p.pin.clone(), p.own.clone());
    // the tick is off, so nobody answers
    let call = std::thread::spawn(move || device::call(&crate::far::for_a_test(), &dir, &pin, &own, Duration::ZERO).is_ok());
    let t0 = Instant::now();
    while book(&p.d, HOMES)[0].sent == 0 {
        assert!(t0.elapsed() < Duration::from_secs(25), "the call never went out");
        std::thread::sleep(Duration::from_millis(50));
    }
    p.pair();
    assert!(!call.join().unwrap());
    let (d, h) = (book(&p.d, HOMES), book(&p.h, DEVICES));
    assert!(d[0].secret == h[0].secret, "the old secret came back");
    assert_eq!(d[0].sent, 0, "nor does the old call count its numbers there");
}

/// "Cut them off" and a device that hasn't been here for a long time: it stays on the list, and its tick goes off.
#[test]
fn cutting_off_takes_the_tick_off_every_device() {
    let p = Pairing::new();
    p.r.away(&p.h.0, &p.who(), true).unwrap();
    drop(p.call().unwrap()); // the home is in the lookup network by now, and can say so
    // the pairing's own line is over, and that was long ago
    let t0 = Instant::now();
    while p.r.status(&p.h.0).unwrap().devices[0].here {
        assert!(t0.elapsed() < Duration::from_secs(5));
        std::thread::sleep(Duration::from_millis(20));
    }
    lock(&p.r.store(&p.h.0).unwrap()).book.devices[0].seen_s = 1;
    p.press(|r, d| r.cut(d)).unwrap();
    let d = p.r.status(&p.h.0).unwrap().devices;
    assert!(!d[0].rec.cut, "here long ago: not among those that are cut off");
    assert_eq!((p.tick(), book(&p.h, DEVICES)[0].away), (Some(false), false));
    assert_eq!(p.call().map(|_| ()), Err(No::Said(Say::Off)));
    p.r.away(&p.h.0, &p.who(), true).unwrap();
    assert!(p.call().is_ok(), "ticked again, it gets in as before");
}

/// The app at home was only started again, or the device was removed: the way from away must not hide either.
#[test]
fn while_it_looks_from_away_the_home_at_its_address_is_heard() {
    let p = Pairing::new(); // without the tick nobody answers from away
    let thinks = || FarBook::load(&p.d.0, HOMES).unwrap().set(&p.pin, |x| x.away = true).unwrap(); // it was ticked once
    thinks();
    let (at, home) = (nobody(), p.here());
    let a2 = at.clone();
    let opens = std::thread::spawn(move || {
        std::thread::sleep(Duration::from_secs(4));
        let l = TcpListener::bind(a2).unwrap();
        let (a, _) = l.accept().unwrap();
        let b = std::net::TcpStream::connect(home).unwrap();
        let (mut a2, mut b2) = (a.try_clone().unwrap(), b.try_clone().unwrap());
        let (mut a, mut b) = (a, b);
        std::thread::spawn(move || { let _ = std::io::copy(&mut a, &mut b); let _ = b.shutdown(std::net::Shutdown::Both); });
        std::thread::spawn(move || { let _ = std::io::copy(&mut b2, &mut a2); let _ = a2.shutdown(std::net::Shutdown::Both); });
    });
    let (r, steps, took) = p.reach(&at, &Stop::default());
    let r = r.unwrap_or_else(|f| panic!("{f:?}"));
    assert!(!r.away && steps.len() == 2 && (4.0..9.0).contains(&took), "{took} s, {steps:?}");
    opens.join().unwrap();
    closed(r);
    assert!(!reach::has(&p.d.0, &p.pin), "home said that there is no tick");
    thinks();
    p.r.remove(&p.h.0, &p.who()).unwrap();
    let (r, steps, took) = p.reach(&p.here(), &Stop::default());
    let f = why(r);
    assert!(!f.again && f.why.contains("doesn't know this device") && took < 1.5 && steps.len() == 1, "{f:?} after {took} s, {steps:?}");
}

/// Somewhere else another computer may have home's address: one that breaks off, or another person's OpenPMR. While the
/// public lookup network rests only that address is tried, and nobody there may end the tries.
#[test]
fn a_stranger_at_homes_address_does_not_end_the_tries() {
    let p = Pairing::ticked();
    p.r.away(&p.h.0, &p.who(), false).unwrap();
    let other = Pairing::new();
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let breaks_off = l.local_addr().unwrap().to_string();
    std::thread::spawn(move || {
        while let Ok((mut t, _)) = l.accept() {
            let _ = std::io::Read::read(&mut t, &mut [0; 2000]);
            let _ = std::io::Write::write_all(&mut t, &[21, 3, 3, 0, 2, 2, 40]);
        }
    });
    let mut said = Vec::new();
    for at in [breaks_off, other.here()] {
        let (pace, stop) = (reach::Pace::default(), Stop::default());
        stop.store(true, Ordering::SeqCst); // each try is over at once
        for _ in 0..5 {
            let _ = pace.reach(&p.at(&nobody()), &p.own, &p.d.0, &stop, &|_| ()).map(closed);
        }
        stop.store(false, Ordering::SeqCst);
        let t0 = Instant::now();
        let f = why(pace.reach(&p.at(&at), &p.own, &p.d.0, &stop, &|_| ()));
        assert!(t0.elapsed() < Duration::from_secs(8), "the lookup network rests");
        said.push(f.again);
    }
    assert_eq!(said, [true, true], "it goes on by itself");
    // home itself still has the last word
    p.r.remove(&p.h.0, &p.who()).unwrap();
    let (pace, stop) = (reach::Pace::default(), Stop::default());
    stop.store(true, Ordering::SeqCst);
    for _ in 0..5 {
        let _ = pace.reach(&p.at(&nobody()), &p.own, &p.d.0, &stop, &|_| ()).map(closed);
    }
    let f = why(pace.reach(&p.at(&p.here()), &p.own, &p.d.0, &Stop::default(), &|_| ()));
    assert!(!f.again && f.why == road::UNKNOWN, "{f:?}");
}

/// Somebody between the two passes the handshake on, and then says "no" in home's place, not encrypted as he hasn't the key.
#[test]
fn nobody_in_between_can_say_homes_last_word() {
    use std::io::{Read, Write};
    let p = Pairing::ticked();
    let (l, home) = (TcpListener::bind("127.0.0.1:0").unwrap(), p.here());
    let at = l.local_addr().unwrap().to_string();
    let th = std::thread::spawn(move || {
        let (mut a, _) = l.accept().unwrap();
        let mut b = std::net::TcpStream::connect(home).unwrap();
        let mut x = [0; 9000];
        let n = a.read(&mut x).unwrap();
        b.write_all(&x[..n]).unwrap();
        b.set_read_timeout(Some(Duration::from_millis(400))).unwrap();
        let mut from_home = 0;
        while let Ok(n @ 1..) = b.read(&mut x) {
            from_home += n;
            a.write_all(&x[..n]).unwrap();
        }
        let n = a.read(&mut x).unwrap(); // its last handshake message, which home never gets
        a.write_all(&[21, 3, 3, 0, 2, 2, 48]).unwrap(); // "unknown_ca", as home's own refusal reads
        let _ = a.read(&mut x);
        (from_home, n)
    });
    let f = road::line(&at, &p.pin, &p.own).err().expect("no line");
    let (from_home, n) = th.join().unwrap();
    assert!(from_home > 300 && n > 100 && f.again && f.why != road::UNKNOWN, "{f:?}");
}

/// Somewhere else a computer at home's address begins to answer and then says one byte at a time.
#[test]
fn a_stranger_who_says_one_byte_at_a_time_does_not_hold_the_device() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let at = l.local_addr().unwrap().to_string();
    std::thread::spawn(move || {
        let (mut t, _) = l.accept().unwrap();
        let _ = std::io::Read::read(&mut t, &mut [0; 2000]);
        let _ = std::io::Write::write_all(&mut t, &[22, 3, 3, 64, 0]); // a handshake message of 16 kB begins
        for _ in 0..60 {
            if std::io::Write::write_all(&mut t, &[2]).is_err() { return; }
            std::thread::sleep(Duration::from_millis(500));
        }
    });
    let d = Dir::new();
    let own = Own::load(Some(&d.0)).unwrap();
    let t0 = Instant::now();
    let f = road::line(&at, &"ab".repeat(32), &own).err().expect("no line");
    assert!(f.again && t0.elapsed() < Duration::from_secs(12), "{:?}", t0.elapsed());
}

/// Linux is on and Windows isn't, or the device has an older program: it can never come from away, so no tick is offered for
/// it, no secret waits at home, and nothing is ever asked for it in the lookup network.
#[test]
fn a_device_whose_program_has_no_line_from_away_gets_no_tick() {
    let p = Pairing::new();
    assert_eq!(p.tick(), Some(false), "one that has it does");
    ON_HERE.set(false);
    let (d, s) = (Dir::new(), p.r.code(true).map(|_| p.r.status(&p.h.0).unwrap()).unwrap());
    let own = Own::load(Some(&d.0)).unwrap();
    let (_, _, note) = road::pair(&format!("127.0.0.1:{}", s.port), &s.code, "windows", &own, &d.0).unwrap_or_else(|f| panic!("{}", f.why));
    ON_HERE.set(true);
    assert_eq!(note, None, "nothing went wrong");
    let waits = || book(&p.h, DEVICES).iter().any(|x| x.key == own.pin());
    let t0 = Instant::now(); // its name comes after the answer
    while waits() && t0.elapsed() < Duration::from_secs(3) {
        std::thread::sleep(Duration::from_millis(10));
    }
    let s = p.r.status(&p.h.0).unwrap();
    let it = s.devices.iter().find(|x| x.rec.key_hash == own.pin()).expect("the pairing stands");
    assert!(!waits() && it.away.is_none() && s.code_fate == "used", "{:?} {}", it.away, s.code_fate);
}

/// A line from away comes in by this computer's own address. That must not make every program that knocks from here one of the
/// addresses for which seats are kept, and which no limit for strangers holds (`MAX_FAR`).
#[test]
fn a_line_from_away_makes_no_address_a_paired_devices() {
    let p = Pairing::ticked();
    p.share(false);
    p.share(true); // a new start: nobody has come from anywhere yet
    let mut l = (0..3).find_map(|_| p.call().ok()).expect("a line");
    let r = p.talk(&mut l);
    assert!(p.r.status(&p.h.0).unwrap().devices[0].far);
    assert!(lock(&lock(&p.r.server).as_ref().unwrap().sh.homes).is_empty());
    drop(r);
}

/// Until the person at home sets the tick, a paired device that isn't at home asks nobody but home's own address: no lookup
/// network, no mobile data for it. It hears of the tick at once when it is connected, and else the next time it is.
#[test]
fn a_device_that_was_never_ticked_looks_for_nobody_from_away() {
    let p = Pairing::new();
    let away = |steps: &Steps| steps.iter().any(|s| matches!(s.1, Step::Away(_)));
    let (r, _, _) = p.reach(&p.here(), &Stop::default());
    closed(r.unwrap_or_else(|f| panic!("{f:?}")));
    let (r, steps, _) = p.reach(&nobody(), &Stop::default());
    assert!(why(r).again && !away(&steps) && !reach::has(&p.d.0, &p.pin), "{steps:?}");
    // the tick, while it is connected: its line begins again, and with that it knows
    let (r, _, _) = p.reach(&p.here(), &Stop::default());
    let r = r.unwrap_or_else(|f| panic!("{f:?}"));
    p.press(|r, d| r.away(d, &p.who(), true)).unwrap();
    let t0 = Instant::now();
    while !r.done.load(Ordering::Relaxed) {
        assert!(t0.elapsed() < Duration::from_secs(4), "its line begins again");
        std::thread::sleep(Duration::from_millis(10));
    }
    assert!(lock(&r.end).as_ref().is_some_and(|f| f.again && f.why.contains("from away")), "{:?}", lock(&r.end));
    closed(p.reach(&p.here(), &Stop::default()).0.unwrap_or_else(|f| panic!("{f:?}")));
    let (r, steps, _) = p.reach(&nobody(), &Stop::default());
    assert!(away(&steps));
    closed(r.unwrap_or_else(|f| panic!("{f:?}")));
}

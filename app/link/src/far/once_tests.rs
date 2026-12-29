// The one-time text (once.rs). These run only with the feature: `cargo test -p openpmr-link --features away-test once`,
// a run of its own. What keeps the feature out of every other program is tried in the ordinary suite (far_tests.rs).
use super::*;
use crate::far::device::{call, once_until};
use crate::far::record::{Side, Way, SEALED};
use crate::far::{book::DEVICES, for_a_test, lookup::tests::net, tests::Dir};
use crate::hub::Level;
use crate::remote::{Own, Remote, Remotes};
use std::net::Ipv4Addr;

fn alone(search: bool) -> Once { Once::new([5; 32], search, Arc::new(|_, _, _| Ok(()))).unwrap() }
fn note(say: Say) -> Note { Note { say, ways: vec![Way { ip: Ipv4Addr::new(20, 1, 2, 3), ports: vec![4000, 4001], kept: false }] } }

#[test]
fn a_text_is_whole_or_nothing() {
    for search in [false, true] {
        let t = alone(search).text;
        let s = t.write();
        assert_eq!((s.len(), Text::read(&s), t.search), (112, Some(t.clone()), search));
        assert_eq!(Text::read(&format!(" {}\n{} \r\n", &s[..50], &s[50..])), Some(t.clone()), "broken in two by a message");
        for i in 0..s.len() {
            let mut b = s.clone().into_bytes();
            b[i] = if b[i] == b'A' { b'B' } else { b'A' };
            assert_eq!(Text::read(std::str::from_utf8(&b).unwrap()), None, "letter {i} changed");
            assert_eq!(Text::read(&s[..i]), None, "cut after {i}");
        }
        assert_eq!(Text::read(&format!("{s}A")), None);
        assert!(like(&s) && like(&s[..30]) && !like("12345678") && !like(" 1234-5678 ") && !like(""));
        assert!(!format!("{t:?}").contains(&s[..8]));
    }
}

#[test]
fn a_call_is_opened_by_the_one_who_made_the_text_and_nobody_else() {
    let o = alone(false);
    let keys = |o: &Once| Keys::of(&o.text.pair().secret, Side::Device, 0);
    let (k, cert) = (keys(&o), [9; 32]);
    let b = o.text.seal_call(&k, &note(Say::Call), &cert, 77).unwrap();
    assert_eq!(b.len(), SEALED, "as long as every note");
    assert!(k.open(&b, 77).is_none(), "no note for whoever has only the text");
    assert!(!o.allows(&hex(&cert)), "nobody is let in before a call");
    assert_eq!(o.open_call(&k, &b, 77), Some(note(Say::Call)));
    assert!(o.allows(&hex(&cert)) && !o.allows(&hex(&[8; 32])));
    assert!(o.open_call(&k, &b, 78).is_none(), "under another number");
    for i in 0..b.len() {
        let mut x = b.clone();
        x[i] ^= 1;
        assert!(o.open_call(&k, &x, 77).is_none(), "byte {i} changed");
    }
    let here = o.text.seal_call(&k, &note(Say::Here), &cert, 79).unwrap();
    assert!(o.open_call(&k, &here, 79).is_none(), "no call");
    // the same text and a call kept from earlier, at a home that was started again: its private half is another
    let mut again = alone(false);
    again.text = o.text.clone();
    assert!(again.open_call(&k, &b, 77).is_none() && !again.allows(&hex(&cert)));
    // so many certificates at a time
    for i in 0..=NAMED as u8 {
        o.open_call(&k, &o.text.seal_call(&k, &note(Say::Call), &[i; 32], 80).unwrap(), 80).unwrap();
    }
    assert!(!o.allows(&hex(&cert)) && !o.allows(&hex(&[0; 32])) && o.allows(&hex(&[1; 32])));
}

#[test]
fn a_text_dies_by_the_timer_by_the_clock_and_with_its_home() {
    let s = Duration::from_secs;
    for (timer, clock_s, fate) in [
        (s(0), 0, None),
        (s(880), 880, None),
        (s(900), 0, Some(Fate::Expired)),   // the clock was set back
        (s(0), 900, Some(Fate::Expired)),   // the timer stood still while the computer slept
        (s(900), 900, Some(Fate::Expired)),
    ] {
        let mut o = alone(false);
        let k = Keys::of(&o.text.pair().secret, Side::Device, 0);
        let b = o.text.seal_call(&k, &note(Say::Call), &[9; 32], 1).unwrap();
        o.open_call(&k, &b, 1).unwrap();
        o.older(timer, clock_s);
        assert_eq!(o.fate(), fate, "{timer:?} {clock_s}");
        assert_eq!((o.open_call(&k, &b, 1).is_some(), o.allows(&hex(&[9; 32])), lock(&o.private).is_some()), (fate.is_none(), fate.is_none(), fate.is_none()));
        o.end();
        assert!(o.fate().is_some() && lock(&o.private).is_none(), "nothing is left to open a call with");
    }
}

struct Rig {
    r: Remotes,
    h: Dir,
    known: Vec<SocketAddrV4>,
    _net: mainline::Testnet,
}
impl Rig {
    fn new() -> Rig {
        let (n, known) = net();
        let t = Rig { r: Remotes::default(), h: Dir::new(), known, _net: n };
        Book::load(&t.h.0, DEVICES).unwrap().keep_known(t.known.clone()).unwrap();
        t.open();
        t
    }
    /// No radio at this home: the link inside says so in its first answer.
    fn open(&self) {
        self.r.switch(Arc::new(Mutex::new(None)), &self.h.0, "127.0.0.1:0".parse().unwrap(), true).unwrap();
        assert_eq!(self.r.status(&self.h.0).unwrap().away, "ready");
    }
    fn device(&self) -> (Dir, Own) {
        let d = Dir::new();
        Book::load(&d.0, HOMES).unwrap().keep_known(self.known.clone()).unwrap();
        let own = Own::load(Some(&d.0)).unwrap();
        (d, own)
    }
    fn file(&self) -> String { std::fs::read_to_string(self.h.0.join(DEVICES)).unwrap() }
}
fn join_by(t: &Text, d: &(Dir, Own), me: &str) -> Result<(), No> { once_until(&for_a_test(), &d.0 .0, t, me, &d.1, &AtomicBool::new(false)) }
fn known(d: &(Dir, Own)) -> usize { Book::load(&d.0 .0, HOMES).unwrap().pairs().len() }

#[test]
fn a_text_pairs_one_device_from_away_and_no_other() {
    let t = Rig::new();
    let o = t.r.once().unwrap();
    assert!(!t.file().contains(&format!("{:?}", o.text.pair().secret)[1..40]) && t.file().contains(r#""pairs":[]"#), "nothing of the text is on disk");
    let (d, late) = (t.device(), t.device());
    join_by(&o.text, &d, "tab\u{202e}let").unwrap();
    assert_eq!(o.fate(), Some(Fate::Used));
    let l = t.r.status(&t.h.0).unwrap().devices;
    assert_eq!((l.len(), l[0].rec.name.as_str(), l[0].rec.level, l[0].away, &l[0].rec.key_hash), (1, "tablet", Level::Tune, Some(true), &d.1.pin()));
    // the text is used up, also for the device that used it
    assert_eq!(join_by(&o.text, &late, "late"), Err(No::Said(Say::Used)));
    assert_eq!((t.r.status(&t.h.0).unwrap().devices.len(), known(&late)), (1, 0));
    // its own secret finds the home, and the link runs inside; after a restart of the home too
    for _ in 0..2 {
        let pin = hex(&o.text.home);
        let mut l = call(&for_a_test(), &d.0 .0, &pin, &d.1, Duration::ZERO).unwrap();
        let a = Remote::over(l.tcp.take().unwrap(), Some(&pin), &d.1).unwrap().hello().unwrap();
        assert_eq!(a.why, "no radio");
        drop(l);
        t.r.stop();
        t.open();
    }
}

/// "Stay reachable from away" is for devices on the list. A text works whatever it says, and the pairing begins that time.
#[test]
fn a_text_needs_no_time_to_stay_reachable_and_its_device_begins_one() {
    const { assert!(!crate::far::many::MANY, "the search is an option of the test's own command, which says whether it is on") };
    let t = Rig::new();
    let stay = || t.r.status(&t.h.0).unwrap().stay.map(|s| (s.hours, s.on)).unwrap();
    assert!(Book::load(&t.h.0, DEVICES).unwrap().stay().is_none() && !stay().1);
    let o = t.r.once().unwrap();
    let d = t.device();
    join_by(&o.text, &d, "tablet").unwrap();
    assert_eq!(stay(), (crate::far::book::STAY, true));
    assert!(!t.file().contains(super::KEY), "the text's own pair is not on disk with it");
    // each end's file has the try in it, and nothing of the text
    for (dir, words) in [(&d.0 .0, "device, with a text; "), (&t.h.0, "home: a device calls; ")] {
        let t0 = Instant::now();
        let l = loop {
            let l = std::fs::read_to_string(dir.join(crate::far::tries::FILE)).unwrap_or_default();
            if l.contains(words) || t0.elapsed() > Duration::from_secs(20) {
                break l;
            }
            std::thread::sleep(Duration::from_millis(50));
        };
        assert!(l.contains(words) && l.contains("text") && !l.contains(&o.text.write()) && !l.contains("127."), "{l}");
    }
}

/// A folder of the build before this one: a ticked device and no word of a time. Nobody gets in until a run sets one.
#[test]
fn the_device_of_an_older_folder_gets_in_once_the_run_has_set_the_time() {
    let t = Rig::new();
    let o = t.r.once().unwrap();
    let d = t.device();
    join_by(&o.text, &d, "tablet").unwrap();
    t.r.stop();
    let file = t.h.0.join(DEVICES);
    let mut v: serde_json::Value = serde_json::from_str(&t.file()).unwrap();
    assert!(v.as_object_mut().unwrap().remove("stay").is_some());
    std::fs::write(&file, v.to_string()).unwrap();
    t.open();
    let pin = hex(&o.text.home);
    let line = || call(&for_a_test(), &d.0 .0, &pin, &d.1, Duration::ZERO);
    assert!(line().is_err());
    t.r.stay(&t.h.0, 6).unwrap();
    assert!((0..3).any(|_| line().is_ok()));
}

#[test]
fn of_two_devices_at_once_one_gets_in() {
    let t = Rig::new();
    let o = t.r.once().unwrap();
    let l = [t.device(), t.device()];
    let got: Vec<_> = std::thread::scope(|s| {
        let h: Vec<_> = l.iter().map(|d| s.spawn(|| join_by(&o.text, d, "one of two"))).collect();
        h.into_iter().map(|h| h.join().unwrap()).collect()
    });
    let first = got.iter().position(|g| g.is_ok()).unwrap_or_else(|| panic!("{got:?}"));
    // the other one's line may have been cut off with the text's end: it hears why when it tries again, as the connector does
    let other = if got[1 - first] == Err(No::Line) { join_by(&o.text, &l[1 - first], "again") } else { got[1 - first] };
    assert_eq!(other, Err(No::Said(Say::Used)));
    let st = t.r.status(&t.h.0).unwrap().devices;
    assert_eq!((st.len(), &st[0].rec.key_hash), (1, &l[first].1.pin()));
    assert_eq!((known(&l[first]), known(&l[1 - first])), (1, 0));
}

/// The list takes its time with the first device, until the second has confirmed too: that one is told "used".
#[test]
fn while_one_device_is_put_on_the_list_no_other_gets_on_it() {
    let t = Rig::new();
    let o = t.r.once().unwrap();
    let o2 = Arc::downgrade(&o);
    *lock(&o.hold) = Some(Arc::new(move || {
        let t0 = Instant::now();
        while t0.elapsed() < Duration::from_secs(30) && o2.upgrade().map_or(false, |o| o.confirmed.load(Ordering::SeqCst) < 2) {
            std::thread::sleep(Duration::from_millis(10));
        }
    }));
    let l = [t.device(), t.device()];
    // the first may lose patience with the home meanwhile: what it hears isn't this test's
    let (_, other) = std::thread::scope(|s| {
        let first = s.spawn(|| join_by(&o.text, &l[0], "one of two"));
        let t0 = Instant::now();
        while o.confirmed.load(Ordering::SeqCst) == 0 && t0.elapsed() < Duration::from_secs(40) {
            std::thread::sleep(Duration::from_millis(10));
        }
        let other = join_by(&o.text, &l[1], "one of two"); // while the first is being put on the list
        (first.join().unwrap(), other)
    });
    assert_eq!(o.confirmed.load(Ordering::SeqCst), 2, "both were there at once: {other:?}");
    assert_eq!(other, Err(No::Said(Say::Used)));
    assert_eq!(t.r.status(&t.h.0).unwrap().devices.len(), 1);
    assert_eq!(known(&l[1]), 0);
}

/// The list takes longer than a pairing may: the device is on it, so the text is used up.
#[test]
fn a_device_that_gets_on_the_list_late_has_used_the_text_up() {
    let t = Rig::new();
    let (d, o) = (t.device(), t.r.once().unwrap());
    *lock(&o.hold) = Some(Arc::new(|| std::thread::sleep(PAIRS + Duration::from_secs(1))));
    let _ = join_by(&o.text, &d, "tablet");
    let t0 = Instant::now();
    while o.fate().is_none() && t0.elapsed() < Duration::from_secs(5) {
        std::thread::sleep(Duration::from_millis(50));
    }
    assert_eq!((t.r.status(&t.h.0).unwrap().devices.len(), o.fate()), (1, Some(Fate::Used)));
}

#[test]
fn after_its_time_or_a_restart_the_text_is_dead_and_says_so() {
    let t = Rig::new();
    let d = t.device();
    let o = t.r.once().unwrap();
    while !o.placed.load(Ordering::SeqCst) {
        std::thread::sleep(Duration::from_millis(50));
    }
    o.end();
    assert_eq!(join_by(&o.text, &d, "late"), Err(No::Said(Say::Expired)));
    // and the home that is closed with a text in hand
    let o = t.r.once().unwrap();
    while !o.placed.load(Ordering::SeqCst) {
        std::thread::sleep(Duration::from_millis(50));
    }
    t.r.stop();
    assert_eq!(join_by(&o.text, &d, "late"), Err(No::Said(Say::Expired)));
    t.open();
    assert_eq!(join_by(&o.text, &d, "late"), Err(No::Said(Say::Expired)));
    assert_eq!((t.r.status(&t.h.0).unwrap().devices.len(), known(&d)), (0, 0));
}

/// A pairing that the home could not keep leaves the text alive, and at the device what was there before.
#[test]
fn a_home_that_can_not_write_uses_no_text_up() {
    let t = Rig::new();
    let d = t.device();
    let o = t.r.once().unwrap();
    let pairs = t.h.0.join("remote-devices.json");
    let _ = std::fs::remove_file(&pairs);
    std::fs::create_dir_all(pairs.join("in the way")).unwrap();
    assert_eq!(join_by(&o.text, &d, "tablet"), Err(No::Line), "{pairs:?}");
    assert_eq!((o.fate(), known(&d), t.r.status(&t.h.0).unwrap().devices.len()), (None, 0, 0));
    std::fs::remove_dir_all(&pairs).unwrap();
    join_by(&o.text, &d, "tablet").unwrap();
    assert_eq!((o.fate(), known(&d)), (Some(Fate::Used), 1));
}

#[test]
fn this_build_opens_no_real_radio() {
    let d = Dir::new();
    std::os::unix::fs::symlink("/dev/null", d.0.join("radio")).unwrap();
    for p in ["/dev/ttyACM0", "/dev/pts/../null", "COM5", "", "/dev/ptmx", d.0.join("radio").to_str().unwrap()] {
        let e = crate::road::cable(p, 115_200, true, false).err().unwrap();
        assert!(e.contains("opens no real radio"), "{p}: {e}");
    }
}

#[test]
fn the_device_stops_trying_a_text_by_itself() {
    let t = Tries::default();
    assert!(!t.over("a") && !t.over(" a "));
    lock(&t.0).as_mut().unwrap().1 -= LIFE;
    assert!(t.over("a"));
    assert!(!t.over("b"), "a new text starts anew");
}

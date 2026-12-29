// Pairing at home only (near.rs), through the server and TLS: a device on each network of `near::tests::places`, by an
// address of this computer's own that stands for it.
use super::*;
use crate::near::tests::places;
use std::cell::RefCell;
use std::rc::Rc;

type Look = Rc<dyn Fn() -> Option<Ipv4Addr>>;
thread_local! {
    static LOOK: RefCell<Option<Look>> = const { RefCell::new(None) };
}
/// In place of the look at this computer's cards for the address on the page, on the thread of a test that set one.
pub fn looked() -> Option<Option<Ipv4Addr>> {
    let f = LOOK.with(|l| l.borrow().clone());
    f.map(|f| f())
}

const HOME: u8 = 0;
const VPN: u8 = 1;

/// A connection from network `place` that says nothing.
fn silent(s: &Server, place: u8) -> TcpStream { silent_at(s, [127, 9, 0, place]) }
fn silent_at(s: &Server, ip: [u8; 4]) -> TcpStream {
    let k = socket2::Socket::new(socket2::Domain::IPV4, socket2::Type::STREAM, None).unwrap();
    k.bind(&SocketAddr::from((ip, 0)).into()).unwrap();
    k.connect(&s.addr().into()).unwrap();
    k.into()
}
/// A device's line from network `place`.
fn from(s: &Server, place: u8, own: &Own) -> Result<Remote, String> { Remote::over(silent(s, place), None, own) }
fn tries(s: &Server) -> u8 { lock(&s.sh.code).as_ref().map_or(0, |c| c.left) }
fn waiting(rig: &Rig) -> Server {
    let mut c = rig.cfg();
    c.backoff = Duration::from_secs(5);
    Server::start(rig.slot(), c).unwrap()
}

#[test]
fn with_a_code_open_only_a_device_on_the_home_network_gets_in() {
    let rig = Rig::new();
    let s = waiting(&rig);
    for (i, (what, near)) in places().into_iter().enumerate() {
        s.new_code().unwrap();
        assert!(!s.far(), "a new code starts clean");
        let own = Own::make().unwrap();
        if !near {
            // The code itself is right, and it is refused as any stranger is: in TLS, before a word of ours.
            let e = from(&s, i as u8, &own).err().unwrap_or_else(|| panic!("{what} got in"));
            assert!(e.contains("AccessDenied") || e.contains("alert"), "{what}: {e}");
            assert_eq!((tries(&s), s.far(), s.code().1), (CODE_TRIES, true, ""), "{what}: no try used, and the page says one came");
            assert!(lock(&s.sh.failed).is_empty() && lock(&s.sh.store).find(&own.pin()).is_none(), "{what}");
        }
        // The right device, by the very same code.
        let place = if near { i as u8 } else { HOME };
        let own = Own::make().unwrap();
        from(&s, place, &own).unwrap().pair(&code(&s), "a device").unwrap_or_else(|e| panic!("{what}: {e}"));
        assert!(lock(&s.sh.store).find(&own.pin()).is_some(), "{what}");
        lock(&s.sh.store).book.devices.clear(); // the list holds 16
    }
}

#[test]
fn a_paired_device_connects_from_anywhere_but_pairs_again_only_at_home() {
    let rig = Rig::new();
    let s = waiting(&rig);
    let own = paired(&s, Level::Tune).own;
    let was = lock(&s.sh.store).find(&own.pin()).unwrap().paired_s;
    rig.wall.fetch_add(100, Ordering::Relaxed);
    assert!(from(&s, VPN, &own).unwrap().hello().unwrap().ok);
    s.new_code().unwrap();
    assert!(from(&s, VPN, &own).unwrap().hello().unwrap().ok, "a code on show changes nothing for it");
    assert!(!s.far());
    let e = from(&s, VPN, &own).unwrap().pair(&code(&s), "a device").unwrap_err();
    assert!(!e.is_empty() && e != "wait", "closed without a word: {e}");
    assert_eq!((tries(&s), s.far()), (CODE_TRIES, true));
    assert!(lock(&s.sh.failed).is_empty());
    assert_eq!(lock(&s.sh.store).find(&own.pin()).unwrap().paired_s, was);
    from(&s, HOME, &own).unwrap().pair(&code(&s), "a device").unwrap();
    assert_eq!(lock(&s.sh.store).find(&own.pin()).unwrap().paired_s, was + 100);
}

/// The seats that strangers from away hold now, by address.
fn far(s: &Server) -> Vec<usize> {
    let mut n: Vec<usize> = lock(&s.sh.conns).2.values().copied().collect();
    n.sort();
    n
}

#[test]
fn whatever_strangers_from_away_hold_a_new_device_at_home_gets_a_seat() {
    let rig = Rig::new();
    let s = waiting(&rig);
    // One paired device has come from network 4 already, the other never from away.
    let (known, new) = (paired(&s, Level::Listen).own.clone(), paired(&s, Level::Listen).own.clone());
    drop(from(&s, 4, &known).unwrap().hello().unwrap());
    assert!(soon(|| s.conns() == 0));
    let alone: Vec<_> = (0..MAX_STRANGERS).map(|_| silent(&s, VPN)).collect();
    assert!(soon(|| s.conns() == MAX_FAR_EACH && far(&s) == [MAX_FAR_EACH]));
    assert_eq!(s.full(), "", "one address can't fill them");
    drop(from(&s, 5, &new).unwrap().hello().unwrap());
    // Three addresses hold all they can, and go on asking.
    let more: Vec<_> = (0..3 * MAX_STRANGERS).map(|i| silent(&s, 1 + (i % 3) as u8)).collect();
    assert!(soon(|| s.full() == "far" && far(&s) == [2, 3, 3] && s.conns() == MAX_FAR));
    assert!(from(&s, 6, &new).and_then(|mut r| r.hello()).is_err(), "from an address of its own away from home there is no seat now");
    assert!(from(&s, 4, &known).unwrap().hello().unwrap().ok, "one that a paired device has come from needs none of theirs");
    // (a silent line keeps its seat for 5 s: what is refused is looked at before the slower pairings)
    for _ in 0..3 {
        s.new_code().unwrap();
        from(&s, HOME, &Own::make().unwrap()).unwrap().pair(&code(&s), "a device").unwrap();
    }
    assert_eq!(s.full(), "far");
    drop((alone, more));
    assert!(soon(|| s.conns() == 0) && far(&s).is_empty());
    assert!(from(&s, 6, &new).unwrap().hello().unwrap().ok, "they left, and so did their count");
    rig.later(FULL_FOR);
    assert_eq!(s.full(), "", "the page stops saying it");
}

/// The line from away (far/) comes by the pipe inside this computer, which near.rs doesn't count as near in a program. Its
/// key was checked outside already: it takes no stranger's seat, and gets in while strangers hold them all.
#[test]
fn the_line_from_away_needs_no_strangers_seat() {
    let rig = Rig::new();
    let s = waiting(&rig);
    let own = paired(&s, Level::Listen).own.clone();
    // the pipe, from an address that isn't near, as 127.0.0.1 isn't outside the tests
    let line = |key: &Own| {
        let door = TcpListener::bind("127.0.0.1:0").unwrap();
        let k = socket2::Socket::new(socket2::Domain::IPV4, socket2::Type::STREAM, None).unwrap();
        k.bind(&SocketAddr::from(([127, 9, 0, VPN], 0)).into()).unwrap();
        k.connect(&door.local_addr().unwrap().into()).unwrap();
        (s.from_away())(door.accept().unwrap().0, unhex(&key.pin()).unwrap().try_into().unwrap());
        Remote::over(k.into(), None, key)
    };
    let mut l = line(&own).unwrap();
    assert!(l.hello().unwrap().ok);
    assert!(far(&s).is_empty(), "it took a stranger's seat");
    drop(l);
    let held: Vec<_> = (0..3 * MAX_STRANGERS).map(|i| silent(&s, 1 + (i % 3) as u8)).collect();
    assert!(soon(|| s.full() == "far" && far(&s) == [2, 3, 3]));
    assert!(line(&own).unwrap().hello().unwrap().ok, "strangers hold every seat, and it gets in");
    assert!(line(&Own::make().unwrap()).and_then(|mut r| r.hello()).is_err(), "a key that isn't on the list doesn't");
    drop(held);
}

/// The look at the system takes time that nobody at home should wait for: an address that holds its seats gets no more of it.
#[test]
fn an_address_that_holds_its_seats_is_turned_away_without_a_look() {
    let rig = Rig::new();
    let s = waiting(&rig);
    let looks = || crate::near::tests::LOOKS.load(Ordering::Relaxed);
    let held: Vec<_> = (0..MAX_FAR_EACH).map(|_| silent_at(&s, [127, 9, 2, 1])).collect();
    assert!(soon(|| far(&s) == [MAX_FAR_EACH]));
    for _ in 0..MAX_STRANGERS {
        let mut c = silent_at(&s, [127, 9, 2, 1]);
        c.set_read_timeout(Some(W)).unwrap();
        assert!(matches!(c.read(&mut [0; 1]), Ok(0)), "closed without a word");
    }
    assert_eq!((looks(), s.conns()), (MAX_FAR_EACH, MAX_FAR_EACH));
    drop(held);
}

#[test]
fn the_page_says_when_every_seat_is_taken() {
    let rig = Rig::new();
    let s = waiting(&rig);
    let held: Vec<_> = [HOME, 12, 13].iter().flat_map(|p| (0..MAX_STRANGERS).map(|_| silent(&s, *p)).collect::<Vec<_>>()).collect();
    assert!(soon(|| s.full() == "all"));
    s.sh.turned_away("far");
    assert_eq!((s.full(), s.conns()), ("all", MAX_CONNS - KEPT), "the worse of the two is said");
    drop(held);
    rig.later(FULL_FOR);
    s.sh.turned_away("far");
    assert_eq!(s.full(), "far");
}

#[test]
fn the_cards_are_looked_up_with_no_lock_held_and_none_is_said() {
    let rig = Rig::new();
    let dir = std::env::temp_dir().join(format!("openpmr-look-{}", std::process::id()));
    let r = Rc::new(Remotes::default());
    let (r2, looks, at) = (r.clone(), Rc::new(Cell::new(0)), Rc::new(Cell::new(None)));
    let (l2, a2) = (looks.clone(), at.clone());
    LOOK.with(|l| {
        *l.borrow_mut() = Some(Rc::new(move || {
            // What "Cut them off" takes is free while the system thinks.
            assert!(r2.server.try_lock().is_ok() && r2.store.try_lock().is_ok());
            assert!(lock(&r2.store).as_ref().unwrap().try_lock().is_ok());
            l2.set(l2.get() + 1);
            a2.get()
        }))
    });
    let st = r.status(&dir).unwrap();
    assert_eq!((looks.get(), st.no_card, st.address.as_str()), (0, false, ""), "off: nothing to look for");
    r.switch(rig.slot(), &dir, "127.0.0.1:0".parse().unwrap(), true).unwrap();
    let st = r.status(&dir).unwrap();
    assert_eq!((looks.get(), st.no_card, st.address.as_str()), (1, true, ""), "no card that a device could pair over");
    at.set(Some(Ipv4Addr::new(192, 168, 1, 10)));
    let st = r.status(&dir).unwrap();
    assert_eq!((looks.get(), st.no_card, st.address.as_str(), st.full.as_str()), (2, false, "192.168.1.10", ""));
    r.stop();
    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn the_page_says_why_a_code_ran_out_unused() {
    let rig = Rig::new();
    let s = waiting(&rig);
    for (place, fate) in [(None, "old"), (Some(VPN), "far")] {
        s.new_code().unwrap();
        place.map(|p| from(&s, p, &Own::make().unwrap()).err().expect("refused"));
        rig.later(CODE_LIFE);
        assert_eq!((s.code(), s.far()), ((None, fate), false));
    }
}

/// Everything the server can be told is here: a field that is new has to be looked at, that it doesn't reach the rule.
#[test]
fn no_setting_reaches_the_rule() {
    let Config { dir: _, bind: _, wall: _, clock: _, store: _, backoff: _, idle: _ } = Rig::new().cfg();
    let src = include_str!("remote.rs");
    assert_eq!(src.matches("near::near(").count(), 1);
    assert!(src.contains("let near = crate::near::near(&tcp);\n"), "nothing beside the rule decides");
    assert_eq!((src.matches("let near").count(), src.matches("doors.near").count(), src.matches("ServerConnection::new(if near { doors.near } else { doors.far })").count()), (1, 1, 1));
    assert!(!src.contains("env::") && !src.contains("cfg!("), "a word from outside, or a kind of build, could reach the rule");
    assert!(src.contains("    crate::near::address(sent_from())\n}"), "the address on the page is the home network's or none");
    assert_eq!(src.matches("near: ").count(), 7, "a new `near` in remote.rs has to be looked at");
    assert_eq!(include_str!("road.rs").matches("if !near::reached(&tcp) {").count(), 1);
}

/// What both ends say starts the same.
#[test]
fn both_ends_say_what_to_do() {
    let rule = "Both devices have to be on the same home network to pair.";
    assert!(crate::near::APART.starts_with(rule));
    assert!(include_str!("../../../web/remote-ui.js").contains(rule));
}

/// The system's look at the cards hangs, for the page and for every connection that comes in: whoever wants the devices
/// out waits for none of it.
#[test]
fn every_way_to_shut_the_devices_out_works_while_the_look_hangs() {
    use std::sync::mpsc::channel;
    let rig = Rig::new();
    let dir = std::env::temp_dir().join(format!("openpmr-hang-{}", std::process::id()));
    let r = Arc::new(Remotes::default());
    let bind: SocketAddr = "127.0.0.1:0".parse().unwrap();
    r.switch(rig.slot(), &dir, bind, true).unwrap();
    let ((go, wait), (started, began), (done, end)) = (channel::<()>(), channel(), channel());
    let (r2, d2) = (r.clone(), dir.clone());
    let look = std::thread::spawn(move || {
        LOOK.with(|l| {
            *l.borrow_mut() = Some(Rc::new(move || {
                let _ = started.send(());
                let _ = wait.recv();
                None
            }))
        });
        r2.status(&d2).unwrap().on
    });
    began.recv_timeout(W).unwrap();
    let at = lock(&r.server).as_ref().unwrap().addr();
    let _held: Vec<_> = (0..30u8)
        .map(|i| {
            let k = socket2::Socket::new(socket2::Domain::IPV4, socket2::Type::STREAM, None).unwrap();
            k.bind(&SocketAddr::from(([127, 9, 7, 7 + i / 8], 0)).into()).unwrap();
            k.connect(&at.into()).unwrap();
            k
        })
        .collect();
    assert!(soon(|| lock(&r.server).as_ref().unwrap().conns() == MAX_CONNS - KEPT), "every seat is held by a look that hangs");
    let (r3, d3, slot) = (r.clone(), dir.clone(), rig.slot());
    std::thread::spawn(move || {
        r3.code(true).unwrap();
        r3.cut(&d3).unwrap();
        r3.remove(&d3, "nobody").unwrap();
        r3.code(false).unwrap();
        r3.stop_seen();
        r3.switch(slot, &d3, bind, false).unwrap();
        let _ = done.send(());
    });
    let ok = end.recv_timeout(Duration::from_secs(2)).is_ok();
    go.send(()).unwrap();
    let on = look.join().unwrap();
    let _ = std::fs::remove_dir_all(&dir);
    assert!(ok, "one of them waited for the system");
    assert!(!on, "the answer that came late says that the switch is off");
}

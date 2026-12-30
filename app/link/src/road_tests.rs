// road.rs: the homes a device knows, addresses, and words. The line itself is tried end to end, over a road that can
// stall and break, by app/connector/tests/run.py, which uses `home_end` below as the computer at home.
use super::*;
use crate::remote::Remotes;

fn folder(name: &str) -> std::path::PathBuf {
    let d = std::env::temp_dir().join(format!("openpmr-road-{name}-{}", std::process::id()));
    std::fs::create_dir_all(&d).unwrap();
    d
}

#[test]
fn a_home_is_kept_by_name_and_one_computer_is_kept_once() {
    let d = folder("homes");
    let h = |name: &str, pin: &str| Home { name: name.into(), address: "192.168.1.20".into(), pin: pin.into(), code: String::new() };
    assert_eq!(homes(&d).unwrap(), vec![]);
    keep_home(&d, h("cabin", "aa")).unwrap();
    keep_home(&d, h("house", "bb")).unwrap();
    keep_home(&d, h("cottage", "aa")).unwrap(); // the same computer, paired again under another name
    assert_eq!(homes(&d).unwrap(), vec![h("house", "bb"), h("cottage", "aa")]);
    forget_home(&d, "house").unwrap();
    assert_eq!(homes(&d).unwrap().len(), 1);
    std::fs::write(d.join(HOMES), "not a list").unwrap();
    assert!(homes(&d).is_err());
    assert!(keep_home(&d, h("house", "bb")).is_err(), "a list that can't be read is never written over");
    std::fs::remove_dir_all(&d).unwrap();
}

#[test]
fn an_address_may_have_a_port_and_stays_in_private_networks() {
    let one = |s: &str| places(s).unwrap()[0].to_string();
    assert_eq!(one(" 192.168.1.20 "), "192.168.1.20:7171");
    assert_eq!(one("192.168.1.20:9000"), "192.168.1.20:9000");
    assert_eq!(one("fd00::1"), "[fd00::1]:7171");
    assert_eq!(one("[fd00::1]:9000"), "[fd00::1]:9000");
    assert!(!places("").unwrap_err().again);
    let f = knock("192.0.2.1").unwrap_err();
    assert!(!f.again && f.why.contains("open internet"), "{f:?}");
}

#[test]
fn a_code_that_can_not_be_one_is_never_sent() {
    let own = Own::make().unwrap();
    for c in ["", "1234567", "123456789", "1234567a"] {
        assert!(pair("192.0.2.1", c, "me", &own, &std::env::temp_dir()).unwrap_err().why.contains("8 digits"), "{c}");
    }
}

#[test]
fn a_device_that_is_not_near_says_so_and_sends_nothing() {
    use std::io::Read;
    // 127.9.0.1 stands for a VPN's far end (near_tests.rs).
    let l = std::net::TcpListener::bind("127.9.0.1:0").unwrap();
    let e = pair(&l.local_addr().unwrap().to_string(), "12345678", "me", &Own::make().unwrap(), &std::env::temp_dir()).unwrap_err();
    assert_eq!(e, never(near::APART));
    let mut got = Vec::new();
    l.accept().unwrap().0.read_to_end(&mut got).unwrap();
    assert!(got.is_empty(), "{} bytes went out", got.len());
}

#[test]
fn a_paired_home_can_move_to_another_address_but_keeps_its_pin() {
    let d = folder("move");
    let h = Home { name: "House".into(), address: "192.168.1.20".into(), pin: "ab".into(), code: String::new() };
    keep_home(&d, h.clone()).unwrap();
    move_home(&d, "House", " 100.64.0.9 ").unwrap();
    assert_eq!(homes(&d).unwrap(), [Home { address: "100.64.0.9".into(), ..h }]);
    assert!(move_home(&d, "Cabin", "100.64.0.9").is_err() && move_home(&d, "House", " ").is_err());
    assert_eq!(homes(&d).unwrap()[0].address, "100.64.0.9");
    std::fs::remove_dir_all(&d).unwrap();
}

#[test]
fn what_ends_by_a_persons_hand_is_not_tried_again() {
    for (w, again) in [("cut", false), ("removed", false), ("off", false), ("closing", true), ("again", false), ("not saved", false), ("no radio", true), ("full", true), ("wait", true), ("slow", true), ("", true)] {
        assert_eq!(last_word(w).again, again, "{w}");
    }
}

/// Not a test: the home app without its window, for connector/tests/run.py. HOME_PORT is the simulated radio's port,
/// HOME_DIR a folder, HOME_BIND the address it listens on (127.0.0.1). Orders on standard input: code, tune, listen, away (its tick), cut, let, remove, off, on, close and open (the
/// app, its switch left on), who (stopped a sending), far (one that isn't near asked to pair), page (the person at the page asks for control), quit. Answers a line each.
#[test]
#[ignore]
fn home_end() {
    use crate::hub::{frame, t, Delivery, Role};
    use std::io::BufRead;
    let (Ok(port), Ok(dir)) = (std::env::var("HOME_PORT"), std::env::var("HOME_DIR")) else { return };
    let say = |s: &str| {
        let mut o = std::io::stderr();
        writeln!(o, "home: {s}").unwrap();
    };
    if std::env::var_os("HOME_AWAY").is_some() {
        far::ON_HERE.set(true); // the sealed lab's (../lab/far-lab.sh): the line from away, for this test program alone
    }
    let dir = std::path::PathBuf::from(dir);
    let road = cable(&port, 115_200, true, false).unwrap();
    let page = road.hub.attach(Role::Local, Box::new(|d| matches!(d, Delivery::Bytes(_) | Delivery::Lost(_))));
    road.hub.from_client(page, &frame(t::HELLO, 1, &[1, 6, 0, 4, 0]));
    let t0 = Instant::now();
    while !road.hub.session_open() {
        assert!(t0.elapsed() < Duration::from_secs(5), "the simulated radio is silent");
        std::thread::sleep(Duration::from_millis(10));
    }
    let slot = Arc::new(Mutex::new(Some(road.hub.clone())));
    let bind = { std::net::TcpListener::bind((std::env::var("HOME_BIND").unwrap_or("127.0.0.1".into()), 0)).unwrap().local_addr().unwrap() };
    let r = Remotes::default();
    r.switch(slot.clone(), &dir, bind, true).unwrap();
    say(&bind.port().to_string());
    let store = r.store(&dir).unwrap();
    let held = Arc::new(AtomicBool::new(false));
    let each = |f: &dyn Fn(&str) -> Result<(), String>| {
        let l = lock(&store).list(); // let go before f, which takes it
        l.iter().for_each(|p| f(&p.key_hash).unwrap());
    };
    for line in std::io::stdin().lock().lines() {
        let line = line.unwrap();
        match line.trim() {
            "code" => {
                r.code(true).unwrap();
                say(&r.status(&dir).unwrap().code);
                continue;
            }
            "tune" => each(&|k| r.level(&dir, k, Level::Tune)),
            "listen" => each(&|k| r.level(&dir, k, Level::Listen)),
            "away" => each(&|k| r.away(&dir, k, true)),
            "cut" => r.cut(&dir).unwrap(),
            "let" => each(&|k| r.let_in(&dir, k)),
            "remove" => each(&|k| r.remove(&dir, k)),
            "off" => r.switch(slot.clone(), &dir, bind, false).unwrap(),
            "on" => r.switch(slot.clone(), &dir, bind, true).unwrap(),
            "close" => r.stop(),
            "open" => r.run(slot.clone(), &dir, bind),
            "who" => {
                say(&r.status(&dir).unwrap().stopped);
                continue;
            }
            "far" => {
                say(&r.status(&dir).unwrap().code_far.to_string());
                continue;
            }
            "page" => {
                road.hub.from_client(page, &frame(t::CONTROL, 9, &[1]));
            }
            // the page's key, held down: it repeats PTT on, as web/ does. "loose": the page is gone without a word
            "hold" => {
                held.store(true, Ordering::Relaxed);
                let (hub, held) = (road.hub.clone(), held.clone());
                std::thread::spawn(move || {
                    while held.load(Ordering::Relaxed) {
                        hub.from_client(page, &frame(t::PTT, 10, &[1]));
                        std::thread::sleep(Duration::from_millis(250));
                    }
                });
            }
            "loose" => held.store(false, Ordering::Relaxed),
            "quit" => break,
            _ => {}
        }
        say("ok");
    }
    r.stop();
    road.hub.close();
}

#[test]
fn a_line_that_stands_still_says_so_and_a_quiet_one_does_not() {
    let t0 = Instant::now();
    let at = |ms: u64| t0 + Duration::from_millis(ms);
    let f = Flow::new(t0);
    assert!(!f.asks(at(900)) && f.asks(at(1000)) && !f.asks(at(1900)), "asked once a second");
    f.heard(at(1100)); // the answer
    assert!(!f.still(at(3000)));
    assert!(f.asks(at(2100)) && f.asks(at(3100)));
    assert!(f.still(at(3100)) && f.still(at(9000)));
    f.heard(at(9100));
    assert!(!f.still(at(9100)));
}

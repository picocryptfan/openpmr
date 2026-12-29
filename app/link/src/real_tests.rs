// real.rs on a radio that is played here, on a pseudo-terminal. No test has a real one.
use super::*;
use serialport::{SerialPort, TTYPort};
use std::io::{Read, Write};
use std::sync::atomic::{AtomicBool, Ordering};

/// A row whose value the radio says doesn't hold: it comes as 0.
const EMPTY: i32 = i32::MIN;
/// Answers HELLO, PING and SET_GET, and keeps every frame that reached it.
struct Played {
    path: String,
    rows: Arc<Mutex<HashMap<u16, i32>>>,
    got: Arc<Mutex<Vec<(u8, Vec<u8>)>>>,
    out: Arc<AtomicBool>,
}
impl Drop for Played {
    fn drop(&mut self) { self.out.store(true, Ordering::SeqCst) }
}
fn play() -> Played {
    let (mut far, near) = TTYPort::pair().unwrap();
    let path = near.name().unwrap();
    far.set_timeout(Duration::from_millis(20)).unwrap();
    let rows: HashMap<u16, i32> = std::iter::once((TX_LOCK, 1)).chain(STARTS_TX.iter().map(|r| (*r, 0))).collect();
    let p = Played { path, rows: Arc::new(Mutex::new(rows)), got: Arc::default(), out: Arc::default() };
    let (rows, got, out) = (p.rows.clone(), p.got.clone(), p.out.clone());
    std::thread::spawn(move || {
        drop(near); // the program alone has it open, as a real port
        let (mut dec, mut b) = (Decoder::default(), [0; 4096]);
        while !out.load(Ordering::SeqCst) {
            let n = far.read(&mut b).unwrap_or_else(|_| {
                std::thread::sleep(Duration::from_millis(2)); // nobody has the port open
                0
            });
            for f in dec.feed(&b[..n], Instant::now()) {
                lock(&got).push((f.ty, f.payload.clone()));
                let say = match f.ty {
                    t::HELLO => Some((t::HELLO_ACK, [&[1, 6, 0, 4, 1, 0, 31, 5, 0, 0, 0, 3][..], b"sim", &[0; 4]].concat())),
                    t::PING => Some((t::PONG, f.payload)),
                    t::SET_GET => {
                        let row = u16::from_le_bytes([f.payload[0], f.payload[1]]);
                        lock(&rows).get(&row).map(|v| (t::SETTING, [&f.payload[..], &[u8::from(*v != EMPTY)], &(if *v == EMPTY { 0 } else { *v }).to_le_bytes(), &[0; 9]].concat()))
                    }
                    _ => None,
                };
                if let Some((ty, p)) = say {
                    let _ = far.write_all(&frame(ty, f.seq, &p));
                }
            }
        }
    });
    p
}
/// The run before may hold the port for another moment.
fn open(p: &Played) -> Result<Real, String> {
    let t0 = Instant::now();
    loop {
        match Real::open(&p.path) {
            Err(e) if (e.contains("exclusive lock") || e.contains("busy")) && t0.elapsed() < Duration::from_secs(3) => std::thread::sleep(Duration::from_millis(50)),
            r => return r,
        }
    }
}
fn no(p: &Played) -> String { open(p).err().expect("refused") }

#[test]
fn a_real_radio_is_opened_only_with_its_tx_lock_on() {
    let p = play();
    open(&p).unwrap().watch().unwrap();
    lock(&p.rows).insert(TX_LOCK, 0);
    assert_eq!(no(&p), "TX lock is off on the radio. Turn it on there first");
    lock(&p.rows).remove(&TX_LOCK);
    assert_eq!(no(&p), "the radio doesn't say whether TX lock is on");
}

#[test]
fn a_real_radio_that_may_send_by_itself_is_refused() {
    for row in STARTS_TX {
        let p = play();
        lock(&p.rows).insert(*row, 1);
        assert!(no(&p).ends_with(" is on on the radio. Turn it off there first"), "{row}");
        assert!(!no(&p).starts_with("a row"), "{row} has no name");
        lock(&p.rows).insert(*row, EMPTY);
        assert!(no(&p).starts_with("the radio doesn't say whether "), "{row}");
        lock(&p.rows).remove(row);
        assert!(no(&p).starts_with("the radio doesn't say whether "), "{row}");
    }
}

/// Watches until the run would end: what it says, and after how long.
fn ends(r: &Real) -> (String, Duration) {
    let t0 = Instant::now();
    loop {
        if let Err(e) = r.watch() {
            return (e, t0.elapsed());
        }
        assert!(t0.elapsed() < Duration::from_secs(12), "it goes on");
        std::thread::sleep(Duration::from_millis(50));
    }
}

#[test]
fn a_tx_lock_that_goes_off_or_silent_ends_the_run() {
    let p = play();
    let r = open(&p).unwrap();
    let t0 = Instant::now();
    while t0.elapsed() < Duration::from_secs(7) {
        r.watch().unwrap(); // it goes on for as long as the lock is read as on
        std::thread::sleep(Duration::from_millis(50));
    }
    lock(&p.rows).insert(TX_LOCK, 0);
    let (e, t) = ends(&r);
    assert_eq!(e, "TX lock was switched off on the radio");
    assert!(t < Duration::from_secs(3), "{t:?}");
    drop(r);
    lock(&p.rows).insert(TX_LOCK, 1);
    let r = open(&p).unwrap();
    lock(&p.rows).remove(&TX_LOCK);
    let (e, t) = ends(&r);
    assert_eq!(e, "TX lock can't be read any more");
    assert!(t < Duration::from_secs(6), "{t:?}");
}

#[test]
fn a_real_radio_that_goes_ends_the_run() {
    let p = play();
    let r = open(&p).unwrap();
    drop(p);
    let (e, t) = ends(&r);
    assert!(e.starts_with("the radio is gone. ") && t < Duration::from_secs(3), "{e} {t:?}");
}

/// Whatever a client of the hub asks for, this computer's own page too, the port lets nothing through that could send,
/// store or set more than a paired device may.
#[test]
fn nothing_that_sends_or_stores_reaches_a_real_radio() {
    let p = play();
    let r = open(&p).unwrap();
    let hub = &r.road.hub;
    let row = |id: u16, v: i32| [&id.to_le_bytes()[..], &v.to_le_bytes()].concat();
    lock(&p.got).clear();
    hub.from_client(r.id, &frame(t::CONTROL, 3, &[1]));
    for ty in 0..=255u8 {
        if ![t::HELLO, t::BYE].contains(&ty) {
            hub.from_client(r.id, &frame(ty, 4, &[1]));
            hub.from_client(r.id, &frame(ty, 5, &row(TX_LOCK, 0)));
        }
    }
    hub.from_client(r.id, &frame(t::PTT, 6, &[1]));
    hub.from_client(r.id, &frame(t::STATE_SET, 7, &[1, 0, 0, 0, 1]));
    assert!(until(Duration::from_secs(5), || lock(&p.got).iter().any(|f| f.0 == t::STATE_SET)), "a tune gets through");
    for (ty, b) in lock(&p.got).iter() {
        assert!(remote_rule(false, Level::Tune, *ty, b).is_none() || (*ty == t::SET_GET && b.len() == 2), "{ty:#04x} {b:?}");
        assert!((*ty, &b[..]) != (t::PTT, &[1]) && !(*ty == t::SET_VALUE && b[..2] == TX_LOCK.to_le_bytes()), "{ty:#04x} {b:?}");
    }
    assert!(passes(&frame(t::PTT, 1, &[0])) && !passes(&frame(t::PTT, 1, &[1])));
    let two = [frame(t::PING, 1, &[]), frame(t::PTT, 1, &[1])].concat();
    assert!(!passes(&two) && !passes(&two[..3]), "one whole frame, or nothing");
}

#[test]
fn a_run_begins_only_as_agreed() {
    let d = crate::far::tests::Dir::new();
    let go = |minutes, real, again, devices| may(&d.0, minutes, None, real, again, devices);
    let hours = |h, real, again, devices| may(&d.0, 45.0, Some(h), real, again, devices);
    assert!(go(45.0, false, false, 0).unwrap_err().contains("away_test.py"), "the app's own folder, say");
    std::fs::write(d.0.join(MADE), "").unwrap();
    assert_eq!(go(45.0, false, false, 0), Ok(Some(Duration::from_secs(45 * 60))));
    assert_eq!(go(360.0, true, true, 1), Ok(Some(LONGEST)));
    assert_eq!(hours(24.0, true, true, 1), Ok(Some(Duration::from_secs(24 * 3600))));
    assert_eq!(hours(0.0, true, true, 1), Ok(None), "until it is stopped, and only when that was asked for");
    for h in [-1.0, f64::NAN, f64::INFINITY, 9000.0] {
        assert!(hours(h, true, true, 1).is_err(), "{h}");
    }
    assert!(hours(0.0, true, false, 1).is_err() && hours(0.0, true, true, 2).is_err(), "it opens nothing else");
    for m in [360.1, 0.0, -1.0, f64::NAN, f64::INFINITY] {
        assert!(go(m, false, false, 0).is_err(), "{m}");
    }
    assert!(go(45.0, true, false, 1).unwrap_err().contains("--again"), "no text ever opens a real radio");
    assert!(go(45.0, true, true, 0).is_err() && go(45.0, true, true, 2).is_err(), "one device, and no other");
}

/// The time in which a device gets in is over no sooner than the run, and is no longer than it has to be.
#[test]
fn the_home_stays_reachable_for_as_long_as_the_run() {
    let h = |h: f64| stays(Some(Duration::from_secs_f64(h * 3600.0)));
    assert_eq!([0.75, 5.9, 6.0, 23.0, 24.0, 167.0, 168.0, 8760.0].map(h), [6, 6, 24, 24, 168, 168, 0, 0]);
    assert_eq!(stays(None), 0);
}

#[test]
fn no_other_port_is_taken_for_a_radio() {
    for p in ["/dev/null", "/dev/ptmx", "", "COM5", "/dev/pts/../null"] {
        assert!(Real::open(p).is_err(), "{p}");
    }
}

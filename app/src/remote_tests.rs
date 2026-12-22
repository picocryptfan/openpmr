// remote.rs over real TLS on loopback, with the hub on a fake radio: the pin, pairing (the radio's prompt and a
// confirm at the computer), the roles, revoke and expiry, and the link rules (dropped, slow, replayed, behind).
use super::*;
use crate::hub::{t, why, Role, CONTROL, ERR_LINK, ERR_LISTEN_ONLY, ERR_ROLE, ERR_TX_REFUSED, LISTEN, REASON_OTHER};
use std::sync::atomic::{AtomicU64, AtomicU8};

/// The radio behind the hub: answers what the tests need and keeps every frame it got, with when.
struct Rig {
    hub: Arc<Hub>,
    /// What the radio ran, a RELAY's inner message in its place.
    seen: Arc<Mutex<Vec<(Instant, Frame)>>>,
    /// Every frame as it came, RELAY as it is.
    raw: Arc<Mutex<Vec<Frame>>>,
    pair_answer: Arc<AtomicU8>,
    /// The radio answers no PTT while set (the tests answer for it).
    quiet: Arc<AtomicBool>,
    stop: Arc<AtomicBool>,
    th: Option<JoinHandle<()>>,
    page: u32,
    page_rx: Receiver<Delivery>,
    wall: Arc<AtomicU64>,
}

impl Rig {
    fn new() -> Rig {
        let q: Arc<Mutex<Vec<u8>>> = Arc::new(Mutex::new(Vec::new()));
        let q2 = q.clone();
        let hub = Hub::new(
            Box::new(move |b: &[u8]| {
                lock(&q2).extend_from_slice(b);
                true
            }),
            Arc::new(Instant::now),
            Box::new(crate::hub::allow_all),
        );
        let seen = Arc::new(Mutex::new(Vec::new()));
        let raw = Arc::new(Mutex::new(Vec::new()));
        let pair_answer = Arc::new(AtomicU8::new(0));
        let stop = Arc::new(AtomicBool::new(false));
        let quiet = Arc::new(AtomicBool::new(false));
        let (h, s, st, pa, qu, rw) = (hub.clone(), seen.clone(), stop.clone(), pair_answer.clone(), quiet.clone(), raw.clone());
        let th = std::thread::spawn(move || {
            let mut dec = Decoder::default();
            let mut keyed = false;
            let mut pairs: [Option<(u32, u32)>; 8] = [None; 8];
            while !st.load(Ordering::Relaxed) {
                h.tick();
                let bytes = std::mem::take(&mut *lock(&q));
                for f in dec.feed(&bytes, Instant::now()) {
                    lock(&rw).push(f.clone());
                    // RELAY, as the radio: runs the inner message when the slot holds that device id, else ERROR 16.
                    let f = if f.ty == t::RELAY {
                        let p = &f.payload;
                        let u = |i: usize| u32::from_le_bytes([p[i], p[i + 1], p[i + 2], p[i + 3]]);
                        // As the radio: ERROR 2 short, 3 a slot past the list, 16 a session type inside (link_relay,
                        // the type as detail), 16 a slot that doesn't hold that device id (the glue).
                        let no = if p.len() < 10 {
                            Some([2, t::RELAY, f.seq, 0])
                        } else if p[0] >= 8 {
                            Some([3, t::RELAY, f.seq, 0])
                        } else if [t::HELLO, t::BYE, t::PING, t::CONTROL, t::PAIR, t::REMOTE, t::RELAY].contains(&p[9]) {
                            Some([ERR_ROLE, t::RELAY, f.seq, p[9]])
                        } else if p[9] == t::LOG_ADD {
                            // The tests' stand-in for the radio's role check refusing a held slot: ERROR 16, detail 0.
                            Some([ERR_ROLE, p[9], f.seq, 0])
                        } else if pairs[p[0] as usize] != Some((u(1), u(5))) {
                            Some([ERR_ROLE, p[9], f.seq, 0])
                        } else {
                            None
                        };
                        if let Some(e) = no {
                            h.from_radio(&frame(t::ERROR, f.seq, &e));
                            continue;
                        }
                        Frame { ty: p[9], seq: f.seq, payload: p[10..].to_vec() }
                    } else {
                        f
                    };
                    lock(&s).push((Instant::now(), f.clone()));
                    let p = &f.payload;
                    let out: Option<(u8, Vec<u8>)> = match f.ty {
                        t::HELLO => Some((t::HELLO_ACK, vec![1, 6, 0, 4, 1, 0, 4, 0, 0, 0, CONTROL])),
                        t::CONTROL if p[0] != 0 => Some((t::ACCESS, vec![CONTROL, 1])),
                        t::STATE_GET => Some((t::STATE, vec![0; 14])),
                        t::PTT if qu.load(Ordering::Relaxed) => None,
                        t::PTT if p[0] != 0 && !keyed => {
                            keyed = true;
                            Some((t::PTT_STATE, vec![1, 0, 0]))
                        }
                        t::PTT if p[0] == 0 && keyed => {
                            keyed = false;
                            Some((t::PTT_STATE, vec![0, 0, 0]))
                        }
                        t::SET_VALUE => Some((t::SETTING, vec![p[0], p[1], 0, p[2], p[3], p[4], p[5]])),
                        t::PAIR => {
                            // As oppair: a known device keeps its slot; a full list answers 4.
                            let a = pa.load(Ordering::Relaxed);
                            let u = |i: usize| u32::from_le_bytes([p[i], p[i + 1], p[i + 2], p[i + 3]]);
                            let me = Some((u(1), u(5)));
                            let at = pairs.iter().position(|x| *x == me).or_else(|| pairs.iter().position(|x| x.is_none()));
                            match at {
                                Some(s) if a == 0 => {
                                    pairs[s] = me;
                                    Some((t::PAIR_RESULT, vec![0, s as u8, p[0]]))
                                }
                                None if a == 0 => Some((t::PAIR_RESULT, vec![4, 255, p[0]])),
                                _ => Some((t::PAIR_RESULT, vec![a, 255, p[0]])),
                            }
                        }
                        t::PAIR_LIST => {
                            let (lo, hi) = pairs[p[0] as usize].unwrap_or((0, 0));
                            let mut e = vec![p[0], 8, pairs[p[0] as usize].is_some() as u8, 0];
                            e.extend_from_slice(&lo.to_le_bytes());
                            e.extend_from_slice(&hi.to_le_bytes());
                            e.extend_from_slice(&[0, 0, 0, 0, 0]);
                            Some((t::PAIR_ENTRY, e))
                        }
                        t::PAIR_REVOKE => {
                            pairs[p[0] as usize] = None;
                            Some((t::PAIR_RESULT, vec![5, p[0], 255]))
                        }
                        t::PING => Some((t::PONG, p.clone())),
                        _ => None,
                    };
                    if let Some((ty, pl)) = out {
                        h.from_radio(&frame(ty, f.seq, &pl));
                    }
                }
                std::thread::sleep(Duration::from_millis(5));
            }
        });
        let (tx, page_rx) = sync_channel(4096);
        let page = hub.attach(Role::Local, queue_sink(tx));
        hub.from_client(page, &frame(t::HELLO, 1, &[1, 6, 0, 4, 0]));
        let t0 = Instant::now();
        while !hub.session_open() && t0.elapsed() < Duration::from_secs(2) {
            std::thread::sleep(Duration::from_millis(5));
        }
        assert!(hub.session_open());
        Rig { hub, seen, raw, pair_answer, quiet, stop, th: Some(th), page, page_rx, wall: Arc::new(AtomicU64::new(1_800_000_000)) }
    }
    fn cfg(&self, yes: bool) -> Config {
        let mut c = Config::new(None, "127.0.0.1:0".parse().unwrap());
        c.pair_by = PairBy::Computer(Box::new(move |_, _| yes));
        let w = self.wall.clone();
        c.wall = Arc::new(move || w.load(Ordering::Relaxed));
        c.backoff = Duration::ZERO;
        c
    }
    fn server(&self, c: Config) -> Server { Server::start(Arc::new(Mutex::new(Some(self.hub.clone()))), c).unwrap() }
    fn count(&self, ty: u8, first: Option<u8>) -> usize {
        lock(&self.seen).iter().filter(|(_, f)| f.ty == ty && first.map_or(true, |b| f.payload.first() == Some(&b))).count()
    }
    /// When the radio first got PTT off at or after `t0`.
    fn ptt_off_after(&self, t0: Instant) -> Option<Duration> {
        lock(&self.seen).iter().find(|(at, f)| *at >= t0 && f.ty == t::PTT && f.payload.first() == Some(&0)).map(|(at, _)| *at - t0)
    }
    fn wait_off(&self, t0: Instant) -> Option<Duration> {
        while t0.elapsed() < Duration::from_millis(2000) {
            if let Some(d) = self.ptt_off_after(t0) {
                return Some(d);
            }
            std::thread::sleep(Duration::from_millis(5));
        }
        None
    }
}

impl Drop for Rig {
    fn drop(&mut self) {
        self.stop.store(true, Ordering::Relaxed);
        if let Some(th) = self.th.take() {
            let _ = th.join();
        }
    }
}

const W: Duration = Duration::from_millis(1500);

/// A paired remote with its own rising sequence.
struct Dev {
    r: Remote,
    seq: u8,
}
impl Dev {
    fn pair(s: &Server, key: &[u8; 32], role: Level) -> Dev {
        let mut r = Remote::connect(s.addr(), &s.pin()).unwrap();
        let a = r.pair(key, "test device", role).unwrap();
        assert!(a.ok, "{a:?}");
        assert_eq!(a.role, Some(role));
        Dev { r, seq: 0 }
    }
    fn tx(&mut self, ty: u8, p: &[u8]) -> u8 {
        self.seq = self.seq.wrapping_add(1);
        self.r.send(ty, self.seq, p).unwrap();
        self.seq
    }
    /// Sends and waits for the ERROR answering it: (code, detail).
    fn refused(&mut self, ty: u8, p: &[u8]) -> (u8, u8) {
        let seq = self.tx(ty, p);
        let e = self.r.until(t::ERROR, W).expect("an ERROR");
        assert_eq!((e.payload[1], e.payload[2]), (ty, seq));
        (e.payload[0], e.payload[3])
    }
    fn control(&mut self) -> Vec<u8> {
        self.tx(t::CONTROL, &[1]);
        self.r.until(t::ACCESS, W).expect("ACCESS").payload
    }
    fn key_up(&mut self) {
        self.tx(t::PTT, &[1]);
        assert_eq!(self.r.until(t::PTT_STATE, W).expect("PTT_STATE").payload[0], 1);
    }
}

#[test]
fn a_pin_mismatch_is_refused_and_the_right_pin_connects() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let wrong = hex(&[7u8; 32]);
    let e = Remote::connect(s.addr(), &wrong).err().expect("refused");
    assert!(e.contains("pin mismatch"), "{e}");
    assert_eq!(s.sessions(), 0);
    let mut r = Remote::connect(s.addr(), &s.pin()).unwrap();
    assert_eq!(r.hello(&new_device_key()).unwrap().why, "not paired");
}

#[test]
fn an_unpaired_or_refused_device_gets_nothing() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(false));
    let key = new_device_key();
    let mut r = Remote::connect(s.addr(), &s.pin()).unwrap();
    let a = r.pair(&key, "x", Level::Full).unwrap();
    assert_eq!((a.ok, a.why.as_str()), (false, "refused"));
    assert!(s.list().is_empty());
    let mut r = Remote::connect(s.addr(), &s.pin()).unwrap();
    assert_eq!(r.hello(&key).unwrap().why, "not paired");
    assert_eq!(s.sessions(), 0);
}

#[test]
fn pairing_through_the_radios_prompt_sends_pair_and_keeps_only_the_hash() {
    let rig = Rig::new();
    let mut c = rig.cfg(false);
    c.pair_by = PairBy::Radio;
    let s = rig.server(c);
    let key = new_device_key();
    let _d = Dev::pair(&s, &key, Level::Guest);
    let p = lock(&rig.seen).iter().find(|(_, f)| f.ty == t::PAIR).map(|(_, f)| f.payload.clone()).expect("PAIR");
    let (lo, hi) = device_id(&sha256(&key));
    assert_eq!(p[0], 0);
    assert_eq!(&p[1..9], &[lo.to_le_bytes(), hi.to_le_bytes()].concat()[..]);
    assert_eq!(u32::from_le_bytes([p[9], p[10], p[11], p[12]]) as u64, rig.wall.load(Ordering::Relaxed) + 24 * 3600);
    assert_eq!(&p[14..], b"test device");
    let l = s.list();
    assert_eq!((l.len(), l[0].key_hash.clone(), l[0].role), (1, hex(&sha256(&key)), Level::Guest));
    rig.pair_answer.store(1, Ordering::Relaxed);
    let mut r = Remote::connect(s.addr(), &s.pin()).unwrap();
    assert_eq!(r.pair(&new_device_key(), "y", Level::Full).unwrap().why, "refused");
    assert_eq!(s.list().len(), 1);
}

#[test]
fn a_guest_is_refused_flashing_settings_keys_and_power_off_with_a_reason() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut g = Dev::pair(&s, &new_device_key(), Level::Guest);
    assert_eq!(g.control(), vec![CONTROL, 0]);
    assert_eq!(g.refused(t::UPDATE_BEGIN, &[0; 72]), (ERR_ROLE, why::FLASHING));
    assert_eq!(g.refused(t::UPDATE_CHUNK, &[0; 40]), (ERR_ROLE, why::FLASHING));
    assert_eq!(g.refused(t::FW_UPDATE, &[]), (ERR_ROLE, why::FLASHING));
    assert_eq!(g.refused(t::SET_VALUE, &[5, 0, 1, 0, 0, 0]), (ERR_ROLE, why::SETTINGS));
    assert_eq!(g.refused(t::TIME_SET, &[0; 10]), (ERR_ROLE, why::SETTINGS));
    assert_eq!(g.refused(t::KEY, &[1, 0, 0]), (ERR_ROLE, why::KEYS));
    assert_eq!(g.refused(t::SET_VALUE, &[0x08, 0x10, 1, 0, 0, 0]), (ERR_ROLE, why::POWER_OFF));
    assert_eq!(g.refused(t::KEY_SET, &[0; 34]), (ERR_LINK, 0));
    assert_eq!(g.refused(t::PAIR_REVOKE, &[255]), (ERR_ROLE, why::PAIRING));
    // The review of #259, point 8: a guest's rule is an allow-list; JS8's automatic replies are held until restart.
    assert_eq!(g.refused(t::JS8_SEND, &[4, 1, 0]), (ERR_ROLE, why::SETTINGS));
    for ty in [0xAB, 0xAC, 0x6B, 0x93, 0xBD, 0x95, 0xEE] {
        assert_eq!(g.refused(ty, &[0; 6]), (ERR_ROLE, 7), "type {ty:#x}");
    }
    g.tx(t::STATE_GET, &[]);
    assert!(g.r.until(t::STATE, W).is_some());
    g.key_up();
    for ty in [t::UPDATE_BEGIN, t::UPDATE_CHUNK, t::FW_UPDATE, t::SET_VALUE, t::TIME_SET, t::KEY, t::KEY_SET, t::PAIR_REVOKE] {
        assert_eq!(rig.count(ty, None), 0, "type {ty:#x} reached the radio");
    }
}

#[test]
fn a_full_device_is_refused_power_off_and_flashing_and_its_keys_go_in_relay() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    assert_eq!(f.refused(t::SET_VALUE, &[0x08, 0x10, 1, 0, 0, 0]), (ERR_ROLE, why::POWER_OFF));
    let i = (0x4000u16 + 387).to_le_bytes();
    assert_eq!(f.refused(t::SET_STEP, &[i[0], i[1], 1]), (ERR_ROLE, why::POWER_OFF));
    assert_eq!(f.refused(t::REMOTE, &[0; 8]), (ERR_ROLE, why::PAIRING));
    // KEY from a full session goes, in RELAY (the owner's yes, 21 Dec 2026): the radio runs it as a remote session,
    // which refuses switching off and the low-voltage cutoff rows, and no KEY id reaches the power key.
    f.tx(t::KEY, &[1, 0, 0]);
    f.tx(t::SET_VALUE, &[0xA9, 0x40, 2, 0, 0, 0]);
    assert!(f.r.until(t::SETTING, W).is_some());
    assert!(lock(&rig.raw).iter().any(|r| r.ty == t::RELAY && r.payload.get(9) == Some(&t::KEY)), "KEY in RELAY");
    // The review of #259, point 6: flashing is refused from every remote session.
    assert_eq!(f.refused(t::UPDATE_BEGIN, &[0; 72]), (ERR_ROLE, why::FLASHING));
    assert_eq!(f.refused(t::FW_UPDATE, &[]), (ERR_ROLE, why::FLASHING));
    let n = |ty| rig.count(ty, None);
    assert_eq!((n(t::UPDATE_BEGIN), n(t::KEY), n(t::SET_STEP), n(t::FW_UPDATE)), (0, 1, 0, 0));
}

#[test]
fn a_full_device_is_refused_a_type_its_allow_list_does_not_name() {
    // The review of #269, point 3: deny by default. FLASH_READ is a real type the list leaves out; 0x7E is no type.
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    assert_eq!(f.refused(t::FLASH_READ, &[0, 0, 2, 8, 16, 0]), (ERR_ROLE, why::UNNAMED));
    assert_eq!(f.refused(0x7E, &[]), (ERR_ROLE, why::UNNAMED));
    f.tx(t::SET_VALUE, &[0xA9, 0x40, 2, 0, 0, 0]);
    assert!(f.r.until(t::SETTING, W).is_some());
    assert_eq!((rig.count(t::FLASH_READ, None), rig.count(0x7E, None)), (0, 0));
}

#[test]
fn a_dropped_connection_unkeys_within_1_s() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.key_up();
    let t0 = Instant::now();
    f.r.cut();
    let d = rig.wait_off(t0).expect("PTT off");
    assert!(d < Duration::from_millis(1000), "{d:?}");
}

#[test]
fn a_slow_connection_unkeys_within_1_s_and_its_late_frames_never_key() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.key_up();
    let t0 = Instant::now();
    let d = rig.wait_off(t0).expect("PTT off");
    assert!(d >= Duration::from_millis(900) && d < Duration::from_millis(1100), "{d:?}");
    let ons = rig.count(t::PTT, Some(1));
    assert_eq!(f.refused(t::PTT, &[1]), (crate::hub::ERR_TX_REFUSED, why::STALE));
    assert_eq!(f.refused(t::PTT, &[1]), (crate::hub::ERR_TX_REFUSED, why::STALE));
    assert_eq!(rig.count(t::PTT, Some(1)), ons);
    f.tx(t::PTT, &[0]);
    f.key_up();
    assert_eq!(rig.count(t::PTT, Some(1)), ons + 1);
}

#[test]
fn a_replayed_frame_never_keys() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.key_up();
    let on = f.seq;
    f.tx(t::PTT, &[0]);
    assert_eq!(f.r.until(t::PTT_STATE, W).unwrap().payload[0], 0);
    for seq in [on, on.wrapping_sub(1), f.seq] {
        f.r.send(t::PTT, seq, &[1]).unwrap();
        let e = f.r.until(t::ERROR, W).expect("ERROR");
        assert_eq!((e.payload[0], e.payload[3]), (crate::hub::ERR_BAD_VALUE, why::REPLAYED));
    }
    assert_eq!(rig.count(t::PTT, Some(1)), 1);
}

#[test]
fn a_remote_that_falls_behind_is_dropped_and_unkeyed() {
    let rig = Rig::new();
    let (tx, _rx) = sync_channel(4);
    let id = rig.hub.attach_remote(Grant { level: Level::Full, until: None, slot: Some(0), device: (1, 2) }, queue_sink(tx));
    rig.hub.from_client(id, &frame(t::CONTROL, 1, &[1]));
    rig.hub.from_client(id, &frame(t::PTT, 2, &[1]));
    let t0 = Instant::now();
    for _ in 0..8 {
        rig.hub.from_radio(&frame(t::METERS, 0, &[0; 8]));
    }
    assert!(!rig.hub.has_client(id));
    assert!(rig.wait_off(t0).expect("PTT off") < Duration::from_millis(100));
}

#[test]
fn a_revoked_device_is_dropped_unkeyed_and_refused() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let key = new_device_key();
    let mut f = Dev::pair(&s, &key, Level::Full);
    f.control();
    f.key_up();
    let t0 = Instant::now();
    assert_eq!(s.revoke("test device").unwrap(), 1);
    assert!(rig.wait_off(t0).expect("PTT off") < Duration::from_millis(100));
    assert!(f.r.until(t::PTT_STATE, Duration::from_millis(300)).map_or(true, |p| p.payload[0] == 0));
    let mut r = Remote::connect(s.addr(), &s.pin()).unwrap();
    assert_eq!(r.hello(&key).unwrap().why, "not paired");
}

#[test]
fn an_expired_guest_is_refused_and_a_guests_session_ends_at_its_cap() {
    let rig = Rig::new();
    let mut c = rig.cfg(true);
    c.guest_session = Duration::from_millis(400);
    let s = rig.server(c);
    let key = new_device_key();
    let mut g = Dev::pair(&s, &key, Level::Guest);
    g.control();
    g.key_up();
    let t0 = Instant::now();
    let d = rig.wait_off(t0).expect("PTT off at the cap");
    assert!(d < Duration::from_millis(500), "{d:?}");
    assert!(g.r.until(t::ACCESS, Duration::from_millis(500)).is_none(), "the session is closed");
    rig.wall.fetch_add(24 * 3600, Ordering::Relaxed);
    let mut r = Remote::connect(s.addr(), &s.pin()).unwrap();
    assert_eq!(r.hello(&key).unwrap().why, "expired");
}

#[test]
fn two_remotes_and_the_page_compete_for_control() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut a = Dev::pair(&s, &new_device_key(), Level::Full);
    let mut b = Dev::pair(&s, &new_device_key(), Level::Guest);
    assert_eq!(a.control(), vec![CONTROL, 0]);
    assert_eq!(b.control(), vec![LISTEN, REASON_OTHER]);
    assert_eq!(b.refused(t::PTT, &[1]), (ERR_LISTEN_ONLY, 0));
    a.key_up();
    let t0 = Instant::now();
    rig.hub.from_client(rig.page, &frame(t::CONTROL, 2, &[1]));
    assert!(rig.wait_off(t0).expect("PTT off") < Duration::from_millis(100));
    assert_eq!(a.r.until(t::ACCESS, W).unwrap().payload, vec![LISTEN, REASON_OTHER]);
    assert_eq!(a.refused(t::PTT, &[1]), (ERR_LISTEN_ONLY, 0));
    assert_eq!(b.control(), vec![LISTEN, REASON_OTHER]);
    while rig.page_rx.try_recv().is_ok() {}
}

#[test]
fn the_key_and_records_survive_a_restart_and_hold_no_device_key() {
    let dir = std::env::temp_dir().join(format!("openpmr-remote-test-{}", std::process::id()));
    let rig = Rig::new();
    let mut c = rig.cfg(true);
    c.dir = Some(dir.clone());
    let s = rig.server(c);
    let pin = s.pin();
    let key = new_device_key();
    drop(Dev::pair(&s, &key, Level::Full));
    drop(s);
    let mut c = rig.cfg(false);
    c.dir = Some(dir.clone());
    let s = rig.server(c);
    assert_eq!(s.pin(), pin);
    let mut r = Remote::connect(s.addr(), &pin).unwrap();
    assert_eq!(r.hello(&key).unwrap().role, Some(Level::Full));
    let text = std::fs::read_to_string(dir.join(PAIRS)).unwrap();
    assert!(!text.contains(&hex(&key)) && text.contains(&hex(&sha256(&key))));
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        for f in [PAIRS, KEY] {
            assert_eq!(std::fs::metadata(dir.join(f)).unwrap().permissions().mode() & 0o777, 0o600, "{f}");
        }
    }
    r.close();
    drop(s);
    std::fs::remove_dir_all(&dir).unwrap();
}

// The review of #259 (docs/reports/remote-lan.md): one test for each point, each failing before its fix.

/// Point 1: a PAIR_RESULT answered after 5 s goes to the client that asked, never to every client.
#[test]
fn a_pair_result_goes_only_to_the_client_that_asked_even_after_5_s() {
    let off = Arc::new(AtomicU64::new(0));
    let (t0, o2) = (Instant::now(), off.clone());
    let out: Arc<Mutex<Vec<u8>>> = Arc::new(Mutex::new(Vec::new()));
    let o3 = out.clone();
    let hub = Hub::new(
        Box::new(move |b: &[u8]| {
            lock(&o3).extend_from_slice(b);
            true
        }),
        Arc::new(move || t0 + Duration::from_millis(o2.load(Ordering::Relaxed))),
        Box::new(crate::hub::allow_all),
    );
    let (ta, ra) = sync_channel(64);
    let (tb, rb) = sync_channel(64);
    let a = hub.attach(Role::Local, queue_sink(ta));
    let _b = hub.attach(Role::Local, queue_sink(tb));
    hub.from_client(a, &frame(t::PAIR, 7, &[0; 14]));
    let seq = Decoder::default().feed(&lock(&out), Instant::now()).iter().find(|f| f.ty == t::PAIR).expect("PAIR").seq;
    off.store(6000, Ordering::Relaxed);
    hub.tick();
    hub.from_radio(&frame(t::PAIR_RESULT, seq, &[0, 0, 0]));
    let got = |rx: &Receiver<Delivery>| {
        let (mut d, mut v) = (Decoder::default(), Vec::new());
        while let Ok(Delivery::Bytes(x)) = rx.try_recv() {
            v.extend(d.feed(&x, Instant::now()));
        }
        v.into_iter().filter(|f| f.ty == t::PAIR_RESULT).map(|f| f.seq).collect::<Vec<u8>>()
    };
    assert_eq!(got(&rb), Vec::<u8>::new(), "another client got the answer");
    assert_eq!(got(&ra), vec![7]);
}

/// Point 1: an ERROR answering the PAIR (here the hub's, a remote holding control) ends the wait as a no.
#[test]
fn a_pairing_the_hub_refuses_ends_at_once() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    let t0 = Instant::now();
    assert!(radio_pair(&rig.hub, Level::Guest, &[7; 32], 0, "x", Duration::from_secs(2)).is_none());
    assert!(t0.elapsed() < Duration::from_millis(500), "{:?}", t0.elapsed());
}

/// Points 1 and 11: one pairing at a time; point 7: a yes at the radio pairs a guest, whatever the device asked.
#[test]
fn one_pairing_at_a_time_and_the_radio_pairs_a_guest() {
    let rig = Rig::new();
    let mut c = rig.cfg(true);
    c.pair_by = PairBy::Computer(Box::new(|_, _| {
        std::thread::sleep(Duration::from_millis(600));
        true
    }));
    let s = rig.server(c);
    let (addr, pin) = (s.addr(), s.pin());
    let th = std::thread::spawn(move || Remote::connect(addr, &pin).unwrap().pair(&new_device_key(), "a", Level::Guest).unwrap());
    std::thread::sleep(Duration::from_millis(200));
    let b = Remote::connect(s.addr(), &s.pin()).unwrap().pair(&new_device_key(), "b", Level::Guest).unwrap();
    assert_eq!((b.ok, b.why.as_str()), (false, "busy"));
    assert!(th.join().unwrap().ok);
    let mut c = rig.cfg(false);
    c.pair_by = PairBy::Radio;
    let s2 = rig.server(c);
    let a = Remote::connect(s2.addr(), &s2.pin()).unwrap().pair(&new_device_key(), "c", Level::Full).unwrap();
    assert_eq!((a.ok, a.role), (true, Some(Level::Guest)));
}

/// Point 2: FT8, JS8 and text sends a remote started are stopped when it goes.
#[test]
fn a_remotes_ft8_js8_and_text_sends_stop_when_it_goes() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.tx(0x96, &[1, 0, 0xDC, 0x05]);
    f.tx(0x9E, &[4, 1, 0]);
    f.tx(0x51, &[1, 1, b'C', b'Q']);
    std::thread::sleep(Duration::from_millis(200));
    f.r.cut();
    let seen = |ty: u8, p: &[u8]| lock(&rig.seen).iter().any(|(_, x)| x.ty == ty && x.payload == p);
    let t0 = Instant::now();
    while !(seen(0x96, &[0, 0, 0, 0]) && seen(0x9E, &[4, 0, 0]) && seen(0x51, &[1, 2]))
        && t0.elapsed() < Duration::from_secs(3)
    {
        std::thread::sleep(Duration::from_millis(10));
    }
    assert!(seen(0x96, &[0, 0, 0, 0]), "FT8 not stopped");
    assert!(seen(0x9E, &[4, 0, 0]), "JS8 replies not off");
    assert!(seen(0x51, &[1, 2]), "text not cleared");
}

/// Point 3: after the radio unkeys (a trip, the TX timer, its operator), the remote's next PTT on is refused.
#[test]
fn a_remote_never_re_keys_after_the_radio_unkeys() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.key_up();
    rig.hub.from_radio(&frame(t::PTT_STATE, 0, &[0, 6, 0]));
    assert_eq!(f.refused(t::PTT, &[1]), (ERR_TX_REFUSED, why::STALE));
    std::thread::sleep(Duration::from_millis(100));
    assert_eq!(rig.count(t::PTT, Some(1)), 1);
}

/// Point 4a: a revoke drops the live session even when the records can't be written.
#[cfg(unix)]
#[test]
fn a_revoke_drops_the_session_even_when_the_records_cant_be_saved() {
    use std::os::unix::fs::PermissionsExt;
    let dir = std::env::temp_dir().join(format!("openpmr-remote-ro-{}", std::process::id()));
    let rig = Rig::new();
    let mut c = rig.cfg(true);
    c.dir = Some(dir.clone());
    let s = rig.server(c);
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.key_up();
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o500)).unwrap();
    let t0 = Instant::now();
    let r = s.revoke("test device");
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o700)).unwrap();
    assert!(r.is_err());
    assert!(rig.wait_off(t0).is_some(), "the session went on");
    drop(s);
    std::fs::remove_dir_all(&dir).unwrap();
}

/// Point 15: a guest's session cap counts from its first session, not from each reconnect.
#[test]
fn a_guests_cap_counts_from_its_first_session() {
    let rig = Rig::new();
    let mut c = rig.cfg(true);
    c.guest_session = Duration::from_millis(300);
    let s = rig.server(c);
    let key = new_device_key();
    Dev::pair(&s, &key, Level::Guest).r.close();
    std::thread::sleep(Duration::from_millis(400));
    let a = Remote::connect(s.addr(), &s.pin()).unwrap().hello(&key).unwrap();
    assert!(!a.ok, "{a:?}");
}

/// Point 15: a records file that doesn't parse stops the start, rather than being overwritten by the next pairing.
#[test]
fn a_records_file_that_doesnt_parse_stops_the_start() {
    let dir = std::env::temp_dir().join(format!("openpmr-remote-bad-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    std::fs::write(dir.join(PAIRS), b"not json").unwrap();
    let rig = Rig::new();
    let mut c = rig.cfg(true);
    c.dir = Some(dir.clone());
    assert!(Server::start(Arc::new(Mutex::new(Some(rig.hub.clone()))), c).is_err());
    std::fs::remove_dir_all(&dir).unwrap();
}

/// Point 9: only LAN peers are served.
#[test]
fn only_lan_peers_are_served() {
    for a in ["192.168.1.5", "10.0.0.2", "172.16.4.1", "169.254.3.3", "127.0.0.1", "fd12::1", "fe80::1", "::1", "::ffff:192.168.0.9"] {
        assert!(lan(a.parse().unwrap()), "{a}");
    }
    for a in ["8.8.8.8", "100.64.0.1", "2001:db8::1", "::ffff:8.8.8.8"] {
        assert!(!lan(a.parse().unwrap()), "{a}");
    }
}

/// Point 10: one deadline for the whole handshake: a client trickling a TLS record a byte at a time is closed at FIRST,
/// though no single read waits that long.
#[test]
fn a_client_trickling_its_handshake_is_closed_at_the_deadline() {
    use std::io::{Read, Write};
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut c = TcpStream::connect(s.addr()).unwrap();
    c.set_read_timeout(Some(Duration::from_millis(100))).unwrap();
    // A TLS handshake record's header claiming 16000 bytes, then its body a byte at a time.
    c.write_all(&[0x16, 0x03, 0x01, 0x3E, 0x80]).unwrap();
    let t0 = Instant::now();
    let mut buf = [0u8; 64];
    let closed = loop {
        if t0.elapsed() > FIRST + Duration::from_secs(3) {
            break None;
        }
        let _ = c.write_all(&[0]);
        match c.read(&mut buf) {
            Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => {}
            _ => break Some(t0.elapsed()),
        }
        std::thread::sleep(Duration::from_millis(100));
    };
    let d = closed.expect("still open past the deadline");
    assert!(d < FIRST + Duration::from_secs(1), "{d:?}");
}

/// Point 11: after a failed pairing or a key that isn't paired, that address is told "wait", longer after each failure.
#[test]
fn failed_pairings_and_unknown_keys_back_off_per_address() {
    let rig = Rig::new();
    let mut c = rig.cfg(false);
    c.backoff = Duration::from_millis(400);
    let s = rig.server(c);
    let key = new_device_key();
    let hello = |k: &[u8; 32]| Remote::connect(s.addr(), &s.pin()).unwrap().hello(k).unwrap().why;
    let pair = |k: &[u8; 32]| Remote::connect(s.addr(), &s.pin()).unwrap().pair(k, "x", Level::Guest).unwrap().why;
    assert_eq!(pair(&key), "refused");
    assert_eq!(hello(&key), "wait");
    std::thread::sleep(Duration::from_millis(500));
    assert_eq!(hello(&key), "not paired");
    // The second failure doubles the wait to 800 ms.
    std::thread::sleep(Duration::from_millis(500));
    assert_eq!(hello(&key), "wait");
    std::thread::sleep(Duration::from_millis(400));
    assert_eq!(hello(&key), "not paired");
}

/// Point 14: a revoked device is taken off the radio's own paired list too, and only that device.
#[test]
fn a_revoke_takes_the_device_off_the_radios_list() {
    let rig = Rig::new();
    let mut c = rig.cfg(true);
    c.pair_by = PairBy::Radio;
    let s = rig.server(c);
    let (a, b) = (new_device_key(), new_device_key());
    drop(Dev::pair(&s, &a, Level::Guest));
    drop(Dev::pair(&s, &b, Level::Guest));
    let ka = hex(&sha256(&a));
    assert_eq!(s.revoke_keys(&ka).unwrap(), vec![ka.clone()]);
    assert_eq!(radio_revoke(&rig.hub, &ka, W), Ok(1));
    let slots: Vec<u8> = lock(&rig.seen).iter().filter(|(_, f)| f.ty == t::PAIR_REVOKE).map(|(_, f)| f.payload[0]).collect();
    assert_eq!(slots, vec![0]);
    assert_eq!(radio_revoke(&rig.hub, &ka, W), Ok(0));
    assert_eq!(radio_revoke(&rig.hub, &hex(&sha256(&b)), W), Ok(1));
}

/// The latch found fixing point 3: the radio's late answer to an earlier unkey, after the next key-up began, latches
/// nothing; a refusal of that key-up before its PTT_STATE on still does.
#[test]
fn a_late_unkey_answer_never_latches_the_next_key_up() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.key_up();
    rig.quiet.store(true, Ordering::Relaxed);
    f.tx(t::PTT, &[0]);
    f.tx(t::PTT, &[1]);
    std::thread::sleep(Duration::from_millis(100));
    // The radio's answer to the unkey, late, then its answer to the new key-up.
    rig.hub.from_radio(&frame(t::PTT_STATE, 0, &[0, 0, 0]));
    rig.hub.from_radio(&frame(t::PTT_STATE, 0, &[1, 0, 0]));
    f.tx(t::PTT, &[1]);
    std::thread::sleep(Duration::from_millis(150));
    assert_eq!(rig.count(t::PTT, Some(1)), 3, "the repeat was refused");
    // The radio refuses the next key-up (reason 1, TX disabled) before any PTT_STATE on: latched.
    f.tx(t::PTT, &[0]);
    f.tx(t::PTT, &[1]);
    std::thread::sleep(Duration::from_millis(100));
    rig.hub.from_radio(&frame(t::PTT_STATE, 0, &[0, 1, 50]));
    assert_eq!(f.refused(t::PTT, &[1]), (ERR_TX_REFUSED, why::STALE));
    assert_eq!(rig.count(t::PTT, Some(1)), 4);
}

/// RELAY (protocol 0xCE): a paired remote's frame reaches the radio inside RELAY with the slot the radio paired it in
/// and its device id, its answer comes back to it on its own sequence, and the page's frames go as they are.
#[test]
fn a_remotes_frames_go_in_relay_with_its_slot_and_id_and_the_pages_go_bare() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let _first = Dev::pair(&s, &new_device_key(), Level::Guest);
    let key = new_device_key();
    let mut f = Dev::pair(&s, &key, Level::Full);
    f.control();
    let seq = f.tx(t::SET_VALUE, &[0xA9, 0x40, 2, 0, 0, 0]);
    let a = f.r.until(t::SETTING, W).expect("SETTING");
    assert_eq!((a.seq, &a.payload[..2]), (seq, &[0xA9, 0x40][..]));
    let (lo, hi) = device_id(&sha256(&key));
    let r = lock(&rig.raw).iter().find(|r| r.ty == t::RELAY && r.payload.get(9) == Some(&t::SET_VALUE)).cloned();
    let p = r.expect("a RELAY").payload;
    let mut want = vec![1u8];
    want.extend_from_slice(&lo.to_le_bytes());
    want.extend_from_slice(&hi.to_le_bytes());
    want.extend_from_slice(&[t::SET_VALUE, 0xA9, 0x40, 2, 0, 0, 0]);
    assert_eq!(p, want, "slot 1 (the second pairing), the device id, the inner type and payload");
    assert!(lock(&rig.raw).iter().all(|r| r.ty != t::SET_VALUE), "no remote frame goes bare");
    // A remote's own RELAY is refused by the hub.
    assert_eq!(f.refused(t::RELAY, &p).0, ERR_ROLE);
    // The page is listen-only while a remote holds control (`lend`): the remote gives it back first.
    f.tx(t::CONTROL, &[0]);
    assert_eq!(f.r.until(t::ACCESS, W).expect("ACCESS").payload[0], LISTEN);
    rig.hub.from_client(rig.page, &frame(t::SET_VALUE, 9, &[0xAA, 0x40, 3, 0, 0, 0]));
    let t0 = Instant::now();
    while t0.elapsed() < W && !lock(&rig.raw).iter().any(|r| r.ty == t::SET_VALUE && r.payload[0] == 0xAA) {
        std::thread::sleep(Duration::from_millis(5));
    }
    let raw = lock(&rig.raw);
    assert!(raw.iter().any(|r| r.ty == t::SET_VALUE && r.payload == [0xAA, 0x40, 3, 0, 0, 0]), "the page's frame unwrapped");
    assert_eq!(raw.iter().filter(|r| r.ty == t::RELAY).count(), 1);
}

/// An inner payload RELAY can't hold (over 1014 bytes) is refused with ERROR 2, and never reaches the radio; 1014 goes.
#[test]
fn a_remotes_frame_too_long_for_relay_is_refused() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    let big = vec![0u8; crate::hub::RELAY_INNER_MAX + 1];
    assert_eq!(f.refused(t::TEXT_SEND, &big), (crate::hub::ERR_BAD_LENGTH, 0));
    f.tx(t::TEXT_SEND, &big[1..]);
    let t0 = Instant::now();
    while t0.elapsed() < W && rig.count(t::TEXT_SEND, None) == 0 {
        std::thread::sleep(Duration::from_millis(5));
    }
    let raw = lock(&rig.raw);
    let sizes: Vec<usize> = raw.iter().filter(|r| r.ty == t::RELAY).map(|r| r.payload.len()).collect();
    assert_eq!(sizes, vec![crate::hub::PAYLOAD_MAX]);
}

/// A remote whose record holds no radio slot (paired before RELAY, or the pairing lost) is refused, never sent bare,
/// and the refused key-up leaves nothing keyed. It can't take control either (review of the RELAY wrap, point 4).
#[test]
fn a_remote_with_no_radio_slot_is_refused_not_sent_bare() {
    let rig = Rig::new();
    let (tx, rx) = sync_channel(64);
    let id = rig.hub.attach_remote(Grant { level: Level::Full, until: None, slot: None, device: (1, 2) }, queue_sink(tx));
    rig.hub.from_client(id, &frame(t::CONTROL, 1, &[1]));
    rig.hub.from_client(id, &frame(t::PTT, 2, &[1]));
    rig.hub.from_client(id, &frame(t::STATE_GET, 3, &[]));
    let mut dec = Decoder::default();
    let mut errors = Vec::new();
    let t0 = Instant::now();
    while errors.len() < 3 && t0.elapsed() < W {
        if let Ok(Delivery::Bytes(b)) = rx.recv_timeout(Duration::from_millis(20)) {
            for e in dec.feed(&b, Instant::now()).into_iter().filter(|e| e.ty == t::ERROR) {
                errors.push((e.payload[0], e.payload[1], e.payload[3]));
            }
        }
    }
    let want = vec![(ERR_ROLE, t::CONTROL, why::NO_SLOT), (ERR_ROLE, t::PTT, why::NO_SLOT), (ERR_ROLE, t::STATE_GET, why::NO_SLOT)];
    assert_eq!(errors, want);
    let raw = lock(&rig.raw);
    assert!(raw.iter().all(|r| r.ty != t::RELAY && !(r.ty == t::PTT && r.payload.first() == Some(&1))), "nothing sent bare or keyed");
}

/// The keyer's PTT off unkeys even when the radio no longer holds its slot (a revoke at the radio): the hub sends it
/// bare on its own session at once, not at its 1 s lapse (review of the RELAY wrap, rank 2 point 1).
#[test]
fn a_remotes_unkey_runs_after_the_radio_drops_its_slot() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    f.key_up();
    f.tx(t::PAIR_REVOKE, &[0]);
    assert_eq!(f.r.until(t::PAIR_RESULT, W).expect("PAIR_RESULT").payload[0], 5);
    let t0 = Instant::now();
    f.tx(t::PTT, &[0]);
    let d = rig.wait_off(t0).expect("the radio ran PTT off");
    assert!(d < Duration::from_millis(500), "the hub's own unkey, not its lapse: {d:?}");
    assert!(lock(&rig.raw).iter().any(|r| r.ty == t::PTT && r.payload == [0]), "sent bare");
    assert_eq!(f.r.until(t::PTT_STATE, W).expect("PTT_STATE").payload[0], 0);
}

/// A device whose slot the radio lost pairs again on its next "pair"; one whose slot the radio holds doesn't (review
/// of the RELAY wrap, rank 2 point 2).
#[test]
fn a_device_the_radio_lost_pairs_again() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let key = new_device_key();
    {
        let mut f = Dev::pair(&s, &key, Level::Full);
        f.control();
        f.tx(t::PAIR_REVOKE, &[0]);
        assert_eq!(f.r.until(t::PAIR_RESULT, W).expect("PAIR_RESULT").payload[0], 5);
        assert_eq!(f.refused(t::STATE_GET, &[]).0, ERR_ROLE, "the radio no longer holds its slot");
        f.tx(t::CONTROL, &[0]);
        assert!(f.r.until(t::ACCESS, W).is_some());
    }
    let before = rig.count(t::PAIR, None);
    let mut f = Dev::pair(&s, &key, Level::Full);
    assert_eq!(rig.count(t::PAIR, None), before + 1, "paired again on the radio");
    f.tx(t::STATE_GET, &[]);
    assert!(f.r.until(t::STATE, W).is_some(), "run as the device again");
    drop(f);
    let _g = Dev::pair(&s, &key, Level::Full);
    assert_eq!(rig.count(t::PAIR, None), before + 1, "its slot held: not paired again");
}

/// Re-review rank 3 item 1: a full device the radio lost, paired again at the radio's prompt, becomes a guest and is
/// told so in its answer; the paired list says so too.
#[test]
fn a_full_device_paired_again_at_the_radio_is_told_it_is_now_a_guest() {
    let rig = Rig::new();
    let store = Arc::new(Mutex::new(PairStore::load(None).unwrap()));
    let mut c = rig.cfg(true);
    c.store = Some(store.clone());
    let s = rig.server(c);
    let key = new_device_key();
    drop(Dev::pair(&s, &key, Level::Full));
    // The radio loses the slot (a settings reset or a revoke at the radio): here the page takes it off the list.
    rig.hub.from_client(rig.page, &frame(t::PAIR_REVOKE, 2, &[0]));
    let t0 = Instant::now();
    while rig.count(t::PAIR_REVOKE, None) == 0 && t0.elapsed() < W {
        std::thread::sleep(Duration::from_millis(5));
    }
    assert_eq!(rig.count(t::PAIR_REVOKE, None), 1);
    let mut c = rig.cfg(false);
    c.pair_by = PairBy::Radio;
    c.store = Some(store);
    let s2 = rig.server(c);
    let a = Remote::connect(s2.addr(), &s2.pin()).unwrap().pair(&key, "test device", Level::Full).unwrap();
    assert_eq!((a.ok, a.role), (true, Some(Level::Guest)));
    assert!(a.why.contains("guest"), "{a:?}");
    let l = s2.list();
    assert_eq!(l.len(), 1);
    assert_eq!((l[0].role, l[0].radio_slot), (Level::Guest, Some(0)));
    assert!(l[0].note.contains("was full"), "{:?}", l[0]);
}

/// Re-review rank 3 items 2 and 3: after the radio's ERROR 16 to a remote's RELAY the hub asks the radio's list. A slot
/// it still holds (the role check refused the frame) changes nothing; a slot it dropped ends the remote's control and
/// clears its grant's slot and its record's.
#[test]
fn a_remote_whose_slot_the_radio_dropped_loses_control_and_its_slot() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    assert_eq!(f.control()[0], CONTROL);
    assert_eq!(f.refused(t::LOG_ADD, &[]), (ERR_ROLE, 0));
    let t0 = Instant::now();
    while rig.count(t::PAIR_LIST, None) == 0 && t0.elapsed() < W {
        std::thread::sleep(Duration::from_millis(5));
    }
    assert_eq!(rig.count(t::PAIR_LIST, None), 1);
    std::thread::sleep(Duration::from_millis(100));
    assert!(rig.hub.holder().is_some());
    f.tx(t::STATE_GET, &[]);
    assert!(f.r.until(t::STATE, W).is_some());
    assert_eq!(s.list()[0].radio_slot, Some(0));
    // Given back, dropped at the radio (here by the page), taken again: the hub doesn't know yet.
    f.tx(t::CONTROL, &[0]);
    assert_eq!(f.r.until(t::ACCESS, W).expect("ACCESS").payload[0], LISTEN);
    rig.hub.from_client(rig.page, &frame(t::PAIR_REVOKE, 2, &[0]));
    assert_eq!(f.control()[0], CONTROL);
    // Its next frame draws ERROR 16, the list shows the slot empty: control ends, and the slot with it.
    assert_eq!(f.refused(t::STATE_GET, &[]), (ERR_ROLE, 0));
    assert_eq!(f.r.until(t::ACCESS, W).expect("ACCESS").payload, vec![LISTEN, REASON_OTHER]);
    assert!(rig.hub.holder().is_none());
    assert_eq!(f.refused(t::CONTROL, &[1]), (ERR_ROLE, why::NO_SLOT));
    let t0 = Instant::now();
    while s.list()[0].radio_slot.is_some() && t0.elapsed() < W {
        std::thread::sleep(Duration::from_millis(5));
    }
    assert_eq!(s.list()[0].radio_slot, None);
}

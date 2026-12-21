// remote.rs over real TLS on loopback, with the hub on a fake radio: the pin, pairing (the radio's prompt and a
// confirm at the computer), the roles, revoke and expiry, and the link rules (dropped, slow, replayed, behind).
use super::*;
use crate::hub::{t, why, Role, CONTROL, ERR_LINK, ERR_LISTEN_ONLY, ERR_ROLE, LISTEN, REASON_OTHER};
use std::sync::atomic::{AtomicU64, AtomicU8};

/// The radio behind the hub: answers what the tests need and keeps every frame it got, with when.
struct Rig {
    hub: Arc<Hub>,
    seen: Arc<Mutex<Vec<(Instant, Frame)>>>,
    pair_answer: Arc<AtomicU8>,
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
        let pair_answer = Arc::new(AtomicU8::new(0));
        let stop = Arc::new(AtomicBool::new(false));
        let (h, s, st, pa) = (hub.clone(), seen.clone(), stop.clone(), pair_answer.clone());
        let th = std::thread::spawn(move || {
            let mut dec = Decoder::default();
            let mut keyed = false;
            while !st.load(Ordering::Relaxed) {
                h.tick();
                let bytes = std::mem::take(&mut *lock(&q));
                for f in dec.feed(&bytes, Instant::now()) {
                    lock(&s).push((Instant::now(), f.clone()));
                    let p = &f.payload;
                    let out: Option<(u8, Vec<u8>)> = match f.ty {
                        t::HELLO => Some((t::HELLO_ACK, vec![1, 6, 0, 4, 1, 0, 4, 0, 0, 0, CONTROL])),
                        t::CONTROL if p[0] != 0 => Some((t::ACCESS, vec![CONTROL, 1])),
                        t::STATE_GET => Some((t::STATE, vec![0; 14])),
                        t::PTT if p[0] != 0 && !keyed => {
                            keyed = true;
                            Some((t::PTT_STATE, vec![1, 0, 0]))
                        }
                        t::PTT if p[0] == 0 && keyed => {
                            keyed = false;
                            Some((t::PTT_STATE, vec![0, 0, 0]))
                        }
                        t::SET_VALUE => Some((t::SETTING, vec![p[0], p[1], 0, p[2], p[3], p[4], p[5]])),
                        t::PAIR => Some((t::PAIR_RESULT, vec![pa.load(Ordering::Relaxed), 0, p[0]])),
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
        Rig { hub, seen, pair_answer, stop, th: Some(th), page, page_rx, wall: Arc::new(AtomicU64::new(1_800_000_000)) }
    }
    fn cfg(&self, yes: bool) -> Config {
        let mut c = Config::new(None, "127.0.0.1:0".parse().unwrap());
        c.pair_by = PairBy::Computer(Box::new(move |_, _| yes));
        let w = self.wall.clone();
        c.wall = Arc::new(move || w.load(Ordering::Relaxed));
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
    g.tx(t::STATE_GET, &[]);
    assert!(g.r.until(t::STATE, W).is_some());
    g.key_up();
    for ty in [t::UPDATE_BEGIN, t::UPDATE_CHUNK, t::FW_UPDATE, t::SET_VALUE, t::TIME_SET, t::KEY, t::KEY_SET, t::PAIR_REVOKE] {
        assert_eq!(rig.count(ty, None), 0, "type {ty:#x} reached the radio");
    }
}

#[test]
fn a_full_device_is_refused_power_off_only() {
    let rig = Rig::new();
    let s = rig.server(rig.cfg(true));
    let mut f = Dev::pair(&s, &new_device_key(), Level::Full);
    f.control();
    assert_eq!(f.refused(t::SET_VALUE, &[0x08, 0x10, 1, 0, 0, 0]), (ERR_ROLE, why::POWER_OFF));
    let i = (0x4000u16 + 387).to_le_bytes();
    assert_eq!(f.refused(t::SET_STEP, &[i[0], i[1], 1]), (ERR_ROLE, why::POWER_OFF));
    assert_eq!(f.refused(t::REMOTE, &[0; 8]), (ERR_ROLE, why::PAIRING));
    f.tx(t::SET_VALUE, &[0xA9, 0x40, 2, 0, 0, 0]);
    assert!(f.r.until(t::SETTING, W).is_some());
    f.tx(t::UPDATE_BEGIN, &[0; 72]);
    f.tx(t::KEY, &[1, 0, 0]);
    std::thread::sleep(Duration::from_millis(100));
    assert_eq!((rig.count(t::UPDATE_BEGIN, None), rig.count(t::KEY, None), rig.count(t::SET_STEP, None)), (1, 1, 0));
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
    let id = rig.hub.attach_remote(Grant { level: Level::Full, until: None }, queue_sink(tx));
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

// remote.rs over real TLS on loopback, with the hub on a fake radio: the pins, pairing by the code, what a device may
// send, the person at home, and lines that break. The key-up rules of remote-lan run with `Hub::open_sends`, for the day
// `REMOTE_MAY_SEND` opens.
use super::*;
use crate::hub::{remote_rule, why, Role, Writer, CONTROL, ERR_BAD_VALUE, ERR_BUSY, ERR_LINK_REFUSED, ERR_LISTEN_ONLY, ERR_TX_REFUSED, HAND_HOLD, HOLDS_TX, HOME_IDLE, LETS_IN, LISTEN, REASON_GIVEN_BACK, REASON_OTHER, REASON_TAKEN_BACK, REMOTE_MAY_SEND, REMOTE_ROWS, STARTS_TX};
use std::sync::atomic::AtomicU64;

/// How long a test waits for what must come. It only ends a wait for what never does: what a time decides here runs on a
/// clock the test moves, so that a slow computer changes no result.
const W: Duration = Duration::from_secs(20);
const HZ: u32 = 7_074_000;

fn state(rx: u32, mode: u8, flags: u8) -> Vec<u8> {
    let mut p = rx.to_le_bytes().to_vec();
    p.extend_from_slice(&rx.to_le_bytes());
    p.extend_from_slice(&[mode, flags, 0xB8, 0x0B, 50, 0]);
    p
}
fn tune(hz: u32) -> Vec<u8> {
    let mut p = vec![0x01];
    p.extend_from_slice(&hz.to_le_bytes());
    p
}
fn row(id: u16, v: i32) -> Vec<u8> {
    let mut p = id.to_le_bytes().to_vec();
    p.extend_from_slice(&v.to_le_bytes());
    p
}

/// The radio's side: what it answers, and every frame it got.
#[derive(Default)]
struct Radio {
    dec: Decoder,
    rx: u32,
    mode: u8,
    keyed: bool,
    seen: Vec<(Option<Instant>, Frame)>,
    /// The rows of `STARTS_TX` that are on; the others read 0. `no_rows`: it has none of them, `quiet`: it doesn't answer.
    rows: std::collections::BTreeMap<u16, i32>,
    no_rows: bool,
    quiet: bool,
    /// HELLO_ACK's payload, for a radio that says more than the short one below.
    ack: Option<Vec<u8>>,
}

impl Radio {
    fn takes(&mut self, bytes: &[u8]) -> Vec<Vec<u8>> {
        let mut out = Vec::new();
        for f in self.dec.feed(bytes, Instant::now()) {
            self.seen.push((Some(Instant::now()), f.clone()));
            let p = &f.payload;
            let a: Option<(u8, Vec<u8>)> = match f.ty {
                t::HELLO => Some((t::HELLO_ACK, self.ack.clone().unwrap_or_else(|| vec![1, 6, 0, 4, 1, 0, 4, 0, 0, 0, CONTROL]))),
                t::CONTROL if p[0] != 0 => Some((t::ACCESS, vec![CONTROL, 1])),
                t::SET_GET if self.quiet => None,
                t::SET_GET if self.no_rows => Some((t::ERROR, vec![3, t::SET_GET, f.seq, 0])),
                t::SET_GET => {
                    let v = self.rows.get(&u16::from_le_bytes([p[0], p[1]])).copied().unwrap_or(0);
                    Some((t::SETTING, [&[p[0], p[1], 1][..], &v.to_le_bytes()].concat()))
                }
                t::UPDATE_CHUNK => Some((t::UPDATE_ACK, vec![p[0], p[1], p[2], p[3], 0])),
                t::STATE_GET => Some((t::STATE, state(self.rx, self.mode, 0))),
                t::STATE_SET => {
                    if p[0] & 1 != 0 {
                        self.rx = u32::from_le_bytes([p[1], p[2], p[3], p[4]]);
                    }
                    if p[0] & 4 != 0 {
                        self.mode = p[if p[0] & 1 != 0 { 5 } else { 1 }];
                    }
                    Some((t::STATE, state(self.rx, self.mode, 0)))
                }
                t::SET_VALUE => Some((t::SETTING, vec![p[0], p[1], 1, p[2], p[3], p[4], p[5]])),
                t::SUBSCRIBE => Some((t::SUBSCRIBED, p.clone())),
                t::PTT if p[0] != 0 && !self.keyed => {
                    self.keyed = true;
                    Some((t::PTT_STATE, vec![1, 0, 0]))
                }
                t::PTT if p[0] == 0 && self.keyed => {
                    self.keyed = false;
                    Some((t::PTT_STATE, vec![0, 0, 0]))
                }
                t::PING => Some((t::PONG, p.clone())),
                _ => None,
            };
            out.extend(a.map(|(ty, pl)| frame(ty, f.seq, &pl)));
        }
        out
    }
}

/// The hub on that radio, served by a thread of its own, with the page open on it.
struct Rig {
    hub: Arc<Hub>,
    radio: Arc<Mutex<Radio>>,
    stop: Arc<AtomicBool>,
    th: Option<JoinHandle<()>>,
    page: u32,
    wall: Arc<AtomicU64>,
    /// The servers' clock, which stands still but for `later`.
    clock: crate::hub::Clock,
    ms: Arc<AtomicU64>,
}

fn wire(q: &Arc<Mutex<Vec<u8>>>) -> Writer {
    let q = q.clone();
    Box::new(move |b: &[u8]| {
        lock(&q).extend_from_slice(b);
        true
    })
}

impl Rig {
    fn new() -> Rig { Rig::on(false) }
    /// The hub's clock stands still too: no timer of its own ends anything before `later`.
    fn still() -> Rig { Rig::on(true) }
    fn on(still: bool) -> Rig {
        let (base, ms) = (Instant::now(), Arc::new(AtomicU64::new(0)));
        let m = ms.clone();
        let clock: crate::hub::Clock = Arc::new(move || base + Duration::from_millis(m.load(Ordering::Relaxed)));
        let q = Arc::new(Mutex::new(Vec::new()));
        let hub = Hub::new(wire(&q), if still { clock.clone() } else { Arc::new(Instant::now) }, Box::new(crate::hub::guests));
        let radio = Arc::new(Mutex::new(Radio { rx: HZ, mode: 1, ..Radio::default() }));
        let stop = Arc::new(AtomicBool::new(false));
        let (h, r, st) = (hub.clone(), radio.clone(), stop.clone());
        let th = std::thread::spawn(move || {
            while !st.load(Ordering::Relaxed) {
                h.tick();
                let bytes = std::mem::take(&mut *lock(&q));
                let out = lock(&r).takes(&bytes);
                out.iter().for_each(|b| h.from_radio(b));
                std::thread::sleep(Duration::from_millis(3));
            }
        });
        let page = hub.attach(Role::Local, Box::new(|_| true));
        hub.from_client(page, &frame(t::HELLO, 1, &[1, 6, 0, 4, 0]));
        assert!(soon(|| hub.session_open()));
        Rig { hub, radio, stop, th: Some(th), page, wall: Arc::new(AtomicU64::new(1_800_000_000)), clock, ms }
    }
    fn later(&self, d: Duration) { self.ms.fetch_add(d.as_millis() as u64, Ordering::Relaxed); }
    fn slot(&self) -> Slot { Arc::new(Mutex::new(Some(self.hub.clone()))) }
    fn cfg(&self) -> Config {
        let mut c = Config::new(None, "127.0.0.1:0".parse().unwrap());
        let w = self.wall.clone();
        c.wall = Arc::new(move || w.load(Ordering::Relaxed));
        c.clock = self.clock.clone();
        c.backoff = Duration::ZERO;
        c
    }
    fn server(&self) -> Server { Server::start(self.slot(), self.cfg()).unwrap() }
    fn count(&self, ty: u8, first: Option<u8>) -> usize {
        lock(&self.radio).seen.iter().filter(|(_, f)| f.ty == ty && first.map_or(true, |b| f.payload.first() == Some(&b))).count()
    }
    /// The frames the radio got but the hub's own PING and its questions about the rows of `STARTS_TX` and `WORDS_MOVE`.
    fn got(&self) -> Vec<(u8, Vec<u8>)> {
        let own = |f: &Frame| f.ty == t::PING || (f.ty == t::SET_GET && STARTS_TX.iter().chain(&crate::hub::WORDS_MOVE).any(|r| f.payload == r.to_le_bytes()));
        lock(&self.radio).seen.iter().filter(|(_, f)| !own(f)).map(|(_, f)| (f.ty, f.payload.clone())).collect()
    }
    /// PTT off gets to the radio after `t0`.
    fn wait_off(&self, t0: Instant) -> bool { soon(|| lock(&self.radio).seen.iter().any(|(at, f)| *at >= Some(t0) && f.ty == t::PTT && f.payload[0] == 0)) }
}

impl Drop for Rig {
    fn drop(&mut self) {
        self.stop.store(true, Ordering::Relaxed);
        if let Some(th) = self.th.take() {
            let _ = th.join();
        }
    }
}

fn soon(f: impl Fn() -> bool) -> bool {
    let t0 = Instant::now();
    while t0.elapsed() < W {
        if f() {
            return true;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    f()
}

/// A paired device on the line, with its own rising sequence.
struct Dev {
    r: Remote,
    own: Own,
    seq: u8,
}

fn code(s: &Server) -> String { s.code().0.expect("a code").0 }

/// A new device paired by the code and given its level, its session still open.
fn paired(s: &Server, level: Level) -> Dev {
    let own = Own::make().unwrap();
    s.new_code().unwrap();
    let mut r = Remote::connect(s.addr(), None, &own).unwrap();
    let (pin, a) = r.pair(&code(s), "test device").unwrap();
    assert_eq!((pin, a.level), (s.pin(), Some(Level::Listen)));
    set_level(s, &own.pin(), level);
    assert!(soon(|| s.here().0.contains(&own.pin())));
    set_level(s, &own.pin(), level);
    Dev { r, own, seq: 0 }
}
fn set_level(s: &Server, who: &str, level: Level) {
    let mut st = lock(&s.sh.store);
    st.set(who, |p| p.level = level).unwrap();
    lock(&s.sh.live).iter().filter(|l| l.key_hash == who).for_each(|l| l.hub.set_level(l.id, level));
}

impl Dev {
    fn again(s: &Server, own: &Own) -> Dev { Dev::by(s.addr(), s, own) }
    fn by(addr: SocketAddr, s: &Server, own: &Own) -> Dev {
        let mut r = Remote::connect(addr, Some(&s.pin()), own).unwrap();
        let a = r.hello().unwrap();
        assert!(a.ok, "{a:?}");
        Dev { r, own: own.clone(), seq: 0 }
    }
    fn tx(&mut self, ty: u8, p: &[u8]) -> u8 {
        self.seq = self.seq.wrapping_add(1);
        self.r.send(ty, self.seq, p).unwrap();
        self.seq
    }
    /// Sends and waits for the ERROR answering it: (code, detail).
    fn refused(&mut self, ty: u8, p: &[u8]) -> (u8, u8) {
        let seq = self.tx(ty, p);
        let e = self.r.until(t::ERROR, W).unwrap_or_else(|| panic!("no ERROR to {ty:#04x} {p:?}"));
        assert_eq!((e.payload[1], e.payload[2]), (ty, seq));
        (e.payload[0], e.payload[3])
    }
    fn control(&mut self) -> Vec<u8> {
        self.tx(t::CONTROL, &[1]);
        self.r.until(t::ACCESS, W).expect("ACCESS").payload
    }
    /// Tunes, and the frequency the radio answers with.
    fn tune(&mut self, hz: u32) -> Option<u32> {
        let seq = self.tx(t::STATE_SET, &tune(hz));
        let f = self.r.until(t::STATE, W)?;
        assert_eq!(f.seq, seq);
        Some(u32::from_le_bytes([f.payload[0], f.payload[1], f.payload[2], f.payload[3]]))
    }
    fn key_up(&mut self) {
        self.tx(t::PTT, &[1]);
        assert_eq!(self.r.until(t::PTT_STATE, W).expect("PTT_STATE").payload[0], 1);
    }
    /// The line's end, and the computer's last word.
    fn ended(&mut self) -> String {
        let t0 = Instant::now();
        while t0.elapsed() < W {
            if self.r.recv(Duration::from_millis(50)).is_none() && (!self.r.why.is_empty() || self.r.ws.write(Message::Ping(Vec::new())).is_err()) {
                return self.r.why.clone();
            }
        }
        panic!("the line is still up");
    }
}

fn folder(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("openpmr-remote-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&d);
    d
}

// ---- the pins and the code

#[test]
fn a_pin_mismatch_is_refused_and_a_stranger_gets_no_word() {
    let rig = Rig::new();
    let s = rig.server();
    let own = Own::make().unwrap();
    let e = Remote::connect(s.addr(), Some(&hex(&[7u8; 32])), &own).err().expect("refused");
    assert!(e.contains("pin mismatch"), "{e}");
    // The right pin and a key nobody paired: TLS's own alert, before the WebSocket upgrade is answered.
    let e = Remote::connect(s.addr(), Some(&s.pin()), &own).err().expect("refused");
    assert!(e.contains("AccessDenied") || e.contains("alert"), "{e}");
    // A client with no certificate at all.
    let p = provider();
    let cfg = ClientConfig::builder_with_provider(p.clone()).with_protocol_versions(&[&rustls::version::TLS13]).unwrap();
    let cfg = cfg.dangerous().with_custom_certificate_verifier(Arc::new(Pin { want: None, p })).with_no_client_auth();
    let conn = ClientConnection::new(Arc::new(cfg), ServerName::try_from("openpmr").unwrap()).unwrap();
    let mut c = StreamOwned::new(conn, TcpStream::connect(s.addr()).unwrap());
    let _ = c.write_all(b"GET /remote HTTP/1.1\r\n\r\n");
    let mut b = [0u8; 64];
    assert!(c.read(&mut b).is_err());
    assert!(s.here().0.is_empty() && rig.got().len() == 1, "{:?}", rig.got());
}

#[test]
fn a_code_pairs_one_device_which_listens_until_it_is_let_do_more() {
    let rig = Rig::new();
    let s = rig.server();
    s.new_code().unwrap();
    let digits = code(&s);
    assert!(digits.len() == 8 && digits.bytes().all(|b| b.is_ascii_digit()), "{digits}");
    let (a, b) = (Own::make().unwrap(), Own::make().unwrap());
    let mut late = Remote::connect(s.addr(), None, &b).unwrap(); // let in by TLS while the code is open
    let mut r = Remote::connect(s.addr(), None, &a).unwrap();
    let (pin, got) = r.pair(&digits, "  Tab\u{202e}let\n ").unwrap();
    assert_eq!((pin, got.level), (s.pin(), Some(Level::Listen)));
    assert!(late.pair(&digits, "late").is_err());
    assert_eq!(s.code(), (None, "used"));
    assert!(Remote::connect(s.addr(), None, &b).is_err());
    let list = lock(&s.sh.store).list();
    assert_eq!((list.len(), list[0].name.as_str(), list[0].paired_s, &list[0].key_hash), (1, "Tablet", 1_800_000_000, &a.pin()));
    r.close();
    let mut d = Dev::again(&s, &a);
    assert_eq!(d.refused(t::CONTROL, &[1]), (ERR_LINK_REFUSED, why::LISTENER));
    assert_eq!(d.refused(t::STATE_SET, &tune(1)), (ERR_LINK_REFUSED, why::LISTENER));
    d.tx(t::STATE_GET, &[]);
    assert_eq!(d.r.until(t::STATE, W).unwrap().payload, state(HZ, 1, 0));
}

#[test]
fn three_wrong_codes_kill_it_and_a_broken_try_counts() {
    let rig = Rig::new();
    let s = rig.server();
    let own = Own::make().unwrap();
    s.new_code().unwrap();
    let digits = code(&s);
    let wrong = if digits == "00000000" { "00000001" } else { "00000000" };
    let mut held = Remote::connect(s.addr(), None, &own).unwrap(); // in before the code died
    for i in 0..2 {
        let e = Remote::connect(s.addr(), None, &own).unwrap().pair(wrong, "x").unwrap_err();
        assert!(e != "wait" && e != "not saved", "{i}: {e}"); // the line closes without a reason
    }
    let mut r = Remote::connect(s.addr(), None, &own).unwrap();
    r.ws.send(Message::Text(serde_json::to_string(&Ask { op: "pair".into(), code: hex(&[1; 33]), ..Ask::default() }).unwrap())).unwrap();
    r.cut();
    assert!(soon(|| s.code() == (None, "wrong")), "{:?}", s.code());
    assert!(held.pair(&digits, "x").is_err());
    assert!(Remote::connect(s.addr(), None, &own).is_err());
    assert!(lock(&s.sh.store).list().is_empty());
}

#[test]
fn a_code_dies_with_its_time_and_a_new_one_replaces_it() {
    let rig = Rig::new();
    let s = rig.server();
    let own = Own::make().unwrap();
    s.new_code().unwrap();
    let old = code(&s);
    let mut r = Remote::connect(s.addr(), None, &own).unwrap();
    rig.later(CODE_LIFE - Duration::from_millis(1));
    assert_eq!(s.code(), (Some((old.clone(), 0)), ""));
    rig.later(Duration::from_millis(1));
    assert_eq!(s.code(), (None, "old"));
    assert!(r.pair(&old, "x").is_err());
    s.new_code().unwrap();
    s.new_code().unwrap();
    assert_eq!(s.code().1, "");
    s.drop_code();
    assert!(Remote::connect(s.addr(), None, &own).is_err());
}

/// Somebody between the two ends has a TLS session with each: the right code confirms nothing across the two, and
/// neither does another device's key or another computer's.
#[test]
fn the_code_holds_only_inside_its_own_tls_session() {
    let (d, h, s) = ([1u8; 32], [2u8; 32], [3u8; 32]);
    let keys = |a: ([u8; 32], [u8; 32], [u8; 32]), b: ([u8; 32], [u8; 32], [u8; 32]), pw: &str| {
        let (ia, ib) = names(&a.0, &a.1, &a.2);
        let (x, m) = Spake2::<Ed25519Group>::start_a(&Password::new(b"12345678"), &ia, &ib);
        let (ia, ib) = names(&b.0, &b.1, &b.2);
        let (y, n) = Spake2::<Ed25519Group>::start_b(&Password::new(pw.as_bytes()), &ia, &ib);
        let (sx, sy) = (x.finish(&n).unwrap(), y.finish(&m).unwrap());
        let (kx, ky) = (confirmers(&sx, &a.2).unwrap(), confirmers(&sy, &b.2).unwrap());
        // The secret itself differs too, so the session is held twice: in SPAKE2's names and in the confirmation's keys.
        sx == sy || hmac::verify(&ky.0, b"n", hmac::sign(&kx.0, b"n").as_ref()).is_ok() && hmac::verify(&kx.1, b"home", hmac::sign(&ky.1, b"home").as_ref()).is_ok()
    };
    assert!(keys((d, h, s), (d, h, s), "12345678"));
    assert!(!keys((d, h, s), (d, h, s), "12345679"));
    assert!(!keys((d, h, s), (d, h, [4; 32]), "12345678"));
    assert!(!keys((d, h, s), ([5; 32], h, s), "12345678"));
    assert!(!keys((d, h, s), (d, [6; 32], s), "12345678"));
}

#[test]
fn failed_pairings_back_off_per_address_and_a_paired_device_never_waits() {
    let rig = Rig::new();
    let mut c = rig.cfg();
    c.backoff = Config::new(None, c.bind).backoff;
    assert_eq!(c.backoff, Duration::from_secs(5));
    let s = Server::start(rig.slot(), c).unwrap();
    let known = paired(&s, Level::Listen);
    let own = Own::make().unwrap();
    s.new_code().unwrap();
    let digits = code(&s);
    let wrong = if digits == "00000000" { "00000001" } else { "00000000" };
    let pair = |d: &str| Remote::connect(s.addr(), None, &own).unwrap().pair(d, "x").map(|_| ());
    let tried = |d: &str| pair(d).expect_err("a wrong code") != "wait";
    assert!(tried(wrong));
    assert_eq!(pair(&digits), Err("wait".into()));
    known.r.cut();
    drop(Dev::again(&s, &known.own));
    rig.later(Duration::from_millis(4999));
    assert_eq!(pair(&digits), Err("wait".into()));
    rig.later(Duration::from_millis(1));
    assert!(tried(wrong));
    rig.later(Duration::from_millis(9999)); // doubled: 10 s
    assert_eq!(pair(&digits), Err("wait".into()));
    rig.later(Duration::from_millis(1));
    assert_eq!(pair(&digits), Ok(()));
}

#[test]
fn the_key_and_records_survive_a_restart_for_their_owner_only() {
    let dir = folder("keep");
    let rig = Rig::new();
    let cfg = || {
        let mut c = rig.cfg();
        c.dir = Some(dir.clone());
        c
    };
    let s = Server::start(rig.slot(), cfg()).unwrap();
    let pin = s.pin();
    let d = paired(&s, Level::Tune);
    drop(s);
    let s = Server::start(rig.slot(), cfg()).unwrap();
    assert_eq!(s.pin(), pin);
    assert_eq!(Remote::connect(s.addr(), Some(&pin), &d.own).unwrap().hello().unwrap().level, Some(Level::Tune));
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        for f in [PAIRS, KEY] {
            assert_eq!(std::fs::metadata(dir.join(f)).unwrap().permissions().mode() & 0o777, 0o600, "{f}");
        }
    }
    let text = std::fs::read_to_string(dir.join(PAIRS)).unwrap();
    assert!(text.contains(&d.own.pin()) && !text.contains(&d.own.key));
    drop(s);
    // A key or a list that can't be read stops the start, and is left as it is.
    for f in [KEY, PAIRS] {
        let good = std::fs::read(dir.join(f)).unwrap();
        std::fs::write(dir.join(f), b"not json").unwrap();
        assert!(Server::start(rig.slot(), cfg()).is_err(), "{f}");
        assert_eq!(std::fs::read(dir.join(f)).unwrap(), b"not json");
        std::fs::write(dir.join(f), good).unwrap();
    }
    std::fs::remove_dir_all(&dir).unwrap();
}

// ---- what a device may send

/// Every type there is, web/oproto.js's by name, at both levels and with every payload shape tried: only the list gets
/// through, so a type added to the protocol is refused until somebody puts it here and in `remote_rule`.
#[test]
fn every_type_is_refused_but_the_list() {
    assert!(!REMOTE_MAY_SEND, "sending from a paired device is the owner's word to give (docs/reports/remote-link.md)");
    const LISTENS: &[&str] = &["HELLO", "BYE", "PING", "PONG", "STATE_GET", "MEM_GET", "CHAN_INFO_GET", "CHAN_READ", "SUBSCRIBE", "SET_GET", "CONTROL", "PTT", "SWEEP"]; // PTT off alone, the SWR sweep's stop and its curve alone: the tests after this one
    const TUNES: &[&str] = &["STATE_SET", "SET_VALUE"];
    let js = include_str!("../../../web/oproto.js");
    let body = js.split("const T = {").nth(1).and_then(|s| s.split("};").next()).expect("oproto.js T");
    let mut names: HashMap<u8, String> = HashMap::new();
    for l in body.lines() {
        for item in l.split("//").next().unwrap_or("").split(',') {
            if let Some((n, v)) = item.split_once(": 0x") {
                names.insert(u8::from_str_radix(v.trim(), 16).unwrap(), n.trim().to_string());
            }
        }
    }
    assert!(names.len() > 90, "{} types read", names.len());
    let mut shapes: Vec<Vec<u8>> = vec![vec![], row(4154, 5), row(16688, 5), tune(HZ), vec![4, 1], vec![1], vec![0]];
    shapes.extend((1..=6).map(|s| vec![s, 5, 0, 1]));
    shapes.extend((0..=12).map(|n| vec![1; n]));
    shapes.push(vec![0x3A, 0x10]); // Volume's id
    let (mut listens, mut tunes) = (Vec::new(), Vec::new());
    for ty in 0..=255u8 {
        let ok = |level| shapes.iter().any(|p| remote_rule(REMOTE_MAY_SEND, level, ty, p).is_none());
        let name = names.get(&ty).cloned().unwrap_or_else(|| format!("{ty:#04x}"));
        if ok(Level::Listen) {
            assert!(ok(Level::Tune));
            listens.push(name);
        } else if ok(Level::Tune) {
            tunes.push(name);
        }
    }
    let sorted = |v: &[&str]| {
        let mut v: Vec<String> = v.iter().map(|s| s.to_string()).collect();
        v.sort();
        v
    };
    listens.sort();
    tunes.sort();
    assert_eq!((listens, tunes), (sorted(LISTENS), sorted(TUNES)));
}

/// PTT: off, one byte that is 0, for a device that only listens too. Every other value and length is refused, and nothing
/// else that belongs to sending goes through, its stops included: the hub at home does those.
#[test]
fn of_ptt_only_off_goes_through() {
    for level in [Level::Listen, Level::Tune] {
        for v in 0..=255u8 {
            assert_eq!(remote_rule(REMOTE_MAY_SEND, level, t::PTT, &[v]).is_none(), v == 0, "{level:?} {v}");
        }
        for n in (0..=1032).filter(|n| *n != 1) {
            assert!(remote_rule(REMOTE_MAY_SEND, level, t::PTT, &vec![0; n]).is_some(), "{level:?} {n} bytes");
        }
        // the SWR sweep's stop alone passes too: an_swr_sweep_is_never_started_from_afar_its_stop_and_curve_pass
        for (ty, p) in crate::hub::stops().iter().skip(1).filter(|s| s.0 != t::SWEEP) {
            assert!(remote_rule(REMOTE_MAY_SEND, level, *ty, p).is_some(), "{level:?} {ty:#04x}");
        }
    }
    assert_eq!(remote_rule(true, Level::Listen, t::PTT, &[1]), Some((ERR_LINK_REFUSED, why::LISTENER)));
}

/// The rows are Volume and the two squelches in the settings table, and no other row is taken, by value, step or text.
#[test]
fn only_the_volume_and_the_squelch_are_set() {
    let table = include_str!("../../../web/settings-table.js");
    let mut rows = 0;
    for l in table.lines().map(str::trim).filter(|l| l.starts_with('[')) {
        let (Some(Ok(id)), Some(name)) = (l[1..].split(',').next().map(str::parse::<u16>), l.split('"').nth(1)) else { continue };
        rows += 1;
        let ours = REMOTE_ROWS.iter().find(|r| r.0 == id);
        if let Some((_, max)) = ours {
            assert!(["Volume", "FM squelch", "Squelch, not FM"].contains(&name), "{id}: {name}");
            assert!(l.contains(&format!("\"{name}\",0,{max},")), "{l}");
        }
        for ty in [t::SET_VALUE, t::SET_STEP, 0x89] {
            let ok = remote_rule(false, Level::Tune, ty, &row(id, 1)).is_none();
            assert_eq!(ok, ours.is_some() && ty == t::SET_VALUE, "{id} {ty:#04x}");
        }
    }
    assert!(rows > 250, "{rows}");
    for v in [-1, 31, i32::MAX, i32::MIN] {
        assert!(remote_rule(false, Level::Tune, t::SET_VALUE, &row(4154, v)).is_some(), "{v}");
    }
    assert!(STARTS_TX.iter().chain(HOLDS_TX).chain(LETS_IN).all(|r| REMOTE_ROWS.iter().all(|x| x.0 != *r)));
}

/// STATE_SET takes the frequency, the mode, the filter and `by`: a mask with the TX frequency, the watts, the step or a
/// bit nobody knows is refused whole, and so is a length that isn't the mask's own.
#[test]
fn a_change_of_state_holds_no_power_and_no_tx_frequency() {
    let size = [4usize, 4, 1, 2, 2, 1, 1, 1];
    for mask in 0..=255u8 {
        let n: usize = (0..8).filter(|b| mask >> b & 1 != 0).map(|b| size[b]).sum();
        for extra in [0usize, 1] {
            let mut p = vec![mask];
            p.resize(1 + n + extra, 1);
            let ok = extra == 0 && mask & 0b1011_0010 == 0 && mask & 0b0000_1101 != 0;
            assert_eq!(remote_rule(false, Level::Tune, t::STATE_SET, &p).is_none(), ok, "{mask:#010b} +{extra}");
        }
    }
}

/// One by one over the line, from a device that may tune and has control: nothing of it reaches the radio.
#[test]
fn what_sends_or_sets_is_refused_one_by_one_and_never_reaches_the_radio() {
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Tune);
    assert_eq!(d.control(), vec![CONTROL, 0]);
    let before = rig.got();
    let mut tries: Vec<(&str, u8, Vec<u8>)> = vec![
        ("PTT on", 0x30, vec![1]), ("PTT 2", 0x30, vec![2]), ("no PTT byte", 0x30, vec![]), ("PTT off and more", 0x30, vec![0, 0]), ("a tune's stop", 0xD7, vec![0]), ("a key", 0x32, vec![0x10, 0, 0]), ("the POWER key's hold", 0x32, vec![0x16, 1, 0]),
        ("CW text", 0x51, b"\x01\x00CQ".to_vec()), ("RTTY text", 0x51, b"\x02\x00CQ".to_vec()), ("a text's stop", 0x51, vec![1, 2]),
        ("sound to send", 0x70, vec![0; 100]), ("FT8 CQ", 0x96, vec![1, 0, 0xDC, 5]), ("FT8 mode", 0x91, vec![1]), ("FT8 station", 0x95, vec![]),
        ("a packet", 0x98, vec![0; 20]), ("JS8", 0x9E, vec![1, 0xDC, 5]), ("JS8 automatic replies", 0x9E, vec![4, 1, 0]), ("JS8 mode", 0x9D, vec![1, 0, 0]),
        ("a picture", 0xB1, vec![1, 0]), ("a picture's row", 0xB2, vec![0; 20]), ("WSPR beacons", 0xDA, vec![1, 0, 4, 10, 0, 0xDC, 5]),
        ("an SWR sweep", 0xDD, vec![1]), ("an SWR sweep and more", 0xDD, vec![1, 0]), ("a sweep's stop and more", 0xDD, vec![0, 1]), ("a sweep's points", 0xDD, vec![4, 0, 0, 0]), ("no sweep byte", 0xDD, vec![]),
        ("a tune", 0xD7, vec![1]), ("a scan", 0xD8, vec![1, 0, 1]), ("satellite tracking", 0xAD, vec![1; 27]), ("the VFO keys", 0xA3, vec![0, 0, 0]),
        ("a memory", 0x62, vec![0; 16]), ("a channel", 0x6C, vec![0; 16]), ("a log entry", 0x6B, vec![65; 8]), ("a setting's step", 0x85, vec![0x3A, 0x10, 1]),
        ("a setting's text", 0x89, vec![0x3A, 0x10, 1, 65]), ("the menu", 0x80, vec![0, 0, 9, 0]), ("a crypt key", 0xA1, vec![0; 40]), ("the crypt keys", 0xA0, vec![]),
        ("clear the crypt keys", 0xA2, vec![255]), ("the clock", 0xA6, vec![0; 10]), ("tuner memory", 0xAF, vec![255]), ("a satellite", 0xAB, vec![0; 160]),
        ("a restart", 0xD2, vec![0]), ("the updater", 0xB6, vec![]), ("an update", 0xB8, vec![0; 48]), ("an update's piece", 0xBA, vec![0; 40]),
        ("an update's end", 0xBC, vec![]), ("a backup", 0xBD, vec![0, 0, 0, 0, 32, 0]), ("the update's state", 0xBF, vec![]), ("the diagnosis", 0xD0, vec![0, 0]),
        ("sound to send, as the radio's own", 0x70, vec![2; PAYLOAD]), ("the I/Q", 0x24, vec![7, 1, 0, 0]), ("the I/Q's stop", 0x24, vec![7, 0, 0, 0]), ("a stream past the last", 0x24, vec![8, 1, 0, 0]), ("its place", 0x24, vec![6, 1, 0, 0]), ("the log", 0x68, vec![0; 6]),
        ("the TX frequency", 0x22, vec![2, 0, 0, 0, 1]), ("the watts", 0x22, vec![0x10, 200, 0]), ("the power step", 0x22, vec![0x20, 30]),
        ("a type nobody knows", 0x7E, vec![1]), ("the relay of remote-key", 0xCE, vec![0, 0, 0, 0, 0, 0, 0, 0, 0, 0x30, 1]),
    ];
    for r in STARTS_TX.iter().chain(HOLDS_TX).chain(LETS_IN) {
        tries.push(("a setting", 0x86, row(*r, 1)));
        tries.push(("a setting, off", 0x86, row(*r, 0)));
        tries.push(("a setting's value", 0x83, r.to_le_bytes().to_vec())); // `got` leaves the hub's own of these out
    }
    for (what, ty, p) in &tries {
        assert_eq!(d.refused(*ty, p), (ERR_LINK_REFUSED, why::NOT_FOR_REMOTES), "{what}");
        std::thread::sleep(Duration::from_millis(5));
    }
    std::thread::sleep(Duration::from_millis(50));
    assert_eq!(rig.got(), before);
    assert_eq!(d.tune(14_074_000), Some(14_074_000));
    d.tx(t::SET_VALUE, &row(4154, 7));
    assert_eq!(d.r.until(t::SETTING, W).unwrap().payload[..3], [0x3A, 0x10, 1]);
}

/// The SWR sweep keys the radio: no device from afar starts one, whatever its level and with sending from afar on too. Its stop
/// and its curve pass.
#[test]
fn an_swr_sweep_is_never_started_from_afar_its_stop_and_curve_pass() {
    for level in [Level::Listen, Level::Tune] {
        for send in [false, true] {
            assert_eq!(remote_rule(send, level, t::SWEEP, &[1]), Some((ERR_LINK_REFUSED, why::NOT_FOR_REMOTES)));
            assert_eq!((remote_rule(send, level, t::SWEEP, &[0]), remote_rule(send, level, t::SWEEP, &[2])), (None, None));
        }
    }
}

/// The stock CAT's frames, and any bytes that aren't one whole frame of ours, end the line; the hub never sees them.
#[test]
fn stock_cat_and_garbage_end_the_line() {
    let rig = Rig::new();
    let s = rig.server();
    let mut two = frame(t::STATE_GET, 1, &[]);
    two.extend(frame(t::PTT, 2, &[1]));
    let mut bad = frame(t::PTT, 1, &[1]);
    let last = bad.len() - 1;
    bad[last] ^= 1;
    let whole = frame(t::STATE_SET, 1, &tune(1));
    for b in [vec![0xA5, 0xA5, 0xA5, 0xA5, 4, 0x07, 1, 0x20, 0x30], vec![], vec![0xC3], two, bad, whole[..whole.len() - 3].to_vec(), vec![0x55; 2048]] {
        let mut d = paired(&s, Level::Tune);
        d.control();
        let before = rig.got();
        d.r.raw(b).unwrap();
        d.ended();
        let after: Vec<_> = rig.got().split_off(before.len());
        assert!(after.iter().all(|f| f.0 != t::PTT && f.0 != t::STATE_SET), "{after:?}");
        lock(&s.sh.store).book.devices.clear();
    }
    // Bytes that aren't TLS, before the handshake.
    for b in [&[0u8; 700][..], b"GET / HTTP/1.1\r\n\r\n", &[0xC3, 0x5A, 1, 0, 0x30, 1, 1, 0, 0]] {
        let mut c = TcpStream::connect(s.addr()).unwrap();
        c.set_read_timeout(Some(W)).unwrap();
        let _ = c.write_all(b);
        let mut got = Vec::new();
        let _ = c.read_to_end(&mut got);
        assert!(got.len() <= 7 && got.first().map_or(true, |x| *x == 0x15), "{got:?}"); // an alert at most
    }
    assert!(soon(|| s.conns() == 0));
}

/// A doubled, older or replayed frame does nothing; one that skips ahead (a lost one before it) works.
#[test]
fn a_doubled_or_older_frame_does_nothing() {
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Tune);
    d.control();
    assert_eq!(d.tune(14_000_000), Some(14_000_000));
    let n = rig.count(t::STATE_SET, None);
    for seq in [d.seq, d.seq - 1, d.seq.wrapping_sub(100)] {
        d.r.send(t::STATE_SET, seq, &tune(1_000_000)).unwrap();
        let e = d.r.until(t::ERROR, W).expect("ERROR");
        assert_eq!((e.payload[0], e.payload[3]), (ERR_BAD_VALUE, why::REPLAYED));
    }
    assert_eq!(rig.count(t::STATE_SET, None), n);
    d.seq = d.seq.wrapping_add(50);
    assert_eq!(d.tune(14_001_000), Some(14_001_000));
}

#[test]
fn a_flood_waits_on_its_own_line() { // reads: 20 at once, then 10 a second
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Listen);
    let t0 = Instant::now();
    for _ in 0..200 {
        d.tx(t::STATE_GET, &[]);
    }
    slowed(&rig, t::STATE_GET, t0);
}
/// Of a flood that began at `t0`, 20 reached the radio at once and 10 a second after that.
fn slowed(rig: &Rig, ty: u8, t0: Instant) {
    assert!(soon(|| rig.count(ty, None) >= 18));
    std::thread::sleep(Duration::from_millis(300));
    let n = rig.count(ty, None);
    let most = 20.0 + 10.0 * t0.elapsed().as_secs_f64() + 5.0;
    assert!((n as f64) <= most, "{n} of at most {most}");
}

/// With nobody else on a stream, each start and stop of it reaches the radio: a flood of them is slowed as reads are.
#[test]
fn streams_turned_on_and_off_without_end_are_slowed() {
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Listen);
    let t0 = Instant::now();
    for i in 0..200u8 {
        d.tx(t::SUBSCRIBE, &[1 + i / 2 % 4, 1 - i % 2, 0, 0]);
    }
    slowed(&rig, t::SUBSCRIBE, t0);
}

// ---- the person at home

/// The hub on a clock the test moves, with the page and one paired device straight on it.
struct Desk {
    hub: Arc<Hub>,
    ms: Arc<AtomicU64>,
    q: Arc<Mutex<Vec<u8>>>,
    radio: Mutex<Radio>,
    page: (u32, Arc<Mutex<Vec<Frame>>>),
    dev: (u32, Arc<Mutex<Vec<Frame>>>),
    seq: AtomicU64,
}

impl Desk {
    fn new() -> Desk {
        let (base, ms) = (Instant::now(), Arc::new(AtomicU64::new(0)));
        let m = ms.clone();
        let q = Arc::new(Mutex::new(Vec::new()));
        let hub = Hub::new(wire(&q), Arc::new(move || base + Duration::from_millis(m.load(Ordering::Relaxed))), Box::new(crate::hub::guests));
        let sink = || {
            let got = Arc::new(Mutex::new(Vec::new()));
            let g = got.clone();
            let s: Sink = Box::new(move |d| {
                if let Delivery::Bytes(b) = d {
                    lock(&g).push(one_frame(&b).unwrap());
                }
                true
            });
            (got, s)
        };
        let ((pg, ps), (dg, ds)) = (sink(), sink());
        let page = hub.attach(Role::Local, ps);
        let dev = hub.attach_remote(Level::Tune, ds);
        let d = Desk { hub, ms, q, radio: Mutex::new(Radio { rx: HZ, mode: 1, ..Radio::default() }), page: (page, pg), dev: (dev, dg), seq: AtomicU64::new(0) };
        d.page(t::HELLO, &[1, 6, 0, 4, 0]);
        d.push(t::STATE, &state(HZ, 1, 0));
        d.later(HAND_HOLD);
        d
    }
    fn serve(&self) {
        let bytes = std::mem::take(&mut *lock(&self.q));
        let out = lock(&self.radio).takes(&bytes);
        out.iter().for_each(|b| self.hub.from_radio(b));
    }
    fn send(&self, id: u32, ty: u8, p: &[u8]) {
        let seq = self.seq.fetch_add(1, Ordering::Relaxed) as u8;
        self.hub.from_client(id, &frame(ty, seq, p));
        self.serve();
    }
    fn page(&self, ty: u8, p: &[u8]) { self.send(self.page.0, ty, p) }
    fn dev(&self, ty: u8, p: &[u8]) { self.send(self.dev.0, ty, p) }
    /// A frame of the radio's own, on a number no request has.
    fn push(&self, ty: u8, p: &[u8]) { self.hub.from_radio(&frame(ty, 200, p)) }
    fn later(&self, d: Duration) {
        self.ms.fetch_add(d.as_millis() as u64, Ordering::Relaxed);
        self.hub.tick();
        self.serve();
    }
    fn last(got: &Mutex<Vec<Frame>>, ty: u8) -> Option<Vec<u8>> { lock(got).iter().rev().find(|f| f.ty == ty).map(|f| f.payload.clone()) }
    fn dev_access(&self) -> Option<Vec<u8>> { Desk::last(&self.dev.1, t::ACCESS) }
    fn holds(&self) -> bool { self.hub.has_control(self.dev.0) }
}

#[test]
fn a_hand_on_the_radio_takes_control_back() {
    let moves: Vec<(&str, u8, Vec<u8>)> = vec![
        ("the knob", t::STATE, state(HZ + 100, 1, 0)),
        ("the mode key", t::STATE, state(HZ, 5, 0)),
        ("split", t::STATE, state(HZ, 1, 2)),
        ("a menu's row", t::SETTING, vec![0x3A, 0x10, 3, 9, 0, 0, 0]),
        ("PTT at home", t::PTT_STATE, vec![1, 0, 0]),
        ("a key-up seen by its state", t::STATE, state(HZ, 1, 1)),
        ("a tune at home", t::TUNER_STATE, vec![2, 0]),
        ("a scan", t::SCAN_STATE, vec![1, 0, 0]),
        ("the radio's own take-back", t::ACCESS, vec![LISTEN, REASON_TAKEN_BACK]),
    ];
    for (what, ty, p) in moves {
        for tuned_first in [false, true] {
            let d = Desk::new();
            d.dev(t::CONTROL, &[1]);
            assert!(d.holds(), "{what}");
            if tuned_first && ty == t::STATE {
                d.dev(t::STATE_SET, &tune(HZ)); // the device tuned a moment ago
            }
            d.push(ty, &p);
            assert!(!d.holds(), "{what}");
            assert_eq!(d.dev_access(), Some(vec![LISTEN, REASON_TAKEN_BACK]), "{what}");
            let n = lock(&d.radio).seen.len();
            d.dev(t::STATE_SET, &tune(1_000_000));
            d.dev(t::CONTROL, &[1]);
            assert!(!d.holds() && lock(&d.radio).seen.len() == n, "{what}: at once again");
        }
    }
}

#[test]
fn after_a_hand_the_device_waits_and_its_own_changes_are_no_hand() {
    let d = Desk::new();
    d.dev(t::CONTROL, &[1]);
    for i in 0..5 {
        d.dev(t::STATE_SET, &tune(HZ + 500 * i));
        d.push(t::STATE, &state(HZ + 500 * i, 1, 0));
        d.later(Duration::from_millis(100));
    }
    d.dev(t::STATE_SET, &[4, 2]); // CW: the dial moves by the pitch as it settles
    d.push(t::STATE, &state(HZ + 2000 + 700, 2, 0));
    d.dev(t::SET_VALUE, &row(4154, 3));
    d.push(t::SETTING, &[0x3A, 0x10, 3, 3, 0, 0, 0]);
    assert!(d.holds());
    d.later(Duration::from_millis(1100));
    d.push(t::STATE, &state(HZ + 2000 + 700, 2, 0)); // the same again
    assert!(d.holds());
    d.push(t::STATE, &state(HZ, 2, 0));
    assert!(!d.holds());
    d.later(HAND_HOLD - Duration::from_millis(10));
    d.dev(t::CONTROL, &[1]);
    assert_eq!((d.holds(), d.dev_access()), (false, Some(vec![LISTEN, REASON_TAKEN_BACK, 1])));
    d.later(Duration::from_millis(10));
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
}

/// The page holds control for good once somebody pressed its key: a device gets it only when nobody there has changed
/// anything for a minute, the page is told, and has it again after. Its own press takes it back at once.
#[test]
fn the_computer_lends_only_when_nobody_is_at_it_and_takes_back_with_one_press() {
    let d = Desk::new();
    d.page(t::CONTROL, &[1]);
    d.later(HOME_IDLE - Duration::from_secs(1));
    d.dev(t::CONTROL, &[1]);
    assert_eq!((d.holds(), d.dev_access()), (false, Some(vec![LISTEN, REASON_OTHER])));
    d.page(t::STATE_SET, &tune(HZ));
    d.later(HOME_IDLE - Duration::from_secs(1));
    d.dev(t::CONTROL, &[1]);
    assert!(!d.holds());
    d.later(Duration::from_secs(1));
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
    assert_eq!(Desk::last(&d.page.1, t::ACCESS), Some(vec![LISTEN, REASON_OTHER]));
    d.dev(t::CONTROL, &[0]);
    assert_eq!(d.dev_access(), Some(vec![LISTEN, REASON_GIVEN_BACK]));
    assert_eq!((Desk::last(&d.page.1, t::ACCESS), d.hub.has_control(d.page.0)), (Some(vec![CONTROL, 0]), true));
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
    d.page(t::CONTROL, &[1]);
    assert_eq!((d.holds(), d.dev_access()), (false, Some(vec![LISTEN, REASON_OTHER])));
    // Its going gives control back too.
    d.later(HOME_IDLE);
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
    d.hub.detach(d.dev.0);
    assert!(d.hub.has_control(d.page.0));
}

#[test]
fn nothing_changes_under_something_being_sent() {
    for (what, ty, on, off) in [
        ("on the air", t::PTT_STATE, vec![1, 0, 0], vec![0, 0, 0]),
        ("a WSPR schedule", t::WSPR_STATE, vec![1, 1, 0, 4, 0], vec![0, 0, 0, 0, 0]),
        ("an FT8 contact", t::FT8_TX, vec![1, 1, 0], vec![0, 0, 0]),
        ("JS8's automatic replies", t::JS8_TX, vec![0, 0, 0, 0, 2], vec![0, 0, 0, 0, 0]),
        ("a picture", t::SSTV_TX, vec![1, 0], vec![0, 0]),
    ] {
        let d = Desk::new();
        d.push(ty, &on);
        d.later(HAND_HOLD);
        d.dev(t::CONTROL, &[1]);
        let n = lock(&d.radio).seen.len();
        for (ty, p) in [(t::STATE_SET, tune(1)), (t::SET_VALUE, row(4154, 1))] {
            d.dev(ty, &p);
            assert_eq!(Desk::last(&d.dev.1, t::ERROR).map(|e| (e[0], e[1])), Some((ERR_BUSY, ty)), "{what}");
        }
        assert_eq!(lock(&d.radio).seen.len(), n, "{what}");
        d.push(ty, &off);
        if ty == t::PTT_STATE {
            d.dev(t::CONTROL, &[1]);
            assert_eq!(d.dev_access(), Some(vec![LISTEN, REASON_TAKEN_BACK, 125]), "after a key-up of the radio's own");
            d.later(crate::hub::LOOP_HOLD);
        }
        d.dev(t::CONTROL, &[1]);
        d.dev(t::STATE_SET, &tune(1));
        assert_eq!(lock(&d.radio).rx, 1, "{what}");
    }
}

/// Stop from afar: the page's key-up ends, its repeats in flight and after don't key again, and a new press does.
#[test]
fn a_stop_from_afar_ends_the_pages_key_up_and_its_repeats_key_nothing() {
    let d = Desk::new();
    d.hub.set_level(d.dev.0, Level::Listen);
    let keyed = || lock(&d.radio).keyed;
    d.page(t::CONTROL, &[1]);
    d.page(t::PTT, &[1]);
    assert!(keyed());
    d.dev(t::PTT, &[0]);
    assert!(!keyed() && !d.hub.on_air());
    assert!(d.hub.took_stop(d.dev.0) && !d.hub.took_stop(d.dev.0), "said once");
    for _ in 0..12 {
        d.page(t::PTT, &[1]); // a finger that stays down
        assert!(!keyed());
        assert_eq!(Desk::last(&d.page.1, t::PTT_STATE), Some(vec![0, 0, 0]));
        d.later(Duration::from_millis(250));
    }
    d.page(t::PTT, &[0]);
    d.page(t::PTT, &[1]);
    assert!(keyed(), "let go and pressed again");
    d.dev(t::PTT, &[0]);
    assert!(!keyed());
    d.later(crate::hub::PTT_LAPSE); // the page says nothing when a key-up was ended for it
    d.page(t::PTT, &[1]);
    assert!(keyed(), "pressed again later");
    assert!(d.hub.has_control(d.page.0), "a stop takes nobody's control");
    // rigctld's key-up, held by the hub
    let guest = d.hub.attach(Role::Local, Box::new(|_| true));
    d.page(t::PTT, &[0]);
    d.send(guest, t::PTT, &[1]);
    assert!(keyed() && d.hub.repeat_ptt(guest));
    d.dev(t::PTT, &[0]);
    assert!(!d.hub.repeat_ptt(guest) && !keyed());
}

/// What a PTT off leaves running on the radio is stopped by the hub at home; with nothing sent, a PTT off is only that.
#[test]
fn a_stop_from_afar_ends_what_runs_by_itself() {
    for (what, ty, on, stop) in [
        ("a WSPR schedule", t::WSPR_STATE, vec![1, 1, 0, 4, 0], vec![(t::WSPR_CTL, vec![0; 7])]),
        ("an FT8 contact", t::FT8_TX, vec![1, 1, 0], vec![(t::FT8_SEND, vec![0; 4])]),
        ("JS8 and its automatic replies", t::JS8_TX, vec![0, 0, 0, 0, 2], vec![(t::JS8_SEND, vec![0; 3]), (t::JS8_SEND, vec![4, 0, 0])]),
        ("a picture", t::SSTV_TX, vec![1, 0], vec![(t::SSTV_SEND, vec![0, 0])]),
    ] {
        let d = Desk::new();
        d.page(t::CONTROL, &[1]);
        let sent = |d: &Desk| -> Vec<(u8, Vec<u8>)> { std::mem::take(&mut lock(&d.radio).seen).into_iter().map(|(_, f)| (f.ty, f.payload)).filter(|f| f.0 != t::PING).collect() };
        sent(&d);
        d.dev(t::PTT, &[0]);
        assert_eq!(sent(&d), vec![(t::PTT, vec![0])], "{what}: nothing is sent yet");
        assert!(!d.hub.took_stop(d.dev.0));
        d.push(ty, &on);
        d.dev(t::PTT, &[1]);
        assert_eq!(sent(&d), vec![], "{what}: PTT on");
        d.dev(t::PTT, &[0]);
        let mut all = vec![(t::PTT, vec![0])];
        all.extend(stop);
        assert_eq!(sent(&d), all, "{what}");
        assert!(d.hub.took_stop(d.dev.0), "{what}");
    }
}

/// Over the line: a device that only listens ends the page's key-up, and the page is told who did, for a minute.
#[test]
fn the_page_says_who_stopped_it() {
    let rig = Rig::still(); // the page's key-up doesn't lapse by itself
    let s = rig.server();
    let mut d = paired(&s, Level::Listen);
    d.tx(t::PTT, &[0]);
    d.tx(t::PING, &[1, 2, 3, 4]);
    d.r.until(t::PONG, W).unwrap();
    assert_eq!(s.stopped().0, "", "nothing was sent");
    rig.hub.from_client(rig.page, &frame(t::CONTROL, 2, &[1]));
    rig.hub.from_client(rig.page, &frame(t::PTT, 3, &[1]));
    assert!(soon(|| rig.hub.on_air()));
    let t0 = Instant::now();
    d.tx(t::PTT, &[0]);
    assert!(rig.wait_off(t0), "PTT off at the radio");
    assert!(soon(|| s.stopped().0 == "test device") && !rig.hub.on_air());
    let at = rig.wall.fetch_add(8 * 3600, Ordering::Relaxed);
    assert_eq!(s.stopped(), ("test device".to_string(), at), "still there in the morning, with its time");
    s.stop_seen();
    assert_eq!(s.stopped().0, "");
}

/// The radio has one set of streams. The page's wish goes first; a device joins what runs, starts what doesn't, and the
/// last one's going stops it.
#[test]
fn a_devices_streams_leave_the_pages_alone() {
    let subs = |d: &Desk| -> Vec<Vec<u8>> { std::mem::take(&mut lock(&d.radio).seen).into_iter().filter(|(_, f)| f.ty == t::SUBSCRIBE).map(|(_, f)| f.payload).collect() };
    let told = |d: &Desk| Desk::last(&d.dev.1, t::SUBSCRIBED).unwrap();
    let d = Desk::new();
    d.page(t::SUBSCRIBE, &[3, 10, 0, 2]);
    subs(&d);
    d.dev(t::SUBSCRIBE, &[3, 2, 64, 0]);
    assert_eq!((subs(&d), told(&d)), (vec![], vec![3, 10, 0, 2])); // the page's runs: joined as it is
    d.dev(t::SUBSCRIBE, &[2, 1, 0, 0]);
    assert_eq!((subs(&d), told(&d)), (vec![vec![2, 1, 0, 0]], vec![2, 1, 0, 0]));
    d.page(t::SUBSCRIBE, &[3, 0, 0, 0]);
    assert_eq!(subs(&d), vec![vec![3, 0, 0, 0], vec![3, 2, 64, 0]]); // the page's stop leaves the device's
    d.page(t::SUBSCRIBE, &[3, 10, 0, 2]);
    d.dev(t::SUBSCRIBE, &[3, 0, 0, 0]);
    assert_eq!((subs(&d), told(&d)), (vec![vec![3, 10, 0, 2]], vec![3, 0, 0, 0])); // and the device's stop the page's
    d.page(t::HELLO, &[1, 6, 0, 4, 0]);
    d.serve();
    assert_eq!(subs(&d), vec![vec![2, 1, 0, 0]]); // a new session on the radio
    d.hub.detach(d.dev.0);
    d.serve();
    assert_eq!(subs(&d), vec![vec![2, 0, 0, 0]]);
}

/// The receiver's I/Q (stream 7, 197 KB a second) is the computer's own: a paired device isn't told of it, so its page
/// draws the 512 points and never asks, its request goes nowhere, and no frame of it is put on the line.
#[test]
fn the_iq_stays_at_home() {
    let d = Desk::new();
    let ack = |caps2: u32| [&[1u8, 6, 0, 4, 1, 0][..], &u32::MAX.to_le_bytes(), &[CONTROL, 3], b"1.0", &caps2.to_le_bytes()].concat();
    lock(&d.radio).ack = Some(ack(u32::MAX));
    d.page(t::HELLO, &[1, 6, 0, 4, 0]);
    d.dev(t::HELLO, &[1, 6, 0, 4, 0]);
    let word = |got: &Mutex<Vec<Frame>>| u32::from_le_bytes(Desk::last(got, t::HELLO_ACK).unwrap()[15..19].try_into().unwrap());
    assert_eq!((word(&d.page.1), word(&d.dev.1)), (u32::MAX, 1 << 8)); // the page reads the I/Q's bit 9, the device not
    lock(&d.radio).seen.clear();
    d.dev(t::SUBSCRIBE, &[7, 1, 0, 0]);
    assert_eq!(Desk::last(&d.dev.1, t::ERROR).map(|p| (p[0], p[1], p[3])), Some((ERR_LINK_REFUSED, t::SUBSCRIBE, why::NOT_FOR_REMOTES)));
    assert!(lock(&d.radio).seen.iter().all(|(_, f)| f.ty != t::SUBSCRIBE));
    let out = Outbox::default();
    (1..8).for_each(|s| out.wants(s, true));
    for ty in [t::IQ, t::SPECTRUM] {
        assert!(out.put(Delivery::Bytes(frame(ty, 1, &[0; 40]))));
    }
    let g = lock(&out.0);
    assert_eq!((g.words.len(), g.streams.len(), g.sound.len(), g.streams[0].1[4]), (0, 1, 0, t::SPECTRUM));
}

/// The radio's frame of sound, a 1 kHz tone.
fn audio(no: u16) -> Vec<u8> {
    let mut p = no.to_le_bytes().to_vec();
    p.push(FORMAT);
    p.extend((0..240).flat_map(|i| (((i as f64 * std::f64::consts::TAU / 12.0).sin() * 8000.0) as i16).to_le_bytes()));
    frame(t::AUDIO, no as u8, &p)
}
/// The sound messages that come to a device within `time`: their counters, and all the bytes.
fn sounds(d: &mut Dev, time: Duration) -> (Vec<u16>, usize) {
    let (t0, mut l, mut n) = (Instant::now(), Vec::new(), 0);
    while t0.elapsed() < time {
        if let Some(b) = d.r.next(Duration::from_millis(20)).unwrap().filter(|b| b[0] == MARK) {
            let (no, _, f) = crate::sound::unpack(&b).unwrap();
            l.extend((0..f.len()).map(|i| no + i as u16));
            n += b.len();
        }
    }
    (l, n)
}

/// A device that only listens starts the radio's sound with nobody else on it, and gets it small; another that didn't
/// ask gets none; and it ends with the asking.
#[test]
fn the_radios_sound_goes_to_who_asked_and_ends_with_it() {
    let rig = Rig::new();
    let s = rig.server();
    let (mut d, mut e) = (paired(&s, Level::Listen), paired(&s, Level::Tune));
    let play = |from: u16| {
        for i in from..from + 50 {
            rig.hub.from_radio(&audio(i));
            std::thread::sleep(Duration::from_millis(5));
        }
    };
    d.tx(t::SUBSCRIBE, &[5, 1, 0, 0]);
    assert!(soon(|| rig.count(t::SUBSCRIBE, Some(5)) == 1), "it reaches the radio");
    std::thread::sleep(Duration::from_millis(30));
    let ((got, bytes), none) = std::thread::scope(|sc| {
        let (a, b) = (sc.spawn(|| sounds(&mut d, Duration::from_millis(1500))), sc.spawn(|| sounds(&mut e, Duration::from_millis(1500))));
        play(1);
        (a.join().unwrap(), b.join().unwrap())
    });
    assert_eq!(got, (1..=50).collect::<Vec<_>>());
    assert!((1000..6000).contains(&bytes), "{bytes} bytes for 1 s, 24,150 of the radio's");
    assert_eq!(none.0.len(), 0, "the other did not ask");
    d.tx(t::SUBSCRIBE, &[5, 0, 0, 0]);
    assert!(soon(|| rig.count(t::SUBSCRIBE, Some(5)) == 2), "the last one's going stops the radio");
    std::thread::sleep(Duration::from_millis(30));
    play(51);
    assert_eq!(sounds(&mut d, Duration::from_millis(100)).0.len(), 0);
}

/// A page that opens at home starts the radio's session anew. The device didn't ask for that: its sound goes on.
#[test]
fn a_new_session_at_home_leaves_a_devices_sound_on() {
    let subs = |d: &Desk| -> Vec<Vec<u8>> { std::mem::take(&mut lock(&d.radio).seen).into_iter().filter(|(_, f)| f.ty == t::SUBSCRIBE).map(|(_, f)| f.payload).collect() };
    let d = Desk::new();
    let heard = |d: &Desk| {
        lock(&d.dev.1).clear();
        d.push(t::AUDIO, &[1, 0, 2, 0, 0]);
        Desk::last(&d.dev.1, t::AUDIO).is_some()
    };
    d.dev(t::SUBSCRIBE, &[5, 1, 0, 0]);
    d.serve();
    assert!(heard(&d));
    subs(&d);
    d.page(t::HELLO, &[1, 6, 0, 4, 0]);
    d.serve();
    assert_eq!(subs(&d), vec![vec![5, 1, 0, 0]], "asked for again, once");
    assert!(heard(&d));
    d.dev(t::SUBSCRIBE, &[5, 0, 0, 0]);
    d.serve();
    subs(&d);
    d.page(t::HELLO, &[1, 6, 0, 4, 0]);
    d.serve();
    assert!(subs(&d).is_empty() && !heard(&d), "nobody listens: nothing is asked");
}

/// A device that turns its sound on and off without end costs the radio's link no more than its other questions do; and
/// better sound is its own.
#[test]
fn asking_for_sound_again_and_again_is_slowed() {
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Listen);
    let t0 = Instant::now();
    for i in 0..60u8 {
        d.tx(t::SUBSCRIBE, &[5, i % 2, 0, 0]);
    }
    assert!(soon(|| rig.count(t::SUBSCRIBE, Some(5)) >= 25));
    std::thread::sleep(Duration::from_millis(500).saturating_sub(t0.elapsed()));
    let n = rig.count(t::SUBSCRIBE, Some(5));
    assert!(n <= 30 + 10 * t0.elapsed().as_secs() as usize, "{n} at once");
    let mut size = |better: u8| {
        d.tx(t::SUBSCRIBE, &[5, 0, 0, 0]);
        d.tx(t::SUBSCRIBE, &[5, 1, better, 0]);
        std::thread::sleep(Duration::from_millis(9000 * u64::from(better == 0) + 1000));
        sounds(&mut d, Duration::from_millis(100));
        std::thread::scope(|sc| {
            sc.spawn(|| (0..50).for_each(|i| {
                rig.hub.from_radio(&audio(i));
                std::thread::sleep(Duration::from_millis(5));
            }));
            sounds(&mut d, Duration::from_millis(1000)).1
        })
    };
    // A busy computer loses some of the sound, never adds to it: the most of up to three tries counts.
    let (mut normal, mut better) = (0, 0);
    for _ in 0..3 {
        (normal, better) = (normal.max(size(0)), better.max(size(1)));
        if normal > 1000 && better > normal * 3 / 2 {
            break;
        }
    }
    assert!(normal > 1000 && better > normal * 3 / 2, "{normal} and {better} bytes");
}

/// There is no way for sound toward the radio: neither as the link's own frame (refused above) nor as the line's message.
#[test]
fn a_device_that_sends_sound_is_dropped() {
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Tune);
    d.tx(t::SUBSCRIBE, &[5, 1, 0, 0]);
    assert!(soon(|| rig.count(t::SUBSCRIBE, Some(5)) == 1));
    let before = rig.got().len();
    let h = Heard { at: Instant::now(), counter: 1, pcm: vec![0; 480] };
    d.r.raw(Talker::new(Instant::now()).pack(&[h]).unwrap()).unwrap();
    assert!(soon(|| s.here().0.is_empty()), "its line is closed");
    assert!(soon(|| rig.got().len() == before + 1), "the radio's sound is turned off, and nothing else");
}

/// What waits for a device: half a second of sound at the most, none that it didn't ask for, none after the radio said
/// that it ends, and words before it.
#[test]
fn a_slow_devices_sound_is_dropped_from_the_old_end() {
    let o = Outbox::default();
    let put = |no: u16| assert!(o.put(Delivery::Bytes(audio(no))));
    let nos = |n: usize| o.sound(n).map(|l| l.iter().map(|h| h.counter).collect::<Vec<_>>());
    put(1);
    assert_eq!(nos(1), None, "not asked for");
    o.wants(5, true);
    (0..100).for_each(put);
    assert!(o.put(Delivery::Bytes(frame(t::STATE, 1, &[0; 14]))) && o.take().is_some() && o.take().is_none());
    assert_eq!(nos(3), Some(vec![75, 76, 77]));
    let left: Vec<_> = std::iter::from_fn(|| nos(1)).flatten().collect();
    assert_eq!(left, (78..100).collect::<Vec<_>>());
    [7, 8, 20].into_iter().for_each(put);
    assert_eq!(nos(3), Some(vec![7, 8]), "a row that breaks is not one message");
    assert_eq!(nos(3), None, "it waits for the others");
    std::thread::sleep(SOUND_WAIT);
    assert_eq!(nos(3), Some(vec![20]), "but not for long");
    put(21);
    o.put(Delivery::Bytes(frame(t::SUBSCRIBED, 1, &[5, 0, 0, 0])));
    assert_eq!(nos(1), None, "the radio pauses it");
    put(22);
    o.wants(5, false);
    assert_eq!(nos(1), None);
    o.put(Delivery::Bytes(frame(t::AUDIO, 1, &[0, 0, 1, 0, 0])));
    assert_eq!(nos(1), None, "another format");
}

#[test]
fn the_one_key_cuts_off_and_a_cut_device_stays_out_until_it_is_let_in() {
    let dir = folder("cut");
    let rig = Rig::new();
    let app = Remotes::default();
    let bind: SocketAddr = "127.0.0.1:0".parse().unwrap();
    assert!(!app.status(&dir).unwrap().on);
    app.run(rig.slot(), &dir, bind);
    assert!(lock(&app.server).is_none(), "off until somebody turns it on");
    app.switch(rig.slot(), &dir, bind, true).unwrap();
    let own = Own::make().unwrap();
    app.code(true).unwrap();
    let st = app.status(&dir).unwrap();
    assert!(st.on && st.trouble.is_empty() && st.code_s > 290, "{} {}", st.trouble, st.code_s);
    let addr = SocketAddr::from(([127, 0, 0, 1], st.port));
    let mut r = Remote::connect(addr, None, &own).unwrap();
    let (pin, _) = r.pair(&st.code, "Phone").unwrap();
    let who = own.pin();
    assert!(soon(|| app.status(&dir).unwrap().devices[0].here));
    app.level(&dir, &who, Level::Tune).unwrap();
    let mut d = Dev { r, own: own.clone(), seq: 0 };
    d.control();
    assert!(app.status(&dir).unwrap().devices[0].tuning);
    app.level(&dir, &who, Level::Listen).unwrap(); // may tune no more: at once
    assert_eq!(d.r.until(t::ACCESS, W).unwrap().payload, vec![LISTEN, REASON_TAKEN_BACK]);
    assert_eq!(d.refused(t::CONTROL, &[1]), (ERR_LINK_REFUSED, why::LISTENER));
    app.level(&dir, &who, Level::Tune).unwrap();
    d.control();
    app.code(true).unwrap();
    app.cut(&dir).unwrap();
    assert!(rig.hub.holder().is_none(), "still held as the key's press returned");
    assert_eq!(d.ended(), "cut");
    let st = app.status(&dir).unwrap();
    assert!(st.code.is_empty() && st.devices[0].rec.cut && !st.devices[0].here);
    let hello = || Remote::connect(addr, Some(&pin), &own).map(|mut r| r.hello().unwrap());
    for _ in 0..3 {
        let a = hello().unwrap();
        assert_eq!((a.ok, a.why.as_str()), (false, "cut"));
    }
    app.let_in(&dir, &who).unwrap();
    assert!(hello().unwrap().ok);
    // Removed: a stranger again, its session gone at once.
    let mut r = Remote::connect(addr, Some(&pin), &own).unwrap();
    r.hello().unwrap();
    app.remove(&dir, &who).unwrap();
    assert_eq!(Dev { r, own: own.clone(), seq: 0 }.ended(), "removed");
    assert!(hello().is_err());
    app.switch(rig.slot(), &dir, bind, false).unwrap();
    assert!(TcpStream::connect(addr).is_err());
    std::fs::remove_dir_all(&dir).unwrap();
}

#[cfg(unix)]
#[test]
fn a_removal_ends_the_session_even_when_the_records_cant_be_saved() {
    use std::os::unix::fs::PermissionsExt;
    let dir = folder("ro");
    let rig = Rig::new();
    let app = Remotes::default();
    app.switch(rig.slot(), &dir, "127.0.0.1:0".parse().unwrap(), true).unwrap();
    let mut d = {
        let g = lock(&app.server);
        paired(g.as_ref().unwrap(), Level::Tune)
    };
    d.control();
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o500)).unwrap();
    let r = app.remove(&dir, &d.own.pin());
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o700)).unwrap();
    assert!(r.is_err());
    assert_eq!(d.ended(), "removed");
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o500)).unwrap();
    let r = app.switch(rig.slot(), &dir, "127.0.0.1:0".parse().unwrap(), false);
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o700)).unwrap();
    assert!(r.is_err() && lock(&app.server).is_none() && !app.status(&dir).unwrap().on);
    drop(app);
    std::fs::remove_dir_all(&dir).unwrap();
}

#[test]
fn the_radios_link_going_and_the_switch_say_why() {
    let rig = Rig::new();
    let slot = rig.slot();
    let s = Server::start(slot.clone(), rig.cfg()).unwrap();
    let mut a = paired(&s, Level::Listen);
    let own = a.own.clone();
    // The same device anew: the old line, broken without a word, goes.
    let b = Dev::again(&s, &own);
    assert_eq!(a.ended(), "again");
    assert_eq!(s.here().0.len(), 1);
    b.r.cut();
    let mut c = Dev::again(&s, &own);
    let hub = lock(&slot).take().unwrap();
    hub.close();
    assert_eq!(c.ended(), "no radio");
    let a = Remote::connect(s.addr(), Some(&s.pin()), &own).unwrap().hello().unwrap();
    assert_eq!((a.ok, a.why.as_str()), (false, "no radio"));
    let rig = Rig::new();
    *lock(&slot) = Some(rig.hub.clone());
    let mut d = Dev::again(&s, &own);
    drop(s);
    assert_eq!(d.ended(), "closing", "the app closes: not on purpose");
}

/// The switch turned off by a person is "off"; the app closing with the switch on is "closing", and it is on again after.
#[test]
fn the_switch_and_the_app_closing_are_two_reasons() {
    let (rig, dir) = (Rig::new(), folder("closing"));
    let bind = TcpListener::bind("127.0.0.1:0").unwrap().local_addr().unwrap();
    let r = Remotes::default();
    r.switch(rig.slot(), &dir, bind, true).unwrap();
    let mut a = paired(lock(&r.server).as_ref().unwrap(), Level::Listen);
    let own = a.own.clone();
    r.stop();
    assert_eq!(a.ended(), "closing");
    assert!(r.status(&dir).unwrap().on);
    r.run(rig.slot(), &dir, bind);
    let mut b = Dev::again(lock(&r.server).as_ref().unwrap(), &own);
    r.switch(rig.slot(), &dir, bind, false).unwrap();
    assert_eq!(b.ended(), "off");
    std::fs::remove_dir_all(&dir).unwrap();
}

// ---- lines that break

#[test]
fn a_line_without_a_word_ends_and_gives_control_back() {
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Tune);
    d.control();
    for i in 0..4 {
        rig.later(Duration::from_millis(14_999));
        d.tx(t::PING, &[1, 2, 3, i]);
        while d.r.until(t::PONG, W).unwrap().payload != [1, 2, 3, i] {} // the hub's own go to everybody
    }
    rig.later(Duration::from_millis(14_999));
    std::thread::sleep(Duration::from_millis(200));
    assert!(rig.hub.holder().is_some());
    rig.later(Duration::from_millis(1));
    assert!(soon(|| rig.hub.holder().is_none()));
    assert!(soon(|| s.conns() == 0));
}

#[test]
fn twenty_connections_at_once_and_a_paired_device_still_gets_in() {
    let rig = Rig::new();
    let s = rig.server();
    let own = {
        let d = paired(&s, Level::Tune);
        d.r.cut();
        d.own
    };
    assert!(soon(|| s.conns() == 0));
    let held: Vec<TcpStream> = (0..20).map(|_| TcpStream::connect(s.addr()).unwrap()).collect();
    assert!(soon(|| s.conns() == MAX_STRANGERS));
    drop(held);
    assert!(soon(|| s.conns() == 0), "{} left", s.conns());
    let all: Vec<_> = (0..20)
        .map(|_| {
            let (addr, own) = (s.addr(), own.clone());
            std::thread::spawn(move || Remote::connect(addr, None, &own).and_then(|mut r| r.hello()).map(|a| a.ok))
        })
        .collect();
    let ok = all.into_iter().map(|h| h.join().unwrap()).filter(|r| r == &Ok(true)).count();
    assert!(ok >= 1);
    assert!(soon(|| s.conns() == 0) && s.here().0.is_empty());
    let mut d = Dev::again(&s, &own);
    assert_eq!(d.control(), vec![CONTROL, 0]);
}

#[test]
fn a_client_trickling_its_handshake_is_closed_at_the_deadline() {
    let rig = Rig::new();
    let s = rig.server();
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

/// A slow device: its oldest spectrum goes first, what it can't do without waits, and past a limit the hub drops it.
#[test]
fn a_slow_device_loses_spectrum_first_then_the_line_and_holds_nobody() {
    let o = Outbox::default();
    let put = |ty: u8, seq: u8, n: usize| o.put(Delivery::Bytes(frame(ty, seq, &vec![0; n])));
    assert!(put(t::SPECTRUM, 0, 500));
    assert!(o.take().is_none(), "not asked for");
    o.wants(3, true);
    for i in 0..50 {
        assert!(put(t::SPECTRUM, i, 500) && put(t::STATE, i, 14));
    }
    let left: Vec<(u8, u8)> = std::iter::from_fn(|| o.take()).map(|b| (b[4], b[5])).collect();
    assert_eq!(left[..50], (0..50).map(|i| (t::STATE, i)).collect::<Vec<_>>()[..]);
    assert_eq!(left[50..], (42..50).map(|i| (t::SPECTRUM, i)).collect::<Vec<_>>()[..]);
    assert!(put(0x99, 0, 30) && put(t::SETTING, 0, 20) && o.take().is_none(), "its place and its menus stay at home");
    let n = (0..WORDS_MAX).take_while(|_| put(t::CHAN, 0, 1000)).count();
    assert_eq!((n, o.over()), (WORDS_MAX / 1008, "slow"));

    // A real line whose far end reads nothing: the radio's frames never wait for it, and it goes.
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Tune);
    d.control();
    d.tx(t::SUBSCRIBE, &[3, 20, 0, 2]);
    assert!(soon(|| rig.count(t::SUBSCRIBE, Some(3)) == 1));
    socket2::SockRef::from(&d.r.ws.get_ref().sock).set_recv_buffer_size(4096).unwrap();
    let (t0, mut worst) = (Instant::now(), Duration::ZERO);
    while t0.elapsed() < Duration::from_secs(90) && !s.here().0.is_empty() {
        let t1 = Instant::now();
        rig.hub.from_radio(&frame(t::SPECTRUM, 0, &[0; 1000]));
        worst = worst.max(t1.elapsed());
        std::thread::sleep(Duration::from_micros(500));
    }
    assert!(s.here().0.is_empty(), "still there");
    assert!(worst < WRITE_WAIT / 2, "{worst:?}: whoever waits for that line waits all of WRITE_WAIT");
    assert!(rig.hub.holder().is_none());
}

/// A pretended bad line (road.py's, from Dashboard's side): `delay` each way; stalled, nothing arrives and nothing closes.
struct Road {
    addr: SocketAddr,
    stalled: Arc<AtomicBool>,
    socks: Arc<Mutex<Vec<TcpStream>>>,
}

impl Road {
    fn new(to: SocketAddr, delay: Duration) -> Road {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let (addr, stalled, socks) = (l.local_addr().unwrap(), Arc::new(AtomicBool::new(false)), Arc::new(Mutex::new(Vec::new())));
        let (st, so) = (stalled.clone(), socks.clone());
        std::thread::spawn(move || {
            for a in l.incoming().flatten() {
                lock(&so).push(a.try_clone().unwrap());
                if st.load(Ordering::Relaxed) {
                    continue;
                }
                let b = TcpStream::connect(to).unwrap();
                lock(&so).push(b.try_clone().unwrap());
                for (mut x, mut y) in [(a.try_clone().unwrap(), b.try_clone().unwrap()), (b, a)] {
                    let (tx, rx) = std::sync::mpsc::channel::<(Instant, Vec<u8>)>();
                    let st = st.clone();
                    std::thread::spawn(move || {
                        for (at, d) in rx {
                            std::thread::sleep(at.saturating_duration_since(Instant::now()));
                            while st.load(Ordering::Relaxed) {
                                std::thread::sleep(Duration::from_millis(20));
                            }
                            if d.is_empty() || y.write_all(&d).is_err() {
                                let _ = y.shutdown(std::net::Shutdown::Write);
                                return;
                            }
                        }
                    });
                    std::thread::spawn(move || loop {
                        let mut b = vec![0; 65536];
                        let n = x.read(&mut b).unwrap_or(0);
                        b.truncate(n);
                        if tx.send((Instant::now() + delay, b)).is_err() || n == 0 {
                            return;
                        }
                    });
                }
            }
        });
        Road { addr, stalled, socks }
    }
    fn cut(&self) { lock(&self.socks).drain(..).for_each(|s| drop(s.shutdown(std::net::Shutdown::Both))) }
}

#[test]
fn a_bad_road_twenty_tunes_a_stall_a_cut_and_a_clean_end() {
    let rig = Rig::new();
    let s = rig.server();
    let own = paired(&s, Level::Tune).own;
    let road = Road::new(s.addr(), Duration::from_millis(120));
    let mut d = Dev::by(road.addr, &s, &own);
    d.control();
    for i in 0..20 {
        assert_eq!(d.tune(HZ + i * 1000), Some(HZ + i * 1000));
    }
    assert_eq!(lock(&rig.radio).rx, HZ + 19_000);
    // Stalled with a tune on its way: it is late, not lost or doubled, and the home end lets go after its 15 s.
    road.stalled.store(true, Ordering::Relaxed);
    d.tx(t::STATE_SET, &tune(1_000_000));
    assert!(rig.hub.holder().is_some());
    rig.later(IDLE);
    assert!(soon(|| rig.hub.holder().is_none()));
    assert!(d.r.recv(Duration::from_millis(100)).is_none());
    road.cut();
    road.stalled.store(false, Ordering::Relaxed);
    assert!(soon(|| s.conns() == 0));
    assert_eq!(lock(&rig.radio).rx, HZ + 19_000, "the stalled tune came through a dead session");
    // Back: a new session, listening, with nothing of the old one's kept.
    let mut d = Dev::by(road.addr, &s, &own);
    assert_eq!(d.refused(t::STATE_SET, &tune(1)), (ERR_LISTEN_ONLY, 0));
    d.control();
    assert_eq!(d.tune(HZ), Some(HZ));
    // Cut in the middle of a tune: done once or not at all, and control goes back.
    let n = rig.count(t::STATE_SET, None);
    d.tx(t::STATE_SET, &tune(HZ + 1));
    road.cut();
    assert!(soon(|| rig.hub.holder().is_none()));
    assert!(rig.count(t::STATE_SET, None) <= n + 1);
    // A clean end.
    let mut d = Dev::by(road.addr, &s, &own);
    d.control();
    d.r.close();
    assert!(soon(|| rig.hub.holder().is_none() && s.conns() == 0));
}

/// Runs in a process of its own for the test below, which kills it: a home end, or a far end that takes control.
#[test]
#[ignore]
fn one_end_in_its_own_process() {
    let Ok(own) = std::env::var("OPENPMR_FAR") else {
        let rig = Rig::new();
        let s = rig.server();
        let d = paired(&s, Level::Tune);
        println!("\nHOME {} {} {}", s.addr(), s.pin(), serde_json::to_string(&d.own).unwrap());
        std::thread::sleep(Duration::from_secs(30));
        return;
    };
    let own: Own = serde_json::from_str(&own).unwrap();
    let mut r = Remote::connect(std::env::var("OPENPMR_HOME").unwrap().parse().unwrap(), None, &own).unwrap();
    assert!(r.hello().unwrap().ok);
    r.send(t::CONTROL, 1, &[1]).unwrap();
    std::thread::sleep(Duration::from_secs(30));
}

#[test]
fn either_end_killed_ends_the_session_and_gives_back_what_it_held() {
    use std::io::BufRead;
    let child = |env: &[(&str, String)]| {
        let mut c = std::process::Command::new(std::env::current_exe().unwrap());
        c.args(["--ignored", "--exact", "--nocapture", "remote::tests::one_end_in_its_own_process"]).envs(env.iter().map(|(k, v)| (*k, v.as_str())));
        c.stdin(std::process::Stdio::null()).stdout(std::process::Stdio::piped()).stderr(std::process::Stdio::null()).spawn().unwrap()
    };
    // The far end: Child::kill is SIGKILL.
    let rig = Rig::new();
    let s = rig.server();
    let own = {
        let d = paired(&s, Level::Tune);
        d.r.cut();
        d.own
    };
    let mut far = child(&[("OPENPMR_FAR", serde_json::to_string(&own).unwrap()), ("OPENPMR_HOME", s.addr().to_string())]);
    let held = soon(|| rig.hub.holder().is_some());
    far.kill().unwrap();
    far.wait().unwrap();
    assert!(held);
    assert!(soon(|| rig.hub.holder().is_none() && s.conns() == 0));
    // The home end.
    let mut home = child(&[]);
    let line = std::io::BufReader::new(home.stdout.take().unwrap()).lines().map_while(Result::ok).find(|l| l.starts_with("HOME ")).expect("its address");
    let f: Vec<&str> = line.splitn(4, ' ').collect();
    let mut r = Remote::connect(f[1].parse().unwrap(), Some(f[2]), &serde_json::from_str(f[3]).unwrap()).unwrap();
    let ok = r.hello().unwrap().ok;
    home.kill().unwrap();
    home.wait().unwrap();
    assert!(ok);
    let t0 = Instant::now();
    while r.ws.send(Message::Ping(Vec::new())).is_ok() && t0.elapsed() < W {
        r.recv(Duration::from_millis(20));
    }
    assert!(t0.elapsed() < W && r.why.is_empty());
}

#[test]
fn only_private_addresses_are_served() {
    for a in ["192.168.1.5", "10.0.0.2", "172.16.4.1", "169.254.3.3", "127.0.0.1", "100.64.0.1", "100.127.255.1", "fd12::1", "fe80::1", "::1", "::ffff:192.168.0.9"] {
        assert!(lan(a.parse().unwrap()), "{a}");
    }
    for a in ["8.8.8.8", "100.63.255.255", "100.128.0.1", "2001:db8::1", "::ffff:8.8.8.8"] {
        assert!(!lan(a.parse().unwrap()), "{a}");
    }
}

// ---- remote-lan's key-up rules, with sending opened for the test alone

/// On a clock that stands still: PTT off there is never the hub's own, for a key-up whose repeats stopped.
fn keyer() -> (Rig, Server, Dev) {
    let rig = Rig::still();
    let s = rig.server();
    let mut d = paired(&s, Level::Tune);
    d.control();
    assert_eq!(d.refused(t::PTT, &[1]), (ERR_LINK_REFUSED, why::NOT_FOR_REMOTES)); // shut, as built
    rig.hub.open_sends();
    (rig, s, d)
}

#[test]
fn a_dropped_connection_unkeys_within_1_s() {
    let (rig, _s, mut d) = keyer();
    d.key_up();
    let t0 = Instant::now();
    d.r.cut();
    assert!(rig.wait_off(t0), "by the drop itself; a drop nobody sees is the next test's");
}

#[test]
fn a_slow_connection_unkeys_within_1_s_and_its_late_frames_never_key() {
    let (rig, _s, mut d) = keyer();
    d.key_up();
    let (t0, offs) = (Instant::now(), rig.count(t::PTT, Some(0)));
    rig.later(Duration::from_millis(999));
    rig.hub.tick();
    d.tx(t::STATE_GET, &[]);
    d.r.until(t::STATE, W).unwrap(); // the radio has all that the tick sent
    assert_eq!(rig.count(t::PTT, Some(0)), offs);
    rig.later(Duration::from_millis(1));
    assert!(rig.wait_off(t0));
    let ons = rig.count(t::PTT, Some(1));
    assert_eq!(d.refused(t::PTT, &[1]), (ERR_TX_REFUSED, why::STALE));
    assert_eq!(d.refused(t::PTT, &[1]), (ERR_TX_REFUSED, why::STALE));
    assert_eq!(rig.count(t::PTT, Some(1)), ons);
    d.tx(t::PTT, &[0]);
    d.key_up();
    assert_eq!(rig.count(t::PTT, Some(1)), ons + 1);
}

#[test]
fn a_replayed_frame_never_keys() {
    let (rig, _s, mut d) = keyer();
    d.key_up();
    let on = d.seq;
    d.tx(t::PTT, &[0]);
    assert_eq!(d.r.until(t::PTT_STATE, W).unwrap().payload[0], 0);
    for seq in [on, on.wrapping_sub(1), d.seq] {
        d.r.send(t::PTT, seq, &[1]).unwrap();
        let e = d.r.until(t::ERROR, W).expect("ERROR");
        assert_eq!((e.payload[0], e.payload[3]), (ERR_BAD_VALUE, why::REPLAYED));
    }
    assert_eq!(rig.count(t::PTT, Some(1)), 1);
}

#[test]
fn a_remote_never_re_keys_after_the_radio_unkeys() {
    let (rig, _s, mut d) = keyer();
    d.key_up();
    rig.hub.from_radio(&frame(t::PTT_STATE, 0, &[0, 6, 0]));
    assert_eq!(d.refused(t::PTT, &[1]), (ERR_TX_REFUSED, why::STALE));
    std::thread::sleep(Duration::from_millis(100));
    assert_eq!(rig.count(t::PTT, Some(1)), 1);
}

#[test]
fn a_removed_device_and_the_pages_press_unkey_at_once() {
    let (rig, s, mut d) = keyer();
    d.key_up();
    let t0 = Instant::now();
    s.end(&|_| true, "removed");
    assert!(rig.hub.holder().is_none(), "at once: before that returned");
    assert!(rig.wait_off(t0));
    let (rig, s, mut a) = keyer();
    let mut b = paired(&s, Level::Tune);
    assert_eq!(b.control(), vec![LISTEN, REASON_OTHER]);
    assert_eq!(b.refused(t::PTT, &[1]), (ERR_LISTEN_ONLY, 0));
    a.key_up();
    let t0 = Instant::now();
    rig.hub.from_client(rig.page, &frame(t::CONTROL, 2, &[1]));
    assert!(!matches!(rig.hub.holder(), Some(crate::hub::Holder::Remote(_))), "at once: before that returned");
    assert!(rig.wait_off(t0));
    assert_eq!(a.r.until(t::ACCESS, W).unwrap().payload, vec![LISTEN, REASON_OTHER]);
    assert_eq!(a.refused(t::PTT, &[1]), (ERR_LISTEN_ONLY, 0));
}

#[path = "remote_hold_tests.rs"]
mod hold;
#[path = "remote_near_tests.rs"]
pub mod near;
#[path = "remote_far_tests.rs"]
mod away;

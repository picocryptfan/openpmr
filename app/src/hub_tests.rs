// hub.rs on a fake radio: the codec, hand-off between clients, PTT repeats end to end, PTT off on a lost client and
// on stopped repeats, the radio's take-back (ACCESS reason 6), the hub's PING past the radio's 5 s idle close, replies
// routed to their client, the role hook, and rigctld (rigctld.rs's server) through HubLink.
use super::*;
use crate::rigctld::Server;
use std::io::{BufRead, BufReader};
use std::net::TcpStream;
use std::sync::atomic::AtomicU64;

/// A clock the test moves.
struct Fake {
    base: Instant,
    ms: AtomicU64,
}
impl Fake {
    fn new() -> Arc<Fake> { Arc::new(Fake { base: Instant::now(), ms: AtomicU64::new(0) }) }
    fn add(&self, ms: u64) { self.ms.fetch_add(ms, Ordering::Relaxed); }
    fn clock(self: &Arc<Fake>) -> Clock {
        let f = self.clone();
        Arc::new(move || f.base + Duration::from_millis(f.ms.load(Ordering::Relaxed)))
    }
}

/// The radio behind the port, with its own rules: the 1 s PTT keep-alive and the 5 s idle close.
struct Radio {
    q: Arc<Mutex<Vec<u8>>>,
    dec: Decoder,
    clock: Clock,
    base: Instant,
    access_on_hello: u8,
    keyed: bool,
    /// A trip: PTT on is ignored until the test clears it.
    latched: bool,
    last_ptt: u64,
    last_rx: u64,
    closed: bool,
    seen: Vec<(u64, Frame)>,
    rx_hz: u32,
    value: i32,
}

impl Radio {
    fn new(clock: Clock, access_on_hello: u8) -> Radio {
        let base = clock();
        Radio {
            q: Arc::new(Mutex::new(Vec::new())),
            dec: Decoder::default(),
            clock,
            base,
            access_on_hello,
            keyed: false,
            latched: false,
            last_ptt: 0,
            last_rx: 0,
            closed: false,
            seen: Vec::new(),
            rx_hz: 7_074_000,
            value: 3,
        }
    }
    fn writer(&self) -> Writer {
        let q = self.q.clone();
        Box::new(move |b: &[u8]| {
            lock(&q).extend_from_slice(b);
            true
        })
    }
    fn ms(&self) -> u64 { (self.clock)().saturating_duration_since(self.base).as_millis() as u64 }
    fn state(&self) -> Vec<u8> {
        let mut p = self.rx_hz.to_le_bytes().to_vec();
        p.extend_from_slice(&self.rx_hz.to_le_bytes());
        p.extend_from_slice(&[2, 0, 0xB8, 0x0B, 50, 0]);
        p
    }
    /// Reads what the hub wrote and answers it, then applies its own timers.
    fn serve(&mut self, hub: &Hub) {
        let bytes = std::mem::take(&mut *lock(&self.q));
        let now = self.ms();
        let frames = self.dec.feed(&bytes, (self.clock)());
        for f in frames {
            self.seen.push((now, f.clone()));
            if self.closed {
                continue;
            }
            self.last_rx = now;
            let p = &f.payload;
            let out: Option<(u8, Vec<u8>)> = match f.ty {
                t::HELLO => Some((t::HELLO_ACK, vec![1, 6, 0, 4, 1, 0, 4, 0, 0, 0, self.access_on_hello])),
                t::CONTROL if p[0] != 0 => Some((t::ACCESS, vec![CONTROL, 1])),
                t::CONTROL => Some((t::ACCESS, vec![LISTEN, REASON_GIVEN_BACK])),
                t::STATE_GET => Some((t::STATE, self.state())),
                t::STATE_SET => {
                    if p[0] & 1 != 0 {
                        self.rx_hz = u32::from_le_bytes([p[1], p[2], p[3], p[4]]);
                    }
                    Some((t::STATE, self.state()))
                }
                t::PTT if p[0] != 0 && self.latched => None,
                t::PTT if p[0] != 0 => {
                    self.last_ptt = now;
                    if self.keyed {
                        None
                    } else {
                        self.keyed = true;
                        Some((t::PTT_STATE, vec![1, 0, 0]))
                    }
                }
                t::PTT => {
                    let was = self.keyed;
                    self.keyed = false;
                    was.then(|| (t::PTT_STATE, vec![0, 0, 0]))
                }
                t::SET_GET | t::SET_VALUE => {
                    if f.ty == t::SET_VALUE {
                        self.value = i32::from_le_bytes([p[2], p[3], p[4], p[5]]);
                    }
                    let mut s = vec![p[0], p[1], 0];
                    s.extend_from_slice(&self.value.to_le_bytes());
                    s.extend_from_slice(&[0; 9]);
                    Some((t::SETTING, s))
                }
                t::PING => Some((t::PONG, p.clone())),
                t::BYE => {
                    self.closed = true;
                    None
                }
                _ => None,
            };
            if let Some((ty, payload)) = out {
                hub.from_radio(&frame(ty, f.seq, &payload));
            }
        }
        if self.keyed && now.saturating_sub(self.last_ptt) > 1000 {
            self.keyed = false; // the radio's own keep-alive lapsed
            hub.from_radio(&frame(t::PTT_STATE, 0, &[0, 3, 0]));
        }
        if !self.closed && now.saturating_sub(self.last_rx) >= 5000 {
            self.closed = true; // the radio's idle close
        }
    }
    fn count(&self, ty: u8, first: Option<u8>) -> usize {
        self.seen.iter().filter(|(_, f)| f.ty == ty && first.map_or(true, |b| f.payload.first() == Some(&b))).count()
    }
}

/// A client that keeps what it gets; `alive` false makes its sink fail.
struct Got {
    frames: Arc<Mutex<Vec<Frame>>>,
    alive: Arc<AtomicBool>,
    id: u32,
}
impl Got {
    fn attach(hub: &Hub, role: Role) -> Got {
        let frames = Arc::new(Mutex::new(Vec::new()));
        let alive = Arc::new(AtomicBool::new(true));
        let (f, a) = (frames.clone(), alive.clone());
        let id = hub.attach(
            role,
            Box::new(move |d| {
                if let Delivery::Bytes(b) = d {
                    lock(&f).extend(Decoder::default().feed(&b, Instant::now()));
                }
                a.load(Ordering::Relaxed)
            }),
        );
        Got { frames, alive, id }
    }
    fn send(&self, hub: &Hub, ty: u8, seq: u8, payload: &[u8]) { assert!(hub.from_client(self.id, &frame(ty, seq, payload))); }
    fn last(&self, ty: u8) -> Option<Frame> { lock(&self.frames).iter().rev().find(|f| f.ty == ty).cloned() }
    fn count(&self, ty: u8) -> usize { lock(&self.frames).iter().filter(|f| f.ty == ty).count() }
}

/// A hub on a fake radio and clock, with the page attached and its HELLO answered.
fn setup(access: u8, policy: Policy) -> (Arc<Fake>, Arc<Hub>, Radio, Got) {
    let clock = Fake::new();
    let mut radio = Radio::new(clock.clock(), access);
    let hub = Hub::new(radio.writer(), clock.clock(), policy);
    let page = Got::attach(&hub, Role::Local);
    page.send(&hub, t::HELLO, 1, &[1, 6, 0, 4, 0]);
    radio.serve(&hub);
    assert!(hub.session_open());
    (clock, hub, radio, page)
}

#[test]
fn codec_round_trip_resync_and_bad_crc() {
    let a = frame(t::STATE_SET, 9, &[1, 2, 3, 4, 5]);
    let mut bad = frame(t::PING, 3, &[0, 0, 0, 0]);
    let n = bad.len();
    bad[n - 1] ^= 0xFF;
    let mut bytes = vec![0x00, 0xC3, 0x11];
    bytes.extend(&bad);
    bytes.extend(&a);
    let mut d = Decoder::default();
    let now = Instant::now();
    let (x, y) = bytes.split_at(7);
    let mut got = d.feed(x, now);
    got.extend(d.feed(y, now));
    assert_eq!(got, vec![Frame { ty: t::STATE_SET, seq: 9, payload: vec![1, 2, 3, 4, 5] }]);
    // A partial frame left 500 ms is dropped, as the radio's decoder does.
    let mut d = Decoder::default();
    assert!(d.feed(&a[..4], now).is_empty());
    assert!(d.feed(&a[4..], now + Duration::from_millis(600)).is_empty());
}

#[test]
fn hand_off_remote_then_the_person_at_the_computer_takes_it_back() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let remote = Got::attach(&hub, Role::Remote);
    remote.send(&hub, t::CONTROL, 4, &[1]);
    radio.serve(&hub);
    assert_eq!(remote.last(t::ACCESS).map(|f| f.payload), Some(vec![CONTROL, 0]));
    assert_eq!(hub.holder(), Some(Holder::Remote(remote.id)));
    // The page can't send what needs control while the remote holds it; the radio never sees it.
    page.send(&hub, t::STATE_SET, 7, &[1, 0, 0, 0, 0]);
    radio.serve(&hub);
    assert_eq!(page.last(t::ERROR).map(|f| f.payload), Some(vec![ERR_LISTEN_ONLY, t::STATE_SET, 7, 0]));
    assert_eq!(radio.count(t::STATE_SET, None), 0);
    // A second remote can't take it from the first.
    let other = Got::attach(&hub, Role::Remote);
    other.send(&hub, t::CONTROL, 1, &[1]);
    assert_eq!(other.last(t::ACCESS).map(|f| f.payload), Some(vec![LISTEN, REASON_OTHER]));
    // The remote keys; one click at the computer takes control back and unkeys it at once.
    remote.send(&hub, t::PTT, 5, &[1]);
    radio.serve(&hub);
    assert!(radio.keyed);
    page.send(&hub, t::CONTROL, 8, &[1]);
    radio.serve(&hub);
    assert!(!radio.keyed);
    assert_eq!(radio.count(t::PTT, Some(0)), 1);
    assert_eq!(remote.last(t::ACCESS).map(|f| f.payload), Some(vec![LISTEN, REASON_OTHER]));
    assert_eq!(hub.holder(), Some(Holder::Local));
    assert!(hub.has_control(page.id) && !hub.has_control(remote.id));
    remote.send(&hub, t::PTT, 6, &[1]);
    radio.serve(&hub);
    assert!(!radio.keyed);
    assert_eq!(remote.last(t::ERROR).map(|f| f.payload[0]), Some(ERR_LISTEN_ONLY));
}

#[test]
fn ptt_repeats_pass_through_and_stopped_repeats_unkey_at_1000_ms() {
    let (clock, hub, mut radio, _page) = setup(CONTROL, Box::new(allow_all));
    let remote = Got::attach(&hub, Role::Remote);
    remote.send(&hub, t::CONTROL, 1, &[1]);
    for i in 0..8u8 {
        remote.send(&hub, t::PTT, 10 + i, &[1]);
        hub.tick();
        radio.serve(&hub);
        clock.add(250);
    }
    assert!(radio.keyed);
    assert_eq!(radio.count(t::PTT, Some(1)), 8);
    assert_eq!(radio.count(t::PTT, Some(0)), 0);
    // Repeats stop: nothing at 999 ms after the last, PTT off from the hub at 1000 ms.
    clock.add(749);
    hub.tick();
    radio.serve(&hub);
    assert_eq!(radio.count(t::PTT, Some(0)), 0);
    clock.add(1);
    hub.tick();
    radio.serve(&hub);
    assert_eq!(radio.count(t::PTT, Some(0)), 1);
    assert!(!radio.keyed);
}

#[test]
fn a_lost_client_is_unkeyed_at_once() {
    let (_c, hub, mut radio, _page) = setup(CONTROL, Box::new(allow_all));
    // Detached while keyed.
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    a.send(&hub, t::PTT, 2, &[1]);
    radio.serve(&hub);
    assert!(radio.keyed);
    hub.detach(a.id);
    radio.serve(&hub);
    assert!(!radio.keyed);
    assert_eq!(hub.holder(), None);
    // Its connection fails while keyed: the next frame the hub hands it finds it gone.
    let b = Got::attach(&hub, Role::Remote);
    b.send(&hub, t::CONTROL, 1, &[1]);
    b.send(&hub, t::PTT, 2, &[1]);
    radio.serve(&hub);
    assert!(radio.keyed);
    b.alive.store(false, Ordering::Relaxed);
    hub.from_radio(&frame(t::METERS, 0, &[0; 10]));
    radio.serve(&hub);
    assert!(!radio.keyed);
    assert_eq!(radio.count(t::PTT, Some(0)), 2);
    assert!(!hub.has_client(b.id));
}

#[test]
fn the_radios_take_back_reason_6_ends_every_clients_control() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let remote = Got::attach(&hub, Role::Remote);
    remote.send(&hub, t::CONTROL, 1, &[1]);
    remote.send(&hub, t::PTT, 2, &[1]);
    radio.serve(&hub);
    assert!(hub.has_control(remote.id));
    radio.keyed = false; // the radio unkeys as its operator takes control back
    hub.from_radio(&frame(t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK]));
    for c in [&page, &remote] {
        assert_eq!(c.last(t::ACCESS).map(|f| f.payload), Some(vec![LISTEN, REASON_TAKEN_BACK]));
        assert!(!hub.has_control(c.id));
    }
    assert_eq!(hub.holder(), None);
    remote.send(&hub, t::PTT, 3, &[1]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::PTT, Some(1)), 1);
    assert_eq!(remote.last(t::ERROR).map(|f| f.payload[0]), Some(ERR_LISTEN_ONLY));
}

#[test]
fn the_hubs_ping_keeps_the_session_open_past_the_radios_5_s_idle_close() {
    let (clock, hub, mut radio, page) = setup(LISTEN, Box::new(allow_all));
    for _ in 0..120 {
        clock.add(100);
        hub.tick();
        radio.serve(&hub);
    }
    assert!(!radio.closed, "the radio closed the session");
    let pings: Vec<u64> = radio.seen.iter().filter(|(_, f)| f.ty == t::PING).map(|(ms, _)| *ms).collect();
    assert!(pings.len() >= 6, "{pings:?}");
    assert!(pings.windows(2).all(|w| w[1] - w[0] <= 2000), "{pings:?}");
    // The radio's PONGs reach the page (its drop counts); the page's own PING is answered by the hub.
    assert!(page.count(t::PONG) >= 6);
    page.send(&hub, t::PING, 40, &[9, 9, 9, 9]);
    assert_eq!(page.last(t::PONG), Some(Frame { ty: t::PONG, seq: 40, payload: vec![9, 9, 9, 9] }));
    // With no hub PING the radio closes at 5 s: the fake's rule is real.
    let mut quiet = Radio::new(clock.clock(), LISTEN);
    quiet.serve(&hub);
    clock.add(5000);
    quiet.serve(&hub);
    assert!(quiet.closed);
}

#[test]
fn replies_go_to_their_own_client_with_its_own_sequence() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let other = Got::attach(&hub, Role::Local);
    page.send(&hub, t::STATE_GET, 5, &[]);
    other.send(&hub, t::STATE_GET, 5, &[]);
    other.send(&hub, t::SET_GET, 6, &[0x36, 0x42]);
    radio.serve(&hub);
    assert_eq!(page.count(t::STATE), 1);
    assert_eq!(other.count(t::STATE), 1);
    assert_eq!(page.count(t::SETTING), 0);
    assert_eq!(other.last(t::SETTING).map(|f| f.seq), Some(6));
    assert_eq!(page.last(t::STATE).map(|f| f.seq), Some(5));
    let seqs: Vec<u8> = radio.seen.iter().filter(|(_, f)| f.ty == t::STATE_GET).map(|(_, f)| f.seq).collect();
    assert_eq!(seqs.len(), 2);
    assert_ne!(seqs[0], seqs[1]);
}

#[test]
fn a_guest_with_the_lend_never_restarts_the_radio_and_the_page_still_reads_its_record() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let remote = Got::attach(&hub, Role::Remote);
    remote.send(&hub, t::CONTROL, 1, &[1]);
    remote.send(&hub, t::RESTART, 2, &[1]);
    page.send(&hub, t::DIAG_GET, 3, &[0, 0]);
    radio.serve(&hub);
    assert_eq!(remote.last(t::ERROR).map(|f| f.payload), Some(vec![ERR_LINK_REFUSED, t::RESTART, 2, WHY_NOT_NEAR]));
    assert_eq!(radio.count(t::RESTART, None), 0);
    assert_eq!(radio.count(t::DIAG_GET, None), 1);
    remote.send(&hub, t::PEEK, 6, &[0, 0, 0, 0x24, 4, 0]);   // nor reads its RAM
    radio.serve(&hub);
    assert_eq!(remote.last(t::ERROR).map(|f| f.payload), Some(vec![ERR_LINK_REFUSED, t::PEEK, 6, WHY_NOT_USB]));
    assert_eq!(radio.count(t::PEEK, None), 0);
    remote.send(&hub, t::SCREEN_GET, 7, &[0, 0, 0, 0, 160, 0, 3, 0]);   // nor its screen
    radio.serve(&hub);
    assert_eq!(remote.last(t::ERROR).map(|f| f.payload), Some(vec![ERR_LINK_REFUSED, t::SCREEN_GET, 7, WHY_NOT_USB]));
    assert_eq!(radio.count(t::SCREEN_GET, None), 0);
    page.send(&hub, t::CONTROL, 4, &[1]);
    page.send(&hub, t::RESTART, 5, &[0]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::RESTART, None), 1);
}

#[test]
fn a_guest_reads_the_radios_record_only_with_the_lend_and_the_policys_yes() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let remote = Got::attach(&hub, Role::Remote);
    for (i, section) in [0u8, 1, 2, 3].into_iter().enumerate() {
        let seq = i as u8 + 1;
        remote.send(&hub, t::DIAG_GET, seq, &[section, 0]);
        radio.serve(&hub);
        assert_eq!(remote.last(t::ERROR).map(|f| f.payload), Some(vec![ERR_LISTEN_ONLY, t::DIAG_GET, seq, 0]));
    }
    assert_eq!(radio.count(t::DIAG_GET, None), 0);
    remote.send(&hub, t::CONTROL, 5, &[1]);
    radio.serve(&hub);
    remote.send(&hub, t::DIAG_GET, 6, &[0, 0]);
    page.send(&hub, t::DIAG_GET, 7, &[0, 0]);   // the page reads it whoever holds the lend
    radio.serve(&hub);
    assert_eq!(radio.count(t::DIAG_GET, None), 2);
    let policy: Policy = Box::new(|role, ty, _| (role == Role::Remote && ty == t::DIAG_GET).then_some(3));
    let (_c, hub, mut radio, _page) = setup(CONTROL, policy);
    let remote = Got::attach(&hub, Role::Remote);
    remote.send(&hub, t::CONTROL, 1, &[1]);
    remote.send(&hub, t::DIAG_GET, 2, &[0, 0]);
    radio.serve(&hub);
    assert_eq!(remote.last(t::ERROR).map(|f| f.payload), Some(vec![3, t::DIAG_GET, 2, 0]));
    assert_eq!(radio.count(t::DIAG_GET, None), 0);
}

#[test]
fn the_role_hook_refuses_before_the_radio_sees_it() {
    let policy: Policy = Box::new(|role, ty, _| (role == Role::Remote && ty == t::STATE_SET).then_some(3));
    let (_c, hub, mut radio, page) = setup(CONTROL, policy);
    let remote = Got::attach(&hub, Role::Remote);
    remote.send(&hub, t::CONTROL, 1, &[1]);
    remote.send(&hub, t::STATE_SET, 2, &[1, 1, 0, 0, 0]);
    radio.serve(&hub);
    assert_eq!(remote.last(t::ERROR).map(|f| f.payload), Some(vec![3, t::STATE_SET, 2, 0]));
    assert_eq!(radio.count(t::STATE_SET, None), 0);
    page.send(&hub, t::CONTROL, 3, &[1]);
    page.send(&hub, t::STATE_SET, 4, &[1, 1, 0, 0, 0]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::STATE_SET, None), 1);
}

fn line(r: &mut BufReader<TcpStream>) -> String {
    let mut s = String::new();
    r.read_line(&mut s).unwrap();
    s
}

/// rigctld's server on HubLink, the radio served by its own thread on the real clock.
#[test]
fn rigctld_through_the_hub_keys_with_repeats_and_unkeys() {
    let radio = Arc::new(Mutex::new(Radio::new(Arc::new(Instant::now), CONTROL)));
    let hub = Hub::new(lock(&radio).writer(), Arc::new(Instant::now), Box::new(allow_all));
    let page = Got::attach(&hub, Role::Local);
    let slot: Slot = Arc::new(Mutex::new(Some(hub.clone())));
    let link = Arc::new(HubLink::with_slot(slot.clone()));
    assert_eq!(link.call(Op::State), Err(LinkErr::Link)); // no session yet
    page.send(&hub, t::HELLO, 1, &[1, 6, 0, 4, 0]);
    let stop = Arc::new(AtomicBool::new(false));
    let (r, h, s) = (radio.clone(), hub.clone(), stop.clone());
    let server_thread = std::thread::spawn(move || {
        while !s.load(Ordering::Relaxed) {
            h.tick();
            lock(&r).serve(&h);
            std::thread::sleep(Duration::from_millis(5));
        }
    });
    let t0 = Instant::now();
    while !hub.session_open() && t0.elapsed() < Duration::from_secs(2) {
        std::thread::sleep(Duration::from_millis(5));
    }
    let mut srv = Server::start(0, link.clone()).unwrap();
    let mut c = TcpStream::connect(("127.0.0.1", srv.port())).unwrap();
    c.set_read_timeout(Some(Duration::from_secs(3))).unwrap();
    let mut r = BufReader::new(c.try_clone().unwrap());
    c.write_all(b"f\n").unwrap();
    assert_eq!(line(&mut r).trim(), "7074000");
    c.write_all(b"F 14074000\n").unwrap();
    assert_eq!(line(&mut r).trim(), "RPRT 0");
    assert_eq!(lock(&radio).rx_hz, 14_074_000);
    c.write_all(b"T 1\n").unwrap();
    assert_eq!(line(&mut r).trim(), "RPRT 0");
    std::thread::sleep(Duration::from_millis(1600));
    assert!(lock(&radio).keyed, "the radio's 1 s keep-alive lapsed: no repeats");
    assert!(lock(&radio).count(t::PTT, Some(1)) >= 5);
    c.write_all(b"T 0\n").unwrap();
    assert_eq!(line(&mut r).trim(), "RPRT 0");
    std::thread::sleep(Duration::from_millis(100));
    assert!(!lock(&radio).keyed);
    let ons = lock(&radio).count(t::PTT, Some(1));
    std::thread::sleep(Duration::from_millis(600));
    assert_eq!(lock(&radio).count(t::PTT, Some(1)), ons, "repeats went on after the unkey");
    drop(c);
    srv.stop();
    stop.store(true, Ordering::Relaxed);
    server_thread.join().unwrap();
}

/// A live radio (its own thread, the real clock), the page as a client, and rigctld's HubLink.
struct Live {
    radio: Arc<Mutex<Radio>>,
    hub: Arc<Hub>,
    page: Got,
    link: Arc<HubLink>,
    stop: Arc<AtomicBool>,
    th: Option<std::thread::JoinHandle<()>>,
}

impl Live {
    fn new() -> Live {
        let radio = Arc::new(Mutex::new(Radio::new(Arc::new(Instant::now), CONTROL)));
        let hub = Hub::new(lock(&radio).writer(), Arc::new(Instant::now), Box::new(allow_all));
        let page = Got::attach(&hub, Role::Local);
        let link = Arc::new(HubLink::with_slot(Arc::new(Mutex::new(Some(hub.clone())))));
        page.send(&hub, t::HELLO, 1, &[1, 6, 0, 4, 0]);
        let stop = Arc::new(AtomicBool::new(false));
        let (r, h, s) = (radio.clone(), hub.clone(), stop.clone());
        let th = std::thread::spawn(move || {
            while !s.load(Ordering::Relaxed) {
                h.tick();
                lock(&r).serve(&h);
                std::thread::sleep(Duration::from_millis(5));
            }
        });
        let t0 = Instant::now();
        while !hub.session_open() && t0.elapsed() < Duration::from_secs(2) {
            std::thread::sleep(Duration::from_millis(5));
        }
        assert!(hub.session_open());
        Live { radio, hub, page, link, stop, th: Some(th) }
    }
    /// The radio ends TX by itself (a trip, the TX timer) and stays latched.
    fn trip(&self) {
        let mut r = lock(&self.radio);
        r.keyed = false;
        r.latched = true;
        self.hub.from_radio(&frame(t::PTT_STATE, 0, &[0, 4, 0]));
    }
    fn ons(&self) -> usize { lock(&self.radio).count(t::PTT, Some(1)) }
    /// No PTT on reaches the radio from 300 ms on, for 600 ms: no repeat is left running.
    fn no_repeats(&self) -> bool {
        std::thread::sleep(Duration::from_millis(300));
        let n = self.ons();
        std::thread::sleep(Duration::from_millis(600));
        self.ons() == n
    }
}

impl Drop for Live {
    fn drop(&mut self) {
        self.stop.store(true, Ordering::Relaxed);
        if let Some(th) = self.th.take() {
            let _ = th.join();
        }
    }
}

#[test]
fn a_second_key_up_after_the_radio_ended_tx_leaves_one_repeat_and_t0_ends_it() {
    let l = Live::new();
    assert!(l.link.call(Op::Ptt { on: true }).is_ok());
    l.trip(); // the radio ended TX: on_air goes false while the first repeat thread is asleep
    lock(&l.radio).latched = false;
    assert!(l.link.call(Op::Ptt { on: true }).is_ok()); // a re-assert with no T 0 between
    assert!(lock(&l.radio).keyed);
    assert!(l.link.call(Op::Ptt { on: false }).is_ok());
    assert!(l.no_repeats(), "a PTT repeat went on after T 0");
    assert!(!lock(&l.radio).keyed);
}

#[test]
fn the_radios_ptt_state_off_stops_the_repeat() {
    let l = Live::new();
    assert!(l.link.call(Op::Ptt { on: true }).is_ok());
    l.trip();
    assert!(l.no_repeats(), "repeats went on after the radio's PTT_STATE off, holding its latch");
}

#[test]
fn the_page_unkeys_a_rigctld_key_up() {
    let l = Live::new();
    assert!(l.link.call(Op::Ptt { on: true }).is_ok());
    l.page.send(&l.hub, t::PTT, 9, &[0]); // the person at the computer unkeys from the page
    assert!(l.no_repeats(), "the repeat re-keyed after the page's PTT 0");
    assert!(!lock(&l.radio).keyed);
}

#[test]
fn losing_control_stops_the_repeat() {
    let l = Live::new();
    assert!(l.link.call(Op::Ptt { on: true }).is_ok());
    l.hub.from_radio(&frame(t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK])); // the radio's operator took it back
    assert!(l.no_repeats(), "repeats went on with the app's control gone");
}

#[test]
fn the_page_taking_control_back_stops_the_repeat() {
    let l = Live::new();
    assert!(l.link.call(Op::Ptt { on: true }).is_ok());
    l.page.send(&l.hub, t::CONTROL, 9, &[0]); // the page gives the radio's control back: every key-up ends
    assert!(l.no_repeats(), "repeats went on after the page gave control back");
}

#[test]
fn a_lost_hub_stops_the_repeat_thread() {
    let l = Live::new();
    assert!(l.link.call(Op::Ptt { on: true }).is_ok());
    l.hub.lost("unplugged".into());
    assert!(!l.hub.repeat_ptt(lock(&l.link.mine).as_ref().unwrap().id));
    assert!(l.no_repeats());
}

#[test]
fn an_idle_rigctld_link_queues_no_meters() {
    let l = Live::new();
    assert!(l.link.call(Op::State).is_ok());
    for _ in 0..500 {
        l.hub.from_radio(&frame(t::METERS, 0, &[0; 12]));
    }
    assert_eq!(lock(&l.link.mine).as_ref().unwrap().rx.try_iter().count(), 0);
}

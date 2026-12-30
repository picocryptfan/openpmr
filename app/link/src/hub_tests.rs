// hub.rs on a fake radio: the codec, hand-off between clients, PTT repeats end to end, PTT off on a lost client and
// on stopped repeats, the radio's take-back (ACCESS reason 6), the hub's PING past the radio's 5 s idle close, replies
// routed to their client, the role hook, and rigctld (rigctld.rs's server) through HubLink.
use super::*;
use crate::rigctld::Server;
use std::io::Write;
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
    /// A message type the radio refuses, and with which ERROR code.
    refuse: Option<(u8, u8)>,
    /// The JS8 run and the automatic reply bits it holds.
    js8: u8,
    auto: u8,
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
            refuse: None,
            js8: 0,
            auto: 0,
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
                ty if self.refuse.map(|r| r.0) == Some(ty) => Some((t::ERROR, vec![self.refuse.map_or(0, |r| r.1), ty, f.seq, 1])),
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
                t::TUNER_CTL if p.is_empty() => Some((t::ERROR, vec![2, f.ty, f.seq, 0])),   // no action in it
                t::TUNER_CTL if p[0] != 0 && self.latched => Some((t::ERROR, vec![9, f.ty, f.seq, 2])),
                t::TUNER_CTL => Some((t::TUNER_STATE, vec![if p[0] != 0 { 2 } else { 0 }, 3, 0, 0, 0, 0, if p[0] != 0 { 0 } else { 8 }])),
                // the sends: each answered with its state, run 1 (waiting for its slot, or armed) after a start
                t::FT8_SEND => Some((t::FT8_TX, vec![(p[0] != 0) as u8, p[0], 0, 0, 0xE8, 3, 0, 0])),
                t::JS8_SEND => {
                    if p[0] == 4 {
                        self.auto = p[1];
                    } else {
                        self.js8 = (p[0] != 0) as u8;
                    }
                    Some((t::JS8_TX, vec![self.js8, 0, 0, 0, self.auto << 1, 0xE8, 3, 0, 0]))
                }
                t::WSPR_CTL => Some((t::WSPR_STATE, [vec![(p[0] != 0) as u8], vec![0; 24]].concat())),
                t::SWEEP => Some((t::SWEEP, [vec![3, if p[0] == 1 { 1 } else { 2 }], vec![0; 16]].concat())),
                t::SSTV_SEND => Some((t::SSTV_TX, vec![if p[0] != 0 { 1 } else { 4 }, p[1], 0, 0, 0, 0, 0, 0])),
                t::TEXT_SEND => Some((0x52, vec![p[0], 20, (p.len() - 2) as u8, 0, 200, 0])),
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
                t::SUBSCRIBE => Some((t::SUBSCRIBED, vec![p[0], if p[1] != 0 { 50 } else { 0 }, 0, 0])),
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
fn a_tune_ends_with_its_client_and_anyone_may_stop_it() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    // With no lend: a start is refused in the hub, a stop (and a scan's) goes through.
    a.send(&hub, t::TUNER_CTL, 1, &[1]);
    a.send(&hub, t::TUNER_CTL, 2, &[0]);
    a.send(&hub, t::SCAN_CTL, 3, &[0, 0, 0]);
    a.send(&hub, t::SCAN_CTL, 4, &[1, 0, 0]);
    radio.serve(&hub);
    assert_eq!((radio.count(t::TUNER_CTL, Some(1)), radio.count(t::TUNER_CTL, Some(0))), (0, 1));
    assert_eq!((radio.count(t::SCAN_CTL, Some(1)), radio.count(t::SCAN_CTL, Some(0))), (0, 1));
    // The holder's tune: the asker's answer has its own sequence, and the page hears it too.
    a.send(&hub, t::CONTROL, 5, &[1]);
    a.send(&hub, t::TUNER_CTL, 6, &[1]);
    radio.serve(&hub);
    let own = a.last(t::TUNER_STATE).expect("an answer");
    assert_eq!((own.seq, own.payload[0]), (6, 2));
    assert_eq!(page.last(t::TUNER_STATE).map(|f| f.payload[0]), Some(2));
    // Gone: its tune is stopped, once.
    hub.detach(a.id);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 2);
    assert_eq!(page.last(t::TUNER_STATE).map(|f| f.payload[0]), Some(0));
    // A lend given back stops it too; a client that started none stops none.
    let b = Got::attach(&hub, Role::Remote);
    b.send(&hub, t::CONTROL, 1, &[1]);
    b.send(&hub, t::TUNER_CTL, 2, &[1]);
    radio.serve(&hub);
    let c = Got::attach(&hub, Role::Remote);
    hub.detach(c.id);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 2);
    b.send(&hub, t::CONTROL, 3, &[0]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 3);
}

#[test]
fn a_tune_ends_when_the_page_takes_the_lend_or_gives_control_back() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    a.send(&hub, t::TUNER_CTL, 2, &[1]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 0);
    // The page takes the lend back: the guest's tune is stopped, once.
    page.send(&hub, t::CONTROL, 3, &[1]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 1);
    hub.detach(a.id);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 1);
    // The page's own tune, and its control given back.
    page.send(&hub, t::TUNER_CTL, 4, &[1]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 1);
    page.send(&hub, t::CONTROL, 5, &[0]);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 2);
}

#[test]
fn only_the_starters_own_refusal_forgets_whose_tune_it_is() {
    let (_c, hub, mut radio, _page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    a.send(&hub, t::TUNER_CTL, 2, &[1]);
    // Another client, with no lend: a TUNER_CTL with no action passes as a stop, and the radio answers it with an ERROR.
    let b = Got::attach(&hub, Role::Remote);
    b.send(&hub, t::TUNER_CTL, 3, &[]);
    radio.serve(&hub);
    assert_eq!(b.last(t::ERROR).map(|f| (f.seq, f.payload[1])), Some((3, t::TUNER_CTL)));
    assert_eq!(a.count(t::ERROR), 0);
    hub.detach(a.id);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 1);
    // A start the radio refuses is nobody's tune: its client's going sends no stop.
    radio.latched = true;
    b.send(&hub, t::CONTROL, 4, &[1]);
    b.send(&hub, t::TUNER_CTL, 5, &[1]);
    radio.serve(&hub);
    assert_eq!(b.last(t::ERROR).map(|f| (f.seq, f.payload[0])), Some((5, 9)));
    hub.detach(b.id);
    radio.serve(&hub);
    assert_eq!(radio.count(t::TUNER_CTL, Some(0)), 1);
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

/// The radio numbers its streams on its own count, which comes round 256 every 1.2 s with the I/Q: a frame whose number is
/// a waiting request's goes to every client as it came, never to that request's client alone.
#[test]
fn a_stream_frame_with_a_requests_number_reaches_everyone() {
    let (_c, hub, radio, page) = setup(CONTROL, Box::new(allow_all));
    let other = Got::attach(&hub, Role::Local);
    other.send(&hub, t::STATE_GET, 77, &[]);
    let seq = Decoder::default().feed(&lock(&radio.q), Instant::now()).iter().rev().find(|f| f.ty == t::STATE_GET).unwrap().seq;
    for ty in [t::IQ, t::SPECTRUM] {
        hub.from_radio(&frame(ty, seq, &[1, 2, 3, 4]));
        assert_eq!((page.last(ty).map(|f| f.seq), other.last(ty).map(|f| f.seq)), (Some(seq), Some(seq)));
    }
}

/// The radio's ERROR names the request by its sequence number inside too (about_seq): each client reads its own there,
/// or the refusal shows as "did not answer".
#[test]
fn a_refusal_names_the_clients_own_request() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let other = Got::attach(&hub, Role::Local);
    radio.refuse = Some((t::SET_VALUE, 3));
    other.send(&hub, t::STATE_GET, 9, &[]);
    page.send(&hub, t::SET_VALUE, 200, &[0x36, 0x42, 1, 0, 0, 0]);
    other.send(&hub, t::SET_VALUE, 77, &[0x36, 0x42, 1, 0, 0, 0]);
    radio.serve(&hub);
    let e = |g: &Got| g.last(t::ERROR).map(|f| (f.seq, f.payload));
    assert_eq!(e(&page), Some((200, vec![3, t::SET_VALUE, 200, 1])));
    assert_eq!(e(&other), Some((77, vec![3, t::SET_VALUE, 77, 1])));
    assert_eq!((page.count(t::ERROR), other.count(t::ERROR)), (1, 1));
}

#[test]
fn rigctld_hears_the_radios_refusal_not_a_silence() {
    let l = Live::new();
    assert!(l.link.call(Op::State).is_ok());
    lock(&l.radio).refuse = Some((t::SET_VALUE, 3));
    let r = l.link.call(Op::SetSetting { item: 0x4236, value: 1 });
    assert!(matches!(r, Err(LinkErr::Radio { code: 3 })), "not the radio's own code");
}

const HEAR: &[u8] = &[STREAM_AUDIO, 1, 0, 0];
const HUSH: &[u8] = &[STREAM_AUDIO, 0, 0, 0];
/// One of the radio's sound frames, on each sequence number.
fn sound(hub: &Hub) {
    for seq in 0..=255u8 {
        hub.from_radio(&frame(t::AUDIO, seq, &[seq, 0, 2, 1, 2]));
    }
}
/// The rates of the SUBSCRIBEs the radio saw.
fn asked(radio: &Radio) -> Vec<u8> {
    radio.seen.iter().filter(|(_, f)| f.ty == t::SUBSCRIBE).map(|(_, f)| f.payload[1]).collect()
}
fn told(g: &Got) -> Option<(u8, u8)> { g.last(t::SUBSCRIBED).map(|f| (f.seq, f.payload[1])) }
fn error(g: &Got) -> Option<Vec<u8>> { g.last(t::ERROR).map(|f| f.payload) }

/// app-rx-audio: the sound's frames carry the radio's own sequence numbers, 50 a second; one that equals another
/// client's open request must still reach the page, and only a client that asked hears.
#[test]
fn the_receive_audio_reaches_who_asked_whatever_its_sequence() {
    let (_c, hub, mut radio, page) = setup(LISTEN, Box::new(allow_all));   // listen-only is enough to hear
    let (other, guest) = (Got::attach(&hub, Role::Local), Got::attach(&hub, Role::Remote));
    page.send(&hub, t::SUBSCRIBE, 4, HEAR);
    other.send(&hub, t::STATE_GET, 5, &[]);
    radio.serve(&hub);
    assert_eq!(told(&page), Some((4, 50)));
    sound(&hub);
    assert_eq!(page.count(t::AUDIO), 256);
    assert_eq!(page.last(t::AUDIO).map(|f| f.seq), Some(255));
    assert_eq!((other.count(t::AUDIO), guest.count(t::AUDIO)), (0, 0));
    assert_eq!((other.count(t::SUBSCRIBED), guest.count(t::SUBSCRIBED)), (0, 0));
}

#[test]
fn a_guest_joins_the_sound_but_starts_it_only_with_the_lend_and_never_stops_the_pages() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let guest = Got::attach(&hub, Role::Remote);
    guest.send(&hub, t::SUBSCRIBE, 1, HEAR);
    radio.serve(&hub);
    assert_eq!(error(&guest), Some(vec![ERR_LISTEN_ONLY, t::SUBSCRIBE, 1, 0]));
    assert_eq!(asked(&radio), Vec::<u8>::new());
    page.send(&hub, t::SUBSCRIBE, 2, HEAR);
    radio.serve(&hub);
    guest.send(&hub, t::SUBSCRIBE, 3, HUSH);   // it never listened
    assert_eq!(told(&guest), Some((3, 0)));
    guest.send(&hub, t::SUBSCRIBE, 4, HEAR);   // the radio sends it already: the hub answers, the radio's ring is left alone
    assert_eq!(told(&guest), Some((4, 50)));
    sound(&hub);
    assert_eq!((page.count(t::AUDIO), guest.count(t::AUDIO)), (256, 256));
    guest.send(&hub, t::SUBSCRIBE, 5, HUSH);
    assert_eq!(told(&guest), Some((5, 0)));
    radio.serve(&hub);
    sound(&hub);
    assert_eq!((page.count(t::AUDIO), guest.count(t::AUDIO)), (512, 256));
    assert_eq!((asked(&radio), page.count(t::SUBSCRIBED)), (vec![1], 1));
    // with the lend it may start it, and it goes on hearing when the page takes the lend back
    page.send(&hub, t::SUBSCRIBE, 6, HUSH);
    guest.send(&hub, t::CONTROL, 6, &[1]);
    guest.send(&hub, t::SUBSCRIBE, 7, HEAR);
    radio.serve(&hub);
    assert_eq!((told(&page), told(&guest)), (Some((6, 0)), Some((7, 50))));
    page.send(&hub, t::CONTROL, 8, &[1]);
    radio.serve(&hub);
    sound(&hub);
    assert_eq!((asked(&radio), page.count(t::AUDIO), guest.count(t::AUDIO)), (vec![1, 0, 1], 512, 512));
}

#[test]
fn the_page_starts_the_sound_while_a_guest_holds_the_lend_and_the_guest_keeps_it() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let (guest, other) = (Got::attach(&hub, Role::Remote), Got::attach(&hub, Role::Remote));
    guest.send(&hub, t::CONTROL, 1, &[1]);
    radio.serve(&hub);
    assert_eq!(hub.holder(), Some(Holder::Remote(guest.id)));
    other.send(&hub, t::SUBSCRIBE, 2, HEAR);   // a guest without the lend still can't start it
    assert_eq!(error(&other), Some(vec![ERR_LISTEN_ONLY, t::SUBSCRIBE, 2, 0]));
    page.send(&hub, t::SUBSCRIBE, 3, HEAR);
    radio.serve(&hub);
    assert_eq!((told(&page), error(&page), asked(&radio)), (Some((3, 50)), None, vec![1]));
    assert_eq!(hub.holder(), Some(Holder::Remote(guest.id)));   // listening takes nothing from the guest
    other.send(&hub, t::SUBSCRIBE, 4, HEAR);
    sound(&hub);
    assert_eq!((page.count(t::AUDIO), other.count(t::AUDIO), guest.count(t::AUDIO)), (256, 256, 0));
}

#[test]
fn the_last_listeners_going_turns_the_sound_off() {
    for way in 0..4 {
        let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
        let guest = Got::attach(&hub, Role::Remote);
        page.send(&hub, t::SUBSCRIBE, 1, HEAR);
        radio.serve(&hub);
        guest.send(&hub, t::SUBSCRIBE, 1, HEAR);
        hub.detach(page.id);
        radio.serve(&hub);
        assert_eq!(asked(&radio), vec![1], "way {}: the guest still listens", way);
        let watcher = Got::attach(&hub, Role::Local);
        match way {
            0 => hub.detach(guest.id),
            1 => guest.send(&hub, t::BYE, 2, &[]),
            2 => guest.send(&hub, t::HELLO, 2, &[1, 6, 0, 4, 0]),   // a new session of its own: it has to ask again
            _ => {
                guest.alive.store(false, Ordering::Relaxed);
                hub.from_radio(&frame(t::AUDIO, 0, &[0, 0, 2, 1, 2]));
            }
        }
        radio.serve(&hub);
        assert_eq!(asked(&radio), vec![1, 0], "way {}", way);
        let n = guest.count(t::AUDIO);
        sound(&hub);
        assert_eq!((guest.count(t::AUDIO), watcher.count(t::AUDIO), watcher.count(t::SUBSCRIBED)), (n, 0, 0), "way {}", way);
        watcher.send(&hub, t::SUBSCRIBE, 3, HEAR);   // and the next start is a start
        radio.serve(&hub);
        assert_eq!((asked(&radio), told(&watcher)), (vec![1, 0, 1], Some((3, 50))), "way {}", way);
    }
}

#[test]
fn a_backups_pause_reaches_every_listener_and_nobody_joins_during_it() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let (a, b) = (Got::attach(&hub, Role::Remote), Got::attach(&hub, Role::Remote));
    page.send(&hub, t::SUBSCRIBE, 1, HEAR);
    radio.serve(&hub);
    a.send(&hub, t::SUBSCRIBE, 1, HEAR);
    b.send(&hub, t::STATE_GET, 2, &[]);
    page.send(&hub, t::STATE_GET, 2, &[]);
    for seq in 0..=255u8 {   // whatever its number: open requests', answered ones' too
        hub.from_radio(&frame(t::SUBSCRIBED, seq, &[STREAM_AUDIO, 0, 0, 0]));
    }
    assert_eq!((page.count(t::SUBSCRIBED), a.count(t::SUBSCRIBED), b.count(t::SUBSCRIBED)), (257, 257, 0));
    b.send(&hub, t::SUBSCRIBE, 3, HEAR);
    assert_eq!(error(&b), Some(vec![ERR_BUSY, t::SUBSCRIBE, 3, 0]));
    hub.from_radio(&frame(t::SUBSCRIBED, 9, &[STREAM_AUDIO, 50, 0, 0]));
    assert_eq!((told(&page), told(&a)), (Some((9, 50)), Some((9, 50))));
    b.send(&hub, t::SUBSCRIBE, 4, HEAR);
    assert_eq!(told(&b), Some((4, 50)));
    radio.serve(&hub);
    assert_eq!(asked(&radio), vec![1]);
}

#[test]
fn a_start_the_radio_refuses_or_never_answers_leaves_no_listener() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    radio.refuse = Some((t::SUBSCRIBE, ERR_BUSY));
    page.send(&hub, t::SUBSCRIBE, 1, HEAR);
    radio.serve(&hub);
    assert_eq!(error(&page), Some(vec![ERR_BUSY, t::SUBSCRIBE, 1, 1]));
    sound(&hub);
    assert_eq!(page.count(t::AUDIO), 0);
    // no answer: the page's stop goes to the radio, which may have taken the start
    page.send(&hub, t::SUBSCRIBE, 2, HEAR);
    page.send(&hub, t::SUBSCRIBE, 3, HUSH);
    assert_eq!(page.count(t::SUBSCRIBED), 0);
    radio.refuse = None;
    radio.serve(&hub);
    assert_eq!((asked(&radio), told(&page)), (vec![1, 1, 0], Some((3, 0))));
    sound(&hub);
    assert_eq!(page.count(t::AUDIO), 0);
    // two starts at once, the first asker stops, the second is refused: the radio had taken the first
    let other = Got::attach(&hub, Role::Local);
    page.send(&hub, t::SUBSCRIBE, 4, HEAR);
    other.send(&hub, t::SUBSCRIBE, 4, HEAR);
    page.send(&hub, t::SUBSCRIBE, 5, HUSH);
    let starts: Vec<u8> = Decoder::default().feed(&lock(&radio.q), Instant::now()).iter().map(|f| f.seq).collect();
    assert_eq!(starts.len(), 2);
    lock(&radio.q).clear();
    hub.from_radio(&frame(t::SUBSCRIBED, starts[0], &[STREAM_AUDIO, 50, 0, 0]));
    hub.from_radio(&frame(t::ERROR, starts[1], &[ERR_BUSY, t::SUBSCRIBE, starts[1], 0]));
    radio.serve(&hub);
    assert_eq!((error(&other), asked(&radio)), (Some(vec![ERR_BUSY, t::SUBSCRIBE, 4, 0]), vec![1, 1, 0, 0]));
}

#[test]
fn a_new_session_on_the_radio_starts_with_the_sound_off() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let guest = Got::attach(&hub, Role::Remote);
    page.send(&hub, t::SUBSCRIBE, 1, HEAR);
    radio.serve(&hub);
    guest.send(&hub, t::SUBSCRIBE, 1, HEAR);
    page.send(&hub, t::HELLO, 2, &[1, 6, 0, 4, 0]);   // the radio turns every stream off: everyone asks again
    page.send(&hub, t::SUBSCRIBE, 3, HEAR);
    radio.serve(&hub);
    assert_eq!((asked(&radio), told(&page)), (vec![1, 1], Some((3, 50))));
    sound(&hub);
    assert_eq!((page.count(t::AUDIO), guest.count(t::AUDIO)), (256, 0));
}

#[test]
fn the_policy_says_who_may_listen_at_all() {
    let policy: Policy = Box::new(|role, ty, p| (role == Role::Remote && ty == t::SUBSCRIBE && p.first() == Some(&STREAM_AUDIO)).then_some(3));
    let (_c, hub, mut radio, page) = setup(CONTROL, policy);
    let guest = Got::attach(&hub, Role::Remote);
    page.send(&hub, t::SUBSCRIBE, 1, HEAR);
    radio.serve(&hub);
    guest.send(&hub, t::SUBSCRIBE, 2, HEAR);
    assert_eq!(error(&guest), Some(vec![3, t::SUBSCRIBE, 2, 0]));
    sound(&hub);
    assert_eq!((page.count(t::AUDIO), guest.count(t::AUDIO)), (256, 0));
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

/// Every send a client can start: FT8, a JS8 message, JS8's automatic replies, SSTV, WSPR beacons, CW and RTTY text.
const SENDS: &[(u8, &[u8])] = &[
    (t::FT8_SEND, &[1, 0, 0xE8, 3]),
    (t::JS8_SEND, &[1, 0xE8, 3, b'H', b'I']),
    (t::JS8_SEND, &[4, 0x7F, 0]),
    (t::SSTV_SEND, &[1, 8]),
    (t::WSPR_CTL, &[1, 10, 2, 10, 0, 0, 0]),
    (t::SWEEP, &[1]),
    (t::TEXT_SEND, &[1, 1, b'C', b'Q']),
    (t::TEXT_SEND, &[2, 1, b'C', b'Q']),
];
/// Their ends, sorted.
fn ends() -> Vec<(u8, Vec<u8>)> {
    let mut v: Vec<(u8, Vec<u8>)> = vec![
        (t::FT8_SEND, vec![0, 0, 0, 0]),
        (t::JS8_SEND, vec![0, 0, 0]),
        (t::JS8_SEND, vec![4, 0, 0]),
        (t::SSTV_SEND, vec![0, 0]),
        (t::WSPR_CTL, vec![0; 7]),
        (t::SWEEP, vec![0]),
        (t::TEXT_SEND, vec![1, 2]),
        (t::TEXT_SEND, vec![2, 2]),
    ];
    v.sort();
    v
}
/// The ends of sends the radio saw since the last call, sorted.
fn ended(radio: &mut Radio) -> Vec<(u8, Vec<u8>)> {
    let mut v: Vec<(u8, Vec<u8>)> = radio.seen.drain(..).map(|(_, f)| (f.ty, f.payload)).filter(|(ty, p)| ends().contains(&(*ty, p.clone()))).collect();
    v.sort();
    v
}
fn start(g: &Got, hub: &Hub, radio: &mut Radio) {
    g.send(hub, t::CONTROL, 1, &[1]);
    for (i, (ty, p)) in SENDS.iter().enumerate() {
        g.send(hub, *ty, 10 + i as u8, p);
    }
    radio.serve(hub);
    assert_eq!((ended(radio), g.count(t::ERROR)), (vec![], 0));
}

#[test]
fn a_guests_sends_end_with_its_lend_whichever_way_it_goes() {
    for way in 0..5 {
        let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
        let a = Got::attach(&hub, Role::Remote);
        start(&a, &hub, &mut radio);
        match way {
            0 => hub.detach(a.id),
            1 => page.send(&hub, t::CONTROL, 3, &[1]),
            2 => a.send(&hub, t::CONTROL, 3, &[0]),
            3 => page.send(&hub, t::CONTROL, 3, &[0]),
            _ => hub.close(),
        }
        radio.serve(&hub);
        assert_eq!(ended(&mut radio), ends(), "way {way}");
        // Once: its going after that stops nothing more.
        hub.detach(a.id);
        radio.serve(&hub);
        assert_eq!(ended(&mut radio), vec![], "way {way}, again");
    }
    // The page's own go with its control too, before the radio hears it is given back; closing the app's link ends them by its BYE.
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    start(&page, &hub, &mut radio);
    page.send(&hub, t::CONTROL, 3, &[0]);
    radio.serve(&hub);
    assert_eq!(radio.seen.last().map(|(_, f)| f.ty), Some(t::CONTROL));
    assert_eq!(ended(&mut radio), ends());
}

#[test]
fn only_what_a_guest_started_and_still_runs_is_stopped() {
    let ft8 = |seq: u8, run: u8| frame(t::FT8_TX, seq, &[run, 1, 0, 0, 0xE8, 3, 0, 0]);
    let stop = vec![(t::FT8_SEND, vec![0u8, 0, 0, 0])];
    let go = |then: &dyn Fn(&Got, &Got, &Hub, &mut Radio)| {
        let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
        let a = Got::attach(&hub, Role::Remote);
        then(&a, &page, &hub, &mut radio);
        radio.serve(&hub);
        radio.seen.clear();
        hub.detach(a.id);
        radio.serve(&hub);
        ended(&mut radio)
    };
    let lend = |a: &Got, hub: &Hub| a.send(hub, t::CONTROL, 1, &[1]);
    let cq = |a: &Got, hub: &Hub, seq: u8| a.send(hub, t::FT8_SEND, seq, &[1, 0, 0xE8, 3]);
    // Its run ended by itself: whatever runs now is the radio's own.
    assert_eq!(go(&|a, _, hub, radio| { lend(a, hub); cq(a, hub, 2); radio.serve(hub); hub.from_radio(&ft8(200, 0)); }), vec![]);
    // The end of the run before, on its way while the start goes out, is not this run's.
    assert_eq!(go(&|a, _, hub, _| { lend(a, hub); cq(a, hub, 2); hub.from_radio(&ft8(200, 0)); }), stop);
    assert_eq!(go(&|a, _, hub, radio| { lend(a, hub); cq(a, hub, 2); radio.serve(hub); cq(a, hub, 3); hub.from_radio(&ft8(200, 0)); }), stop);
    // An answer lost on the way: the run may be on.
    assert_eq!(go(&|a, _, hub, radio| { lend(a, hub); cq(a, hub, 2); lock(&radio.q).clear(); }), stop);
    // Refused: nothing of its own runs; a second start refused leaves the first running.
    assert_eq!(go(&|a, _, hub, radio| { lend(a, hub); radio.refuse = Some((t::FT8_SEND, 9)); cq(a, hub, 2); radio.serve(hub); radio.refuse = None; }), vec![]);
    assert_eq!(go(&|a, _, hub, radio| { lend(a, hub); cq(a, hub, 2); radio.serve(hub); radio.refuse = Some((t::FT8_SEND, 3)); cq(a, hub, 3); radio.serve(hub); radio.refuse = None; }), stop);
    // The page's sends run on when a guest that started none goes, and when its own start was refused.
    assert_eq!(go(&|a, page, hub, radio| { for (ty, p) in SENDS { page.send(hub, *ty, 9, p); } radio.serve(hub); lend(a, hub); }), vec![]);
    // Automatic replies the guest turned off again stay off, with nothing more to send.
    assert_eq!(go(&|a, _, hub, radio| { lend(a, hub); a.send(hub, t::JS8_SEND, 2, &[4, 1, 0]); radio.serve(hub); a.send(hub, t::JS8_SEND, 3, &[4, 0, 0]); }), vec![]);
}

/// The radio ends the runs itself when its operator takes control back, but keeps the automatic reply bits until it
/// restarts: they would answer again under the next client's control.
#[test]
fn a_guests_automatic_replies_go_off_when_control_comes_back_to_somebody_else() {
    let off = vec![(t::JS8_SEND, vec![4u8, 0, 0])];
    for gone in [false, true] {
        let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
        let a = Got::attach(&hub, Role::Remote);
        start(&a, &hub, &mut radio);
        hub.from_radio(&frame(t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK]));
        if gone {
            hub.detach(a.id);
        }
        radio.serve(&hub);
        assert_eq!(ended(&mut radio), vec![], "nothing the radio would refuse for want of control");
        page.send(&hub, t::CONTROL, 3, &[1]);
        radio.serve(&hub);   // its answer, ACCESS, is what lets the hub send
        radio.serve(&hub);
        assert_eq!(ended(&mut radio), off, "gone {gone}");
    }
    // The page's own are its own: control taken back and granted again leaves them as they were.
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    start(&page, &hub, &mut radio);
    hub.from_radio(&frame(t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK]));
    page.send(&hub, t::CONTROL, 3, &[1]);
    radio.serve(&hub);
    radio.serve(&hub);
    assert_eq!(ended(&mut radio), vec![]);
}

#[test]
fn any_client_stops_a_guests_sends_with_no_lend() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(|role, _, _| (role == Role::Remote).then_some(3)));
    let other = Got::attach(&hub, Role::Remote);
    let stops: &[(u8, &[u8])] = &[
        (t::PTT, &[0]), (t::TUNER_CTL, &[0]), (t::SCAN_CTL, &[0, 0, 0]), (t::SAT_CTL, &[0; 23]), (t::FT8_SEND, &[0, 0, 0, 0]),
        (t::JS8_SEND, &[0, 0, 0]), (t::SSTV_SEND, &[0, 0]), (t::WSPR_CTL, &[0; 7]), (t::SWEEP, &[0]), (t::SWEEP, &[2]), (t::TEXT_SEND, &[1, 2]), (t::TEXT_SEND, &[4, 2]), (t::TEXT_SEND, &[5, 2]),
    ];
    lock(&hub.inner).holder = Some(Holder::Remote(99));   // some other guest has the lend
    for c in [&page, &other] {
        radio.seen.clear();
        for (ty, p) in stops {
            c.send(&hub, *ty, 7, p);
        }
        radio.serve(&hub);
        let seen: Vec<(u8, &[u8])> = radio.seen.iter().map(|(_, f)| (f.ty, &f.payload[..])).collect();
        assert_eq!((seen, c.count(t::ERROR)), (stops.to_vec(), 0));
    }
    // One bit off a stop, and it needs the lend: a text with it, another flag, a target the radio has not, the replies.
    let near: &[(u8, &[u8])] = &[(t::TEXT_SEND, &[1, 2, b'E']), (t::TEXT_SEND, &[1, 3]), (t::TEXT_SEND, &[0, 2]), (t::TEXT_SEND, &[6, 2]), (t::TEXT_SEND, &[1]), (t::JS8_SEND, &[4, 0, 0])];
    radio.seen.clear();
    for (i, (ty, p)) in near.iter().enumerate() {
        page.send(&hub, *ty, i as u8, p);
        assert_eq!(error(&page), Some(vec![ERR_LISTEN_ONLY, *ty, i as u8, 0]));
    }
    radio.serve(&hub);
    assert!(radio.seen.is_empty());
}

/// A page hands a CW text to the radio word by word, and the radio says nothing of a stop that comes between two words: so
/// each stop is told to the computer's other clients, and one that the hub sends by itself to the starter too.
#[test]
fn a_stop_is_told_to_the_other_clients_here() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let (dash, guest) = (Got::attach(&hub, Role::Local), Got::attach(&hub, Role::Remote));
    let told = |g: &Got, ty: u8| lock(&g.frames).iter().filter(|f| f.ty == ty).map(|f| f.payload.clone()).collect::<Vec<_>>();
    let l: &[(u8, &[u8])] = &[(t::FT8_SEND, &[0, 0, 0, 0]), (t::JS8_SEND, &[0, 0, 0]), (t::SSTV_SEND, &[0, 0]), (t::WSPR_CTL, &[0; 7]), (t::TEXT_SEND, &[1, 2])];
    for (ty, p) in l {
        lock(&page.frames).clear();
        dash.send(&hub, *ty, 9, p);
        assert_eq!((told(&page, *ty), told(&dash, *ty).len(), told(&guest, *ty).len()), (vec![p.to_vec()], 0, 0), "{ty:#x}: the page alone, not who sent it");
    }
    // a start, a text and a key-up's end are nobody else's
    lock(&page.frames).clear();
    dash.send(&hub, t::TEXT_SEND, 10, &[1, 1, b'E']);
    dash.send(&hub, t::PTT, 11, &[0]);
    assert_eq!((told(&page, t::TEXT_SEND).len(), told(&page, t::PTT).len()), (0, 0));
    // the page's own text, ended by the hub for it (its session ends, as when Dashboard has fallen silent): it hears of it
    radio.serve(&hub);
    page.send(&hub, t::TEXT_SEND, 12, &[1, 1, b'C', b'Q']);
    radio.serve(&hub);
    lock(&page.frames).clear();
    page.send(&hub, t::BYE, 13, &[]);
    assert_eq!(told(&page, t::TEXT_SEND), vec![vec![1, 2]]);
}

/// A program that sent RTTY an hour ago goes while the page sends CW: the page isn't told of a stop.
#[test]
fn a_client_that_goes_ends_nobody_elses_text() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let other = Got::attach(&hub, Role::Local);
    other.send(&hub, t::TEXT_SEND, 9, &[2, 1, b'R']);
    radio.serve(&hub);
    page.send(&hub, t::TEXT_SEND, 10, &[1, 1, b'C', b'Q']);
    radio.serve(&hub);
    lock(&page.frames).clear();
    other.send(&hub, t::BYE, 11, &[]);
    assert_eq!(lock(&page.frames).iter().filter(|f| f.ty == t::TEXT_SEND).count(), 0);
}

/// Two programs start a send of the same kind before the radio has answered the first: the second's is stopped as it goes.
#[test]
fn a_second_start_on_its_way_is_not_forgotten() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let other = Got::attach(&hub, Role::Local);
    page.send(&hub, t::TEXT_SEND, 9, &[3, 1, b'A']);
    other.send(&hub, t::TEXT_SEND, 10, &[3, 1, b'B']);
    radio.serve(&hub);
    let seen = radio.seen.len();
    other.send(&hub, t::BYE, 11, &[]);
    radio.serve(&hub);
    assert!(radio.seen[seen..].iter().any(|(_, f)| f.ty == t::TEXT_SEND && f.payload == [3, 2]), "the second's text is stopped");
}

/// The hub's list of what needs no lend against the radio's own (`oproto_needs_control`, read from its source): the
/// same stops on both sides, and no message the hub lets through as a read that the radio wants control for.
#[test]
fn the_stops_are_the_radios_own_list() {
    let (c, h) = (include_str!("../../../firmware/oproto/oproto.c"), include_str!("../../../firmware/oproto/oproto.h"));
    // A name's number in oproto.h: `NAME = 0x51` in an enum, or `#define NAME 0u`.
    let number = |name: &str| -> u8 {
        let at = h.match_indices(name).map(|(i, _)| i).find(|&i| {
            let (b, a) = (h[..i].chars().last().unwrap_or(' '), h[i + name.len()..].chars().next().unwrap_or(' '));
            !(b.is_alphanumeric() || b == '_' || a.is_alphanumeric() || a == '_') && {
                let r = h[i + name.len()..].trim_start();
                r.starts_with('=') || h[..i].ends_with("#define ")
            }
        });
        let v = h[at.unwrap_or_else(|| panic!("no {name} in oproto.h")) + name.len()..].trim_start().trim_start_matches('=').trim_start();
        let v: String = v.chars().take_while(|c| c.is_ascii_alphanumeric()).collect();
        let v = v.trim_end_matches('u');
        v.strip_prefix("0x").map_or_else(|| v.parse(), |x| u8::from_str_radix(x, 16)).unwrap_or_else(|_| panic!("{name}: {v}"))
    };
    let body = c.split("\nbool oproto_needs_control(").nth(1).and_then(|s| s.split("\n}\n").next()).expect("oproto_needs_control");
    let (mut always, mut stops, mut cases) = (Vec::new(), Vec::new(), Vec::new());
    for line in body.lines() {
        let code = line.split("/*").next().unwrap_or("");
        cases.extend(code.split("case ").skip(1).map(|s| s.split(':').next().unwrap_or("").trim().to_string()));
        let Some(ret) = code.split("return ").nth(1).map(|r| r.trim().trim_end_matches(';')) else { continue };
        let these = std::mem::take(&mut cases);
        match ret {
            "true" => always.extend(these.iter().map(|n| number(n))),
            "false" => assert!(these.is_empty(), "a case that needs nothing: {these:?}"),
            _ if these == ["OP_TEXT_SEND"] => {   // its own rule, in full: a change there is a change here
                assert_eq!(ret, "!(m->u.text.flags == OPROTO_TS_CLEAR && m->u.text.len == 0 && m->u.text.source >= 1 && m->u.text.source <= 5)");
                assert_eq!(number("OPROTO_TS_CLEAR"), 2);
                stops.push(t::TEXT_SEND);
            }
            _ if these == ["OP_SWEEP"] => {   // only its start: the ask passes too
                assert_eq!(ret, "m->u.sweep.op == OPROTO_SWEEP_START");
                assert_eq!((number("OPROTO_SWEEP_STOP"), number("OPROTO_SWEEP_START"), number("OPROTO_SWEEP_ASK"), number("OPROTO_SWEEP_STATE")), (0, SWEEP_START, SWEEP_ASK, SWEEP_STATE));
                stops.push(t::SWEEP);
            }
            _ => {
                let (what, stop) = ret.split_once(" != ").unwrap_or_else(|| panic!("a rule this test can't read: {ret}"));
                assert!((what.ends_with(".action") || what.ends_with("ptt.on")) && these.len() == 1, "{ret}");
                assert_eq!(if stop == "0" { 0 } else { number(stop) }, 0, "{ret}");
                stops.push(number(&these[0]));
            }
        }
    }
    assert!(always.len() > 20 && stops.len() >= 8, "{} and {}", always.len(), stops.len());
    for ty in 0..=255u8 {
        let clear: &[u8] = if ty == t::TEXT_SEND { &[1, 2] } else { &[0, 0, 0] };
        assert_eq!(is_stop(ty, clear), stops.contains(&ty), "type {ty:#04x}: a stop here, or on the radio, and not on the other");
        assert!(!is_stop(ty, &[1, 0, 0]), "type {ty:#04x}: a start");
        assert!(!(READS.contains(&ty) && (always.contains(&ty) || stops.contains(&ty))), "type {ty:#04x}: a read here, control on the radio");
    }
}

#[test]
fn a_guests_bye_ends_all_it_did_and_it_may_start_again() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    start(&a, &hub, &mut radio);
    a.send(&hub, t::TUNER_CTL, 30, &[1]);
    a.send(&hub, t::PTT, 31, &[1]);
    a.send(&hub, t::SUBSCRIBE, 32, HEAR);
    radio.serve(&hub);
    assert!(radio.keyed);
    a.send(&hub, t::BYE, 33, &[]);
    radio.serve(&hub);
    assert!(!radio.keyed && !radio.closed);
    assert_eq!((radio.count(t::TUNER_CTL, Some(0)), radio.count(t::PTT, Some(0)), asked(&radio)), (1, 1, vec![1, 0]));
    assert_eq!((ended(&mut radio), hub.holder()), (ends(), None));
    // The lend is free: the page's own commands go out, and another guest may take it.
    page.send(&hub, t::STATE_SET, 4, &[1, 1, 0, 0, 0]);
    let b = Got::attach(&hub, Role::Remote);
    b.send(&hub, t::CONTROL, 1, &[1]);
    radio.serve(&hub);
    assert_eq!((radio.count(t::STATE_SET, None), b.last(t::ACCESS).map(|f| f.payload)), (1, Some(vec![CONTROL, 0])));
    // The first is still a client: a new HELLO is answered, listen-only.
    a.send(&hub, t::HELLO, 34, &[1, 6, 0, 4, 0]);
    assert_eq!(a.last(t::HELLO_ACK).map(|f| (f.seq, f.payload[10])), Some((34, LISTEN)));
    hub.detach(a.id);
    radio.serve(&hub);
    assert_eq!((hub.holder(), ended(&mut radio)), (Some(Holder::Remote(b.id)), vec![]));
}

#[test]
fn the_policy_says_who_may_take_control() {
    for access in [CONTROL, LISTEN] {
        let policy: Policy = Box::new(|role, ty, p| (role == Role::Remote && (ty != t::CONTROL || p.first() != Some(&0))).then_some(3));
        let (_c, hub, mut radio, page) = setup(access, policy);
        let a = Got::attach(&hub, Role::Remote);
        a.send(&hub, t::CONTROL, 5, &[1]);
        radio.serve(&hub);
        assert_eq!((error(&a), a.count(t::ACCESS)), (Some(vec![3, t::CONTROL, 5, 0]), 0));
        assert_eq!((radio.count(t::CONTROL, None), hub.holder()), (0, None));
        a.send(&hub, t::CONTROL, 6, &[0]);   // giving back what it has not got asks nobody
        assert_eq!(a.last(t::ACCESS).map(|f| f.payload), Some(vec![LISTEN, REASON_GIVEN_BACK]));
        page.send(&hub, t::STATE_SET, 7, &[1, 1, 0, 0, 0]);
        radio.serve(&hub);
        assert_eq!((page.count(t::ERROR), radio.count(t::STATE_SET, None)), (0, 1));
    }
}

#[test]
fn a_guest_changes_the_radios_streams_only_with_the_lend_and_the_page_is_told() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    for stream in [1u8, 2, 3, 4, 6] {
        a.send(&hub, t::SUBSCRIBE, stream, &[stream, 0, 0, 0]);
        assert_eq!(error(&a), Some(vec![ERR_LISTEN_ONLY, t::SUBSCRIBE, stream, 0]));
    }
    a.send(&hub, t::SUBSCRIBE, 9, &[]);   // no stream in it: the radio's to refuse, but not from here
    radio.serve(&hub);
    assert_eq!((asked(&radio), a.count(t::ERROR)), (vec![], 6));
    a.send(&hub, t::CONTROL, 10, &[1]);
    a.send(&hub, t::SUBSCRIBE, 11, &[2, 0, 0, 0]);
    radio.serve(&hub);
    assert_eq!(told(&a), Some((11, 0)));
    assert_eq!(page.last(t::SUBSCRIBED).map(|f| f.payload), Some(vec![2, 0, 0, 0]));
    // The page's own go out whoever holds the lend.
    page.send(&hub, t::SUBSCRIBE, 12, &[2, 10, 0, 0]);
    radio.serve(&hub);
    assert_eq!((told(&page), page.count(t::ERROR)), (Some((12, 50)), 0));
}

#[test]
fn a_new_session_on_the_radio_ends_a_guests_lend_and_tells_it() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    start(&a, &hub, &mut radio);
    a.send(&hub, t::TUNER_CTL, 30, &[1]);
    a.send(&hub, t::PTT, 31, &[1]);
    radio.serve(&hub);
    radio.access_on_hello = LISTEN;
    page.send(&hub, t::HELLO, 2, &[1, 6, 0, 4, 0]);
    assert_eq!(a.last(t::ACCESS).map(|f| f.payload), Some(vec![LISTEN, REASON_DROPPED]));
    assert_eq!(hub.holder(), None);
    // Asked before the radio's answer: the old session's control is not lent out again.
    a.send(&hub, t::CONTROL, 32, &[1]);
    assert_eq!(a.last(t::ACCESS).map(|f| f.payload), Some(vec![LISTEN, REASON_DROPPED]));
    page.send(&hub, t::CONTROL, 3, &[1]);   // the page takes it over in the same moment
    radio.serve(&hub);
    let at = radio.seen.iter().position(|(_, f)| f.ty == t::HELLO).expect("a HELLO");
    let late = |f: &Frame| ends().contains(&(f.ty, f.payload.clone())) || (matches!(f.ty, t::PTT | t::TUNER_CTL) && f.payload[0] == 0);
    assert!(!radio.keyed && radio.seen[at..].iter().all(|(_, f)| !late(f)), "all stopped before the HELLO");
    assert_eq!((radio.count(t::TUNER_CTL, Some(0)), radio.count(t::PTT, Some(0))), (1, 1));
    assert_eq!(ended(&mut radio), ends());
    assert!(hub.has_control(page.id) && !hub.has_control(a.id));
}

#[test]
fn sound_that_goes_on_for_nobody_is_stopped_again_once_a_second() {
    let (clock, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let guest = Got::attach(&hub, Role::Remote);
    page.send(&hub, t::SUBSCRIBE, 1, HEAR);
    radio.serve(&hub);
    guest.send(&hub, t::SUBSCRIBE, 1, HEAR);
    page.send(&hub, t::SUBSCRIBE, 2, HUSH);
    radio.refuse = Some((t::SUBSCRIBE, ERR_BUSY));
    hub.detach(guest.id);   // the last one's going: the hub's own stop, which the radio refuses
    radio.serve(&hub);
    assert_eq!(asked(&radio), vec![1, 0]);
    sound(&hub);            // frames already on their way: too soon to say it again
    radio.serve(&hub);
    assert_eq!(asked(&radio), vec![1, 0]);
    for n in 1..4usize {
        clock.add(1000);
        hub.tick();
        radio.serve(&hub);
        assert_eq!(asked(&radio).len(), 1 + n, "nothing comes in: nothing to stop");
        sound(&hub);
        sound(&hub);
        radio.serve(&hub);
        assert_eq!(asked(&radio).len(), 2 + n, "one stop for 512 frames");
        assert_eq!(asked(&radio).last(), Some(&0));
        assert_eq!(page.count(t::ERROR), 0, "the hub asked, not the page");
    }
    // The page's own stop refused: the same. Taken, the frames end, and a later start hears nothing of the hub's stops.
    radio.refuse = None;
    page.send(&hub, t::SUBSCRIBE, 3, HEAR);
    radio.serve(&hub);
    clock.add(5000);
    sound(&hub);
    radio.refuse = Some((t::SUBSCRIBE, ERR_BUSY));
    page.send(&hub, t::SUBSCRIBE, 4, HUSH);
    radio.serve(&hub);
    radio.refuse = None;
    let n = asked(&radio).len();
    sound(&hub);
    clock.add(1000);
    sound(&hub);
    page.send(&hub, t::SUBSCRIBE, 5, HEAR);
    let before = page.count(t::SUBSCRIBED);
    radio.serve(&hub);
    assert_eq!(asked(&radio)[n..], [0, 1]);
    assert_eq!((told(&page), page.count(t::SUBSCRIBED) - before), (Some((5, 50)), 1));
}

#[test]
fn the_answer_to_the_hubs_own_stop_is_no_pause_to_a_page_that_has_just_pressed_play() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let guest = Got::attach(&hub, Role::Remote);
    guest.send(&hub, t::CONTROL, 1, &[1]);
    guest.send(&hub, t::SUBSCRIBE, 2, HEAR);
    radio.serve(&hub);
    hub.detach(guest.id);                       // the hub's own stop goes out,
    page.send(&hub, t::SUBSCRIBE, 3, HEAR);     // and the page's start before the radio has answered it
    radio.serve(&hub);
    assert_eq!(asked(&radio), vec![1, 0, 1]);
    assert_eq!((page.count(t::SUBSCRIBED), told(&page)), (1, Some((3, 50))));
}

#[test]
fn a_start_the_radio_answers_with_rate_0_leaves_no_listener() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    page.send(&hub, t::SUBSCRIBE, 1, HEAR);
    let seq = Decoder::default().feed(&std::mem::take(&mut *lock(&radio.q)), Instant::now())[0].seq;
    hub.from_radio(&frame(t::SUBSCRIBED, seq, &[STREAM_AUDIO, 0, 0, 0]));
    assert_eq!(told(&page), Some((1, 0)));
    sound(&hub);
    assert_eq!(page.count(t::AUDIO), 0, "it does not listen");
    lock(&radio.q).clear();
    // Its next start is a new one, and its going has nothing to stop.
    page.send(&hub, t::SUBSCRIBE, 2, HEAR);
    radio.serve(&hub);
    assert_eq!((asked(&radio), told(&page)), (vec![1], Some((2, 50))));
}

/// What goes on the wire is lost: the radio never reads it.
fn lose(radio: &Radio) { lock(&radio.q).clear(); }
/// JS8's automatic replies on, by this client with the lend.
fn replies_on(g: &Got, hub: &Hub, radio: &mut Radio) {
    g.send(hub, t::CONTROL, 1, &[1]);
    g.send(hub, t::JS8_SEND, 2, &[4, 0x7F, 0]);
    radio.serve(hub);
    assert_eq!(radio.auto, 0x7F);
    radio.seen.clear();
}
fn ping(clock: &Fake, hub: &Hub, radio: &mut Radio) {
    clock.add(2000);
    hub.tick();
    radio.serve(hub);
    radio.serve(hub);
}

/// app-next-8, finding 1: the off a guest's going sends is kept until the radio's JS8_TX shows the replies off.
#[test]
fn the_automatic_replies_off_goes_again_until_the_radio_shows_them_off() {
    let off = vec![(t::JS8_SEND, vec![4u8, 0, 0])];
    // lost, or refused as busy or listen-only: again with the next PING, and nobody hears of the refusal
    for refused in [None, Some(ERR_BUSY), Some(ERR_LISTEN_ONLY)] {
        let (c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
        let a = Got::attach(&hub, Role::Remote);
        ping(&c, &hub, &mut radio);
        replies_on(&a, &hub, &mut radio);
        hub.detach(a.id);
        if refused.is_none() { lose(&radio); }
        radio.refuse = refused.map(|r| (t::JS8_SEND, r));
        radio.serve(&hub);
        radio.refuse = None;
        assert_eq!((radio.auto, page.count(t::ERROR)), (0x7F, 0), "{refused:?}");
        radio.seen.clear();
        ping(&c, &hub, &mut radio);
        assert_eq!((radio.auto, ended(&mut radio)), (0, off.clone()), "{refused:?}");
        ping(&c, &hub, &mut radio);
        assert_eq!(ended(&mut radio), vec![], "shown off: no more");
    }
    // The operator takes control as the guest goes: nothing while the radio would refuse it, then with control again.
    let (c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    replies_on(&a, &hub, &mut radio);
    hub.detach(a.id);
    radio.refuse = Some((t::JS8_SEND, ERR_LISTEN_ONLY));
    hub.from_radio(&frame(t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK]));
    radio.serve(&hub);
    radio.refuse = None;
    radio.seen.clear();
    ping(&c, &hub, &mut radio);
    assert_eq!((radio.auto, ended(&mut radio)), (0x7F, vec![]));
    page.send(&hub, t::CONTROL, 3, &[1]);
    radio.serve(&hub);
    radio.serve(&hub);
    assert_eq!((radio.auto, ended(&mut radio)), (0, off));
    // A radio that doesn't know the message has nothing to turn off.
    let (c, hub, mut radio, _page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    a.send(&hub, t::JS8_SEND, 2, &[4, 0x7F, 0]);
    hub.detach(a.id);
    radio.refuse = Some((t::JS8_SEND, 1));
    radio.serve(&hub);
    radio.seen.clear();
    ping(&c, &hub, &mut radio);
    assert_eq!(ended(&mut radio), vec![]);
}

#[test]
fn replies_the_page_turns_on_while_a_guests_off_is_due_stay_on() {
    let (c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    replies_on(&a, &hub, &mut radio);
    hub.detach(a.id);
    lose(&radio);
    replies_on(&page, &hub, &mut radio);
    ping(&c, &hub, &mut radio);
    assert_eq!((radio.auto, ended(&mut radio)), (0x7F, vec![]));
}

/// The mutations the fourth review found uncaught: HELLO_ACK with control, close and the page's own, SSTV done.
#[test]
fn old_replies_go_off_when_a_new_session_starts_in_control_and_the_pages_own_are_left_at_close() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    replies_on(&a, &hub, &mut radio);
    hub.from_radio(&frame(t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK]));
    hub.detach(a.id);
    page.send(&hub, t::HELLO, 4, &[1, 6, 0, 4]);
    radio.serve(&hub);
    radio.serve(&hub);
    assert_eq!(radio.auto, 0);

    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    replies_on(&page, &hub, &mut radio);
    hub.close();
    radio.serve(&hub);
    assert_eq!(ended(&mut radio), vec![], "its BYE ends them at the radio");

    let (_c, hub, mut radio, _page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    a.send(&hub, t::SSTV_SEND, 2, &[1, 1]);
    radio.serve(&hub);
    hub.from_radio(&frame(t::SSTV_TX, 200, &[3, 0, 0, 0, 0, 0, 0, 0]));
    hub.detach(a.id);
    radio.serve(&hub);
    assert_eq!(ended(&mut radio), vec![], "sent whole: nothing to stop");
}

/// app-next-8, finding 2: a guest presses no key and switches on nothing that transmits by itself. The page may.
#[test]
fn a_guest_presses_no_key_and_sets_nothing_that_sends_by_itself_or_holds_tx() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(guests));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    let mut tries: Vec<(u8, Vec<u8>)> = vec![(t::KEY, vec![5, 1])];
    for row in STARTS_TX.iter().chain(HOLDS_TX).chain(LETS_IN) {
        let [lo, hi] = row.to_le_bytes();
        tries.push((t::SET_VALUE, vec![lo, hi, 1, 0, 0, 0]));
        tries.push((t::SET_STEP, vec![lo, hi, 1]));
    }
    radio.serve(&hub);
    radio.seen.clear();
    for (i, (ty, p)) in tries.iter().enumerate() {
        a.send(&hub, *ty, 20 + i as u8, p);
        assert_eq!(error(&a), Some(vec![ERR_LINK_REFUSED, *ty, 20 + i as u8, 0]), "{ty:#x} {p:?}");
    }
    radio.serve(&hub);
    assert!(radio.seen.is_empty());
    a.send(&hub, t::SET_VALUE, 60, &[0xF1, 0x41, 1, 0, 0, 0]);   // the brightness
    radio.serve(&hub);
    assert_eq!(radio.seen.len(), 1);
    page.send(&hub, t::CONTROL, 60, &[1]);
    for (ty, p) in &tries {
        page.send(&hub, *ty, 61, p);
    }
    radio.serve(&hub);
    assert_eq!(radio.seen.len(), 1 + tries.len());
}

/// The rows come from the settings table: each on/off or number row whose own words say it sends or keys is on the
/// list or named here with the reason it starts nothing, so a new one can't be missed.
#[test]
fn every_settings_row_that_can_start_a_transmission_is_on_the_guests_list() {
    const NOT: &[(u16, &str)] = &[
        (17046, "the beacon's mode: the CW beacon row starts it"),
        (17047, "the beacon's dot length"),
        (16930, "the APRS beacon's path"),
        (16931, "the APRS beacon's symbol"),
        (16951, "a tune after somebody's own key-up, never by itself"),
    ];
    const WORDS: &[&str] = &["beacon", "keys tx", "keys the transmitter", "on the air", "transmits by"];
    let table = include_str!("../../../web/settings-table.js");
    let (mut found, mut rows) = (Vec::new(), 0);
    for l in table.lines().map(str::trim).filter(|l| l.starts_with('[')) {
        let mut n = l[1..].splitn(5, ',');
        let (Some(Ok(id)), Some(Ok(_)), Some(Ok(kind))) = (n.next().map(str::parse::<u16>), n.next().map(str::parse::<u16>), n.next().map(str::parse::<u8>)) else { continue };
        rows += 1;
        let low = l.to_lowercase();
        if (1..=3).contains(&kind) && WORDS.iter().any(|w| low.contains(w)) && !NOT.iter().any(|(r, _)| *r == id) {
            found.push(id);
        }
    }
    found.sort();
    let mut list = STARTS_TX.to_vec();
    list.sort();
    assert!(rows > 250, "{rows} rows read");
    assert_eq!(found, list);
}

/// Aram's review of #414: the three rows are the settings table's TX lock, TX range and Watt protection, by name.
#[test]
fn the_rows_that_hold_tx_are_the_settings_tables_own() {
    let table = include_str!("../../../web/settings-table.js");
    let mut found: Vec<u16> = table.lines().map(str::trim)
        .filter(|l| ["\"TX lock\"", "\"TX range\"", "\"Watt protection\""].iter().any(|n| l.splitn(6, ',').nth(4) == Some(*n)))
        .filter_map(|l| l.strip_prefix('[')?.split(',').next()?.parse().ok()).collect();
    found.sort();
    assert_eq!(found, HOLDS_TX);
}

/// app-small: the two rows that let another program in are the settings table's RS-232 CAT and USB control, by name.
#[test]
fn the_rows_that_let_another_program_in_are_the_settings_tables_own() {
    let table = include_str!("../../../web/settings-table.js");
    let mut found: Vec<u16> = table.lines().map(str::trim)
        .filter(|l| ["\"RS-232 CAT\"", "\"USB control\""].iter().any(|n| l.splitn(6, ',').nth(4) == Some(*n)))
        .filter_map(|l| l.strip_prefix('[')?.split(',').next()?.parse().ok()).collect();
    found.sort();
    assert_eq!(found, LETS_IN);
}

/// app-next-8, finding 5: what a guest did to the radio's streams ends with its lend, whichever way that ends.
#[test]
fn the_pages_streams_come_back_when_a_lend_ends() {
    let ends: [&dyn Fn(&Got, &Got, &Hub); 5] = [
        &|a, _, hub| hub.detach(a.id),
        &|a, _, hub| a.send(hub, t::CONTROL, 9, &[0]),
        &|_, page, hub| page.send(hub, t::CONTROL, 9, &[1]),
        &|_, page, hub| page.send(hub, t::CONTROL, 9, &[0]),
        &|_, _, hub| hub.from_radio(&frame(t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK])),
    ];
    for (i, end) in ends.iter().enumerate() {
        for touches in [true, false] {
            let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
            page.send(&hub, t::SUBSCRIBE, 1, &[1, 10, 0, 0]);
            page.send(&hub, t::SUBSCRIBE, 2, &[2, 5, 0, 0]);
            let a = Got::attach(&hub, Role::Remote);
            a.send(&hub, t::CONTROL, 1, &[1]);
            if touches {
                a.send(&hub, t::SUBSCRIBE, 3, &[2, 0, 0, 0]);
                a.send(&hub, t::SUBSCRIBE, 4, &[3, 20, 0, 2]);
            }
            radio.serve(&hub);
            radio.seen.clear();
            end(&a, &page, &hub);
            radio.serve(&hub);
            let subs: Vec<Vec<u8>> = radio.seen.iter().filter(|(_, f)| f.ty == t::SUBSCRIBE).map(|(_, f)| f.payload.clone()).collect();
            let want = if touches { vec![vec![2, 5, 0, 0], vec![3, 0, 0, 0]] } else { vec![] };
            assert_eq!(subs, want, "end {i}, touches {touches}");
        }
    }
}

/// app-next-8, finding 7: a guest gone before its start is answered. The page's own run of that kind stands if the
/// radio refuses the guest's; taken, or never answered, it is stopped.
#[test]
fn a_start_not_answered_when_its_guest_goes_is_stopped_only_once_it_may_run() {
    let stop = vec![(t::FT8_SEND, vec![0u8, 0, 0, 0])];
    for (refused, lost, want) in [(true, false, vec![]), (false, false, stop.clone()), (false, true, stop.clone())] {
        let (c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
        page.send(&hub, t::FT8_SEND, 1, &[1, 0, 0xE8, 3]);
        radio.serve(&hub);
        let a = Got::attach(&hub, Role::Remote);
        a.send(&hub, t::CONTROL, 1, &[1]);
        hub.tick();
        radio.serve(&hub);
        // the page holds nothing here: a lend goes to a guest while nobody has it
        a.send(&hub, t::FT8_SEND, 2, &[1, 0, 0xE8, 3]);
        hub.detach(a.id);
        if lost { lose(&radio); }
        if refused { radio.refuse = Some((t::FT8_SEND, ERR_BUSY)); }
        radio.seen.clear();
        radio.serve(&hub);
        radio.refuse = None;
        radio.serve(&hub);
        c.add(1000);
        hub.tick();
        radio.serve(&hub);
        assert_eq!(ended(&mut radio), want, "refused {refused}, lost {lost}");
    }
}

#[test]
fn the_hubs_sound_stop_never_answered_doesnt_eat_a_later_answer() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    a.send(&hub, t::SUBSCRIBE, 2, &[STREAM_AUDIO, 50, 0, 0]);
    radio.serve(&hub);
    hub.detach(a.id);
    lose(&radio);
    for _ in 0..255 { page.send(&hub, t::STATE_GET, 3, &[]); }
    page.send(&hub, t::SUBSCRIBE, 4, &[STREAM_AUDIO, 50, 0, 0]);
    radio.serve(&hub);
    assert_eq!(told(&page), Some((4, 50)));
}

#[test]
fn a_guests_tune_is_stopped_before_the_page_gives_control_back() {
    let (_c, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 1, &[1]);
    a.send(&hub, t::TUNER_CTL, 2, &[1]);
    radio.serve(&hub);
    radio.seen.clear();
    page.send(&hub, t::CONTROL, 3, &[0]);
    page.send(&hub, t::CONTROL, 4, &[1]);
    radio.serve(&hub);
    let went: Vec<(u8, u8)> = radio.seen.iter().map(|(_, f)| (f.ty, f.payload[0])).collect();
    assert_eq!(went, vec![(t::TUNER_CTL, 0), (t::CONTROL, 0), (t::CONTROL, 1)]);
}

/// The page takes control while a guest's request for it is on its way: the grant is the page's, and the guest hears no.
#[test]
fn a_guest_whose_grant_crosses_the_pages_take_is_told_it_has_none() {
    let (_c, hub, mut radio, page) = setup(LISTEN, Box::new(allow_all));
    let a = Got::attach(&hub, Role::Remote);
    a.send(&hub, t::CONTROL, 5, &[1]);
    page.send(&hub, t::CONTROL, 6, &[1]);
    radio.serve(&hub);
    assert_eq!(a.last(t::ACCESS).map(|f| (f.seq, f.payload)), Some((5, vec![LISTEN, REASON_OTHER])));
    assert_eq!(page.last(t::ACCESS).map(|f| (f.seq, f.payload[0])), Some((6, CONTROL)));
    assert!(!hub.has_control(a.id) && hub.has_control(page.id));
}

/// app-ask: the window loads its page again. The old page's close may not get out (seen in the app's window, 25 Dec 2026:
/// no BYE, and the hub's PING went on), so the app ends the link itself.
#[test]
fn a_page_loaded_again_ends_the_old_ones_link() {
    let (_clock, hub, mut radio, page) = setup(CONTROL, Box::new(allow_all));
    let hubs = Hubs::default();
    assert!(hubs.page_loads().is_none()); // the first load: no link yet
    let loads = hubs.loads();
    assert!(hubs.keep(hub.clone(), loads).is_ok());
    assert!(hub.has_client(page.id) && lock(&hubs.slot).is_some());
    hubs.page_loads().expect("the old page's link").close();
    radio.serve(&hub);
    assert_eq!(radio.count(t::BYE, None), 1);
    assert!(lock(&hubs.slot).is_none() && !hub.has_client(page.id));
    // a link that was still opening as its page went: closed, not kept
    let (_clock, late, mut radio, _page) = setup(CONTROL, Box::new(allow_all));
    assert!(hubs.keep(late.clone(), loads).is_err());
    radio.serve(&late);
    assert_eq!(radio.count(t::BYE, None), 1);
    assert!(lock(&hubs.slot).is_none());
}

/// watts-app: STATE as each firmware sends it: the step, the watts set and the watts in use, whatever follows them.
#[test]
fn state_with_watts() {
    let mut p = vec![0u8; 14];
    p[..4].copy_from_slice(&14_200_000u32.to_le_bytes());
    p[4..8].copy_from_slice(&14_200_000u32.to_le_bytes());
    let read = |p: &[u8]| state_answer(p).map(|a| (a.power_step, a.power_dw, a.drive_dw)).ok();
    assert_eq!(read(&p), Some((None, None, None))); // no steps, no watts
    p[12] = 50;
    p.extend([10, 0, 0, 0, 0, 30, 25]);
    assert_eq!(read(&p), Some((Some(10), Some(50), None))); // before watts-app
    p.extend([48, 1, 145, 0]);
    assert_eq!(read(&p), Some((Some(10), Some(50), Some(304))));
    p.extend([13, 0, 24, 0]);
    assert_eq!(read(&p), Some((Some(10), Some(50), Some(304)))); // the two limits after them
    p[9] = 0x49; // watts-join: "about" (0x40) beside transmitting and TX lock: the flags pass as sent, the watts the same
    assert_eq!(state_answer(&p).ok().and_then(|a| a.flags), Some(0x49));
    assert_eq!(read(&p), Some((Some(10), Some(50), Some(304))));
    p[12] = 0;
    p[21..23].fill(0);
    assert_eq!(read(&p), Some((Some(10), None, None))); // 0: a step set, the watts not known
    assert_eq!(state_set(&SetFields { power_dw: Some(50), ..Default::default() }), [0x10, 50, 0]); // and 5 W set
}

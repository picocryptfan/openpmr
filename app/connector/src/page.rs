//! Our own page (web/) inside Dashboard: the radio's protocol in the `data` of `page` messages, both ways ("Pages of your
//! own" in tools/radio-connector/design.md). A text is base64 of whole frames. An object is a word: from the page
//! {"open": true}, {"shown": true or false} and {"got": characters of these texts since {"up"}}, to it {"up": true, "home"}, {"up": false, "why"} and {"say"}.
//!
//! On the cable the page may what the app's own window may, but start a sending (`near_rule`). It has a client of its own at
//! the hub there, as that window has, so the hub finds the answers to its questions. HELLO, PING, BYE and SUBSCRIBE stay this
//! program's: the radio has one session and one set of streams, for the page and Dashboard's Radio page together.
//!
//! Over the line, and with --listen-only, the page is no client: it speaks through the connector's own one, and may and is
//! told what a paired device may and is told (`hub::remote_rule`, `remote::told`). `page_rule` is the one place where a frame
//! of the page is let on, on either road. Hold to talk stays Dashboard's alone.
use super::*;
use hub::{is_stop, remote_rule, why, ERR_BAD_VALUE, STARTS_TX};

/// The receiver's I/Q (docs/protocol.md §4), which makes the page's sharp waterfall.
pub const STREAM_IQ: u8 = 7;
/// The capability bits of FT8's and JS8's lists: a paired device gets them, and HELLO_ACK from home doesn't name them.
const LISTS: u32 = 1 << 13 | 1 << 17;
/// Sound and pictures go this often, in small pieces, and never more than fits in one line as base64.
const GATHER: Duration = Duration::from_millis(20);
const MOST: usize = 40_000;
/// Pictures are dropped while this many streams wait for Dashboard, sound only at `STREAMS_WAITING`.
const PICTURES_WAITING: usize = 8;
/// Nothing between here and the page drops or slows anything, so the page says what it has got: pictures are dropped while
/// this many characters are on their way to it (half a second of all it can ask for), and sound while this many are.
const PICTURES_BEHIND: u64 = 150_000;
const SOUND_BEHIND: u64 = 400_000;
const ROUTE_AGE: Duration = Duration::from_secs(5);

/// What the page may ask of the radio on the cable: reads. MENU_READ, SET_GET, SET_DESC; the memories, channels and log; the
/// lists of FT8, JS8 (and its table), the tuner and the satellites; the text queue.
const READS: &[u8] = &[
    t::STATE_GET, t::MENU_READ, t::SET_GET, t::SET_DESC, t::MEM_GET, t::CHAN_INFO_GET, t::CHAN_READ, t::LOG_GET, t::FT8_LIST,
    t::JS8_LIST, 0x9C, 0xA7, 0xAA, t::TEXT_STATE_GET,
];
/// And changes that can't start a sending: STATE_SET; MEM_SET, CHAN_SET, LOG_ADD; FT8_CTL, FT8_CLOCK, FT8_STATION, JS8_CTL;
/// VFO_CTL, TIME_SET, TUNER_MEM_CLEAR; SCAN_CTL; SAT_SET, SAT_CLEAR, SAT_CTL; RESTART. The settings are `ROWS`.
const CHANGES: &[u8] = &[
    t::STATE_SET, 0x62, 0x6C, 0x6B, 0x91, 0x93, 0x95, 0x9D, 0xA3, 0xA6, 0xAF, t::SCAN_CTL, 0xAB, 0xAC, t::SAT_CTL, t::RESTART,
];
/// SET_STEP, SET_VALUE, SET_TEXT: any row but those that make the radio send by itself, and RS-232 CAT, whose program may key
/// it. Those may be turned off, no more.
const ROWS: &[u8] = &[t::SET_STEP, t::SET_VALUE, 0x89];
const RS232_CAT: u16 = 16822;
/// The settings rows of this program's own firmware (build.rs, from web/settings-table.js): a row that isn't among them came with a
/// newer one, and what it can start nobody has asked. It is read, not changed. ACTIONS: those that run something.
mod rows { include!(concat!(env!("OUT_DIR"), "/rows.rs")); }
const NEWER: &str = "This setting is newer than this program. Change it at the radio, or install a newer OpenPMR app for Dashboard.";
/// What can't be undone asks for a finger on the page (design.md, Pages): a script's fault has none.
const FINGER: Duration = Duration::from_millis(1000);
const TOUCH: &str = "Nothing was changed: this can't be undone, or it can free a sending, so it needs a finger on the page. Tap the key again.";
/// Many channels are written after one touch: each must follow the one before within this time.
const RUN: Duration = ANSWER;
/// HELLO_ACK's bits for what stays shut on the cable: PTT, text to send, keys, FT8 and JS8 to send, crypt keys, the update (its
/// two bits); and in the second word the tuner's start and the beacon.
const SHUT: u32 = 1 << 2 | 1 << 5 | 1 << 11 | 1 << 14 | 1 << 18 | 1 << 19 | 1 << 28 | 1 << 31;
const SHUT2: u32 = 1 << 3 | 1 << 6;

/// What the page may send on the cable: None refuses, Some(true) reads or stops something, Some(false) changes something. The
/// types are named one by one: one that isn't is refused until somebody has asked the firmware what it can start. No change
/// starts a sending by itself, but most free one that was left on: a beacon waits for FM, for a call sign, for a quiet
/// channel, a schedule for the clock. So a change goes on only while nothing is left on (`Hub::in_way`, in `page_frame`), and
/// what can't be undone only with a finger (`needs_finger`). Shut here for now, each
/// for its own reason (docs/reports/page-full.md): what starts a sending, KEY among it, since a key of the radio's reaches
/// every menu; the encryption keys, which would pass Dashboard in plain text; the firmware's update and FLASH_READ.
fn near_rule(ty: u8, p: &[u8]) -> Option<bool> {
    match ty {
        t::HELLO | t::BYE | t::PING | t::PONG => Some(true),
        t::SUBSCRIBE => (p.len() == 4 && (1..=STREAM_IQ).contains(&p[0])).then_some(true),
        t::CONTROL => (p.len() == 1).then_some(true),
        _ if !p.is_empty() && is_stop(ty, p) => Some(true),
        _ if READS.contains(&ty) => Some(true),
        _ if CHANGES.contains(&ty) => Some(false),
        _ if ROWS.contains(&ty) && p.len() > 2 => match u16le(p, 0) {
            row if !rows::ALL.contains(&row) => None,
            row if STARTS_TX.contains(&row) || row == RS232_CAT => (ty == t::SET_VALUE && p[2..] == [0; 4]).then_some(true),
            _ => Some(false),
        },
        _ => None,
    }
}

/// A change to a settings row that this program doesn't know.
fn newer(ty: u8, p: &[u8]) -> bool { ROWS.contains(&ty) && p.len() > 2 && !rows::ALL.contains(&u16le(p, 0)) }
/// What can't be undone: MEM_SET, CHAN_SET, TUNER_MEM_CLEAR, SAT_CLEAR, RESTART and the rows that run something; and what
/// holds a sending back: TX lock, TX range, Watt protection.
fn needs_finger(ty: u8, p: &[u8]) -> bool {
    matches!(ty, 0x62 | 0x6C | 0xAF | 0xAC | t::RESTART)
        || ROWS.contains(&ty) && p.len() > 2 && [rows::ACTIONS, hub::HOLDS_TX].iter().any(|l| l.contains(&u16le(p, 0)))
}
/// A change that can move the radio, so that Dashboard takes the move for the page's: STATE_SET, CHAN_SET (the channel in use),
/// FT8_CTL, JS8_CTL, VFO_CTL, SCAN_CTL, SAT_CTL and the rows (Mode among them).
fn moves(ty: u8) -> bool { matches!(ty, t::STATE_SET | 0x6C | 0x91 | 0x9D | 0xA3 | t::SCAN_CTL | t::SAT_CTL) || ROWS.contains(&ty) }

struct Route {
    ours: u8,
    theirs: u8,
    ty: u8,
    at: Instant,
}

#[derive(Default)]
pub struct Page {
    /// A page has spoken: it hears when the radio comes and goes.
    seen: bool,
    /// It has said {"open"} since the radio came.
    open: bool,
    control: bool,
    /// Dashboard shows another page, or the page itself says that it isn't seen: no streams then.
    away: bool,
    hidden: bool,
    /// What it subscribed to: rate and points.
    streams: BTreeMap<u8, (u8, u16)>,
    routes: Vec<Route>,
    dec: Decoder,
    last: u8,
    words: Vec<u8>,
    sound: Vec<u8>,
    pictures: Vec<u8>,
    since: Option<Instant>,
    /// Its client at the hub, on the cable; its last change there, by its own number; and when it last moved the radio.
    own: Option<u32>,
    change: Option<u8>,
    moved: Option<Instant>,
    /// Characters sent to it since {"up"}, and those it has said it got.
    sent: u64,
    got: u64,
    /// The last touch in the page, as Dashboard's own screen tells it: its number, whether the finger is there, and when it last
    /// was. And when a channel was last let by, for the rest of its run.
    press: Option<i64>,
    down: bool,
    touched: Option<Instant>,
    run: Option<Instant>,
}

impl Page {
    /// `press` goes up with each touch, and a tap is often over when its message is made. The first number heard may be an old one.
    fn finger(&mut self, press: i64, down: bool) {
        if press > 0 && (down || self.down || self.press.map_or(false, |p| press > p)) {
            self.touched = Some(Instant::now());
        }
        (self.press, self.down) = (Some(press), down);
    }
    /// A finger is there, or was a moment ago; or this channel goes on with a run that one began.
    fn fingered(&mut self, ty: u8) -> bool {
        let run = matches!(ty, 0x62 | 0x6C);
        let yes = self.touched.map_or(false, |a| a.elapsed() < FINGER) || run && self.run.map_or(false, |a| a.elapsed() < RUN);
        if yes && run {
            self.run = Some(Instant::now());
        }
        yes
    }
    /// A finger is there, or was a moment ago: for what one touch starts once.
    pub fn touched_now(&self) -> bool { self.touched.map_or(false, |a| a.elapsed() < FINGER) }
    /// A page is there, or was.
    pub fn spoke(&self) -> bool { self.seen }
    /// The streams it wants now.
    pub fn wishes(&self) -> Vec<(u8, u8, u16)> {
        if !self.open || self.away || self.hidden {
            return Vec::new();
        }
        self.streams.iter().map(|(s, (rate, points))| (*s, *rate, *points)).collect()
    }
    /// The radio's next move is the page's doing.
    pub fn moved(&mut self) -> bool { self.moved.take().map_or(false, |a| a.elapsed() < ANSWER) }
}

pub fn unbase64(s: &str) -> Option<Vec<u8>> {
    let (mut out, mut v, mut bits) = (Vec::with_capacity(s.len() * 3 / 4), 0u32, 0);
    for c in s.trim_end_matches('=').bytes() {
        let six = match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            _ => return None,
        };
        v = (v << 6 | six as u32) & 0xFF_FFFF;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((v >> bits) as u8);
        }
    }
    Some(out)
}

/// The types that answer a request of the page's.
fn answers(asked: u8, ty: u8) -> bool {
    match asked {
        _ if ty == t::ERROR => true,
        t::STATE_GET => ty == t::STATE,
        t::SET_GET => ty == t::SETTING,
        t::MEM_GET => ty == t::MEM,
        t::CHAN_INFO_GET => ty == t::CHAN_INFO,
        t::CHAN_READ => ty == t::CHAN || ty == t::CHAN_END,
        _ => false,
    }
}

impl Con {
    /// What the page may send: Some((ERROR code, detail)) refuses the frame. The list for paired devices, and beside it one
    /// thing to listen to, the I/Q on this computer's own cable (over the line the computer at home has the last word).
    fn page_rule(&self, ty: u8, p: &[u8]) -> Option<(u8, u8)> {
        if self.whole() {
            return near_rule(ty, p).is_none().then_some((ERR_LINK_REFUSED, why::NOT_FOR_REMOTES));
        }
        if ty == t::SUBSCRIBE && p.len() == 4 && p[0] == STREAM_IQ && self.fine() {
            return None;
        }
        remote_rule(false, Level::Tune, ty, p)
    }
    /// On this computer's own cable, and not held to listening: the page has the rights of the app's window there.
    pub fn whole(&self) -> bool { !self.listen && !self.set.home }
    /// The hub asks the radio what is left on that sends by itself, from the session's start, for the page's changes.
    pub fn page_minds(&self) {
        if let Some(u) = self.up.as_ref().filter(|_| self.whole()) {
            u.road.hub.share(true);
        }
    }
    fn page_client(&mut self) {
        let Some(u) = self.up.as_ref().filter(|_| self.whole() && self.page.own.is_none()) else { return };
        let (dec, tx, gen) = (Mutex::new(Decoder::default()), self.tx.clone(), self.gen);
        let sink: hub::Sink = Box::new(move |d| match d {
            Delivery::Bytes(b) => dec.lock().unwrap().feed(&b, Instant::now()).into_iter().all(|f| tx.send(Ev::Page(gen, f)).is_ok()),
            Delivery::Lost(_) => true, // the connector's own client says so
        });
        self.page.own = Some(u.road.hub.attach(Role::Local, sink));
    }
    /// A frame of the page's to the radio, through its own client.
    fn page_sends(&self, ty: u8, seq: u8, p: &[u8]) {
        if let (Some(u), Some(own)) = (&self.up, self.page.own) {
            u.road.hub.from_client(own, &hub::frame(ty, seq, p));
        }
    }
    /// A frame for the page's own client.
    pub fn page_own(&mut self, f: &Frame) {
        if !self.page.open || self.page_stream(f) {
            return;
        }
        match f.ty {
            t::HELLO_ACK | t::PONG | t::PING | t::SUBSCRIBED => {} // answered by this program
            t::ACCESS if !self.page.control && f.payload.first() == Some(&CONTROL) => {} // it gave its own back
            _ => {
                // the hub gives an answer to the asker alone: what the page changed, Dashboard's Radio page shows too
                if self.page.change == Some(f.seq) && matches!(f.ty, t::STATE | t::SETTING) {
                    self.page.change = None;
                    match f.payload.get(..2) {
                        Some(item) if f.ty == t::SETTING => drop(self.send(t::SET_GET, item)),
                        _ => drop(self.send(t::STATE_GET, &[])),
                    }
                }
                self.page_tell(f.ty, f.seq, &f.payload);
            }
        }
    }
    /// The radio's I/Q can come: on the cable, from a radio that has it.
    fn fine(&self) -> bool {
        let a = self.whole_ack();
        let at = 12 + a.get(11).copied().unwrap_or(0) as usize;
        !self.set.home && a.len() >= at + 4 && u32le(a, at) >> 9 & 1 != 0
    }
    /// The radio's own HELLO_ACK. With --listen-only this program's is a paired device's, which doesn't name everything.
    fn whole_ack(&self) -> &[u8] { self.up.as_ref().map_or(&[], |u| u.opener.as_ref().map_or(&u.ack, |o| &o.ack)) }

    /// A `page` message from Dashboard.
    pub fn page_said(&mut self, m: &Value) {
        if let (Some(press), Some(down)) = (m.get("press").and_then(Value::as_i64), m.get("down").and_then(Value::as_bool)) {
            self.page.finger(press, down);
        }
        if let Some(on) = m.get("shown").and_then(Value::as_bool) {
            self.page.away = !on;
            self.page_turns();
        }
        match m.get("data") {
            Some(Value::String(s)) => {
                self.page.seen = true;
                if !self.page.open {
                    return self.page_word(); // this program is new, or the radio was gone: the page starts over
                }
                let Some(b) = unbase64(s) else { return };
                for f in self.page.dec.feed(&b, Instant::now()) {
                    self.page_frame(f);
                }
            }
            Some(Value::Object(o)) => {
                self.page.seen = true;
                if self.firm_said(o) {
                    return;
                }
                if let Some(n) = o.get("got").and_then(Value::as_u64) {
                    self.page.got = n;
                    return;
                }
                if let Some(on) = o.get("shown").and_then(Value::as_bool) {
                    self.page.hidden = !on;
                }
                if o.get("open") == Some(&Value::Bool(true)) {
                    self.page_flush(true);
                    (self.page.sent, self.page.got) = (0, 0);
                    self.page.open = self.now().is_some();
                    if self.page.open {
                        self.page_client();
                    }
                    self.page_word();
                }
                self.page_turns();
            }
            _ => {}
        }
    }
    /// It came up or went away: its streams start or stop, and what it missed is asked for.
    fn page_turns(&mut self) {
        if self.up.as_ref().map_or(false, |u| u.told) {
            self.subscribe();
            if !self.page.wishes().is_empty() {
                self.send(t::STATE_GET, &[]);
            }
        }
    }
    /// Whether there is a radio, for a page that has spoken.
    pub fn page_word(&mut self) {
        if !self.page.seen {
            return;
        }
        let mut v = if self.page.open {
            json!({"up": true, "home": self.set.home, "whole": self.whole()})
        } else if self.now().is_some() {
            json!({"up": false, "why": ""}) // it may open at once
        } else {
            json!({"up": false, "why": if self.why.is_empty() { "The radio is being looked for." } else { &self.why }})
        };
        if self.firm_can() {
            v["writes"] = true.into(); // the radio's firmware, over this cable (firmware.rs)
        }
        self.page_flush(true);
        self.tell(json!({"type": "page", "data": v}));
    }
    /// The radio went.
    pub fn page_down(&mut self) {
        let old = std::mem::take(&mut self.page);
        self.page = Page { seen: old.seen, away: old.away, hidden: old.hidden, press: old.press, down: old.down, touched: old.touched, ..Default::default() };
        self.page_word();
    }

    fn page_frame(&mut self, f: Frame) {
        let p = &f.payload[..];
        self.page.last = f.seq;
        if let Some((code, detail)) = self.page_rule(f.ty, p) {
            if self.whole() && newer(f.ty, p) {
                return self.page_says(f.ty, f.seq, code, detail, NEWER);
            }
            return self.page_no(f.ty, f.seq, code, detail);
        }
        let sending = self.now().map_or(false, |n| n.sending);
        match f.ty {
            t::HELLO => {
                self.page.streams.clear();
                self.page.routes.clear();
                self.page.control = true; // asked for at the radio, or at home, when the page changes something
                let ack = self.page_ack();
                self.page_tell(t::HELLO_ACK, f.seq, &ack);
                self.subscribe();
                if ack.get(10) != Some(&CONTROL) {
                    self.page_sends(t::CONTROL, f.seq, &[1]); // the ACCESS tells the page when it has it
                }
            }
            t::BYE => {
                self.page.streams.clear();
                self.page_sends(t::BYE, f.seq, &[]);
                self.subscribe();
            }
            t::PING => self.page_tell(t::PONG, f.seq, p),
            t::PONG => {}
            t::SUBSCRIBE => {
                if p[1] == 0 {
                    self.page.streams.remove(&p[0]);
                } else {
                    self.page.streams.insert(p[0], (p[1], u16le(p, 2)));
                }
                self.page_tell(t::SUBSCRIBED, f.seq, &[p[0], if p[0] == STREAM_IQ && p[1] != 0 { 214 } else { p[1] }, p[2], p[3]]);
                self.subscribe();
            }
            t::CONTROL => {
                self.page.control = p[0] != 0;
                if p[0] != 0 && self.page.own.is_some() {
                    return self.page_sends(f.ty, f.seq, p);
                }
                self.page_tell(t::ACCESS, f.seq, if p[0] != 0 { &[CONTROL, 0] } else { &[hub::LISTEN, hub::REASON_GIVEN_BACK] });
            }
            // off, which `page_rule` lets by alone: it stops whatever is sent, and it goes out between two sends too
            t::PTT => {
                if !sending {
                    self.page_tell(t::PTT_STATE, f.seq, &[0, 0, 0]);
                }
                self.stop(None)
            }
            _ if self.page.own.is_some() => {
                if near_rule(f.ty, p) == Some(false) {
                    if sending {
                        return self.page_no(f.ty, f.seq, ERR_BUSY, why::SENDING);
                    }
                    if let Some(no) = self.up.as_ref().and_then(|u| u.road.hub.in_way()) {
                        return self.page_no(f.ty, f.seq, ERR_BUSY, no);
                    }
                    if needs_finger(f.ty, p) && !self.page.fingered(f.ty) {
                        return self.page_says(f.ty, f.seq, ERR_BUSY, 0, TOUCH);
                    }
                    self.page.change = Some(f.seq);
                    if moves(f.ty) {
                        self.page.moved = Some(Instant::now());
                    }
                }
                self.page_sends(f.ty, f.seq, p);
            }
            t::STATE_SET | t::SET_VALUE => {
                if !self.page.control {
                    return self.page_no(f.ty, f.seq, ERR_LISTEN_ONLY, 0);
                }
                if sending {
                    return self.page_no(f.ty, f.seq, ERR_BUSY, why::SENDING);
                }
                self.pend.push(Pending { id: None, page: Some(f.seq), seq: None, ty: f.ty, payload: f.payload.clone(), hz: None, until: Instant::now() + ANSWER });
                self.push();
            }
            t::STATE_GET | t::SET_GET | t::MEM_GET | t::CHAN_INFO_GET | t::CHAN_READ => {
                let ours = self.send(f.ty, p);
                self.page.routes.push(Route { ours, theirs: f.seq, ty: f.ty, at: Instant::now() });
            }
            _ => self.page_no(f.ty, f.seq, ERR_LINK_REFUSED, why::NOT_FOR_REMOTES),
        }
    }
    /// HELLO_ACK for the page: it names only what it may use here, so that nothing is offered that would be refused.
    fn page_ack(&self) -> Vec<u8> {
        let Some(u) = &self.up else { return Vec::new() };
        let mut a = u.ack.clone();
        if self.whole() {
            let shut = |a: &mut [u8], at: usize, mask: u32| {
                if let Some(w) = a.get_mut(at..at + 4) {
                    w.iter_mut().zip(mask.to_le_bytes()).for_each(|(b, m)| *b &= !m);
                }
            };
            let name = a.get(11).copied().unwrap_or(0) as usize;
            shut(&mut a, 6, SHUT);
            shut(&mut a, 12 + name, SHUT2);
            a[10] = if u.control { CONTROL } else { hub::LISTEN };
            return a;
        }
        hub::remote_caps(false, &mut a);
        let lists = if self.set.home { LISTS } else { self.whole_ack().get(6..10).map_or(0, |w| u32le(w, 0) & LISTS) };
        a[6..10].iter_mut().zip(lists.to_le_bytes()).for_each(|(b, l)| *b |= l);
        if self.fine() {
            a[12 + u.ack[11] as usize + 1] |= 2;
        }
        a[10] = CONTROL;
        a
    }
    /// An ERROR to the page.
    pub fn page_no(&mut self, ty: u8, seq: u8, code: u8, detail: u8) { self.page_tell(t::ERROR, seq, &[code, ty, seq, detail]) }
    /// An ERROR and its reason in words, on the page's own line.
    fn page_says(&mut self, ty: u8, seq: u8, code: u8, detail: u8, why: &str) {
        self.page_no(ty, seq, code, detail);
        self.page_flush(true);
        self.tell(json!({"type": "page", "data": {"say": why}}));
    }
    /// A change of the page's that got no answer from the radio, and why, in words.
    pub fn page_refused(&mut self, ty: u8, seq: u8, why: &str) {
        self.page_says(ty, seq, ERR_BUSY, 0, why);
        if why == LISTENS {
            self.page.control = false;
            self.page_tell(t::ACCESS, self.page.last.wrapping_add(128), &[hub::LISTEN, 0]);
        }
    }

    /// A frame of the radio's, for the page: an answer to its own request, or what a paired device is told anyway. With a client
    /// of its own it has all from there but the sound, which the hub gives to the client that asked.
    pub fn page_hears(&mut self, f: &Frame) {
        if !self.page.open || (self.page.own.is_some() && f.ty != t::AUDIO) || self.page_stream(f) {
            return;
        }
        let p = &f.payload[..];
        if matches!(f.ty, t::HELLO_ACK | t::PONG | t::PING | t::ACCESS | t::SUBSCRIBED) {
            return; // answered by this program
        }
        self.page.routes.retain(|r| r.at.elapsed() < ROUTE_AGE);
        let route = self.page.routes.iter().position(|r| r.ours == f.seq && answers(r.ty, f.ty));
        let mut theirs = route.map(|i| self.page.routes[i].theirs);
        if f.ty == t::ERROR {
            if let (Some(i), Some(seq), [code, ty, _, detail, ..]) = (route, theirs, p) {
                self.page.routes.remove(i);
                self.page_no(*ty, seq, *code, *detail);
            }
            return;
        }
        if let Some(i) = route.filter(|_| f.ty != t::CHAN) {
            self.page.routes.remove(i);
        }
        if theirs.is_none() {
            let changed = |x: &&Pending| x.seq == Some(f.seq) && matches!((x.ty, f.ty), (t::STATE_SET, t::STATE) | (t::SET_VALUE, t::SETTING));
            theirs = self.pend.iter().find(changed).and_then(|x| x.page);
        }
        if let Some(told) = remote::told(f.ty, p) {
            // a push takes a number that no question of the page's has now
            self.page_tell(f.ty, theirs.unwrap_or(self.page.last.wrapping_add(128)), &told);
        }
    }
    /// A stream's frame goes to the page if it asked for that stream and is seen. True: that is what `f` was.
    fn page_stream(&mut self, f: &Frame) -> bool {
        let stream = match f.ty {
            t::METERS | t::TX_STATE => 2,
            t::SPECTRUM => 3,
            t::TEXT => 4,
            t::AUDIO => STREAM_AUDIO,
            t::IQ => STREAM_IQ,
            _ => return false,
        };
        if self.page.away || self.page.hidden || !self.page.streams.contains_key(&stream) {
            return true;
        }
        let b = hub::frame(f.ty, f.seq, &f.payload);
        let to = match f.ty {
            t::TEXT | t::TX_STATE => {
                self.page.words.extend_from_slice(&b);
                return true;
            }
            t::AUDIO => &mut self.page.sound,
            _ => &mut self.page.pictures,
        };
        to.extend_from_slice(&b);
        self.page.since.get_or_insert_with(Instant::now);
        if self.page.sound.len().max(self.page.pictures.len()) > MOST {
            self.page_flush(true);
        }
        true
    }
    fn page_tell(&mut self, ty: u8, seq: u8, p: &[u8]) {
        self.page.words.extend_from_slice(&hub::frame(ty, seq, p));
        if self.page.words.len() > MOST {
            self.page_flush(false);
        }
    }
    /// Words go at once and are never dropped; sound before the pictures, and the pictures are the first to go.
    pub fn page_flush(&mut self, all: bool) {
        let g = &mut self.page;
        let send = |stream: bool, b: &mut Vec<u8>, sent: &mut u64| {
            if !b.is_empty() {
                let data = base64(b);
                *sent += data.len() as u64;
                self.out.put(stream, &json!({"type": "page", "data": data}));
                b.clear();
            }
        };
        send(false, &mut g.words, &mut g.sent);
        if g.since.map_or(false, |s| all || s.elapsed() >= GATHER) {
            g.since = None;
            let behind = g.sent.saturating_sub(g.got);
            if behind > SOUND_BEHIND || self.out.waiting() >= STREAMS_WAITING {
                g.sound.clear();
            }
            send(true, &mut g.sound, &mut g.sent);
            if behind > PICTURES_BEHIND || self.out.waiting() >= PICTURES_WAITING {
                g.pictures.clear();
            }
            send(true, &mut g.pictures, &mut g.sent);
        }
    }
    /// The radio's own refusal of a change of the page's.
    pub fn page_change_refused(&mut self, ty: u8, seq: u8, code: u8, detail: u8) {
        self.page_no(ty, seq, if code == 0 { ERR_BAD_VALUE } else { code }, detail);
    }
}

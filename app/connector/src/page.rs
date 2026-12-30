//! Our own page (web/) inside Dashboard: the radio's protocol in the `data` of `page` messages, both ways ("Pages of your
//! own" in tools/radio-connector/design.md). A text is base64 of whole frames. An object is a word: from the page
//! {"open": true}, {"shown": true or false} and {"got": characters of these texts since {"up"}}, to it {"up": true, "home"}, {"up": false, "why"}, {"say"} and {"beat": true}, answered by {"got"}.
//!
//! On the cable the page may what the app's own window may, sending too, but for the few things in `near_rule`. It has a client of
//! its own at the hub there, as that window has, so the hub finds the answers to its questions and knows what it started. HELLO,
//! PING, BYE and SUBSCRIBE stay this program's: the radio has one session and one set of streams, for the page and Dashboard's
//! Radio page together. What keeps the radio from sending is its own: TX lock, TX range, its protections. What this program adds
//! is the end: `page_ptt` and `finger` for a held key, `page_ends` for all that a tap started.
//!
//! Over the line, and with --listen-only, the page is no client: it speaks through the connector's own one, and may and is
//! told what a paired device may and is told (`hub::remote_rule`, `remote::told`). `page_rule` is the one place where a frame
//! of the page is let on, on either road.
use openpmr_link::fine::{self, Wish};
use openpmr_link::hub::STREAM_SPECTRUM;
use super::*;
use hub::{is_stop, remote_rule, why, ERR_BAD_VALUE};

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

/// What only reads, so that no answer to it is taken for a change: MENU_READ, SET_GET, SET_DESC; the memories, channels and log;
/// the lists of FT8, JS8 (and its table), the tuner and the satellites; the text queue; FLASH_READ and UPDATE_GET, for a backup.
const READS: &[u8] = &[
    t::STATE_GET, t::MENU_READ, t::SET_GET, t::SET_DESC, t::MEM_GET, t::CHAN_INFO_GET, t::CHAN_READ, t::LOG_GET, t::FT8_LIST,
    t::JS8_LIST, 0x9C, 0xA7, 0xAA, t::TEXT_STATE_GET, 0xBD, t::UPDATE_GET,
];
/// The encryption keys, KEY_LIST, KEY_SET and KEY_CLEAR: they would pass Dashboard in plain text.
const KEYS: std::ops::RangeInclusive<u8> = 0xA0..=0xA2;
/// FW_UPDATE to UPDATE_END: this program itself writes the radio's firmware (firmware.rs).
const UPDATES: std::ops::RangeInclusive<u8> = 0xB6..=t::UPDATE_END;
/// HELLO_ACK's bit for the encryption keys.
const SHUT: u32 = 1 << 19;
/// What one touch starts once must follow it within this time (`touched_now`).
const FINGER: Duration = Duration::from_millis(1000);
/// A tapped send ends this long after the last word from Dashboard while the radio sends (it says one a second then), and this
/// long between two sends, when a word comes every 5 seconds only.
const SILENCE: Duration = Duration::from_secs(3);
const SILENCE_BETWEEN: Duration = Duration::from_secs(10);
/// And this long after the page's own last word while the radio sends (it is asked for one each second, {"beat"}), between two sends as above: its
/// process may be gone with Dashboard still there. Longer than a page that is only busy stands still.
const PAGE_SILENT: Duration = Duration::from_secs(5);

/// What the page may send on the cable: all that the app's window may, but the encryption keys and what writes the firmware.
fn near_rule(ty: u8, p: &[u8]) -> bool {
    match ty {
        t::SUBSCRIBE => p.len() == 4 && (1..=STREAM_IQ).contains(&p[0]),
        t::CONTROL => p.len() == 1,
        _ => !KEYS.contains(&ty) && !UPDATES.contains(&ty),
    }
}
/// Starts something that goes on sending by itself (2 of SWEEP only asks for the curve).
fn begins(ty: u8, p: &[u8]) -> bool {
    matches!(ty, t::FT8_SEND | t::JS8_SEND | t::SSTV_SEND | t::WSPR_CTL | t::TEXT_SEND | t::TUNER_CTL | t::SWEEP) && !is_stop(ty, p) && (ty, p) != (t::SWEEP, &[2])
}
/// A change that can move the radio, so that Dashboard takes the move for the page's: STATE_SET, KEY, CHAN_SET (the channel in
/// use), FT8_CTL, JS8_CTL, VFO_CTL, SCAN_CTL, SAT_CTL and the rows (Mode among them).
fn moves(ty: u8) -> bool {
    matches!(ty, t::STATE_SET | t::KEY | 0x6C | 0x91 | 0x9D | 0xA3 | t::SCAN_CTL | t::SAT_CTL | t::SET_STEP | t::SET_VALUE | 0x89)
}

/// The page's own key-up. `press`: the touch that holds it, a finger's or the mouse's, which Dashboard's screen repeats.
struct Hold {
    press: i64,
    until: Instant,
}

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
    row: Option<Wish>,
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
    /// The last touch in the page, as Dashboard's own screen tells it: its number, and whether the finger is there.
    press: Option<i64>,
    down: bool,
    touched: Option<Instant>,
    /// When it last said anything itself.
    said: Option<Instant>,
    beat: Option<Instant>,
    hold: Option<Hold>,
    /// The last touch that started a key-up, or was turned down for one: each touch starts one at the most, so a repeat that
    /// still comes, however late and from whichever page, starts nothing.
    used: i64,
    /// It started something that a tap starts, or pressed a key of the front panel, which can start any send.
    began: bool,
    keyed: bool,
}

impl Page {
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
    /// Its wish for the spectrum, a part of it or all.
    pub fn picture(&self) -> Option<Wish> { self.row.filter(|_| self.wishes().iter().any(|w| w.0 == STREAM_SPECTRUM)) }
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
            return (!near_rule(ty, p)).then_some((ERR_LINK_REFUSED, why::NOT_FOR_REMOTES));
        }
        if ty == t::SUBSCRIBE && p.len() == 4 && p[0] == STREAM_IQ && self.fine() {
            return None;
        }
        remote_rule(false, Level::Tune, ty, p)
    }
    /// On this computer's own cable, and not held to listening: the page has the rights of the app's window there.
    pub fn whole(&self) -> bool { !self.listen && !self.set.home }
    /// The page sends, or started a send that may still run.
    pub fn page_on(&self) -> bool { self.page.hold.is_some() || self.page.began || self.page.keyed }
    /// What is sent now is the page's, as far as the hub knows: for the word `by` alone, never for an end.
    pub fn page_runs(&self) -> bool { self.page_holds() || self.up.as_ref().zip(self.page.own).map_or(false, |(u, own)| u.road.hub.runs(own)) }
    pub fn page_holds(&self) -> bool { self.page.hold.is_some() }
    /// When its key-up ends if nothing more comes.
    pub fn page_until(&self) -> Option<Instant> { self.page.hold.as_ref().map(|h| h.until) }
    /// The radio is off.
    pub fn page_off(&mut self) {
        if self.page.hold.take().is_some() {
            // the radio takes no PTT on before a PTT off then (main.rs, off_first), and the page, told that it is off, sends none
            self.page_sends(t::PTT, self.page.last.wrapping_add(128), &[0]);
        }
    }
    /// A touch in the page, by Dashboard's own screen: `press` goes up with each, and the last comes again every 250 ms while the
    /// finger stays. A key-up that a finger holds ends with it, whatever the page itself says. `own`: the screen's own word, and not
    /// the last touch beside what the page sent: that is the page's doing, lengthens nothing, and is no finger for `touched_now`.
    fn finger(&mut self, press: i64, down: bool, own: bool) {
        // a tap is often over when its message is made; the first number heard may be an old one
        if own && press > 0 && (down || self.page.down || self.page.press.map_or(false, |p| press > p)) {
            self.page.touched = Some(Instant::now());
        }
        (self.page.press, self.page.down) = (Some(press), down);
        if let Some(h) = self.page.hold.as_mut() {
            if down && h.press == press {
                if own {
                    h.until = Instant::now() + HOLD;
                }
            } else {
                self.page_unkey("released");
            }
        }
    }
    /// PTT from the page. On starts something only while Dashboard says that a finger, or the mouse's button, is down in the page,
    /// and once for each press: the page's own word that it is held counts for nothing, a key of the keyboard neither.
    fn page_ptt(&mut self, f: &Frame) {
        let now = Instant::now();
        if f.payload.first().map_or(true, |on| *on == 0) {
            self.page.hold = None;
            self.unkey("stop"); // Dashboard's own Hold to talk: its repeats would key the radio again
            return self.page_sends(t::PTT, f.seq, &f.payload);
        }
        if self.page.hold.is_none() { // else a repeat, which lengthens nothing here: `finger` does
            let Some(press) = self.page.press.filter(|p| self.page.down && *p > self.page.used) else {
                return self.page_tell(t::PTT_STATE, f.seq, &[0, 0, 0]);
            };
            self.page.used = press;
            if self.key.is_some() {
                return self.page_no(t::PTT, f.seq, ERR_BUSY, why::SENDING);
            }
            self.word = None;
            // as at Dashboard's own press (main.rs): with the next press alone, and never while something else sends
            if self.off_first && !self.now().map_or(false, |n| n.sending) {
                self.off_first = false;
                self.page_sends(t::PTT, f.seq.wrapping_add(128), &[0]);
            }
            self.page.hold = Some(Hold { press, until: now + HOLD });
        }
        self.page_sends(t::PTT, f.seq, &f.payload);
    }
    /// The page's key-up ends here, for `why`.
    pub fn page_unkey(&mut self, why: &'static str) {
        if self.page.hold.take().is_some() {
            self.word = Some(why);
            self.page_sends(t::PTT, self.page.last.wrapping_add(128), &[0]);
        }
    }
    /// Ends all that the page started: its key-up; the tune and the sends, which the hub knows and ends as for a client that
    /// goes; and after a key of the front panel every send there is, as nobody can tell what it started.
    pub fn page_ends(&mut self, why: &'static str) {
        self.page_unkey(why);
        if !self.page.began && !self.page.keyed {
            return;
        }
        if self.now().map_or(false, |n| n.sending) {
            self.word = Some(why);
        }
        if std::mem::take(&mut self.page.began) {
            self.page_sends(t::BYE, self.page.last.wrapping_add(128), &[]);
        }
        if std::mem::take(&mut self.page.keyed) {
            self.all_stops();
        }
    }
    /// Its key-up ends a second after the last sign of the finger, and all else when Dashboard has fallen silent.
    pub fn page_tick(&mut self, now: Instant) {
        if self.page.hold.as_ref().map_or(false, |h| now >= h.until) {
            self.page_unkey("no-repeat");
        }
        let silent = now.saturating_duration_since(self.heard);
        let sends = self.on_since.map_or(false, |a| now.saturating_duration_since(a) >= SILENCE);
        if self.page_on() && self.page.beat.map_or(true, |a| now.saturating_duration_since(a) >= Duration::from_secs(1)) {
            self.page.beat = Some(now);
            self.tell(json!({"type": "page", "data": {"beat": true}}));
        }
        let mute = self.page.said.map_or(Duration::ZERO, |a| now.saturating_duration_since(a));
        if self.page_on() && (silent.max(mute) >= SILENCE_BETWEEN || sends && (silent >= SILENCE || mute >= PAGE_SILENT)) {
            self.page_ends("no-repeat");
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
        u.road.hub.share(true); // it asks for the rows that could send by themselves: an update waits for them (firmware.rs, in_way)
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
            self.finger(press, down, m.get("data").is_none());
        }
        if let Some(on) = m.get("shown").and_then(Value::as_bool) {
            self.page.away = !on;
            if !on {
                self.page_unkey("released"); // Dashboard shows another page: no finger is on this one
            }
            self.page_turns();
        }
        if m.get("data").is_some() {
            self.page.said = Some(Instant::now());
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
                    self.page_ends("released"); // the page before this one is gone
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
        if let Some(r) = self.firm_radio().filter(|_| self.firm_can()) {
            v["writes"] = true.into(); // the radio's firmware, over this cable (firmware.rs)
            v["model"] = r.model.into();
            if r.updater() {
                v["waits"] = true.into(); // no firmware runs there: the page can't open, and writes one all the same
            }
        }
        self.page_flush(true);
        self.tell(json!({"type": "page", "data": v}));
    }
    /// The radio went.
    pub fn page_down(&mut self) {
        let old = std::mem::take(&mut self.page);
        self.page = Page { seen: old.seen, away: old.away, hidden: old.hidden, press: old.press, down: old.down, used: old.used, touched: old.touched, ..Default::default() };
        self.page_word();
    }

    fn page_frame(&mut self, f: Frame) {
        let p = &f.payload[..];
        self.page.last = f.seq;
        if let Some((code, detail)) = self.page_rule(f.ty, p) {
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
                self.page_ends("released");
                self.page_sends(t::BYE, f.seq, &[]);
                self.subscribe();
            }
            t::PING => self.page_tell(t::PONG, f.seq, p),
            t::PONG => {}
            t::SUBSCRIBE => {
                if p[0] == STREAM_SPECTRUM {
                    self.page.row = Wish::read(p);
                }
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
                if p[0] == 0 {
                    self.page_ends("released");
                }
                self.page_tell(t::ACCESS, f.seq, if p[0] != 0 { &[CONTROL, 0] } else { &[hub::LISTEN, hub::REASON_GIVEN_BACK] });
            }
            t::PTT if self.page.own.is_some() => self.page_ptt(&f),
            // off, which a paired device's list lets by alone: it stops whatever is sent, and it goes out between two sends too
            t::PTT => {
                if !sending {
                    self.page_tell(t::PTT_STATE, f.seq, &[0, 0, 0]);
                }
                self.stop(None)
            }
            _ if self.page.own.is_some() => {
                if !READS.contains(&f.ty) && !is_stop(f.ty, p) {
                    self.page.change = Some(f.seq);
                    if moves(f.ty) {
                        self.page.moved = Some(Instant::now());
                    }
                    self.page.began |= begins(f.ty, p);
                    self.page.keyed |= f.ty == t::KEY;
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
            if let Some(w) = a.get_mut(6..10) {
                w.iter_mut().zip(SHUT.to_le_bytes()).for_each(|(b, m)| *b &= !m);
            }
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
        let row = if f.ty == t::SPECTRUM { self.page.row.and_then(|w| fine::fit(&f.payload, &w)) } else { None };
        let b = hub::frame(f.ty, f.seq, row.as_ref().unwrap_or(&f.payload));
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

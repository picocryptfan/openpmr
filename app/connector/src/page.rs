//! Our own page (web/) inside Dashboard: the radio's protocol in the `data` of `page` messages, both ways ("Pages of your
//! own" in tools/radio-connector/design.md). A text is base64 of whole frames. An object is a word: from the page
//! {"open": true}, {"shown": true or false} and {"got": characters of these texts since {"up"}}, to it {"up": true, "home"}, {"up": false, "why"} and {"say"}.
//!
//! The page is no client of the hub: it speaks through the connector's own one, so that it and Dashboard's Radio page
//! share one line, one control and one set of streams, and Hold to talk stays Dashboard's alone. `page_rule` is the one
//! place where a frame of the page is let on: the list for paired devices, on the cable too, with no sending. What it is
//! told is what a paired device is told (`remote::told`).
use super::*;
use hub::{remote_rule, why, ERR_BAD_VALUE};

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
    /// Characters sent to it since {"up"}, and those it has said it got.
    sent: u64,
    got: u64,
}

impl Page {
    /// The streams it wants now.
    pub fn wishes(&self) -> Vec<(u8, u8, u16)> {
        if !self.open || self.away || self.hidden {
            return Vec::new();
        }
        self.streams.iter().map(|(s, (rate, points))| (*s, *rate, *points)).collect()
    }
}

fn unbase64(s: &str) -> Option<Vec<u8>> {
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
        if ty == t::SUBSCRIBE && p.len() == 4 && p[0] == STREAM_IQ && self.fine() {
            return None;
        }
        remote_rule(false, Level::Tune, ty, p)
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
        let v = if self.page.open {
            json!({"up": true, "home": self.set.home})
        } else if self.now().is_some() {
            json!({"up": false, "why": ""}) // it may open at once
        } else {
            json!({"up": false, "why": if self.why.is_empty() { "The radio is being looked for." } else { &self.why }})
        };
        self.page_flush(true);
        self.tell(json!({"type": "page", "data": v}));
    }
    /// The radio went.
    pub fn page_down(&mut self) {
        let old = std::mem::take(&mut self.page);
        self.page = Page { seen: old.seen, away: old.away, hidden: old.hidden, ..Default::default() };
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
            }
            t::BYE => {
                self.page.streams.clear();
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
                self.page_tell(t::ACCESS, f.seq, if p[0] != 0 { &[CONTROL, 0] } else { &[hub::LISTEN, hub::REASON_GIVEN_BACK] });
            }
            // off, which `page_rule` lets by alone: it stops whatever is sent
            t::PTT if sending => self.stop(None),
            t::PTT => self.page_tell(t::PTT_STATE, f.seq, &[0, 0, 0]),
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
    /// A change of the page's that got no answer from the radio, and why, in words.
    pub fn page_refused(&mut self, ty: u8, seq: u8, why: &str) {
        self.page_no(ty, seq, ERR_BUSY, 0);
        self.page_flush(true);
        self.tell(json!({"type": "page", "data": {"say": why}}));
        if why == LISTENS {
            self.page.control = false;
            self.page_tell(t::ACCESS, self.page.last.wrapping_add(128), &[hub::LISTEN, 0]);
        }
    }

    /// A frame of the radio's, for the page: an answer to its own request, or what a paired device is told anyway.
    pub fn page_hears(&mut self, f: &Frame) {
        if !self.page.open {
            return;
        }
        let p = &f.payload[..];
        let stream = match f.ty {
            t::METERS | t::TX_STATE => 2,
            t::SPECTRUM => 3,
            t::TEXT => 4,
            t::AUDIO => STREAM_AUDIO,
            t::IQ => STREAM_IQ,
            // answered by this program
            t::HELLO_ACK | t::PONG | t::PING | t::ACCESS | t::SUBSCRIBED => return,
            _ => 0,
        };
        if stream != 0 {
            if self.page.away || self.page.hidden || !self.page.streams.contains_key(&stream) {
                return;
            }
            let b = hub::frame(f.ty, f.seq, p);
            let to = match f.ty {
                t::TEXT | t::TX_STATE => return self.page.words.extend_from_slice(&b),
                t::AUDIO => &mut self.page.sound,
                _ => &mut self.page.pictures,
            };
            to.extend_from_slice(&b);
            self.page.since.get_or_insert_with(Instant::now);
            if self.page.sound.len().max(self.page.pictures.len()) > MOST {
                self.page_flush(true);
            }
            return;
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

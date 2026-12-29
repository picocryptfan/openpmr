//! The radio's link in the app: the hub (docs/reports/app-hub.md). It owns the serial port; the page, the rigctld
//! server and later remote clients are its clients. It lends the radio's control to one holder at a time, passes PTT
//! repeats through and sends PTT off when the keyed client goes or its repeats stop for 1 s, keeps the session open
//! with its own PING every 2 s, and ends every client's control when the radio ends the app's (ACCESS reason 6). It
//! adds no TX path: every frame it sends the radio is a client's, or PING, PONG, PTT off, a tune's or a send's stop, the
//! receive audio's stop or BYE. It keeps who listens to the radio's receive audio: only they get its frames, and the last one's
//! going turns it off.

use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::io::Write;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{mpsc, Arc, Mutex, MutexGuard};
use std::time::{Duration, Instant};

use crate::rigctld::{Answer, Link, LinkErr, Op, SetFields};

pub const SYNC0: u8 = 0xC3;
pub const SYNC1: u8 = 0x5A;
pub const HEADER: usize = 6;
pub const PAYLOAD_MAX: usize = 1024;
/// A partial frame older than this is dropped, as the radio's decoder does (oproto.js IDLE_MS).
const IDLE: Duration = Duration::from_millis(500);

/// Frame types (web/oproto.js `T`, docs/protocol.md).
pub mod t {
    pub const HELLO: u8 = 0x01;
    pub const HELLO_ACK: u8 = 0x02;
    pub const BYE: u8 = 0x03;
    pub const PING: u8 = 0x04;
    pub const PONG: u8 = 0x05;
    pub const ERROR: u8 = 0x06;
    pub const CONTROL: u8 = 0x10;
    pub const ACCESS: u8 = 0x11;
    pub const STATE_GET: u8 = 0x20;
    pub const STATE: u8 = 0x21;
    pub const STATE_SET: u8 = 0x22;
    pub const METERS: u8 = 0x23;
    pub const SUBSCRIBE: u8 = 0x24;
    pub const SUBSCRIBED: u8 = 0x25;
    pub const PTT: u8 = 0x30;
    pub const KEY: u8 = 0x32;
    pub const PTT_STATE: u8 = 0x31;
    pub const TX_STATE: u8 = 0x34;
    pub const SPECTRUM: u8 = 0x40;
    pub const TEXT_SEND: u8 = 0x51;
    pub const TEXT_STATE: u8 = 0x52;
    pub const TEXT_STATE_GET: u8 = 0x53;
    pub const AUDIO: u8 = 0x70;
    pub const MEM_GET: u8 = 0x60;
    pub const CHAN_INFO_GET: u8 = 0x63;
    pub const CHAN_READ: u8 = 0x65;
    pub const LOG_GET: u8 = 0x68;
    pub const MENU_READ: u8 = 0x80;
    pub const SET_GET: u8 = 0x83;
    pub const SETTING: u8 = 0x84;
    pub const SET_STEP: u8 = 0x85;
    pub const SET_VALUE: u8 = 0x86;
    pub const SET_DESC: u8 = 0x87;
    pub const FT8_SEND: u8 = 0x96;
    pub const FT8_TX: u8 = 0x97;
    pub const JS8_SEND: u8 = 0x9E;
    pub const JS8_TX: u8 = 0x9F;
    pub const SAT_CTL: u8 = 0xAD;
    pub const SSTV_SEND: u8 = 0xB1;
    pub const SSTV_TX: u8 = 0xB3;
    pub const UPDATE_GET: u8 = 0xBF;
    pub const DIAG_GET: u8 = 0xD0;
    pub const TUNER_STATE: u8 = 0xA8;
    pub const TUNER_CTL: u8 = 0xD7;
    pub const SCAN_CTL: u8 = 0xD8;
    pub const SCAN_STATE: u8 = 0xD9;
    pub const WSPR_CTL: u8 = 0xDA;
    pub const WSPR_STATE: u8 = 0xDB;
    pub const RESTART: u8 = 0xD2;
    pub const PEEK: u8 = 0xD3;
    pub const SCREEN_GET: u8 = 0xD5;
}

pub const LISTEN: u8 = 0;
pub const CONTROL: u8 = 2;
/// ACCESS reasons (oproto.js ACCESS_REASONS).
pub const REASON_OTHER: u8 = 3;
pub const REASON_DROPPED: u8 = 4;
pub const REASON_GIVEN_BACK: u8 = 5;
pub const REASON_TAKEN_BACK: u8 = 6;
/// ERROR's listen-only code.
pub const ERR_LISTEN_ONLY: u8 = 4;
/// ERROR's busy code: a backup holds the receive audio.
pub const ERR_BUSY: u8 = 7;
/// SUBSCRIBE's stream 5, the radio's receive audio.
pub const STREAM_AUDIO: u8 = 5;
/// ERROR's not-on-this-link code; detail 1: RESTART is for a client near the radio (USB or Bluetooth), never one relayed.
pub const ERR_LINK_REFUSED: u8 = 15;
pub const WHY_NOT_NEAR: u8 = 1;
/// Detail 2: PEEK and SCREEN_GET, a development image's RAM and screen, are for a program on this computer's own cable.
pub const WHY_NOT_USB: u8 = 2;

pub const PING_EVERY: Duration = Duration::from_millis(2000);
pub const PTT_LAPSE: Duration = Duration::from_millis(1000);
pub const PTT_REPEAT: Duration = Duration::from_millis(250);
/// Sound still coming in for nobody: its stop goes out again, this long after the last one.
const HUSH_AGAIN: Duration = Duration::from_millis(1000);
const ROUTE_AGE: Duration = Duration::from_secs(5);
const REPLY_WAIT: Duration = Duration::from_millis(1000);
/// What HubLink waits for; the rest (METERS, SPECTRUM, PONG) never reaches its queue.
const LINK_READS: &[u8] = &[t::STATE, t::SETTING, t::PTT_STATE, t::ERROR];
/// HubLink's queue: frames past it are dropped, so an idle client can't grow it (each request drains it first).
const LINK_QUEUE: usize = 64;

/// What a client without the lend may send: reads, and the session's own frames. A stop too (`is_stop`).
const READS: &[u8] = &[
    t::HELLO, t::BYE, t::PING, t::PONG, t::CONTROL, t::STATE_GET, t::SET_GET, t::MENU_READ, t::MEM_GET,
    t::CHAN_INFO_GET, t::CHAN_READ, t::LOG_GET, t::TEXT_STATE_GET, t::SET_DESC, t::UPDATE_GET,
];
/// Messages whose first byte 0 is a stop: any client may send that, with no lend, as the radio takes it from any link.
/// The radio's own list (`oproto_needs_control`): hub_tests.rs reads both.
const STOPS: &[u8] = &[t::PTT, t::TUNER_CTL, t::SCAN_CTL, t::SAT_CTL, t::FT8_SEND, t::JS8_SEND, t::SSTV_SEND, t::WSPR_CTL];
/// JS8_SEND's action for the automatic replies, and TEXT_SEND's clear flag (docs/protocol.md).
const JS8_AUTO: u8 = 4;
const TEXT_CLEAR: u8 = 2;
/// Answers that are also state for everyone: the asker gets its own sequence number back, every other client the frame
/// too. A push whose sequence number happens to match an old request so still reaches every page (a tune's end). A
/// SUBSCRIBED here is any stream's but the receive audio, which `subscribed` answers.
const ANSWER_ALL: &[u8] = &[t::TUNER_STATE, t::SCAN_STATE, t::WSPR_STATE, t::SUBSCRIBED];
/// Radio frames every client gets whatever their sequence number. AUDIO goes to those who asked (`listens`).
const TO_ALL: &[u8] = &[t::METERS, t::TX_STATE, t::SPECTRUM, t::PTT_STATE, t::PONG];

/// The frame only stops something: a first byte 0 of `STOPS`, or a text's plain clear for one of its five targets.
fn is_stop(ty: u8, p: &[u8]) -> bool {
    if ty == t::TEXT_SEND {
        return matches!(p, [1..=5, TEXT_CLEAR]);
    }
    STOPS.contains(&ty) && p.first().copied().unwrap_or(0) == 0
}

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

/// CRC-16/CCITT-FALSE over the length, type, sequence and payload (oproto.js crc16).
pub fn crc16(b: &[u8]) -> u16 {
    let mut crc: u16 = 0xFFFF;
    for &x in b {
        crc ^= (x as u16) << 8;
        for _ in 0..8 {
            crc = if crc & 0x8000 != 0 { (crc << 1) ^ 0x1021 } else { crc << 1 };
        }
    }
    crc
}

/// One frame's bytes.
pub fn frame(ty: u8, seq: u8, payload: &[u8]) -> Vec<u8> {
    let n = payload.len().min(PAYLOAD_MAX);
    let mut out = vec![SYNC0, SYNC1, (n & 0xFF) as u8, (n >> 8) as u8, ty, seq];
    out.extend_from_slice(&payload[..n]);
    let crc = crc16(&out[2..]);
    out.push((crc & 0xFF) as u8);
    out.push((crc >> 8) as u8);
    out
}

#[derive(Clone, Debug, PartialEq)]
pub struct Frame {
    pub ty: u8,
    pub seq: u8,
    pub payload: Vec<u8>,
}

/// Bytes in, frames out, as oproto.js's Decoder: resyncs on a bad length or CRC, drops a partial frame left idle.
#[derive(Default)]
pub struct Decoder {
    buf: Vec<u8>,
    last: Option<Instant>,
}

impl Decoder {
    pub fn feed(&mut self, data: &[u8], now: Instant) -> Vec<Frame> {
        let mut out = Vec::new();
        for &byte in data {
            if !self.buf.is_empty() && self.last.map_or(false, |l| now.saturating_duration_since(l) >= IDLE) {
                self.buf.clear();
            }
            self.last = Some(now);
            if self.buf.is_empty() && byte != SYNC0 {
                continue;
            }
            self.buf.push(byte);
            loop {
                let b = &self.buf;
                if b.is_empty() {
                    break;
                }
                let bad = if b[0] != SYNC0 || (b.len() >= 2 && b[1] != SYNC1) {
                    true
                } else if b.len() < 4 {
                    break;
                } else {
                    let n = b[2] as usize | (b[3] as usize) << 8;
                    if n > PAYLOAD_MAX {
                        true
                    } else if b.len() < n + HEADER + 2 {
                        break;
                    } else if crc16(&b[2..HEADER + n]) != (b[HEADER + n] as u16 | (b[HEADER + n + 1] as u16) << 8) {
                        true
                    } else {
                        out.push(Frame { ty: b[4], seq: b[5], payload: b[HEADER..HEADER + n].to_vec() });
                        self.buf.drain(..n + HEADER + 2);
                        continue;
                    }
                };
                if bad {
                    let i = self.buf[1..].iter().position(|&x| x == SYNC0).map_or(self.buf.len(), |p| p + 1);
                    self.buf.drain(..i);
                }
            }
        }
        out
    }
}

/// Who a client is: the person at the computer (the page, rigctld) or a remote one (job 8 adds them).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Role {
    Local,
    Remote,
}

/// Who holds the radio's control in the hub.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Holder {
    Local,
    Remote(u32),
}

/// What the hub hands a client: a frame's bytes, or the link's end.
#[derive(Debug)]
pub enum Delivery {
    Bytes(Vec<u8>),
    Lost(String),
}

/// A client's receiver. False: the client is gone, and the hub drops it. It must never call the hub.
pub type Sink = Box<dyn Fn(Delivery) -> bool + Send + Sync>;
/// The role hook: an ERROR code refuses the frame. Job 9 fills it (guests; power-off from any remote).
pub type Policy = Box<dyn Fn(Role, u8, &[u8]) -> Option<u8> + Send + Sync>;
/// The port's write; false when it failed.
pub type Writer = Box<dyn FnMut(&[u8]) -> bool + Send>;
pub type Clock = Arc<dyn Fn() -> Instant + Send + Sync>;

/// The settings rows that make the radio transmit by itself, or let something else key it, after the lend that turned
/// them on is over: CW beacon, APRS beacon, KISS TNC, VOX, PTT by USB RTS. hub_tests.rs reads the settings table for them.
pub const STARTS_TX: &[u16] = &[4127, 16928, 16932, 16890, 16793];
/// The rows that keep the radio from transmitting, or hold where and how hard: TX lock, TX range, Watt protection.
pub const HOLDS_TX: &[u16] = &[16553, 16874, 17057];
/// The rows that let something else control the radio, or stop it: RS-232 CAT, USB control. One set by a guest would outlast
/// its lend, and one turned off could shut the page's own way in.
pub const LETS_IN: &[u16] = &[16822, 17201];
/// The policy: a guest presses none of the radio's keys (they reach every menu, and start sends that belong to no link)
/// and sets none of `STARTS_TX`, `HOLDS_TX` and `LETS_IN`, on or off: those are the page's.
pub fn guests(role: Role, ty: u8, p: &[u8]) -> Option<u8> {
    let kept = |id: u16| STARTS_TX.contains(&id) || HOLDS_TX.contains(&id) || LETS_IN.contains(&id);
    let row = || matches!(p, [lo, hi, ..] if kept(u16::from_le_bytes([*lo, *hi])));
    let no = role == Role::Remote && (ty == t::KEY || (matches!(ty, t::SET_VALUE | t::SET_STEP) && row()));
    no.then_some(ERR_LINK_REFUSED)
}
/// Nothing is refused by role (the tests).
#[cfg(test)]
pub fn allow_all(_: Role, _: u8, _: &[u8]) -> Option<u8> { None }

struct Client {
    role: Role,
    sink: Sink,
    dec: Decoder,
}

/// The radio's receive audio, as it last said for those who listen.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Sound {
    Off,
    /// SUBSCRIBED's rate.
    On(u8),
    /// A flash backup holds it; the radio says when it goes on.
    Paused,
}

/// A client's request on its way: whose, its own sequence number, when, and whether it asks about the receive audio.
#[derive(Clone, Copy)]
struct Route {
    id: u32,
    seq: u8,
    at: Instant,
    audio: bool,
}

/// What a client can start that goes on sending by itself; the text's with its target (CW, RTTY, PSK, Olivia, Hell).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Kind {
    Ft8,
    Js8,
    /// JS8's automatic replies: no run, but the radio answers others until they are off.
    Js8Auto,
    Sstv,
    /// The radio's WSPR beacons, for hours.
    Wspr,
    Text(u8),
}

impl Kind {
    /// What a client's frame starts, None for a stop and for everything else.
    fn started(ty: u8, p: &[u8]) -> Option<Kind> {
        let first = p.first().copied().unwrap_or(0);
        match ty {
            t::FT8_SEND if first != 0 => Some(Kind::Ft8),
            t::JS8_SEND if first == JS8_AUTO => Some(Kind::Js8Auto),
            t::JS8_SEND if first != 0 => Some(Kind::Js8),
            t::SSTV_SEND if first != 0 => Some(Kind::Sstv),
            t::WSPR_CTL if first != 0 => Some(Kind::Wspr),
            t::TEXT_SEND if p.get(1..) != Some(&[TEXT_CLEAR]) => Some(Kind::Text(first)),
            _ => None,
        }
    }
    fn stop(self) -> (u8, Vec<u8>) {
        match self {
            Kind::Ft8 => (t::FT8_SEND, vec![0, 0, 0, 0]),
            Kind::Js8 => (t::JS8_SEND, vec![0, 0, 0]),
            Kind::Js8Auto => (t::JS8_SEND, vec![JS8_AUTO, 0, 0]),
            Kind::Sstv => (t::SSTV_SEND, vec![0, 0]),
            Kind::Wspr => (t::WSPR_CTL, vec![0; 7]),
            Kind::Text(target) => (t::TEXT_SEND, vec![target, TEXT_CLEAR]),
        }
    }
    /// The radio's message that answers it.
    fn answer(self) -> u8 {
        match self {
            Kind::Ft8 => t::FT8_TX,
            Kind::Js8 | Kind::Js8Auto => t::JS8_TX,
            Kind::Sstv => t::SSTV_TX,
            Kind::Wspr => t::WSPR_STATE,
            Kind::Text(_) => t::TEXT_STATE,
        }
    }
}

/// A send a client started: its request's number, whether the radio has taken it, and for the automatic replies
/// whether it turned any on.
#[derive(Clone, Copy)]
struct Started {
    id: u32,
    what: Kind,
    seq: u8,
    taken: bool,
    on: bool,
    /// Its client's lend ended before the radio answered it, while another client's send of that kind ran.
    over: bool,
    /// When it went.
    at: Instant,
}

/// JS8_TX's automatic reply bits are all off (its flags, bits 1 to 7).
fn replies_none(p: &[u8]) -> bool { p.get(4).map_or(false, |f| f >> 1 == 0) }
/// Refusals that say the radio has no automatic replies to turn off: unknown type, bad value, a receive-only image.
const NO_REPLIES: &[u8] = &[1, 3, 14];

struct Inner {
    clients: BTreeMap<u32, Client>,
    next: u32,
    seq: u8,
    routes: HashMap<u8, Route>,
    dec: Decoder,
    ack: Option<Vec<u8>>,
    access: u8,
    holder: Option<Holder>,
    keyed_by: Option<u32>,
    /// The client whose start the tune is, and whether the radio has said it runs: it ends with that client or its lend.
    tuned_by: Option<(u32, bool)>,
    /// The sends that end with their client's lend.
    sends: Vec<Started>,
    /// Automatic replies a client that lost its lend left on: their off is due until the radio's answer shows them off.
    replies_due: bool,
    /// The number of the last off the hub sent for them.
    replies_seq: Option<u8>,
    /// The page's last SUBSCRIBE of each stream, and the streams a guest has changed since.
    streams: BTreeMap<u8, Vec<u8>>,
    changed: BTreeSet<u8>,
    /// Who asked for the receive audio, each with the hub's number of its start while the radio has not answered it.
    listens: BTreeMap<u32, Option<u8>>,
    sound: Sound,
    /// The hub's own stop, not answered yet: its answer is nobody's.
    own_stop: Option<u8>,
    /// When the last stop of the receive audio went out, the hub's or a client's, or sound for nobody first came.
    hushed_at: Option<Instant>,
    ptt_at: Instant,
    on_air: bool,
    ping_at: Option<Instant>,
    meters: Option<(Vec<u8>, Instant)>,
    closed: bool,
    born: Instant,
    gone: Vec<u32>,
    write: Writer,
}

impl Inner {
    fn next_seq(&mut self) -> u8 {
        self.seq = self.seq.wrapping_add(1);
        if self.own_stop == Some(self.seq) {
            self.own_stop = None; // never answered, and the number is another request's now
        }
        if self.replies_seq == Some(self.seq) {
            self.replies_seq = None;
        }
        self.seq
    }
    fn to_radio(&mut self, ty: u8, seq: u8, payload: &[u8]) {
        if !self.closed {
            let b = frame(ty, seq, payload);
            (self.write)(&b);
        }
    }
    fn hub_send(&mut self, ty: u8, payload: &[u8]) {
        let s = self.next_seq();
        self.to_radio(ty, s, payload);
    }
    fn deliver(&mut self, id: u32, d: Delivery) {
        if let Some(c) = self.clients.get(&id) {
            if !(c.sink)(d) {
                self.gone.push(id);
            }
        }
    }
    fn reply(&mut self, id: u32, ty: u8, seq: u8, payload: &[u8]) { self.deliver(id, Delivery::Bytes(frame(ty, seq, payload))) }
    fn to_all(&mut self, bytes: &[u8]) {
        let ids: Vec<u32> = self.clients.keys().copied().collect();
        for id in ids {
            self.deliver(id, Delivery::Bytes(bytes.to_vec()));
        }
    }
    fn lend(&self, id: u32) -> bool {
        match self.clients.get(&id).map(|c| c.role) {
            Some(Role::Local) => !matches!(self.holder, Some(Holder::Remote(_))),
            Some(Role::Remote) => self.holder == Some(Holder::Remote(id)),
            None => false,
        }
    }
    fn unkey(&mut self) {
        if self.keyed_by.take().is_some() {
            self.hub_send(t::PTT, &[0]);
        }
    }
    /// `id` goes or gives its lend up: the tune and the sends it started are stopped. The radio's own, or another client's, run on.
    fn untune(&mut self, id: u32, now: Instant) {
        if self.tuned_by.map(|(c, _)| c) == Some(id) {
            self.tuned_by = None;
            self.hub_send(t::TUNER_CTL, &[0]);
        }
        self.unsend(Some(id), now);
    }
    /// The sends `id` started, or None every client's, are stopped. The radio takes the automatic replies' off only from
    /// a link in control, and it may be lost or refused: it stays due (`send_replies_off`).
    /// A start not answered yet, over another client's run of that kind, waits for its answer: refused, that run stands.
    fn unsend(&mut self, id: Option<u32>, now: Instant) {
        let others: Vec<Kind> = self.sends.iter().filter(|s| s.taken && s.on && Some(s.id) != id).map(|s| s.what).collect();
        for s in self.sends.iter_mut().filter(|s| Some(s.id) == id) {
            s.over = !s.taken && others.contains(&s.what);
        }
        let (go, keep): (Vec<Started>, Vec<Started>) = std::mem::take(&mut self.sends).into_iter().partition(|s| id.map_or(true, |i| s.id == i && !s.over));
        self.sends = keep;
        let mut done = Vec::new();
        for s in go {
            if s.on && !done.contains(&s.what) {
                done.push(s.what);
                self.stop_send(s.what, now);
            }
        }
    }
    /// The starts `unsend` left to their answer, which hasn't come in its time: stopped, as they may run.
    fn unsend_late(&mut self, now: Instant) {
        let late = |s: &Started| s.over && now.saturating_duration_since(s.at) >= REPLY_WAIT;
        while let Some(i) = self.sends.iter().position(late) {
            let s = self.sends.remove(i);
            if s.on {
                self.stop_send(s.what, now);
            }
        }
    }
    fn stop_send(&mut self, what: Kind, now: Instant) {
        if what == Kind::Js8Auto {
            self.replies_due = true;
            self.send_replies_off(now);
        } else {
            let (ty, p) = what.stop();
            self.hub_send(ty, &p);
        }
    }
    /// The automatic replies' off, while it is due: as the lend ends, with each PING and when control comes back, until
    /// JS8_TX shows them off. Not over a client's own start on its way, whose answer says whose they are.
    fn send_replies_off(&mut self, now: Instant) {
        let coming = |s: &Started| s.what == Kind::Js8Auto && !s.taken && now.saturating_duration_since(s.at) < REPLY_WAIT;
        if self.replies_due && self.access == CONTROL && !self.sends.iter().any(coming) {
            let (ty, p) = Kind::Js8Auto.stop();
            let s = self.next_seq();
            self.replies_seq = Some(s);
            self.to_radio(ty, s, &p);
        }
    }
    /// The radio gives the app control: automatic replies a client without the lend turned on before go off.
    fn replies_off(&mut self, now: Instant) {
        let last = self.replies_seq;
        let late: Vec<u32> = self.sends.iter().map(|s| s.id).filter(|&i| !self.lend(i)).collect();
        for id in late {
            self.unsend(Some(id), now);
        }
        if self.replies_seq == last {
            self.send_replies_off(now);
        }
    }
    /// A radio's frame about a client's send. Its answer to a start: that client's is the one now, whoever's ran before.
    /// A run over, by any frame since: nothing of it is left to stop. A refusal: the start before it still stands. A
    /// text's end is not told apart from its queue running empty while it still sounds, so it stays to be stopped.
    fn send_seen(&mut self, f: &Frame, now: Instant) {
        let first = f.payload.first().copied().unwrap_or(0);
        if f.ty == t::ERROR {
            let about = |s: &Started| s.seq == f.seq && f.payload.get(1) == Some(&s.what.stop().0);
            if let Some(i) = self.sends.iter().rposition(about) {
                self.sends.remove(i);
            }
            return;
        }
        let live = match f.ty {
            t::FT8_TX | t::JS8_TX | t::WSPR_STATE => first != 0,
            t::SSTV_TX => first == 1 || first == 2,
            t::TEXT_STATE => true,
            _ => return,
        };
        if f.ty == t::JS8_TX && replies_none(&f.payload) {
            self.sends.retain(|s| !(s.taken && s.what == Kind::Js8Auto)); // off, whoever's they were
            if self.replies_seq == Some(f.seq) {
                self.replies_due = false;
                self.replies_seq = None;
            }
        }
        let answered = |s: &Started| !s.taken && s.seq == f.seq && s.what.answer() == f.ty && (live || s.what == Kind::Js8Auto);
        if let Some(mut s) = self.sends.iter().position(answered).map(|i| self.sends.remove(i)) {
            self.sends.retain(|o| o.what != s.what);
            s.taken = true;
            if s.what == Kind::Js8Auto {
                self.replies_due = false; // one set for the radio: what this client asked for replaced what was left on
            }
            if s.on && s.over {
                self.stop_send(s.what, now);
            } else if s.on {
                self.sends.push(s);
            }
        }
        if !live {
            self.sends.retain(|s| !(s.taken && s.what != Kind::Js8Auto && s.what.answer() == f.ty));
        }
    }
    /// A lend is over: the streams its guest changed go back to what the page asked for, or off.
    fn lend_over(&mut self) {
        self.holder = None;
        for s in std::mem::take(&mut self.changed) {
            let p = self.streams.get(&s).cloned().unwrap_or_else(|| vec![s, 0, 0, 0]);
            self.hub_send(t::SUBSCRIBE, &p);
        }
    }
    fn detach(&mut self, id: u32, now: Instant) {
        if self.clients.remove(&id).is_some() {
            self.end_session(id, now);
        }
    }
    /// `id` goes, or says BYE and stays: its key-up, tune, sends and listening end, and a remote's hold.
    fn end_session(&mut self, id: u32, now: Instant) {
        if self.keyed_by == Some(id) {
            self.unkey();
        }
        self.untune(id, now);
        self.unlisten(id, now);
        if self.holder == Some(Holder::Remote(id)) {
            self.lend_over();
        }
    }
    /// `id` goes, or its session ends: the last listener's going turns the radio's audio off.
    fn unlisten(&mut self, id: u32, now: Instant) {
        if self.listens.remove(&id).is_some() && self.listens.is_empty() {
            self.sound = Sound::Off;
            self.hush(now);
        }
    }
    fn hush(&mut self, now: Instant) {
        let s = self.next_seq();
        self.own_stop = Some(s);
        self.hushed_at = Some(now);
        self.to_radio(t::SUBSCRIBE, s, &[STREAM_AUDIO, 0, 0, 0]);
    }
    /// SUBSCRIBE to the receive audio. A stop is the client's own; the radio sees it when nobody else listens. A start
    /// reaches the radio only when it isn't sending: a second SUBSCRIBE would empty its ring and cut the others' sound.
    /// The app's own page may always start it, as listening costs nobody anything; a remote client needs the lend.
    fn listen(&mut self, id: u32, role: Role, f: &Frame, now: Instant, policy: &Policy) {
        if f.payload.get(1).copied().unwrap_or(0) == 0 {
            self.listens.remove(&id);
            if self.listens.is_empty() {
                self.sound = Sound::Off;
                self.hushed_at = Some(now);
                self.forward(id, f, now);
            } else {
                self.reply(id, t::SUBSCRIBED, f.seq, &[STREAM_AUDIO, 0, 0, 0]);
            }
            return;
        }
        let refused = policy(role, f.ty, &f.payload).or(match self.sound {
            Sound::Paused => Some(ERR_BUSY),
            Sound::Off if role == Role::Remote && !self.lend(id) => Some(ERR_LISTEN_ONLY),
            _ => None,
        });
        if let Some(code) = refused {
            self.reply(id, t::ERROR, f.seq, &[code, f.ty, f.seq, 0]);
        } else if let Sound::On(rate) = self.sound {
            self.listens.insert(id, None);
            self.reply(id, t::SUBSCRIBED, f.seq, &[STREAM_AUDIO, rate, 0, 0]);
        } else {
            let s = self.forward(id, f, now);
            self.listens.insert(id, Some(s));
        }
    }
    /// SUBSCRIBED about the receive audio: the answer to one client's request (each has one, so its route ends here), or
    /// the radio's own word that a backup pauses it or that it goes on, for everyone who listens.
    fn subscribed(&mut self, f: &Frame) {
        let rate = f.payload.get(1).copied().unwrap_or(0);
        if self.own_stop == Some(f.seq) {
            self.own_stop = None;
        } else if let Some(r) = self.routes.get(&f.seq).copied().filter(|r| r.audio) {
            self.routes.remove(&f.seq);
            if self.listens.get(&r.id) == Some(&Some(f.seq)) {
                self.listens.insert(r.id, None);
                if rate == 0 {
                    self.listens.remove(&r.id); // this link doesn't carry it
                }
            }
            if self.listens.is_empty() {
                self.sound = Sound::Off;
            } else if rate != 0 {
                self.sound = Sound::On(rate);
            }
            self.reply(r.id, f.ty, r.seq, &f.payload);
        } else if !self.listens.is_empty() {
            self.sound = if rate != 0 { Sound::On(rate) } else { Sound::Paused };
            self.to_listeners(f);
        }
    }
    fn to_listeners(&mut self, f: &Frame) {
        let bytes = frame(f.ty, f.seq, &f.payload);
        for id in self.listens.keys().copied().collect::<Vec<_>>() {
            self.deliver(id, Delivery::Bytes(bytes.clone()));
        }
    }
    fn drop_gone(&mut self, now: Instant) {
        while let Some(id) = self.gone.pop() {
            self.detach(id, now);
        }
    }
    /// A client's frame to the radio, under the hub's own sequence number, which it returns.
    fn forward(&mut self, id: u32, f: &Frame, now: Instant) -> u8 {
        let s = self.next_seq();
        let audio = f.ty == t::SUBSCRIBE && f.payload.first() == Some(&STREAM_AUDIO);
        self.routes.insert(s, Route { id, seq: f.seq, at: now, audio });
        self.to_radio(f.ty, s, &f.payload);
        s
    }

    fn client_frame(&mut self, id: u32, f: Frame, now: Instant, policy: &Policy) {
        let role = match self.clients.get(&id) {
            Some(c) => c.role,
            None => return,
        };
        match f.ty {
            t::PING => self.reply(id, t::PONG, f.seq, &f.payload),
            t::BYE => self.end_session(id, now),
            t::PONG => {}
            t::SUBSCRIBE if f.payload.first() == Some(&STREAM_AUDIO) => self.listen(id, role, &f, now, policy),
            t::HELLO if role == Role::Remote && self.ack.is_some() => {
                self.unlisten(id, now); // a new session of its own: it asks again
                let mut ack = self.ack.clone().unwrap_or_default();
                if ack.len() > 10 {
                    ack[10] = if self.lend(id) && self.access == CONTROL { CONTROL } else { LISTEN };
                }
                self.reply(id, t::HELLO_ACK, f.seq, &ack);
            }
            t::CONTROL if f.payload.first().copied().unwrap_or(0) != 0 => {
                if let Some(code) = policy(role, f.ty, &f.payload) {
                    self.reply(id, t::ERROR, f.seq, &[code, f.ty, f.seq, 0]);
                    return;
                }
                let free = match role {
                    Role::Local => true,
                    Role::Remote => self.holder.is_none() || self.holder == Some(Holder::Remote(id)),
                };
                if !free {
                    self.reply(id, t::ACCESS, f.seq, &[LISTEN, REASON_OTHER]);
                    return;
                }
                if let Some(Holder::Remote(r)) = self.holder {
                    if r != id {
                        if self.keyed_by == Some(r) {
                            self.unkey();
                        }
                        self.untune(r, now);
                        self.lend_over();
                        self.reply(r, t::ACCESS, 0, &[LISTEN, REASON_OTHER]);
                    }
                }
                self.holder = Some(match role {
                    Role::Local => Holder::Local,
                    Role::Remote => Holder::Remote(id),
                });
                if self.access == CONTROL {
                    self.reply(id, t::ACCESS, f.seq, &[CONTROL, 0]);
                } else {
                    self.forward(id, &f, now);
                }
            }
            t::CONTROL => match role {
                Role::Local => {
                    self.unkey();
                    if let Some((c, _)) = self.tuned_by {
                        self.untune(c, now); // a guest's too: a CONTROL read in the same pass leaves the radio nothing to notice
                    }
                    self.unsend(None, now); // a guest's too: the app's control ends for everyone
                    self.lend_over();
                    self.forward(id, &f, now);
                    self.access = LISTEN; // so a CONTROL right after goes to the radio too, not answered from here
                }
                Role::Remote => {
                    if self.holder == Some(Holder::Remote(id)) {
                        if self.keyed_by == Some(id) {
                            self.unkey();
                        }
                        self.untune(id, now);
                        self.lend_over();
                    }
                    self.reply(id, t::ACCESS, f.seq, &[LISTEN, REASON_GIVEN_BACK]);
                }
            },
            ty => {
                if matches!(ty, t::RESTART | t::PEEK | t::SCREEN_GET) && role == Role::Remote {   // the radio sees this app's own link, not the guest behind it
                    let why = if ty == t::RESTART { WHY_NOT_NEAR } else { WHY_NOT_USB };
                    self.reply(id, t::ERROR, f.seq, &[ERR_LINK_REFUSED, ty, f.seq, why]);
                    return;
                }
                // DIAG_GET holds this unit's calibration words and exact TX frequency: the page's own read, a guest's only
                // with the lend and the policy's yes (review-358-2 L10). The streams are the radio's one set for every client.
                let read = READS.contains(&ty) || (matches!(ty, t::DIAG_GET | t::SUBSCRIBE) && role == Role::Local) || is_stop(ty, &f.payload);
                if !read {
                    if let Some(code) = policy(role, ty, &f.payload) {
                        self.reply(id, t::ERROR, f.seq, &[code, ty, f.seq, 0]);
                        return;
                    }
                    if !self.lend(id) {
                        self.reply(id, t::ERROR, f.seq, &[ERR_LISTEN_ONLY, ty, f.seq, 0]);
                        return;
                    }
                }
                if ty == t::PTT {
                    if f.payload.first().copied().unwrap_or(0) != 0 {
                        self.keyed_by = Some(id);
                        self.ptt_at = now;
                    } else {
                        self.keyed_by = None;
                    }
                }
                if ty == t::HELLO {
                    // The radio ends its session, control with it. What runs is stopped first: a CONTROL read in the
                    // same pass would leave the radio nothing to notice. A guest that had the lend is told.
                    self.unkey();
                    if let Some((c, _)) = self.tuned_by {
                        self.untune(c, now);
                    }
                    self.unsend(None, now);
                    if let Some(Holder::Remote(r)) = self.holder.take() {
                        self.reply(r, t::ACCESS, 0, &[LISTEN, REASON_DROPPED]);
                    }
                    self.access = LISTEN;
                    self.streams.clear();
                    self.changed.clear();
                    self.listens.clear(); // the radio's session starts over, with every stream off
                    self.sound = Sound::Off;
                }
                if ty == t::SUBSCRIBE {
                    let stream = f.payload.first().copied().unwrap_or(0);
                    if role == Role::Local {
                        self.changed.remove(&stream);
                        self.streams.insert(stream, f.payload.clone());
                    } else {
                        self.changed.insert(stream);
                    }
                }
                if ty == t::TUNER_CTL && !read && self.tuned_by.is_none() {
                    self.tuned_by = Some((id, false));
                }
                let seq = self.forward(id, &f, now);
                if let Some(what) = Kind::started(ty, &f.payload) {
                    let on = what != Kind::Js8Auto || f.payload.get(1) != Some(&0);
                    self.sends.retain(|s| s.taken || s.seq != seq); // a number come round: its answer was lost long ago
                    self.sends.push(Started { id, what, seq, taken: false, on, over: false, at: now });
                }
            }
        }
    }

    fn radio_frame(&mut self, f: Frame, now: Instant) {
        self.send_seen(&f, now);
        match f.ty {
            t::PING => {
                self.to_radio(t::PONG, f.seq, &f.payload);
                return;
            }
            t::AUDIO => {
                // Nobody listens and the radio sends on: it refused the last stop (a damaged frame that held many).
                if self.listens.is_empty() && self.ack.is_some() && now.saturating_duration_since(*self.hushed_at.get_or_insert(now)) >= HUSH_AGAIN {
                    self.hush(now);
                }
                self.to_listeners(&f);
                return;
            }
            t::ERROR if self.replies_seq == Some(f.seq) && f.payload.get(1) == Some(&t::JS8_SEND) => {
                self.replies_seq = None; // the hub asked: nobody's to hear, and it asks again
                if f.payload.first().map_or(false, |c| NO_REPLIES.contains(c)) {
                    self.replies_due = false;
                }
                return;
            }
            t::ERROR if self.own_stop == Some(f.seq) && f.payload.get(1) == Some(&t::SUBSCRIBE) => {
                self.own_stop = None; // the hub asked: nobody's to hear, and the next frame of sound asks again
                return;
            }
            t::SUBSCRIBED if f.payload.first() == Some(&STREAM_AUDIO) => {
                self.subscribed(&f);
                return;
            }
            t::HELLO_ACK => {
                self.access = f.payload.get(10).copied().unwrap_or(LISTEN);
                self.ack = Some(f.payload.clone());
                if self.access == CONTROL {
                    self.replies_off(now);
                }
            }
            // the answer to the page's give-back, which ended every lend as it went: one asked for since stands
            t::ACCESS if self.access == LISTEN && f.payload[..] == [LISTEN, REASON_GIVEN_BACK] => {
                self.to_all(&frame(f.ty, f.seq, &f.payload));
                return;
            }
            t::ACCESS => {
                self.access = f.payload.first().copied().unwrap_or(LISTEN);
                if self.access != CONTROL {
                    // The radio ended the app's control (reason 6: its operator took it back): every client's ends.
                    self.lend_over();
                    self.keyed_by = None;
                    self.sends.retain(|s| s.what == Kind::Js8Auto); // the radio ended the rest itself
                    self.to_all(&frame(f.ty, f.seq, &f.payload));
                    return;
                }
                self.replies_off(now);
            }
            t::PTT_STATE => {
                self.on_air = f.payload.first().copied().unwrap_or(0) != 0;
                if !self.on_air {
                    self.keyed_by = None;
                }
            }
            t::TUNER_STATE => {
                if let Some((c, ran)) = self.tuned_by {
                    let answer = self.routes.get(&f.seq).map(|r| r.id) == Some(c);
                    if f.payload.first() == Some(&2) {
                        self.tuned_by = Some((c, true));
                    } else if ran || answer {
                        self.tuned_by = None; // ended, or a stored match: no tune ran
                    }
                }
            }
            t::ERROR if f.payload.get(1) == Some(&t::TUNER_CTL) => {
                // refused: the starter's own request only, another client's bad stop leaves the tune its owner
                let to = self.routes.get(&f.seq).map(|r| r.id);
                if to.is_some() && to == self.tuned_by.map(|(c, _)| c) {
                    self.tuned_by = None;
                }
            }
            t::ERROR if f.payload.get(1) == Some(&t::SUBSCRIBE) => {
                // a start of the receive audio refused: that client doesn't listen
                let who = self.listens.iter().find(|(_, s)| **s == Some(f.seq)).map(|(id, _)| *id);
                match who {
                    Some(id) if self.sound == Sound::Off => {
                        self.listens.remove(&id);
                    }
                    Some(id) => self.unlisten(id, now), // the radio had taken another's start, whose client stopped since
                    None => {}
                }
            }
            t::METERS => self.meters = Some((f.payload.clone(), now)),
            _ => {}
        }
        let routed = if TO_ALL.contains(&f.ty) { None } else { self.routes.get(&f.seq).copied() };
        match routed {
            Some(Route { id, seq, .. }) if ANSWER_ALL.contains(&f.ty) => {
                let bytes = frame(f.ty, f.seq, &f.payload);
                for c in self.clients.keys().copied().collect::<Vec<_>>() {
                    if c == id {
                        self.reply(c, f.ty, seq, &f.payload);
                    } else {
                        self.deliver(c, Delivery::Bytes(bytes.clone()));
                    }
                }
            }
            Some(Route { id, seq, .. }) if self.clients.contains_key(&id) => {
                let mut p = f.payload;
                if f.ty == t::ACCESS && p.first() == Some(&CONTROL) && !self.lend(id) {
                    p = vec![LISTEN, REASON_OTHER]; // the page took it while this guest's request was on its way
                }
                if f.ty == t::ERROR && p.get(2) == Some(&f.seq) {
                    p[2] = seq; // about_seq: the client's own number, as the frame's (the one payload with one inside)
                }
                self.reply(id, f.ty, seq, &p)
            }
            Some(_) => {}
            None => self.to_all(&frame(f.ty, f.seq, &f.payload)),
        }
    }
}

/// The hub. Built by `hub_open` on the real port, or by tests on a fake radio.
pub struct Hub {
    inner: Mutex<Inner>,
    clock: Clock,
    policy: Policy,
    closer: Mutex<Option<Box<dyn FnOnce() + Send>>>,
}

impl Hub {
    pub fn new(write: Writer, clock: Clock, policy: Policy) -> Arc<Hub> {
        let now = clock();
        Arc::new(Hub {
            inner: Mutex::new(Inner {
                clients: BTreeMap::new(),
                next: 0,
                seq: 0,
                routes: HashMap::new(),
                dec: Decoder::default(),
                ack: None,
                access: LISTEN,
                holder: None,
                keyed_by: None,
                tuned_by: None,
                sends: Vec::new(),
                replies_due: false,
                replies_seq: None,
                streams: BTreeMap::new(),
                changed: BTreeSet::new(),
                listens: BTreeMap::new(),
                sound: Sound::Off,
                own_stop: None,
                hushed_at: None,
                ptt_at: now,
                on_air: false,
                ping_at: None,
                meters: None,
                closed: false,
                born: now,
                gone: Vec::new(),
                write,
            }),
            clock,
            policy,
            closer: Mutex::new(None),
        })
    }

    /// What `close` runs after its BYE: stop the reader, drop DTR and RTS.
    pub fn set_closer(&self, f: Box<dyn FnOnce() + Send>) { *lock(&self.closer) = Some(f); }

    pub fn attach(&self, role: Role, sink: Sink) -> u32 {
        let mut g = lock(&self.inner);
        g.next += 1;
        let id = g.next;
        g.clients.insert(id, Client { role, sink, dec: Decoder::default() });
        id
    }

    /// A client goes: PTT off at once if it was keyed, and a remote's hold ends.
    pub fn detach(&self, id: u32) {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        g.detach(id, now);
        g.drop_gone(now);
    }

    pub fn has_client(&self, id: u32) -> bool { lock(&self.inner).clients.contains_key(&id) }

    /// A client's bytes. False: no such client.
    pub fn from_client(&self, id: u32, bytes: &[u8]) -> bool {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        let frames = match g.clients.get_mut(&id) {
            Some(c) => c.dec.feed(bytes, now),
            None => return false,
        };
        for f in frames {
            g.client_frame(id, f, now, &self.policy);
        }
        g.drop_gone(now);
        true
    }

    /// The radio's bytes.
    pub fn from_radio(&self, bytes: &[u8]) {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        let frames = g.dec.feed(bytes, now);
        for f in frames {
            g.radio_frame(f, now);
        }
        g.drop_gone(now);
    }

    /// Every 50 ms or so: PING every 2 s once the session is open, PTT off when the keyed client's repeats stop.
    pub fn tick(&self) {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        g.routes.retain(|_, r| now.saturating_duration_since(r.at) < ROUTE_AGE);
        if g.keyed_by.is_some() && now.saturating_duration_since(g.ptt_at) >= PTT_LAPSE {
            g.unkey();
        }
        g.unsend_late(now);
        if g.ack.is_some() && !g.closed && g.ping_at.map_or(true, |p| now.saturating_duration_since(p) >= PING_EVERY) {
            g.ping_at = Some(now);
            let token = (now.saturating_duration_since(g.born).as_millis() as u32).to_le_bytes();
            g.hub_send(t::PING, &token);
            g.send_replies_off(now);
        }
        g.drop_gone(now);
    }

    /// The page closed the link: PTT off if keyed, a guest's sends stopped, BYE, every client told, then the port let go.
    pub fn close(&self) {
        {
            let now = (self.clock)();
            let mut g = lock(&self.inner);
            g.unkey();
            let guests: Vec<u32> = g.clients.iter().filter(|(_, c)| c.role == Role::Remote).map(|(id, _)| *id).collect();
            for id in guests {
                g.unsend(Some(id), now); // the BYE ends the runs, but in older firmware a guest's automatic replies stay on
            }
            if g.ack.is_some() {
                g.hub_send(t::BYE, &[]);
            }
            g.closed = true;
            let ids: Vec<u32> = g.clients.keys().copied().collect();
            for id in ids {
                g.deliver(id, Delivery::Lost("closed".into()));
            }
            g.clients.clear();
        }
        if let Some(f) = lock(&self.closer).take() {
            f();
        }
    }

    /// The port went: every client told.
    pub fn lost(&self, why: String) {
        let mut g = lock(&self.inner);
        g.closed = true;
        g.keyed_by = None;
        let ids: Vec<u32> = g.clients.keys().copied().collect();
        for id in ids {
            g.deliver(id, Delivery::Lost(why.clone()));
        }
        g.drop_gone((self.clock)());
    }

    pub fn session_open(&self) -> bool {
        let g = lock(&self.inner);
        g.ack.is_some() && !g.closed
    }
    /// The client may send frames that need control: the radio granted the app's and the hub lends it this client.
    pub fn has_control(&self, id: u32) -> bool {
        let g = lock(&self.inner);
        g.access == CONTROL && g.lend(id)
    }
    /// One repeat of the key-up this client holds: PTT on, as its own PTT frame. False, with nothing sent, once that
    /// key-up is over: the radio's PTT_STATE off, any client's unkey (the page's PTT 0 too), this client's control
    /// gone, or the hub closed or lost. Checked and sent under one lock, so no repeat goes after the unkey.
    pub fn repeat_ptt(&self, id: u32) -> bool {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        if g.closed || g.keyed_by != Some(id) || g.access != CONTROL || !g.lend(id) {
            return false;
        }
        g.client_frame(id, Frame { ty: t::PTT, seq: 0, payload: vec![1] }, now, &self.policy);
        g.drop_gone(now);
        g.keyed_by == Some(id)
    }
    pub fn holder(&self) -> Option<Holder> { lock(&self.inner).holder }
    pub fn on_air(&self) -> bool { lock(&self.inner).on_air }
    /// The latest METERS payload and its age.
    pub fn meters(&self) -> Option<(Vec<u8>, Duration)> {
        let now = (self.clock)();
        lock(&self.inner).meters.as_ref().map(|(m, at)| (m.clone(), now.saturating_duration_since(*at)))
    }
}

/// The app's hub, while the page has the radio's link open.
pub type Slot = Arc<Mutex<Option<Arc<Hub>>>>;

/// rigctld's link on the hub, as a `Local` client (the person at the computer runs both).
pub struct HubLink {
    slot: Slot,
    mine: Mutex<Option<Mine>>,
    wait: Duration,
}

struct Mine {
    hub: Arc<Hub>,
    id: u32,
    rx: mpsc::Receiver<Frame>,
    seq: u8,
    keep: Option<Arc<Mutex<bool>>>,
}

impl Mine {
    fn stop_keep(&mut self) {
        if let Some(k) = self.keep.take() {
            *lock(&k) = false; // a repeat being sent finishes first: none goes after the unkey
        }
    }
    fn send(&mut self, ty: u8, payload: &[u8]) -> u8 {
        self.seq = self.seq.wrapping_add(1);
        while self.rx.try_recv().is_ok() {}
        self.hub.from_client(self.id, &frame(ty, self.seq, payload));
        self.seq
    }
    /// One request and its reply, or the radio's ERROR about it, or a timeout.
    fn request(&mut self, ty: u8, payload: &[u8], reply: u8, wait: Duration) -> Result<Vec<u8>, LinkErr> {
        let seq = self.send(ty, payload);
        let end = Instant::now() + wait;
        loop {
            let left = end.saturating_duration_since(Instant::now());
            match self.rx.recv_timeout(left) {
                Ok(f) if f.ty == reply && f.seq == seq => return Ok(f.payload),
                Ok(f) if f.ty == t::ERROR && f.payload.len() >= 3 && f.payload[1] == ty && f.payload[2] == seq => {
                    return Err(LinkErr::Radio { code: f.payload[0] })
                }
                Ok(_) => {}
                Err(_) => return Err(LinkErr::Timeout),
            }
        }
    }
}

impl Drop for Mine {
    fn drop(&mut self) {
        self.stop_keep();
        self.hub.detach(self.id);
    }
}

fn state_answer(p: &[u8]) -> Result<Answer, LinkErr> {
    if p.len() < 14 {
        return Err(LinkErr::Radio { code: 2 });
    }
    let u32le = |i: usize| u32::from_le_bytes([p[i], p[i + 1], p[i + 2], p[i + 3]]);
    Ok(Answer {
        rx_hz: Some(u32le(0)),
        tx_hz: Some(u32le(4)),
        mode: Some(p[8]),
        flags: Some(p[9]),
        filter_hz: Some(u16::from_le_bytes([p[10], p[11]])),
        power_step: p.get(14).copied(),
        power_dw: Some(u16::from_le_bytes([p[12], p[13]])).filter(|&w| w > 0),
        drive_dw: (p.len() >= 25).then(|| u16::from_le_bytes([p[21], p[22]])).filter(|&w| w > 0), // watts-app; the band's most and the two limits after it are the page's
        ..Answer::default()
    })
}

/// STATE_SET's payload: the mask, then each field present in mask order (oproto.js SET_FIELDS).
pub fn state_set(f: &SetFields) -> Vec<u8> {
    let mut mask = 0u8;
    let mut out = vec![0u8];
    if let Some(v) = f.rx_hz {
        mask |= 0x01;
        out.extend_from_slice(&v.to_le_bytes());
    }
    if let Some(v) = f.tx_hz {
        mask |= 0x02;
        out.extend_from_slice(&v.to_le_bytes());
    }
    if let Some(v) = f.mode {
        mask |= 0x04;
        out.push(v);
    }
    if let Some(v) = f.filter_hz {
        mask |= 0x08;
        out.extend_from_slice(&v.to_le_bytes());
    }
    if let Some(v) = f.power_dw {
        mask |= 0x10;
        out.extend_from_slice(&v.to_le_bytes());
    }
    if let Some(v) = f.power_step {
        mask |= 0x20;
        out.push(v);
    }
    out[0] = mask;
    out
}

fn setting_value(p: &[u8]) -> Result<Answer, LinkErr> {
    if p.len() < 7 {
        return Err(LinkErr::Radio { code: 2 });
    }
    Ok(Answer { value: Some(i32::from_le_bytes([p[3], p[4], p[5], p[6]])), ..Answer::default() })
}

impl HubLink {
    pub fn new(slot: Slot, wait: Duration) -> HubLink { HubLink { slot, mine: Mutex::new(None), wait } }

    pub fn with_slot(slot: Slot) -> HubLink { HubLink::new(slot, REPLY_WAIT) }

    fn ptt_on(&self, m: &mut Mine) -> Result<Answer, LinkErr> {
        if m.hub.on_air() {
            return Ok(Answer { on: Some(true), ..Answer::default() }); // on the air already, from the page or the radio
        }
        m.send(t::PTT, &[1]);
        let end = Instant::now() + self.wait;
        loop {
            match m.rx.recv_timeout(end.saturating_duration_since(Instant::now())) {
                Ok(f) if f.ty == t::PTT_STATE && f.payload.first() == Some(&1) => break,
                Ok(f) if f.ty == t::PTT_STATE => {
                    return Err(LinkErr::Refused { reason: f.payload.get(1).copied().unwrap_or(0) })
                }
                Ok(f) if f.ty == t::ERROR && f.payload.get(1) == Some(&t::PTT) => {
                    return Err(LinkErr::Radio { code: f.payload[0] })
                }
                Ok(_) => {}
                Err(_) => {
                    m.send(t::PTT, &[0]);
                    return Err(LinkErr::Timeout);
                }
            }
        }
        // Keyed: PTT on every 250 ms until rigctld unkeys or the key-up ends (`Hub::repeat_ptt`), as the page's
        // PttKeepAlive does. One repeat at a time: one left from an earlier key-up stops first.
        m.stop_keep();
        let flag = Arc::new(Mutex::new(true));
        m.keep = Some(flag.clone());
        let (hub, id) = (m.hub.clone(), m.id);
        let _ = std::thread::Builder::new().name("hub-ptt".into()).spawn(move || loop {
            std::thread::sleep(PTT_REPEAT);
            let on = lock(&flag);
            if !*on || !hub.repeat_ptt(id) {
                break;
            }
        });
        Ok(Answer { on: Some(true), ..Answer::default() })
    }
}

impl Link for HubLink {
    fn call(&self, op: Op) -> Result<Answer, LinkErr> {
        let hub = lock(&self.slot).clone().ok_or(LinkErr::Link)?;
        let mut g = lock(&self.mine);
        if g.as_ref().map_or(true, |m| !Arc::ptr_eq(&m.hub, &hub)) {
            let (tx, rx) = mpsc::sync_channel(LINK_QUEUE);
            let sink: Sink = Box::new(move |d| match d {
                Delivery::Bytes(b) => {
                    let mut dec = Decoder::default();
                    dec.feed(&b, Instant::now())
                        .into_iter()
                        .filter(|f| LINK_READS.contains(&f.ty))
                        .all(|f| !matches!(tx.try_send(f), Err(mpsc::TrySendError::Disconnected(_))))
                }
                Delivery::Lost(_) => true,
            });
            let id = hub.attach(Role::Local, sink);
            *g = Some(Mine { hub: hub.clone(), id, rx, seq: 0, keep: None });
        }
        let m = g.as_mut().ok_or(LinkErr::Link)?;
        if !hub.session_open() {
            m.stop_keep();
            return Err(LinkErr::Link);
        }
        let needs = matches!(op, Op::SetState { .. } | Op::SetSetting { .. } | Op::Ptt { on: true });
        if needs && !hub.has_control(m.id) {
            return Err(LinkErr::Control);
        }
        match op {
            Op::State => state_answer(&m.request(t::STATE_GET, &[], t::STATE, self.wait)?),
            Op::SetState { fields } => state_answer(&m.request(t::STATE_SET, &state_set(&fields), t::STATE, self.wait)?),
            Op::Meters => Ok(match hub.meters() {
                Some((p, age)) if p.len() >= 6 => Answer {
                    signal_dbm_x10: Some(i16::from_le_bytes([p[0], p[1]])),
                    fwd_dw: Some(u16::from_le_bytes([p[2], p[3]])),
                    swr_x100: Some(u16::from_le_bytes([p[4], p[5]])),
                    age_ms: Some(age.as_millis().min(u32::MAX as u128) as u32),
                    ..Answer::default()
                },
                _ => Answer::default(),
            }),
            Op::Ptt { on: false } => {
                m.stop_keep();
                m.send(t::PTT, &[0]);
                Ok(Answer { on: Some(false), ..Answer::default() })
            }
            Op::Ptt { on: true } => self.ptt_on(m),
            Op::GetSetting { item } => setting_value(&m.request(t::SET_GET, &item.to_le_bytes(), t::SETTING, self.wait)?),
            Op::SetSetting { item, value } => {
                let mut p = item.to_le_bytes().to_vec();
                p.extend_from_slice(&value.to_le_bytes());
                setting_value(&m.request(t::SET_VALUE, &p, t::SETTING, self.wait)?)
            }
        }
    }
}

/// The app's hub as Tauri state.
#[derive(Default)]
pub struct Hubs {
    pub slot: Slot,
    loads: std::sync::atomic::AtomicU32, // the window's page loads so far
}

impl Hubs {
    /// The window starts to load its page again (a reload): the page that opened the link is gone, and its own close may
    /// not have got out, so the link is handed back to be closed. Without this the hub's PING kept the radio's session,
    /// and what it was sending, going with no page on it.
    pub fn page_loads(&self) -> Option<Arc<Hub>> {
        let mut g = lock(&self.slot);
        self.loads.fetch_add(1, Ordering::SeqCst);
        g.take()
    }

    fn loads(&self) -> u32 { self.loads.load(Ordering::SeqCst) }

    /// A link that opened: kept, unless the page that asked for it (at `loads`) has gone meanwhile; then it is closed.
    fn keep(&self, hub: Arc<Hub>, loads: u32) -> Result<(), String> {
        {
            let mut g = lock(&self.slot);
            if self.loads() == loads {
                *g = Some(hub);
                return Ok(());
            }
        }
        hub.close();
        Err("the page was loaded again".into())
    }
}

/// Opens `path` as `serial_open` did (RTS then DTR set before any byte, the RTS rule, docs/protocol.md §6.5), puts
/// the hub on it and makes the page its first client. Bytes go to the page on `data`; `lost` goes on `events`.
#[tauri::command]
pub async fn hub_open(
    state: tauri::State<'_, Hubs>,
    path: String,
    baud: u32,
    dtr: bool,
    rts: bool,
    data: tauri::ipc::Channel<tauri::ipc::InvokeResponseBody>,
    events: tauri::ipc::Channel<crate::serial::Event>,
) -> Result<u32, String> {
    let loads = state.loads();
    let old = lock(&state.slot).take();
    if let Some(h) = old {
        h.close();
    }
    let mut port = serialport::new(&path, baud)
        .timeout(Duration::from_millis(100))
        .open()
        .map_err(|e| format!("{path}: {e}"))?;
    port.write_request_to_send(rts).map_err(|e| format!("{path}: RTS: {e}"))?;
    port.write_data_terminal_ready(dtr).map_err(|e| format!("{path}: DTR: {e}"))?;
    let reader = port.try_clone().map_err(|e| format!("{path}: {e}"))?;
    let port = Arc::new(Mutex::new(port));
    let w = port.clone();
    let hub = Hub::new(
        Box::new(move |b: &[u8]| {
            let mut p = lock(&w);
            p.write_all(b).and_then(|_| p.flush()).is_ok()
        }),
        Arc::new(Instant::now),
        Box::new(guests),
    );
    let stop = Arc::new(AtomicBool::new(false));
    {
        let (stop, port) = (stop.clone(), port.clone());
        hub.set_closer(Box::new(move || {
            stop.store(true, Ordering::Relaxed);
            let mut p = lock(&port);
            let _ = p.write_data_terminal_ready(false);
            let _ = p.write_request_to_send(false);
        }));
    }
    let id = hub.attach(
        Role::Local,
        Box::new(move |d| match d {
            Delivery::Bytes(b) => data.send(tauri::ipc::InvokeResponseBody::Raw(b)).is_ok(),
            Delivery::Lost(why) => {
                let _ = events.send(crate::serial::Event::Lost { why });
                true
            }
        }),
    );
    let (h, s) = (hub.clone(), stop.clone());
    std::thread::Builder::new()
        .name("hub-read".into())
        .spawn(move || {
            if let crate::serial::Ending::Lost(why) = crate::serial::pump(reader, &s, |b| {
                h.from_radio(&b);
                true
            }) {
                h.lost(why);
            }
        })
        .map_err(|e| e.to_string())?;
    let (h, s) = (hub.clone(), stop.clone());
    std::thread::Builder::new()
        .name("hub-tick".into())
        .spawn(move || {
            while !s.load(Ordering::Relaxed) {
                h.tick();
                std::thread::sleep(Duration::from_millis(50));
            }
        })
        .map_err(|e| e.to_string())?;
    state.keep(hub, loads)?;
    Ok(id)
}

/// The page's bytes for the radio. Plain JSON arguments, as `serial_write` had (Linux's postMessage IPC).
#[tauri::command]
pub async fn hub_write(state: tauri::State<'_, Hubs>, port: u32, data: Vec<u8>) -> Result<(), String> {
    let hub = lock(&state.slot).clone().ok_or("port closed")?;
    if hub.from_client(port, &data) {
        Ok(())
    } else {
        Err("port closed".into())
    }
}

/// The page closes the link: the hub sends BYE, tells its other clients and lets the port go. Closing one that is
/// gone is fine.
#[tauri::command]
pub async fn hub_close(state: tauri::State<'_, Hubs>, id: u32) -> Result<(), String> {
    let hub = {
        let mut g = lock(&state.slot);
        match g.as_ref() {
            Some(h) if h.has_client(id) => g.take(),
            _ => None,
        }
    };
    if let Some(h) = hub {
        let _ = tauri::async_runtime::spawn_blocking(move || h.close()).await;
    }
    Ok(())
}

#[cfg(test)]
#[path = "hub_tests.rs"]
mod tests;

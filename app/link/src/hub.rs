//! The radio's link in the app: the hub (docs/reports/app-hub.md). It owns the serial port; the page, the rigctld
//! server and later remote clients are its clients. It lends the radio's control to one holder at a time, passes PTT
//! repeats through and sends PTT off when the keyed client goes or its repeats stop for 1 s, keeps the session open
//! with its own PING every 2 s, and ends every client's control when the radio ends the app's (ACCESS reason 6). It
//! adds no TX path: every frame it sends the radio is a client's, or PING, PONG, PTT off, a tune's or a send's stop, the
//! receive audio's stop or BYE. It keeps who listens to the radio's receive audio: only they get its frames, and the last one's
//! going turns it off.

use crate::fine::{Rows, Wish, RADIO_POINTS};
use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{mpsc, Arc, Mutex, MutexGuard, Weak};
use std::time::{Duration, Instant};

use crate::rigctld::{Answer, Link, LinkErr, Op, SetFields};

pub const SYNC0: u8 = 0xC3;
pub const SYNC1: u8 = 0x5A;
pub const HEADER: usize = 6;
pub const PAYLOAD_MAX: usize = 1024;
/// A SPECTRUM row of fine.rs is longer, for a client that asked for one: `POINTS` of them, and the scale byte.
pub const ROW_MAX: usize = crate::fine::HEAD + crate::fine::POINTS as usize + 1;
fn most(ty: u8) -> usize { if ty == t::SPECTRUM { ROW_MAX } else { PAYLOAD_MAX } }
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
    pub const IQ: u8 = 0xDC;
    pub const TEXT_SEND: u8 = 0x51;
    pub const TEXT_STATE: u8 = 0x52;
    pub const TEXT_STATE_GET: u8 = 0x53;
    pub const TEXT: u8 = 0x50;
    pub const AUDIO: u8 = 0x70;
    pub const MEM_GET: u8 = 0x60;
    pub const MEM: u8 = 0x61;
    pub const CHAN_INFO_GET: u8 = 0x63;
    pub const CHAN_INFO: u8 = 0x64;
    pub const CHAN_READ: u8 = 0x65;
    pub const CHAN: u8 = 0x66;
    pub const CHAN_END: u8 = 0x67;
    pub const LOG_GET: u8 = 0x68;
    pub const MENU_READ: u8 = 0x80;
    pub const SET_GET: u8 = 0x83;
    pub const SETTING: u8 = 0x84;
    pub const SET_STEP: u8 = 0x85;
    pub const SET_VALUE: u8 = 0x86;
    pub const SET_DESC: u8 = 0x87;
    pub const FT8_LIST: u8 = 0x90;
    pub const DECODE: u8 = 0x94;
    pub const JS8_LIST: u8 = 0x9A;
    pub const JS8_MSG: u8 = 0x9B;
    pub const FT8_SEND: u8 = 0x96;
    pub const FT8_TX: u8 = 0x97;
    pub const JS8_SEND: u8 = 0x9E;
    pub const JS8_TX: u8 = 0x9F;
    pub const SAT_CTL: u8 = 0xAD;
    pub const SSTV_SEND: u8 = 0xB1;
    pub const SSTV_TX: u8 = 0xB3;
    pub const UPDATE_BEGIN: u8 = 0xB8;
    pub const UPDATE_CHUNK: u8 = 0xBA;
    pub const UPDATE_ACK: u8 = 0xBB;
    pub const UPDATE_END: u8 = 0xBC;
    pub const UPDATE_GET: u8 = 0xBF;
    pub const DIAG_GET: u8 = 0xD0;
    pub const TUNER_STATE: u8 = 0xA8;
    pub const TUNER_CTL: u8 = 0xD7;
    pub const SCAN_CTL: u8 = 0xD8;
    pub const SCAN_STATE: u8 = 0xD9;
    pub const WSPR_CTL: u8 = 0xDA;
    pub const WSPR_STATE: u8 = 0xDB;
    pub const SWEEP: u8 = 0xDD;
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
pub const ERR_BAD_VALUE: u8 = 3;
pub const ERR_TX_REFUSED: u8 = 9;
/// SUBSCRIBE's stream 5, the radio's receive audio.
pub const STREAM_AUDIO: u8 = 5;
/// Stream 3, and what its fine rows are made of (fine.rs): stream 7, and its bit in HELLO_ACK's second capability word.
pub const STREAM_SPECTRUM: u8 = 3;
const STREAM_IQ: u8 = 7;
const CAP2_IQ: u8 = 1 << 1; // bit 9: the second byte's
/// The I/Q goes on this long after the last one who asked for fine rows. Without any it is asked for again after
/// `IQ_AGAIN`, and after this long without a fine row a client has the radio's own.
const FINE_REST: Duration = Duration::from_secs(2);
const IQ_AGAIN: Duration = Duration::from_secs(10);
const FINE_GONE: Duration = Duration::from_secs(1);
/// ERROR's not-on-this-link code; detail 1: RESTART is for a client near the radio (USB or Bluetooth), never one relayed.
pub const ERR_LINK_REFUSED: u8 = 15;
pub const WHY_NOT_NEAR: u8 = 1;
/// Detail 2: PEEK and SCREEN_GET, a development image's RAM and screen, are for a program on this computer's own cable.
pub const WHY_NOT_USB: u8 = 2;

/// The detail byte of the hub's own refusals of a paired device.
pub mod why {
    /// ERROR 15: the message is not on the list of what a paired device may send (`remote_rule`).
    pub const NOT_FOR_REMOTES: u8 = 2;
    /// ERROR 15: on the list, but this device may only listen.
    pub const LISTENER: u8 = 3;
    /// ERROR 3: a sequence at or behind the last one this connection sent.
    pub const REPLAYED: u8 = 0xE1;
    /// ERROR 9: PTT on after the hub or the radio ended this client's key-up; PTT off first.
    pub const STALE: u8 = 0xE2;
    /// ERROR 7: the hub doesn't know yet whether something at home is set to send by itself.
    pub const NOT_KNOWN: u8 = 0xE4;
    /// ERROR 7: the radio sends, or a schedule, a sequence or automatic replies run on it.
    pub const SENDING: u8 = 0xE5;
    /// ERROR 7: the computer at home updates the radio's firmware.
    pub const UPDATING: u8 = 0xE6;
    /// ERROR 7: a settings row at home that lets the radio send by itself is on: this plus its place in `STARTS_TX`.
    pub const ROW: u8 = 0xE8;
}

/// The home end's ERROR 7 to a paired device, by its detail (`hub::why`): what is in the way and what to do. The page says the
/// same (web/link.js AT_HOME; a test compares them).
#[allow(dead_code)] // the connector's
pub fn busy(detail: u8) -> &'static str {
    match detail {
        why::NOT_KNOWN => "The computer at home doesn't know yet whether the radio is set to send by itself. Try again in a few seconds.",
        why::SENDING => "The radio at home is sending, or a schedule or automatic replies run there. Stop it from here, or wait until it is done.",
        why::UPDATING => "The computer at home is updating the radio's firmware. Wait until it is done.",
        0xE8 => "The CW beacon is on at home. Turn it off there to tune from here.",
        0xE9 => "The APRS beacon is on at home. Turn it off there to tune from here.",
        0xEA => "The KISS TNC is on at home. Turn it off there to tune from here.",
        0xEB => "VOX is on at home. Turn it off there to tune from here.",
        0xEC => "PTT by USB RTS is on at home. Turn it off there to tune from here.",
        _ => "The radio is busy, so it stays as it is. Try again in a moment.",
    }
}
/// Words of `busy` and `used` for a radio on this computer's own cable, where there is no home to speak of.
#[allow(dead_code)]
pub fn near(why: &str) -> String {
    why.replace("The computer at home doesn't know yet", "It isn't known yet").replace(" at home", "").replace(" there", "")
}
/// Control kept at home after a key-up or a hand there: how long still, when the home end says it.
#[allow(dead_code)]
pub fn used(left: u8) -> String {
    match left {
        0 => "Your radio was just used at home. Try again in a few seconds.".into(),
        s => format!("Your radio was used at home. Tuning from here in {}:{:02}.", s / 60, s % 60),
    }
}
pub const PING_EVERY: Duration = Duration::from_millis(2000);
pub const PTT_LAPSE: Duration = Duration::from_millis(1000);
pub const PTT_REPEAT: Duration = Duration::from_millis(250);
/// Sound still coming in for nobody: its stop goes out again, this long after the last one.
const HUSH_AGAIN: Duration = Duration::from_millis(1000);
/// After a hand on the radio, or a change made at the computer, a paired device gets no control for this long.
pub const HAND_HOLD: Duration = Duration::from_secs(5);
/// The computer holds control and nobody there has changed anything for this long: a paired device may take it.
pub const HOME_IDLE: Duration = Duration::from_secs(60);
/// After a key-up that a client at home made, a paired device gets no control for this long: the next over is near.
pub const KEY_HOLD: Duration = HOME_IDLE;
/// The same after a key-up the radio made by itself. Nothing says whether it was a hand on the mic, A-CALL (up to 60 s
/// between its sends) or the voice keyer's loop (up to 120 s: firmware/keyer/keyer.h), so it outlasts the longest gap.
pub const LOOP_HOLD: Duration = Duration::from_secs(125);
/// The firmware is being updated: this long after the last frame of the update.
const UPDATE_HOLD: Duration = Duration::from_secs(30);
/// How many of a paired device's changes a second may explain a frequency or a settings row that moved by itself.
const EXCUSES: usize = 2;
/// A settings row that moves again this soon was turned by hand, not moved by a device's change.
const ROW_ONCE: Duration = Duration::from_secs(5);
/// The settings row "Mode": STATE shows it too, so a hand on the mode is told there and never by this row, which comes up
/// to a second later.
const MODE_ROW: u16 = 4145;
/// The rows of the radio's own clock: hour, minute, second (web/settings-table.js). It pushes them as the time goes, the
/// second once a second, with nobody there.
const CLOCK_ROWS: std::ops::RangeInclusive<u16> = 4123..=4125;
/// Rows whose words the radio changes by itself while the value stays: "Satellite" (its next pass), "Tune power" and
/// "Power in watts" (what the radio gives at the frequency it is on).
pub(crate) const WORDS_MOVE: [u16; 3] = [4116, 16697, 17373];
/// The radio's STATE this soon after a paired device's own change may still be that change settling.
const SETTLE: Duration = Duration::from_millis(1000);
/// The same for a settings row. The radio looks through all its rows in turn, 0.7 s a round at best, and a busy computer
/// takes them in later still.
const ROW_SETTLE: Duration = Duration::from_millis(2500);
/// How far a mode change alone may move the frequency shown (CW's pitch).
const MODE_SHIFT: u32 = 1000;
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
const STOPS: &[u8] = &[t::PTT, t::TUNER_CTL, t::SCAN_CTL, t::SAT_CTL, t::FT8_SEND, t::JS8_SEND, t::SSTV_SEND, t::WSPR_CTL, t::SWEEP];
/// SWEEP's first byte (docs/protocol.md): a client's start and its question, the radio's state. 0 is the stop.
const SWEEP_START: u8 = 1;
const SWEEP_ASK: u8 = 2;
const SWEEP_STATE: u8 = 3;
/// JS8_SEND's action for the automatic replies, and TEXT_SEND's clear flag (docs/protocol.md).
const JS8_AUTO: u8 = 4;
const TEXT_CLEAR: u8 = 2;
/// Answers that are also state for everyone: the asker gets its own sequence number back, every other client the frame
/// too. A push whose sequence number happens to match an old request so still reaches every page (a tune's end). A
/// SUBSCRIBED here is any stream's but the receive audio, which `subscribed` answers.
const ANSWER_ALL: &[u8] = &[t::TUNER_STATE, t::SCAN_STATE, t::WSPR_STATE, t::SWEEP, t::SUBSCRIBED];
/// Radio frames every client gets whatever their sequence number. AUDIO goes to those who asked (`listens`).
const TO_ALL: &[u8] = &[t::METERS, t::TX_STATE, t::SPECTRUM, t::IQ, t::PTT_STATE, t::PONG];

/// The frame only stops something: a first byte 0 of `STOPS`, or a text's plain clear for one of its five targets.
pub fn is_stop(ty: u8, p: &[u8]) -> bool {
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
    let n = payload.len().min(most(ty));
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
    /// Takes the long rows of fine.rs too: for one who may have asked for them, never for the radio's own bytes.
    long: bool,
}

impl Decoder {
    pub fn long() -> Decoder { Decoder { long: true, ..Decoder::default() } }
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
                    if n > PAYLOAD_MAX && (!self.long || n > b.get(4).map_or(ROW_MAX, |ty| most(*ty))) {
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

/// What a paired device may do: listen, or listen and tune.
#[derive(Clone, Copy, Debug, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Level {
    Listen,
    Tune,
}

/// Whether a paired device may key the radio. Shut (the owner, 28 Dec 2026: listening and tuning first; sending only by
/// their word). This one constant opens it, for a device that may tune; `every_type_is_refused_but_the_list` reads it.
pub const REMOTE_MAY_SEND: bool = false;

/// The settings rows a paired device may set, with their largest value: Volume, FM squelch and the squelch of every other
/// mode (web/settings-table.js).
pub const REMOTE_ROWS: &[(u16, i32)] = &[(4154, 30), (16688, 20), (16918, 20)];

/// STATE_SET from a paired device: the receive frequency, the mode, the filter and who sets them (`by`), at their exact
/// length. Not the TX frequency, the watts or the power step.
fn remote_state(p: &[u8]) -> bool {
    const FIELDS: [(u8, usize); 4] = [(0x01, 4), (0x04, 1), (0x08, 2), (0x40, 1)];
    let Some(&mask) = p.first() else { return false };
    let known = FIELDS.iter().fold(0, |m, f| m | f.0);
    let len: usize = FIELDS.iter().filter(|f| mask & f.0 != 0).map(|f| f.1).sum();
    mask & (known & !0x40) != 0 && mask & !known == 0 && p.len() == 1 + len
}

fn remote_row(p: &[u8]) -> Option<&'static (u16, i32)> {
    let item = u16::from_le_bytes([*p.first()?, *p.get(1)?]);
    REMOTE_ROWS.iter().find(|r| r.0 == item && !STARTS_TX.contains(&item) && !HOLDS_TX.contains(&item) && !LETS_IN.contains(&item))
}

/// What a paired device may send: this list, and nothing else, a type nobody has heard of included. Some((ERROR code,
/// detail)) refuses the frame. The hub asks it for every frame of a paired device before it does anything with it.
pub fn remote_rule(send: bool, level: Level, ty: u8, p: &[u8]) -> Option<(u8, u8)> {
    let first = p.first().copied().unwrap_or(0);
    let (listed, tunes) = match ty {
        t::HELLO | t::BYE | t::PING | t::PONG => (true, false),
        t::STATE_GET | t::CHAN_INFO_GET => (p.is_empty(), false), // the four reads at their exact length
        t::MEM_GET => (p.len() == 2, false),
        t::CHAN_READ => (p.len() == 4, false),
        t::SUBSCRIBE => ((p.len() == 4 && (1..=STREAM_AUDIO).contains(&first)) || Wish::right(p), false), // state, meters, spectrum (and a part of it), text, sound
        t::SET_GET => (p.len() == 2 && remote_row(p).is_some(), false),
        t::CONTROL => (p.len() == 1, first != 0),
        t::STATE_SET => (remote_state(p), true),
        t::SET_VALUE => (
            p.len() == 6 && remote_row(p).map_or(false, |r| (0..=r.1).contains(&i32::from_le_bytes([p[2], p[3], p[4], p[5]]))),
            true,
        ),
        t::PTT => (p == [0] || (send && p == [1]), first != 0), // off is the stop, and any device may send it
        t::SWEEP => (p == [0] || p == [SWEEP_ASK], false), // the SWR sweep's stop and its curve; never its start, which keys
        _ => (false, false),
    };
    if !listed {
        Some((ERR_LINK_REFUSED, why::NOT_FOR_REMOTES))
    } else if tunes && level != Level::Tune {
        Some((ERR_LINK_REFUSED, why::LISTENER))
    } else {
        None
    }
}

/// What HELLO_ACK's two capability words may name to a paired device: what `remote_rule` lets it use, so that its page
/// never offers what this end refuses. State, meters, spectrum, received text, memories, sound, channels, and `by` in
/// STATE_SET.
const REMOTE_CAPS: u32 = 1 | 1 << 1 | 1 << 3 | 1 << 4 | 1 << 6 | 1 << 8 | 1 << 9;
const REMOTE_CAPS2: u32 = 1 << 8;
pub fn remote_caps(send: bool, ack: &mut [u8]) {
    let keep = |a: &mut [u8], at: usize, mask: u32| {
        if let Some(w) = a.get_mut(at..at + 4) {
            w.iter_mut().zip(mask.to_le_bytes()).for_each(|(b, m)| *b &= m);
        }
    };
    keep(ack, 6, REMOTE_CAPS | if send { 1 << 2 } else { 0 });
    let name = ack.get(11).copied().unwrap_or(0) as usize;
    keep(ack, 12 + name, REMOTE_CAPS2);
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
    /// A paired device's level (remote.rs); None for the page, rigctld and the tests' bare remotes.
    grant: Option<Level>,
    last_seq: Option<u8>,
    /// Its key-up was ended by the hub or the radio: PTT on is refused until it sends PTT off.
    latched: bool,
    /// A paired device's stop ended its key-up: its last PTT on since. Its repeats key nothing until it sends PTT off or
    /// none came for `PTT_LAPSE` (the page sends no PTT off after a key-up that was ended for it).
    stopped: Option<Instant>,
}

impl Client {
    fn new(role: Role, sink: Sink, grant: Option<Level>) -> Client {
        Client { role, sink, dec: Decoder::default(), grant, last_seq: None, latched: false, stopped: None }
    }
}

/// A paired device's change as the radio answered it: when, the frequency and the mode, and whether it set the mode.
#[derive(Clone, Copy)]
struct Moved {
    at: Instant,
    rx: u32,
    mode: u8,
    set_mode: bool,
    /// Where the mode it set moved the frequency shown, once the radio said: a second place is a hand's.
    shifted: Option<u32>,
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
    /// The radio's SWR sweep: a few seconds, keyed.
    Sweep,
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
            t::SWEEP if first == SWEEP_START => Some(Kind::Sweep),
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
            Kind::Sweep => (t::SWEEP, vec![0]),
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
            Kind::Sweep => t::SWEEP,
            Kind::Text(_) => t::TEXT_STATE,
        }
    }
}

/// Every stop there is, for a Stop that ends whatever is sent, whoever started it. None of them needs control.
#[allow(dead_code)] // the connector's
pub fn stops() -> Vec<(u8, Vec<u8>)> {
    let mut l = vec![(t::PTT, vec![0])];
    l.extend([Kind::Ft8, Kind::Js8, Kind::Js8Auto, Kind::Sstv, Kind::Wspr, Kind::Sweep].map(Kind::stop));
    l.extend((1..=5).map(|target| Kind::Text(target).stop()));
    l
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
/// Refusals of SET_GET that say the radio has no such row: unknown type, bad value.
const NO_ROW: &[u8] = &[1, 3];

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
    /// What each paired device asked for of streams 1 to 4 (stream, client): the page's own wish goes first.
    watch: BTreeMap<(u8, u32), Vec<u8>>,
    /// A paired device took control from the computer, nobody having touched it for `HOME_IDLE`: it goes back after.
    from_home: bool,
    /// The last frame from the computer that changes something, and the last sign of a hand on the radio.
    home_at: Option<Instant>,
    hand_at: Option<Instant>,
    /// The radio's last STATE (its first 15 bytes), and the paired device's changes: sent (number, sets the mode), answered.
    state: Option<Vec<u8>>,
    asked: Vec<(u8, bool)>,
    moved: Vec<Moved>,
    /// What runs on the radio by itself, as it last said (`runs`), and when TX_STATE last came.
    runs: u8,
    tx_at: Option<Instant>,
    /// The rows of `STARTS_TX` as the radio last told them, and the hub's own questions about them: those not answered
    /// yet, and the numbers they went out under.
    self_send: BTreeMap<u16, i32>,
    unknown: BTreeSet<u16>,
    row_asks: Vec<(u8, u16)>,
    /// When they last went out, and whether the radio is shared, so that they go out before a device comes.
    rows_at: Option<Instant>,
    shared: bool,
    /// The last key-up at home, and how long after it no paired device gets control.
    key_at: Option<(Instant, Duration)>,
    /// The antenna is being tuned, whoever started it.
    tuning: bool,
    /// Programs connected to rigctld.
    programs: usize,
    update_at: Option<Instant>,
    /// When a paired device's changes explained something that moved by itself, and the rows they did it for.
    excused: Vec<Instant>,
    rows_moved: Vec<(u16, Instant)>,
    /// The last change of frequency or mode by a paired device.
    set_at: Option<Instant>,
    /// The value each row of `WORDS_MOVE` had when the radio last said it; `ask_rows` asks for one that isn't here.
    row_values: HashMap<u16, i32>,
    /// `REMOTE_MAY_SEND`; only a test sets another.
    send: bool,
    /// The paired device whose stop last ended something, until `Hub::took_stop` asks.
    stopped_by: Option<u32>,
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
    /// The radio is on another computer's cable (`Hub::set_far`): that one makes the fine rows.
    far: bool,
    /// Who asked for more than the radio's own rows, and when a fine one last went there.
    fine: BTreeMap<u32, (Wish, Option<Instant>)>,
    /// Their maker, there since the first asked; and the hub's own reading of stream 7.
    rows: Option<Arc<Rows>>,
    iq: OwnIq,
    me: Weak<Hub>,
}

/// The hub as a reader of the I/Q, beside the page.
#[derive(Default)]
struct OwnIq {
    on: bool,
    /// The number of its question that isn't answered yet.
    seq: Option<u8>,
    asked: Option<Instant>,
    came: Option<Instant>,
    /// Nobody asks for fine rows since.
    left: Option<Instant>,
    /// This radio, or this link, has none.
    none: bool,
}

impl Inner {
    /// SUBSCRIBE to the spectrum, as it goes on to the radio: what the radio itself can't give is made here.
    fn fine_asked(&mut self, id: u32, own: bool, p: &[u8], now: Instant) -> Vec<u8> {
        let Some(w) = Wish::read(p) else { return p.to_vec() };
        let fine = own && w.fine();
        if fine {
            let was = self.fine.get(&id).and_then(|f| f.1);
            self.fine.insert(id, (w, was));
        } else {
            self.fine.remove(&id);
        }
        self.fine_turn(now);
        let [a, b] = if fine { RADIO_POINTS } else { w.points.min(RADIO_POINTS) }.to_le_bytes();
        vec![STREAM_SPECTRUM, w.rate, a, b]
    }
    /// The radio has the I/Q, and gave it when asked.
    fn has_iq(&self) -> bool {
        let Some(a) = &self.ack else { return false };
        let name = a.get(11).copied().unwrap_or(0) as usize;
        !self.iq.none && a.get(13 + name).map_or(false, |b| b & CAP2_IQ != 0)
    }
    /// Stream 7 asked for and let go, as somebody wants fine rows or not.
    fn fine_turn(&mut self, now: Instant) {
        if !self.fine.is_empty() && self.has_iq() {
            self.iq.left = None;
            if self.rows.is_none() {
                self.rows = Some(Rows::start(self.me.clone()));
            }
            let since = |a: Option<Instant>| a.map_or(Duration::MAX, |a| now.saturating_duration_since(a));
            if !self.iq.on || (since(self.iq.came) > FINE_GONE && since(self.iq.asked) >= IQ_AGAIN) {
                self.iq.on = true;
                self.iq.asked = Some(now);
                self.hub_send(t::SUBSCRIBE, &[STREAM_IQ, 1, 0, 0]);
                self.iq.seq = Some(self.seq);
            }
        } else if self.iq.on && now.saturating_duration_since(*self.iq.left.get_or_insert(now)) >= FINE_REST {
            self.iq.on = false;
            if !self.iq_wanted() {
                self.hub_send(t::SUBSCRIBE, &[STREAM_IQ, 0, 0, 0]);
                self.iq.seq = Some(self.seq);
            }
        }
        if let Some(r) = &self.rows {
            r.wishes(if self.iq.on { self.fine.values().map(|f| f.0).collect() } else { Vec::new() });
        }
    }
    /// Somebody else has the I/Q on: the page, or a guest with the lend.
    fn iq_wanted(&self) -> bool { self.changed.contains(&STREAM_IQ) || self.streams.get(&STREAM_IQ).map_or(false, |p| p.get(1).copied().unwrap_or(0) != 0) }
    /// The answer to the hub's own question about stream 7. True: it was that.
    fn iq_answer(&mut self, f: &Frame) -> bool {
        let no = match f.ty {
            t::SUBSCRIBED if f.payload.first() == Some(&STREAM_IQ) => self.iq.on && f.payload.get(1) == Some(&0),
            t::ERROR if f.payload.get(1) == Some(&t::SUBSCRIBE) => f.payload.first() != Some(&ERR_BUSY), // a backup runs: asked again
            _ => return false,
        };
        if self.iq.seq != Some(f.seq) {
            return false;
        }
        self.iq.seq = None;
        self.iq.none |= no;
        true
    }
    /// SUBSCRIBED as client `id` is told it: the points of its own rows, where they are made here.
    fn told_points(&self, id: u32, p: &[u8]) -> Vec<u8> {
        match self.fine.get(&id) {
            Some((w, _)) if p.first() == Some(&STREAM_SPECTRUM) && p.get(1) != Some(&0) && self.has_iq() => {
                let [a, b] = w.points.to_le_bytes();
                vec![STREAM_SPECTRUM, w.rate, a, b]
            }
            _ => p.to_vec(),
        }
    }
    /// The radio's own row: for all but those whose fine ones come.
    fn own_row(&mut self, f: &Frame, now: Instant) {
        let bytes = frame(f.ty, f.seq, &f.payload);
        for id in self.clients.keys().copied().collect::<Vec<_>>() {
            if !self.fine.get(&id).and_then(|w| w.1).map_or(false, |a| now.saturating_duration_since(a) < FINE_GONE) {
                self.deliver(id, Delivery::Bytes(bytes.clone()));
            }
        }
    }
    fn next_seq(&mut self) -> u8 {
        self.seq = self.seq.wrapping_add(1);
        if self.iq.seq == Some(self.seq) {
            self.iq.seq = None;
        }
        if self.own_stop == Some(self.seq) {
            self.own_stop = None; // never answered, and the number is another request's now
        }
        if self.replies_seq == Some(self.seq) {
            self.replies_seq = None;
        }
        let s = self.seq;
        self.row_asks.retain(|a| a.0 != s);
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
                self.stop_send(s.id, s.what, now);
            }
        }
    }
    /// The starts `unsend` left to their answer, which hasn't come in its time: stopped, as they may run.
    fn unsend_late(&mut self, now: Instant) {
        let late = |s: &Started| s.over && now.saturating_duration_since(s.at) >= REPLY_WAIT;
        while let Some(i) = self.sends.iter().position(late) {
            let s = self.sends.remove(i);
            if s.on {
                self.stop_send(s.id, s.what, now);
            }
        }
    }
    /// `id`: who started it. It alone is told: a text it sent an hour ago is still in the list, and its going ends nobody else's.
    fn stop_send(&mut self, id: u32, what: Kind, now: Instant) {
        if what == Kind::Js8Auto {
            self.replies_due = true;
            self.send_replies_off(now);
        } else {
            let (ty, p) = what.stop();
            self.hub_send(ty, &p);
            if self.clients.get(&id).map_or(false, |c| c.role == Role::Local) {
                self.reply(id, ty, 0, &p);
            }
        }
    }
    /// A stop that went to the radio, told to this computer's other clients in its own words. The radio says nothing of one that
    /// comes between two words of a text, and a page that hands a text over in pieces would send the next (web/link.js, halt).
    fn tell_stop(&mut self, from: u32, ty: u8, p: &[u8]) {
        let l: Vec<u32> = self.clients.iter().filter(|(id, c)| c.role == Role::Local && **id != from).map(|(id, _)| *id).collect();
        for id in l {
            self.reply(id, ty, 0, p);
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
            t::SWEEP if first == SWEEP_STATE => f.payload.get(1) == Some(&1), // its points say nothing of its end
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
            // another's start of the kind still on its way keeps its place: its own answer makes it the one
            self.sends.retain(|o| o.what != s.what || (o.id != s.id && !o.taken && now.saturating_duration_since(o.at) < REPLY_WAIT));
            s.taken = true;
            if s.what == Kind::Js8Auto {
                self.replies_due = false; // one set for the radio: what this client asked for replaced what was left on
            }
            if s.on && s.over {
                self.stop_send(s.id, s.what, now);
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
        self.from_home = false;
        self.asked.clear();
        for s in std::mem::take(&mut self.changed) {
            let p = self.streams.get(&s).cloned().unwrap_or_else(|| vec![s, 0, 0, 0]);
            self.hub_send(t::SUBSCRIBE, &p);
        }
    }
    /// A remote's lend is over by its own word, a hand on the radio or its going: control goes back to the computer, if
    /// it had it.
    fn lend_home(&mut self) {
        let back = self.from_home && self.access == CONTROL && !self.closed;
        self.lend_over();
        if back {
            self.holder = Some(Holder::Local);
            self.tell_home(&[CONTROL, 0]);
        }
    }
    fn tell_home(&mut self, access: &[u8]) {
        for id in self.clients.iter().filter(|(_, c)| c.role == Role::Local).map(|(i, _)| *i).collect::<Vec<_>>() {
            self.reply(id, t::ACCESS, 0, access);
        }
    }
    /// Something is sent, or may go out by itself: a paired device changes nothing under it.
    fn sending(&self, now: Instant) -> bool {
        self.on_air || self.keyed_by.is_some() || self.tuned_by.is_some() || self.runs != 0
            || self.sends.iter().any(|s| !matches!(s.what, Kind::Text(_)))
            || self.tx_at.map_or(false, |a| now.saturating_duration_since(a) < SETTLE)
            || self.state.as_ref().map_or(false, |s| s[9] & 1 != 0)
    }
    /// Why a paired device may change nothing now, as ERROR 7's detail: something is sent or may go out by itself, or the
    /// hub doesn't know yet, or the firmware is being updated.
    fn in_the_way(&self, now: Instant) -> Option<u8> {
        if self.updating(now) {
            return Some(why::UPDATING);
        }
        if self.sending(now) {
            return Some(why::SENDING);
        }
        if let Some(i) = STARTS_TX.iter().position(|r| self.self_send.get(r).map_or(false, |v| *v != 0)) {
            return Some(why::ROW + i as u8);
        }
        (!self.unknown.is_empty()).then_some(why::NOT_KNOWN)
    }
    fn updating(&self, now: Instant) -> bool { self.update_at.map_or(false, |a| now.saturating_duration_since(a) < UPDATE_HOLD) }
    /// Asks the radio for the rows of `STARTS_TX`, for as long as it is shared or a paired device is here: a row changed at the radio's
    /// front panel shows within `PING_EVERY`, and the radio's own push of it often sooner. And for the rows of `WORDS_MOVE`
    /// whose value isn't known.
    fn ask_rows(&mut self, now: Instant) {
        if self.ack.is_none() || self.updating(now) || !(self.shared || self.clients.values().any(|c| c.grant.is_some())) {
            return;
        }
        self.rows_at = Some(now);
        for row in STARTS_TX.iter().chain(WORDS_MOVE.iter().filter(|r| !self.row_values.contains_key(r)).copied().collect::<Vec<_>>().iter()) {
            let s = self.next_seq();
            self.row_asks.push((s, *row));
            self.to_radio(t::SET_GET, s, &row.to_le_bytes());
        }
    }
    /// The radio on a row of `STARTS_TX`. True: the answer to the hub's own question, for nobody else.
    fn row_seen(&mut self, f: &Frame) -> bool {
        let ask = self.row_asks.iter().position(|a| a.0 == f.seq);
        match (f.ty, &f.payload[..]) {
            (t::SETTING, [lo, hi, flags, rest @ ..]) => {
                let row = u16::from_le_bytes([*lo, *hi]);
                if STARTS_TX.contains(&row) {
                    // one with no value to read counts as on
                    let v = if flags & 1 != 0 { rest.get(..4).map_or(1, |b| i32::from_le_bytes([b[0], b[1], b[2], b[3]])) } else { 1 };
                    self.self_send.insert(row, v);
                }
                let mine = ask.filter(|i| self.row_asks[*i].1 == row);
                if let Some(i) = mine {
                    self.row_asks.remove(i);
                    self.unknown.remove(&row);
                }
                mine.is_some()
            }
            (t::ERROR, [code, t::SET_GET, ..]) => {
                let Some(i) = ask else { return false };
                let (_, row) = self.row_asks.remove(i);
                if NO_ROW.contains(code) {
                    self.self_send.remove(&row); // this radio has no such row, so nothing of it sends
                    self.unknown.remove(&row);
                }
                true
            }
            _ => false,
        }
    }
    /// Whether a paired device's change may explain something that moved by itself: `EXCUSES` times a second at most.
    fn excuse(&mut self, now: Instant) -> bool {
        self.excused.retain(|a| now.saturating_duration_since(*a) < SETTLE);
        let yes = self.excused.len() < EXCUSES;
        if yes {
            self.excused.push(now);
        }
        yes
    }
    /// A row the radio says was changed. The clock's are nobody's hand, and STATE tells of the mode. While a paired
    /// device's change settles, that change may have moved a row, once.
    fn row_by_hand(&mut self, row: u16, now: Instant) -> bool {
        if CLOCK_ROWS.contains(&row) || row == MODE_ROW {
            return false;
        }
        if self.set_at.map_or(true, |a| now.saturating_duration_since(a) >= ROW_SETTLE) {
            return true;
        }
        if REMOTE_ROWS.iter().any(|r| r.0 == row) {
            return false;
        }
        self.rows_moved.retain(|r| now.saturating_duration_since(r.1) < ROW_ONCE);
        if self.rows_moved.iter().any(|r| r.0 == row) {
            return true;
        }
        self.rows_moved.push((row, now));
        false
    }
    /// A paired device's PTT off has gone to the radio while something was sent: the key-up it ended doesn't come back by
    /// its own repeats, and what a PTT off leaves running is stopped as well, whoever started it.
    fn stop_from_afar(&mut self, id: u32, now: Instant) {
        self.stopped_by = Some(id);
        if self.tuning || self.tuned_by.take().is_some() {
            self.hub_send(t::TUNER_CTL, &[0]);
        }
        if let Some(c) = self.keyed_by.filter(|k| *k != id).and_then(|k| self.clients.get_mut(&k)) {
            c.stopped = Some(now);
            c.latched = c.grant.is_some();
        }
        let mut l: Vec<Kind> = self.sends.iter().map(|s| s.what).collect();
        for (bit, kinds) in [(1, &[Kind::Ft8][..]), (2, &[Kind::Js8, Kind::Js8Auto][..]), (4, &[Kind::Wspr][..]), (8, &[Kind::Sstv][..]), (16, &[Kind::Sweep][..])] {
            if self.runs & bit != 0 {
                l.extend(kinds);
            }
        }
        // the radio's own text too (the CW beacon, A-CALL): nothing says that it runs
        if self.ack.as_ref().and_then(|a| a.get(6)).map_or(false, |c| c & 1 << 5 != 0) {
            l.extend([1, 3, 4].map(Kind::Text));
        }
        let mut done = Vec::new();
        for what in l {
            if !done.contains(&what) {
                done.push(what);
                self.stop_send(id, what, now);
                if what != Kind::Js8Auto {   // a stop from afar ends every send there is, so every program here is told
                    let (ty, p) = what.stop();
                    self.tell_stop(id, ty, &p);
                }
            }
        }
    }
    /// A paired device's frame before anything else: a doubled or older number, its list, a stale key-up, and nothing
    /// changed under something being sent. Some refuses it.
    fn remote_check(&mut self, id: u32, f: &Frame, now: Instant) -> Option<(u8, u8)> {
        let (busy, send) = (self.in_the_way(now), self.send);
        let updating = self.updating(now) && !(f.ty == t::PTT && self.on_air);
        let c = self.clients.get_mut(&id)?;
        let level = c.grant?;
        if let Some(last) = c.last_seq {
            let d = f.seq.wrapping_sub(last);
            if d == 0 || d > 127 {
                return Some((ERR_BAD_VALUE, why::REPLAYED));
            }
        }
        c.last_seq = Some(f.seq);
        if let Some(no) = remote_rule(send, level, f.ty, &f.payload) {
            return Some(no);
        }
        match f.ty {
            t::HELLO if self.ack.is_none() => return Some((ERR_BUSY, 0)), // the page opens the radio's session, nobody else
            // answered from here, nothing of it goes to the radio
            t::PING | t::PONG | t::BYE | t::HELLO => {}
            t::CONTROL if f.payload.first() == Some(&0) => {}
            _ if updating => return Some((ERR_BUSY, why::UPDATING)),
            t::STATE_SET | t::SET_VALUE | t::CONTROL if busy.is_some() => return Some((ERR_BUSY, busy.unwrap_or(0))),
            t::PTT if f.payload.first() == Some(&0) => c.latched = false,
            t::PTT if c.latched => return Some((ERR_TX_REFUSED, why::STALE)),
            _ => {}
        }
        None
    }
    /// A paired device's SUBSCRIBE. The radio's streams are one set for every client and the page's wish goes first: one
    /// that runs is joined as it is, one that doesn't is started, and the last one's going stops it.
    fn watches(&mut self, id: u32, f: &Frame, now: Instant) {
        let stream = f.payload[0];
        if f.payload[1] == 0 {
            self.reply(id, t::SUBSCRIBED, f.seq, &[stream, 0, 0, 0]);
            self.unwatch(stream, id);
            return;
        }
        let runs = self.wish(stream);
        self.watch.insert((stream, id), f.payload.clone());
        match runs {
            Some(p) => {
                let p = self.told_points(id, &p);
                self.reply(id, t::SUBSCRIBED, f.seq, &p)
            }
            None => {
                self.forward(id, f, now);
            }
        }
    }
    /// What a stream should run as: the page's own, or the first paired device's.
    fn wish(&self, stream: u8) -> Option<Vec<u8>> {
        let page = self.streams.get(&stream).filter(|p| p.get(1).copied().unwrap_or(0) != 0);
        page.or_else(|| self.watch.iter().find(|((s, _), _)| *s == stream).map(|(_, p)| p)).cloned()
    }
    fn unwatch(&mut self, stream: u8, id: u32) {
        let before = self.wish(stream);
        if self.watch.remove(&(stream, id)).is_some() {
            let after = self.wish(stream);
            if after != before {
                self.hub_send(t::SUBSCRIBE, &after.unwrap_or_else(|| vec![stream, 0, 0, 0]));
            }
        }
    }
    /// The paired devices' streams that the page has off, asked for again: a new session on the radio, or the page's stop.
    fn watch_again(&mut self, only: Option<u8>) {
        for stream in 1..=4 {
            let page = self.streams.get(&stream).map_or(false, |p| p.get(1).copied().unwrap_or(0) != 0);
            if only.map_or(true, |s| s == stream) && !page {
                if let Some(p) = self.wish(stream) {
                    self.hub_send(t::SUBSCRIBE, &p);
                }
            }
        }
    }
    /// A key or knob on the radio, or something sent there: a paired device's control ends, and it gets none for a while.
    fn hand(&mut self, now: Instant) {
        self.hand_at = Some(now);
        let Some(Holder::Remote(r)) = self.holder else { return };
        if self.clients.get(&r).map_or(true, |c| c.grant.is_none()) {
            return;
        }
        if self.keyed_by == Some(r) {
            self.unkey();
        }
        self.untune(r, now);
        self.lend_home();
        self.reply(r, t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK]);
    }
    /// The radio's frames that show a hand on it, or something it does by itself.
    fn watch_home(&mut self, f: &Frame, now: Instant) {
        let first = f.payload.first().copied().unwrap_or(0);
        let mine = |k: Option<u32>| k.is_some() && k.map(Holder::Remote) == self.holder;
        let runs = |bit: u8, on: bool, was: u8| if on { was | bit } else { was & !bit };
        self.moved.retain(|m| now.saturating_duration_since(m.at) < SETTLE);
        let hand = match f.ty {
            t::STATE if f.payload.len() >= 14 => {
                let new = f.payload[..f.payload.len().min(15)].to_vec();
                let (rx, mode) = (u32::from_le_bytes([new[0], new[1], new[2], new[3]]), new[8]);
                let old = self.state.replace(new.clone());
                // TX, split and which VFO: no change of a paired device's touches them, so no settling either
                let flags = old.as_ref().map_or(false, |o| (o[9] ^ new[9]) & 7 != 0);
                if let Some(i) = self.asked.iter().position(|a| a.0 == f.seq) {
                    let (_, set_mode) = self.asked.remove(i);
                    // the same mode again moves nothing
                    let set_mode = set_mode && old.as_ref().map_or(true, |o| o[8] != mode);
                    self.moved.push(Moved { at: now, rx, mode, set_mode, shifted: None });
                    self.set_at = Some(now);
                    flags
                } else if self.moved.is_empty() {
                    old.map_or(false, |o| o != new)
                } else {
                    let there = |m: &Moved| m.mode == mode && (m.rx == rx || m.shifted == Some(rx));
                    let may = |m: &Moved| m.mode == mode && m.set_mode && m.shifted.is_none() && m.rx.abs_diff(rx) <= MODE_SHIFT;
                    if flags || old.as_ref() == Some(&new) || self.moved.iter().any(there) {
                        flags
                    } else if let Some(i) = self.moved.iter().rposition(may).filter(|_| self.excuse(now)) {
                        self.moved[i].shifted = Some(rx);
                        false
                    } else {
                        true
                    }
                }
            }
            t::SETTING => match f.payload[..] {
                // the same value in other words is nobody's turn of these
                [lo, hi, x, a, b, c, d, ..] if x & 1 != 0 && WORDS_MOVE.contains(&u16::from_le_bytes([lo, hi])) => {
                    let (row, v) = (u16::from_le_bytes([lo, hi]), i32::from_le_bytes([a, b, c, d]));
                    let known = self.row_values.get(&row).copied();
                    if x & 2 == 0 && known.map_or(false, |k| k != v) {
                        // an answer ahead of the radio's own push: that push must still count
                        self.row_values.remove(&row);
                    } else {
                        self.row_values.insert(row, v);
                    }
                    known != Some(v) && x & 2 != 0 && self.row_by_hand(row, now)
                }
                [lo, hi, x, ..] => x & 2 != 0 && self.row_by_hand(u16::from_le_bytes([lo, hi]), now),
                _ => false,
            },
            t::PTT_STATE => {
                if first != 0 && !mine(self.keyed_by) {
                    self.key_at = Some((now, if self.keyed_by.is_some() { KEY_HOLD } else { LOOP_HOLD }));
                } else if first != 0 {
                    self.key_at = None; // the device's own key-up
                } else if let Some(k) = self.key_at.as_mut().filter(|_| self.on_air) {
                    k.0 = now; // the over's end: the wait counts from here
                }
                first != 0 && !mine(self.keyed_by)
            }
            t::TX_STATE => {
                self.tx_at = Some(now);
                !mine(self.keyed_by)
            }
            t::TUNER_STATE => {
                self.tuning = first == 2;
                first == 2 && !mine(self.tuned_by.map(|x| x.0))
            }
            t::UPDATE_ACK => {
                self.update_at = Some(now);
                false
            }
            t::SCAN_STATE => first != 0,
            t::FT8_TX => {
                self.runs = runs(1, first != 0, self.runs);
                false
            }
            t::JS8_TX => {
                self.runs = runs(2, first != 0 || f.payload.get(4).map_or(false, |x| x >> 1 != 0), self.runs);
                false
            }
            t::WSPR_STATE => {
                self.runs = runs(4, first != 0, self.runs);
                false
            }
            t::SWEEP => {
                if first == SWEEP_STATE {
                    self.runs = runs(16, f.payload.get(1) == Some(&1), self.runs);
                }
                false
            }
            t::SSTV_TX => {
                self.runs = runs(8, first == 1 || first == 2, self.runs);
                false
            }
            _ => false,
        };
        if hand {
            self.hand(now);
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
        self.fine.remove(&id);
        for stream in self.watch.keys().filter(|k| k.1 == id).map(|k| k.0).collect::<Vec<_>>() {
            self.unwatch(stream, id);
        }
        if self.holder == Some(Holder::Remote(id)) {
            self.lend_home();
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
    /// The app's own page and a paired device may always start it, as listening costs nobody anything; another remote
    /// client needs the lend.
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
        let paired = self.clients.get(&id).map_or(false, |c| c.grant.is_some());
        let refused = policy(role, f.ty, &f.payload).or(match self.sound {
            Sound::Paused => Some(ERR_BUSY),
            Sound::Off if role == Role::Remote && !paired && !self.lend(id) => Some(ERR_LISTEN_ONLY),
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

    fn client_frame(&mut self, id: u32, mut f: Frame, now: Instant, policy: &Policy) {
        let role = match self.clients.get(&id) {
            Some(c) => c.role,
            None => return,
        };
        if let Some((code, detail)) = self.remote_check(id, &f, now) {
            self.reply(id, t::ERROR, f.seq, &[code, f.ty, f.seq, detail]);
            return;
        }
        let paired = self.clients.get(&id).map_or(false, |c| c.grant.is_some());
        if f.ty == t::SUBSCRIBE && f.payload.first() == Some(&STREAM_SPECTRUM) && !self.far {
            f.payload = self.fine_asked(id, paired || role == Role::Local, &f.payload, now);
        }
        if role == Role::Local && self.iq.on && f.ty == t::SUBSCRIBE && f.payload.starts_with(&[STREAM_IQ, 0]) {
            self.streams.insert(STREAM_IQ, f.payload.clone()); // the page lets go of the I/Q, and the hub reads on
            self.changed.remove(&STREAM_IQ);
            self.reply(id, t::SUBSCRIBED, f.seq, &[STREAM_IQ, 0, 0, 0]);
            return;
        }
        if paired && f.ty == t::SUBSCRIBE && f.payload.first() != Some(&STREAM_AUDIO) {
            self.watches(id, &f, now);
            return;
        }
        match f.ty {
            t::PING => self.reply(id, t::PONG, f.seq, &f.payload),
            t::BYE => self.end_session(id, now),
            t::PONG => {}
            t::SUBSCRIBE if f.payload.first() == Some(&STREAM_AUDIO) => self.listen(id, role, &f, now, policy),
            t::HELLO if role == Role::Remote && self.ack.is_some() => {
                self.unlisten(id, now); // a new session of its own: it asks again
                let mut ack = self.ack.clone().unwrap_or_default();
                if paired {
                    remote_caps(self.send, &mut ack);
                }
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
                    Role::Remote => {
                        let idle = |at: Option<Instant>| at.map_or(true, |a| now.saturating_duration_since(a) >= HOME_IDLE);
                        self.holder.is_none() || self.holder == Some(Holder::Remote(id))
                            || (paired && self.holder == Some(Holder::Local) && idle(self.home_at))
                    }
                };
                let left = |at: Option<(Instant, Duration)>| at.map_or(Duration::ZERO, |(a, d)| d.saturating_sub(now.saturating_duration_since(a)));
                let wait = left(self.hand_at.map(|a| (a, HAND_HOLD))).max(left(self.key_at));
                if paired && !wait.is_zero() {
                    // the third byte is the app's own, for a paired device: the seconds until it may ask again
                    self.reply(id, t::ACCESS, f.seq, &[LISTEN, REASON_TAKEN_BACK, wait.as_millis().div_ceil(1000).min(255) as u8]);
                    return;
                }
                if role == Role::Local {
                    self.home_at = Some(now);
                }
                // a program at home sends on the frequency it left the radio on, and changes nothing before it does
                if !free || (paired && self.programs > 0) {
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
                let took = role == Role::Remote && self.holder == Some(Holder::Local);
                self.holder = Some(match role {
                    Role::Local => Holder::Local,
                    Role::Remote => Holder::Remote(id),
                });
                if took {
                    self.from_home = true;
                    self.tell_home(&[LISTEN, REASON_OTHER]);
                }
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
                        self.lend_home();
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
                let read = READS.contains(&ty) || (matches!(ty, t::DIAG_GET | t::SUBSCRIBE) && role == Role::Local) || is_stop(ty, &f.payload)
                    || (ty == t::SWEEP && f.payload == [SWEEP_ASK]);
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
                let stops = paired && ty == t::PTT && read && self.keyed_by != Some(id) && self.sending(now);
                if ty == t::PTT {
                    let on = f.payload.first().copied().unwrap_or(0) != 0;
                    if let Some(c) = self.clients.get_mut(&id) {
                        let held = on && c.stopped.map_or(false, |a| now.saturating_duration_since(a) < PTT_LAPSE);
                        c.stopped = held.then_some(now);
                        if held {
                            self.reply(id, t::PTT_STATE, f.seq, &[0, 0, 0]);
                            return;
                        }
                    }
                    if on {
                        self.keyed_by = Some(id);
                        self.ptt_at = now;
                    } else if !stops {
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
                    self.from_home = false;
                    self.access = LISTEN;
                    self.streams.clear();
                    self.changed.clear();
                    self.iq = OwnIq::default();
                    let clients = &self.clients;
                    self.fine.retain(|id, _| clients.get(id).map_or(false, |c| c.grant.is_some()));
                    // The radio's session starts over, with every stream off. A paired device didn't ask for that: it
                    // listens on, as its other streams do (`watch_again`).
                    let clients = &self.clients;
                    self.listens.retain(|id, asked| {
                        *asked = None;
                        clients.get(id).map_or(false, |c| c.grant.is_some())
                    });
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
                if role == Role::Local && !read {
                    self.home_at = Some(now);
                }
                if role == Role::Local && matches!(ty, t::UPDATE_BEGIN | t::UPDATE_CHUNK | t::UPDATE_END) {
                    self.update_at = Some(now);
                }
                let seq = self.forward(id, &f, now);
                if is_stop(ty, &f.payload) && !matches!(ty, t::PTT | t::TUNER_CTL) {
                    self.tell_stop(id, ty, &f.payload);
                }
                if stops {
                    self.stop_from_afar(id, now);
                    self.keyed_by = None;
                }
                if paired && matches!(ty, t::STATE_SET | t::SET_VALUE) {
                    self.asked.retain(|a| a.0 != seq);
                    if ty == t::STATE_SET {
                        self.asked.push((seq, f.payload.first().map_or(false, |m| m & 0x04 != 0)));
                    } else if let Some(s) = &self.state {
                        let (rx, mode) = (u32::from_le_bytes([s[0], s[1], s[2], s[3]]), s[8]);
                        self.moved.push(Moved { at: now, rx, mode, set_mode: false, shifted: None });
                    }
                }
                if ty == t::SUBSCRIBE && role == Role::Local && f.payload.get(1).copied().unwrap_or(0) == 0 {
                    self.watch_again(f.payload.first().copied());
                }
                if let Some(what) = Kind::started(ty, &f.payload) {
                    let on = what != Kind::Js8Auto || f.payload.get(1) != Some(&0);
                    self.sends.retain(|s| s.taken || s.seq != seq); // a number come round: its answer was lost long ago
                    self.sends.push(Started { id, what, seq, taken: false, on, over: false, at: now });
                }
            }
        }
    }

    fn radio_frame(&mut self, f: Frame, now: Instant) {
        match f.ty {
            t::IQ if self.iq.on => {
                self.iq.came = Some(now);
                if let Some(r) = &self.rows {
                    r.put(now, &f.payload);
                }
                if !self.iq_wanted() {
                    return;
                }
            }
            t::SPECTRUM => return self.own_row(&f, now),
            t::SUBSCRIBED | t::ERROR if self.iq_answer(&f) => return,
            _ => {}
        }
        self.send_seen(&f, now);
        let mine = self.row_seen(&f);
        self.watch_home(&f, now);
        if mine {
            return;
        }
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
                self.watch_again(None);
                if !self.listens.is_empty() && self.sound == Sound::Off {
                    self.hub_send(t::SUBSCRIBE, &[STREAM_AUDIO, 1, 0, 0]);
                }
                // a new session: what the radio told before it, and its pushes, are over
                self.self_send.clear();
                self.unknown = STARTS_TX.iter().copied().collect();
                self.row_asks.clear();
                self.row_values.clear();
                self.ask_rows(now);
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
                    if f.payload.get(1) == Some(&REASON_TAKEN_BACK) {
                        self.hand_at = Some(now);
                    }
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
                    // the radio ended it (a trip, the TX timer, its operator): a paired device's next repeat keys nothing
                    if let Some(c) = self.keyed_by.take().and_then(|k| self.clients.get_mut(&k)) {
                        c.latched = c.grant.is_some();
                    }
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
                for c in self.clients.keys().copied().collect::<Vec<_>>() {
                    let p = if f.ty == t::SUBSCRIBED { self.told_points(c, &f.payload) } else { f.payload.clone() };
                    self.reply(c, f.ty, if c == id { seq } else { f.seq }, &p);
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
    /// The radio is on another computer's cable: a road.rs line. It isn't this computer's to share on.
    far: AtomicBool,
    shared: AtomicBool,
}

impl Drop for Inner {
    fn drop(&mut self) {
        if let Some(r) = &self.rows {
            r.end();
        }
    }
}

impl Hub {
    pub fn new(write: Writer, clock: Clock, policy: Policy) -> Arc<Hub> {
        let now = clock();
        Arc::new_cyclic(|me| Hub {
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
                watch: BTreeMap::new(),
                from_home: false,
                home_at: None,
                hand_at: None,
                state: None,
                asked: Vec::new(),
                moved: Vec::new(),
                runs: 0,
                tx_at: None,
                self_send: BTreeMap::new(),
                unknown: STARTS_TX.iter().copied().collect(),
                row_asks: Vec::new(),
                rows_at: None,
                shared: false,
                key_at: None,
                tuning: false,
                programs: 0,
                update_at: None,
                excused: Vec::new(),
                rows_moved: Vec::new(),
                set_at: None,
                row_values: HashMap::new(),
                send: REMOTE_MAY_SEND,
                stopped_by: None,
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
                far: false,
                fine: BTreeMap::new(),
                rows: None,
                iq: OwnIq::default(),
                me: me.clone(),
            }),
            clock,
            policy,
            closer: Mutex::new(None),
            far: AtomicBool::new(false),
            shared: AtomicBool::new(false),
        })
    }

    /// What `close` runs after its BYE: stop the reader, drop DTR and RTS.
    pub fn set_closer(&self, f: Box<dyn FnOnce() + Send>) { *lock(&self.closer) = Some(f); }

    pub fn attach(&self, role: Role, sink: Sink) -> u32 {
        let mut g = lock(&self.inner);
        g.next += 1;
        let id = g.next;
        g.clients.insert(id, Client::new(role, sink, None));
        id
    }

    /// A paired device (remote.rs): every frame it sends goes through `remote_rule` before anything else.
    pub fn attach_remote(&self, level: Level, sink: Sink) -> u32 {
        let mut g = lock(&self.inner);
        g.next += 1;
        let id = g.next;
        g.clients.insert(id, Client::new(Role::Remote, sink, Some(level)));
        let now = (self.clock)();
        if g.rows_at.map_or(true, |a| now.saturating_duration_since(a) > PING_EVERY * 2) {
            g.unknown = STARTS_TX.iter().copied().collect(); // nobody asked lately, and a row may have been turned on
        }
        g.ask_rows(now);
        id
    }

    /// The radio is shared from now on, or no more: its rows are known before the first device asks for control.
    pub fn share(&self, on: bool) {
        if self.shared.swap(on, Ordering::Relaxed) != on {
            let mut g = lock(&self.inner);
            g.shared = on;
            g.ask_rows((self.clock)());
        }
    }

    /// `in_the_way` for Dashboard's page on this computer's own cable, which changes nothing then either: ERROR 7's detail.
    /// Its hub is told `share(true)`, so that the rows are asked for.
    #[allow(dead_code)] // the connector's
    pub fn in_way(&self) -> Option<u8> { lock(&self.inner).in_the_way((self.clock)()) }

    /// Whether a row of `STARTS_TX` is on, or None while the radio hasn't said: for a tuning that would let it begin.
    #[allow(dead_code)] // the connector's
    pub fn left_on(&self, row: u16) -> Option<bool> {
        let g = lock(&self.inner);
        if g.unknown.contains(&row) { None } else { Some(g.self_send.get(&row).map_or(false, |v| *v != 0)) }
    }

    /// How many programs are connected to rigctld: with one there, a paired device gets no control.
    pub fn programs(&self, n: usize) { lock(&self.inner).programs = n; }

    /// What keeps a paired device that may tune from tuning now, for the page at home: "", "program" or `in_the_way`'s.
    pub fn holds_off(&self) -> String {
        let g = lock(&self.inner);
        match g.in_the_way((self.clock)()) {
            Some(why::UPDATING) => "update".into(),
            Some(why::SENDING | why::NOT_KNOWN) | None if g.programs > 0 => "program".into(),
            Some(why::SENDING) => "sending".into(),
            Some(why::NOT_KNOWN) => "unknown".into(),
            Some(d) => STARTS_TX.get((d - why::ROW) as usize).map(|r| r.to_string()).unwrap_or_default(),
            None => String::new(),
        }
    }

    /// The person at the computer changed what a paired device may do: one that may only listen loses its control now.
    pub fn set_level(&self, id: u32, level: Level) {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        if let Some(c) = g.clients.get_mut(&id).filter(|c| c.grant.is_some()) {
            c.grant = Some(level);
        }
        if level == Level::Listen && g.holder == Some(Holder::Remote(id)) {
            if g.keyed_by == Some(id) {
                g.unkey();
            }
            g.untune(id, now);
            g.lend_home();
            g.reply(id, t::ACCESS, 0, &[LISTEN, REASON_TAKEN_BACK]);
        }
        g.drop_gone(now);
    }

    /// The tests of the key-up rules, which stay for the day `REMOTE_MAY_SEND` opens.
    #[cfg(test)]
    pub fn open_sends(&self) { lock(&self.inner).send = true; }

    /// A client goes: PTT off at once if it was keyed, and a remote's hold ends.
    pub fn detach(&self, id: u32) {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        g.detach(id, now);
        g.drop_gone(now);
    }

    /// A tune or a send that this client started still runs, as far as the radio has said.
    pub fn runs(&self, id: u32) -> bool {
        let g = lock(&self.inner);
        g.tuned_by.map_or(false, |(c, _)| c == id) || g.sends.iter().any(|s| s.id == id)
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
            let k = g.keyed_by;
            g.unkey();
            if let Some(c) = k.and_then(|k| g.clients.get_mut(&k)) {
                c.latched = c.grant.is_some();
            }
        }
        g.unsend_late(now);
        g.fine_turn(now);
        if g.ack.is_some() && !g.closed && g.ping_at.map_or(true, |p| now.saturating_duration_since(p) >= PING_EVERY) {
            g.ping_at = Some(now);
            let token = (now.saturating_duration_since(g.born).as_millis() as u32).to_le_bytes();
            g.hub_send(t::PING, &token);
            g.ask_rows(now);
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

    /// Whether this paired device's stop ended something since the last time this was asked.
    pub fn took_stop(&self, id: u32) -> bool {
        let mut g = lock(&self.inner);
        let yes = g.stopped_by == Some(id);
        if yes {
            g.stopped_by = None;
        }
        yes
    }
    pub fn set_far(&self) {
        self.far.store(true, Ordering::Relaxed);
        let mut g = lock(&self.inner);
        (g.far, g.dec) = (true, Decoder::long());
    }
    /// A row from fine.rs, for each who asked for just that.
    pub(crate) fn fine_row(&self, w: &Wish, p: Vec<u8>) {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        for id in g.fine.iter().filter(|(_, f)| f.0 == *w).map(|(id, _)| *id).collect::<Vec<_>>() {
            g.fine.insert(id, (*w, Some(now)));
            g.reply(id, t::SPECTRUM, p[0], &p);
        }
        g.drop_gone(now);
    }
    pub fn is_far(&self) -> bool { self.far.load(Ordering::Relaxed) }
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
    /// Programs connected to rigctld, told to each hub.
    programs: AtomicUsize,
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
    pub fn new(slot: Slot, wait: Duration) -> HubLink { HubLink { slot, mine: Mutex::new(None), wait, programs: AtomicUsize::new(0) } }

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
    fn clients(&self, n: usize) {
        self.programs.store(n, Ordering::SeqCst);
        if let Some(h) = lock(&self.slot).as_ref() {
            h.programs(n);
        }
    }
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
            hub.programs(self.programs.load(Ordering::SeqCst));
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

    pub fn loads(&self) -> u32 { self.loads.load(Ordering::SeqCst) }

    /// A link that opened: kept, unless the page that asked for it (at `loads`) has gone meanwhile; then it is closed.
    pub fn keep(&self, hub: Arc<Hub>, loads: u32) -> Result<(), String> {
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

#[cfg(test)]
#[path = "hub_tests.rs"]
mod tests;

//! The radio's link in the app: the hub (docs/reports/app-hub.md). It owns the serial port; the page, the rigctld
//! server and later remote clients are its clients. It lends the radio's control to one holder at a time, passes PTT
//! repeats through and sends PTT off when the keyed client goes or its repeats stop for 1 s, keeps the session open
//! with its own PING every 2 s, and ends every client's control when the radio ends the app's (ACCESS reason 6). It
//! adds no TX path: every frame it sends the radio is a client's, or PING, PONG, PTT off or BYE.

use std::collections::{BTreeMap, HashMap};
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
    pub const PTT: u8 = 0x30;
    pub const PTT_STATE: u8 = 0x31;
    pub const TX_STATE: u8 = 0x34;
    pub const SPECTRUM: u8 = 0x40;
    pub const TEXT_STATE_GET: u8 = 0x53;
    pub const MEM_GET: u8 = 0x60;
    pub const CHAN_INFO_GET: u8 = 0x63;
    pub const CHAN_READ: u8 = 0x65;
    pub const LOG_GET: u8 = 0x68;
    pub const MENU_READ: u8 = 0x80;
    pub const SET_GET: u8 = 0x83;
    pub const SETTING: u8 = 0x84;
    pub const SET_VALUE: u8 = 0x86;
    pub const SET_DESC: u8 = 0x87;
    pub const UPDATE_GET: u8 = 0xBF;
    pub const KEY: u8 = 0x32;
    pub const MEM_SET: u8 = 0x62;
    pub const CHAN_SET: u8 = 0x6C;
    pub const SET_STEP: u8 = 0x85;
    pub const SET_TEXT: u8 = 0x89;
    pub const KEY_SET: u8 = 0xA1;
    pub const KEY_CLEAR: u8 = 0xA2;
    pub const TIME_SET: u8 = 0xA6;
    pub const FW_UPDATE: u8 = 0xB6;
    pub const UPDATE_BEGIN: u8 = 0xB8;
    pub const UPDATE_CHUNK: u8 = 0xBA;
    pub const UPDATE_END: u8 = 0xBC;
    pub const PAIR: u8 = 0xC8;
    pub const PAIR_RESULT: u8 = 0xC9;
    pub const PAIR_LIST: u8 = 0xCA;
    pub const PAIR_ENTRY: u8 = 0xCB;
    pub const PAIR_REVOKE: u8 = 0xCC;
    pub const REMOTE: u8 = 0xCD;
    pub const RELAY: u8 = 0xCE;
    pub const TEXT_SEND: u8 = 0x51;
    pub const LOG_ADD: u8 = 0x6B;
    pub const AUDIO: u8 = 0x70;
    pub const FT8_CTL: u8 = 0x91;
    pub const FT8_CLOCK: u8 = 0x93;
    pub const FT8_STATION: u8 = 0x95;
    pub const FT8_SEND: u8 = 0x96;
    pub const PACKET: u8 = 0x98;
    pub const JS8_TABLE: u8 = 0x9C;
    pub const JS8_CTL: u8 = 0x9D;
    pub const JS8_SEND: u8 = 0x9E;
    pub const KEY_LIST: u8 = 0xA0;
    pub const SAT_LIST: u8 = 0xAA;
    pub const SAT_SET: u8 = 0xAB;
    pub const SAT_CLEAR: u8 = 0xAC;
    pub const SAT_CTL: u8 = 0xAD;
    pub const SSTV_SEND: u8 = 0xB1;
    pub const SSTV_PUT: u8 = 0xB2;
    pub const FLASH_READ: u8 = 0xBD;
}

pub const LISTEN: u8 = 0;
pub const CONTROL: u8 = 2;
/// ACCESS reasons (oproto.js ACCESS_REASONS).
pub const REASON_OTHER: u8 = 3;
pub const REASON_GIVEN_BACK: u8 = 5;
pub const REASON_TAKEN_BACK: u8 = 6;
/// ERROR's listen-only code.
pub const ERR_LISTEN_ONLY: u8 = 4;
pub const ERR_BAD_LENGTH: u8 = 2;
pub const ERR_BAD_VALUE: u8 = 3;
pub const ERR_TX_REFUSED: u8 = 9;
pub const ERR_LINK: u8 = 15;
pub const ERR_ROLE: u8 = 16;

/// The detail byte of the hub's own refusals of a paired remote (protocol §2 6; the radio checks the same again).
pub mod why {
    pub const FLASHING: u8 = 1;
    pub const SETTINGS: u8 = 2;
    pub const POWER_OFF: u8 = 3;
    pub const KEYS: u8 = 4;
    pub const PAIRING: u8 = 5;
    pub const EXPIRED: u8 = 6;
    /// A type the guest's allow-list (`GUEST_MAY`) doesn't name.
    pub const GUEST: u8 = 7;
    /// A type a full session's allow-list (`READS`, `GUEST_MAY` and `FULL_MAY`) doesn't name.
    pub const UNNAMED: u8 = 8;
    /// A paired remote whose record holds no slot on the radio's paired list (paired before RELAY, or that pairing
    /// was lost): its frames are refused, never sent bare.
    pub const NO_SLOT: u8 = 9;
    /// ERROR 3: a sequence at or behind the last one this connection sent.
    pub const REPLAYED: u8 = 0xE1;
    /// ERROR 9: PTT on after the hub ended this client's key-up for stopped repeats; PTT off first.
    pub const STALE: u8 = 0xE2;
}

/// The rows that can switch the radio off: the low-voltage cutoff (item 0x1008) and its level (0x4000 + 387).
pub const POWER_OFF_ITEMS: [u16; 2] = [0x1008, 0x4000 + 387];

pub const PING_EVERY: Duration = Duration::from_millis(2000);
pub const PTT_LAPSE: Duration = Duration::from_millis(1000);
pub const PTT_REPEAT: Duration = Duration::from_millis(250);
const ROUTE_AGE: Duration = Duration::from_secs(5);
/// PAIR's route lasts as long as the radio's prompt can (60 s), so its PAIR_RESULT never goes to every client.
const PAIR_ROUTE_AGE: Duration = Duration::from_secs(65);
const REPLY_WAIT: Duration = Duration::from_millis(1000);
/// What HubLink waits for; the rest (METERS, SPECTRUM, PONG) never reaches its queue.
const LINK_READS: &[u8] = &[t::STATE, t::SETTING, t::PTT_STATE, t::ERROR];
/// HubLink's queue: frames past it are dropped, so an idle client can't grow it (each request drains it first).
const LINK_QUEUE: usize = 64;

/// What a client without the lend may send: reads, and the session's own frames. PTT off too (`may_send`).
const READS: &[u8] = &[
    t::HELLO, t::BYE, t::PING, t::PONG, t::CONTROL, t::STATE_GET, t::SUBSCRIBE, t::SET_GET, t::MENU_READ, t::MEM_GET,
    t::CHAN_INFO_GET, t::CHAN_READ, t::LOG_GET, t::TEXT_STATE_GET, t::SET_DESC, t::UPDATE_GET,
];
/// Radio frames every client gets whatever their sequence number.
const TO_ALL: &[u8] = &[t::METERS, t::TX_STATE, t::SPECTRUM, t::PTT_STATE, t::PONG];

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

/// A paired remote device's role (protocol §2 6): full does all the computer's app does but switch the radio off;
/// a guest operates within the owner's TX range and protections, with no flashing, settings or keys.
#[derive(Clone, Copy, Debug, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Level {
    Full,
    Guest,
}

/// What a remote client was let in with: its role and when its session ends (a guest's cap, the record's expiry).
#[derive(Clone, Copy, Debug)]
pub struct Grant {
    pub level: Level,
    pub until: Option<Instant>,
    /// The device's slot on the radio's paired list (PAIR_RESULT byte 1); None: its frames are refused (`why::NO_SLOT`).
    pub slot: Option<u8>,
    /// The radio's id for the device (`remote::device_id`), sent with the slot in RELAY.
    pub device: (u32, u32),
}

/// RELAY's inner payload at most (protocol 0xCE): its 10-byte header and the inner payload fit one frame.
pub const RELAY_INNER_MAX: usize = PAYLOAD_MAX - 10;

/// A paired remote's frames the hub's own session answers or sends as its own (a remote's CONTROL asks for the
/// hub's control): never wrapped in RELAY, which the radio refuses them in.
const NOT_RELAYED: &[u8] = &[t::HELLO, t::BYE, t::PING, t::PONG, t::CONTROL];

/// RELAY's payload: the slot, the device id, the inner type and payload.
fn relay_payload(slot: u8, (lo, hi): (u32, u32), ty: u8, p: &[u8]) -> Vec<u8> {
    let mut b = Vec::with_capacity(10 + p.len());
    b.push(slot);
    b.extend_from_slice(&lo.to_le_bytes());
    b.extend_from_slice(&hi.to_le_bytes());
    b.push(ty);
    b.extend_from_slice(p);
    b
}

/// KEY (the radio's own keys, which reach every menu) from a full remote session: allowed (the owner's yes, 21 Dec
/// 2026); a guest's is refused. The radio runs each relayed message as a remote session (opctl_relay_begin), so a
/// relayed KEY's page refuses the low-voltage cutoff rows and nothing remote switches the radio off; no KEY id
/// reaches the power key, whose own pin the radio reads (docs/protocol.md 2 6; firmware at remote-key e5e4fb4f).
/// This is the one place to close it again.
pub const REMOTE_KEY_FOR_FULL: bool = true;

/// What a guest may send besides `READS`: operating, never storing (protocol §2 6). An allow-list, so a type added
/// later is refused until it is named here. JS8_SEND action 4 (automatic replies, held until restart) is refused apart.
const GUEST_MAY: &[u8] = &[
    t::PTT, t::STATE_SET, t::TEXT_SEND, t::AUDIO, t::FT8_CTL, t::FT8_SEND, t::PACKET, t::JS8_TABLE, t::JS8_CTL,
    t::JS8_SEND, t::KEY_LIST, t::SAT_LIST, t::SAT_CTL, t::SSTV_SEND, t::SSTV_PUT,
];

/// What a full session may send besides `READS` and `GUEST_MAY`: an allow-list too, so a type added later is refused
/// until it is named here (review of #269, point 3). KEY still waits on `REMOTE_KEY_FOR_FULL`, and the rows that
/// switch the radio off are refused apart. FLASH_READ is left out: it is the backup before a flash, which no remote does.
/// TIME_SET is left out too: the radio refuses it to every remote (oppair.c:93), so the hub refuses it itself.
const FULL_MAY: &[u8] = &[
    t::KEY, t::SET_VALUE, t::SET_STEP, t::SET_TEXT, t::MEM_SET, t::CHAN_SET, t::KEY_CLEAR, t::LOG_ADD,
    t::FT8_CLOCK, t::FT8_STATION, t::SAT_SET, t::SAT_CLEAR, t::PAIR_LIST, t::PAIR_REVOKE,
];

/// Why a paired remote's frame can't go in RELAY: no slot on the radio's list (ERROR 16), or a payload RELAY can't
/// hold (ERROR 2, bad length).
fn relay_refusal(g: &Grant, f: &Frame) -> Option<(u8, u8)> {
    if g.slot.is_none() {
        Some((ERR_ROLE, why::NO_SLOT))
    } else if f.payload.len() > RELAY_INNER_MAX {
        Some((ERR_BAD_LENGTH, 0))
    } else {
        None
    }
}

/// The hub's own role check of a paired remote's frame: Some((ERROR code, detail)) refuses it. Every remote: no
/// REMOTE or PAIR of its own (the app says who it is and pairs through the radio's prompt), no crypt key over the LAN
/// (ERROR 15, as the radio answers any link but USB and Bluetooth), no flashing (until the update job), KEY from a
/// full session only (`REMOTE_KEY_FOR_FULL`), and no row that switches the radio off. A guest also: no settings (TIME_SET too), no paired
/// list or revoke, no JS8 automatic replies, and nothing outside `READS` and `GUEST_MAY`. A full session: nothing
/// outside `READS`, `GUEST_MAY` and `FULL_MAY` (ERROR 16, `why::UNNAMED`).
pub fn remote_rule(level: Level, ty: u8, p: &[u8]) -> Option<(u8, u8)> {
    let item = if p.len() >= 2 { Some(u16::from_le_bytes([p[0], p[1]])) } else { None };
    match ty {
        t::REMOTE | t::PAIR => return Some((ERR_ROLE, why::PAIRING)),
        t::KEY_SET => return Some((ERR_LINK, 0)),
        t::FW_UPDATE | t::UPDATE_BEGIN | t::UPDATE_CHUNK | t::UPDATE_END => return Some((ERR_ROLE, why::FLASHING)),
        t::KEY if level == Level::Guest || !REMOTE_KEY_FOR_FULL => return Some((ERR_ROLE, why::KEYS)),
        t::SET_VALUE | t::SET_STEP | t::SET_TEXT if item.map_or(false, |i| POWER_OFF_ITEMS.contains(&i)) => {
            return Some((ERR_ROLE, why::POWER_OFF))
        }
        _ => {}
    }
    if level == Level::Full {
        return if READS.contains(&ty) || GUEST_MAY.contains(&ty) || FULL_MAY.contains(&ty) {
            None
        } else {
            Some((ERR_ROLE, why::UNNAMED))
        };
    }
    match ty {
        t::SET_VALUE | t::SET_STEP | t::SET_TEXT | t::MEM_SET | t::CHAN_SET | t::KEY_CLEAR | t::TIME_SET => {
            Some((ERR_ROLE, why::SETTINGS))
        }
        t::JS8_SEND if p.first() == Some(&4) => Some((ERR_ROLE, why::SETTINGS)),
        t::PAIR_LIST | t::PAIR_REVOKE => Some((ERR_ROLE, why::PAIRING)),
        _ if READS.contains(&ty) || GUEST_MAY.contains(&ty) => None,
        _ => Some((ERR_ROLE, why::GUEST)),
    }
}

/// A frame that starts TX with no PTT frame, or stops it: (kind, true for a start). The kinds: 1 FT8 and FT4, 2 JS8's
/// sends, 3 JS8's automatic replies, 4 PACKET, 0x100 + target each TEXT_SEND target.
fn send_kind(ty: u8, p: &[u8]) -> Option<(u16, bool)> {
    let a = p.first().copied().unwrap_or(0);
    match ty {
        t::FT8_SEND => Some((1, a != 0)),
        t::JS8_SEND if a == 4 => Some((3, p.get(1..3).map_or(false, |v| v != [0, 0]))),
        t::JS8_SEND => Some((2, a != 0)),
        t::PACKET => Some((4, true)),
        t::TEXT_SEND => Some((0x100 | a as u16, p.len() > 2)),
        _ => None,
    }
}

/// The frame that stops a kind of `send_kind` (protocol §3: each needs no control).
fn send_stop(kind: u16) -> (u8, Vec<u8>) {
    match kind {
        1 => (t::FT8_SEND, vec![0, 0, 0, 0]),
        2 => (t::JS8_SEND, vec![0, 0, 0]),
        3 => (t::JS8_SEND, vec![4, 0, 0]),
        4 => (t::PTT, vec![0]),
        k => (t::TEXT_SEND, vec![(k & 0xFF) as u8, 2]),
    }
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

/// Today's policy: nothing is refused by role.
pub fn allow_all(_: Role, _: u8, _: &[u8]) -> Option<u8> { None }

struct Client {
    role: Role,
    sink: Sink,
    dec: Decoder,
    /// A paired remote's role and session end; None for the page, rigctld and the tests' bare remotes.
    grant: Option<Grant>,
    last_seq: Option<u8>,
    /// The hub ended this client's key-up for stopped repeats: PTT on is refused until it sends PTT off.
    latched: bool,
    /// The radio's list no longer holds this remote's slot (`slot_answer`): remote.rs clears its record's slot.
    dropped: bool,
}

struct Inner {
    clients: BTreeMap<u32, Client>,
    next: u32,
    seq: u8,
    /// The radio's sequence: the client, its own sequence, when the route ends, and whether it is a PAIR's.
    routes: HashMap<u8, (u32, u8, Instant, bool)>,
    /// The sends (`send_kind`) a paired remote started and nobody has stopped or replaced since: stopped when it goes.
    sends: Vec<(u16, u32)>,
    /// The hub's own PAIR_LIST (`check_slot`) by its sequence: the remote it checks, and when the check is given up.
    slot_checks: HashMap<u8, (u32, Instant)>,
    dec: Decoder,
    ack: Option<Vec<u8>>,
    access: u8,
    holder: Option<Holder>,
    keyed_by: Option<u32>,
    /// `keyed_by`'s own PTT off went to the radio bare: `keyed_by` clears at the radio's PTT_STATE off, latching nobody.
    releasing: bool,
    /// The radio said PTT_STATE on since `keyed_by`'s key-up began. The radio answers in order, so a PTT_STATE off
    /// as asked (reason 0) before that answers an earlier unkey, not this key-up.
    key_on: bool,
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
    /// The next sequence, never one a waiting PAIR holds.
    fn next_seq(&mut self) -> u8 {
        for _ in 0..256 {
            self.seq = self.seq.wrapping_add(1);
            if !self.routes.get(&self.seq).map_or(false, |r| r.3) && !self.slot_checks.contains_key(&self.seq) {
                break;
            }
        }
        self.seq
    }
    /// A paired remote's sends stop: its own detach, or its hold of control ended.
    fn end_sends(&mut self, id: u32) {
        let mine: Vec<u16> = self.sends.iter().filter(|s| s.1 == id).map(|s| s.0).collect();
        self.sends.retain(|s| s.1 != id);
        for k in mine {
            let (ty, p) = send_stop(k);
            self.hub_send(ty, &p);
        }
    }
    /// Asks the radio's list whether it still holds remote `id`'s slot (PAIR_LIST on the hub's own session, which gets
    /// the ids); `slot_answer` reads the answer. One check per remote at a time.
    fn check_slot(&mut self, id: u32, now: Instant) {
        self.slot_checks.retain(|_, c| c.1 > now);
        let Some(slot) = self.clients.get(&id).and_then(|c| c.grant).and_then(|g| g.slot) else { return };
        if self.slot_checks.values().any(|c| c.0 == id) {
            return;
        }
        let s = self.next_seq();
        self.slot_checks.insert(s, (id, now + ROUTE_AGE));
        self.to_radio(t::PAIR_LIST, s, &[slot]);
    }
    /// PAIR_ENTRY for `check_slot`. When the slot is empty, holds another device or is past its expiry (bytes 12-15,
    /// by this computer's clock), the remote's grant loses the slot (its frames are refused here from now on,
    /// `why::NO_SLOT`), remote.rs clears its record's, and its hold of control ends. A slot still held changes nothing:
    /// the ERROR 16 was the radio's role check.
    fn slot_answer(&mut self, id: u32, p: &[u8]) {
        let Some(c) = self.clients.get_mut(&id) else { return };
        let Some(mut g) = c.grant else { return };
        let Some(slot) = g.slot else { return };
        let u = |i: usize| p.get(i..i + 4).map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
        let now_s = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
        let held = p.first() == Some(&slot)
            && p.get(2) == Some(&1)
            && u(4) == Some(g.device.0)
            && u(8) == Some(g.device.1)
            && u(12).map_or(true, |e| e == 0 || now_s < u64::from(e));
        if held {
            return;
        }
        g.slot = None;
        c.grant = Some(g);
        c.dropped = true;
        if self.holder == Some(Holder::Remote(id)) {
            if self.keyed_by == Some(id) {
                self.unkey();
            }
            self.end_sends(id);
            self.holder = None;
            self.reply(id, t::ACCESS, 0, &[LISTEN, REASON_OTHER]);
        }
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
        self.releasing = false;
        if self.keyed_by.take().is_some() {
            self.hub_send(t::PTT, &[0]);
        }
    }
    fn detach(&mut self, id: u32) {
        if self.clients.remove(&id).is_none() {
            return;
        }
        if self.keyed_by == Some(id) {
            self.unkey();
        }
        self.end_sends(id);
        if self.holder == Some(Holder::Remote(id)) {
            self.holder = None;
        }
    }
    fn drop_gone(&mut self) {
        while let Some(id) = self.gone.pop() {
            self.detach(id);
        }
    }
    /// Sends a client's frame on the hub's session, on a sequence of its own whose answer goes back to that client.
    /// A paired remote's frame goes inside RELAY with its slot and device id, so the radio runs it as that device,
    /// with its own record's role; the page's and rigctld's frames go as they are.
    fn forward(&mut self, id: u32, f: &Frame, now: Instant) {
        let grant = self.clients.get(&id).and_then(|c| c.grant).filter(|_| !NOT_RELAYED.contains(&f.ty));
        let relayed = match grant {
            None => None,
            Some(g) => match relay_refusal(&g, f) {
                Some((code, detail)) => {
                    self.reply(id, t::ERROR, f.seq, &[code, f.ty, f.seq, detail]);
                    return;
                }
                None => Some(relay_payload(g.slot.unwrap_or(0), g.device, f.ty, &f.payload)),
            },
        };
        let s = self.next_seq();
        let pair = f.ty == t::PAIR;
        self.routes.insert(s, (id, f.seq, now + if pair { PAIR_ROUTE_AGE } else { ROUTE_AGE }, pair));
        match relayed {
            Some(b) => self.to_radio(t::RELAY, s, &b),
            None => self.to_radio(f.ty, s, &f.payload),
        }
    }

    /// A paired remote's frame before anything else: its session's end, a replayed sequence, its role, a stale
    /// key-up. Some(None): dropped without an answer (the session ended).
    fn remote_check(&mut self, id: u32, f: &Frame, now: Instant) -> Option<Option<(u8, u8)>> {
        let c = self.clients.get_mut(&id)?;
        let g = c.grant?;
        if g.until.map_or(false, |u| now >= u) {
            self.gone.push(id);
            return Some(Some((ERR_ROLE, why::EXPIRED)));
        }
        if let Some(last) = c.last_seq {
            let d = f.seq.wrapping_sub(last);
            if d == 0 || d > 127 {
                return Some(Some((ERR_BAD_VALUE, why::REPLAYED)));
            }
        }
        c.last_seq = Some(f.seq);
        if let Some(r) = remote_rule(g.level, f.ty, &f.payload) {
            return Some(Some(r));
        }
        // Checked before anything else is done with it (a key-up, a send), so a frame that can't go is never half done.
        if !NOT_RELAYED.contains(&f.ty) {
            if let Some(r) = relay_refusal(&g, f) {
                return Some(Some(r));
            }
        }
        // A remote with no slot can't take control either: the hub would ask the radio for it on its behalf.
        if f.ty == t::CONTROL && f.payload.first().copied().unwrap_or(0) != 0 && g.slot.is_none() {
            return Some(Some((ERR_ROLE, why::NO_SLOT)));
        }
        if f.ty == t::PTT {
            if f.payload.first().copied().unwrap_or(0) == 0 {
                c.latched = false;
            } else if c.latched {
                return Some(Some((ERR_TX_REFUSED, why::STALE)));
            }
        }
        None
    }

    fn client_frame(&mut self, id: u32, f: Frame, now: Instant, policy: &Policy) {
        let role = match self.clients.get(&id) {
            Some(c) => c.role,
            None => return,
        };
        if let Some(refusal) = self.remote_check(id, &f, now) {
            if let Some((code, detail)) = refusal {
                self.reply(id, t::ERROR, f.seq, &[code, f.ty, f.seq, detail]);
            }
            return;
        }
        match f.ty {
            t::PING => self.reply(id, t::PONG, f.seq, &f.payload),
            t::BYE | t::PONG => {}
            t::HELLO if role == Role::Remote && self.ack.is_some() => {
                let mut ack = self.ack.clone().unwrap_or_default();
                if ack.len() > 10 {
                    ack[10] = if self.lend(id) && self.access == CONTROL { CONTROL } else { LISTEN };
                }
                self.reply(id, t::HELLO_ACK, f.seq, &ack);
            }
            t::CONTROL if f.payload.first().copied().unwrap_or(0) != 0 => {
                let free = match role {
                    Role::Local => true,
                    Role::Remote => self.holder.is_none() || self.holder == Some(Holder::Remote(id)),
                };
                if !free {
                    self.reply(id, t::ACCESS, f.seq, &[LISTEN, REASON_OTHER]);
                    return;
                }
                // Whoever keyed (another remote, the page, rigctld) loses the key-up with control.
                if self.keyed_by.map_or(false, |k| k != id) {
                    self.unkey();
                }
                if let Some(Holder::Remote(r)) = self.holder {
                    if r != id {
                        self.end_sends(r);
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
                    self.holder = None;
                    self.forward(id, &f, now);
                }
                Role::Remote => {
                    if self.holder == Some(Holder::Remote(id)) {
                        if self.keyed_by == Some(id) {
                            self.unkey();
                        }
                        self.end_sends(id);
                        self.holder = None;
                    }
                    self.reply(id, t::ACCESS, f.seq, &[LISTEN, REASON_GIVEN_BACK]);
                }
            },
            ty => {
                let read = READS.contains(&ty) || (ty == t::PTT && f.payload.first().copied().unwrap_or(0) == 0);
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
                if let Some((kind, start)) = send_kind(ty, &f.payload) {
                    self.sends.retain(|s| s.0 != kind);
                    if start && self.clients.get(&id).map_or(false, |c| c.grant.is_some()) {
                        self.sends.push((kind, id));
                    }
                }
                if ty == t::PTT {
                    if f.payload.first().copied().unwrap_or(0) != 0 {
                        if self.keyed_by != Some(id) || self.releasing {
                            self.key_on = false;
                        }
                        self.keyed_by = Some(id);
                        self.releasing = false;
                        self.ptt_at = now;
                    } else if self.keyed_by == Some(id) {
                        // The keyer's PTT off goes bare on the hub's session, which holds control, so the radio runs
                        // it even when it refuses that remote's slot (revoked or expired at the radio). Another
                        // client's PTT off goes as it came and leaves `keyed_by` alone.
                        self.releasing = true;
                        let s = self.next_seq();
                        self.routes.insert(s, (id, f.seq, now + ROUTE_AGE, false));
                        self.to_radio(t::PTT, s, &[0]);
                        return;
                    }
                }
                self.forward(id, &f, now);
            }
        }
    }

    fn radio_frame(&mut self, f: Frame, now: Instant) {
        match f.ty {
            t::PING => {
                self.to_radio(t::PONG, f.seq, &f.payload);
                return;
            }
            t::HELLO_ACK => {
                self.access = f.payload.get(10).copied().unwrap_or(LISTEN);
                self.ack = Some(f.payload.clone());
            }
            t::ACCESS => {
                self.access = f.payload.first().copied().unwrap_or(LISTEN);
                if self.access != CONTROL {
                    // The radio ended the app's control (reason 6: its operator took it back): every client's ends.
                    self.holder = None;
                    self.keyed_by = None;
                    self.releasing = false;
                    self.to_all(&frame(f.ty, f.seq, &f.payload));
                    return;
                }
            }
            t::PTT_STATE => {
                self.on_air = f.payload.first().copied().unwrap_or(0) != 0;
                let asked = f.payload.get(1).copied().unwrap_or(0) == 0;
                if self.on_air {
                    self.key_on = self.keyed_by.is_some();
                } else if self.releasing {
                    // The keyer's own unkey has run: nobody is latched.
                    self.keyed_by = None;
                    self.releasing = false;
                } else if self.keyed_by.is_some() && !self.key_on && asked {
                    // The answer to an earlier unkey, late: this key-up stays held, nobody is latched, and the hub's
                    // 1 s lapse still covers it. A refusal of this key-up (reason 1) or a trip latches as below.
                } else {
                    // The radio ended the key-up (a trip, the TX timer, its operator): a remote that held it is latched,
                    // so its next PTT on repeat can't key again until it sends PTT off.
                    if let Some(k) = self.keyed_by.take() {
                        if let Some(c) = self.clients.get_mut(&k) {
                            c.latched = c.grant.is_some();
                        }
                    }
                }
            }
            t::METERS => self.meters = Some((f.payload.clone(), now)),
            _ => {}
        }
        // The answer to the hub's own PAIR_LIST (`check_slot`) goes to nobody.
        if matches!(f.ty, t::PAIR_ENTRY | t::PAIR_RESULT | t::ERROR) {
            if let Some((id, _)) = self.slot_checks.remove(&f.seq) {
                if f.ty == t::PAIR_ENTRY {
                    self.slot_answer(id, &f.payload);
                }
                return;
            }
        }
        let routed = if TO_ALL.contains(&f.ty) {
            None
        } else if f.ty == t::PAIR_RESULT {
            self.routes.remove(&f.seq)
        } else {
            self.routes.get(&f.seq).copied()
        };
        match routed {
            Some((id, seq, _, _)) if self.clients.contains_key(&id) => {
                // ERROR 16 to a remote's RELAY: its slot may be gone (a revoke or a reset at the radio), or the radio's
                // role check refused the frame (detail 0 too). Only the radio's list tells which: never cleared here.
                if f.ty == t::ERROR && f.payload.first() == Some(&ERR_ROLE) {
                    self.check_slot(id, now);
                }
                // An ERROR names the sequence it answers in byte 2: the client's own, not the hub's.
                let mut p = f.payload.clone();
                if f.ty == t::ERROR && p.len() >= 3 {
                    p[2] = seq;
                }
                self.reply(id, f.ty, seq, &p)
            }
            Some(_) => {}
            // A pairing's answer goes only to the client that asked: its device id isn't in it.
            None if f.ty == t::PAIR_RESULT => {}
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
                sends: Vec::new(),
                slot_checks: HashMap::new(),
                dec: Decoder::default(),
                ack: None,
                access: LISTEN,
                holder: None,
                keyed_by: None,
                releasing: false,
                key_on: false,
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
        g.clients.insert(id, Client { role, sink, dec: Decoder::default(), grant: None, last_seq: None, latched: false, dropped: false });
        id
    }

    /// A paired remote (remote.rs): checked by `remote_rule`, its sequence and its session's end before the rest.
    pub fn attach_remote(&self, grant: Grant, sink: Sink) -> u32 {
        let mut g = lock(&self.inner);
        g.next += 1;
        let id = g.next;
        let c = Client { role: Role::Remote, sink, dec: Decoder::default(), grant: Some(grant), last_seq: None, latched: false, dropped: false };
        g.clients.insert(id, c);
        id
    }

    /// A client goes: PTT off at once if it was keyed, and a remote's hold ends.
    pub fn detach(&self, id: u32) {
        let mut g = lock(&self.inner);
        g.detach(id);
        g.drop_gone();
    }

    pub fn has_client(&self, id: u32) -> bool { lock(&self.inner).clients.contains_key(&id) }

    /// Whether the radio dropped remote `id`'s slot since the last call (`slot_answer`): remote.rs clears its record's.
    pub fn take_dropped(&self, id: u32) -> bool {
        lock(&self.inner).clients.get_mut(&id).map_or(false, |c| std::mem::take(&mut c.dropped))
    }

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
        g.drop_gone();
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
        g.drop_gone();
    }

    /// Every 50 ms or so: PING every 2 s once the session is open, PTT off when the keyed client's repeats stop.
    pub fn tick(&self) {
        let now = (self.clock)();
        let mut g = lock(&self.inner);
        g.routes.retain(|_, r| now < r.2);
        if g.keyed_by.is_some() && now.saturating_duration_since(g.ptt_at) >= PTT_LAPSE {
            let k = g.keyed_by.filter(|_| !g.releasing);
            g.unkey();
            if let Some(c) = k.and_then(|k| g.clients.get_mut(&k)) {
                c.latched = c.grant.is_some();
            }
        }
        let ended: Vec<u32> = g
            .clients
            .iter()
            .filter(|(_, c)| c.grant.and_then(|x| x.until).map_or(false, |u| now >= u))
            .map(|(id, _)| *id)
            .collect();
        for id in ended {
            g.deliver(id, Delivery::Lost("session ended".into()));
            g.gone.push(id);
        }
        if g.ack.is_some() && !g.closed && g.ping_at.map_or(true, |p| now.saturating_duration_since(p) >= PING_EVERY) {
            g.ping_at = Some(now);
            let token = (now.saturating_duration_since(g.born).as_millis() as u32).to_le_bytes();
            g.hub_send(t::PING, &token);
        }
        g.drop_gone();
    }

    /// The page closed the link: PTT off if keyed, BYE, every client told, then the port let go.
    pub fn close(&self) {
        {
            let mut g = lock(&self.inner);
            g.unkey();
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
        g.drop_gone();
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
        g.drop_gone();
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
        Box::new(allow_all),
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
    *lock(&state.slot) = Some(hub);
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

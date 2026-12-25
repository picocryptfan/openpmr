// A rigctld-protocol server on 127.0.0.1, off by default, so WSJT-X, JS8Call, fldigi and loggers share the radio
// through the app with Hamlib's NET rigctl model (2) while the app keeps the radio's link. The server parses
// Hamlib's text commands and maps each onto the link (docs/protocol.md): STATE, STATE_SET, METERS, PTT and the
// settings row "Antenna tuner". The page does the link work (web/rigctl.js answers each `Op` through its own Session
// and PTT path), so PTT from a client goes through the same radio TX gate as the app's own button. Anything with no
// link mapping answers Hamlib's "not available" (RPRT -11), never a made-up value. Set-up: docs/rigctld.md.

use serde::{Deserialize, Serialize};
use std::collections::{BTreeMap, HashMap};
use std::io::{BufRead, BufReader, Write};
use std::net::{Shutdown, SocketAddr, TcpListener, TcpStream};
use std::sync::atomic::{AtomicBool, AtomicU64, AtomicUsize, Ordering};
use std::sync::{mpsc, Arc, Mutex, MutexGuard};
use std::thread::JoinHandle;
use std::time::{Duration, Instant};

// Hamlib's error codes (include/hamlib/rig.h, rig_errcode_e), sent negated as "RPRT -n".
pub const EINVAL: i32 = 1;
pub const ETIMEOUT: i32 = 5;
pub const EIO: i32 = 6;
pub const EINTERNAL: i32 = 7;
pub const EPROTO: i32 = 8;
pub const ERJCTED: i32 = 9;
pub const ENAVAIL: i32 = 11;

// rmode_t bits, setting_t bits and VFO names (rig.h)
const M_AM: u64 = 1 << 0;
const M_CW: u64 = 1 << 1;
const M_USB: u64 = 1 << 2;
const M_LSB: u64 = 1 << 3;
const M_FM: u64 = 1 << 5;
const M_PKTLSB: u64 = 1 << 10;
const M_PKTUSB: u64 = 1 << 11;
const MODES: u64 = M_AM | M_CW | M_USB | M_LSB | M_FM | M_PKTLSB | M_PKTUSB;
const L_RFPOWER: u64 = 1 << 12;
const L_SWR: u64 = 1 << 28;
const L_STRENGTH: u64 = 1 << 30;
const L_RFPOWER_METER_WATTS: u64 = 1 << 39;
const F_TUNER: u64 = 1 << 30;

/// The link's modes (docs/protocol.md, Modes) by number, with Hamlib's names. 3 (CW reverse) is taken as CW.
const LINK_MODES: [(u8, &str); 7] =
    [(0, "LSB"), (1, "USB"), (2, "CW"), (4, "AM"), (5, "FM"), (6, "PKTLSB"), (7, "PKTUSB")];
/// The settings row "Antenna tuner" (firmware/settings, store id 566, on/off) as a settings-link item (0x4000 + id).
pub const TUNER_ITEM: u16 = 0x4000 + 566;
/// The radio's power steps (STATE's power step, 1.6): RFPOWER 1.0 is step 25.
const POWER_STEPS: u8 = 25;
/// The settings row "100 % means 20 W" (store id 1014, on/off): on, RFPOWER 1.0 is 20 W, as the radio's own CAT takes it.
const PCT_ITEM: u16 = 0x4000 + 1014;
const FULL_DW: f64 = 200.0;
/// Ham bands lie further apart than this: a dial moved by less since a mode was set is taken as on the same band.
const BANDS_APART_HZ: u32 = 1_000_000;
/// METERS older than this (the app takes them at 5 Hz) count as none.
const METERS_MAX_AGE_MS: u32 = 2000;
/// The default quiet time: a client's key-up ends when the client has sent nothing for this long; there is no other
/// limit of the app's own (the radio's TX timer, when on, ends any key-up). Above the longest poll interval WSJT-X and
/// JS8Call offer (99 s, their CAT poll spin box), so a WSPR transmission (about 110 s) from a program that keeps polling
/// goes on. The page's setting picks a longer one or Off (`quiet_setting`), for fldigi, which sends nothing while keyed.
pub const KEY_QUIET: Duration = Duration::from_secs(120);

/// The page's quiet time setting, in seconds, as the server takes it: none given is `KEY_QUIET`, 0 is Off (None: a
/// key-up then ends only at the program's unkey, its disconnect or the server stopping).
pub fn quiet_setting(secs: Option<u64>) -> Option<Duration> {
    match secs {
        None => Some(KEY_QUIET),
        Some(0) => None,
        Some(s) => Some(Duration::from_secs(s)),
    }
}
/// The most clients at once; more are closed as they connect.
const MAX_CLIENTS: usize = 16;

/// A lock that a panicked client thread can't poison for the others.
fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

/// What the server asks of the link. web/rigctl.js answers each through the page's Session.
#[derive(Serialize, Clone, Debug, PartialEq)]
#[serde(tag = "op", rename_all = "snake_case")]
pub enum Op {
    State,
    SetState { fields: SetFields },
    Meters,
    Ptt { on: bool },
    GetSetting { item: u16 },
    SetSetting { item: u16, value: i32 },
}

/// STATE_SET's fields; only those present are sent.
#[derive(Serialize, Clone, Debug, Default, PartialEq)]
pub struct SetFields {
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rx_hz: Option<u32>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tx_hz: Option<u32>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub mode: Option<u8>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub filter_hz: Option<u16>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub power_step: Option<u8>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub power_dw: Option<u16>,
}

/// The page's answer: the fields its op fills (STATE's, METERS' with their age, PTT's, a setting's value).
#[derive(Deserialize, Clone, Debug, Default, PartialEq)]
#[serde(default)]
pub struct Answer {
    pub rx_hz: Option<u32>,
    pub tx_hz: Option<u32>,
    pub mode: Option<u8>,
    pub flags: Option<u8>,
    pub filter_hz: Option<u16>,
    pub power_step: Option<u8>,
    /// The watts set, 0.1 W; none while the power is a step.
    pub power_dw: Option<u16>,
    /// What the power in use gives, 0.1 W, by the radio's tables; none where it doesn't say.
    pub drive_dw: Option<u16>,
    pub signal_dbm_x10: Option<i16>,
    pub fwd_dw: Option<u16>,
    pub swr_x100: Option<u16>,
    pub age_ms: Option<u32>,
    pub on: Option<bool>,
    pub value: Option<i32>,
}

/// Why the link could not do it.
#[derive(Deserialize, Clone, Debug, PartialEq)]
#[serde(tag = "why", rename_all = "snake_case")]
pub enum LinkErr {
    /// No radio connected.
    Link,
    /// The app doesn't have control of the radio.
    Control,
    /// No answer in time.
    Timeout,
    /// The radio answered ERROR with this code (docs/protocol.md, Errors).
    Radio { code: u8 },
    /// The radio refused the key-up (PTT_STATE's reason).
    Refused { reason: u8 },
    /// The page failed or is gone.
    Page,
}

impl LinkErr {
    /// Hamlib's code for it.
    pub fn code(&self) -> i32 {
        match self {
            LinkErr::Link => EIO,
            LinkErr::Control | LinkErr::Refused { .. } => ERJCTED,
            LinkErr::Timeout => ETIMEOUT,
            LinkErr::Page => EINTERNAL,
            LinkErr::Radio { code } => match code {
                1 | 14 | 15 => ENAVAIL, // unknown type, receive-only image, not on this link
                2 | 3 => EINVAL,        // bad length or value
                4 | 7 | 9 => ERJCTED,   // listen only, busy, TX refused
                _ => EPROTO,
            },
        }
    }
}

/// The link as the server sees it. One call, one answer; the page's Session queues them.
pub trait Link: Send + Sync {
    fn call(&self, op: Op) -> Result<Answer, LinkErr>;
}

/// STATE, as far as the server needs it.
struct State {
    rx_hz: u32,
    tx_hz: u32,
    mode: u8,
    flags: u8,
    filter_hz: u16,
    power_step: Option<u8>,
    power_dw: Option<u16>,
    drive_dw: Option<u16>,
}

impl State {
    fn of(a: Answer) -> Result<State, i32> {
        match (a.rx_hz, a.tx_hz, a.mode, a.flags, a.filter_hz) {
            (Some(rx_hz), Some(tx_hz), Some(mode), Some(flags), Some(filter_hz)) => {
                Ok(State { rx_hz, tx_hz, mode, flags, filter_hz, power_step: a.power_step, power_dw: a.power_dw, drive_dw: a.drive_dw })
            }
            _ => Err(EPROTO),
        }
    }
    fn transmitting(&self) -> bool { self.flags & 1 != 0 }
    fn split(&self) -> bool { self.flags & 2 != 0 }
    fn vfo_b(&self) -> bool { self.flags & 4 != 0 }
    fn vfo(&self) -> &'static str { if self.vfo_b() { "VFOB" } else { "VFOA" } }
    fn other_vfo(&self) -> &'static str { if self.vfo_b() { "VFOA" } else { "VFOB" } }
}

/// A mode a program set: it holds through the next frequency set, onto another band too, where a frequency alone lets
/// the radio pick the band's sideband. The radio's own CAT does the same (0x0A, then 0x09).
#[derive(Clone, Copy, PartialEq)]
struct SetMode {
    mode: u8,
    vfo_b: bool,
    rx_hz: u32,
}

impl SetMode {
    /// Not once the mode, the VFO or the band was changed since, at the radio, in the app or by another program.
    fn holds(&self, s: &State) -> bool {
        s.mode == self.mode && s.vfo_b() == self.vfo_b && s.rx_hz.abs_diff(self.rx_hz) < BANDS_APART_HZ
    }
}

/// What a command gives back: labelled values (none for a set), or text sent as it is.
enum Out {
    Values(Vec<(&'static str, String)>),
    Raw(String),
}

fn set() -> Result<Out, i32> { Ok(Out::Values(Vec::new())) }
fn one(label: &'static str, v: impl ToString) -> Result<Out, i32> { Ok(Out::Values(vec![(label, v.to_string())])) }

/// rigctl's one-letter commands by their long names.
const SHORT: &[(char, &str)] = &[
    ('f', "get_freq"), ('F', "set_freq"), ('m', "get_mode"), ('M', "set_mode"), ('v', "get_vfo"), ('V', "set_vfo"),
    ('t', "get_ptt"), ('T', "set_ptt"), ('s', "get_split_vfo"), ('S', "set_split_vfo"), ('i', "get_split_freq"),
    ('I', "set_split_freq"), ('x', "get_split_mode"), ('X', "set_split_mode"), ('l', "get_level"), ('L', "set_level"), ('2', "power2mW"), ('4', "mW2power"),
    ('u', "get_func"), ('U', "set_func"), ('_', "get_info"), ('q', "quit"), ('Q', "quit"),
];

/// \dump_state as rigctld's protocol 1 gives it (tests/rigctl_parse.c, read by rigs/dummy/netrigctl.c).
/// The ranges are the link's u32 Hz: the radio's own limits and its TX gate decide, not Hamlib.
pub fn dump_state() -> String {
    let mut s = String::new();
    let range = format!("0.000000 4294967295.000000 0x{MODES:x} -1 -1 0x3 0x1\n");
    s += "1\n2\n0\n";
    s += &range;
    s += "0 0 0 0 0 0 0\n";
    s += &range;
    s += "0 0 0 0 0 0 0\n";
    s += &format!("0x{MODES:x} 1\n0 0\n"); // any 1 Hz step
    s += &format!("0x{MODES:x} 0\n0 0\n"); // any passband: STATE_SET's filter width
    s += "0\n0\n0\n0\n\n\n"; // max RIT, XIT, IF shift, announces; no preamp, no attenuator
    let get_level = L_RFPOWER | L_SWR | L_STRENGTH | L_RFPOWER_METER_WATTS;
    s += &format!("0x{F_TUNER:x}\n0x{F_TUNER:x}\n0x{get_level:x}\n0x{L_RFPOWER:x}\n0x0\n0x0\n");
    s += "vfo_ops=0x0\nptt_type=0x1\ntargetable_vfo=0x0\nhas_set_vfo=1\nhas_get_vfo=1\nhas_set_freq=1\n";
    s += "has_get_freq=1\nhas_set_conf=0\nhas_get_conf=0\nhas_power2mW=1\nhas_mW2power=1\nhas_get_ant=0\n";
    s += "has_set_ant=0\ntimeout=1500\nrig_model=2\n";
    s += &format!("rigctld_version=OpenPMR {}\ndone\n", env!("CARGO_PKG_VERSION"));
    s
}

/// What all clients of one server share.
struct Shared {
    link: Arc<dyn Link>,
    /// The client whose set_ptt keyed the radio, unkeyed when it goes.
    ptt: Mutex<Option<u64>>,
    /// When that key-up ends (its quiet time after the holder last sent anything), with the quiet time it started with;
    /// None with no key-up or with the quiet time Off. Set and cleared with `ptt` held.
    until: Mutex<Option<(Instant, Duration)>>,
    /// The quiet time for the next key-up; None: Off. A key-up keeps the one it started with.
    quiet: Mutex<Option<Duration>>,
    /// The mode a program set last, until the next frequency set moves the radio. One for all programs: one radio.
    set_mode: Mutex<Option<SetMode>>,
    /// The clock: `Instant::now`, or a test's.
    now: Box<dyn Fn() -> Instant + Send + Sync>,
    /// Key-ups asked of the link and not answered yet: `Server::stop` unkeys while any is.
    keying: AtomicUsize,
    clients: Mutex<HashMap<u64, TcpStream>>,
    next: AtomicU64,
    stop: AtomicBool,
}

impl Shared {
    fn new(link: Arc<dyn Link>, quiet: Option<Duration>) -> Shared { Shared::with_clock(link, quiet, Box::new(Instant::now)) }

    fn with_clock(link: Arc<dyn Link>, quiet: Option<Duration>, now: Box<dyn Fn() -> Instant + Send + Sync>) -> Shared {
        Shared {
            link,
            ptt: Mutex::new(None),
            until: Mutex::new(None),
            quiet: Mutex::new(quiet),
            set_mode: Mutex::new(None),
            now,
            keying: AtomicUsize::new(0),
            clients: Mutex::new(HashMap::new()),
            next: AtomicU64::new(0),
            stop: AtomicBool::new(false),
        }
    }

    /// Records who holds PTT, and from now its quiet time.
    fn hold(&self, client: Option<u64>) {
        let mut held = lock(&self.ptt);
        *held = client;
        let quiet = *lock(&self.quiet);
        *lock(&self.until) = client.and(quiet).map(|q| ((self.now)() + q, q));
    }

    /// A key-up this client claimed was answered: its quiet time starts, if it still holds PTT. False: an unkey
    /// cleared the claim during the call.
    fn keyed(&self, client: u64) -> bool {
        let held = lock(&self.ptt);
        if *held != Some(client) {
            return false;
        }
        let quiet = *lock(&self.quiet);
        *lock(&self.until) = quiet.map(|q| ((self.now)() + q, q));
        true
    }

    /// A key-up this client claimed failed: PTT is held as it was before the claim, if nothing changed it since.
    fn unclaim(&self, client: u64, before: Option<u64>) {
        let mut held = lock(&self.ptt);
        if *held == Some(client) {
            *held = before;
            if before.is_none() {
                *lock(&self.until) = None;
            }
        }
    }

    /// The client sent something: if it holds PTT, its quiet time starts again.
    fn heard(&self, client: u64) {
        let held = lock(&self.ptt);
        if *held == Some(client) {
            if let Some((until, q)) = lock(&self.until).as_mut() {
                *until = (self.now)() + *q;
            }
        }
    }

    /// How long this client's key-up has left; None when it holds none, or its quiet time is Off.
    fn key_left(&self, client: u64) -> Option<Duration> {
        let held = lock(&self.ptt);
        if *held != Some(client) {
            return None;
        }
        lock(&self.until).map(|(u, _)| u.saturating_duration_since((self.now)()))
    }

    fn state(&self) -> Result<State, i32> { State::of(self.link.call(Op::State).map_err(|e| e.code())?) }

    fn set_state(&self, fields: SetFields) -> Result<State, i32> {
        State::of(self.link.call(Op::SetState { fields }).map_err(|e| e.code())?)
    }

    /// Unkeys the radio if this client keyed it.
    fn release(&self, client: u64) {
        let mut held = lock(&self.ptt);
        if *held == Some(client) {
            *held = None;
            *lock(&self.until) = None;
            drop(held);
            let _ = self.link.call(Op::Ptt { on: false });
        }
    }

    /// One command line, its reply, and whether the client asked to quit.
    fn handle(&self, client: u64, line: &str) -> (String, bool) {
        let line = line.trim();
        if line.is_empty() {
            return (String::new(), false);
        }
        let (ext, body) = match line.strip_prefix('+') {
            Some(b) => (true, b.trim_start()),
            None => (false, line),
        };
        // No slicing by byte count: the text is the client's, any bytes at all.
        let (name, rest) = if let Some(b) = body.strip_prefix('\\') {
            let b = b.trim_start();
            b.split_once(char::is_whitespace).unwrap_or((b, ""))
        } else {
            let mut cs = body.chars();
            let c = cs.next();
            (c.and_then(|c| SHORT.iter().find(|s| s.0 == c)).map_or("", |s| s.1), cs.as_str())
        };
        if name == "quit" {
            return (String::new(), true);
        }
        let args: Vec<&str> = rest.split_whitespace().collect();
        let r = self.run(client, name, &args);
        (reply(ext, name, &args, r), false)
    }

    fn run(&self, client: u64, name: &str, args: &[&str]) -> Result<Out, i32> {
        let arg = |i: usize| args.get(i).copied().ok_or(EINVAL);
        match name {
            "chk_vfo" => Ok(Out::Raw("0\n".into())),
            // Hamlib's rig_set_mode asks this first; rigctld answers its own lock, which this server never sets.
            "get_lock_mode" => one("Locked", 0),
            "dump_state" => Ok(Out::Raw(dump_state())),
            "get_info" => one("Info", "OpenPMR"),
            "get_freq" => one("Frequency", self.state()?.rx_hz),
            "set_freq" => {
                let rx_hz = hz(args.last().copied().ok_or(EINVAL)?)?;
                // Copied out: the lock is never held over a link call.
                let set_mode = *lock(&self.set_mode);
                let Some(m) = set_mode else {
                    self.set_state(SetFields { rx_hz: Some(rx_hz), ..Default::default() })?;
                    return set();
                };
                let s = self.state()?;
                // The radio takes a message's frequency first, then its mode.
                let mode = m.holds(&s).then_some(m.mode);
                self.set_state(SetFields { rx_hz: Some(rx_hz), mode, ..Default::default() })?;
                // The frequency it is on is no move. A mode another program set meanwhile stays.
                let mut kept = lock(&self.set_mode);
                if rx_hz != s.rx_hz && *kept == Some(m) {
                    *kept = None;
                }
                set()
            }
            "get_mode" => {
                let s = self.state()?;
                let m = if s.mode == 3 { "CW" } else { LINK_MODES.iter().find(|m| m.0 == s.mode).ok_or(EPROTO)?.1 };
                Ok(Out::Values(vec![("Mode", m.into()), ("Passband", s.filter_hz.to_string())]))
            }
            "set_mode" => {
                if arg(0)? == "?" {
                    return one("", LINK_MODES.map(|m| m.1).join(" "));
                }
                let want = arg(0)?;
                let mode = LINK_MODES.iter().find(|m| m.1.eq_ignore_ascii_case(want)).ok_or(ENAVAIL)?.0;
                // A width of 0 (RIG_PASSBAND_NORMAL) or -1 (RIG_PASSBAND_NOCHANGE) leaves the filter as it is.
                let width: i64 = args.get(1).map_or(Ok(0), |w| w.parse().map_err(|_| EINVAL))?;
                let filter_hz = match width {
                    -1 | 0 => None,
                    w if (1..=u16::MAX as i64).contains(&w) => Some(w as u16),
                    _ => return Err(EINVAL),
                };
                let s = self.set_state(SetFields { mode: Some(mode), filter_hz, ..Default::default() })?;
                *lock(&self.set_mode) =
                    (s.mode == mode).then(|| SetMode { mode, vfo_b: s.vfo_b(), rx_hz: s.rx_hz });
                set()
            }
            "get_vfo" => one("VFO", self.state()?.vfo()),
            "set_vfo" => {
                let v = arg(0)?;
                if v == "?" {
                    return one("", "VFOA VFOB");
                }
                // The link reads which VFO is in use but can't change it: only that one is accepted.
                let s = self.state()?;
                if v == s.vfo() || v == "currVFO" || v == "VFO" || v == "RX" { set() } else { Err(ENAVAIL) }
            }
            "get_ptt" => one("PTT", self.state()?.transmitting() as u8),
            "set_ptt" => {
                let on = match arg(0)? { "0" => false, "1" | "2" | "3" => true, _ => return Err(EINVAL) };
                if !on {
                    // Any client's unkey is carried out, whoever keyed.
                    self.link.call(Op::Ptt { on: false }).map_err(|e| e.code())?;
                    self.hold(None);
                    return set();
                }
                // The check and the claim are one step under the lock, before the link call of up to 1 s: two
                // clients keying at once can never both pass. Counted under it too, for `Server::stop`.
                let before = {
                    let mut held = lock(&self.ptt);
                    if held.is_some_and(|h| h != client) {
                        return Err(ERJCTED); // another client is on the air: its key-up stays its own
                    }
                    self.keying.fetch_add(1, Ordering::SeqCst);
                    held.replace(client)
                };
                let r = self.link.call(Op::Ptt { on: true });
                match &r {
                    Ok(_) => {
                        if !self.keyed(client) {
                            // An unkey came during the call (any client's T 0, or the server stopping): it wins.
                            let _ = self.link.call(Op::Ptt { on: false });
                        }
                    }
                    // No answer in time, or the page failed: the key-up may still land, so unkey now.
                    Err(LinkErr::Timeout | LinkErr::Page) => {
                        let _ = self.link.call(Op::Ptt { on: false });
                        self.unclaim(client, None);
                    }
                    Err(_) => self.unclaim(client, before),
                }
                self.keying.fetch_sub(1, Ordering::SeqCst);
                r.map_err(|e| e.code())?;
                set()
            }
            "get_split_vfo" => {
                let s = self.state()?;
                let tx = if s.split() { s.other_vfo() } else { "None" };
                Ok(Out::Values(vec![("Split", (s.split() as u8).to_string()), ("TX VFO", tx.into())]))
            }
            "set_split_vfo" => {
                // The link reads split but can't turn it on or off: asking for what it is already is fine.
                let want = match arg(0)? { "0" => false, "1" => true, _ => return Err(EINVAL) };
                if self.state()?.split() == want { set() } else { Err(ENAVAIL) }
            }
            "get_split_freq" => one("TX Frequency", self.state()?.tx_hz),
            "set_split_freq" => {
                let tx = hz(args.last().copied().ok_or(EINVAL)?)?;
                // The radio takes a TX frequency only in split; without it TX is RX.
                if !self.state()?.split() {
                    return Err(ENAVAIL);
                }
                self.set_state(SetFields { tx_hz: Some(tx), ..Default::default() })?;
                set()
            }
            "get_level" => self.get_level(arg(0)?),
            "set_level" => {
                let v: f64 = arg(1)?.parse().map_err(|_| EINVAL)?;
                if !arg(0)?.eq_ignore_ascii_case("RFPOWER") {
                    return Err(ENAVAIL);
                }
                if !(0.0..=1.0).contains(&v) {
                    return Err(EINVAL);
                }
                if self.state()?.power_step.is_none() {
                    return Err(ENAVAIL);
                }
                if self.percent_is_watts()? {
                    let dw = ((v * FULL_DW).round() as u16).clamp(1, FULL_DW as u16);
                    self.set_state(SetFields { power_dw: Some(dw), ..Default::default() })?;
                    return set();
                }
                let step = ((v * POWER_STEPS as f64).round() as u8).clamp(1, POWER_STEPS);
                self.set_state(SetFields { power_step: Some(step), ..Default::default() })?;
                set()
            }
            "power2mW" => {
                let v: f64 = arg(0)?.parse().map_err(|_| EINVAL)?;
                if !(0.0..=1.0).contains(&v) {
                    return Err(EINVAL);
                }
                if self.percent_is_watts()? {
                    return one("", (v * FULL_DW * 100.0).round() as u32);
                }
                let (now, mw) = self.power_in_use(arg(1)?)?;
                if (v - now).abs() < 0.0006 { one("", mw) } else { Err(ENAVAIL) }
            }
            "mW2power" => {
                let mw: u32 = arg(0)?.parse().map_err(|_| EINVAL)?;
                if self.percent_is_watts()? {
                    let v = mw as f64 / (FULL_DW * 100.0);
                    return if v <= 1.0 { one("", fmt_f(v)) } else { Err(EINVAL) };
                }
                let (now, own) = self.power_in_use(arg(1)?)?;
                if mw == own { one("", fmt_f(now)) } else { Err(ENAVAIL) }
            }
            "get_func" | "set_func" => {
                let f = arg(0)?;
                if f == "?" {
                    return one("", "TUNER");
                }
                if !f.eq_ignore_ascii_case("TUNER") {
                    return Err(ENAVAIL);
                }
                let op = if name == "get_func" {
                    Op::GetSetting { item: TUNER_ITEM }
                } else {
                    let on = match arg(1)? { "0" => 0, "1" => 1, _ => return Err(EINVAL) };
                    Op::SetSetting { item: TUNER_ITEM, value: on }
                };
                let a = self.link.call(op).map_err(|e| e.code())?;
                if name == "set_func" {
                    return set();
                }
                one("", (a.value.ok_or(EPROTO)? != 0) as u8)
            }
            _ => Err(ENAVAIL),
        }
    }

    /// Whether the radio takes a program's percent as watts. A radio without the row refuses its item (3): no.
    /// Any other refusal (7, busy) is an error: a percent sent as a step then could key more than its watts.
    fn percent_is_watts(&self) -> Result<bool, i32> {
        match self.link.call(Op::GetSetting { item: PCT_ITEM }) {
            Ok(a) => Ok(a.value == Some(1)),
            Err(LinkErr::Radio { code: 3 }) => Ok(false),
            Err(e) => Err(e.code()),
        }
    }

    /// RFPOWER as it reads now and what it gives in mW, on the frequency in use: all the radio says of its steps' watts.
    fn power_in_use(&self, freq: &str) -> Result<(f64, u32), i32> {
        let hz: f64 = freq.parse().map_err(|_| EINVAL)?;
        let st = self.state()?;
        if hz != st.tx_hz as f64 && hz != st.rx_hz as f64 {
            return Err(ENAVAIL);
        }
        let (step, dw) = (st.power_step.ok_or(ENAVAIL)?, st.drive_dw.ok_or(ENAVAIL)?);
        Ok((step as f64 / POWER_STEPS as f64, dw as u32 * 100))
    }

    fn get_level(&self, level: &str) -> Result<Out, i32> {
        let level = level.to_ascii_uppercase();
        if level == "?" {
            return one("", "RFPOWER STRENGTH SWR RFPOWER_METER_WATTS");
        }
        if level == "RFPOWER" {
            let st = self.state()?;
            let step = st.power_step.ok_or(ENAVAIL)?;
            if self.percent_is_watts()? {
                if let Some(dw) = st.power_dw.or(st.drive_dw) {
                    return one("", fmt_f((dw as f64 / FULL_DW).min(1.0)));
                }
            }
            return one("", fmt_f(step as f64 / POWER_STEPS as f64));
        }
        if !matches!(level.as_str(), "STRENGTH" | "SWR" | "RFPOWER_METER_WATTS") {
            return Err(ENAVAIL);
        }
        let m = self.link.call(Op::Meters).map_err(|e| e.code())?;
        if m.age_ms.map_or(true, |a| a > METERS_MAX_AGE_MS) {
            return Err(ENAVAIL); // no meter reading coming in
        }
        match level.as_str() {
            "STRENGTH" => {
                // Hamlib's STRENGTH is dB over S9: S9 is -73 dBm below 30 MHz and -93 dBm above (IARU R.1).
                let dbm = m.signal_dbm_x10.ok_or(ENAVAIL)? as f64 / 10.0;
                let s9 = if self.state()?.rx_hz < 30_000_000 { -73.0 } else { -93.0 };
                one("", (dbm - s9).round() as i32)
            }
            "SWR" => match m.swr_x100 {
                Some(x) if x > 0 => one("", fmt_f(x as f64 / 100.0)),
                _ => Err(ENAVAIL), // none while receiving
            },
            _ => one("", fmt_f(m.fwd_dw.ok_or(ENAVAIL)? as f64 / 10.0)),
        }
    }
}

/// Hz from Hamlib's "%f" text, inside the link's u32.
fn hz(text: &str) -> Result<u32, i32> {
    let f: f64 = text.parse().map_err(|_| EINVAL)?;
    if !(0.0..=u32::MAX as f64).contains(&f) {
        return Err(EINVAL);
    }
    Ok(f.round() as u32)
}

fn fmt_f(v: f64) -> String { format!("{:.6}", v) }

/// The reply in rigctld's plain form (values one a line, or RPRT for a set or an error), or its extended form ("+").
fn reply(ext: bool, name: &str, args: &[&str], r: Result<Out, i32>) -> String {
    let mut s = String::new();
    if ext {
        s += name;
        s += ":";
        for a in args {
            s += " ";
            s += a;
        }
        s += "\n";
    }
    match r {
        Ok(Out::Raw(text)) => s += &text,
        Ok(Out::Values(v)) => {
            for (label, value) in &v {
                if ext && !label.is_empty() {
                    s += label;
                    s += ": ";
                }
                s += value;
                s += "\n";
            }
            // rigctld's table gives get_lock_mode no ARG_OUT, so its value is followed by RPRT 0, which netrigctl reads.
            if ext || v.is_empty() || name == "get_lock_mode" {
                s += "RPRT 0\n";
            }
        }
        Err(code) => s += &format!("RPRT -{code}\n"),
    }
    s
}

/// A running server: one thread taking connections on 127.0.0.1, one a client.
pub struct Server {
    addr: SocketAddr,
    shared: Arc<Shared>,
    accept: Option<JoinHandle<()>>,
}

/// The message the page shows when the server can't start.
fn start_error(port: u16, e: &std::io::Error) -> String {
    if e.kind() == std::io::ErrorKind::AddrInUse {
        format!("Port {port} on 127.0.0.1 is already in use by another program (another rigctld?): choose another port.")
    } else {
        format!("127.0.0.1:{port}: {e}")
    }
}

impl Server {
    /// Listens on 127.0.0.1:`port` (0: any free port, for tests).
    pub fn start(port: u16, link: Arc<dyn Link>) -> std::io::Result<Server> { Server::start_limited(port, link, Some(KEY_QUIET)) }

    /// As `start`, with a client's key-up ending once the client has sent nothing for `quiet` (None: Off).
    pub fn start_limited(port: u16, link: Arc<dyn Link>, quiet: Option<Duration>) -> std::io::Result<Server> {
        let listener = TcpListener::bind(("127.0.0.1", port))?;
        let addr = listener.local_addr()?;
        let shared = Arc::new(Shared::new(link, quiet));
        let sh = shared.clone();
        let accept = std::thread::Builder::new().name("rigctld".into()).spawn(move || {
            for conn in listener.incoming() {
                if sh.stop.load(Ordering::SeqCst) {
                    break;
                }
                let Ok(stream) = conn else { continue };
                if lock(&sh.clients).len() >= MAX_CLIENTS {
                    continue; // closed: too many at once
                }
                let id = sh.next.fetch_add(1, Ordering::Relaxed) + 1;
                let Ok(keep) = stream.try_clone() else { continue };
                lock(&sh.clients).insert(id, keep);
                let c = sh.clone();
                let _ = std::thread::Builder::new()
                    .name(format!("rigctld-{id}"))
                    .spawn(move || serve(c, id, stream));
            }
        })?;
        Ok(Server { addr, shared, accept: Some(accept) })
    }

    pub fn port(&self) -> u16 { self.addr.port() }

    /// The quiet time for key-ups from now on (None: Off); a key-up already held keeps the one it started with, so a
    /// program on the air isn't cut short, or kept on, by a change it didn't know of.
    pub fn set_quiet(&self, quiet: Option<Duration>) { *lock(&self.shared.quiet) = quiet; }

    /// Stops taking connections, closes every client and unkeys the radio if a client had keyed it.
    pub fn stop(&mut self) {
        let Some(accept) = self.accept.take() else { return };
        self.shared.stop.store(true, Ordering::SeqCst);
        let _ = TcpStream::connect(self.addr); // wakes the accept loop
        let _ = accept.join();
        for (_, c) in lock(&self.shared.clients).drain() {
            let _ = c.shutdown(Shutdown::Both);
        }
        // Read together under the lock: a key-up answered meanwhile is either held or still counted.
        let (held, keying) = {
            let mut g = lock(&self.shared.ptt);
            (g.take(), self.shared.keying.load(Ordering::SeqCst))
        };
        if held.is_some() || keying > 0 {
            let _ = self.shared.link.call(Op::Ptt { on: false });
        }
    }
}

impl Drop for Server {
    fn drop(&mut self) { self.stop(); }
}

/// Ends a client however its thread ends (quit, error, panic): closes its connection and unkeys what it keyed.
struct ClientGuard {
    shared: Arc<Shared>,
    id: u64,
}

impl Drop for ClientGuard {
    fn drop(&mut self) {
        if let Some(c) = lock(&self.shared.clients).remove(&self.id) {
            let _ = c.shutdown(Shutdown::Both);
        }
        self.shared.release(self.id);
    }
}

/// A line no rigctl client sends: an HTTP request line or header, as a web page's cross-origin POST starts with.
fn looks_http(line: &str) -> bool {
    let l = line.trim();
    l.contains(" HTTP/")
        || l.split_once(':').is_some_and(|(name, _)| name.len() > 1 && name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-'))
}

/// A byte no rigctl client sends: a control byte other than CR, LF and tab, or one past ASCII.
fn foreign(b: u8) -> bool { !b.is_ascii() || (b.is_ascii_control() && !matches!(b, b'\r' | b'\n' | b'\t')) }

/// Adds what has arrived to `line`, up to its end and 4 KiB at most; how many bytes, 0 when the client is gone.
fn read_some(rd: &mut BufReader<TcpStream>, line: &mut Vec<u8>) -> std::io::Result<usize> {
    let had = rd.fill_buf()?;
    let n = had.iter().position(|&b| b == b'\n').map_or(had.len(), |i| i + 1).min(4096 - line.len());
    line.extend_from_slice(&had[..n]);
    rd.consume(n);
    Ok(n)
}

/// One client: a command a line until it quits or goes. A key-up it holds ends once it has sent nothing for the quiet time.
fn serve(shared: Arc<Shared>, id: u64, stream: TcpStream) {
    let _guard = ClientGuard { shared: shared.clone(), id };
    let Ok(mut out) = stream.try_clone() else { return };
    let mut rd = BufReader::new(stream);
    let mut line = Vec::new();
    loop {
        let left = shared.key_left(id);
        if left == Some(Duration::ZERO) {
            shared.release(id);
            continue;
        }
        if out.set_read_timeout(left).is_err() {
            break;
        }
        let before = line.len();
        let got = read_some(&mut rd, &mut line);
        if line.len() > before {
            shared.heard(id); // any byte from the client, a part line too, starts its quiet time again
        }
        if line[before..].iter().any(|&b| foreign(b)) {
            break; // not a rigctl client: closed before this line or a later one runs
        }
        match got {
            Ok(0) if line.is_empty() => break,
            Ok(0) => {} // gone after a last line with no end: it still runs, as before
            Ok(_) if line.last() != Some(&b'\n') && line.len() < 4096 => continue,
            Ok(_) => {}
            // The quiet time's wake-up; a part line read so far stays in `line`.
            Err(e) if matches!(e.kind(), std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut | std::io::ErrorKind::Interrupted) => continue,
            Err(_) => break,
        }
        if line.last() != Some(&b'\n') && line.len() >= 4096 {
            break; // no line end in 4 KiB: not a rigctl client
        }
        let text = String::from_utf8_lossy(&line).into_owned();
        line.clear();
        if looks_http(&text) {
            break; // a web page's request: closed before any command runs
        }
        let (reply, quit) = shared.handle(id, &text);
        if (!reply.is_empty() && out.write_all(reply.as_bytes()).is_err()) || quit {
            break;
        }
    }
}

/// A request to the page: its id for the reply, and the op.
#[derive(Serialize, Clone, Debug)]
pub struct Request {
    pub id: u64,
    #[serde(flatten)]
    pub op: Op,
}

/// Request ids, unique across every server the app runs, so an answer can't reach a later server's call.
static NEXT_ID: AtomicU64 = AtomicU64::new(0);
/// The calls waiting on the page, by id, whichever server made them: an answer reaches its call while its server stops.
static WAITING: Mutex<BTreeMap<u64, mpsc::Sender<Result<Answer, LinkErr>>>> = Mutex::new(BTreeMap::new());

/// The link through the page: each call goes out as a `Request` and waits for `page_reply` with its id.
pub struct PageLink {
    send: Box<dyn Fn(Request) -> bool + Send + Sync>,
    wait: Duration,
}

impl PageLink {
    pub fn new(send: Box<dyn Fn(Request) -> bool + Send + Sync>, wait: Duration) -> PageLink { PageLink { send, wait } }

    /// As `page_reply`.
    pub fn reply(&self, id: u64, r: Result<Answer, LinkErr>) -> bool { page_reply(id, r) }
}

/// Hands the page's answer to the call waiting on `id`. True when it is a key-up nobody waits for any more (answered
/// after the call gave up, or its server stopped): the page then unkeys it.
pub fn page_reply(id: u64, r: Result<Answer, LinkErr>) -> bool {
    let keyed = matches!(&r, Ok(a) if a.on == Some(true));
    match lock(&WAITING).remove(&id) {
        Some(tx) => tx.send(r).is_err() && keyed,
        None => keyed,
    }
}

impl Link for PageLink {
    fn call(&self, op: Op) -> Result<Answer, LinkErr> {
        let id = NEXT_ID.fetch_add(1, Ordering::Relaxed) + 1;
        let (tx, rx) = mpsc::channel();
        lock(&WAITING).insert(id, tx);
        if !(self.send)(Request { id, op }) {
            lock(&WAITING).remove(&id);
            return Err(LinkErr::Page);
        }
        match rx.recv_timeout(self.wait) {
            Ok(r) => r,
            Err(_) => {
                // Gone from the map first: an answer after this is `page_reply`'s, one before it is still here.
                lock(&WAITING).remove(&id);
                rx.try_recv().unwrap_or(Err(LinkErr::Timeout))
            }
        }
    }
}

/// The server the page turned on, if any.
#[derive(Default)]
pub struct Rigctld {
    run: Mutex<Option<(Server, Arc<dyn Link>)>>,
}

/// The page's answer wait: its link request times out at 1 s and a key-up's PTT_STATE wait at 1 s.
const PAGE_WAIT: Duration = Duration::from_millis(1500);

/// Starts the server on 127.0.0.1:`port` (one already running stops first); requests go to the page on `requests`.
#[tauri::command]
pub async fn rigctld_start(
    state: tauri::State<'_, Rigctld>,
    hubs: tauri::State<'_, crate::hub::Hubs>,
    port: u16,
    quiet: Option<u64>,
) -> Result<u16, String> {
    let old = state.run.lock().unwrap().take(); // stopped outside the lock: it may unkey through the page
    let _ = tauri::async_runtime::spawn_blocking(move || drop(old)).await; // off the async threads: it joins threads
    // A client of the hub, no longer of the page (docs/reports/app-hub.md); the page's requests channel is ignored.
    let link: Arc<dyn Link> = Arc::new(crate::hub::HubLink::with_slot(hubs.slot.clone()));
    let server = Server::start_limited(port, link.clone(), quiet_setting(quiet)).map_err(|e| start_error(port, &e))?;
    let p = server.port();
    *state.run.lock().unwrap() = Some((server, link));
    Ok(p)
}

/// Stops the server; a client's key-up ends.
#[tauri::command]
pub async fn rigctld_stop(state: tauri::State<'_, Rigctld>) -> Result<(), String> {
    let old = state.run.lock().unwrap().take();
    let _ = tauri::async_runtime::spawn_blocking(move || drop(old)).await;
    Ok(())
}

/// Sets the running server's quiet time, in seconds (0: Off), from its next key-up; with no server running there is
/// nothing to set: the page passes the setting again at `rigctld_start`.
#[tauri::command]
pub async fn rigctld_quiet(state: tauri::State<'_, Rigctld>, quiet: u64) -> Result<(), String> {
    if let Some((server, _)) = state.run.lock().unwrap().as_ref() {
        server.set_quiet(quiet_setting(Some(quiet)));
    }
    Ok(())
}

/// The page's answer to request `id`: `answer`, or `error` saying why not. True asks the page to unkey: a key-up
/// answered after its call gave up, or after its server stopped.
#[tauri::command]
pub async fn rigctld_reply(id: u64, answer: Option<Answer>, error: Option<LinkErr>) -> Result<bool, String> {
    Ok(page_reply(id, match (answer, error) {
        (_, Some(e)) => Err(e),
        (Some(a), None) => Ok(a),
        (None, None) => Err(LinkErr::Page),
    }))
}

#[cfg(test)]
#[path = "rigctld_tests.rs"]
mod tests;

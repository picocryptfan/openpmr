// openpmr-connector: the radio for Dashboard, without a window. Dashboard starts it and talks to it over standard input
// and output, one JSON message a line (tools/radio-connector/design.md). The radio is on this computer's cable, or on
// the computer at home, over the line of road.rs. One loop does everything and never waits for the radio: the road is
// opened on a thread of its own, and so are reading and writing.
//
// Sending: only on the cable. A held key only while a finger's repeats come; what a tap in our own page started ends with the
// page or with Dashboard (page.rs). The hub ends a key-up 1 s after the last PTT
// frame, and the radio does so by itself when this program is killed. SIGTERM, as at a logout, is taken like the end of
// the input: the sending ends first, then the program. With --listen-only the program is held to the
// list for paired devices (hub::remote_rule), and over the line the computer at home holds it to the same one.
#![cfg_attr(windows, windows_subsystem = "windows")]

mod firmware;
mod page;

use openpmr_link::fine::{self, Wish, POINTS, POINTS_LEAST, RADIO_POINTS, SPAN, SPAN_LEAST};
use openpmr_link::{hub, reach, remote, rigctld, road, serial, sound};

use hub::{t, Decoder, Delivery, Frame, Hub, Level, Role, CONTROL, ERR_BUSY, ERR_LINK_REFUSED, ERR_LISTEN_ONLY, REASON_OTHER, REASON_TAKEN_BACK, STREAM_AUDIO};
use road::{later, never, Fault};
use serde_json::{json, Map, Value};
use std::collections::{BTreeMap, HashMap, VecDeque};
use std::io::{BufRead, Read, Write};
use std::path::PathBuf;
use std::sync::mpsc::{channel, Receiver, RecvTimeoutError, Sender};
use std::sync::{Arc, Condvar, Mutex};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

const LONGEST: u64 = 65536;
/// A held key ends this long after the last sign of the finger.
const HOLD: Duration = Duration::from_millis(1000);
/// How long the radio may take to answer a tune or a control.
const ANSWER: Duration = Duration::from_secs(4);
/// Pauses before the road is tried again; back to the first once a radio was there.
const PAUSES: [u64; 5] = [3, 5, 10, 30, 60];
/// The wait before the next try. Where no lookup node answered there was most likely no network, and it may be back any
/// moment: never more than 10 s then.
fn pause(fails: usize, why: &str) -> u64 {
    // no network is likely back soon: for some minutes it is looked for often, and then half as often as a home that is off
    PAUSES[fails.min(if why != reach::NO_LOOKUP { PAUSES.len() - 1 } else if fails < 10 { 2 } else { 3 })]
}
#[test]
fn a_device_that_was_long_without_a_network_is_back_soon() {
    assert_eq!([0, 1, 2, 9, 10, 99].map(|n| pause(n, reach::NO_LOOKUP)), [3, 5, 10, 10, 30, 30]);
    assert_eq!([0, 3, 9].map(|n| pause(n, reach::NOWHERE)), [3, 30, 60]);
}
/// Spectrum rows a second for the wish `per_second`, on the cable and over the line alike: a line that can't
/// keep up loses rows at home (link/src/pace.rs), never sound or words.
fn rows(wish: Option<f64>) -> f64 { wish.unwrap_or(4.0).clamp(0.5, 15.0) }
#[test]
fn the_waterfall_runs_as_fast_as_it_is_asked_for() {
    assert_eq!([None, Some(0.0), Some(10.0), Some(15.0), Some(30.0)].map(rows), [4.0, 0.5, 10.0, 15.0, 15.0]);
}
const HOME: &str = "My radio at home";
/// The radio's modes (STATE's coding) by the names Hamlib gives them. CW reverse reads as CW (docs/protocol.md §5).
const MODES: [&str; 8] = ["LSB", "USB", "CW", "CW", "AM", "FM", "PKTLSB", "PKTUSB"];
/// The settings rows shown as controls: `hub::REMOTE_ROWS`.
const CONTROLS: [(&str, &str, u16); 3] =
    [("volume", "Volume", 4154), ("squelch", "FM squelch", 16688), ("squelch-not-fm", "Squelch, not FM", 16918)];
/// TEXT's sources (docs/protocol.md §4), for `by`. 7 is the radio's own notices, which nobody sent.
const SOURCES: [&str; 9] = ["", "CW", "RTTY", "PSK", "FT8", "FT4", "APRS", "", "Olivia"];

/// What a model hears and sends, by HELLO_ACK's model id.
struct Model {
    id: u8,
    name: &'static str,
    maker: &'static str,
    hears: &'static [[u32; 2]],
    /// What its filters and PA cover (firmware/txpolicy/txpolicy_plans.c, txp_hw_bound). The radio has the last word.
    sends: &'static [[u32; 2]],
}
const MODELS: &[Model] = &[Model {
    id: 6, // FW_MODEL_PMR171 (firmware/fwwriter/fwwriter.h)
    name: "PMR-171",
    maker: "Guohe",
    hears: &[[100_000, 2_000_000_000]],
    sends: SENDS_171,
}];
const SENDS_171: &[[u32; 2]] = &[
    [1_800_000, 2_000_000],
    [2_700_000, 5_200_000],
    [5_330_500, 5_406_500],
    [6_000_000, 7_300_000],
    [9_000_000, 15_300_000],
    [16_000_000, 29_999_999],
    [45_000_000, 54_000_000],
    [70_000_000, 70_500_000],
    [118_000_000, 174_000_000],
    [330_000_000, 479_999_999],
];

enum Ev {
    Say(Value),
    /// Dashboard is gone.
    Eof,
    /// The system ends this program, by this signal.
    #[cfg_attr(not(target_os = "linux"), allow(dead_code))]
    End(i32),
    Up(u32, road::Road, u32, Option<Opener>),
    Down(u32, Fault),
    Frame(u32, Frame),
    /// A frame for our own page's client at the hub (page.rs).
    Page(u32, Frame),
    Lost(u32),
    /// The radio's firmware is being written (firmware.rs): how far it is, and how it ended.
    Firm(openpmr_link::update::Step),
    Wrote(openpmr_link::update::End),
    /// What is done to reach a radio at home; and a sentence for the person.
    Step(u32, reach::Step),
    Note(u32, &'static str),
}

/// Lines for Dashboard, written by a thread of their own. When it reads too slowly, streams are dropped, nothing else.
#[derive(Default)]
struct Out {
    q: Mutex<(VecDeque<(bool, String)>, usize, bool)>, // the lines, the streams among them, one being written
    more: Condvar,
}
const STREAMS_WAITING: usize = 50;

impl Out {
    fn put(&self, stream: bool, v: &Value) {
        let mut g = self.q.lock().unwrap();
        if stream && g.1 >= STREAMS_WAITING {
            return;
        }
        g.1 += stream as usize;
        g.0.push_back((stream, v.to_string()));
        self.more.notify_all();
    }
    /// The streams that Dashboard hasn't read yet.
    fn waiting(&self) -> usize { self.q.lock().unwrap().1 }
    fn write(&self, mut w: impl Write) {
        loop {
            let line = {
                let mut g = self.q.lock().unwrap();
                g.2 = false;
                self.more.notify_all();
                while g.0.is_empty() {
                    g = self.more.wait(g).unwrap();
                }
                let (stream, line) = g.0.pop_front().unwrap();
                g.1 -= stream as usize;
                g.2 = true;
                line
            };
            if w.write_all(line.as_bytes()).and_then(|_| w.write_all(b"\n")).and_then(|_| w.flush()).is_err() {
                return; // Dashboard is gone: the reader notices too
            }
        }
    }
    /// Waits until everything is written, `most` at the longest.
    fn drain(&self, most: Duration) {
        let end = Instant::now() + most;
        let mut g = self.q.lock().unwrap();
        while (g.2 || !g.0.is_empty()) && Instant::now() < end {
            g = self.more.wait_timeout(g, Duration::from_millis(50)).unwrap().0;
        }
    }
}

/// Dashboard's lines. One that is too long, or no JSON object, is skipped.
fn read_lines(r: impl Read, tx: &Sender<Ev>) {
    let mut r = std::io::BufReader::new(r);
    loop {
        let mut line = Vec::new();
        match (&mut r).take(LONGEST + 1).read_until(b'\n', &mut line) {
            Ok(0) | Err(_) => break,
            Ok(_) => {}
        }
        if line.len() as u64 > LONGEST {
            while !line.ends_with(b"\n") {
                line.clear();
                if !matches!((&mut r).take(LONGEST).read_until(b'\n', &mut line), Ok(n) if n > 0) {
                    break;
                }
            }
            continue;
        }
        if let Ok(v @ Value::Object(_)) = serde_json::from_slice(&line) {
            if tx.send(Ev::Say(v)).is_err() {
                return;
            }
        }
    }
    let _ = tx.send(Ev::Eof);
}

/// Where the radio is, from `hello`.
#[derive(Clone, Default)]
struct Settings {
    home: bool,
    port: String,
    address: String,
    code: String,
    folder: Option<PathBuf>,
}

/// Opens the road that `s` names. It may take a minute, or until `stop` is set.
fn open(s: &Settings, pace: &reach::Pace, stop: &reach::Stop, tell: &dyn Fn(Result<reach::Step, &'static str>)) -> Result<road::Road, Fault> {
    if !s.home {
        let path = match s.port.trim() {
            "" => {
                let l = serial::list_radios().map_err(later)?;
                l.first().map(|f| f.path.clone()).ok_or_else(|| later("No radio was found. Plug its USB cable in and turn it on."))?
            }
            p => p.to_string(),
        };
        return road::cable(&path, 115_200, true, false)
            .map_err(|e| later(format!("The radio's cable can't be opened: {e}. If the OpenPMR app is using the radio, close it.")));
    }
    let Some(dir) = &s.folder else { return Err(never("There is no folder to keep the pairing in.")) };
    let own = remote::Own::load(Some(dir)).map_err(|e| never(e.to_string()))?;
    let known = road::homes(dir).map_err(never)?.into_iter().find(|h| h.name == HOME);
    let mark = if s.code.trim().is_empty() { String::new() } else { road::code_mark(&s.code) };
    let home = match known {
        Some(h) if mark.is_empty() || h.code == mark => road::Home { address: s.address.clone(), ..h },
        _ if mark.is_empty() => return Err(never("This device isn't paired yet. Show a code in the app on the computer at home, and type it in this radio's settings.")),
        _ => {
            let me = format!("Dashboard on {}", road::my_name());
            let (pin, _, note) = road::pair(&s.address, &s.code, &me, &own, dir)?;
            let h = road::Home { name: HOME.into(), address: s.address.trim().into(), pin, code: mark };
            road::keep_home(dir, h.clone()).map_err(never)?;
            if let Some(note) = note {
                tell(Err(note));
            }
            h
        }
    };
    pace.reach(&home, &own, dir, stop, &|s| tell(Ok(s)))
}

/// A change Dashboard asked for, until the radio's answer. `seq`: sent; None waits for control.
struct Pending {
    id: Option<i64>,
    /// Our own page asked, under this number of its.
    page: Option<u8>,
    seq: Option<u8>,
    ty: u8,
    payload: Vec<u8>,
    hz: Option<u32>,
    until: Instant,
}

/// The finger that sends.
struct Key {
    press: i64,
    /// The start's message, until the radio says that it sends.
    id: Option<i64>,
    until: Instant,
}

#[derive(Default, Clone, PartialEq)]
struct Now {
    hz: u32,
    /// Where a key-up sends: with split, XIT or a repeater's shift it isn't `hz`.
    tx: u32,
    mode: usize,
    width: u16,
    sending: bool,
}

/// Who opened the radio's session for a program that only listens on the cable, and the radio's own HELLO_ACK to it. It sends
/// nothing after that but the SUBSCRIBE of the I/Q, which no paired device may ask for (page.rs).
struct Opener {
    id: u32,
    ack: Vec<u8>,
}

struct Up {
    road: road::Road,
    client: u32,
    opener: Option<Opener>,
    ack: Vec<u8>,
    now: Option<Now>,
    control: bool,
    asked: Option<Instant>,
    streams: HashMap<u8, Vec<u8>>,
    /// The number of the last wish for the spectrum, and whether one was refused: an app at home from before the fine rows.
    row_seq: Option<u8>,
    plain: bool,
    /// Nothing has come from home for a while, and `road` said so.
    still: bool,
    /// `radio` was said.
    told: bool,
    since: Instant,
}

struct Con {
    out: Arc<Out>,
    tx: Sender<Ev>,
    listen: bool,
    met: bool,
    set: Settings,
    gen: u32,
    up: Option<Up>,
    try_at: Option<Instant>,
    fails: usize,
    /// Ends the attempt that runs now.
    stop: reach::Stop,
    pace: Arc<reach::Pace>,
    /// This device may look for its home from away: `road` is said.
    looks: bool,
    /// Why there is no radio, as last said.
    why: String,
    done: Option<String>,
    want: BTreeMap<String, Map<String, Value>>,
    n: HashMap<&'static str, u64>,
    row_at: Option<Instant>,
    supply_at: Option<Instant>,
    /// The last sound frame's counter; and when to ask for the sound again, after the radio was too busy for it.
    sound_no: Option<u16>,
    sound_again: Option<Instant>,
    pend: Vec<Pending>,
    press: i64,
    key: Option<Key>,
    /// Stops that went over to end what somebody else sends: answered once the radio is off, or refused at that time.
    stopping: Vec<(Option<i64>, Instant)>,
    /// Why our last key-up ended, until the radio says that it is off.
    word: Option<&'static str>,
    /// The radio ended our last key-up, or took control back: it takes no PTT on before a PTT off (firmware/opctl, need_off).
    /// That goes out with the next press, never by itself: whoever ended it may be sending by now.
    off_first: bool,
    ended: Option<&'static str>,
    /// After a Stop: what the APRS beacon was set to, 0 until the radio has said it.
    beacon: Option<i32>,
    moved_by: Option<&'static str>,
    rows: BTreeMap<u16, i32>,
    line: String,
    seq: u8,
    /// The last word from Dashboard; and since when the radio sends.
    heard: Instant,
    on_since: Option<Instant>,
    page: page::Page,
    firm: firmware::Firm,
}

/// The row APRS beacon (hub::STARTS_TX): 0 is off, else every so many minutes.
const APRS_BEACON: u16 = 16928;

fn at() -> f64 { (SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_millis() as f64) / 1000.0 }
fn inside(l: &[[u32; 2]], hz: u32) -> bool { l.iter().any(|r| (r[0]..=r[1]).contains(&hz)) }
fn u16le(p: &[u8], i: usize) -> u16 { u16::from_le_bytes([p[i], p[i + 1]]) }
fn u32le(p: &[u8], i: usize) -> u32 { u32::from_le_bytes([p[i], p[i + 1], p[i + 2], p[i + 3]]) }
fn base64(b: &[u8]) -> String {
    const A: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut s = String::with_capacity(b.len() * 4 / 3 + 4);
    for c in b.chunks(3) {
        let v = (c[0] as u32) << 16 | (*c.get(1).unwrap_or(&0) as u32) << 8 | *c.get(2).unwrap_or(&0) as u32;
        for i in 0..4 {
            s.push(if i <= c.len() { A[(v >> (18 - 6 * i)) as usize & 63] as char } else { '=' });
        }
    }
    s
}

const WRONG: &str = "Something is missing or wrong in that message.";
const LISTENS: &str = "This device may only listen. Someone at the computer at home can tick \"May tune\" for it.";

impl Con {
    fn new(out: Arc<Out>, tx: Sender<Ev>, listen: bool) -> Con {
        Con {
            out, tx, listen, met: false, set: Settings::default(), gen: 0, up: None, try_at: None, fails: 0, stop: reach::Stop::default(), pace: Arc::default(), looks: false, why: String::new(), done: None,
            want: BTreeMap::new(), n: HashMap::new(), row_at: None, supply_at: None, sound_no: None, sound_again: None, pend: Vec::new(), press: 0, key: None, stopping: Vec::new(), word: None, off_first: false,
            ended: None, beacon: None, moved_by: None, rows: BTreeMap::new(), line: String::new(), seq: 0, heard: Instant::now(), on_since: None, page: page::Page::default(), firm: firmware::Firm::default(),
        }
    }
    fn tell(&self, v: Value) { self.out.put(false, &v) }
    fn stream(&mut self, kind: &'static str, mut v: Value) {
        let n = self.n.entry(kind).or_insert(0);
        v["type"] = kind.into();
        v["n"] = (*n).into();
        *n += 1;
        self.out.put(kind != "heard", &v);
    }
    fn answer(&self, id: Option<i64>, no: Option<&str>) {
        match (id, no) {
            (None, _) => {}
            (Some(id), None) => self.tell(json!({"type": "done", "id": id})),
            (Some(id), Some(why)) => self.tell(json!({"type": "refused", "id": id, "why": why})),
        }
    }
    fn may_send(&self) -> bool { !self.listen && !self.set.home }
    fn model(&self) -> &'static Model {
        let id = self.up.as_ref().and_then(|u| u.ack.get(4).copied());
        MODELS.iter().find(|m| Some(m.id) == id).unwrap_or(&MODELS[0])
    }
    fn has(&self, bit: u32) -> bool { self.up.as_ref().map_or(false, |u| u.ack.len() >= 10 && u32le(&u.ack, 6) >> bit & 1 != 0) }
    fn now(&self) -> Option<&Now> { self.up.as_ref().filter(|u| u.told).and_then(|u| u.now.as_ref()) }

    /// A frame to the radio; its number.
    fn send(&mut self, ty: u8, p: &[u8]) -> u8 {
        self.seq = self.seq.wrapping_add(1);
        if let Some(u) = &self.up {
            u.road.hub.from_client(u.client, &hub::frame(ty, self.seq, p));
        }
        self.seq
    }

    fn say_radio(&mut self) {
        let Some(u) = self.up.as_ref().filter(|u| u.told) else {
            if !self.why.is_empty() {
                self.tell(json!({"type": "radio", "name": null, "can": [], "why": self.why}));
            }
            return;
        };
        let _ = u;
        let m = self.model();
        let mut can = vec!["tune"];
        for (bit, words) in [(1, &["meter", "supply"][..]), (3, &["spectrum"][..]), (4, &["heard"][..]), (8, &["sound"][..])] {
            if self.has(bit) {
                can.extend(words);
            }
        }
        let mut r = json!({"type": "radio", "name": m.name, "maker": m.maker, "modes": MODES.iter().enumerate().filter(|m| m.0 != 3).map(|m| m.1).collect::<Vec<_>>(), "hears": m.hears, "controls": self.controls()});
        if self.may_send() && self.has(2) && !m.sends.is_empty() {
            can.push("send");
            r["sends"] = json!(m.sends);
        }
        r["can"] = json!(can);
        self.tell(r);
        self.say_state();
    }
    fn controls(&self) -> Value {
        let row = |(id, name, item): &(&str, &str, u16)| {
            let high = hub::REMOTE_ROWS.iter().find(|r| r.0 == *item)?.1;
            self.rows.contains_key(item).then(|| json!({"id": id, "name": name, "kind": "number", "low": 0, "high": high, "step": 1}))
        };
        CONTROLS.iter().filter_map(row).collect()
    }
    /// That nothing is sent, where there is no radio to ask.
    fn say_silent(&self, hz: i64, mode: &str) {
        let mut s = json!({"type": "state", "at": at(), "hz": hz, "mode": mode, "sending": false});
        if let Some(e) = self.ended {
            s["ended"] = e.into();
        }
        self.tell(s);
    }
    /// Nothing without a radio, or before it has said where it is.
    fn say_state(&self) {
        let Some(n) = self.now() else { return };
        let mut s = json!({"type": "state", "at": at(), "hz": n.hz, "mode": MODES.get(n.mode).unwrap_or(&""), "width": n.width, "sending": n.sending});
        if n.tx != n.hz && self.has(2) {
            s["sends_on"] = n.tx.into();
        }
        if n.sending {
            s["by"] = if self.key.is_some() || self.word.is_some() || self.page_runs() { "this screen" } else if self.set.home { "the radio at home" } else { "the radio itself" }.into();
        } else if let Some(e) = self.ended {
            s["ended"] = e.into();
        }
        if let Some(m) = self.moved_by {
            s["moved_by"] = m.into();
        }
        let c: Map<String, Value> = CONTROLS.iter().filter_map(|(id, _, item)| Some((id.to_string(), json!(self.rows.get(item)?)))).collect();
        if !c.is_empty() {
            s["controls"] = c.into();
        }
        self.tell(s);
    }

    // ---- the road
    fn open(&mut self) {
        self.gen += 1;
        self.try_at = None;
        if self.firm_first() {
            return;
        }
        let (gen, set, tx, listen) = (self.gen, self.set.clone(), self.tx.clone(), self.listen);
        self.stop = reach::Stop::default();
        let (stop, pace) = (self.stop.clone(), self.pace.clone());
        std::thread::spawn(move || {
            let tell = |s: Result<reach::Step, &'static str>| drop(tx.send(s.map_or_else(|n| Ev::Note(gen, n), |s| Ev::Step(gen, s))));
            let up = match open(&set, &pace, &stop, &tell) {
                Ok(r) => r,
                Err(f) => return drop(tx.send(Ev::Down(gen, f))),
            };
            // To listen on the cable, the program is a paired device of its own hub, and what isn't on that list never
            // reaches the port. Somebody must open the radio's session for it.
            let far = up.hub.is_far();
            let mut opener = None;
            if listen && !far {
                let ack = Arc::new(Mutex::new(Vec::new()));
                let its = ack.clone();
                let id = up.hub.attach(Role::Local, Box::new(move |d| {
                    if let Delivery::Bytes(b) = d {
                        if b.len() > 8 && b[4] == t::HELLO_ACK {
                            *its.lock().unwrap() = b[6..b.len() - 2].to_vec();
                        }
                    }
                    true
                }));
                up.hub.from_client(id, &hub::frame(t::HELLO, 1, &hello()));
                let end = Instant::now() + ANSWER;
                while !up.hub.session_open() {
                    if Instant::now() > end {
                        up.hub.close();
                        return drop(tx.send(Ev::Down(gen, later(SILENT))));
                    }
                    std::thread::sleep(Duration::from_millis(20));
                }
                std::thread::sleep(Duration::from_millis(20)); // the hub hands the answer on after it has noted it
                let ack = ack.lock().unwrap().clone();
                opener = Some(Opener { id, ack });
            }
            let (dec, sink_tx) = (Mutex::new(Decoder::long()), tx.clone());
            let sink: hub::Sink = Box::new(move |d| match d {
                Delivery::Bytes(b) => dec.lock().unwrap().feed(&b, Instant::now()).into_iter().all(|f| sink_tx.send(Ev::Frame(gen, f)).is_ok()),
                Delivery::Lost(_) => sink_tx.send(Ev::Lost(gen)).is_ok(),
            });
            let client = if listen && !far { up.hub.attach_remote(Level::Tune, sink) } else { up.hub.attach(Role::Local, sink) };
            let _ = tx.send(Ev::Up(gen, up, client, opener));
        });
    }
    /// `road`: the way to a radio at home, for a device that may look for it from away. `radio` says the same in words, for
    /// a program that doesn't know this message.
    fn say_road(&self, way: Option<&str>, state: &str, text: &str, more: Value) {
        let mut v = json!({"type": "road", "at": at(), "way": way, "state": state, "text": text});
        if let (Some(v), Value::Object(m)) = (v.as_object_mut(), more) {
            v.extend(m);
        }
        self.tell(v);
    }
    /// The line to a radio at home stands still, or goes on again: said once each.
    fn flows(&mut self, now: Instant) {
        let home = self.set.home;
        let Some(u) = self.up.as_mut().filter(|u| home && u.told) else { return };
        let still = u.road.still(now);
        if still == u.still {
            return;
        }
        u.still = still;
        let way = if u.road.away { "away" } else { "home" };
        if still {
            self.say_road(Some(way), "still", "Nothing comes from the computer at home just now. The line stands still.", json!({}));
        } else {
            self.say_road(Some(way), "there", "The line from the computer at home flows again.", json!({}));
        }
    }
    fn step(&mut self, s: reach::Step) {
        self.looks = true;
        match s {
            reach::Step::Home(most) => self.say_road(Some("home"), "looking", "Looking for the computer at home on this network.", json!({"most": most.as_secs_f64()})),
            reach::Step::Away(most) => {
                self.say_road(Some("away"), "looking", reach::LOOKING, json!({"most": most.as_secs_f64()}));
                self.why = reach::LOOKING.into();
                self.say_radio();
            }
        }
    }
    fn down(&mut self, f: Fault) {
        // a line from away that has stood for a while is called again at once: the device has moved to another network
        let moved = self.up.as_ref().map_or(false, |u| u.told && u.road.away && u.since.elapsed() >= Duration::from_secs(10));
        // where it was sending, when it went
        let sent = self.now().filter(|n| n.sending).map(|n| (i64::from(n.hz), *MODES.get(n.mode).unwrap_or(&"")));
        let says = self.looks || self.up.as_ref().map_or(false, |u| u.still);
        let told = self.up.take().map(|u| {
            // off this thread: closing a hub writes to a port that may be stuck
            std::thread::spawn(move || u.road.hub.close());
            u.told
        });
        let broke = if self.set.home { road::BROKE } else { "The radio's cable or its power went away." };
        for p in std::mem::take(&mut self.pend) {
            self.over(&p, broke);
        }
        if let Some(k) = self.key.take() {
            self.answer(k.id, Some(broke));
        }
        for (id, _) in std::mem::take(&mut self.stopping) {
            self.answer(id, Some(broke));
        }
        self.word = None;
        self.rows.clear();
        let news = self.why != f.why || told == Some(true);
        self.why = f.why.clone();
        if news {
            self.page_down();
            self.say_radio();
        }
        if let Some((hz, mode)) = sent {
            self.ended = Some("radio");
            self.say_silent(hz, mode);
        }
        if told == Some(true) {
            self.fails = 0;
        }
        if f.again {
            let pause = if moved { 0 } else { pause(self.fails, &f.why) };
            self.try_at = Some(Instant::now() + Duration::from_secs(pause));
            self.fails += usize::from(!moved);
            if says {
                self.say_road(None, "none", &f.why, json!({"again": pause}));
            }
        } else {
            if says {
                self.say_road(None, "none", &f.why, json!({}));
            }
            self.tell(json!({"type": "note", "text": f.why}));
            self.done = Some(f.why);
        }
    }
    fn came(&mut self, road: road::Road, client: u32, opener: Option<Opener>) {
        let over = road.end.lock().unwrap().clone();
        if let Some(f) = over {
            return self.down(f); // it closed before it was here
        }
        if self.looks {
            let (way, text) = if road.away { ("away", "Connected from away, straight to the computer at home.") } else { ("home", "Connected on this network.") };
            self.say_road(Some(way), "there", text, json!({}));
        }
        self.up = Some(Up { road, client, opener, ack: Vec::new(), now: None, control: false, asked: None, streams: HashMap::new(), row_seq: None, plain: false, still: false, told: false, since: Instant::now() });
        self.off_first = false; // a new session
        self.send(t::HELLO, &hello());
        self.try_at = Some(Instant::now() + ANSWER); // silence: see tick
    }

    /// The streams the radio should send, from what Dashboard wants.
    fn subscribe(&mut self) {
        let mut l: HashMap<u8, Vec<u8>> = HashMap::from([(1, vec![1, 5, 0, 0])]);
        if self.want.contains_key("meter") || self.want.contains_key("supply") {
            l.insert(2, vec![2, 4, 0, 0]);
        }
        if self.want.contains_key("heard") {
            l.insert(4, vec![4, 1, 0, 0]);
        }
        if self.want.contains_key("sound") {
            l.insert(STREAM_AUDIO, vec![STREAM_AUDIO, 1, 0, 0]);
        }
        // Our own page's beside them: the larger wish of the two, so neither takes a stream away from the other. Of the
        // spectrum each then has its own part and points (`fine::fit`).
        let row = match (self.row_wish(), self.page.picture()) {
            (Some(a), Some(b)) => Some(a.with(&b)),
            (a, b) => a.or(b),
        };
        if let Some(mut w) = row {
            if self.up.as_ref().map_or(false, |u| u.plain) {
                w = Wish { points: w.points.min(RADIO_POINTS), centre: 0, span: 0, ..w };
            }
            w.points = w.points.max(32); // the radio's least
            l.insert(3, w.bytes());
        }
        for (s, rate, points) in self.page.wishes().into_iter().filter(|w| w.0 != 3) {
            let w = l.entry(s).or_insert_with(|| vec![s, 0, 0, 0]);
            let [a, b] = points.max(u16le(w, 2)).to_le_bytes();
            *w = vec![s, rate.max(w[1]), a, b];
        }
        self.sound_again = None;
        for s in 1..=page::STREAM_IQ {
            let had = self.up.as_ref().and_then(|u| u.streams.get(&s).cloned());
            if had.as_ref() != l.get(&s) {
                let p = l.get(&s).cloned().unwrap_or_else(|| vec![s, 0, 0, 0]);
                match self.up.as_ref().and_then(|u| Some((u, u.opener.as_ref()?))).filter(|_| s == page::STREAM_IQ) {
                    Some((u, o)) => drop(u.road.hub.from_client(o.id, &hub::frame(t::SUBSCRIBE, 0, &p))),
                    None => {
                        let seq = self.send(t::SUBSCRIBE, &p);
                        if let (3, Some(u)) = (s, &mut self.up) {
                            u.row_seq = Some(seq);
                        }
                    }
                }
            }
        }
        if let Some(u) = &mut self.up {
            u.streams = l;
        }
    }
    /// Dashboard's wish for the spectrum: `points`, `per_second`, and for a zoom `span` with `hz`, its middle.
    fn row_wish(&self) -> Option<Wish> {
        let w = self.want.get("spectrum")?;
        let n = |k: &str| w.get(k).and_then(Value::as_f64);
        let points = n("points").unwrap_or(256.0).clamp(POINTS_LEAST as f64, POINTS as f64) as u16;
        let span = n("span").filter(|s| *s > 0.0 && *s < SPAN as f64).map_or(0, |s| (s as u32).max(SPAN_LEAST));
        let centre = if span == 0 { 0 } else { n("hz").unwrap_or(0.0).clamp(0.0, u32::MAX as f64) as u32 };
        Some(Wish { rate: self.rows_a_second().ceil() as u8, points, centre, span })
    }
    fn rows_a_second(&self) -> f64 { rows(self.want.get("spectrum").and_then(|w| w.get("per_second")).and_then(Value::as_f64)) }

    /// Asks for control, unless it was asked a moment ago.
    fn ask_control(&mut self) {
        let now = Instant::now();
        if self.up.as_ref().map_or(false, |u| !u.control && u.asked.map_or(true, |a| now - a > Duration::from_secs(1))) {
            self.send(t::CONTROL, &[1]);
            if let Some(u) = &mut self.up {
                u.asked = Some(now);
            }
        }
    }
    fn change(&mut self, id: Option<i64>, ty: u8, payload: Vec<u8>, hz: Option<u32>) {
        self.pend.push(Pending { id, page: None, seq: None, ty, payload, hz, until: Instant::now() + ANSWER });
        self.push();
    }
    fn push(&mut self) {
        if !self.up.as_ref().map_or(false, |u| u.control) {
            return if self.pend.iter().any(|p| p.seq.is_none()) { self.ask_control() };
        }
        for i in 0..self.pend.len() {
            if self.pend[i].seq.is_none() {
                let (ty, p) = (self.pend[i].ty, self.pend[i].payload.clone());
                self.pend[i].seq = Some(self.send(ty, &p));
            }
        }
    }
    /// The pending change that `f` answers.
    fn settled(&mut self, ty: u8, seq: u8) -> Option<Pending> {
        let i = self.pend.iter().position(|p| p.ty == ty && p.seq == Some(seq))?;
        Some(self.pend.remove(i))
    }
    /// A change that comes to nothing, for `why`.
    fn over(&mut self, p: &Pending, why: &str) {
        match p.page {
            Some(seq) => self.page_refused(p.ty, seq, why),
            None => self.answer(p.id, Some(why)),
        }
    }
    /// `why` as it stands for a radio at home, and without the home for one on this computer's cable.
    fn placed(&self, why: &str) -> String { if self.set.home { why.into() } else { hub::near(why) } }
    fn refuse_waiting(&mut self, why: &str) {
        let (wait, rest): (Vec<_>, Vec<_>) = std::mem::take(&mut self.pend).into_iter().partition(|p| p.seq.is_none());
        self.pend = rest;
        for p in wait {
            self.over(&p, why);
        }
    }

    // ---- what the radio says
    fn frame(&mut self, f: Frame) {
        self.page_hears(&f);
        let p = &f.payload[..];
        match f.ty {
            t::HELLO_ACK if p.len() >= 11 => {
                let Some(u) = &mut self.up else { return };
                u.ack = p.to_vec();
                u.control = p[10] == CONTROL;
                self.try_at = None;
                if openpmr_link::update::Radio::read(p).map_or(false, |r| r.updater()) {
                    return self.firm_waits();
                }
                if self.may_send() {
                    self.ask_control(); // before all else: the radio answers in turn, so a press that comes on its first state finds it
                }
                self.subscribe();
                for c in CONTROLS {
                    self.send(t::SET_GET, &c.2.to_le_bytes());
                }
                self.send(t::STATE_GET, &[]);
            }
            t::STATE if p.len() >= 12 => {
                let ours = self.settled(t::STATE_SET, f.seq);
                let new = Now { hz: u32le(p, 0), tx: u32le(p, 4), mode: p[8] as usize, width: u16le(p, 10), sending: p[9] & 1 != 0 };
                let Some(u) = &mut self.up else { return };
                if u.ack.is_empty() {
                    return;
                }
                let old = u.now.replace(new.clone());
                if !u.told {
                    u.told = true;
                    self.why.clear();
                    self.fails = 0;
                    self.moved_by = None;
                    self.say_radio();
                    return self.page_word();
                }
                let old = old.unwrap_or_default();
                if ours.is_some() {
                    self.moved_by = Some("dashboard");
                } else if (old.hz, old.mode) != (new.hz, new.mode) && !self.pend.iter().any(|p| p.ty == t::STATE_SET) {
                    self.moved_by = Some(if self.page.moved() { "dashboard" } else { "radio" });
                }
                if old.sending && !new.sending {
                    self.quiet();
                } else if ours.is_some() || old != new {
                    self.say_state();
                }
                if let Some(o) = ours {
                    let room = if new.hz < 30_000_000 { 500 } else { 5000 };
                    let there = o.hz.map_or(true, |h| h.abs_diff(new.hz) <= room);
                    self.answer(o.id, (!there).then_some("The radio went to another frequency than that one."));
                }
            }
            t::SETTING if p.len() >= 7 => {
                let (item, v) = (u16le(p, 0), u32le(p, 3) as i32);
                if item == APRS_BEACON && p[2] & 1 != 0 {
                    match self.beacon {
                        Some(0) if v > 0 => self.beacon = Some(v), // what it was; the answer to the change comes next
                        Some(was) if was > 0 && v == 0 => {
                            self.beacon = None;
                            let every = if was == 1 { "minute".into() } else { format!("{was} minutes") };
                            self.tell(json!({"type": "note", "text": format!("Stop turned the APRS beacon off. It was on, every {every}.")}));
                        }
                        _ => self.beacon = None,
                    }
                }
                if !CONTROLS.iter().any(|c| c.2 == item) || p[2] & 1 == 0 {
                    return;
                }
                let ours = self.settled(t::SET_VALUE, f.seq);
                let new = self.rows.insert(item, v);
                if new.is_none() && self.now().is_some() {
                    self.say_radio(); // one control more
                } else if new != Some(v) || ours.is_some() {
                    self.say_state();
                }
                if let Some(o) = ours {
                    self.answer(o.id, None);
                }
            }
            t::ACCESS if !p.is_empty() => {
                let Some(u) = &mut self.up else { return };
                u.control = p[0] == CONTROL;
                u.asked = None;
                match (p[0], p.get(1).copied().unwrap_or(0)) {
                    (CONTROL, _) => self.push(),
                    (1, _) => {
                        self.refuse_waiting("The radio asks whether this may control it. Answer there, then try again.");
                    }
                    (_, REASON_TAKEN_BACK) => {
                        self.off_first = true;
                        self.refuse_waiting(&self.placed(&hub::used(p.get(2).copied().unwrap_or(0))));
                    }
                    (_, REASON_OTHER) => self.refuse_waiting("Someone at the computer with the radio is using it, or a program there is. Try again in a minute."),
                    _ => self.refuse_waiting("The radio did not give this program control."),
                }
            }
            t::ERROR if p.len() >= 4 && p[1] == t::SUBSCRIBE && self.up.as_ref().map_or(false, |u| !u.plain && u.row_seq == Some(f.seq) && u.streams.get(&3).map_or(false, |w| w.len() > 4)) => {
                if let Some(u) = &mut self.up {
                    u.plain = true;
                    u.streams.remove(&3);
                }
                self.subscribe();
            }
            t::ERROR if p.len() >= 4 => self.no(p[0], p[1], p[2], p[3]),
            t::PTT_STATE if !p.is_empty() => {
                let on = p[0] != 0;
                let was = self.now().map_or(false, |n| n.sending);
                if let Some(n) = self.up.as_mut().and_then(|u| u.now.as_mut()) {
                    n.sending = on;
                }
                if on {
                    let id = self.key.as_mut().and_then(|k| k.id.take());
                    if !was {
                        self.say_state();
                    }
                    self.answer(id, None);
                } else if p.get(1) == Some(&0) && self.key.as_ref().map_or(false, |k| k.id.is_some()) {
                    // the answer to the PTT off before this press's PTT on: a press that is turned down always has a reason
                } else {
                    self.off_first |= self.key.is_some() || was && self.page_holds();
                    if let Some(k) = &self.key {
                        self.answer(k.id, Some("The radio did not start sending. Its own screen says why."));
                    }
                    if was {
                        self.quiet();
                    }
                    self.key = None;
                    self.word = None;
                    if was {
                        self.page_off();
                    }
                }
            }
            t::METERS if p.len() >= 8 => self.meters(p),
            t::SPECTRUM if p.len() >= 15 => self.spectrum(p),
            t::AUDIO if p.len() == sound::PAYLOAD && p[2] == sound::FORMAT => self.sound(p),
            t::TEXT if p.len() >= 2 && p[0] != 7 && self.want.contains_key("heard") => {
                self.line.push_str(&String::from_utf8_lossy(&p[2..]));
                if p[1] & 1 != 0 || self.line.len() > 200 {
                    let text = std::mem::take(&mut self.line);
                    let by = SOURCES.get(p[0] as usize).copied().filter(|s| !s.is_empty()).unwrap_or("text decoder");
                    if !text.trim().is_empty() {
                        let hz = self.now().map(|n| n.hz);
                        self.stream("heard", json!({"what": "text", "by": by, "at": at(), "text": text.trim(), "hz": hz}));
                    }
                }
            }
            _ => {}
        }
    }
    /// The radio stopped sending.
    fn quiet(&mut self) {
        let asked = std::mem::take(&mut self.stopping);
        // The hub's and the radio's own second runs out with ours: whichever ends it first, the finger was gone
        let until = self.key.as_ref().map(|k| k.until).or(self.page_until());
        let lapsed = until.map_or(false, |u| Instant::now() + Duration::from_millis(100) >= u);
        self.ended = Some(self.word.take().unwrap_or(if !asked.is_empty() { "stop" } else if lapsed { "no-repeat" } else { "radio" }));
        self.off_first |= self.key.take().is_some(); // this may come before the PTT_STATE
        self.off_first |= self.page_holds();
        self.page_off();
        self.say_state();
        for (id, _) in asked {
            self.answer(id, None);
        }
    }
    /// The radio's receive sound, before its volume: on the cable as it comes, over the line out of road.rs's buffer. A hole
    /// in the radio's own count is one in `n`.
    fn sound(&mut self, p: &[u8]) {
        if !self.want.contains_key("sound") {
            return;
        }
        let no = u16le(p, 0);
        let lost = self.sound_no.map_or(0, |l| no.wrapping_sub(l).wrapping_sub(1));
        if lost < 500 {
            *self.n.entry("sound").or_insert(0) += u64::from(lost);
        }
        self.sound_no = Some(no);
        let late = self.up.as_ref().and_then(|u| u.road.sound.as_ref()).map_or(0.0, |s| s.behind().as_secs_f64());
        self.stream("sound", json!({"at": at() - 0.02 - late, "rate": sound::RATE, "flat": false, "data": base64(&p[3..])}));
    }
    /// An ERROR: which of our messages it answers, and in what words.
    fn no(&mut self, code: u8, ty: u8, seq: u8, detail: u8) {
        let listener = code == ERR_LINK_REFUSED && detail == hub::why::LISTENER;
        let busy = self.placed(hub::busy(detail));
        let why = match code {
            _ if listener => LISTENS,
            ERR_LINK_REFUSED => "That is not available from here.",
            ERR_BUSY => &busy,
            ERR_LISTEN_ONLY => "The radio did not give this program control.",
            hub::ERR_BAD_VALUE => "The radio does not take that value.",
            hub::ERR_TX_REFUSED => "The radio did not start sending. Its own screen says why.",
            _ => "The radio refused that.",
        };
        if ty == t::SUBSCRIBE && code == ERR_BUSY {
            self.sound_again = Some(Instant::now() + Duration::from_secs(5)); // a backup or an update of the radio runs
            return;
        }
        if ty == t::CONTROL {
            if let Some(u) = &mut self.up {
                u.asked = None;
            }
            return self.refuse_waiting(why);
        }
        if code == ERR_LISTEN_ONLY {
            if let Some(u) = &mut self.up {
                u.control = false;
            }
        }
        if ty == t::SET_VALUE && self.beacon.map_or(false, |was| was > 0) && !self.pend.iter().any(|p| p.seq == Some(seq)) {
            self.beacon = None;
            self.tell(json!({"type": "note", "text": "The APRS beacon is still on: turn it off in the radio's settings."}));
        }
        if ty == t::PTT {
            if let Some(k) = self.key.take() {
                self.answer(k.id, Some(why));
            }
        } else if let Some(p) = self.settled(ty, seq) {
            match p.page {
                Some(its) => self.page_change_refused(ty, its, code, detail),
                None => self.answer(p.id, Some(why)),
            }
        }
    }
    fn meters(&mut self, p: &[u8]) {
        if self.want.contains_key("meter") {
            let sending = self.now().map_or(false, |n| n.sending);
            let v = if sending {
                let swr = u16le(p, 4);
                let mut v = json!({"at": at(), "watts": u16le(p, 2) as f64 / 10.0});
                if swr != 0 {
                    v["swr"] = json!(swr as f64 / 100.0);
                }
                v
            } else {
                json!({"at": at(), "dbm": u16le(p, 0) as i16 as f64 / 10.0})
            };
            self.stream("meter", v);
        }
        let volts = u16le(p, 6) as f64 / 1000.0;
        if self.want.contains_key("supply") && volts > 0.0 && self.supply_at.map_or(true, |a| a.elapsed() >= Duration::from_secs(5)) {
            self.supply_at = Some(Instant::now());
            self.stream("supply", json!({"at": at(), "volts": volts}));
        }
    }
    fn spectrum(&mut self, p: &[u8]) {
        let Some(p) = self.row_wish().and_then(|w| fine::fit(p, &w)) else { return };
        let n = u16le(&p, 13) as usize;
        // The home page's own picture may run faster than what was asked for here: rows are thinned to the wish.
        let gap = Duration::from_secs_f64(0.8 / self.rows_a_second());
        if self.row_at.map_or(false, |a| a.elapsed() < gap) {
            return;
        }
        self.row_at = Some(Instant::now());
        let v = json!({"at": at(), "hz": u32le(&p, 2), "span": u32le(&p, 6), "low": u16le(&p, 10) as i16 as f64 / 10.0, "step": p[12] as f64 / 10.0, "points": base64(&p[15..15 + n])});
        self.stream("spectrum", v);
    }

    // ---- what Dashboard says
    fn say(&mut self, m: &Value) {
        let id = m.get("id").and_then(Value::as_i64);
        let kind = m.get("type").and_then(Value::as_str).unwrap_or("");
        let no = match kind {
            "hello" => return self.hello(m, id),
            "stop" => return self.stop(id),
            "ping" => None,
            _ if !self.met => Some("Dashboard must say hello first."),
            "want" => self.wants(m),
            "tune" | "set" | "send" if self.now().is_none() => {
                // The finger's lift needs no radio
                if kind == "send" && m.get("on") == Some(&Value::Bool(false)) { None } else { Some("There is no radio now.") }
            }
            "tune" => match self.tune(m, id) {
                Ok(()) => return,
                Err(e) => Some(e),
            },
            "set" => match self.set_row(m, id) {
                Ok(()) => return,
                Err(e) => Some(e),
            },
            "send" => match self.press(m, id) {
                Ok(true) => None,
                Ok(false) => return,
                Err(e) => Some(e),
            },
            "page" => {
                self.page_said(m);
                None
            }
            "position" | "time" => Some("This radio takes no position and no time from here."),
            _ => Some("The connector doesn't know that message."),
        };
        self.answer(id, no);
    }
    fn hello(&mut self, m: &Value, id: Option<i64>) {
        if m.get("speaks").and_then(Value::as_i64) != Some(1) {
            return self.answer(id, Some("This connector speaks version 1 only."));
        }
        self.answer(id, None);
        if self.met {
            return self.say_radio(); // the language or the units changed: nothing else does
        }
        let s = |k: &str| m.get("settings").and_then(|s| s.get(k)).and_then(Value::as_str).unwrap_or("").trim().to_string();
        self.set = Settings {
            home: s("road") == HOME,
            port: s("port"),
            address: s("address"),
            code: s("code"),
            folder: m.get("folder").and_then(Value::as_str).map(PathBuf::from),
        };
        self.met = true;
        self.open();
    }
    /// All of a list or nothing. A stream that stays as it was goes on counting.
    fn wants(&mut self, m: &Value) -> Option<&'static str> {
        let Some(l) = m.get("list").and_then(Value::as_array) else { return Some(WRONG) };
        let mut want = BTreeMap::new();
        for w in l {
            let (name, w) = match w {
                Value::String(s) => (s.clone(), Map::new()),
                Value::Object(o) => match o.get("stream").and_then(Value::as_str) {
                    Some(s) => (s.to_string(), o.clone()),
                    None => return Some(WRONG),
                },
                _ => return Some(WRONG),
            };
            if name == "sound" && w.get("flat") == Some(&Value::Bool(true)) {
                return Some("This radio gives its sound as it plays it, not straight from the FM detector.");
            }
            want.insert(name, w);
        }
        for s in ["meter", "spectrum", "supply", "heard", "sound"] {
            if want.get(s) != self.want.get(s) {
                self.n.insert(s, 0);
                if s == "sound" {
                    self.sound_no = None;
                }
            }
        }
        self.want = want;
        self.supply_at = None;
        if self.up.as_ref().map_or(false, |u| !u.ack.is_empty()) {
            self.subscribe();
        }
        None
    }
    fn tune(&mut self, m: &Value, id: Option<i64>) -> Result<(), &'static str> {
        let hz = m.get("hz").and_then(Value::as_f64).ok_or(WRONG)?;
        if self.now().map_or(false, |n| n.sending) {
            return Err("The radio is sending, so it stays where it is.");
        }
        if !(hz >= 1.0 && hz <= u32::MAX as f64) || !inside(self.model().hears, hz as u32) {
            return Err("The radio does not hear on that frequency.");
        }
        let mode = match m.get("mode") {
            None | Some(Value::Null) => None,
            Some(x) => Some(x.as_str().and_then(|s| MODES.iter().position(|n| *n == s)).ok_or("The radio has no mode of that name.")? as u8),
        };
        let filter_hz = match m.get("width") {
            None | Some(Value::Null) => None,
            Some(w) => Some(w.as_f64().filter(|w| (50.0..=20_000.0).contains(w)).ok_or("The radio has no filter of that width.")? as u16),
        };
        let p = hub::state_set(&rigctld::SetFields { rx_hz: Some(hz as u32), mode, filter_hz, ..Default::default() });
        self.change(id, t::STATE_SET, p, Some(hz as u32));
        Ok(())
    }
    fn set_row(&mut self, m: &Value, id: Option<i64>) -> Result<(), &'static str> {
        let name = m.get("control").and_then(Value::as_str).ok_or(WRONG)?;
        let item = CONTROLS.iter().find(|c| c.0 == name && self.rows.contains_key(&c.2)).ok_or("The radio has no such control.")?.2;
        let high = hub::REMOTE_ROWS.iter().find(|r| r.0 == item).map_or(0, |r| r.1);
        let v = m.get("value").and_then(Value::as_f64).ok_or(WRONG)?;
        if !(0.0..=high as f64).contains(&v) {
            return Err("That value is out of the control's range.");
        }
        let mut p = item.to_le_bytes().to_vec();
        p.extend_from_slice(&(v.round() as i32).to_le_bytes());
        self.change(id, t::SET_VALUE, p, None);
        Ok(())
    }
    /// Hold to talk. Ok(true): done now; Ok(false): the radio's word answers it.
    fn press(&mut self, m: &Value, id: Option<i64>) -> Result<bool, &'static str> {
        if !self.may_send() {
            return Err("Over this line the radio can be listened to and tuned, not more.");
        }
        let press = m.get("press").and_then(Value::as_i64).ok_or(WRONG)?;
        let on = m.get("on").and_then(Value::as_bool).ok_or(WRONG)?;
        if !on {
            self.press = self.press.max(press);
            self.unkey("released");
            return Ok(true);
        }
        if id.is_none() {
            if self.key.as_ref().map_or(false, |k| k.press == press) {
                self.send(t::PTT, &[1]);
                self.key.as_mut().unwrap().until = Instant::now() + HOLD;
            }
            return Ok(true);
        }
        if press <= self.press {
            return Err("That press is over. Press again.");
        }
        if self.key.is_some() || self.page_holds() || self.now().map_or(true, |n| n.sending) {
            return Err("The radio is sending already.");
        }
        let tx = self.now().map_or(0, |n| n.tx);
        if !inside(self.model().sends, tx) {
            return Err("The radio can't send on this frequency.");
        }
        if !self.up.as_ref().map_or(false, |u| u.control) {
            let waits = self.up.as_ref().map_or(false, |u| u.asked.is_some());
            self.ask_control();
            if waits {
                return Err("The radio has not said yet whether this program may control it. Press again.");
            }
            return Err("The radio has not given this program control. Allow it on the radio, then press again.");
        }
        self.press = press;
        self.word = None;
        self.key = Some(Key { press, id, until: Instant::now() + HOLD });
        if std::mem::take(&mut self.off_first) {
            self.send(t::PTT, &[0]);
        }
        self.send(t::PTT, &[1]);
        let hz = self.now().map_or(tx, |n| n.hz);
        if tx != hz {
            let mhz = |hz: u32| format!("{:.6}", hz as f64 / 1e6);
            self.tell(json!({"type": "note", "text": format!("The radio sends on {} MHz, not on the {} MHz shown here: split, XIT or a shift is on.", mhz(tx), mhz(hz))}));
        }
        Ok(false)
    }
    /// Our key-up ends, for `why`. The radio's PTT_STATE says when it is off.
    fn unkey(&mut self, why: &'static str) {
        if let Some(k) = self.key.take() {
            self.answer(k.id, Some("The sending ended before it began."));
            self.word = Some(why);
            self.send(t::PTT, &[0]);
        }
    }
    fn all_stops(&mut self) {
        for (ty, p) in hub::stops() {
            self.send(ty, &p);
        }
        self.send(t::TUNER_CTL, &[0]);
    }
    /// Ends whatever is sent, whoever started it, and whatever goes on by itself between two sends: it goes out whether or not
    /// the radio is known to send now. Over the line, and with --listen-only, that is one PTT off: the one frame of that kind
    /// on a paired device's list. The hub at the radio does the rest, and only the radio's own word that it is off answers
    /// this. With nothing sent, or no line, it is answered at once.
    fn stop(&mut self, id: Option<i64>) {
        let sending = self.now().map_or(false, |n| n.sending);
        if self.may_send() {
            let ends = sending || self.key.is_some() || self.page_holds();
            if ends {
                self.unkey("stop");
                self.page_unkey("stop");
                self.word = Some("stop");
            }
            self.all_stops();
            // The APRS beacon is a setting: it goes off as at the page's own Stop, and a note says how often it was on. With nothing
            // sent it stays as it was: Dashboard says stop before the computer sleeps too.
            if ends && self.up.as_ref().map_or(false, |u| u.control) {
                self.beacon = Some(0);
                self.send(t::SET_GET, &APRS_BEACON.to_le_bytes());
                self.send(t::SET_VALUE, &[&APRS_BEACON.to_le_bytes()[..], &[0; 4]].concat());
            }
        } else {
            self.send(t::PTT, &[0]);
            if sending {
                return self.stopping.push((id, Instant::now() + ANSWER));
            }
        }
        self.answer(id, None);
        if !sending {
            // a stop is answered with a state always, also where there is no radio
            if self.now().is_some() { self.say_state() } else { self.say_silent(0, "") }
        }
    }

    fn tick(&mut self) {
        let now = Instant::now();
        self.flows(now);
        if self.try_at.map_or(false, |a| now >= a) {
            self.try_at = None;
            if self.up.is_some() {
                self.down(later(SILENT)); // no HELLO_ACK
            } else {
                self.open();
            }
        }
        if self.sound_again.map_or(false, |a| now >= a) {
            if let Some(u) = &mut self.up {
                u.streams.clear(); // whichever was refused: all that are wanted are asked for again
            }
            self.subscribe();
        }
        if self.key.as_ref().map_or(false, |k| now >= k.until) {
            self.unkey("no-repeat");
        }
        self.on_since = self.now().filter(|n| n.sending).and(self.on_since.or(Some(now)));
        self.page_tick(now);
        let (late, rest): (Vec<_>, Vec<_>) = std::mem::take(&mut self.pend).into_iter().partition(|p| now >= p.until);
        self.pend = rest;
        for p in late {
            self.over(&p, "The radio did not answer.");
        }
        let (late, rest): (Vec<_>, Vec<_>) = std::mem::take(&mut self.stopping).into_iter().partition(|s| now >= s.1);
        self.stopping = rest;
        for (id, _) in late {
            self.answer(id, Some("The radio still sends. Only someone there can end that."));
            self.say_state();
        }
        self.page_flush(false);
        self.firm_tick();
    }

    /// A firmware that is being written is finished, though whoever asked for it is gone. Nothing else goes on.
    fn run_out(&mut self, rx: &Receiver<Ev>) {
        self.firm_leave();
        let end = Instant::now() + firmware::ALONE;
        while self.flashing() && Instant::now() < end {
            match rx.recv_timeout(Duration::from_millis(20)) {
                Ok(Ev::Say(m)) if m.get("type").and_then(Value::as_str) == Some("ping") => self.say(&m),
                Ok(Ev::Firm(s)) => self.firm_step(s),
                Ok(Ev::Wrote(_)) => return self.tell(json!({"type": "busy", "on": false})),
                _ => {}
            }
            self.firm_tick();
        }
    }

    fn run(&mut self, rx: &Receiver<Ev>) -> i32 {
        let mut code = 0;
        loop {
            match rx.recv_timeout(Duration::from_millis(20)) {
                Ok(Ev::Say(m)) if m.get("type").and_then(Value::as_str) == Some("bye") => break,
                Ok(Ev::Say(m)) => {
                    self.heard = Instant::now();
                    self.say(&m)
                }
                Ok(Ev::Eof) | Err(RecvTimeoutError::Disconnected) => break,
                Ok(Ev::End(s)) => {
                    code = 128 + s; // not 0: nobody at Dashboard asked for it, so it may start it again
                    break;
                }
                Ok(Ev::Up(g, r, c, o)) if g == self.gen => self.came(r, c, o),
                Ok(Ev::Up(_, r, ..)) => r.hub.close(),
                Ok(Ev::Down(g, f)) if g == self.gen => self.down(f),
                Ok(Ev::Frame(g, f)) if g == self.gen => self.frame(f),
                Ok(Ev::Page(g, f)) if g == self.gen => self.page_own(&f),
                Ok(Ev::Firm(s)) => self.firm_step(s),
                Ok(Ev::Wrote(e)) => self.firm_over(e),
                Ok(Ev::Step(g, s)) if g == self.gen && self.up.is_none() => self.step(s),
                Ok(Ev::Note(g, text)) if g == self.gen => self.tell(json!({"type": "note", "text": text})),
                Ok(Ev::Lost(g)) if g == self.gen && self.up.is_some() => {
                    let f = self.up.as_ref().and_then(|u| u.road.end.lock().unwrap().clone());
                    self.down(f.unwrap_or_else(|| later(road::BROKE)));
                }
                Ok(_) | Err(RecvTimeoutError::Timeout) => {}
            }
            self.tick();
            if self.done.is_some() {
                break; // on purpose: Dashboard starts it again when a person wants it
            }
        }
        self.stop.store(true, std::sync::atomic::Ordering::SeqCst); // nothing goes on calling
        self.page_ends("released"); // the hub's BYE to the radio may leave a tune or a text
        self.run_out(rx);
        if let Some(u) = self.up.take() {
            let hub: Arc<Hub> = u.road.hub; // its close unkeys, says BYE and lets the port go
            let (away, done) = (u.road.away, u.road.done);
            let (tx, rx) = channel();
            std::thread::spawn(move || {
                hub.close();
                std::thread::sleep(Duration::from_millis(100)); // the line's last frames
                while away && !done.load(std::sync::atomic::Ordering::Relaxed) {
                    std::thread::sleep(Duration::from_millis(20)); // and the direct line's own end, 1.5 s at the most
                }
                let _ = tx.send(());
            });
            let _ = rx.recv_timeout(Duration::from_secs(2));
        }
        self.out.drain(Duration::from_secs(1));
        code
    }
}
/// With the commit it was built from (build.rs); pack.sh reads it out of the file too, whose program may be another computer's.
const VERSION: &str = concat!("openpmr-connector ", env!("CARGO_PKG_VERSION"), " from ", env!("OPENPMR_COMMIT"), ".");
const SILENT: &str = "The radio does not answer. Does it run OpenPMR's own firmware?";

fn hello() -> Vec<u8> {
    let name = b"Dashboard connector";
    let mut p = vec![1, 6, 0, 4, name.len() as u8];
    p.extend_from_slice(name);
    p
}

/// What this connector reaches on the internet, for "internet" in its connector.json, which Dashboard shows before a person
/// says yes. The program says it itself, since the line from away is switched on for each system alone. Nothing while it is off.
const INTERNET: [&str; 2] = ["your computer at home, straight, when you are away", "BitTorrent's public lookup network, to find it"];
fn internet() -> &'static [&'static str] { if openpmr_link::far::FAR { &INTERNET } else { &[] } }
#[test]
fn while_the_line_from_away_is_off_nothing_names_the_internet() {
    assert_eq!(internet().is_empty(), !openpmr_link::far::FAR);
    assert!(!include_str!("../connector.json").contains("\"internet\""), "pack.sh writes it from --internet, once");
}

/// SIGTERM, SIGINT and SIGHUP come as `Ev::End`. Call it before any thread starts: they are held back in all of them. If
/// the loop hangs, the program ends all the same 4 s later, and the radio's own rule ends what it sends. A firmware that is
/// being written is finished first, `firmware::ALONE` at the longest; how long the system waits is the system's.
#[cfg(target_os = "linux")]
fn ends(tx: Sender<Ev>) {
    let mut set: libc::sigset_t = unsafe { std::mem::zeroed() };
    unsafe {
        libc::sigemptyset(&mut set);
        for s in [libc::SIGTERM, libc::SIGINT, libc::SIGHUP] {
            let mut old: libc::sigaction = std::mem::zeroed();
            if libc::sigaction(s, std::ptr::null(), &mut old) == 0 && old.sa_sigaction != libc::SIG_IGN {
                libc::sigaddset(&mut set, s); // one that whoever started it had ignored stays ignored
            }
        }
        libc::pthread_sigmask(libc::SIG_BLOCK, &set, std::ptr::null_mut());
    }
    std::thread::spawn(move || {
        let mut s = 0;
        if unsafe { libc::sigwait(&set, &mut s) } == 0 {
            let _ = tx.send(Ev::End(s));
            std::thread::sleep(Duration::from_secs(4));
            let end = Instant::now() + firmware::ALONE;
            while firmware::FLASHING.load(std::sync::atomic::Ordering::Relaxed) && Instant::now() < end {
                std::thread::sleep(Duration::from_millis(200));
            }
            std::thread::sleep(Duration::from_secs(1)); // the loop's own way out
            unsafe { libc::_exit(128 + s) }
        }
    });
}
#[cfg(not(target_os = "linux"))]
fn ends(_: Sender<Ev>) {}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if args.iter().any(|a| a == "--version") {
        println!("{VERSION}");
        return;
    }
    if args.iter().any(|a| a == "--internet") {
        println!("{}", json!(internet()));
        return;
    }
    let (tx, rx) = channel();
    ends(tx.clone());
    let out = Arc::new(Out::default());
    let (o, t2) = (out.clone(), tx.clone());
    std::thread::spawn(move || o.write(std::io::stdout()));
    std::thread::spawn(move || read_lines(std::io::stdin(), &t2));
    let code = Con::new(out, tx, args.iter().any(|a| a == "--listen-only")).run(&rx);
    std::process::exit(code);
}

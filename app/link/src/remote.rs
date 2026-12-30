//! The remote server (docs/reports/remote-link.md, and docs/reports/remote-lan.md, which it grew from): off until the
//! person at the computer turns it on. A paired device runs our app and reaches the hub through TLS 1.3, each end with a
//! key of its own that the other knows by its SHA-256. A key that isn't on the list gets TLS's own refusal and not a word
//! more, unless a pairing code is open and the device is on the home network (near.rs). After the WebSocket upgrade the device sends one JSON text message, hello or
//! pair; from then on every binary message is one protocol frame, both ways, and the device is a client of the hub, which
//! holds it to `hub::remote_rule`: listening, tuning, and ending what is sent, never sending. Pairing is a code of 8 digits through SPAKE2,
//! bound to the TLS session it runs in. A connection that closes, stalls or falls behind is dropped, and the hub takes
//! back all it held.
use crate::far::book::{Book as FarBook, DEVICES, STAY};
use crate::far::record::Say;
use crate::hub::{frame, t, Clock, Decoder, Delivery, Frame, Hub, Level, Sink, Slot, STREAM_AUDIO};
use crate::pace::Pace;
use crate::sound::{Heard, Talker, BETTER, FORMAT, MARK, PACK, PAYLOAD};
use ring::digest::{digest, SHA256};
use ring::rand::{SecureRandom, SystemRandom};
use ring::{hkdf, hmac};
use rustls::client::danger::{HandshakeSignatureValid, ServerCertVerified, ServerCertVerifier};
use rustls::crypto::CryptoProvider;
use rustls::pki_types::{CertificateDer, PrivateKeyDer, PrivatePkcs8KeyDer, ServerName, UnixTime};
use rustls::server::danger::{ClientCertVerified, ClientCertVerifier};
use rustls::{CertificateError, ClientConfig, ClientConnection, DigitallySignedStruct, DistinguishedName, ServerConfig, ServerConnection, SignatureScheme, StreamOwned};
use serde::{Deserialize, Serialize};
use spake2::{Ed25519Group, Identity, Password, Spake2};
use std::cell::Cell;
use std::collections::{HashMap, HashSet, VecDeque};
use std::io::{self, ErrorKind, Read, Write};
use std::net::{IpAddr, Ipv4Addr, SocketAddr, TcpListener, TcpStream, UdpSocket};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Condvar, Mutex, MutexGuard};
use std::thread::JoinHandle;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use tungstenite::{Message, WebSocket};

/// The port when nothing names one.
pub const PORT: u16 = 7171;
/// No message from a device for this long: the line is dropped (its app PINGs every 5 s).
pub const IDLE: Duration = Duration::from_secs(15);
/// TLS, the WebSocket upgrade and the hello or pair message must all be done within this: one deadline.
const FIRST: Duration = Duration::from_secs(5);
/// The pairing's two messages after that.
const PAIR_TIME: Duration = Duration::from_secs(10);
/// How long a code is good, and how many devices may try it.
pub const CODE_LIFE: Duration = Duration::from_secs(300);
pub const CODE_TRIES: u8 = 3;
/// After a failed pairing, that address is answered "wait" for `Config::backoff`, doubled for each further failure up
/// to this; its count is forgotten this long after its last wait ends. A paired device's hello never waits.
const BACKOFF_MAX: Duration = Duration::from_secs(300);
/// A write the device doesn't take within this ends the line.
const WRITE_WAIT: Duration = Duration::from_secs(5);
const POLL: Duration = Duration::from_millis(20);
/// Connections served at once, and from one address that hasn't shown a paired key yet; past these a new one is closed
/// unanswered.
const MAX_CONNS: usize = 24;
const MAX_STRANGERS: usize = 8;
/// Seats that only an address a paired device has come from may take.
const KEPT: usize = 4;
/// Of the others, those that strangers away from the home network share, and the most that one address of theirs takes:
/// whatever they hold, a new device at home finds a seat, and it still takes three addresses to fill theirs.
const MAX_FAR: usize = 8;
const MAX_FAR_EACH: usize = 3;
/// The page says that the seats are taken for this long after a connection was last turned away.
const FULL_FOR: Duration = Duration::from_secs(30);
/// Paired devices connected at once, and on the list.
const MAX_LIVE: usize = 4;
const MAX_PAIRED: usize = 16;
/// The largest WebSocket message or frame taken: a protocol frame is at most 1032 bytes, the hello far less.
const MAX_MESSAGE: usize = 2048;
/// A device's frames a second, and how many may come at once: past them it waits, and the hub isn't asked.
const RATE: f64 = 50.0;
const BURST: f64 = 100.0;
/// What a read that goes on to the radio counts for: 10 a second, 20 at once. The hub's numbers on the radio's link are
/// one byte, so all devices together stay far under 256 in the time a slow answer takes.
const READ_COST: f64 = 5.0;
/// A read of the socket gives up this long after the pump last looked, whatever still comes in.
const LOOK: Duration = Duration::from_millis(100);
/// What waits for a slow device: the newest frames of what it can do without, and bytes of what it can't.
pub const STREAM_FRAMES: usize = 8;
pub const WORDS_MAX: usize = 256 * 1024;
/// The radio's sound that waits for a device, half a second, and the longest a frame waits for the others of its message.
pub const SOUND_FRAMES: usize = 25;
const SOUND_WAIT: Duration = Duration::from_millis(100);
/// Sound that is older than this when its turn comes is let go; the gap in its counter tells the player. A row or a meter
/// reading older than `ROW_OLD` goes only when no newer one of its kind waits.
const SOUND_OLD: Duration = Duration::from_secs(1);
const ROW_OLD: Duration = Duration::from_millis(250);
/// With sound on, the longest that what a device sends waits before it is read.
const QUICK: Duration = Duration::from_millis(5);
/// Frames written before the device is heard again.
const BATCH: usize = 32;
/// Bytes the system may hold for a device (what it holds is late when it comes).
const SEND_BUFFER: usize = 32 * 1024;
/// "Cut them off" also takes the devices that were connected in the last 10 minutes, and `seen_s` is written at most this
/// often, in s.
const CUT_BACK: u64 = 600;
const SEEN_EVERY: u64 = 60;
const KEY: &str = "remote-key.json";
const PAIRS: &str = "remote-devices.json";
const EXPORTER: &[u8] = b"EXPORTER-openpmr-remote-pair-1";

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

pub fn hex(b: &[u8]) -> String { b.iter().map(|x| format!("{x:02x}")).collect() }
pub(crate) fn unhex(s: &str) -> Option<Vec<u8>> {
    if s.len() % 2 != 0 || !s.is_ascii() {
        return None;
    }
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(s.get(i..i + 2)?, 16).ok()).collect()
}

/// Writes a file only its owner can read from its creation on (Unix; Windows: the folder's own access list), whole or
/// not at all.
pub fn write_private(p: &Path, b: &[u8]) -> io::Result<()> {
    if let Some(d) = p.parent() {
        std::fs::create_dir_all(d)?;
    }
    let tmp = p.with_extension("tmp");
    match std::fs::remove_file(&tmp) {
        Err(e) if e.kind() != ErrorKind::NotFound => return Err(e),
        _ => {}
    }
    let mut o = std::fs::OpenOptions::new();
    o.write(true).create_new(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        o.mode(0o600);
    }
    let mut f = o.open(&tmp)?;
    f.write_all(b)?;
    f.sync_all()?;
    drop(f);
    std::fs::rename(&tmp, p)
}

/// A peer the server answers: private, link-local or loopback IPv4, and 100.64.0.0/10, the range private networks
/// between one's own devices use; unique-local, link-local or loopback IPv6.
pub fn lan(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(v) => v.is_private() || v.is_link_local() || v.is_loopback() || (v.octets()[0] == 100 && v.octets()[1] & 0xc0 == 64),
        IpAddr::V6(v) => match v.to_ipv4_mapped() {
            Some(m) => lan(IpAddr::V4(m)),
            None => v.is_loopback() || v.segments()[0] & 0xfe00 == 0xfc00 || v.segments()[0] & 0xffc0 == 0xfe80,
        },
    }
}

pub fn sha256(b: &[u8]) -> [u8; 32] {
    let mut o = [0u8; 32];
    o.copy_from_slice(digest(&SHA256, b).as_ref());
    o
}

/// A name as the list shows it: printable, one line, at most 24 characters.
pub fn clean_name(s: &str) -> String {
    let odd = |c: char| c.is_control() || matches!(c, '\u{200b}'..='\u{200f}' | '\u{2028}'..='\u{202e}' | '\u{2060}'..='\u{206f}' | '\u{feff}');
    let n: String = s.chars().filter(|&c| !odd(c)).take(24).collect();
    let n = n.trim().to_string();
    if n.is_empty() { "A device".into() } else { n }
}

/// One end's key and its self-signed certificate, which names neither a person nor this program: the other end knows it by the certificate's SHA-256.
#[derive(Clone, Serialize, Deserialize)]
pub struct Own {
    cert: String,
    key: String,
}

impl Own {
    pub fn make() -> io::Result<Own> {
        let made = rcgen::generate_simple_self_signed(vec!["localhost".to_string()]).map_err(io::Error::other)?;
        Ok(Own { cert: hex(made.cert.der()), key: hex(&made.key_pair.serialize_der()) })
    }
    /// The key in `dir`, made there the first time. One that can't be read is an error, never made again: every paired
    /// device knows the old one.
    pub fn load(dir: Option<&Path>) -> io::Result<Own> {
        let Some(p) = dir.map(|d| d.join(KEY)) else { return Own::make() };
        match std::fs::read(&p) {
            Ok(b) => {
                #[cfg(unix)]
                {
                    use std::os::unix::fs::PermissionsExt;
                    std::fs::set_permissions(&p, std::fs::Permissions::from_mode(0o600))?;
                }
                serde_json::from_slice(&b).map_err(|_| io::Error::other(format!("{KEY} can't be read")))
            }
            Err(e) if e.kind() == ErrorKind::NotFound => {
                let own = Own::make()?;
                write_private(&p, &serde_json::to_vec(&own).map_err(io::Error::other)?)?;
                Ok(own)
            }
            Err(e) => Err(e),
        }
    }
    pub(crate) fn parts(&self) -> io::Result<(CertificateDer<'static>, PrivateKeyDer<'static>)> {
        let bad = || io::Error::other(format!("{KEY} can't be read"));
        let (c, k) = (unhex(&self.cert).ok_or_else(bad)?, unhex(&self.key).ok_or_else(bad)?);
        Ok((CertificateDer::from(c), PrivateKeyDer::Pkcs8(PrivatePkcs8KeyDer::from(k))))
    }
    pub fn pin(&self) -> String { hex(&sha256(&unhex(&self.cert).unwrap_or_default())) }
}

/// One paired device, as kept in the app's config folder.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct Paired {
    /// SHA-256 of the device's certificate, hex.
    pub key_hash: String,
    pub name: String,
    pub level: Level,
    /// Unix s: when it was paired, and when it was last connected (0 never).
    pub paired_s: u64,
    pub seen_s: u64,
    /// Cut off by the person at the computer: refused until they let it in again.
    #[serde(default)]
    pub cut: bool,
}

#[derive(Clone, Default, Serialize, Deserialize)]
struct Book {
    on: bool,
    devices: Vec<Paired>,
}

/// The switch and the pairing records. Written whole to a temporary file and renamed, for its owner only.
pub struct PairStore {
    path: Option<PathBuf>,
    book: Book,
}

impl PairStore {
    /// The records at `path`, or none when it's missing; Err when it can't be read or doesn't parse, so the next
    /// pairing can't overwrite it. None: kept in memory only (tests).
    pub fn load(path: Option<PathBuf>) -> io::Result<PairStore> {
        let book = match path.as_ref().map(std::fs::read) {
            None => Book::default(),
            Some(Err(e)) if e.kind() == ErrorKind::NotFound => Book::default(),
            Some(Err(e)) => return Err(e),
            Some(Ok(b)) => serde_json::from_slice(&b).map_err(|e| io::Error::other(format!("{PAIRS}: {e}")))?,
        };
        Ok(PairStore { path, book })
    }
    pub fn save(&self) -> io::Result<()> {
        let Some(p) = &self.path else { return Ok(()) };
        write_private(p, &serde_json::to_vec_pretty(&self.book).map_err(io::Error::other)?)
    }
    pub fn on(&self) -> bool { self.book.on }
    pub fn list(&self) -> Vec<Paired> { self.book.devices.clone() }
    /// `name`, or with a number after it when another device has it already.
    fn free_name(&self, key_hash: &str, name: &str) -> String {
        let taken = |n: &str| self.book.devices.iter().any(|p| p.key_hash != key_hash && p.name == n);
        let room = |tail: &str| name.chars().take(24 - tail.len()).collect::<String>().trim_end().to_string() + tail;
        (1..=MAX_PAIRED + 1).map(|i| if i == 1 { name.to_string() } else { room(&format!(" {i}")) }).find(|n| !taken(n)).unwrap_or_else(|| name.to_string())
    }
    pub fn find(&self, key_hash: &str) -> Option<&Paired> { self.book.devices.iter().find(|p| p.key_hash == key_hash) }
    /// Changes a record; false when it isn't there or can't be written.
    fn set(&mut self, key_hash: &str, f: impl FnOnce(&mut Paired)) -> io::Result<bool> {
        let Some(p) = self.book.devices.iter_mut().find(|p| p.key_hash == key_hash) else { return Ok(false) };
        f(p);
        self.save().map(|_| true)
    }
    /// Adds a record, replacing one with the same key.
    pub fn add(&mut self, p: Paired) -> io::Result<()> {
        let was = self.book.devices.clone();
        self.book.devices.retain(|x| x.key_hash != p.key_hash);
        if self.book.devices.len() >= MAX_PAIRED {
            self.book.devices = was;
            return Err(io::Error::other("the list is full"));
        }
        self.book.devices.push(p);
        self.save().map_err(|e| {
            self.book.devices = was;
            e
        })
    }
}

pub struct Config {
    /// The app's config folder: the key and the pairing records.
    pub dir: Option<PathBuf>,
    pub bind: SocketAddr,
    /// Unix seconds now (the tests move it).
    pub wall: Arc<dyn Fn() -> u64 + Send + Sync>,
    /// The clock of a code's life, the back-offs and `idle` (the tests move it).
    pub clock: Clock,
    /// The pairing records, one store for every start of the server (the app's `Remotes`); None: loaded from `dir`.
    pub store: Option<Arc<Mutex<PairStore>>>,
    /// The first back-off of an address after a failure (zero: none); see `BACKOFF_MAX`.
    pub backoff: Duration,
    pub idle: Duration,
}

impl Config {
    pub fn new(dir: Option<PathBuf>, bind: SocketAddr) -> Config {
        Config {
            dir,
            bind,
            wall: Arc::new(|| SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)),
            clock: Arc::new(Instant::now),
            store: None,
            backoff: Duration::from_secs(5),
            idle: IDLE,
        }
    }
}

/// ring, not aws-lc-rs: aws-lc-rs needs CMake and a C toolchain to build. rustls marks ring's provider deprecated
/// because it has no post-quantum key exchange (docs/reports/remote-lan.md says so).
#[allow(deprecated)]
pub(crate) fn provider() -> Arc<CryptoProvider> { Arc::new(rustls::crypto::ring::default_provider()) }

/// What a device says first, and in a pairing.
#[derive(Serialize, Deserialize, Debug, Clone, Default)]
pub struct Ask {
    pub op: String,
    #[serde(default)]
    pub name: String,
    /// SPAKE2's message, then the confirmation, hex.
    #[serde(default)]
    pub code: String,
    /// With the name: `NO_AWAY`, or nothing.
    #[serde(default, skip_serializing_if = "String::is_empty")]
    pub why: String,
    /// With the name: this device's own program has the line from away too, and kept what it needs. Each system is switched on
    /// by itself (`far::FAR`), and an older program knows nothing of it.
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub far: bool,
}
/// Beside a pairing that stands: the end that says it could not save what the line from away needs.
pub const NO_AWAY: &str = "no away";

/// The computer's answer, and its last word when it ends a session: `why` is "cut", "removed", "off" (the switch, by a
/// person), "closing" (the app closes, or its computer goes down: the device tries again by itself), "no radio", "tick" (it may
/// come from away from now on, which its next hello tells it),
/// "again" (the same device connected anew), "slow", "full", "wait" or "not saved".
#[derive(Serialize, Deserialize, Debug, Clone, Default, PartialEq, Eq)]
pub struct Answer {
    pub ok: bool,
    #[serde(default)]
    pub level: Option<Level>,
    #[serde(default)]
    pub why: String,
    #[serde(default)]
    pub code: String,
    /// The end of a pairing: this device's secret for the line from away. Never there while `far::FAR` is false.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub far: Option<crate::far::book::Handed>,
    /// In the answer to a hello: whether the person at home has set this device's tick "May connect from away". Without it the
    /// device looks for nobody from away. Never there while `far::FAR` is false.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub away: Option<bool>,
}

/// A pairing code on show: at most `CODE_TRIES` devices get to try it, and the first right one uses it up.
struct Code {
    digits: String,
    until: Instant,
    left: u8,
    no: u64,
    /// A device that isn't near asked to pair and was refused: the page says so.
    far: bool,
}

/// 8 digits, each of the 100,000,000 as likely as the next.
fn new_digits() -> io::Result<String> {
    loop {
        let mut b = [0u8; 4];
        SystemRandom::new().fill(&mut b).map_err(|_| io::Error::other("no random numbers"))?;
        let n = u32::from_le_bytes(b);
        if n < 4_200_000_000 {
            return Ok(format!("{:08}", n % 100_000_000));
        }
    }
}

/// SPAKE2's two names: each end's key and the TLS session itself, so an answer passed on from another session is wrong.
fn names(device: &[u8; 32], home: &[u8; 32], session: &[u8; 32]) -> (Identity, Identity) {
    let id = |who: &[u8], key: &[u8; 32]| Identity::new(&[who, key, session].concat());
    (id(b"openpmr device ", device), id(b"openpmr home ", home))
}

/// The two keys each end shows it holds with (RFC 9382's confirmation, by ring's HKDF and HMAC).
fn confirmers(shared: &[u8], session: &[u8; 32]) -> Option<(hmac::Key, hmac::Key)> {
    let prk = hkdf::Salt::new(hkdf::HKDF_SHA256, session).extract(shared);
    let key = |who: &[u8]| prk.expand(&[b"openpmr remote confirms ", who], hmac::HMAC_SHA256).ok().map(hmac::Key::from);
    Some((key(b"device")?, key(b"home")?))
}

struct Live {
    key_hash: String,
    hub: Arc<Hub>,
    id: u32,
    /// Set once: the session ends, with this as its last word.
    end: Arc<Mutex<Option<&'static str>>>,
    /// Its line comes from away.
    away: bool,
}

impl Live {
    /// Out of the hub at once, whatever the line does: all it held goes back before this returns.
    fn stop(&self, why: &'static str) {
        lock(&self.end).get_or_insert(why);
        self.hub.detach(self.id);
    }
}

struct Shared {
    slot: Slot,
    /// Also the lock under which a device is found and made live, and a cut or a removal ends its session.
    store: Arc<Mutex<PairStore>>,
    code: Mutex<Option<Code>>,
    /// What became of the last code: "", "used", "wrong" (three tries), "old", or "far": old, and a device that isn't
    /// near had asked.
    fate: Mutex<&'static str>,
    codes: Mutex<u64>,
    /// Connections now, those of each address that hasn't shown a paired key, and of these the ones that aren't near.
    conns: Mutex<(usize, HashMap<IpAddr, usize>, HashMap<IpAddr, usize>)>,
    /// Whose connections held the seats when one was last turned away for it, "far" (those not near) or "all", and when.
    full: Mutex<Option<(&'static str, Instant)>>,
    /// Addresses a paired device has come from since the server started: `KEPT` seats are theirs.
    homes: Mutex<HashSet<IpAddr>>,
    /// Per address: failed pairings since its last success, and when its back-off ends.
    failed: Mutex<HashMap<IpAddr, (u32, Instant)>>,
    pin: [u8; 32],
    cfg: Config,
    live: Mutex<Vec<Live>>,
    stop: AtomicBool,
    /// The last word when the server stops: "closing", or "off" once a person turned the switch off.
    word: Mutex<&'static str>,
    /// The device that last ended what the radio was sending, by name, and when (`Config::wall`).
    stopped: Mutex<Option<(String, u64)>>,
    /// Whether there is such a thing as the line from away here (`far::FAR`).
    road: bool,
    /// The line from away; none while `far::FAR` is false. Taken out when the server stops.
    far: Mutex<Option<crate::far::home::Home>>,
}

/// The running server. Dropping it stops it and drops every device.
pub struct Server {
    sh: Arc<Shared>,
    doors: Doors,
    addr: SocketAddr,
    th: Option<JoinHandle<()>>,
}

type Tls = StreamOwned<ServerConnection, Timed>;

/// The TCP stream under a connection's TLS. Until `done`, each read and write waits at most what is left of one
/// deadline for the whole handshake (TLS, the WebSocket upgrade and the hello), and fails after it.
struct Timed {
    tcp: TcpStream,
    until: Cell<Option<Instant>>,
    /// Until when a read may go on for the pump (`LOOK`): a message in endless pieces never comes back by itself.
    look: Cell<Option<Instant>>,
    /// A read takes what is there and doesn't wait: the sound's 20 ms don't hang on how a system keeps a read's timeout.
    quick: Cell<bool>,
}

impl Timed {
    fn left(&self) -> io::Result<Option<Duration>> {
        let Some(u) = self.until.get() else { return Ok(None) };
        let l = u.saturating_duration_since(Instant::now());
        if l.is_zero() {
            return Err(io::Error::new(ErrorKind::TimedOut, "handshake deadline"));
        }
        Ok(Some(l))
    }
    /// The handshake is over: reads and writes take their own timeouts again.
    fn done(&self) {
        self.until.set(None);
        let _ = self.tcp.set_write_timeout(Some(WRITE_WAIT));
        let _ = self.tcp.set_read_timeout(Some(POLL));
    }
}

impl Read for Timed {
    fn read(&mut self, b: &mut [u8]) -> io::Result<usize> {
        if let Some(l) = self.left()? {
            self.tcp.set_read_timeout(Some(l))?;
        }
        if self.look.get().map_or(false, |l| Instant::now() >= l) {
            return Err(ErrorKind::WouldBlock.into());
        }
        if !self.quick.get() {
            return self.tcp.read(b);
        }
        self.tcp.set_nonblocking(true)?;
        let r = self.tcp.read(b);
        self.tcp.set_nonblocking(false)?;
        r
    }
}

impl Write for Timed {
    fn write(&mut self, b: &[u8]) -> io::Result<usize> {
        if let Some(l) = self.left()? {
            self.tcp.set_write_timeout(Some(l.min(WRITE_WAIT)))?;
        }
        self.tcp.write(b)
    }
    fn flush(&mut self) -> io::Result<()> { self.tcp.flush() }
}

impl Shared {
    /// Whether `ip` is still waiting out its back-off.
    fn backed_off(&self, ip: IpAddr) -> bool { lock(&self.failed).get(&ip).map_or(false, |f| (self.cfg.clock)() < f.1) }
    /// A failed pairing from `ip`: it waits `backoff`, doubled for each failure since its last success, at most
    /// `BACKOFF_MAX`.
    fn fail(&self, ip: IpAddr) {
        if self.cfg.backoff.is_zero() {
            return;
        }
        let now = (self.cfg.clock)();
        let mut g = lock(&self.failed);
        g.retain(|_, f| now < f.1 + BACKOFF_MAX);
        let n = g.get(&ip).map_or(0, |f| f.0) + 1;
        let wait = self.cfg.backoff.saturating_mul(1u32 << (n - 1).min(16)).min(BACKOFF_MAX);
        g.insert(ip, (n, now + wait));
    }
    fn passed(&self, ip: IpAddr) { lock(&self.failed).remove(&ip); }
    /// A connection found every seat it may take in use.
    fn turned_away(&self, by: &'static str) {
        if by == "all" || self.full() != "all" {
            *lock(&self.full) = Some((by, (self.cfg.clock)()));
        }
    }
    fn full(&self) -> &'static str { lock(&self.full).filter(|f| (self.cfg.clock)() < f.1 + FULL_FOR).map_or("", |f| f.0) }

    /// The pairing stands, and the device can't come from away: the page says so.
    fn no_away(&self) -> &'static str {
        *lock(&self.fate) = "half";
        NO_AWAY
    }
    fn new_code(&self) -> io::Result<()> {
        let digits = new_digits()?;
        let no = {
            let mut g = lock(&self.codes);
            *g += 1;
            *g
        };
        *lock(&self.fate) = "";
        *lock(&self.code) = Some(Code { digits, until: (self.cfg.clock)() + CODE_LIFE, left: CODE_TRIES, no, far: false });
        Ok(())
    }
    /// The code on show, its time checked.
    fn code(&self) -> MutexGuard<'_, Option<Code>> {
        let mut g = lock(&self.code);
        if let Some(c) = g.as_ref().filter(|c| (self.cfg.clock)() >= c.until) {
            *lock(&self.fate) = if c.far { "far" } else { "old" };
            *g = None;
        }
        g
    }
    /// One try at the code, counted before anything is said, so a line that breaks part-way has used it.
    fn try_code(&self) -> Option<(String, u64)> {
        let mut g = self.code();
        let c = g.as_mut().filter(|c| c.left > 0)?;
        c.left -= 1;
        Some((c.digits.clone(), c.no))
    }
    /// The end of a try: right, it uses the code up; wrong, the last try kills it. False: another device was first.
    fn tried(&self, no: u64, right: bool) -> bool {
        let mut g = self.code();
        let Some(c) = g.as_ref().filter(|c| c.no == no) else { return false };
        if right || c.left == 0 {
            *lock(&self.fate) = if right { "used" } else { "wrong" };
            *g = None;
        }
        true
    }
    /// Whether TLS lets this key in at all: a paired one, or any that is near while a code waits for a device.
    fn admits(&self, key_hash: &str, near: bool) -> bool { lock(&self.store).find(key_hash).is_some() || self.waits_for(near) }
    /// Whether a code waits for a device, and this one is near. One that isn't uses up no try.
    fn waits_for(&self, near: bool) -> bool {
        let mut g = self.code();
        let Some(c) = g.as_mut().filter(|c| c.left > 0) else { return false };
        c.far |= !near;
        near
    }
    /// Device `id` ended what the radio was sending: the page says who.
    fn stopped_by(&self, id: u32) {
        let who = lock(&self.live).iter().find(|l| l.id == id).map(|l| l.key_hash.clone());
        let name = who.and_then(|k| lock(&self.store).find(&k).map(|p| p.name.clone()));
        *lock(&self.stopped) = Some((name.unwrap_or_else(|| clean_name("")), (self.cfg.wall)()));
    }
    fn unlive(&self, id: u32, hub: &Arc<Hub>) { lock(&self.live).retain(|l| !(l.id == id && Arc::ptr_eq(&l.hub, hub))); }
}

/// The server's side of the pins: a device must show a certificate, prove it holds its key, and be on the list, unless a
/// pairing code is open and it is near.
struct Door {
    sh: Arc<Shared>,
    near: bool,
    p: Arc<CryptoProvider>,
}

impl std::fmt::Debug for Door {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { f.write_str("Door") }
}

impl ClientCertVerifier for Door {
    fn root_hint_subjects(&self) -> &[DistinguishedName] { &[] }
    fn verify_client_cert(&self, end: &CertificateDer<'_>, _: &[CertificateDer<'_>], _: UnixTime) -> Result<ClientCertVerified, rustls::Error> {
        if self.sh.admits(&hex(&sha256(end.as_ref())), self.near) {
            Ok(ClientCertVerified::assertion())
        } else {
            Err(rustls::Error::InvalidCertificate(CertificateError::ApplicationVerificationFailure))
        }
    }
    fn verify_tls12_signature(&self, m: &[u8], c: &CertificateDer<'_>, d: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls12_signature(m, c, d, &self.p.signature_verification_algorithms)
    }
    fn verify_tls13_signature(&self, m: &[u8], c: &CertificateDer<'_>, d: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls13_signature(m, c, d, &self.p.signature_verification_algorithms)
    }
    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> { self.p.signature_verification_algorithms.supported_schemes() }
}

/// TLS for a device on the home network, and for one anywhere else, which no code lets in.
#[derive(Clone)]
struct Doors {
    near: Arc<ServerConfig>,
    far: Arc<ServerConfig>,
}

impl Server {
    pub fn start(slot: Slot, cfg: Config) -> io::Result<Server> {
        let own = Own::load(cfg.dir.as_deref())?;
        let (cert, key) = own.parts()?;
        let store = match cfg.store.clone() {
            Some(s) => s,
            None => Arc::new(Mutex::new(PairStore::load(cfg.dir.as_ref().map(|d| d.join(PAIRS)))?)),
        };
        let listener = TcpListener::bind(cfg.bind)?;
        listener.set_nonblocking(true)?;
        let addr = listener.local_addr()?;
        let sh = Arc::new(Shared {
            slot,
            store,
            code: Mutex::new(None),
            fate: Mutex::new(""),
            codes: Mutex::new(0),
            conns: Mutex::new((0, HashMap::new(), HashMap::new())),
            full: Mutex::new(None),
            homes: Mutex::new(HashSet::new()),
            failed: Mutex::new(HashMap::new()),
            pin: sha256(cert.as_ref()),
            cfg,
            live: Mutex::new(Vec::new()),
            stop: AtomicBool::new(false),
            word: Mutex::new("closing"),
            stopped: Mutex::new(None),
            road: crate::far::allowed().is_some(),
            far: Mutex::new(None),
        });
        let door = |near: bool| {
            let p = provider();
            let mut tls = ServerConfig::builder_with_provider(p.clone())
                .with_protocol_versions(&[&rustls::version::TLS13])
                .map_err(io::Error::other)?
                .with_client_cert_verifier(Arc::new(Door { sh: sh.clone(), near, p }))
                .with_single_cert(vec![cert.clone()], key.clone_key())
                .map_err(io::Error::other)?;
            // Every session is a whole handshake: nothing to resume, so nothing to replay, and a removed device has no ticket.
            tls.send_tls13_tickets = 0;
            tls.session_storage = Arc::new(rustls::server::NoServerSessionStorage {});
            io::Result::Ok(Arc::new(tls))
        };
        let doors = Doors { near: door(true)?, far: door(false)? };
        let (s2, doors2) = (sh.clone(), doors.clone());
        let th = std::thread::Builder::new().name("remote-accept".into()).spawn(move || {
            while !s2.stop.load(Ordering::Relaxed) {
                if let Some(h) = lock(&s2.slot).as_ref().filter(|h| !h.is_far()) {
                    h.share(true);
                }
                match listener.accept() {
                    Ok((tcp, peer)) => {
                        let ip = peer.ip();
                        {
                            // Off the private ranges, or past the caps: closed unanswered.
                            let home = lock(&s2.homes).contains(&ip);
                            let most = if home { MAX_CONNS } else { MAX_CONNS - KEPT };
                            let mut c = lock(&s2.conns);
                            if !lan(ip) || c.1.get(&ip).copied().unwrap_or(0) >= MAX_STRANGERS {
                                continue;
                            }
                            if c.0 >= most {
                                s2.turned_away("all");
                                continue;
                            }
                            // An address that holds a seat as one that isn't near is known for that, and needs no new look.
                            if !home && c.2.contains_key(&ip) && !far_seat(&s2, &c.2, ip) {
                                continue;
                            }
                            c.0 += 1;
                            *c.1.entry(ip).or_insert(0) += 1;
                        }
                        let seat = Seat { sh: s2.clone(), ip, stranger: Cell::new(true), far: Cell::new(false), away: None };
                        let d2 = doors.clone();
                        // A thread that can't start drops the seat with the closure.
                        let _ = std::thread::Builder::new().name("remote-conn".into()).spawn(move || serve(&seat, d2, tcp));
                    }
                    Err(_) => std::thread::sleep(POLL),
                }
            }
        })?;
        let s = Server { sh, addr, th: Some(th), doors: doors2 };
        if let (Some(ok), Some(d)) = (crate::far::allowed(), s.sh.cfg.dir.as_deref()) {
            // only devices on the list and not cut off, also when a press could not write one of the two files
            let listed = |k: &str| lock(&s.sh.store).find(k).map_or(false, |p| !p.cut);
            let tidy = FarBook::load(d, DEVICES).and_then(|mut b| b.only(listed));
            *lock(&s.sh.far) = tidy.and_then(|_| crate::far::home::Home::start(ok, d, own, Arc::new(s.from_away()))).ok();
        }
        Ok(s)
    }
    /// A line from away, whose other end has shown the certificate with this SHA-256: a guest like any other from here on.
    pub fn from_away(&self) -> impl Fn(TcpStream, [u8; 32]) + Send + Sync + 'static {
        let (sh, doors) = (self.sh.clone(), self.doors.clone());
        move |tcp, key| {
            let ip = IpAddr::from([127, 0, 0, 1]);
            {
                let mut c = lock(&sh.conns);
                if sh.stop.load(Ordering::Relaxed) || c.0 >= MAX_CONNS {
                    return;
                }
                c.0 += 1;
                *c.1.entry(ip).or_insert(0) += 1;
            }
            let (seat, doors) = (Seat { sh: sh.clone(), ip, stranger: Cell::new(true), far: Cell::new(false), away: Some(key) }, doors.clone());
            let _ = std::thread::Builder::new().name("remote-away".into()).spawn(move || serve(&seat, doors, tcp));
        }
    }
    pub fn addr(&self) -> SocketAddr { self.addr }
    /// The SHA-256 of the certificate, hex: what a device pins.
    #[cfg(test)]
    pub fn pin(&self) -> String { hex(&self.sh.pin) }
    /// A new code for one device, in place of any before it.
    pub fn new_code(&self) -> io::Result<()> { self.sh.new_code() }
    /// A device that isn't near asked to pair by the code on show.
    pub fn far(&self) -> bool { self.sh.code().as_ref().map_or(false, |c| c.far) }
    pub fn drop_code(&self) { *lock(&self.sh.code) = None; }
    /// The code on show with the seconds it has left, and what became of the last one.
    pub fn code(&self) -> (Option<(String, u64)>, &'static str) {
        let c = self.sh.code().as_ref().map(|c| (c.digits.clone(), c.until.saturating_duration_since((self.sh.cfg.clock)()).as_secs()));
        (c, *lock(&self.sh.fate))
    }
    /// Ends the sessions of these keys now, each with `why` as its last word. Called with the store held, so no hello
    /// falls between the records and the sessions.
    fn end(&self, keys: &dyn Fn(&str) -> bool, why: &'static str) {
        for l in lock(&self.sh.live).iter().filter(|l| keys(&l.key_hash)) {
            l.stop(why);
        }
    }
    /// The keys of the devices connected now, and the one that has the radio's control.
    pub fn here(&self) -> (Vec<String>, Option<String>) {
        let g = lock(&self.sh.live);
        let live: Vec<&Live> = g.iter().filter(|l| lock(&l.end).is_none() && l.hub.has_client(l.id)).collect();
        let holds = live.iter().find(|l| l.hub.holder() == Some(crate::hub::Holder::Remote(l.id))).map(|l| l.key_hash.clone());
        (live.iter().map(|l| l.key_hash.clone()).collect(), holds)
    }
    /// The keys of the devices whose line now comes from away.
    pub fn from_away_now(&self) -> Vec<String> { lock(&self.sh.live).iter().filter(|l| l.away && lock(&l.end).is_none()).map(|l| l.key_hash.clone()).collect() }
    /// The switch was turned off by a person: the last word is "off", and no device tries again by itself.
    fn turned_off(&self) { *lock(&self.sh.word) = "off"; }
    /// Who last ended what the radio was sending, and when (Unix s), until the person at the computer has seen it.
    pub fn stopped(&self) -> (String, u64) { lock(&self.sh.stopped).clone().unwrap_or_default() }
    pub fn stop_seen(&self) { *lock(&self.sh.stopped) = None; }
    /// `Hub::holds_off` of the radio that is shared.
    fn holds_off(&self) -> String { lock(&self.sh.slot).as_ref().map(|h| h.holds_off()).unwrap_or_default() }
    /// "far" or "all": whose connections took the seats that a new one could have had, a moment ago; "" when none was turned away.
    pub fn full(&self) -> &'static str { self.sh.full() }
    /// Connections now, strangers' too.
    #[cfg(test)]
    pub fn conns(&self) -> usize { lock(&self.sh.conns).0 }
}

impl Drop for Server {
    fn drop(&mut self) {
        self.sh.stop.store(true, Ordering::Relaxed);
        let word = *lock(&self.sh.word);
        self.end(&|_| true, word);
        let far = lock(&self.sh.far).take();
        if let Some(mut h) = far {
            h.stop((word == "off").then_some(Say::Off));
        }
        if let Some(th) = self.th.take() {
            let _ = th.join();
        }
        if let Some(h) = lock(&self.sh.slot).as_ref() {
            h.share(false);
        }
    }
}

/// Whether one of the seats for strangers that aren't near is left for `ip`; `taken` is what each address has of them.
fn far_seat(sh: &Shared, taken: &HashMap<IpAddr, usize>, ip: IpAddr) -> bool {
    let full = taken.values().sum::<usize>() >= MAX_FAR;
    if full {
        sh.turned_away("far");
    }
    !full && taken.get(&ip).copied().unwrap_or(0) < MAX_FAR_EACH
}

/// One less for `ip`, and no entry for none.
fn less(m: &mut HashMap<IpAddr, usize>, ip: IpAddr) {
    let n = m.get(&ip).copied().unwrap_or(1) - 1;
    if n == 0 {
        m.remove(&ip);
    } else {
        m.insert(ip, n);
    }
}

/// A connection's place in the counts, given up when its thread ends, however it ends.
struct Seat {
    sh: Arc<Shared>,
    ip: IpAddr,
    stranger: Cell<bool>,
    /// On the line from away (far/): the key the device has already shown outside. Nothing is paired there.
    away: Option<[u8; 32]>,
    /// It has one of the seats for strangers that aren't near.
    far: Cell<bool>,
}

impl Seat {
    fn known(&self) {
        if self.stranger.replace(false) {
            let mut c = lock(&self.sh.conns);
            less(&mut c.1, self.ip);
            if self.far.replace(false) {
                less(&mut c.2, self.ip);
            }
        }
    }
    /// A stranger from away takes one of the seats for those, unless a paired device has come from its address.
    /// False: none is left, and it is closed unanswered.
    fn take_far(&self) -> bool {
        if lock(&self.sh.homes).contains(&self.ip) {
            return true;
        }
        let mut c = lock(&self.sh.conns);
        let ok = far_seat(&self.sh, &c.2, self.ip);
        if ok {
            *c.2.entry(self.ip).or_insert(0) += 1;
            self.far.set(true);
        }
        ok
    }
}

impl Drop for Seat {
    fn drop(&mut self) {
        self.known();
        lock(&self.sh.conns).0 -= 1;
    }
}

/// What a paired device is told of the radio's frames, by type: the rest (its place, its keys, its menus, what others
/// send) stays at home.
fn tells(ty: u8, p: &[u8]) -> bool {
    match ty {
        t::HELLO_ACK | t::PONG | t::ERROR | t::ACCESS | t::STATE | t::METERS | t::SUBSCRIBED | t::PTT_STATE | t::TX_STATE
        | t::SPECTRUM | t::TEXT | t::DECODE | t::FT8_LIST | t::JS8_LIST | t::JS8_MSG | t::MEM | t::CHAN_INFO | t::CHAN | t::CHAN_END => true,
        t::SETTING => p.len() >= 2 && crate::hub::REMOTE_ROWS.iter().any(|r| r.0 == u16::from_le_bytes([p[0], p[1]])),
        _ => false,
    }
}

/// A frame of the radio's as a paired device hears it, or None: the connector's page hears no more than one (its page.rs).
pub fn told(ty: u8, p: &[u8]) -> Option<Vec<u8>> {
    if ty == t::CHAN { Some(channel_told(p)) } else { tells(ty, p).then(|| p.to_vec()) }
}

/// A channel as a paired device hears it: without the owner's DMR ID (tag 0x10) and the raw record that holds it too
/// (0x7F). Tags are u8 tag, u8 length, value, after the channel's number; one cut short ends the list.
fn channel_told(p: &[u8]) -> Vec<u8> {
    let (mut told, mut at) = (p[..p.len().min(2)].to_vec(), 2);
    while let Some(tag) = p.get(at + 1).and_then(|n| p.get(at..at + 2 + *n as usize)) {
        if !matches!(tag[0], 0x10 | 0x7F) {
            told.extend_from_slice(tag);
        }
        at += tag.len();
    }
    told
}

/// What the hub has for a device, until its line takes it. The hub only puts it here, so a slow line holds nobody: of
/// the streams the oldest frame goes first, and past `WORDS_MAX` of the rest the hub drops the device.
#[derive(Default)]
pub struct Outbox(Mutex<Out>, Condvar);

#[derive(Default)]
struct Out {
    words: VecDeque<Vec<u8>>,
    held: usize,
    streams: VecDeque<(Instant, Vec<u8>)>,
    sound: VecDeque<Heard>,
    /// The streams this device asked for, a bit each: the others' are not its business.
    wants: u8,
    lost: bool,
    slow: bool,
}

impl Outbox {
    pub fn put(&self, d: Delivery) -> bool { self.put_at(d, Instant::now()) }
    fn put_at(&self, d: Delivery, now: Instant) -> bool {
        let mut g = lock(&self.0);
        let b = match d {
            Delivery::Lost(_) => {
                g.lost = true;
                return true;
            }
            Delivery::Bytes(b) if b.get(4) == Some(&t::CHAN) && b.len() >= crate::hub::HEADER + 2 => {
                frame(t::CHAN, b[5], &channel_told(&b[crate::hub::HEADER..b.len() - 2]))
            }
            Delivery::Bytes(b) => b,
        };
        if b.len() < crate::hub::HEADER + 2 {
            return true;
        }
        let p = &b[crate::hub::HEADER..b.len() - 2];
        if b[4] == t::AUDIO {
            if g.wants & (1 << STREAM_AUDIO) != 0 && p.len() == PAYLOAD && p[2] == FORMAT {
                if g.sound.len() >= SOUND_FRAMES {
                    g.sound.pop_front();
                }
                g.sound.push_back(Heard { at: now, counter: u16::from_le_bytes([p[0], p[1]]), pcm: p[3..].to_vec() });
                self.1.notify_all();
            }
            return true;
        }
        if !tells(b[4], p) {
            return true;
        }
        if b[4] == t::SUBSCRIBED && p.starts_with(&[STREAM_AUDIO, 0]) {
            g.sound.clear(); // it says that the sound ends: none comes after it
        }
        let stream = match b[4] {
            t::METERS | t::TX_STATE => 2,
            t::SPECTRUM => 3,
            t::TEXT => 4,
            _ => 0,
        };
        if stream != 0 && g.wants & (1 << stream) == 0 {
            return true;
        }
        if stream == 2 || stream == 3 {
            if g.streams.len() >= STREAM_FRAMES {
                let i = g.streams.iter().position(|x| x.1[4] == t::SPECTRUM).unwrap_or(0); // a meter or TX_STATE never gives way to a row
                g.streams.remove(i);
            }
            g.streams.push_back((now, b));
        } else if g.held + b.len() > WORDS_MAX {
            g.slow = true;
            return false;
        } else {
            g.held += b.len();
            g.words.push_back(b);
        }
        self.1.notify_all();
        true
    }
    fn wants(&self, stream: u8, on: bool) {
        let mut g = lock(&self.0);
        g.wants = if on { g.wants | 1 << stream } else { g.wants & !(1 << stream) };
        if stream == STREAM_AUDIO {
            g.sound.clear();
        }
    }
    fn word(&self) -> Option<Vec<u8>> {
        let mut g = lock(&self.0);
        let b = g.words.pop_front()?;
        g.held -= b.len();
        Some(b)
    }
    /// The next row or meter reading; a row only when the line has room for one (`rows`).
    fn stream(&self, now: Instant, rows: bool) -> Option<Vec<u8>> {
        let l = &mut lock(&self.0).streams;
        let mut i = 0;
        while i < l.len() {
            let (at, ty) = (l[i].0, l[i].1[4]);
            if now.saturating_duration_since(at) > ROW_OLD && l.iter().skip(i + 1).any(|x| x.1[4] == ty) {
                l.remove(i);
            } else {
                i += 1;
            }
        }
        let i = l.iter().position(|x| rows || x.1[4] != t::SPECTRUM)?;
        l.remove(i).map(|x| x.1)
    }
    fn row_waits(&self) -> bool { lock(&self.0).streams.iter().any(|x| x.1[4] == t::SPECTRUM) }
    #[cfg(test)]
    fn take(&self) -> Option<Vec<u8>> { self.word().or_else(|| self.stream(Instant::now(), true)) }
    #[cfg(test)]
    fn sound(&self, n: usize) -> Option<Vec<Heard>> { self.sound_at(n, Instant::now()) }
    /// `n` frames of sound in a row, or fewer where the row breaks or the rest is late.
    fn sound_at(&self, n: usize, now: Instant) -> Option<Vec<Heard>> {
        let mut g = lock(&self.0);
        while g.sound.front().map_or(false, |h| now.saturating_duration_since(h.at) > SOUND_OLD) {
            g.sound.pop_front();
        }
        let first = g.sound.front()?;
        let k = g.sound.iter().take(n).enumerate().take_while(|(i, h)| h.counter == first.counter.wrapping_add(*i as u16)).count();
        if k < n && k == g.sound.len() && now.saturating_duration_since(first.at) < SOUND_WAIT {
            return None;
        }
        Some(g.sound.drain(..k).collect())
    }
    /// Waits for something to send, `QUICK` at the most. A line that is behind (`held`) takes words alone.
    fn wait(&self, held: bool) {
        let g = lock(&self.0);
        if g.words.is_empty() && (held || (g.streams.is_empty() && g.sound.len() < PACK)) {
            drop(self.1.wait_timeout(g, QUICK));
        }
    }
    /// Why the hub is done with this device, once it is.
    fn over(&self) -> &'static str {
        let g = lock(&self.0);
        if g.slow { "slow" } else { "no radio" }
    }
}

/// What goes to the device next: words first, then the sound, then the meters and the rows. A line that is behind (`held`)
/// takes words alone.
fn next_out(out: &Outbox, talker: &mut Talker, pace: &Pace, listens: bool, held: bool, now: Instant) -> Option<Vec<u8>> {
    if let Some(b) = out.word() {
        return Some(b);
    }
    if held {
        return None;
    }
    let sound = if listens { out.sound_at(PACK, now).and_then(|l| talker.pack(&l)) } else { None };
    sound.or_else(|| out.stream(now, pace.may()))
}

pub fn queue_sink(o: Arc<Outbox>) -> Sink { Box::new(move |d| o.put(d)) }

fn say(ws: &mut WebSocket<Tls>, a: &Answer) -> bool {
    ws.send(Message::Text(serde_json::to_string(a).unwrap_or_default())).is_ok()
}

/// The last word, then the close.
fn part(ws: &mut WebSocket<Tls>, why: &str) {
    if !why.is_empty() {
        say(ws, &Answer { why: why.into(), ..Answer::default() });
    }
    let _ = ws.close(None);
    let _ = ws.flush();
}

/// Reads one message. Ok(None): nothing yet.
fn read(ws: &mut WebSocket<Tls>) -> Result<Option<Message>, ()> {
    match ws.read() {
        Ok(m) => Ok(Some(m)),
        Err(tungstenite::Error::Io(e)) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => Ok(None),
        Err(_) => Err(()),
    }
}

fn ask(ws: &mut WebSocket<Tls>) -> Option<Ask> {
    match read(ws) {
        Ok(Some(Message::Text(t))) => serde_json::from_str(&t).ok(),
        _ => None,
    }
}

/// Whether the message is exactly one whole protocol frame.
fn one_frame(b: &[u8]) -> Option<Frame> { whole(Decoder::default(), b) }
fn whole(mut d: Decoder, b: &[u8]) -> Option<Frame> {
    let mut f = d.feed(b, Instant::now());
    let len = f.first().map(|x| x.payload.len() + crate::hub::HEADER + 2);
    if f.len() == 1 && len == Some(b.len()) {
        f.pop()
    } else {
        None
    }
}

/// The pairing, after a device's "pair" message: SPAKE2's answer, the device's confirmation, and only then the
/// computer's own, which tells the device that this is the computer showing the code. None: not paired, and nothing said
/// about why, which a guesser could use; the device sees the line close. A paired device that isn't near gets this far.
fn pair(seat: &Seat, near: bool, ws: &mut WebSocket<Tls>, key: &[u8; 32], first: &Ask) -> Option<Answer> {
    let sh = &seat.sh;
    if !near {
        sh.waits_for(near);
        return None;
    }
    if sh.backed_off(seat.ip) {
        part(ws, "wait");
        return None;
    }
    let session: [u8; 32] = ws.get_ref().conn.export_keying_material([0u8; 32], EXPORTER, None).ok()?;
    let theirs = unhex(&first.code)?;
    let (digits, no) = sh.try_code()?;
    let right = (|| {
        let (device, home) = names(key, &sh.pin, &session);
        let (state, mine) = Spake2::<Ed25519Group>::start_b(&Password::new(digits.as_bytes()), &device, &home);
        let shared = state.finish(&theirs).ok()?;
        let (from_device, from_home) = confirmers(&shared, &session)?;
        if !say(ws, &Answer { ok: true, code: hex(&mine), ..Answer::default() }) {
            return None;
        }
        let c = ask(ws).filter(|a| a.op == "confirm")?;
        hmac::verify(&from_device, b"device", &unhex(&c.code)?).ok()?;
        Some(hex(hmac::sign(&from_home, b"home").as_ref()))
    })();
    let first_one = sh.tried(no, right.is_some());
    let Some(code) = right.filter(|_| first_one) else {
        sh.fail(seat.ip);
        return None;
    };
    sh.passed(seat.ip);
    let mut st = lock(&sh.store);
    // A server stopped meanwhile writes nothing: the store may belong to its next start by now.
    if sh.stop.load(Ordering::Relaxed) {
        return None;
    }
    // A device paired again keeps what the person at the computer let it do; a new one listens until they say more.
    let (level, name) = st.find(&hex(key)).map_or((Level::Listen, clean_name("")), |p| (p.level, p.name.clone()));
    let name = st.free_name(&hex(key), &name);
    let rec = Paired { key_hash: hex(key), name, level, paired_s: (sh.cfg.wall)(), seen_s: 0, cut: false };
    if st.add(rec).is_err() {
        drop(st);
        part(ws, "not saved");
        return None;
    }
    // Both devices are on this network and the code was right: here, and only here, the secret for the line from away.
    let far = lock(&sh.far).as_ref().and_then(|h| h.paired(&hex(key)).ok());
    let why = if sh.road && far.is_none() { sh.no_away() } else { "" };
    Some(Answer { ok: true, level: Some(level), code, far, why: why.into(), away: None })
}

/// The device is here now: written at most every `SEEN_EVERY`.
fn seen(sh: &Shared, st: &mut PairStore, key_hash: &str) {
    let now = (sh.cfg.wall)();
    if st.find(key_hash).map_or(false, |p| now.saturating_sub(p.seen_s) >= SEEN_EVERY) {
        let _ = st.set(key_hash, |p| p.seen_s = now);
    }
}

type Session = (Arc<Hub>, u32, Arc<Outbox>, Arc<Mutex<Option<&'static str>>>, Level);

/// A paired device made live, found and put in the hub under the store's lock, which a cut and a removal take too.
fn enter(sh: &Shared, key_hash: &str, away: bool) -> Result<Session, &'static str> {
    let mut st = lock(&sh.store);
    let level = match st.find(key_hash) {
        None => return Err(""),
        Some(p) if p.cut => return Err("cut"),
        Some(p) => p.level,
    };
    if sh.stop.load(Ordering::Relaxed) {
        return Err(*lock(&sh.word));
    }
    let hub = lock(&sh.slot).clone().filter(|h| h.session_open() && !h.is_far()).ok_or("no radio")?;
    let mut live = lock(&sh.live);
    // One session a device: a new one ends the old, which may be a line that broke without a word.
    live.retain(|l| {
        if l.key_hash == key_hash {
            l.stop("again");
        }
        l.key_hash != key_hash
    });
    if live.len() >= MAX_LIVE {
        return Err("full");
    }
    let out = Arc::new(Outbox::default());
    let id = hub.attach_remote(level, queue_sink(out.clone()));
    let end = Arc::new(Mutex::new(None));
    live.push(Live { key_hash: key_hash.into(), hub: hub.clone(), id, end: end.clone(), away });
    drop(live);
    seen(sh, &mut st, key_hash);
    Ok((hub, id, out, end, level))
}

fn serve(seat: &Seat, doors: Doors, tcp: TcpStream) {
    let sh = &seat.sh;
    let _ = tcp.set_nonblocking(false);
    let _ = tcp.set_nodelay(true);
    let _ = socket2::SockRef::from(&tcp).set_send_buffer_size(SEND_BUFFER);
    let near = crate::near::near(&tcp);
    // The line from away has shown a paired key already, outside: it comes by the pipe and takes no stranger's seat.
    if !near && seat.away.is_none() && !seat.take_far() {
        return;
    }
    // One deadline for TLS, the WebSocket upgrade and the hello: a client trickling bytes can't hold the thread.
    let tcp = Timed { tcp, until: Cell::new(Some(Instant::now() + FIRST)), look: Cell::new(None), quick: Cell::new(false) };
    // The pipe's own connection inside this computer says nothing about where the device is: from away never by the door
    // that a code opens, and "pair" is refused below as well.
    let conn = if seat.away.is_some() { ServerConnection::new(doors.far) } else { ServerConnection::new(if near { doors.near } else { doors.far }) };
    let Ok(conn) = conn else { return };
    let mut s = StreamOwned::new(conn, tcp);
    while s.conn.is_handshaking() {
        if s.conn.complete_io(&mut s.sock).is_err() {
            return;
        }
    }
    let Some(key) = s.conn.peer_certificates().and_then(|c| c.first()).map(|c| sha256(c.as_ref())) else { return };
    if seat.away.map_or(false, |k| k != key) {
        return;
    }
    let key_hash = hex(&key);
    // one that was cut off counts as a stranger
    if lock(&sh.store).find(&key_hash).map_or(false, |p| !p.cut) {
        seat.known();
        // the pipe's address is this computer's own: a line from away gives nobody here the seats of a paired device
        if seat.away.is_none() {
            lock(&sh.homes).insert(seat.ip);
        }
    }
    let mut wc = tungstenite::protocol::WebSocketConfig::default();
    wc.max_message_size = Some(MAX_MESSAGE);
    wc.max_frame_size = Some(MAX_MESSAGE);
    let Ok(mut ws) = tungstenite::accept_with_config(s, Some(wc)) else { return };
    let Some(first) = ask(&mut ws) else { return };
    let mut hello = Answer { ok: true, ..Answer::default() };
    match first.op.as_str() {
        "hello" => {}
        "pair" if seat.away.is_none() => {
            ws.get_ref().sock.until.set(Some(Instant::now() + PAIR_TIME));
            let Some(a) = pair(seat, near, &mut ws, &key, &first) else { return };
            seat.known();
            lock(&sh.homes).insert(seat.ip);
            // The device's name comes last, once it has seen that this computer knows the code.
            if !say(&mut ws, &a) {
                return;
            }
            if let Some(n) = ask(&mut ws).filter(|n| n.op == "name") {
                // no tick for a device that could never use it, and no question for it in the lookup network
                if sh.road && !n.far {
                    let _ = lock(&sh.far).as_ref().map(|h| h.forget(&key_hash));
                }
                if sh.road && n.why == NO_AWAY {
                    sh.no_away();
                }
                let mut st = lock(&sh.store);
                let name = st.free_name(&key_hash, &clean_name(&n.name));
                if !sh.stop.load(Ordering::Relaxed) {
                    let _ = st.set(&key_hash, |p| p.name = name);
                }
            }
            hello = a;
        }
        _ => return,
    }
    ws.get_ref().sock.done();
    let paired = !hello.code.is_empty();
    let (hub, id, out, end, level) = match enter(sh, &key_hash, seat.away.is_some()) {
        Ok(x) => x,
        Err("") => return, // removed since TLS let it in: a stranger again
        Err(why) => return part(&mut ws, why),
    };
    hello.level = Some(level);
    hello.away = lock(&sh.far).as_ref().map(|h| h.ticks().get(&key_hash) == Some(&true));
    let mut why = "";
    if paired || say(&mut ws, &hello) {
        why = pump(&mut ws, &hub, id, &out, &end, sh);
    }
    hub.detach(id);
    sh.unlive(id, &hub);
    seen(sh, &mut lock(&sh.store), &key_hash);
    part(&mut ws, why);
}

/// Frames both ways until the device goes, stalls for `Config::idle`, falls behind, or is ended from here; its last word.
fn pump(ws: &mut WebSocket<Tls>, hub: &Hub, id: u32, out: &Outbox, end: &Mutex<Option<&'static str>>, sh: &Shared) -> &'static str {
    let (mut heard, mut at, mut room) = ((sh.cfg.clock)(), Instant::now(), BURST);
    let (mut talker, mut pace, mut listens) = (Talker::new(Instant::now()), Pace::new(Instant::now()), false);
    loop {
        // With sound on, this waits for the sound and for what the device sends in turns. The sound is made small here, in the
        // device's own thread, so that neither the hub nor another device waits for it.
        let held = listens && talker.held(Instant::now());
        if listens {
            out.wait(held);
        }
        if let Some(why) = *lock(end) {
            return why;
        }
        if !hub.has_client(id) {
            return out.over();
        }
        let now = Instant::now();
        room = (room + now.saturating_duration_since(at).as_secs_f64() * RATE).min(BURST);
        at = now;
        if room < 1.0 {
            std::thread::sleep(POLL); // too many at once: the rest wait on its own line
        } else {
            ws.get_ref().sock.look.set(Some(Instant::now() + LOOK));
            match read(ws) {
                Ok(Some(Message::Binary(b))) => {
                    heard = (sh.cfg.clock)();
                    let Some(f) = one_frame(&b) else { return "" };
                    // With nobody else on a stream, each start and stop of it goes on to the radio too.
                    let asks = matches!(f.ty, t::STATE_GET | t::SET_GET | t::MEM_GET | t::CHAN_INFO_GET | t::CHAN_READ | t::SUBSCRIBE);
                    room -= if asks { READ_COST } else { 1.0 };
                    if let (t::SUBSCRIBE, [stream @ 1..=STREAM_AUDIO, rate, points, _, ..]) = (f.ty, &f.payload[..]) {
                        out.wants(*stream, *rate != 0);
                        if *stream == STREAM_AUDIO {
                            listens = *rate != 0;
                            ws.get_ref().sock.quick.set(listens);
                            talker.rest(*points == BETTER);
                        }
                    }
                    if !hub.from_client(id, &b) {
                        continue; // gone from the hub: the top says why
                    }
                    if f.ty == t::PTT && hub.took_stop(id) {
                        sh.stopped_by(id);
                    }
                }
                Ok(Some(m @ (Message::Ping(_) | Message::Pong(_)))) => {
                    heard = (sh.cfg.clock)();
                    room -= 1.0;
                    if let Message::Pong(b) = m {
                        talker.echoed(&b, Instant::now());
                        pace.echoed(&b, Instant::now());
                    }
                }
                Ok(Some(_)) | Err(()) => return "",
                Ok(None) => {}
            }
        }
        if (sh.cfg.clock)().saturating_duration_since(heard) >= sh.cfg.idle || pace.lost(Instant::now(), IDLE) {
            return "";
        }
        for _ in 0..BATCH {
            let Some(b) = next_out(out, &mut talker, &pace, listens, held, Instant::now()) else { break };
            let (sound, row) = (b[0] == MARK, b[0] != MARK && b[4] == t::SPECTRUM);
            if ws.write(Message::Binary(b)).is_err() {
                return "";
            }
            if let Some(no) = if sound { talker.echo(Instant::now()) } else { row.then(|| pace.sent(Instant::now())) } {
                if ws.write(Message::Ping(no)).is_err() {
                    return "";
                }
            }
        }
        if let Some(no) = if out.row_waits() { pace.probe(Instant::now()) } else { None } {
            if ws.write(Message::Ping(no)).is_err() {
                return "";
            }
        }
        if ws.flush().is_err() {
            return "";
        }
    }
}

/// The device's side of the pin: the server's certificate must hash to the pin, or to anything while pairing, where the
/// code itself says whether it is the right computer; its signatures are checked as usual.
#[derive(Debug)]
pub(crate) struct Pin {
    pub(crate) want: Option<[u8; 32]>,
    pub(crate) p: Arc<CryptoProvider>,
}

impl ServerCertVerifier for Pin {
    fn verify_server_cert(&self, end: &CertificateDer<'_>, _: &[CertificateDer<'_>], _: &ServerName<'_>, _: &[u8], _: UnixTime) -> Result<ServerCertVerified, rustls::Error> {
        if self.want.map_or(true, |w| sha256(end.as_ref()) == w) {
            Ok(ServerCertVerified::assertion())
        } else {
            Err(rustls::Error::General("pin mismatch".into()))
        }
    }
    fn verify_tls12_signature(&self, m: &[u8], c: &CertificateDer<'_>, d: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls12_signature(m, c, d, &self.p.signature_verification_algorithms)
    }
    fn verify_tls13_signature(&self, m: &[u8], c: &CertificateDer<'_>, d: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls13_signature(m, c, d, &self.p.signature_verification_algorithms)
    }
    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> { self.p.signature_verification_algorithms.supported_schemes() }
}

/// The device's end of a connection (road.rs, and the tests).
pub struct Remote {
    ws: WebSocket<StreamOwned<ClientConnection, TcpStream>>,
    me: String,
    /// The computer's last word, when it ended the session.
    pub why: String,
    /// Something came, a WebSocket pong too, since whoever reads this last made it false.
    pub(crate) came: bool,
}

/// Before an error that came once the computer had shown who it is: with a pin, it is the right one that says no.
pub(crate) const SHOWN: &str = "after the handshake: ";
/// A handshake may take so long in all.
const SHAKE: Duration = Duration::from_secs(8);
impl Remote {
    #[cfg(test)]
    pub fn connect(addr: SocketAddr, pin: Option<&str>, own: &Own) -> Result<Remote, String> {
        Remote::over(TcpStream::connect_timeout(&addr, Duration::from_secs(3)).map_err(|e| e.to_string())?, pin, own)
    }
    /// Over `tcp` with this device's own key. With a pin, the computer must be that one; without, pair() finds out.
    pub fn over(tcp: TcpStream, pin: Option<&str>, own: &Own) -> Result<Remote, String> {
        let want = match pin {
            None => None,
            Some(p) => Some(unhex(p).and_then(|v| v.try_into().ok()).ok_or("bad pin")?),
        };
        let p = provider();
        let (cert, key) = own.parts().map_err(|e| e.to_string())?;
        let cfg = ClientConfig::builder_with_provider(p.clone())
            .with_protocol_versions(&[&rustls::version::TLS13])
            .map_err(|e| e.to_string())?
            .dangerous()
            .with_custom_certificate_verifier(Arc::new(Pin { want, p }))
            .with_client_auth_cert(vec![cert], key)
            .map_err(|e| e.to_string())?;
        let name = ServerName::try_from("localhost").map_err(|e| e.to_string())?;
        let conn = ClientConnection::new(Arc::new(cfg), name).map_err(|e| e.to_string())?;
        let _ = tcp.set_nodelay(true);
        let _ = tcp.set_read_timeout(Some(Duration::from_secs(5)));
        let _ = tcp.set_write_timeout(Some(WRITE_WAIT));
        let mut s = StreamOwned::new(conn, tcp);
        // each read has its time limit, and all of them together too: somebody else at that address may say one byte at a time
        let began = Instant::now();
        while s.conn.is_handshaking() || s.conn.wants_write() {
            if s.conn.wants_write() {
                s.conn.write_tls(&mut s.sock).map_err(|e| e.to_string())?;
                continue;
            }
            if began.elapsed() >= SHAKE {
                return Err("no whole handshake in time".into());
            }
            if s.conn.read_tls(&mut s.sock).map_err(|e| e.to_string())? == 0 {
                return Err("closed in the handshake".into());
            }
            if let Err(e) = s.conn.process_new_packets() {
                let _ = s.conn.write_tls(&mut s.sock); // it is told why
                return Err(e.to_string());
            }
        }
        // The computer refuses an unknown key after this side's last handshake message: it shows in the next read.
        let (ws, _) = tungstenite::client("ws://openpmr/remote", s).map_err(|e| format!("{SHOWN}{e}"))?;
        Ok(Remote { ws, me: own.pin(), why: String::new(), came: false })
    }
    fn ask(&mut self, a: &Ask) -> Result<Answer, String> {
        self.ws.send(Message::Text(serde_json::to_string(a).map_err(|e| e.to_string())?)).map_err(|e| e.to_string())?;
        let _ = self.ws.get_ref().sock.set_read_timeout(Some(Duration::from_secs(5)));
        match self.ws.read().map_err(|e| e.to_string())? {
            Message::Text(t) => serde_json::from_str(&t).map_err(|e| e.to_string()),
            m => Err(format!("unexpected {m:?}")),
        }
    }
    pub fn hello(&mut self) -> Result<Answer, String> { self.ask(&Ask { op: "hello".into(), ..Ask::default() }) }
    /// Pairs with the code shown at the computer: its pin to keep, and what this device may do.
    pub fn pair(&mut self, digits: &str, name: &str) -> Result<(String, Answer), String> { self.pair_and(digits, name, &mut |_, _| true) }
    /// `keep` gets the pin and the answer before the computer hears the last word; false: what the line from away needs
    /// could not be kept.
    pub fn pair_and(&mut self, digits: &str, name: &str, keep: &mut dyn FnMut(&str, &Answer) -> bool) -> Result<(String, Answer), String> {
        let c = &self.ws.get_ref().conn;
        let session: [u8; 32] = c.export_keying_material([0u8; 32], EXPORTER, None).map_err(|e| e.to_string())?;
        let home = sha256(c.peer_certificates().and_then(|c| c.first()).ok_or("no certificate")?.as_ref());
        let me: [u8; 32] = unhex(&self.me).and_then(|v| v.try_into().ok()).ok_or("bad key")?;
        let (a, b) = names(&me, &home, &session);
        let (state, mine) = Spake2::<Ed25519Group>::start_a(&Password::new(digits.as_bytes()), &a, &b);
        let got = self.ask(&Ask { op: "pair".into(), code: hex(&mine), ..Ask::default() })?;
        if !got.ok {
            return Err(got.why);
        }
        let shared = state.finish(&unhex(&got.code).ok_or("bad answer")?).map_err(|e| e.to_string())?;
        let (from_device, from_home) = confirmers(&shared, &session).ok_or("no keys")?;
        let tag = hex(hmac::sign(&from_device, b"device").as_ref());
        let got = self.ask(&Ask { op: "confirm".into(), code: tag, ..Ask::default() })?;
        if !got.ok {
            return Err(got.why);
        }
        hmac::verify(&from_home, b"home", &unhex(&got.code).ok_or("bad answer")?).map_err(|_| "not the computer with the code")?;
        let why = if keep(&hex(&home), &got) { "" } else { NO_AWAY };
        let last = Ask { op: "name".into(), name: name.into(), why: why.into(), far: why.is_empty() && crate::far::allowed().is_some(), ..Ask::default() };
        self.ws.send(Message::Text(serde_json::to_string(&last).map_err(|e| e.to_string())?)).map_err(|e| e.to_string())?;
        Ok((hex(&home), got))
    }
    #[cfg(test)]
    pub fn send(&mut self, ty: u8, seq: u8, payload: &[u8]) -> Result<(), String> { self.raw(frame(ty, seq, payload)) }
    pub fn raw(&mut self, b: Vec<u8>) -> Result<(), String> { self.ws.send(Message::Binary(b)).map_err(|e| e.to_string()) }
    /// Asks the other end for a word of any kind: every WebSocket end answers a ping by itself.
    pub(crate) fn ping(&mut self) -> Result<(), String> { self.ws.send(Message::Ping(Vec::new())).map_err(|e| e.to_string()) }
    /// The next frame's or sound message's bytes; Ok(None) when none came within `wait`, Err when the line is over (`why` may say more).
    pub fn next(&mut self, wait: Duration) -> Result<Option<Vec<u8>>, ()> {
        let _ = self.ws.get_ref().sock.set_read_timeout(Some(wait));
        let m = self.ws.read();
        self.came |= m.is_ok();
        match m {
            Ok(Message::Binary(b)) => Ok((b.first() == Some(&MARK) || whole(Decoder::long(), &b).is_some()).then_some(b)),
            Ok(Message::Text(t)) => {
                self.why = serde_json::from_str::<Answer>(&t).map(|a| a.why).unwrap_or_default();
                Err(())
            }
            Ok(_) => Ok(None),
            Err(tungstenite::Error::Io(e)) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => Ok(None),
            Err(_) => Err(()),
        }
    }
    /// The next frame, waiting at most `wait`; None on nothing or a closed line.
    #[cfg(test)]
    pub fn recv(&mut self, wait: Duration) -> Option<Frame> {
        let t0 = Instant::now();
        loop {
            let left = wait.saturating_sub(t0.elapsed()).max(Duration::from_millis(1));
            let _ = self.ws.get_ref().sock.set_read_timeout(Some(left));
            match self.ws.read() {
                Ok(Message::Binary(b)) => {
                    if let Some(f) = whole(Decoder::long(), &b) {
                        return Some(f);
                    }
                }
                Ok(Message::Text(t)) => self.why = serde_json::from_str::<Answer>(&t).map(|a| a.why).unwrap_or_default(),
                Ok(_) => {}
                Err(_) => return None,
            }
            if t0.elapsed() >= wait {
                return None;
            }
        }
    }
    /// Frames until one of type `ty` (or none within `wait`).
    #[cfg(test)]
    pub fn until(&mut self, ty: u8, wait: Duration) -> Option<Frame> {
        let t0 = Instant::now();
        while t0.elapsed() < wait {
            match self.recv(wait.saturating_sub(t0.elapsed())) {
                Some(f) if f.ty == ty => return Some(f),
                Some(_) => {}
                None => return None,
            }
        }
        None
    }
    /// Drops the TCP connection at once, with no WebSocket or TLS close: a cable pulled.
    #[cfg(test)]
    pub fn cut(self) { let _ = self.ws.get_ref().sock.shutdown(std::net::Shutdown::Both); }
    pub fn close(mut self) {
        let _ = self.ws.close(None);
        let _ = self.ws.flush();
    }
}

/// This computer's address as another device on its network sees it: the one the system would send from, or with a VPN up
/// the home network's, over which a device pairs. None: it has no card that a device could pair over. Nothing is sent.
fn address() -> Option<Ipv4Addr> {
    #[cfg(test)]
    if let Some(a) = tests::near::looked() {
        return a;
    }
    crate::near::address(sent_from())
}
fn sent_from() -> Option<IpAddr> { own_address().filter(|ip| lan(*ip) && !ip.is_loopback()) }
/// The address this computer sends from to the internet; None while it has no way there. Nothing is sent.
pub(crate) fn own_address() -> Option<IpAddr> {
    let s = UdpSocket::bind("0.0.0.0:0").ok()?;
    s.connect("192.0.2.1:9").ok()?;
    s.local_addr().ok().map(|a| a.ip())
}

/// Ends the line from away of one device: its line, its socket, its question and its secret, before this returns. It has
/// to be paired again, at home, to come back that way.
fn far_out(s: Option<&Server>, dir: &Path, who: &str, say: Say) -> Result<(), String> {
    if crate::far::allowed().is_none() {
        return Ok(());
    }
    let r = if let Some(h) = s.map(|s| lock(&s.sh.far)).as_ref().and_then(|h| h.as_ref()) {
        h.end(who, say)
    } else {
        FarBook::load(dir, DEVICES).and_then(|mut b| b.only(|k| k != who))
    };
    if say == Say::Removed {
        crate::far::tries::clear(dir); // it says when devices called
    }
    r.map_err(|e| e.to_string())
}

/// Takes the tick "May connect from away" off one device, if it has it: its line, socket and question end before this returns.
fn untick(s: &Server, who: &str) -> Result<(), String> { lock(&s.sh.far).as_ref().map_or(Ok(()), |h| h.untick(who)).map_err(|e| e.to_string()) }

// The app's side: one store for every start of the server, and the server while the switch is on.
#[derive(Default)]
pub struct Remotes {
    server: Mutex<Option<Server>>,
    store: Mutex<Option<Arc<Mutex<PairStore>>>>,
    /// Why the server isn't running though the switch is on.
    trouble: Mutex<String>,
}

#[derive(Serialize, Default)]
pub struct Status {
    pub on: bool,
    /// What the other device needs: this computer's address, if known, and the port.
    pub address: String,
    /// The server runs, and this computer has no card that a device could pair over: a code would be of no use.
    pub no_card: bool,
    /// `Server::full`.
    pub full: String,
    pub port: u16,
    pub trouble: String,
    pub code: String,
    pub code_s: u64,
    pub code_fate: String,
    /// A device that isn't on the home network asked to pair by the code on show, and was refused.
    pub code_far: bool,
    /// The device that last ended what the radio was sending, by name, and when, until the page's `stop_seen`.
    pub stopped: String,
    pub stopped_s: u64,
    /// Why no device may tune now (`Hub::holds_off`).
    pub holds_off: String,
    pub devices: Vec<Seen>,
    /// The line from away, "ready" or "trouble" (it could not start); not there while `far::FAR` is false.
    #[serde(skip_serializing_if = "str::is_empty")]
    pub away: &'static str,
    /// The tick "round the VPN"; there only while a VPN carries this computer's way out, or the tick is on.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round: Option<bool>,
    /// "Stay reachable from away"; not there while `far::FAR` is false.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub stay: Option<Staying>,
}
#[derive(Serialize)]
pub struct Staying {
    /// As chosen, 0 for always, and its end in Unix s.
    pub hours: u32,
    pub until: i64,
    /// Whether ticked devices get in now.
    pub on: bool,
}

/// A device as the page lists it.
#[derive(Serialize)]
pub struct Seen {
    #[serde(flatten)]
    pub rec: Paired,
    pub here: bool,
    /// It is here from another network, by the line from away.
    #[serde(skip_serializing_if = "std::ops::Not::not")]
    pub far: bool,
    /// It has the radio's control now.
    pub tuning: bool,
    /// The tick "May connect from away"; none for a device without a secret for it, and none while `far::FAR` is false.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub away: Option<bool>,
    /// What came of the tick "round the VPN" for it.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round: Option<crate::far::home::Round>,
}

impl Remotes {
    pub fn store(&self, dir: &Path) -> Result<Arc<Mutex<PairStore>>, String> {
        let mut g = lock(&self.store);
        if let Some(s) = g.as_ref() {
            return Ok(s.clone());
        }
        let s = Arc::new(Mutex::new(PairStore::load(Some(dir.join(PAIRS))).map_err(|e| e.to_string())?));
        *g = Some(s.clone());
        Ok(s)
    }
    /// The switch, kept for the next start of the app. On: the server starts, or `trouble` says why it doesn't.
    pub fn switch(&self, slot: Slot, dir: &Path, bind: SocketAddr, on: bool) -> Result<(), String> {
        let st = self.store(dir)?;
        let saved = {
            let mut g = lock(&st);
            let was = std::mem::replace(&mut g.book.on, on);
            let r = g.save().map_err(|e| e.to_string());
            if on && r.is_err() {
                g.book.on = was;
                return r;
            }
            r
        };
        // Off is off now, whatever became of the file: the error says it may come back on at the next start.
        if on { self.run(slot, dir, bind) } else { self.halt(true) }
        saved
    }
    /// Starts the server if the switch is on and it isn't running.
    pub fn run(&self, slot: Slot, dir: &Path, bind: SocketAddr) {
        let mut g = lock(&self.server);
        let started = self.store(dir).and_then(|st| {
            if g.is_some() || !lock(&st).on() {
                return Ok(());
            }
            let mut cfg = Config::new(Some(dir.into()), bind);
            cfg.store = Some(st);
            *g = Some(Server::start(slot, cfg).map_err(|e| e.to_string())?);
            Ok(())
        });
        *lock(&self.trouble) = started.err().unwrap_or_default();
    }
    /// The app closes. The switch stays as it is, and the devices hear that this isn't for good.
    pub fn stop(&self) { self.halt(false) }
    fn halt(&self, by_hand: bool) {
        let s = lock(&self.server).take();
        if let Some(s) = s {
            if by_hand {
                s.turned_off();
            }
            let sh = s.sh.clone();
            drop(s);
            // The sessions say their last word on their own threads: a moment for it, as the app may be on its way out.
            let t0 = Instant::now();
            while lock(&sh.conns).0 > 0 && t0.elapsed() < Duration::from_millis(300) {
                std::thread::sleep(Duration::from_millis(5));
            }
        }
        lock(&self.trouble).clear();
    }
    /// A change to one device's record, and to its session under the same lock. `f` None removes it.
    fn change(&self, dir: &Path, who: &str, f: Option<&dyn Fn(&mut Paired)>, end: Option<&'static str>) -> Result<(), String> {
        let st = self.store(dir)?;
        let server = lock(&self.server);
        let mut g = lock(&st);
        // The session first: it ends even when the file can't be written.
        if let (Some(s), Some(why)) = (server.as_ref(), end) {
            s.end(&|k| k == who, why);
        }
        let far = if f.is_none() { far_out(server.as_ref(), dir, who, Say::Removed) } else { Ok(()) };
        let r = match f {
            Some(f) => g.set(who, f).map(|_| ()),
            None => {
                g.book.devices.retain(|p| p.key_hash != who);
                g.save()
            }
        };
        if let (Some(s), Some(p)) = (server.as_ref(), g.find(who)) {
            for l in lock(&s.sh.live).iter().filter(|l| l.key_hash == who) {
                l.hub.set_level(l.id, p.level);
            }
        }
        r.map_err(|e| e.to_string()).and(far)
    }
    /// The tick "May connect from away", for one device; off until the person at the computer sets it.
    pub fn away(&self, dir: &Path, who: &str, on: bool) -> Result<(), String> {
        crate::far::allowed().ok_or("off")?;
        let st = self.store(dir)?;
        let server = lock(&self.server);
        let g = lock(&st);
        match g.find(who) {
            None if on => return Err("no such pair".into()),
            Some(p) if on && p.cut => return Err("cut".into()),
            _ => {}
        }
        if let Some(h) = server.as_ref().map(|s| lock(&s.sh.far)).as_ref().and_then(|h| h.as_ref()) {
            let had = h.ticks().get(who) == Some(&true);
            h.away(who, on).map_err(|e| e.to_string())?;
            if on && !had {
                // connected at home, it says hello again at once, and hears of its tick with that
                server.iter().for_each(|s| s.end(&|k| k == who, "tick"));
            }
            return Ok(());
        }
        FarBook::load(dir, DEVICES).and_then(|mut b| b.tick(who, on, crate::far::clock())).map_err(|e| e.to_string())
    }
    /// "Stay reachable from away", for all ticked devices: so many hours from now, 0 for always.
    pub fn stay(&self, dir: &Path, hours: u32) -> Result<(), String> {
        crate::far::allowed().ok_or("off")?;
        let server = lock(&self.server);
        if let Some(h) = server.as_ref().map(|s| lock(&s.sh.far)).as_ref().and_then(|h| h.as_ref()) {
            return h.set_stay(hours).map_err(|e| e.to_string());
        }
        FarBook::load(dir, DEVICES).and_then(|mut b| b.set_stay(hours, crate::far::clock())).map_err(|e| e.to_string())
    }
    /// The tick "round the VPN", for all devices; off until the person at the computer sets it.
    pub fn go_round(&self, dir: &Path, on: bool) -> Result<(), String> {
        crate::far::allowed().ok_or("off")?;
        let server = lock(&self.server);
        if let Some(h) = server.as_ref().map(|s| lock(&s.sh.far)).as_ref().and_then(|h| h.as_ref()) {
            return h.go_round(on).map_err(|e| e.to_string());
        }
        FarBook::load(dir, DEVICES).and_then(|mut b| b.set_round(on)).map_err(|e| e.to_string())
    }
    pub fn remove(&self, dir: &Path, who: &str) -> Result<(), String> { self.change(dir, who, None, Some("removed")) }
    pub fn level(&self, dir: &Path, who: &str, level: Level) -> Result<(), String> { self.change(dir, who, Some(&|p| p.level = level), None) }
    pub fn let_in(&self, dir: &Path, who: &str) -> Result<(), String> { self.change(dir, who, Some(&|p| p.cut = false), None) }
    /// The one key: every device connected now or in the last 10 minutes is out, and stays out until it is let in again. The
    /// code goes too, and the tick "May connect from away" of every other device.
    pub fn cut(&self, dir: &Path) -> Result<(), String> {
        let st = self.store(dir)?;
        let server = lock(&self.server);
        let Some(s) = server.as_ref() else { return Ok(()) };
        s.drop_code();
        let mut g = lock(&st);
        let live: Vec<String> = lock(&s.sh.live).iter().map(|l| l.key_hash.clone()).collect();
        s.end(&|_| true, "cut");
        let now = (s.sh.cfg.wall)();
        let mut far = Ok(());
        for p in g.book.devices.iter_mut() {
            if live.contains(&p.key_hash) || now.saturating_sub(p.seen_s) < CUT_BACK {
                p.cut = true;
                far = far.and(far_out(Some(s), dir, &p.key_hash, Say::Cut));
            } else {
                // seen longer ago, it stays on the list for the home network, and comes in from away no more
                far = far.and(untick(s, &p.key_hash));
            }
        }
        g.save().map_err(|e| e.to_string()).and(far)
    }
    /// The person has read who stopped a sending.
    pub fn stop_seen(&self) {
        if let Some(s) = lock(&self.server).as_ref() {
            s.stop_seen();
        }
    }
    pub fn code(&self, on: bool) -> Result<(), String> {
        match lock(&self.server).as_ref() {
            Some(s) if on => s.new_code().map_err(|e| e.to_string()),
            Some(s) => {
                s.drop_code();
                Ok(())
            }
            None => Err("off".into()),
        }
    }
    pub fn status(&self, dir: &Path) -> Result<Status, String> {
        // The system is asked about its cards before a lock is taken: "Cut them off" needs both, and doesn't wait for that.
        let runs = lock(&self.server).is_some();
        let at = if runs { address() } else { None };
        let vpn = crate::far::allowed().is_some() && crate::near::vpn(sent_from());
        let st = self.store(dir)?;
        let server = lock(&self.server);
        let (here, holds) = server.as_ref().map(|s| s.here()).unwrap_or_default();
        let far = server.as_ref().map(|s| s.from_away_now()).unwrap_or_default();
        let (code, fate) = server.as_ref().map_or((None, ""), |s| s.code());
        let stopped = server.as_ref().map(|s| s.stopped()).unwrap_or_default();
        let g = lock(&st);
        let mut rounds = HashMap::new();
        let (ticks, round, away, stay) = match server.as_ref().map(|s| lock(&s.sh.far)).as_ref().and_then(|h| h.as_ref()) {
            Some(h) => {
                rounds.extend(g.list().into_iter().filter_map(|p| Some((h.round(&p.key_hash)?, p.key_hash))).map(|(r, k)| (k, r)));
                (h.ticks(), h.round_on(), "ready", h.stay())
            }
            None if crate::far::allowed().is_some() => {
                let b = FarBook::load(dir, DEVICES);
                let away = if b.is_err() || server.is_some() { "trouble" } else { "ready" };
                b.map(|b| (b.pairs().iter().map(|p| (p.key.clone(), p.away)).collect(), b.round(), away, b.stay(crate::far::clock()))).unwrap_or((HashMap::new(), false, away, (None, false)))
            }
            None => (HashMap::new(), false, "", (None, false)),
        };
        let stay = (!away.is_empty()).then(|| Staying { hours: stay.0.map_or(STAY, |s| s.hours), until: stay.0.map_or(0, |s| s.until), on: stay.1 });
        let round = (!away.is_empty() && (round || vpn)).then_some(round);
        let devices = g.list().into_iter().map(|rec| Seen { away: ticks.get(&rec.key_hash).copied(), round: rounds.get(&rec.key_hash).copied(), here: here.contains(&rec.key_hash), far: far.contains(&rec.key_hash), tuning: holds.as_ref() == Some(&rec.key_hash), rec });
        Ok(Status {
            on: g.on(),
            address: at.map(|a| a.to_string()).unwrap_or_default(),
            no_card: runs && at.is_none(),
            full: server.as_ref().map_or("", |s| s.full()).into(),
            port: server.as_ref().map_or(PORT, |s| s.addr().port()),
            trouble: lock(&self.trouble).clone(),
            code_s: code.as_ref().map_or(0, |c| c.1),
            code: code.map(|c| c.0).unwrap_or_default(),
            code_fate: fate.into(),
            code_far: server.as_ref().map_or(false, |s| s.far()),
            stopped: stopped.0,
            stopped_s: stopped.1,
            holds_off: server.as_ref().map(|s| s.holds_off()).unwrap_or_default(),
            devices: devices.collect(),
            away,
            round,
            stay,
        })
    }
}

#[cfg(test)]
#[path = "remote_tests.rs"]
mod tests;
#[cfg(test)]
#[path = "remote_line_tests.rs"]
mod line_tests;

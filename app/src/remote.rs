//! The remote server (docs/reports/remote-lan.md; the USB control plan, §3 and job 9): off until the app starts it,
//! LAN only. A remote runs our app and reaches the hub through TLS with a self-signed certificate made on the first
//! start and pinned by the remote at pairing. After the WebSocket handshake the remote sends one JSON text message,
//! hello or pair, with its device key; from then on every binary message is one protocol frame, both ways, and the
//! remote is a hub client like the page, with the role of its pairing record. The hub enforces the role; the radio
//! checks again. A connection that closes, stalls or falls behind is dropped, and the hub unkeys at once on a dropped
//! client or 1 s after its PTT repeats stop.
use crate::hub::{frame, Decoder, Delivery, Frame, Grant, Hub, Level, Slot, Sink};
use ring::digest::{digest, SHA256};
use ring::rand::{SecureRandom, SystemRandom};
use rustls::client::danger::{HandshakeSignatureValid, ServerCertVerified, ServerCertVerifier};
use rustls::crypto::CryptoProvider;
use rustls::pki_types::{CertificateDer, PrivateKeyDer, PrivatePkcs8KeyDer, ServerName, UnixTime};
use rustls::{ClientConfig, ClientConnection, DigitallySignedStruct, ServerConfig, ServerConnection, SignatureScheme, StreamOwned};
use serde::{Deserialize, Serialize};
use std::cell::Cell;
use std::collections::HashMap;
use std::io::{self, ErrorKind, Read, Write};
use std::net::{IpAddr, SocketAddr, TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::mpsc::{sync_channel, Receiver, SyncSender, TrySendError};
use std::sync::{Arc, Mutex, MutexGuard};
use std::thread::JoinHandle;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use tungstenite::{Message, WebSocket};

/// The port when the app's setting names none.
pub const PORT: u16 = 7171;
/// Frames waiting for a remote: past this it has fallen behind, and the hub drops it.
pub const QUEUE: usize = 256;
/// No message from a remote for this long: the connection is dropped (its app PINGs every 2 s).
pub const IDLE: Duration = Duration::from_secs(10);
/// TLS, the WebSocket upgrade and the hello or pair message must all be done within this: one deadline.
const FIRST: Duration = Duration::from_secs(5);
/// After a failed pairing or a key that isn't paired, that address is answered "wait" for `Config::backoff`, doubled
/// for each further failure up to this; its count is forgotten this long after its last wait ends.
const BACKOFF_MAX: Duration = Duration::from_secs(300);
/// The wait for each of the radio's answers when a revoke takes a device off its own list.
pub const REVOKE_WAIT: Duration = Duration::from_secs(2);
/// A write the remote doesn't take within this drops it.
const WRITE_WAIT: Duration = Duration::from_millis(1000);
const POLL: Duration = Duration::from_millis(20);
/// Connections served at once; past this a new one is closed unanswered.
const MAX_CONNS: usize = 16;
/// The largest WebSocket message or frame taken: a protocol frame is at most 1032 bytes, the hello far less.
const MAX_MESSAGE: usize = 2048;
/// The radio's pair prompt times out at 60 s (OPCTL_PROMPT_MS); the wait is a little longer.
const PAIR_WAIT: Duration = Duration::from_secs(65);
const CERT: &str = "remote-cert.der";
const KEY: &str = "remote-key.der";
const PAIRS: &str = "remote-pairs.json";

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

pub fn hex(b: &[u8]) -> String { b.iter().map(|x| format!("{x:02x}")).collect() }
fn unhex(s: &str) -> Option<Vec<u8>> {
    if s.len() % 2 != 0 {
        return None;
    }
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(s.get(i..i + 2)?, 16).ok()).collect()
}
/// Whether two key hashes match, in time that doesn't depend on where they differ.
fn same(a: &str, b: &str) -> bool { a.len() == b.len() && a.bytes().zip(b.bytes()).fold(0u8, |x, (p, q)| x | (p ^ q)) == 0 }

/// Writes a file only its owner can read from its creation on (Unix); Windows: the folder's own access list.
fn write_private(p: &Path, b: &[u8]) -> io::Result<()> {
    use std::io::Write;
    let _ = std::fs::remove_file(p);
    let mut o = std::fs::OpenOptions::new();
    o.write(true).create_new(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        o.mode(0o600);
    }
    o.open(p)?.write_all(b)
}

/// A peer the server answers: private, link-local or loopback IPv4; unique-local, link-local or loopback IPv6.
pub fn lan(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(v) => v.is_private() || v.is_link_local() || v.is_loopback(),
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

/// A new device key: 32 random bytes the remote keeps; the computer keeps only its SHA-256.
pub fn new_device_key() -> [u8; 32] {
    let mut k = [0u8; 32];
    SystemRandom::new().fill(&mut k).expect("system random");
    k
}

/// The radio's id for a device (PAIR, REMOTE: two u32), from its key's hash.
pub fn device_id(key_hash: &[u8; 32]) -> (u32, u32) {
    let h = sha256(key_hash);
    (u32::from_le_bytes([h[0], h[1], h[2], h[3]]), u32::from_le_bytes([h[4], h[5], h[6], h[7]]))
}

/// One paired device, as kept in the app's config dir (never in the repository).
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct Paired {
    /// SHA-256 of the device key, hex.
    pub key_hash: String,
    pub name: String,
    pub role: Level,
    /// Unix s; 0 never.
    pub expiry_s: u64,
    /// The device's slot on the radio's paired list, from PAIR_RESULT; None in a record made before RELAY, whose
    /// frames are refused until it pairs again.
    #[serde(default)]
    pub radio_slot: Option<u8>,
    /// Set when a full record was paired again at the radio's prompt, which pairs a guest; empty otherwise. In the
    /// paired list (`remote_list`), so the person at the computer sees the change.
    #[serde(default)]
    pub note: String,
}

/// The pairing records. Written whole to a temporary file and renamed, owner-only on Unix.
pub struct PairStore {
    path: Option<PathBuf>,
    list: Vec<Paired>,
    /// When each guest record's first session began (this run of the app): its session cap counts from there.
    first: HashMap<String, Instant>,
}

impl PairStore {
    /// The records at `path`, or none when it's missing; Err when it can't be read or doesn't parse, so the next
    /// pairing can't overwrite it. None: kept in memory only (tests).
    pub fn load(path: Option<PathBuf>) -> io::Result<PairStore> {
        let list = match path.as_ref().map(std::fs::read) {
            None => Vec::new(),
            Some(Err(e)) if e.kind() == ErrorKind::NotFound => Vec::new(),
            Some(Err(e)) => return Err(e),
            Some(Ok(b)) => serde_json::from_slice(&b).map_err(|e| io::Error::other(format!("{PAIRS}: {e}")))?,
        };
        Ok(PairStore { path, list, first: HashMap::new() })
    }
    pub fn save(&self) -> io::Result<()> {
        let Some(p) = &self.path else { return Ok(()) };
        let tmp = p.with_extension("tmp");
        write_private(&tmp, &serde_json::to_vec_pretty(&self.list).map_err(io::Error::other)?)?;
        std::fs::rename(&tmp, p)
    }
    pub fn list(&self) -> Vec<Paired> { self.list.clone() }
    /// The record of this key hash, if it's paired and not past its expiry.
    pub fn find(&self, key_hash: &str, now_s: u64) -> Result<Paired, &'static str> {
        match self.list.iter().find(|p| same(&p.key_hash, key_hash)) {
            None => Err("not paired"),
            Some(p) if p.expiry_s != 0 && now_s >= p.expiry_s => Err("expired"),
            Some(p) => Ok(p.clone()),
        }
    }
    /// Adds a record, replacing one with the same key.
    pub fn add(&mut self, p: Paired) -> io::Result<()> {
        self.list.retain(|x| x.key_hash != p.key_hash);
        self.first.remove(&p.key_hash);
        self.list.push(p);
        self.save()
    }
    /// Removes the records whose key hash or name is `who`, in memory only (`save` writes it); the key hashes removed.
    pub fn remove(&mut self, who: &str) -> Vec<String> {
        let gone: Vec<String> = self.list.iter().filter(|p| p.key_hash == who || p.name == who).map(|p| p.key_hash.clone()).collect();
        self.list.retain(|p| !gone.contains(&p.key_hash));
        self.first.retain(|k, _| !gone.contains(k));
        gone
    }
}

/// How a new device is let in: the radio's pair prompt (PAIR, protocol §2 5), or a confirm at the computer that picks
/// the role, then the radio's prompt (the radio's own list holds every remote: RELAY names it by its slot).
pub enum PairBy {
    Radio,
    Computer(Box<dyn Fn(&str, Level) -> bool + Send + Sync>),
}

pub struct Config {
    /// The app's config dir: the TLS key and certificate and the pairing records.
    pub dir: Option<PathBuf>,
    pub bind: SocketAddr,
    pub pair_by: PairBy,
    /// A guest's session ends after this (the guest cap), and its record expires after `guest_record`.
    pub guest_session: Duration,
    pub guest_record: Duration,
    /// Unix seconds now (the tests move it).
    pub wall: Arc<dyn Fn() -> u64 + Send + Sync>,
    /// The pairing records, one store for every start of the server (the app's `Remotes`); None: loaded from `dir`.
    pub store: Option<Arc<Mutex<PairStore>>>,
    /// The first back-off of an address after a failure (zero: none); see `BACKOFF_MAX`.
    pub backoff: Duration,
}

impl Config {
    pub fn new(dir: Option<PathBuf>, bind: SocketAddr) -> Config {
        Config {
            dir,
            bind,
            pair_by: PairBy::Radio,
            guest_session: Duration::from_secs(3600),
            guest_record: Duration::from_secs(24 * 3600),
            wall: Arc::new(|| SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)),
            store: None,
            backoff: Duration::from_secs(5),
        }
    }
}

/// ring, not aws-lc-rs: aws-lc-rs needs CMake and a C toolchain to build. rustls marks ring's provider deprecated
/// because it has no post-quantum key exchange (docs/reports/remote-lan.md says so).
#[allow(deprecated)]
fn provider() -> Arc<CryptoProvider> { Arc::new(rustls::crypto::ring::default_provider()) }

/// The server's key and certificate: read from `dir`, or made and written there on the first start.
fn identity(dir: Option<&Path>) -> io::Result<(Vec<u8>, Vec<u8>)> {
    if let Some(d) = dir {
        if let (Ok(c), Ok(k)) = (std::fs::read(d.join(CERT)), std::fs::read(d.join(KEY))) {
            return Ok((c, k));
        }
    }
    let made = rcgen::generate_simple_self_signed(vec!["openpmr".to_string()]).map_err(io::Error::other)?;
    let (c, k) = (made.cert.der().to_vec(), made.key_pair.serialize_der());
    if let Some(d) = dir {
        std::fs::create_dir_all(d)?;
        let kp = d.join(KEY);
        write_private(&kp, &k)?;
        std::fs::write(d.join(CERT), &c)?;
    }
    Ok((c, k))
}

#[derive(Serialize, Deserialize, Debug, Clone)]
pub struct Ask {
    pub op: String,
    pub key: String,
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub role: Option<Level>,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq)]
pub struct Answer {
    pub ok: bool,
    #[serde(default)]
    pub role: Option<Level>,
    #[serde(default)]
    pub why: String,
}

struct Live {
    hub: Arc<Hub>,
    id: u32,
    stop: Arc<AtomicBool>,
}

struct Shared {
    slot: Slot,
    /// Also the lock under which a hello is found and made live, and a revoke removes and drops.
    store: Arc<Mutex<PairStore>>,
    /// Held while a pairing waits for its answer: one at a time.
    pairing: Mutex<()>,
    conns: AtomicUsize,
    /// Per address: failures since its last success, and when its back-off ends.
    failed: Mutex<HashMap<IpAddr, (u32, Instant)>>,
    cfg: Config,
    live: Mutex<HashMap<u64, (String, Live)>>,
    next: Mutex<u64>,
    stop: AtomicBool,
}

/// The running server. Dropping it stops it and drops every remote.
pub struct Server {
    sh: Arc<Shared>,
    addr: SocketAddr,
    pin: String,
    th: Option<JoinHandle<()>>,
}

type Tls = StreamOwned<ServerConnection, Timed>;

/// The TCP stream under a connection's TLS. Until `done`, each read and write waits at most what is left of one
/// deadline for the whole handshake (TLS, the WebSocket upgrade and the hello), and fails after it.
struct Timed {
    tcp: TcpStream,
    until: Cell<Option<Instant>>,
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
    }
    fn set_read_timeout(&self, d: Option<Duration>) -> io::Result<()> { self.tcp.set_read_timeout(d) }
}

impl Read for Timed {
    fn read(&mut self, b: &mut [u8]) -> io::Result<usize> {
        if let Some(l) = self.left()? {
            self.tcp.set_read_timeout(Some(l))?;
        }
        self.tcp.read(b)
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
    fn backed_off(&self, ip: IpAddr) -> bool { lock(&self.failed).get(&ip).map_or(false, |f| Instant::now() < f.1) }
    /// A failed pairing or a key that isn't paired, from `ip`: it waits `backoff`, doubled for each failure since its
    /// last success, at most `BACKOFF_MAX`.
    fn fail(&self, ip: IpAddr) {
        if self.cfg.backoff.is_zero() {
            return;
        }
        let now = Instant::now();
        let mut g = lock(&self.failed);
        g.retain(|_, f| now < f.1 + BACKOFF_MAX);
        let n = g.get(&ip).map_or(0, |f| f.0) + 1;
        let wait = self.cfg.backoff.saturating_mul(1u32 << (n - 1).min(16)).min(BACKOFF_MAX);
        g.insert(ip, (n, now + wait));
    }
    fn passed(&self, ip: IpAddr) { lock(&self.failed).remove(&ip); }
}

impl Server {
    pub fn start(slot: Slot, cfg: Config) -> io::Result<Server> {
        let (cert, key) = identity(cfg.dir.as_deref())?;
        let pin = hex(&sha256(&cert));
        let tls = ServerConfig::builder_with_provider(provider())
            .with_protocol_versions(&[&rustls::version::TLS13])
            .map_err(io::Error::other)?
            .with_no_client_auth()
            .with_single_cert(vec![CertificateDer::from(cert)], PrivateKeyDer::Pkcs8(PrivatePkcs8KeyDer::from(key)))
            .map_err(io::Error::other)?;
        let tls = Arc::new(tls);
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
            pairing: Mutex::new(()),
            conns: AtomicUsize::new(0),
            failed: Mutex::new(HashMap::new()),
            cfg,
            live: Mutex::new(HashMap::new()),
            next: Mutex::new(0),
            stop: AtomicBool::new(false),
        });
        let s2 = sh.clone();
        let th = std::thread::Builder::new().name("remote-accept".into()).spawn(move || {
            while !s2.stop.load(Ordering::Relaxed) {
                match listener.accept() {
                    Ok((tcp, peer)) => {
                        // Off the LAN, or past the cap: closed unanswered.
                        if !lan(peer.ip()) || s2.conns.load(Ordering::Relaxed) >= MAX_CONNS {
                            continue;
                        }
                        s2.conns.fetch_add(1, Ordering::Relaxed);
                        let (s3, t3) = (s2.clone(), tls.clone());
                        let r = std::thread::Builder::new().name("remote-conn".into()).spawn(move || {
                            serve(s3.clone(), t3, tcp, peer.ip());
                            s3.conns.fetch_sub(1, Ordering::Relaxed);
                        });
                        if r.is_err() {
                            s2.conns.fetch_sub(1, Ordering::Relaxed);
                        }
                    }
                    Err(e) if e.kind() == ErrorKind::WouldBlock => std::thread::sleep(POLL),
                    Err(_) => std::thread::sleep(POLL),
                }
            }
        })?;
        Ok(Server { sh, addr, pin, th: Some(th) })
    }
    pub fn addr(&self) -> SocketAddr { self.addr }
    /// The SHA-256 of the certificate, hex: what a remote pins.
    pub fn pin(&self) -> String { self.pin.clone() }
    pub fn list(&self) -> Vec<Paired> { lock(&self.sh.store).list() }
    /// Revokes by key hash or name: drops that device's live sessions at once (the hub unkeys them and stops their
    /// sends), then writes the records. All under the store's lock, which a hello holds from its find to going live.
    pub fn revoke(&self, who: &str) -> io::Result<usize> { self.revoke_keys(who).map(|g| g.len()) }
    /// As `revoke`, returning the key hashes removed (for the radio's own list: `radio_revoke`).
    pub fn revoke_keys(&self, who: &str) -> io::Result<Vec<String>> {
        let mut st = lock(&self.sh.store);
        let gone = st.remove(who);
        for l in lock(&self.sh.live).values().filter(|(h, _)| gone.contains(h)) {
            l.1.stop.store(true, Ordering::Relaxed);
            l.1.hub.detach(l.1.id);
        }
        st.save()?;
        Ok(gone)
    }
    /// Remote sessions open now.
    pub fn sessions(&self) -> usize { lock(&self.sh.live).len() }
}

impl Drop for Server {
    fn drop(&mut self) {
        self.sh.stop.store(true, Ordering::Relaxed);
        for (_, l) in lock(&self.sh.live).values() {
            l.stop.store(true, Ordering::Relaxed);
            l.hub.detach(l.id);
        }
        if let Some(th) = self.th.take() {
            let _ = th.join();
        }
    }
}

/// The sink the hub writes a remote's frames to: false (the hub drops it, unkeying it) once the remote has
/// `QUEUE` frames it hasn't taken, or is gone.
pub fn queue_sink(tx: SyncSender<Delivery>) -> Sink {
    Box::new(move |d| match tx.try_send(d) {
        Ok(()) => true,
        Err(TrySendError::Full(_)) | Err(TrySendError::Disconnected(_)) => false,
    })
}

fn say(ws: &mut WebSocket<Tls>, a: &Answer) -> bool {
    ws.send(Message::Text(serde_json::to_string(a).unwrap_or_default())).is_ok()
}

fn refuse(ws: &mut WebSocket<Tls>, why: &str) {
    say(ws, &Answer { ok: false, role: None, why: why.into() });
    let _ = ws.close(None);
    let _ = ws.flush();
}

/// Reads one message, waiting at most `wait`. Ok(None): nothing yet.
fn read(ws: &mut WebSocket<Tls>) -> Result<Option<Message>, ()> {
    match ws.read() {
        Ok(m) => Ok(Some(m)),
        Err(tungstenite::Error::Io(e)) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => Ok(None),
        Err(_) => Err(()),
    }
}

/// Asks the radio's pair prompt through the hub, as a client of the person at the computer; the device's slot on
/// the radio's paired list when paired.
pub fn radio_pair(hub: &Hub, level: Level, key_hash: &[u8; 32], expiry_s: u64, name: &str, wait: Duration) -> Option<u8> {
    let (tx, rx) = sync_channel::<Delivery>(64);
    let me = hub.attach(crate::hub::Role::Local, queue_sink(tx));
    let (lo, hi) = device_id(key_hash);
    let mut nb: Vec<u8> = name.bytes().take(16).collect();
    if nb.is_empty() {
        nb.push(b'?');
    }
    let mut p = vec![if level == Level::Full { 1 } else { 0 }];
    p.extend_from_slice(&lo.to_le_bytes());
    p.extend_from_slice(&hi.to_le_bytes());
    p.extend_from_slice(&(expiry_s.min(u32::MAX as u64) as u32).to_le_bytes());
    p.push(nb.len() as u8);
    p.extend_from_slice(&nb);
    hub.from_client(me, &frame(crate::hub::t::PAIR, 1, &p));
    let t0 = Instant::now();
    let mut dec = Decoder::default();
    let mut slot = None;
    while t0.elapsed() < wait {
        match rx.recv_timeout(POLL) {
            Ok(Delivery::Bytes(b)) => {
                // Only the answer to this PAIR (sequence 1): its PAIR_RESULT, or an ERROR, which is a no.
                use crate::hub::t;
                let fs = dec.feed(&b, Instant::now());
                let mine = |f: &&Frame| f.seq == 1 && (f.ty == t::PAIR_RESULT || (f.ty == t::ERROR && f.payload.get(1) == Some(&t::PAIR)));
                if let Some(f) = fs.iter().find(mine) {
                    // A slot on the list (255 is none), and the role the radio recorded is the one asked.
                    if f.ty == t::PAIR_RESULT && f.payload.first() == Some(&0) && f.payload.get(2) == Some(&p[0]) {
                        slot = f.payload.get(1).copied().filter(|&s| s < 8);
                    }
                    break;
                }
            }
            Ok(Delivery::Lost(_)) => break,
            Err(_) => {}
        }
    }
    hub.detach(me);
    slot
}

/// How long a "pair" from a known device waits for the radio's PAIR_ENTRY.
const LIST_WAIT: Duration = Duration::from_secs(2);

/// Whether the radio's paired list still holds the device in `slot` (PAIR_LIST): false when that slot is empty,
/// holds another device, is past the list, or is past its expiry (bytes 12-15, by `now_s`; the radio refuses it then
/// too, oppair_find), so a "pair" pairs again. True when the radio didn't answer or refused
/// the read (another remote holds control): a pairing couldn't go then either.
fn radio_holds(hub: &Hub, slot: u8, key_hash: &[u8; 32], now_s: u64, wait: Duration) -> bool {
    use crate::hub::t;
    if slot >= 8 {
        return false;
    }
    let (lo, hi) = device_id(key_hash);
    let (tx, rx) = sync_channel::<Delivery>(64);
    let me = hub.attach(crate::hub::Role::Local, queue_sink(tx));
    hub.from_client(me, &frame(t::PAIR_LIST, 1, &[slot]));
    let mut dec = Decoder::default();
    let mut held = true;
    let t0 = Instant::now();
    'wait: while t0.elapsed() < wait {
        match rx.recv_timeout(POLL) {
            Ok(Delivery::Bytes(b)) => {
                for f in dec.feed(&b, Instant::now()) {
                    if f.seq == 1 && f.ty == t::PAIR_ENTRY {
                        let id = |i: usize| f.payload.get(i..i + 4).map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
                        held = f.payload.get(2) == Some(&1)
                            && id(4) == Some(lo)
                            && id(8) == Some(hi)
                            && id(12).map_or(true, |e| e == 0 || now_s < u64::from(e));
                        break 'wait;
                    }
                    if f.seq == 1 && f.ty == t::ERROR {
                        break 'wait;
                    }
                }
            }
            Ok(Delivery::Lost(_)) => break,
            Err(_) => {}
        }
    }
    hub.detach(me);
    held
}

/// Takes a revoked device off the radio's own paired list: PAIR_LIST finds its slots by device id, PAIR_REVOKE removes
/// each, through the hub as a client of the person at the computer (PAIR_REVOKE needs the app to hold control).
/// Ok(slots removed); Err when the radio refused or didn't answer within `wait`.
pub fn radio_revoke(hub: &Hub, key_hash: &str, wait: Duration) -> Result<usize, String> {
    use crate::hub::t;
    let kh: [u8; 32] = unhex(key_hash).and_then(|k| k.try_into().ok()).ok_or_else(|| "bad key hash".to_string())?;
    let (lo, hi) = device_id(&kh);
    let (tx, rx) = sync_channel::<Delivery>(64);
    let me = hub.attach(crate::hub::Role::Local, queue_sink(tx));
    let mut dec = Decoder::default();
    // Sends one frame and waits for its answer of type `want`, or an ERROR.
    let mut ask = |ty: u8, seq: u8, p: &[u8], want: u8| -> Result<Vec<u8>, String> {
        hub.from_client(me, &frame(ty, seq, p));
        let t0 = Instant::now();
        while t0.elapsed() < wait {
            match rx.recv_timeout(POLL) {
                Ok(Delivery::Bytes(b)) => {
                    for f in dec.feed(&b, Instant::now()) {
                        if f.seq == seq && f.ty == want {
                            return Ok(f.payload);
                        }
                        if f.seq == seq && f.ty == t::ERROR {
                            return Err(format!("radio error {}", f.payload.first().copied().unwrap_or(0)));
                        }
                    }
                }
                Ok(Delivery::Lost(_)) => return Err("radio lost".into()),
                Err(_) => {}
            }
        }
        Err("no answer".into())
    };
    let mut n = 0;
    let mut out = Ok(());
    for slot in 0..8u8 {
        let e = match ask(t::PAIR_LIST, 1 + slot, &[slot], t::PAIR_ENTRY) {
            Ok(e) => e,
            Err(x) => {
                out = Err(x);
                break;
            }
        };
        let id = |i: usize| e.get(i..i + 4).map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
        if e.get(2) == Some(&1) && id(4) == Some(lo) && id(8) == Some(hi) {
            match ask(t::PAIR_REVOKE, 16 + slot, &[slot], t::PAIR_RESULT) {
                Ok(r) if r.first() == Some(&5) => n += 1,
                Ok(r) => {
                    out = Err(format!("PAIR_RESULT {}", r.first().copied().unwrap_or(255)));
                    break;
                }
                Err(x) => {
                    out = Err(x);
                    break;
                }
            }
        }
        if e.get(1).map_or(false, |&s| slot + 1 >= s) {
            break;
        }
    }
    hub.detach(me);
    out.map(|_| n)
}

/// Whether the message is exactly one whole protocol frame.
fn one_frame(b: &[u8]) -> Option<Frame> {
    let mut f = Decoder::default().feed(b, Instant::now());
    let len = f.first().map(|x| x.payload.len() + crate::hub::HEADER + 2);
    if f.len() == 1 && len == Some(b.len()) {
        f.pop()
    } else {
        None
    }
}

fn serve(sh: Arc<Shared>, tls: Arc<ServerConfig>, tcp: TcpStream, ip: IpAddr) {
    let _ = tcp.set_nonblocking(false);
    let _ = tcp.set_nodelay(true);
    let _ = tcp.set_write_timeout(Some(WRITE_WAIT));
    // One deadline for TLS, the WebSocket upgrade and the hello: a client trickling bytes can't hold the thread.
    let tcp = Timed { tcp, until: Cell::new(Some(Instant::now() + FIRST)) };
    let Ok(conn) = ServerConnection::new(tls) else { return };
    let mut wc = tungstenite::protocol::WebSocketConfig::default();
    wc.max_message_size = Some(MAX_MESSAGE);
    wc.max_frame_size = Some(MAX_MESSAGE);
    let Ok(mut ws) = tungstenite::accept_with_config(StreamOwned::new(conn, tcp), Some(wc)) else { return };
    let ask: Option<Ask> = match read(&mut ws) {
        Ok(Some(Message::Text(t))) => serde_json::from_str(&t).ok(),
        _ => None,
    };
    ws.get_ref().get_ref().done();
    if sh.backed_off(ip) {
        return refuse(&mut ws, "wait");
    }
    let Some(ask) = ask else {
        sh.fail(ip);
        return refuse(&mut ws, "hello first");
    };
    let Some(key) = unhex(&ask.key).filter(|k| k.len() == 32) else {
        sh.fail(ip);
        return refuse(&mut ws, "bad key");
    };
    let kh = sha256(&key);
    let khs = hex(&kh);
    let Some(hub) = lock(&sh.slot).clone().filter(|h| h.session_open()) else { return refuse(&mut ws, "no radio") };
    let now_s = (sh.cfg.wall)();
    // A "pair" pairs when there is no record, or its record has no slot on the radio's list (paired before RELAY) or a
    // slot the radio no longer holds for it (a settings reset, a revoke at the radio): what the radio's ERROR 16 says.
    let known = if ask.op == "pair" { lock(&sh.store).find(&khs, now_s).ok() } else { None };
    let pair_again = ask.op == "pair"
        && known.as_ref().map_or(true, |r| r.radio_slot.map_or(true, |s| !radio_holds(&hub, s, &kh, now_s, LIST_WAIT)));
    // A role never changes silently: said in the answer to the remote, and kept on the record for the paired list.
    let mut note = String::new();
    if pair_again {
        // One pairing at a time: another is told "busy" at once.
        let _one = match sh.pairing.try_lock() {
            Ok(g) => g,
            Err(std::sync::TryLockError::Poisoned(e)) => e.into_inner(),
            Err(std::sync::TryLockError::WouldBlock) => return refuse(&mut ws, "busy"),
        };
        // The radio's prompt doesn't show the role: a yes there pairs a guest. Full only by a choice at the computer.
        let level = match sh.cfg.pair_by {
            PairBy::Radio => Level::Guest,
            PairBy::Computer(_) => ask.role.unwrap_or(Level::Guest),
        };
        if matches!(sh.cfg.pair_by, PairBy::Radio) && level == Level::Guest && known.as_ref().map_or(false, |r| r.role == Level::Full) {
            note = "was full: paired again at the radio as a guest; full again only by a choice at the computer".into();
        }
        let name: String = ask.name.chars().filter(|c| !c.is_control()).take(16).collect();
        let expiry_s = if level == Level::Guest { now_s + sh.cfg.guest_record.as_secs() } else { 0 };
        // The radio's paired list must hold the device too, with its role, as RELAY names it by its slot there: a yes
        // at the computer goes on to the radio's prompt.
        let slot = match &sh.cfg.pair_by {
            PairBy::Computer(f) if !f(&name, level) => None,
            _ => radio_pair(&hub, level, &kh, expiry_s, &name, PAIR_WAIT),
        };
        let Some(slot) = slot else {
            sh.fail(ip);
            return refuse(&mut ws, "refused");
        };
        let mut st = lock(&sh.store);
        // A server stopped while the prompt was up writes nothing: the store may belong to its next start by now.
        if sh.stop.load(Ordering::Relaxed) {
            return refuse(&mut ws, "stopped");
        }
        if st.add(Paired { key_hash: khs.clone(), name, role: level, expiry_s, radio_slot: Some(slot), note: note.clone() }).is_err() {
            return refuse(&mut ws, "not saved");
        }
    } else if ask.op != "hello" && ask.op != "pair" {
        return refuse(&mut ws, "hello first");
    }
    let (tx, rx) = sync_channel::<Delivery>(QUEUE);
    let stop = Arc::new(AtomicBool::new(false));
    // Found and made live under the store's lock, which revoke takes too: no revoke falls between the two.
    let (id, n, role, slot0) = {
        let mut st = lock(&sh.store);
        let rec = match st.find(&khs, now_s) {
            Ok(r) => r,
            Err(why) => {
                sh.fail(ip);
                return refuse(&mut ws, why);
            }
        };
        sh.passed(ip);
        let now = Instant::now();
        // A guest's cap counts from its record's first session, not from each reconnect.
        let mut until = if rec.role == Level::Guest {
            Some(*st.first.entry(khs.clone()).or_insert(now) + sh.cfg.guest_session)
        } else {
            None
        };
        if rec.expiry_s != 0 {
            let left = now + Duration::from_secs(rec.expiry_s.saturating_sub(now_s));
            until = Some(until.map_or(left, |u| u.min(left)));
        }
        if until.map_or(false, |u| u <= now) {
            return refuse(&mut ws, "expired");
        }
        let id = hub.attach_remote(Grant { level: rec.role, until, slot: rec.radio_slot, device: device_id(&kh) }, queue_sink(tx));
        let n = {
            let mut g = lock(&sh.next);
            *g += 1;
            *g
        };
        lock(&sh.live).insert(n, (khs.clone(), Live { hub: hub.clone(), id, stop: stop.clone() }));
        (id, n, rec.role, rec.radio_slot)
    };
    // The radio dropped this session's slot (the hub's `slot_answer`): the record loses it too, so a "pair" pairs again.
    let dropped = || {
        let mut st = lock(&sh.store);
        let hit = st.list.iter_mut().find(|p| p.key_hash == khs && p.radio_slot == slot0).map(|p| p.radio_slot = None).is_some();
        if hit {
            let _ = st.save();
        }
    };
    if say(&mut ws, &Answer { ok: true, role: Some(role), why: note }) {
        let _ = ws.get_ref().get_ref().set_read_timeout(Some(POLL));
        pump(&mut ws, &hub, id, &rx, &stop, &sh.stop, &dropped);
    }
    hub.detach(id);
    lock(&sh.live).remove(&n);
    let _ = ws.close(None);
    let _ = ws.flush();
}

/// Frames both ways until the remote goes, stalls for `IDLE`, falls behind, or is revoked.
fn pump(ws: &mut WebSocket<Tls>, hub: &Hub, id: u32, rx: &Receiver<Delivery>, stop: &AtomicBool, all: &AtomicBool, dropped: &dyn Fn()) {
    let mut heard = Instant::now();
    loop {
        if stop.load(Ordering::Relaxed) || all.load(Ordering::Relaxed) || !hub.has_client(id) {
            return;
        }
        if hub.take_dropped(id) {
            dropped();
        }
        match read(ws) {
            Ok(Some(Message::Binary(b))) => {
                heard = Instant::now();
                if one_frame(&b).is_none() || !hub.from_client(id, &b) {
                    return;
                }
            }
            Ok(Some(Message::Close(_))) | Err(()) => return,
            Ok(Some(_)) => heard = Instant::now(),
            Ok(None) => {}
        }
        if heard.elapsed() >= IDLE {
            return;
        }
        while let Ok(d) = rx.try_recv() {
            match d {
                Delivery::Bytes(b) => {
                    if ws.write(Message::Binary(b)).is_err() {
                        return;
                    }
                }
                Delivery::Lost(_) => return,
            }
        }
        if ws.flush().is_err() {
            return;
        }
    }
}

/// The remote's side of the pin: the server's certificate must hash to the pin; its signatures are checked as usual.
#[derive(Debug)]
struct Pin {
    want: [u8; 32],
    p: Arc<CryptoProvider>,
}

impl ServerCertVerifier for Pin {
    fn verify_server_cert(
        &self,
        end: &CertificateDer<'_>,
        _: &[CertificateDer<'_>],
        _: &ServerName<'_>,
        _: &[u8],
        _: UnixTime,
    ) -> Result<ServerCertVerified, rustls::Error> {
        if sha256(end.as_ref()) == self.want {
            Ok(ServerCertVerified::assertion())
        } else {
            Err(rustls::Error::General("pin mismatch".into()))
        }
    }
    fn verify_tls12_signature(
        &self,
        m: &[u8],
        c: &CertificateDer<'_>,
        d: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls12_signature(m, c, d, &self.p.signature_verification_algorithms)
    }
    fn verify_tls13_signature(
        &self,
        m: &[u8],
        c: &CertificateDer<'_>,
        d: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls13_signature(m, c, d, &self.p.signature_verification_algorithms)
    }
    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> { self.p.signature_verification_algorithms.supported_schemes() }
}

/// The remote's end of a connection (the remote app uses it; the tests too).
pub struct Remote {
    ws: WebSocket<StreamOwned<ClientConnection, TcpStream>>,
    dec: Decoder,
}

impl Remote {
    /// Connects and checks the pin; Err names why (a pin mismatch among them).
    pub fn connect(addr: SocketAddr, pin: &str) -> Result<Remote, String> {
        let want: [u8; 32] = unhex(pin).and_then(|v| v.try_into().ok()).ok_or("bad pin")?;
        let p = provider();
        let cfg = ClientConfig::builder_with_provider(p.clone())
            .with_protocol_versions(&[&rustls::version::TLS13])
            .map_err(|e| e.to_string())?
            .dangerous()
            .with_custom_certificate_verifier(Arc::new(Pin { want, p }))
            .with_no_client_auth();
        let name = ServerName::try_from("openpmr").map_err(|e| e.to_string())?;
        let conn = ClientConnection::new(Arc::new(cfg), name).map_err(|e| e.to_string())?;
        let tcp = TcpStream::connect_timeout(&addr, Duration::from_secs(3)).map_err(|e| e.to_string())?;
        let _ = tcp.set_nodelay(true);
        let _ = tcp.set_read_timeout(Some(Duration::from_secs(5)));
        let mut s = StreamOwned::new(conn, tcp);
        while s.conn.is_handshaking() {
            s.conn.complete_io(&mut s.sock).map_err(|e| e.to_string())?;
        }
        let (ws, _) = tungstenite::client("ws://openpmr/remote", s).map_err(|e| e.to_string())?;
        Ok(Remote { ws, dec: Decoder::default() })
    }
    fn ask(&mut self, a: &Ask, wait: Duration) -> Result<Answer, String> {
        self.ws.send(Message::Text(serde_json::to_string(a).map_err(|e| e.to_string())?)).map_err(|e| e.to_string())?;
        let _ = self.ws.get_ref().get_ref().set_read_timeout(Some(wait));
        match self.ws.read().map_err(|e| e.to_string())? {
            Message::Text(t) => serde_json::from_str(&t).map_err(|e| e.to_string()),
            m => Err(format!("unexpected {m:?}")),
        }
    }
    pub fn hello(&mut self, key: &[u8; 32]) -> Result<Answer, String> {
        self.ask(&Ask { op: "hello".into(), key: hex(key), name: String::new(), role: None }, Duration::from_secs(5))
    }
    pub fn pair(&mut self, key: &[u8; 32], name: &str, role: Level) -> Result<Answer, String> {
        self.ask(&Ask { op: "pair".into(), key: hex(key), name: name.into(), role: Some(role) }, PAIR_WAIT)
    }
    pub fn send(&mut self, ty: u8, seq: u8, payload: &[u8]) -> Result<(), String> {
        self.ws.send(Message::Binary(frame(ty, seq, payload))).map_err(|e| e.to_string())
    }
    /// The next frame, waiting at most `wait`; None on nothing or a closed link.
    pub fn recv(&mut self, wait: Duration) -> Option<Frame> {
        let _ = self.ws.get_ref().get_ref().set_read_timeout(Some(wait.max(Duration::from_millis(1))));
        let t0 = Instant::now();
        loop {
            match self.ws.read() {
                Ok(Message::Binary(b)) => {
                    if let Some(f) = self.dec.feed(&b, Instant::now()).pop() {
                        return Some(f);
                    }
                }
                Ok(_) => {}
                Err(_) => return None,
            }
            if t0.elapsed() >= wait {
                return None;
            }
        }
    }
    /// Frames until one of type `ty` (or none within `wait`).
    pub fn until(&mut self, ty: u8, wait: Duration) -> Option<Frame> {
        let t0 = Instant::now();
        while t0.elapsed() < wait {
            match self.recv(wait - t0.elapsed()) {
                Some(f) if f.ty == ty => return Some(f),
                Some(_) => {}
                None => return None,
            }
        }
        None
    }
    /// Drops the TCP connection at once, with no WebSocket or TLS close: a cable pulled.
    pub fn cut(self) { let _ = self.ws.get_ref().get_ref().shutdown(std::net::Shutdown::Both); }
    pub fn close(mut self) {
        let _ = self.ws.close(None);
        let _ = self.ws.flush();
    }
}

// The app's commands: the server stays off until the setting starts it.
#[derive(Default)]
pub struct Remotes {
    pub server: Mutex<Option<Server>>,
    store: Mutex<Option<Arc<Mutex<PairStore>>>>,
}
impl Remotes {
    /// The one pairing store: shared by every start of the server, and read by list and revoke while it's off.
    fn store(&self, app: &tauri::AppHandle) -> Result<Arc<Mutex<PairStore>>, String> {
        use tauri::Manager;
        let mut g = lock(&self.store);
        if let Some(s) = g.as_ref() {
            return Ok(s.clone());
        }
        let dir = app.path().app_config_dir().map_err(|e| e.to_string())?;
        let s = Arc::new(Mutex::new(PairStore::load(Some(dir.join(PAIRS))).map_err(|e| e.to_string())?));
        *g = Some(s.clone());
        Ok(s)
    }
}

#[derive(Serialize)]
pub struct Started {
    pub port: u16,
    pub pin: String,
}

#[tauri::command]
pub async fn remote_start(
    app: tauri::AppHandle,
    hubs: tauri::State<'_, crate::hub::Hubs>,
    remotes: tauri::State<'_, Remotes>,
    port: Option<u16>,
) -> Result<Started, String> {
    use tauri::Manager;
    let mut g = lock(&remotes.server);
    if let Some(s) = g.as_ref() {
        return Ok(Started { port: s.addr().port(), pin: s.pin() });
    }
    let dir = app.path().app_config_dir().map_err(|e| e.to_string())?;
    let bind = SocketAddr::from(([0, 0, 0, 0], port.unwrap_or(PORT)));
    let mut cfg = Config::new(Some(dir), bind);
    cfg.store = Some(remotes.store(&app)?);
    let s = Server::start(hubs.slot.clone(), cfg).map_err(|e| e.to_string())?;
    let out = Started { port: s.addr().port(), pin: s.pin() };
    *g = Some(s);
    Ok(out)
}

#[tauri::command]
pub async fn remote_stop(remotes: tauri::State<'_, Remotes>) -> Result<(), String> {
    lock(&remotes.server).take();
    Ok(())
}

#[tauri::command]
pub async fn remote_list(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>) -> Result<Vec<Paired>, String> {
    let st = remotes.store(&app)?;
    let list = lock(&st).list();
    Ok(list)
}

#[tauri::command]
pub async fn remote_revoke(
    app: tauri::AppHandle,
    hubs: tauri::State<'_, crate::hub::Hubs>,
    remotes: tauri::State<'_, Remotes>,
    who: String,
) -> Result<Revoked, String> {
    let server = lock(&remotes.server).as_ref().map(|s| s.revoke_keys(&who));
    let gone = match server {
        Some(r) => r.map_err(|e| e.to_string())?,
        None => {
            let st = remotes.store(&app)?;
            let mut g = lock(&st);
            let gone = g.remove(&who);
            g.save().map_err(|e| e.to_string())?;
            gone
        }
    };
    let mut out = Revoked { removed: gone.len(), radio: 0, radio_error: String::new() };
    // Bound first, so the slot's guard drops here and isn't held across the `.await` below.
    let hub = lock(&hubs.slot).clone().filter(|h| h.session_open());
    match hub {
        None if !gone.is_empty() => out.radio_error = "no radio".into(),
        None => {}
        Some(h) => {
            let r = tauri::async_runtime::spawn_blocking(move || {
                gone.iter().try_fold(0, |n, k| radio_revoke(&h, k, REVOKE_WAIT).map(|m| n + m))
            })
            .await
            .map_err(|e| e.to_string())?;
            match r {
                Ok(n) => out.radio = n,
                Err(e) => out.radio_error = e,
            }
        }
    }
    Ok(out)
}

#[derive(Serialize)]
pub struct Revoked {
    /// Records removed from the app's file.
    pub removed: usize,
    /// Slots removed from the radio's own paired list.
    pub radio: usize,
    /// Why the radio's list wasn't changed ("no radio", its refusal, no answer); empty when it was or had none.
    pub radio_error: String,
}

#[cfg(test)]
#[path = "remote_tests.rs"]
mod tests;

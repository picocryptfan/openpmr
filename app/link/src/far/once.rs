//! The first test from away, for one run by the owner and taken out after it (docs/reports/far-road.md, "The one-time
//! text"). Only a debug build with the feature `away-test` has any of this. The home shows one long text; the device that
//! brings it back within a quarter of an hour, over the line from away, is paired. That is the one exception to "pairing
//! at home, on the home network": `near.rs` and the 8 digits know nothing of it.
//!
//! The text holds the home's pin, a secret that says where the two meet, and the public half of a key whose private half
//! never leaves the home's memory. So a text dies with its first use, with its time, or with the home's program, and
//! whoever finds it later can open nothing with it.
use super::book::{Book, Handed, Pair, HAND, HOMES};
use super::device::No;
use super::record::{Keys, Len, Note, Say, NOTE};
use super::{clock, lock, outside, random};
use crate::remote::{hex, sha256};
use curve25519_dalek::montgomery::MontgomeryPoint;
use quinn::{RecvStream, SendStream};
use ring::aead::{Aad, LessSafeKey, Nonce, UnboundKey, CHACHA20_POLY1305};
use ring::hkdf;
use serde::{de::DeserializeOwned, Deserialize, Serialize};
use std::io;
use std::net::SocketAddrV4;
use std::path::Path;
use std::sync::atomic::{AtomicBool, AtomicU32, AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

/// Stands in every program built with this feature. windows-app.yml and build-app-portable.sh fail when they find it.
pub const MARK: &str = "OPENPMR ONE-TIME TEST BUILD, NOT TO BE GIVEN TO ANYBODY";
/// The name its pair has while the text lives.
pub const KEY: &str = "once";
pub const LIFE: Duration = Duration::from_secs(15 * 60);
/// The whole pairing, once a line is there.
const PAIRS: Duration = Duration::from_secs(10);

const VERSION: u8 = 1;
const PLAIN: usize = 1 + 1 + 32 + 16 + 32;
const WHOLE: usize = PLAIN + 2;
const LETTERS: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

/// What the text says.
#[derive(Clone, PartialEq, Eq)]
pub struct Text {
    /// SHA-256 of the home's certificate.
    pub home: [u8; 32],
    secret: [u8; 16],
    public: [u8; 32],
    /// The home searches for the device's port (many.rs), so the device opens its many.
    pub search: bool,
}
/// Never the text in a message or a log.
impl std::fmt::Debug for Text {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { f.write_str("Text") }
}
impl Text {
    pub fn write(&self) -> String {
        let mut b = [&[VERSION, self.search as u8][..], &self.home, &self.secret, &self.public].concat();
        b.extend_from_slice(&sha256(&b)[..WHOLE - PLAIN]);
        let word = |c: &[u8]| (c[0] as usize) << 16 | (c[1] as usize) << 8 | c[2] as usize; // the length is a multiple of 3
        b.chunks_exact(3).flat_map(|c| (0..4).map(move |i| LETTERS[word(c) >> (18 - 6 * i) & 63] as char)).collect()
    }
    /// None for a text that isn't whole. A line break or a space that a message put in does no harm.
    pub fn read(s: &str) -> Option<Text> {
        let l: Vec<usize> = s.bytes().filter(|c| !c.is_ascii_whitespace()).map(|c| LETTERS.iter().position(|x| *x == c)).collect::<Option<_>>()?;
        if l.len() != WHOLE / 3 * 4 {
            return None;
        }
        let b: Vec<u8> = l.chunks_exact(4).map(|c| c[0] << 18 | c[1] << 12 | c[2] << 6 | c[3]).flat_map(|v| [(v >> 16) as u8, (v >> 8) as u8, v as u8]).collect();
        if b[0] != VERSION || b[1] > 1 || sha256(&b[..PLAIN])[..WHOLE - PLAIN] != b[PLAIN..] {
            return None;
        }
        Some(Text { search: b[1] == 1, home: b[2..34].try_into().ok()?, secret: b[34..50].try_into().ok()?, public: b[50..82].try_into().ok()? })
    }
    /// Where the two meet, and the seal of their notes. In memory only (book.rs).
    pub fn pair(&self) -> Pair {
        let secret = sha256(&[&b"openpmr one-time place 1"[..], &self.secret].concat());
        Pair { key: KEY.into(), secret, away: true, once: true, many: false, sent: 0, heard: 0, meet: Vec::new(), meet_day: 0, last: None, last_s: 0 }
    }
    /// The device's call: its note and its certificate, for the one who has the private half.
    pub fn seal_call(&self, keys: &Keys, note: &Note, cert: &[u8; 32], number: i64) -> io::Result<Vec<u8>> {
        let odd = || io::Error::other("the call could not be sealed");
        let mine: [u8; 32] = random()?;
        let half = MontgomeryPoint::mul_base_clamped(mine).to_bytes();
        let key = call_key(&MontgomeryPoint(self.public).mul_clamped(mine), &self.secret, &half, &self.public, number).ok_or_else(odd)?;
        let note = note.to_plain();
        if note[NOTE..].iter().any(|b| *b != 0) {
            return Err(odd());
        }
        let mut b = [&note[..NOTE], cert].concat();
        key.seal_in_place_append_tag(Nonce::assume_unique_for_key([0; 12]), Aad::empty(), &mut b).map_err(|_| odd())?;
        keys.seal_plain(&[&half[..], &b].concat(), number)
    }
}
/// Whether what was typed as the code is meant to be a text: the code on the screen at home is 8 digits.
pub fn like(typed: &str) -> bool { typed.trim().len() > 20 || typed.bytes().any(|b| b.is_ascii_alphabetic()) }

/// A key for one call: a new half each time, so its nonce may stay the same.
fn call_key(shared: &MontgomeryPoint, secret: &[u8; 16], half: &[u8; 32], public: &[u8; 32], number: i64) -> Option<LessSafeKey> {
    if shared.to_bytes() == [0; 32] {
        return None; // a half that takes no part
    }
    let prk = hkdf::Salt::new(hkdf::HKDF_SHA256, b"openpmr one-time call 1").extract(&[&shared.to_bytes()[..], secret].concat());
    let mut k = [0; 32];
    prk.expand(&[half, public, &number.to_be_bytes()], Len(32)).and_then(|o| o.fill(&mut k)).ok()?;
    UnboundKey::new(&CHACHA20_POLY1305, &k).ok().map(LessSafeKey::new)
}

/// What became of a text.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Fate {
    Used,
    Expired,
}
impl Fate {
    pub fn say(self) -> Say { if self == Fate::Used { Say::Used } else { Say::Expired } }
}

/// Puts the device on the home's list: its key, its name, and the secret it has just been handed.
pub type Adopt = Arc<dyn Fn(&str, &str, Pair) -> io::Result<()> + Send + Sync>;

/// A text at home, from its making to its death.
pub struct Once {
    pub text: Text,
    /// The private half; gone when the text is dead.
    private: Mutex<Option<[u8; 32]>>,
    fate: Mutex<Option<Fate>>,
    /// A device has confirmed its secret, and is being put on the list.
    claimed: AtomicBool,
    born: Instant,
    born_s: i64,
    life: Duration,
    /// The certificates that calls named: only they are let in.
    named: Mutex<Vec<[u8; 32]>>,
    /// Pairings under way.
    pub busy: AtomicUsize,
    pub calls: AtomicU32,
    /// The home's note is out: it can be found.
    pub placed: AtomicBool,
    adopt: Adopt,
    /// A test holds the list up, and counts the devices that have confirmed.
    #[cfg(test)]
    pub hold: Mutex<Option<Arc<dyn Fn() + Send + Sync>>>,
    #[cfg(test)]
    pub confirmed: AtomicUsize,
}
const NAMED: usize = 4;

impl Once {
    pub fn new(home: [u8; 32], search: bool, adopt: Adopt) -> io::Result<Once> {
        let private: [u8; 32] = random()?;
        let text = Text { home, secret: random()?, public: MontgomeryPoint::mul_base_clamped(private).to_bytes(), search };
        // the sealed lab doesn't wait a quarter of an hour. Only ever shorter
        let life = std::env::var("AWAY_TEST_SECONDS").ok().and_then(|v| v.parse().ok()).map_or(LIFE, |s| LIFE.min(Duration::from_secs(s)));
        Ok(Once {
            text, private: Mutex::new(Some(private)), fate: Mutex::new(None), claimed: AtomicBool::new(false), born: Instant::now(), born_s: clock(), life,
            named: Mutex::default(), busy: AtomicUsize::new(0), calls: AtomicU32::new(0), placed: AtomicBool::new(false), adopt,
            #[cfg(test)]
            hold: Mutex::default(),
            #[cfg(test)]
            confirmed: AtomicUsize::new(0),
        })
    }
    #[cfg(test)]
    pub fn older(&mut self, timer: Duration, clock_s: i64) {
        self.born -= timer;
        self.born_s -= clock_s;
    }
    pub fn until(&self) -> i64 { self.born_s + self.life.as_secs() as i64 }
    fn die(&self, of: Fate) {
        if let Some(mut k) = lock(&self.private).take() {
            k.fill(0);
            std::hint::black_box(&k);
        }
        lock(&self.fate).get_or_insert(of);
    }
    /// None while the text can be used. By the clock or by the timer, whichever says so first: a timer may stand still
    /// while the computer sleeps, and a clock can be set back.
    pub fn fate(&self) -> Option<Fate> {
        let late = self.born.elapsed() >= self.life || clock() >= self.until();
        if late && !self.claimed.load(Ordering::SeqCst) {
            self.die(Fate::Expired);
        }
        *lock(&self.fate)
    }
    pub fn end(&self) { self.die(Fate::Expired) }

    /// A device's call, if it was made with this text: its note. The certificate it names is let in from now on.
    pub fn open_call(&self, keys: &Keys, value: &[u8], number: i64) -> Option<Note> {
        if self.fate().is_some() {
            return None;
        }
        let private = (*lock(&self.private))?;
        let b = keys.open_plain(value, number)?;
        let half: [u8; 32] = b[..32].try_into().ok()?;
        let key = call_key(&MontgomeryPoint(half).mul_clamped(private), &self.text.secret, &half, &self.text.public, number)?;
        let mut c = b[32..].to_vec();
        let plain = key.open_in_place(Nonce::assume_unique_for_key([0; 12]), Aad::empty(), &mut c).ok()?;
        let mut note = vec![0; b.len()];
        note[..NOTE].copy_from_slice(&plain[..NOTE]);
        let note = Note::from_plain(&note).filter(|n| n.say == Say::Call)?;
        let cert: [u8; 32] = plain[NOTE..].try_into().ok()?;
        let mut l = lock(&self.named);
        l.retain(|c| *c != cert);
        l.push(cert);
        if l.len() > NAMED {
            l.remove(0);
        }
        self.calls.fetch_add(1, Ordering::SeqCst);
        Some(note)
    }
    /// Whether the certificate with this SHA-256 (hex) may make a line now.
    pub fn allows(&self, key: &str) -> bool { self.fate().is_none() && lock(&self.named).iter().any(|c| hex(c) == key) }

    /// The pairing, at home: the device's name, its new secret, and once the device has it on its disk, the list. The first
    /// device that confirms has used the text up.
    pub async fn pairing(self: Arc<Once>, shown: [u8; 32], nodes: Vec<SocketAddrV4>, send: &mut SendStream, recv: &mut RecvStream) -> Option<()> {
        self.busy.fetch_add(1, Ordering::SeqCst);
        let _busy = Busy(&self.busy);
        let key = hex(&shown);
        // (that this device was named in a call was checked when it made the line)
        let dead = || if self.fate() == Some(Fate::Expired) { Word::Expired } else { Word::Used };
        let go = async {
            let name: String = get(recv).await?;
            if self.fate().is_some() {
                put(send, &Err::<Handed, Word>(dead())).await?;
                return None;
            }
            let pair = Pair { away: true, ..Pair::new(&key).ok()? };
            put(send, &Ok::<Handed, Word>(Handed { secret: pair.secret, nodes: nodes.into_iter().take(HAND).collect() })).await?;
            if !get::<bool>(recv).await? {
                return None;
            }
            #[cfg(test)]
            self.confirmed.fetch_add(1, Ordering::SeqCst);
            if self.fate().is_some() || self.claimed.swap(true, Ordering::SeqCst) {
                put(send, &dead()).await?;
                return None;
            }
            // On a thread of its own: it waits for locks that a press holds while it ends the lines. What came of it is noted
            // there too, so it counts also when the 10 s end or the line breaks in the middle of it.
            let me = self.clone();
            let kept = tokio::task::spawn_blocking(move || {
                #[cfg(test)]
                if let Some(f) = { lock(&me.hold).clone() } {
                    f();
                }
                let kept = (me.adopt)(&key, &name, pair).is_ok();
                if kept {
                    me.die(Fate::Used);
                } else {
                    me.claimed.store(false, Ordering::SeqCst);
                }
                kept
            })
            .await
            .unwrap_or(false);
            put(send, &if kept { Word::Done } else { Word::NotSaved }).await
        };
        let done = tokio::time::timeout(PAIRS, go).await.ok().flatten();
        let _ = send.finish();
        let _ = tokio::time::timeout(Duration::from_secs(2), send.stopped()).await; // the word is with the device before the line goes
        done
    }
}
struct Busy<'a>(&'a AtomicUsize);
impl Drop for Busy<'_> {
    fn drop(&mut self) { self.0.fetch_sub(1, Ordering::SeqCst); }
}

/// The home's last word in a pairing.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize, Deserialize)]
enum Word {
    Done,
    Used,
    Expired,
    NotSaved,
}

/// The same, at the device. The secret is on its disk before it confirms; if the home then says that somebody else was
/// first, or that it could not keep it, what was there before is put back.
pub async fn join(dir: &Path, text: &Text, me: &str, send: &mut SendStream, recv: &mut RecvStream) -> Result<(), No> {
    let pin = hex(&text.home);
    let go = async {
        put(send, &me.chars().take(64).collect::<String>()).await.ok_or(No::Line)?;
        let no = |w: Word| match w {
            Word::Used => No::Said(Say::Used),
            Word::Expired => No::Said(Say::Expired),
            Word::Done | Word::NotSaved => No::Line,
        };
        let h: Handed = get::<Result<Handed, Word>>(recv).await.ok_or(No::Line)?.map_err(no)?;
        let mut b = Book::load(dir, HOMES).map_err(|_| No::Pair)?;
        let was = b.get(&pin).cloned();
        let new = Pair { secret: h.secret, many: text.search, ..Pair::new(&pin).map_err(|_| No::Pair)? };
        let kept = b.put(new).and_then(|_| b.keep_known(h.nodes.into_iter().take(HAND).filter(|a| outside(*a)))).is_ok();
        let said = put(send, &kept).await;
        if !kept {
            return Err(No::Pair);
        }
        said.ok_or(No::Line)?;
        // no word: the line broke after the device confirmed. Whether the home has it, the next call will show
        let Some(w) = get::<Word>(recv).await.filter(|w| *w != Word::Done) else { return Ok(()) };
        let _ = if let Some(p) = was { b.put(p) } else { b.remove(&pin) };
        Err(no(w))
    };
    tokio::time::timeout(PAIRS, go).await.map_err(|_| No::Line)?
}

const LONGEST: usize = 4096;
async fn put<T: Serialize>(s: &mut SendStream, v: &T) -> Option<()> {
    let b = serde_json::to_vec(v).ok().filter(|b| b.len() <= LONGEST)?;
    s.write_all(&[&(b.len() as u16).to_be_bytes()[..], &b].concat()).await.ok()
}
async fn get<T: DeserializeOwned>(r: &mut RecvStream) -> Option<T> {
    let mut n = [0; 2];
    r.read_exact(&mut n).await.ok()?;
    let mut b = vec![0; Some(u16::from_be_bytes(n) as usize).filter(|n| *n <= LONGEST)?];
    r.read_exact(&mut b).await.ok()?;
    serde_json::from_slice(&b).ok()
}

/// The device tries one text for this long by itself, and no longer: a text lives a quarter of an hour, and a home that is
/// gone for good says nothing.
#[derive(Default)]
pub struct Tries(Mutex<Option<([u8; 32], Instant)>>);
impl Tries {
    pub fn over(&self, typed: &str) -> bool {
        let mark = sha256(typed.trim().as_bytes());
        let mut g = lock(&self.0);
        let (was, since) = g.get_or_insert((mark, Instant::now()));
        if *was != mark {
            (*was, *since) = (mark, Instant::now());
        }
        since.elapsed() >= LIFE
    }
}

#[cfg(test)]
#[path = "once_tests.rs"]
mod tests;

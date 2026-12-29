//! The two notes of a pair, in the public lookup network: the home's ("I am here", always in place) and the device's
//! ("call me at this address"). Places and keys follow from the pair's own 32-byte secret, so whoever hasn't got it can
//! neither find nor read nor write them. Each is signed (BEP 44, by the lookup library), sealed, and always as long.
//!
//! Places, keys and the marks in a question are others every day (UTC): the strangers' computers that hold a note today
//! can't tell which one is the same pair's tomorrow.
use ring::aead::{Aad, LessSafeKey, Nonce, UnboundKey, CHACHA20_POLY1305};
use ring::{hkdf, hmac};
use std::net::{Ipv4Addr, SocketAddrV4};

const PLAIN: usize = 160;
const NONCE: usize = 12;
/// What a note takes in the network, whatever it says.
pub const SEALED: usize = NONCE + PLAIN + 16;
const FORMAT: u8 = 1;
pub const PORTS: usize = 8;
const WAYS: usize = 3;
const WAY: usize = 2 + 16 + 1 + 2 * PORTS;
/// In a one-time call (once.rs) the note has this much of the room; the certificate and a key take the rest.
#[cfg(feature = "away-test")]
pub(super) const NOTE: usize = PLAIN - 32 - 16 - 32;

/// The two directions; each has a place, a key and words of its own, so nothing said one way counts the other way.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Side {
    Home,
    Device,
}

pub(super) struct Len(pub usize);
impl hkdf::KeyType for Len {
    fn len(&self) -> usize { self.0 }
}

/// What follows from a pair's secret, for one direction on one day.
pub struct Keys {
    pub day: i64,
    pub sign: mainline::SigningKey,
    seal: LessSafeKey,
    /// The same every day: a word goes to the other end alone, and a line may stand over midnight.
    words: hmac::Key,
    /// The name under which a lookup node is asked for this place.
    pub marks: [u8; 20],
}
impl std::fmt::Debug for Keys {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { f.write_str("Keys") }
}

impl Keys {
    pub fn of(secret: &[u8; 32], side: Side, day: i64) -> Keys {
        let prk = hkdf::Salt::new(hkdf::HKDF_SHA256, b"openpmr far road 2").extract(secret);
        let d = day.to_be_bytes();
        let one = |what: &[u8], day: &[u8]| {
            let who: &[u8] = if side == Side::Home { b"home " } else { b"device " };
            let mut k = [0; 32];
            // 32 bytes is far under what HKDF gives, the only way these two can fail
            prk.expand(&[who, what, day], Len(32)).and_then(|o| o.fill(&mut k)).expect("HKDF gives 32 bytes");
            k
        };
        let mut marks = [0; 20];
        marks.copy_from_slice(&one(b"marks", &d)[..20]);
        Keys {
            day,
            sign: mainline::SigningKey::from_bytes(&one(b"place", &d)),
            seal: LessSafeKey::new(UnboundKey::new(&CHACHA20_POLY1305, &one(b"seal", &d)).expect("a 32-byte key")),
            words: hmac::Key::new(hmac::HMAC_SHA256, &one(b"words", b"")),
            marks,
        }
    }
    /// The number of the last note as a question at this place may show it: one from another day would tie the two days.
    pub fn above(&self, heard: i64) -> i64 { if super::day(heard) == self.day { heard } else { 0 } }
    pub fn public(&self) -> [u8; 32] { self.sign.verifying_key().to_bytes() }
    pub fn place(&self) -> mainline::Id { mainline::MutableItem::target_from_key(&self.public(), None) }

    fn tied(&self, number: i64) -> Aad<Vec<u8>> { Aad::from([&self.public()[..], &number.to_be_bytes()].concat()) }

    /// The note as it goes out under `number`; the seal holds only with that number and at this place.
    pub fn seal(&self, note: &Note, number: i64) -> std::io::Result<Vec<u8>> { self.seal_plain(&note.to_plain(), number) }
    pub(super) fn seal_plain(&self, plain: &[u8], number: i64) -> std::io::Result<Vec<u8>> {
        debug_assert_eq!(plain.len(), PLAIN);
        let nonce: [u8; NONCE] = super::random()?;
        let mut b = plain.to_vec();
        self.seal
            .seal_in_place_append_tag(Nonce::assume_unique_for_key(nonce), self.tied(number), &mut b)
            .map_err(|_| std::io::Error::other("a note could not be sealed"))?;
        Ok([&nonce[..], &b].concat())
    }
    pub fn open(&self, value: &[u8], number: i64) -> Option<Note> { Note::from_plain(&self.open_plain(value, number)?) }
    pub(super) fn open_plain(&self, value: &[u8], number: i64) -> Option<Vec<u8>> {
        if value.len() != SEALED {
            return None;
        }
        let nonce: [u8; NONCE] = value[..NONCE].try_into().ok()?;
        let mut b = value[NONCE..].to_vec();
        let plain = self.seal.open_in_place(Nonce::assume_unique_for_key(nonce), self.tied(number), &mut b).ok()?;
        Some(plain.to_vec())
    }

    /// A word on the direct way: it opens the routers' doors, and tells the other end that this address is the pair's.
    /// The first byte is one no QUIC packet starts with. `number` is the call's.
    pub fn word(&self, number: i64) -> [u8; WORD] {
        let mut w = [0; WORD];
        w[8..16].copy_from_slice(&number.to_be_bytes());
        let tag = hmac::sign(&self.words, &w[..16]);
        w[16..].copy_from_slice(tag.as_ref());
        w
    }
    pub fn is_word(&self, b: &[u8]) -> Option<i64> {
        if b.len() != WORD || b[..8] != [0; 8] || hmac::verify(&self.words, &b[..16], &b[16..]).is_err() {
            return None;
        }
        Some(i64::from_be_bytes(b[8..16].try_into().ok()?))
    }
}
pub const WORD: usize = 48;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Say {
    /// The home is there, with sharing on.
    Here = 1,
    /// The home's last word: sharing was switched off, this device was cut off, or removed.
    Off = 2,
    Cut = 3,
    Removed = 4,
    /// The device's: "call me".
    Call = 5,
    /// The home's last word on a one-time text (once.rs).
    #[cfg(feature = "away-test")]
    Used = 6,
    #[cfg(feature = "away-test")]
    Expired = 7,
}

/// One way out of a computer, as the lookup nodes see it.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Way {
    pub ip: Ipv4Addr,
    /// The port this one socket was seen with; several when the network changes it with every destination.
    pub ports: Vec<u16>,
    pub kept: bool,
}
impl Way {
    pub fn places(&self) -> impl Iterator<Item = SocketAddrV4> + '_ { self.ports.iter().map(|p| SocketAddrV4::new(self.ip, *p)) }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Note {
    pub say: Say,
    pub ways: Vec<Way>,
}

/// The kind of a way: 1 is the ordinary one over IPv4. Round a VPN (2) and IPv6 (3) have their places in the note and
/// are skipped when read: nothing makes them yet.
const ORDINARY: u8 = 1;

impl Note {
    pub(super) fn to_plain(&self) -> [u8; PLAIN] {
        let mut b = [0; PLAIN];
        (b[0], b[1], b[2]) = (FORMAT, self.say as u8, self.ways.len().min(WAYS) as u8);
        for (w, o) in self.ways.iter().take(WAYS).zip(b[3..].chunks_exact_mut(WAY)) {
            let n = w.ports.len().min(PORTS);
            (o[0], o[1], o[18]) = (ORDINARY, w.kept as u8, n as u8);
            o[2..18].copy_from_slice(&w.ip.to_ipv6_mapped().octets());
            for (p, q) in w.ports.iter().take(n).zip(o[19..].chunks_exact_mut(2)) {
                q.copy_from_slice(&p.to_be_bytes());
            }
        }
        b
    }
    /// None for anything this version wouldn't have written.
    pub(super) fn from_plain(b: &[u8]) -> Option<Note> {
        let say = [Say::Here, Say::Off, Say::Cut, Say::Removed, Say::Call].into_iter().find(|s| *s as u8 == b[1]);
        #[cfg(feature = "away-test")]
        let say = say.or_else(|| [Say::Used, Say::Expired].into_iter().find(|s| *s as u8 == b[1]));
        let say = say?;
        let n = b[2] as usize;
        if b.len() != PLAIN || b[0] != FORMAT || n > WAYS || b[3 + n * WAY..].iter().any(|x| *x != 0) {
            return None;
        }
        let mut ways = Vec::new();
        for o in b[3..].chunks_exact(WAY).take(n).filter(|o| o[0] == ORDINARY) {
            let ip = std::net::Ipv6Addr::from(<[u8; 16]>::try_from(&o[2..18]).ok()?).to_ipv4_mapped()?;
            let ports: Vec<u16> = o[19..].chunks_exact(2).take(o[18] as usize).map(|p| u16::from_be_bytes([p[0], p[1]])).collect();
            let w = Way { ip, ports, kept: o[1] == 1 };
            if o[1] > 1 || w.ports.is_empty() || w.ports.len() != o[18] as usize || (w.kept && w.ports.len() != 1) || !w.places().all(super::outside) {
                return None;
            }
            ways.push(w);
        }
        Some(Note { say, ways })
    }
}

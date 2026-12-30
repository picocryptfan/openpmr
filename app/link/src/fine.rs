//! A finer waterfall than the radio's own 512 points, for whoever can't have the I/Q itself: Dashboard's pages and the
//! paired devices. The computer with the radio's cable makes the rows from stream 7 and hands them on as ordinary SPECTRUM
//! messages of up to 4096 points; the I/Q never leaves the cable.
//!
//! The mathematics is web/iq.js's `Sharp` (its first lines say how and why), for the newest line alone, so that a row here
//! is the line the page draws: fine_tests.rs compares the two. A number changed there is changed here.
//!
//! `Maker` is the work, with no clock and no thread of its own. `Rows` is what the hub hands the samples to, with the one
//! thread that does the work: it never holds the hub while it works, and samples it has no time for are dropped.
use crate::hub::{Hub, STREAM_SPECTRUM};
use std::collections::VecDeque;
use std::f64::consts::PI;
use std::sync::{Arc, Condvar, Mutex, MutexGuard, Weak};
use std::time::{Duration, Instant};

const FS: f64 = 48_000.0;
/// Pairs of I and Q in a message, blocks of 32 with a shift each, and an IQ message's length.
const MSG: usize = 224;
const BLOCKS: usize = 7;
const IQ_LEN: usize = 16 + MSG * 4;
/// Messages kept: 2.4 s. (The page keeps 21 s, to work its picture out again after a zoom.)
const SLOTS: usize = 512;
const KEEP: usize = MSG * SLOTS;

/// The most points the radio itself gives in a row, and the most made here.
pub const RADIO_POINTS: u16 = 512;
pub const POINTS: u16 = 4096;
pub const POINTS_LEAST: u16 = 8;
/// The narrowest part of the span, and the whole of it.
pub const SPAN_LEAST: u32 = 500;
pub const SPAN: u32 = 48_000;
/// A point no wider than this holds one column of the picture; a wider one holds the strongest of several.
const WIDE: f64 = 47.0;
/// SPECTRUM's length before its points.
pub const HEAD: usize = 15;
/// Messages that wait for the thread: 0.3 s. Past them the oldest goes; the counter shows it, and `mend` fills a short gap.
const WAITING: usize = 64;

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

/// What a client asked of the spectrum. On the wire SUBSCRIBE's four bytes, and for a part of the span u32 middle and u32
/// span in Hz behind them.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Wish {
    pub rate: u8,
    pub points: u16,
    /// 0: the middle of what the radio receives, wherever it goes.
    pub centre: u32,
    /// 0: all of it.
    pub span: u32,
}
impl Wish {
    /// SUBSCRIBE's payload; what is too much is brought down to the most there is.
    pub fn read(p: &[u8]) -> Option<Wish> {
        let long = |i: usize| p.get(i..i + 4).map_or(0, |b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
        let (&[_, rate, a, b], true) = (p.get(..4)?, p[0] == STREAM_SPECTRUM) else { return None };
        let span = if long(8) >= SPAN { 0 } else { long(8) };
        Some(Wish { rate, points: u16::from_le_bytes([a, b]).min(POINTS), centre: if span == 0 { 0 } else { long(4) }, span })
    }
    /// Whether a paired device's long SUBSCRIBE is one: its exact length, and every number in its range.
    pub fn right(p: &[u8]) -> bool {
        let n = |i: usize| u32::from_le_bytes([p[i], p[i + 1], p[i + 2], p[i + 3]]);
        p.len() == 12 && p[0] == STREAM_SPECTRUM && p[1] <= 30 && (POINTS_LEAST..=POINTS).contains(&u16::from_le_bytes([p[2], p[3]])) && (SPAN_LEAST..=SPAN).contains(&n(8))
    }
    /// The long form only where it is needed: an app at home from before it knows the four bytes alone.
    pub fn bytes(&self) -> Vec<u8> {
        let mut p = vec![STREAM_SPECTRUM, self.rate];
        p.extend(self.points.to_le_bytes());
        if self.span != 0 {
            p.extend(self.centre.to_le_bytes());
            p.extend(self.span.to_le_bytes());
        }
        p
    }
    /// More than the radio itself gives.
    pub fn fine(&self) -> bool { self.rate != 0 && (self.points > RADIO_POINTS || self.span != 0) }
    /// One wish that holds this one and `o`, for a line that carries one: each then takes its own part (`fit`).
    pub fn with(&self, o: &Wish) -> Wish {
        let rate = self.rate.max(o.rate);
        let ends = |w: &Wish| (w.centre as f64 - w.span as f64 / 2.0, w.centre as f64 + w.span as f64 / 2.0);
        let ((a, b), (c, d)) = (ends(self), ends(o));
        let (lo, hi) = (a.min(c), b.max(d));
        let same = self.centre == 0 && o.centre == 0 || self.centre != 0 && o.centre != 0;
        let span = if self.span == 0 || o.span == 0 || !same || hi - lo >= SPAN as f64 { 0 } else { (hi - lo).round() as u32 };
        let all = if span == 0 { SPAN } else { span };
        let points = [self, o].map(|w| (w.points as f64 * all as f64 / if w.span == 0 { SPAN } else { w.span } as f64).ceil());
        Wish { rate, points: points[0].max(points[1]).min(POINTS as f64) as u16, centre: if span == 0 { 0 } else { ((lo + hi) / 2.0).round().max(0.0) as u32 }, span }
    }
}

/// A SPECTRUM row cut to the part and the points of `w`: the strongest of the points that fall in one, as the radio itself
/// does it. Never more points than the row has.
pub fn fit(p: &[u8], w: &Wish) -> Option<Vec<u8>> {
    let n = u16::from_le_bytes([*p.get(13)?, *p.get(14)?]) as usize;
    let at = |i: usize| u32::from_le_bytes([p[i], p[i + 1], p[i + 2], p[i + 3]]) as f64;
    let l = p.get(HEAD..HEAD + n).filter(|l| !l.is_empty())?;
    let (mid, span) = (at(2), at(6));
    let (mut i0, mut i1) = (0, n);
    if w.span != 0 && span > 0.0 {
        let c = if w.centre == 0 { mid } else { w.centre as f64 };
        let on = |hz: f64| (hz - mid + span / 2.0) / span * n as f64;
        let (a, b) = (on(c - w.span as f64 / 2.0).round(), on(c + w.span as f64 / 2.0).round());
        if (a.abs() > 1.0 || (b - n as f64).abs() > 1.0) && b > 0.0 && a < n as f64 && b > a {
            (i0, i1) = (a.max(0.0) as usize, b.min(n as f64) as usize);
        }
    }
    let l = &l[i0..i1];
    let (m, k) = (l.len(), l.len().min(w.points.max(1) as usize));
    if m == n && k == n {
        return Some(p.to_vec());
    }
    let one = span / n as f64;
    let mut out = p[..2].to_vec();
    out.extend(((mid - span / 2.0 + (i0 + i1) as f64 / 2.0 * one).round() as u32).to_le_bytes());
    out.extend(((m as f64 * one).round() as u32).to_le_bytes());
    out.extend(&p[10..13]);
    out.extend((k as u16).to_le_bytes());
    out.extend((0..k).map(|i| l[i * m / k..(i + 1) * m / k].iter().copied().max().unwrap_or(0)));
    out.extend(&p[HEAD + n..]);
    Some(out)
}

// ---- the transform: in place, the input put in bit-reversed order (rev), two stages at a time
struct Plan {
    n: usize,
    rev: Vec<usize>,
    tw: Vec<Vec<[f64; 4]>>,
    odd: bool,
}
impl Plan {
    fn new(n: usize) -> Plan {
        let bits = n.trailing_zeros();
        let rev = (0..n).map(|i| i.reverse_bits() >> (usize::BITS - bits)).collect();
        let (mut tw, mut q) = (Vec::new(), if bits & 1 == 1 { 2 } else { 1 });
        while q < n {
            tw.push((0..q).map(|j| -PI * j as f64 / q as f64).map(|a| [a.cos(), a.sin(), (a / 2.0).cos(), (a / 2.0).sin()]).collect());
            q *= 4;
        }
        Plan { n, rev, tw, odd: bits & 1 == 1 }
    }
    fn fft(&self, re: &mut [f64], im: &mut [f64]) {
        let (n, mut q) = (self.n, 1);
        let (re, im) = (&mut re[..n], &mut im[..n]);
        if self.odd {
            for i in (0..n).step_by(2) {
                let (x, y) = (re[i + 1], im[i + 1]);
                (re[i + 1], im[i + 1]) = (re[i] - x, im[i] - y);
                (re[i], im[i]) = (re[i] + x, im[i] + y);
            }
            q = 2;
        }
        for t in &self.tw {
            for (re, im) in re.chunks_exact_mut(4 * q).zip(im.chunks_exact_mut(4 * q)) {
                let ((ra, r), (ia, i)) = (re.split_at_mut(q), im.split_at_mut(q));
                let ((rb, r), (ib, i)) = (r.split_at_mut(q), i.split_at_mut(q));
                let ((rc, rd), (ic, id)) = (r.split_at_mut(q), i.split_at_mut(q));
                let (ra, ia, rb, ib, rc, ic, rd, id) = (&mut ra[..q], &mut ia[..q], &mut rb[..q], &mut ib[..q], &mut rc[..q], &mut ic[..q], &mut rd[..q], &mut id[..q]);
                for (j, &[c1, s1, c2, s2]) in t[..q].iter().enumerate() {
                    let (bx, by) = (rb[j] * c1 - ib[j] * s1, rb[j] * s1 + ib[j] * c1);
                    let (dx, dy) = (rd[j] * c1 - id[j] * s1, rd[j] * s1 + id[j] * c1);
                    let (ax, ay, ex, ey) = (ra[j] + bx, ia[j] + by, ra[j] - bx, ia[j] - by);
                    let (cx, cy, fx, fy) = (rc[j] + dx, ic[j] + dy, rc[j] - dx, ic[j] - dy);
                    let (gx, gy) = (cx * c2 - cy * s2, cx * s2 + cy * c2);
                    let (hx, hy) = (fx * s2 + fy * c2, fy * s2 - fx * c2); // the last one a quarter turn further
                    (ra[j], ia[j], rc[j], ic[j]) = (ax + gx, ay + gy, ax - gx, ay - gy);
                    (rb[j], ib[j], rd[j], id[j]) = (ex + hx, ey + hy, ex - hx, ey - hy);
                }
            }
            q *= 4;
        }
    }
}

/// The last samples, as they came.
struct Samples {
    raw: Vec<i16>,
    shift: Vec<u8>,
    centre: Vec<f64>,
    /// A message is here: 1 as it came, 2 filled in by `mend`.
    got: Vec<u8>,
    end: i64,
    last: Option<u16>,
    dc: (f64, f64),
    /// Counts the times it began anew.
    era: u32,
}
fn slot(m: i64) -> usize { m.rem_euclid(SLOTS as i64) as usize }
fn full(shift: u8) -> f64 { 1.0 / 32768.0 / (1u32 << shift) as f64 }

impl Samples {
    fn new() -> Samples {
        Samples { raw: vec![0; KEEP * 2], shift: vec![0; SLOTS * BLOCKS], centre: vec![0.0; SLOTS], got: vec![0; SLOTS], end: 0, last: None, dc: (0.0, 0.0), era: 0 }
    }
    fn reset(&mut self) {
        (self.end, self.last, self.dc) = (0, None, (0.0, 0.0));
        self.got.fill(0);
        self.era += 1;
    }
    /// The middle of the newest message, in Hz.
    fn middle(&self) -> f64 { self.centre[slot(self.end / MSG as i64 - 1)] }
    /// One IQ message's payload. A gap in the counter stays a gap in time.
    fn iq(&mut self, p: &[u8]) -> bool {
        if p.len() != IQ_LEN || p[2] != 1 {
            return false;
        }
        let counter = u16::from_le_bytes([p[0], p[1]]);
        let hz = u32::from_le_bytes([p[4], p[5], p[6], p[7]]) as f64;
        let mut step = self.last.map_or(1, |l| counter.wrapping_sub(l) as usize);
        if step == 0 {
            return false;
        }
        if step > SLOTS {
            self.reset();
            step = 1;
        }
        self.last = Some(counter);
        let mut m = self.end / MSG as i64;
        let hole = if m > 0 { step as i64 - 1 } else { 0 };
        for _ in 1..step {
            self.got[slot(m)] = 0;
            self.centre[slot(m)] = hz;
            m += 1;
        }
        let (s, body) = (slot(m), &p[8..]);
        let o = s * MSG * 2;
        for (x, b) in self.raw[o..o + MSG * 2].iter_mut().zip(body[8..].chunks_exact(2)) {
            *x = i16::from_le_bytes([b[0], b[1]]);
        }
        for b in 0..BLOCKS {
            self.shift[s * BLOCKS + b] = body[b].min(8);
        }
        self.centre[s] = hz;
        self.got[s] = 1;
        self.end = (m + 1) * MSG as i64;
        if hole > 0 {
            self.mend(m - hole, hole);
        }
        let (mut r, mut i) = (0.0, 0.0);
        for (b, l) in self.raw[o..o + MSG * 2].chunks_exact(64).enumerate() {
            let k = full(self.shift[s * BLOCKS + b]);
            let sum = l.chunks_exact(2).fold((0i32, 0i32), |a, x| (a.0 + x[0] as i32, a.1 + x[1] as i32));
            r += sum.0 as f64 * k;
            i += sum.1 as f64 * k;
        }
        let k = if self.end > 24_000 { 0.012 } else { 0.1 };
        self.dc.0 += (r / MSG as f64 - self.dc.0) * k; // the oscillator's own line, in the middle
        self.dc.1 += (i / MSG as f64 - self.dc.1) * k;
        true
    }
    /// Messages lost, few of them: what was heard on both sides goes on into the hole, all of it up to 4 messages, and from
    /// a longer one up to 3 at each end, dying away.
    fn mend(&mut self, m: i64, hole: i64) {
        let whole = hole <= 4;
        let l = (if whole { hole } else { 3.min(hole >> 1) }) as usize * MSG;
        let (on, back) = (self.ahead(m - 1, -1, l), self.ahead(m + hole, 1, l));
        let low = self.shift[slot(m - 1) * BLOCKS + 6].min(self.shift[slot(m + hole) * BLOCKS]);
        let sh = low.saturating_sub(1);
        let k = 32768.0 * (1u32 << sh) as f64;
        let dc = self.dc;
        let mut put = |i: usize, x: f64, y: f64| {
            let (at, off) = (slot(m + (i / MSG) as i64), i % MSG);
            let o = (at * MSG + off) * 2;
            self.got[at] = 2;
            self.shift[at * BLOCKS + (off >> 5)] = sh;
            self.raw[o] = ((x + dc.0) * k + 0.5).floor().clamp(-32768.0, 32767.0) as i16;
            self.raw[o + 1] = ((y + dc.1) * k + 0.5).floor().clamp(-32768.0, 32767.0) as i16;
        };
        for i in 0..l {
            let t = (i + 1) as f64 / (l + 1) as f64;
            let j = l - 1 - i;
            if whole {
                let w = 0.5 + 0.5 * (PI * t).cos();
                put(i, on[i].0 * w + back[j].0 * (1.0 - w), on[i].1 * w + back[j].1 * (1.0 - w));
            } else {
                let w = 0.42 + 0.5 * (PI * t).cos() + 0.08 * (2.0 * PI * t).cos();
                put(i, on[i].0 * w, on[i].1 * w);
                put(hole as usize * MSG - 1 - i, back[i].0 * w, back[i].1 * w);
            }
        }
    }
    /// `l` samples on from message `m`, away from what was heard, which lies on the side `way` (Burg's linear prediction).
    fn ahead(&self, m: i64, way: i64, l: usize) -> Vec<(f64, f64)> {
        const P: usize = 24;
        let msg = MSG as i64;
        let two = self.got[slot(m + way)] != 0 && m + way >= 0 && (m + way + 1) * msg <= self.end;
        let n = if two { 2 * MSG } else { MSG };
        let (mut x, mut y, mut e) = (vec![0.0; n], vec![0.0; n], 0.0);
        for i in 0..n {
            let s = if way < 0 { (m + 1) * msg - n as i64 + i as i64 } else { m * msg + n as i64 - 1 - i as i64 };
            let (at, off) = (slot(s.div_euclid(msg)), s.rem_euclid(msg) as usize);
            let (o, k) = ((at * MSG + off) * 2, full(self.shift[at * BLOCKS + (off >> 5)]));
            x[i] = self.raw[o] as f64 * k - self.dc.0;
            y[i] = self.raw[o + 1] as f64 * k - self.dc.1;
            e += x[i] * x[i] + y[i] * y[i];
        }
        if !(e > 1e-20) {
            return vec![(0.0, 0.0); l];
        }
        let (mut fx, mut fy, mut bx, mut by) = (x.clone(), y.clone(), x.clone(), y.clone());
        let (mut ax, mut ay) = (vec![1.0], vec![0.0]);
        for p in 1..=P {
            let (mut u, mut v, mut d) = (0.0, 0.0, 0.0);
            for i in p..n {
                let (a, b, c, g) = (fx[i], fy[i], bx[i - 1], by[i - 1]);
                u += a * c + b * g;
                v += b * c - a * g;
                d += a * a + b * b + c * c + g * g;
            }
            if !(d > e * 1e-13) {
                break;
            }
            u *= -2.0 / d;
            v *= -2.0 / d;
            for i in (p..n).rev() {
                let (a, b, c, g) = (fx[i], fy[i], bx[i - 1], by[i - 1]);
                (fx[i], fy[i]) = (a + u * c - v * g, b + u * g + v * c);
                (bx[i], by[i]) = (c + u * a + v * b, g + u * b - v * a);
            }
            let (mut nx, mut ny) = (ax.clone(), ay.clone());
            nx.push(0.0);
            ny.push(0.0);
            for i in 1..=p {
                let (c, g) = (ax[p - i], -ay[p - i]);
                nx[i] += u * c - v * g;
                ny[i] += u * g + v * c;
            }
            (ax, ay) = (nx, ny);
        }
        let mut h: Vec<(f64, f64)> = (n - P..n).map(|i| (x[i], y[i])).collect();
        for _ in 0..l {
            let (mut u, mut v, n) = (0.0, 0.0, h.len());
            for j in 1..ax.len() {
                let (a, b) = h[n - j];
                u -= ax[j] * a - ay[j] * b;
                v -= ax[j] * b + ay[j] * a;
            }
            h.push((u, v));
        }
        h.split_off(P)
    }
    /// Samples from `s0`, with `to` Hz brought to 0.
    fn mixed(&self, s0: i64, to: f64, x: &mut [f64], y: &mut [f64]) {
        let (m, mut i) = (x.len(), 0);
        while i < m {
            let s = s0 + i as i64;
            let (at, off) = (slot(s.div_euclid(MSG as i64)), s.rem_euclid(MSG as i64) as usize);
            let stop = m.min(i + 32 - (off & 31));
            if s < 0 || self.got[at] == 0 {
                x[i..stop].fill(0.0);
                y[i..stop].fill(0.0);
                i = stop;
                continue;
            }
            let k = full(self.shift[at * BLOCKS + (off >> 5)]);
            let hz = (self.centre[at] - to + 0.5).floor();
            let (t, a0) = (2.0 * PI * hz / FS, 2.0 * PI * ((hz * (s % FS as i64) as f64) % FS) / FS);
            let ((sx, cx), (mut w, mut u)) = (t.sin_cos(), a0.sin_cos());
            let o = (at * MSG + off) * 2;
            for (l, (x, y)) in self.raw[o..].chunks_exact(2).zip(x[i..stop].iter_mut().zip(&mut y[i..stop])) {
                let (a, d) = (l[0] as f64 * k - self.dc.0, l[1] as f64 * k - self.dc.1);
                (*x, *y) = (a * u - d * w, a * w + d * u);
                (u, w) = (u * cx - w * sx, u * sx + w * cx);
            }
            i = stop;
        }
    }
}

/// Zoomed in: the samples around the middle of the picture alone, at a half to a sixteenth of the rate.
struct Narrow {
    to: f64,
    h: Vec<f64>,
    re: Vec<f64>,
    im: Vec<f64>,
    done: i64,
    x: Vec<f64>,
    y: Vec<f64>,
}

struct Wide {
    p: Plan,
    x: Vec<f64>,
    y: Vec<f64>,
    re: Vec<f64>,
    im: Vec<f64>,
}

/// One line of the picture: `n` columns in dB.
pub struct Line {
    pub q: i64,
    pub db: Vec<f32>,
    /// The noise's level. Nothing in the line is more than 16 dB under it.
    pub noise: f64,
}

/// The picture of one wish: `n` columns of `per` Hz from column `a` (column c is from c * per to (c + 1) * per Hz).
struct Look {
    v: f64,
    per: f64,
    a: i64,
    n: usize,
    size: usize,
    d: usize,
    fs: f64,
    bin: f64,
    looks: i64,
    mix: f64,
    p: Plan,
    re: Vec<f64>,
    im: Vec<f64>,
    te: Vec<f64>,
    ti: Vec<f64>,
    x: Vec<f64>,
    y: Vec<f64>,
    half: Vec<(f64, f64)>,
    mid: f64,
    reach: f64,
    rows: usize,
    moved: Vec<f32>,
    plain: Vec<f32>,
    count: Vec<u8>,
    line: i64,
    look: i64,
    low: Option<Narrow>,
    wide: Wide,
    noise: Option<f64>,
    era: u32,
}
const N1: usize = 1024;

impl Look {
    /// As fine across as it is down, in pixels; 85 ms at most, or a word's pitch and Morse's dots run together.
    fn size(per: f64, v: f64) -> usize { 2f64.powf(((FS * (3.0 / (v * per)).sqrt() * 1.3).log2() + 0.5).floor()).clamp(2048.0, 4096.0) as usize }
    fn new(s: &Samples, v: f64, per: f64, a: i64, n: usize) -> Look {
        let all = Look::size(per, v);
        let (bin, mut d) = (FS / all as f64, 1);
        while d < 16 && all / d > 512 && n as f64 * per < 0.36 * FS / d as f64 {
            d *= 2; // zoomed in: fewer samples hold it all
        }
        let (size, fs) = (all / d, FS / d as f64);
        let reach = size as f64 / 4.0 / fs * v + 1.0;
        let rows = (2.0 * reach).ceil() as usize + 3;
        let mix = (0.05 + 0.22 * (bin / per).log2()).clamp(0.0, 0.5);
        let z = || vec![0.0; size];
        let half = (0..size).map(|i| PI * i as f64 / size as f64).map(|a| (a.cos(), -a.sin())).collect();
        let w = || vec![0.0; N1];
        let mut l = Look {
            v, per, a, n, size, d, fs, bin, looks: (1.6 * bin / per).ceil().clamp(1.0, 8.0) as i64, mix, p: Plan::new(size), re: z(), im: z(), te: z(), ti: z(), x: z(), y: z(),
            half, mid: 0.0, reach, rows, moved: vec![0.0; rows * n], plain: if mix > 0.0 { vec![0.0; rows * size * 2] } else { Vec::new() }, count: vec![0; rows * 2], line: 0, look: 0,
            low: (d > 1).then(|| Look::narrow(s, d, a, n, per)), wide: Wide { p: Plan::new(N1), x: w(), y: w(), re: w(), im: w() }, noise: None, era: s.era,
        };
        l.from_now(s, 0);
        l
    }
    /// The newest line, or `least` if that is later.
    fn from_now(&mut self, s: &Samples, least: i64) {
        self.line = self.now(s).max(least);
        self.look = ((self.line as f64 - self.reach) * self.looks as f64).floor().max(0.0) as i64;
    }
    fn now(&self, s: &Samples) -> i64 { ((s.end as f64 - 1.5 * (self.size * self.d) as f64) / FS * self.v).floor() as i64 }
    fn narrow(s: &Samples, d: usize, a: i64, n: usize, per: f64) -> Narrow {
        let taps = 10 * d;
        let mut h: Vec<f64> = (0..=taps)
            .map(|i| {
                let (t, f) = (i as f64 - taps as f64 / 2.0, 0.5 / d as f64);
                let w = 0.42 + 0.5 * (2.0 * PI * t / taps as f64).cos() + 0.08 * (4.0 * PI * t / taps as f64).cos();
                (if t != 0.0 { (2.0 * PI * f * t).sin() / (PI * t) } else { 2.0 * f }) * w
            })
            .collect();
        let sum: f64 = h.iter().sum();
        h.iter_mut().for_each(|x| *x /= sum);
        let l = KEEP / d;
        Narrow { to: (a as f64 + n as f64 / 2.0) * per, h, re: vec![0.0; l], im: vec![0.0; l], done: Look::first(s, d, taps), x: vec![0.0; MSG + taps], y: vec![0.0; MSG + taps] }
    }
    fn first(s: &Samples, d: usize, taps: usize) -> i64 { (-(KEEP as i64 - s.end).div_euclid(d as i64) + taps as i64).max(0) }
    /// What has come in since, mixed down and filtered.
    fn feed(&mut self, s: &Samples) {
        let d = self.d;
        let Some(w) = &mut self.low else { return };
        let taps = w.h.len() - 1;
        if s.end > KEEP as i64 {
            w.done = w.done.max(Look::first(s, d, taps));
        }
        loop {
            let most = (s.end - 1 - taps as i64 / 2).div_euclid(d as i64);
            let j1 = most.min(w.done + (MSG / d) as i64 - 1);
            if j1 < w.done {
                return;
            }
            let s0 = w.done * d as i64 - taps as i64 / 2;
            let m = (j1 * d as i64 + taps as i64 / 2 - s0 + 1) as usize;
            s.mixed(s0, w.to, &mut w.x[..m], &mut w.y[..m]);
            for j in w.done..=j1 {
                let o = (j - w.done) as usize * d;
                let (mut u, mut v) = (0.0, 0.0);
                for ((x, y), h) in w.x[o..=o + taps].iter().zip(&w.y[o..=o + taps]).zip(&w.h) {
                    u += x * h;
                    v += y * h;
                }
                let at = (j % w.re.len() as i64) as usize;
                (w.re[at], w.im[at]) = (u, v);
            }
            w.done = j1 + 1;
        }
    }
    /// The samples around `c`; half a bin up for every other look, so its bins fall between the last one's.
    fn load(&mut self, s: &Samples, c: i64, half: bool) -> f64 {
        let (n, d) = (self.size, self.d as i64);
        let i0 = c - n as i64 / 2;
        if let Some(w) = &self.low {
            self.mid = w.to;
            for i in 0..n {
                let j = (i0 + i as i64).rem_euclid(w.re.len() as i64) as usize;
                (self.x[i], self.y[i]) = (w.re[j], w.im[j]);
            }
        } else {
            self.mid = s.centre[slot(c.div_euclid(MSG as i64))];
            s.mixed(i0, self.mid, &mut self.x, &mut self.y);
        }
        let have = (0..n).step_by(32).map(|i| (i0 + i as i64) * d).filter(|&at| at >= 0 && s.got[slot(at.div_euclid(MSG as i64))] != 0).count() * 32;
        for i in 0..n {
            let (mut u, mut w) = (self.x[i], self.y[i]);
            if half {
                let (hx, hy) = self.half[i];
                (u, w) = (u * hx - w * hy, u * hy + w * hx);
            }
            let (r, t) = (self.p.rev[i], i as f64 - n as f64 / 2.0);
            (self.re[r], self.im[r], self.te[r], self.ti[r]) = (u, w, u * t, w * t);
        }
        have as f64 / n as f64
    }
    /// One look at sample `c`: each bin's power to the line and the column it came from.
    fn take(&mut self, s: &Samples, c: i64, half: bool) {
        let (n, nf, d) = (self.size, self.size as f64, self.d as f64);
        let c = (c as f64 / d + 0.5).floor();
        let have = self.load(s, c as i64, half);
        if have < 0.3 {
            return;
        }
        self.p.fft(&mut self.re, &mut self.im);
        self.p.fft(&mut self.te, &mut self.ti);
        let (re, im, te, ti) = (&self.re[..n], &self.im[..n], &self.te[..n], &self.ti[..n]);
        let part = if half { 0.5 } else { 0.0 };
        let g = self.bin / self.per / (nf * 0.375) / self.looks as f64 / have * d;
        let (x0, kx) = (self.mid / self.per - self.a as f64 - 0.5, self.bin / self.per);
        let (y0, ky, far) = (c / self.fs * self.v - 0.5 - self.line as f64, self.v / self.fs, nf / 4.0);
        let e = |col: i64| (col as f64 * self.per - self.mid) / self.bin;
        let (h, m) = (n as i64 / 2, n - 1);
        let (k0, k1) = ((2 - h).max(e(self.a - 2).floor() as i64), (h - 2).min(e(self.a + self.n as i64 + 2).ceil() as i64));
        let (line, rows) = ((y0 + 0.5).floor(), self.rows as i64);
        let at = |row: i64| ((self.line + row) % rows) as usize;
        let plain = (!self.plain.is_empty() && line >= 0.0 && (line as i64) < rows).then(|| at(line as i64));
        if let Some(r) = plain {
            self.count[r * 2 + half as usize] += 1;
        }
        let pg = d / (nf * 0.375) / have;
        for k in k0..=k1 {
            let (i, l, r) = (k as usize & m, (k - 1) as usize & m, (k + 1) as usize & m);
            let (lx, ly, rx, ry) = (re[l], im[l], re[r], im[r]);
            let (hx, hy) = (re[i] / 2.0 - (lx + rx) / 4.0, im[i] / 2.0 - (ly + ry) / 4.0);
            let p = hx * hx + hy * hy;
            if !(p > 1e-24) {
                continue;
            }
            if let Some(r) = plain {
                self.plain[(r * n + i) * 2 + half as usize] += (p * pg) as f32;
            }
            let (tx, ty) = (te[i] / 2.0 - (te[l] + te[r]) / 4.0, ti[i] / 2.0 - (ti[l] + ti[r]) / 4.0);
            let dt = (tx * hx + ty * hy) / p;
            if dt > far || dt < -far {
                continue;
            }
            let y = y0 + dt * ky;
            if !(y > -1.0 && y < rows as f64) {
                continue;
            }
            let x = x0 + (k as f64 + part + ((lx - rx) * hx + (ly - ry) * hy) / (4.0 * p)) * kx;
            if !(x > 0.0 && x < self.n as f64 - 1.0) {
                continue;
            }
            let (cx, cy, e) = (x as usize, y.floor(), p * g);
            let (fx, fy) = (x - cx as f64, y - cy);
            for (cy, w) in [(cy as i64, 1.0 - fy), (cy as i64 + 1, fy)] {
                if (0..rows).contains(&cy) {
                    let o = at(cy) * self.n + cx;
                    self.moved[o] = (self.moved[o] as f64 + e * w * (1.0 - fx)) as f32;
                    self.moved[o + 1] = (self.moved[o + 1] as f64 + e * w * fx) as f32;
                }
            }
        }
    }
    /// The noise of the whole 48 kHz, whatever is asked for: a third of the bins are under it by 3.7 dB.
    fn measure(&mut self, s: &Samples, at: i64) {
        let from = at - N1 as i64 / 2;
        if from < 0 {
            return;
        }
        let l: Vec<u8> = (from.div_euclid(MSG as i64)..=(from + N1 as i64 - 1).div_euclid(MSG as i64)).map(|j| s.got[slot(j)]).collect();
        if l.contains(&0) || (l.contains(&2) && self.noise.is_some()) {
            return; // a hole is no quiet band, and what mend() put there has less noise than the band
        }
        let w = &mut self.wide;
        s.mixed(from, s.centre[slot(at.div_euclid(MSG as i64))], &mut w.x, &mut w.y);
        for i in 0..N1 {
            (w.re[w.p.rev[i]], w.im[w.p.rev[i]]) = (w.x[i], w.y[i]);
        }
        w.p.fft(&mut w.re, &mut w.im);
        let (mut h, mut c, mut q, mut i) = ([0u32; 256], 0u32, 0, 0);
        for j in 0..N1 {
            if (j as f64 - N1 as f64 / 2.0).abs() < N1 as f64 * 0.05 {
                continue;
            }
            let (l, r) = ((j + N1 - 1) % N1, (j + 1) % N1);
            let (a, b) = (w.re[j] / 2.0 - (w.re[l] + w.re[r]) / 4.0, w.im[j] / 2.0 - (w.im[l] + w.im[r]) / 4.0);
            let e = 10.0 * ((a * a + b * b) / (N1 as f64 * 0.375) + 1e-20).log10();
            h[(e + 200.0).clamp(0.0, 255.0) as usize] += 1;
            c += 1;
        }
        while i < 255 {
            q += h[i];
            if q as f64 >= c as f64 * 0.35 {
                break;
            }
            i += 1;
        }
        let v = i as f64 + 0.5 - 200.0 + 3.7;
        self.noise = Some(self.noise.map_or(v, |n| n + (v - n) * if (v - n).abs() > 8.0 { 0.3 } else { 0.015 }));
    }
    /// The line that is done, and its place made empty for another.
    fn send(&mut self) -> Line {
        let noise = self.noise.unwrap_or(0.0);
        let low = 10f64.powf((noise - 16.0) / 10.0);
        let y = (self.line % self.rows as i64) as usize;
        let (o, n2) = (y * self.n, self.size * 2);
        let moved = &mut self.moved[o..o + self.n];
        let mut db = Vec::with_capacity(self.n);
        if self.mix > 0.0 {
            // zoomed in: half of it the plain look, so a line has a soft edge and the noise stays a grain
            let p = &self.plain[y * n2..(y + 1) * n2];
            let (n0, n1) = (self.count[y * 2], self.count[y * 2 + 1]);
            let (c0, c1) = (1.0 / n0.max(1) as f64, 1.0 / n1.max(1) as f64);
            let g = |j: i64| {
                let j = j as usize & (n2 - 1);
                match (n0, n1) {
                    (0, _) => p[j | 1] as f64 * c1,
                    (_, 0) => p[j & !1] as f64 * c0,
                    _ => p[j] as f64 * if j & 1 == 1 { c1 } else { c0 },
                }
            };
            let of = self.low.as_ref().map_or(self.mid, |l| l.to);
            let (x0, dp) = (((self.a as f64 + 0.5) * self.per - of) / self.bin * 2.0, self.per / self.bin * 2.0);
            for (i, e1) in moved.iter().enumerate() {
                let x = x0 + i as f64 * dp;
                let j = x.floor();
                let (t, j) = (x - j, j as i64);
                let u = 1.0 - t;
                let e = (u * u * u * g(j - 1) + (3.0 * t * t * t - 6.0 * t * t + 4.0) * g(j) + (3.0 * u * u * u - 6.0 * u * u + 4.0) * g(j + 1) + t * t * t * g(j + 2)) / 6.0;
                let e = e.max(low);
                let m = (*e1 as f64).max(e * 0.03);
                db.push((10.0 * (e.log10() * self.mix + m.log10() * (1.0 - self.mix))) as f32);
            }
            self.plain[y * n2..(y + 1) * n2].fill(0.0);
            self.count[y * 2..y * 2 + 2].fill(0);
        } else {
            db.extend(moved.iter().map(|e| (10.0 * (*e as f64).max(low).log10()) as f32));
        }
        moved.fill(0.0);
        Line { q: self.line, db, noise }
    }
    fn run(&mut self, s: &Samples, out: &mut dyn FnMut(Line)) {
        if s.end == 0 {
            return;
        }
        let m = self.looks;
        let (gap, n) = (FS / self.v / m as f64, (self.size * self.d) as i64);
        let room = if self.d > 1 { 6 * self.d as i64 } else { 0 };
        let anew = self.era != s.era;
        // A second behind (it stood still, or the processor is too slow): on from now, or the rows show what is long over.
        if anew || (self.now(s) - self.line) as f64 > self.v {
            self.era = s.era;
            self.moved.fill(0.0);
            self.plain.fill(0.0);
            self.count.fill(0);
            self.from_now(s, 0);
            if let (true, Some(w)) = (anew, &mut self.low) {
                w.done = 0;
            }
        }
        self.feed(s);
        loop {
            let c = ((self.look as f64 + 0.5) * gap + 0.5).floor() as i64;
            if c + n / 2 + room > s.end {
                return;
            }
            if self.look % m == 0 {
                self.measure(s, c);
            }
            self.take(s, c, self.look % 2 == 1);
            self.look += 1;
            while self.look as f64 / m as f64 >= self.line as f64 + 1.0 + self.reach {
                let l = self.send();
                out(l);
                self.line += 1;
            }
        }
    }
}

/// Where a row's levels stand in its bytes. It holds from row to row, so that no picture flickers: it moves only when a
/// value would be cut off, or when the noise has gone far from it.
#[derive(Default)]
struct Scale {
    low: f32,
    step: u8,
    calm: u32,
}
const STEPS: [u8; 4] = [5, 6, 8, 10];
impl Scale {
    fn db(&self) -> f32 { self.step as f32 / 10.0 }
    fn hold(&mut self, lo: f32, hi: f32) {
        let want = |low: f32| *STEPS.iter().find(|s| low + **s as f32 * 25.5 >= hi + 6.0).unwrap_or(&10);
        self.calm = if self.step != 0 && want(self.low) < self.step { self.calm + 1 } else { 0 };
        if self.step == 0 || lo < self.low || lo > self.low + 35.0 || hi > self.low + self.db() * 255.0 || self.calm > 300 {
            if self.step == 0 || lo < self.low || lo > self.low + 35.0 {
                self.low = ((lo - 10.0) / 10.0).floor() * 10.0;
            }
            (self.step, self.calm) = (want(self.low), 0);
        }
    }
}

struct Picture {
    wish: Wish,
    look: Look,
    /// Columns a point.
    each: usize,
    middle: f64,
    scale: Scale,
}
impl Picture {
    fn look(s: &Samples, w: &Wish) -> (Look, usize) {
        let span = if w.span == 0 { SPAN } else { w.span } as f64;
        let centre = if w.centre == 0 { s.middle() } else { w.centre as f64 };
        let n = w.points.max(POINTS_LEAST) as usize;
        let each = (span / n as f64 / WIDE).ceil().max(1.0) as usize;
        let per = span / (n * each) as f64;
        (Look::new(s, w.rate as f64, per, ((centre - span / 2.0) / per).round() as i64, n * each), each)
    }
}

/// The rows of every wish, from the same samples.
pub struct Maker {
    s: Samples,
    l: Vec<Picture>,
    came: Option<Instant>,
}
impl Default for Maker {
    fn default() -> Self { Maker { s: Samples::new(), l: Vec::new(), came: None } }
}
impl Maker {
    /// One IQ message's payload, come at `now`, and the SPECTRUM payloads that it completes.
    pub fn iq(&mut self, wishes: &[Wish], p: &[u8], now: Instant, out: &mut dyn FnMut(&Wish, Vec<u8>)) {
        if self.came.map_or(false, |a| now.saturating_duration_since(a) > Duration::from_secs(1)) {
            self.s.reset();
        }
        if !self.s.iq(p) {
            return;
        }
        self.came = Some(now);
        self.l.retain(|x| wishes.contains(&x.wish));
        for w in wishes {
            if !self.l.iter().any(|x| x.wish == *w) {
                let (look, each) = Picture::look(&self.s, w);
                self.l.push(Picture { wish: *w, look, each, middle: self.s.middle(), scale: Scale::default() });
            }
        }
        for x in &mut self.l {
            if x.wish.centre == 0 && x.middle != self.s.middle() {
                let (noise, line) = (x.look.noise, x.look.line);
                (x.look, x.middle) = (Picture::look(&self.s, &x.wish).0, self.s.middle());
                x.look.noise = noise;
                x.look.from_now(&self.s, line);
            }
            let (wish, each, scale) = (x.wish, x.each, &mut x.scale);
            let (a, n, per) = (x.look.a as f64, x.look.n as f64, x.look.per);
            x.look.run(&self.s, &mut |l| {
                let points: Vec<f32> = l.db.chunks_exact(each).map(|c| c.iter().copied().fold(f32::MIN, f32::max)).collect();
                scale.hold(l.noise as f32 - 16.0, points.iter().copied().fold(f32::MIN, f32::max));
                let mut p = (l.q as u16).to_le_bytes().to_vec();
                p.extend((((a + n / 2.0) * per).round() as u32).to_le_bytes());
                p.extend(((n * per).round() as u32).to_le_bytes());
                p.extend(((scale.low * 10.0).round() as i16).to_le_bytes());
                p.push(scale.step);
                p.extend((points.len() as u16).to_le_bytes());
                p.extend(points.iter().map(|v| ((v - scale.low) / scale.db()).round().clamp(0.0, 255.0) as u8));
                out(&wish, p);
            });
        }
    }
}

#[derive(Default)]
struct Queue {
    messages: VecDeque<(Instant, Vec<u8>)>,
    wishes: Vec<Wish>,
    over: bool,
}
/// The samples on their way to the thread. The hub only puts them here.
#[derive(Default)]
pub struct Rows(Mutex<Queue>, Condvar);
impl Rows {
    /// With its thread, which ends with the hub.
    pub fn start(hub: Weak<Hub>) -> Arc<Rows> {
        let r = Arc::new(Rows::default());
        let its = r.clone();
        let _ = std::thread::Builder::new().name("rows".into()).spawn(move || {
            let mut m = Maker::default();
            while its.turn(&mut m, &|w, p| hub.upgrade().map_or((), |h| h.fine_row(w, p)), true) {}
        });
        r
    }
    pub fn wishes(&self, mut l: Vec<Wish>) {
        l.sort_by_key(|w| (w.points, w.rate, w.centre, w.span));
        l.dedup();
        let mut g = lock(&self.0);
        if l.is_empty() {
            g.messages.clear();
        }
        g.wishes = l;
    }
    pub fn put(&self, now: Instant, p: &[u8]) {
        let mut g = lock(&self.0);
        if g.wishes.is_empty() {
            return;
        }
        if g.messages.len() >= WAITING {
            g.messages.pop_front();
        }
        g.messages.push_back((now, p.to_vec()));
        self.1.notify_one();
    }
    pub fn end(&self) {
        lock(&self.0).over = true;
        self.1.notify_one();
    }
    /// Works on what waits. False: it is over.
    pub(crate) fn turn(&self, m: &mut Maker, out: &dyn Fn(&Wish, Vec<u8>), wait: bool) -> bool {
        let (l, wishes) = {
            let mut g = lock(&self.0);
            while wait && g.messages.is_empty() && !g.over {
                g = self.1.wait(g).unwrap_or_else(|e| e.into_inner());
            }
            if g.over {
                return false;
            }
            (std::mem::take(&mut g.messages), g.wishes.clone())
        };
        for (at, p) in l {
            m.iq(&wishes, &p, at, &mut |w, p| out(w, p));
        }
        true
    }
}

#[cfg(test)]
#[path = "fine_tests.rs"]
mod tests;

use super::*;
use crate::hub::{frame, t, Clock, Decoder, Delivery, Frame, Hub, Level, Role, HEADER, ROW_MAX};

const MIDDLE: u32 = 7_100_000;

/// `n` IQ payloads: noise, a steady carrier, one that is keyed, one that slides, and now and then a message lost.
fn band(n: usize, lost: &[usize]) -> Vec<Vec<u8>> {
    let mut seed = 1u32;
    let mut noise = move || {
        let mut s = 0.0;
        for _ in 0..4 {
            seed = seed.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
            s += (seed >> 8) as f64 / (1u32 << 24) as f64 - 0.5;
        }
        s * 0.002
    };
    let mut out = Vec::new();
    for m in 0..n {
        let mut p = (m as u16).to_le_bytes().to_vec();
        p.extend([1, 0]);
        p.extend(MIDDLE.to_le_bytes());
        p.extend([3; 7]);
        p.push(0);
        for i in 0..MSG {
            let at = (m * MSG + i) as f64 / FS;
            let on = if (at * 12.0) as i64 % 2 == 0 { 0.02 } else { 0.0 };
            let l = [(0.05, 2.0 * PI * -9000.3 * at), (on, 2.0 * PI * 5123.0 * at), (0.004, 2.0 * PI * (12_000.0 * at + 150.0 * at * at))];
            for v in [l.iter().map(|x| x.0 * x.1.cos()).sum::<f64>() + noise() + 0.001, l.iter().map(|x| x.0 * x.1.sin()).sum::<f64>() + noise()] {
                p.extend(((v * 32768.0 * 8.0).round().clamp(-32768.0, 32767.0) as i16).to_le_bytes());
            }
        }
        if !lost.contains(&m) {
            out.push(p);
        }
    }
    out
}
fn wish(points: u16, centre: u32, span: u32) -> Wish { Wish { rate: 15, points, centre, span } }

/// The rows of `l` with the page's own lines beside them: the most any point is away, and how many lines.
fn beside(l: &[Vec<u8>], w: &Wish, name: &str) -> (f32, usize) {
    let dir = std::env::temp_dir().join(format!("openpmr-fine-{}-{name}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let mut s = Samples::new();
    let (mut mine, mut look) = (Vec::new(), None);
    for p in l {
        s.iq(p);
        look.get_or_insert_with(|| Picture::look(&s, w).0).run(&s, &mut |x| mine.push(x));
    }
    let k = look.unwrap();
    std::fs::write(dir.join("iq"), l.concat()).unwrap();
    let js = concat!(env!("CARGO_MANIFEST_DIR"), "/tests/fine_lines.js");
    let done = std::process::Command::new("node").args([js.into(), dir.join("iq"), dir.join("lines")]).args([k.per.to_string(), k.a.to_string(), k.n.to_string(), k.v.to_string()]).output().expect("node");
    assert!(done.status.success(), "{}", String::from_utf8_lossy(&done.stderr));
    let theirs = std::fs::read(dir.join("lines")).unwrap();
    std::fs::remove_dir_all(&dir).unwrap();
    let theirs: Vec<&[u8]> = theirs.chunks_exact(16 + 4 * k.n).collect();
    assert_eq!(theirs.len(), mine.len());
    let mut most = 0f32;
    for (a, b) in mine.iter().zip(&theirs) {
        assert_eq!(a.q as f64, f64::from_le_bytes(b[..8].try_into().unwrap()));
        most = most.max((a.noise - f64::from_le_bytes(b[8..16].try_into().unwrap())).abs() as f32);
        for (x, y) in a.db.iter().zip(b[16..].chunks_exact(4)) {
            most = most.max((x - f32::from_le_bytes(y.try_into().unwrap())).abs());
        }
    }
    (most, mine.len())
}

/// The stated bound: a tenth of a dB, a fifth of a row's own step.
#[test]
fn a_row_is_the_line_the_page_draws() {
    let l = band(500, &[200, 201, 300, 301, 302, 303, 304, 305, 306, 307, 308]);
    for (name, w) in [("whole", wish(1400, 0, 0)), ("most", wish(4096, 0, 0)), ("part", wish(1400, MIDDLE + 5000, 6000)), ("little", wish(900, MIDDLE - 9000, 500))] {
        let (most, lines) = beside(&l, &w, name);
        println!("{name}: {lines} lines, at most {most:.4} dB apart");
        assert!(lines > 25 && most < 0.1, "{name}: {lines} lines, {most} dB");
    }
}

fn rows(l: &[Vec<u8>], w: Wish) -> Vec<Vec<u8>> {
    let (mut m, mut out, t0) = (Maker::default(), Vec::new(), Instant::now());
    for (i, p) in l.iter().enumerate() {
        m.iq(&[w], p, t0 + Duration::from_micros(4667 * i as u64), &mut |_, p| out.push(p));
    }
    out
}
fn u32le(p: &[u8], i: usize) -> u32 { u32::from_le_bytes(p[i..i + 4].try_into().unwrap()) }
fn top(p: &[u8]) -> f64 {
    let l = &p[HEAD..];
    let i = (0..l.len()).max_by_key(|&i| l[i]).unwrap();
    u32le(p, 2) as f64 - u32le(p, 6) as f64 / 2.0 + (i as f64 + 0.5) * u32le(p, 6) as f64 / l.len() as f64
}

#[test]
fn a_row_has_the_points_asked_for_and_says_where_it_is() {
    let l = band(500, &[]);
    for (w, span) in [(wish(1400, 0, 0), 48_000), (wish(4096, 0, 0), 48_000), (wish(600, 0, 0), 48_000), (wish(940, MIDDLE - 9000, 3000), 3000), (wish(8, MIDDLE - 9000, 24_000), 24_000)] {
        let r = rows(&l, w);
        assert!((30..=36).contains(&r.len()), "{} rows", r.len());
        for (i, p) in r.iter().enumerate() {
            assert_eq!(u16::from_le_bytes([p[13], p[14]]), w.points);
            assert_eq!(p.len(), HEAD + w.points as usize);
            assert_eq!(u32le(p, 6), span);
            assert_eq!(p[..2], ((u16::from_le_bytes([r[0][0], r[0][1]]) as usize + i) as u16).to_le_bytes());
            assert_eq!(p[10..13], r[0][10..13], "the scale stays");
        }
        let wide = span as f64 / w.points as f64;
        assert!((top(r.last().unwrap()) - (MIDDLE as f64 - 9000.3)).abs() <= wide.max(35.0), "{w:?}: {}", top(r.last().unwrap()));
    }
}

/// Of the columns in a wide point the strongest counts: eight points over 24 kHz show the carrier as high as 512 do.
#[test]
fn a_wide_point_holds_the_strongest() {
    let l = band(500, &[]);
    let high = |points: u16| {
        let r = rows(&l, wish(points, MIDDLE - 9000, 24_000));
        let p = r.last().unwrap();
        i16::from_le_bytes([p[10], p[11]]) as f64 / 10.0 + p[12] as f64 / 10.0 * *p[HEAD..].iter().max().unwrap() as f64
    };
    assert!((high(8) - high(512)).abs() <= 1.0, "{} and {} dB", high(8), high(512));
}

#[test]
fn the_scale_moves_only_when_it_must() {
    let mut s = Scale::default();
    s.hold(-120.0, -60.0);
    assert_eq!((s.low, s.step), (-130.0, 5));
    for (lo, hi) in [(-129.0, -4.0), (-96.0, -60.0)] {
        s.hold(lo, hi);
        assert_eq!((s.low, s.step), (-130.0, 5));
    }
    s.hold(-120.0, 0.0); // it would be cut off
    assert_eq!((s.low, s.step), (-130.0, 6));
    s.hold(-120.0, -60.0);
    assert_eq!(s.step, 6);
    (0..301).for_each(|_| s.hold(-120.0, -60.0));
    assert_eq!(s.step, 5);
    s.hold(-131.0, -60.0);
    assert_eq!(s.low, -150.0);
}

#[test]
fn a_wish_is_read_checked_and_joined() {
    assert_eq!(Wish::read(&[3, 15, 0x78, 5]), Some(wish(1400, 0, 0)));
    assert_eq!(Wish::read(&[3, 15, 0xFF, 0xFF]).unwrap().points, POINTS);
    let w = wish(1400, MIDDLE, 6000);
    assert_eq!(Wish::read(&w.bytes()), Some(w));
    assert!(Wish::right(&w.bytes()) && w.fine() && !wish(512, 0, 0).fine());
    let cut = w.bytes()[..11].to_vec();
    for no in [vec![3, 15, 0x78, 5], cut, wish(7, MIDDLE, 6000).bytes(), wish(4097, MIDDLE, 6000).bytes(), wish(100, MIDDLE, 499).bytes(), wish(100, MIDDLE, 48_001).bytes(), Wish { rate: 31, ..w }.bytes()] {
        assert!(!Wish::right(&no), "{no:?}");
    }
    assert_eq!(w.with(&wish(256, 0, 0)), wish(4096, 0, 0));
    assert_eq!(wish(500, MIDDLE - 1000, 1000).with(&wish(500, MIDDLE + 1000, 1000)), wish(1500, MIDDLE, 3000));
}

#[test]
fn a_row_is_cut_to_what_each_asked_for() {
    let mut p = vec![7, 0];
    p.extend(MIDDLE.to_le_bytes());
    p.extend(48_000u32.to_le_bytes());
    p.extend([0, 0, 5]);
    p.extend(1000u16.to_le_bytes());
    p.extend((0..1000).map(|i| (i % 250) as u8));
    assert_eq!(fit(&p, &wish(1400, 0, 0)).unwrap(), p);
    let r = fit(&p, &wish(100, 0, 0)).unwrap();
    assert_eq!((r.len(), u32le(&r, 2), u32le(&r, 6), r[HEAD], r[HEAD + 99]), (HEAD + 100, MIDDLE, 48_000, 9, 249));
    let r = fit(&p, &wish(100, MIDDLE + 12_000, 4800)).unwrap();
    assert_eq!((r.len(), u32le(&r, 2), u32le(&r, 6), r[HEAD]), (HEAD + 100, MIDDLE + 12_000, 4800, 200));
    assert_eq!(fit(&p[..200], &wish(100, 0, 0)), None);
}

// ---- in the hub, by a made-up clock

struct Fake {
    hub: Arc<Hub>,
    to: Arc<Mutex<Vec<Frame>>>,
    at: Arc<Mutex<Instant>>,
}
type Ear = Arc<Mutex<Vec<Frame>>>;
fn sink() -> (Ear, crate::hub::Sink) {
    let (e, d) = (Ear::default(), Mutex::new(Decoder::long()));
    let l = e.clone();
    let s = Box::new(move |x| {
        if let Delivery::Bytes(b) = x {
            lock(&l).extend(lock(&d).feed(&b, Instant::now()));
        }
        true
    });
    (e, s)
}
impl Fake {
    /// A radio whose HELLO_ACK has the I/Q's bit or not.
    fn new(iq: bool) -> (Fake, u32, Ear) {
        let (to, at) = (Ear::default(), Arc::new(Mutex::new(Instant::now())));
        let (l, d, a) = (to.clone(), Mutex::new(Decoder::default()), at.clone());
        let clock: Clock = Arc::new(move || *lock(&a));
        let write = Box::new(move |b: &[u8]| {
            lock(&l).extend(lock(&d).feed(b, Instant::now()));
            true
        });
        let hub = Hub::new(write, clock, Box::new(crate::hub::allow_all));
        let (ear, s) = sink();
        let page = hub.attach(Role::Local, s);
        let f = Fake { hub, to, at };
        f.says(page, t::HELLO, &[1, 6, 0, 4]);
        let mut ack = vec![0u8; 12];
        ack.extend([0, if iq { 2 } else { 0 }, 0, 0]);
        f.radio(t::HELLO_ACK, lock(&f.to).last().unwrap().seq, &ack);
        lock(&f.to).clear();
        (f, page, ear)
    }
    fn says(&self, id: u32, ty: u8, p: &[u8]) { self.numbered(id, ty, 1, p) }
    fn numbered(&self, id: u32, ty: u8, seq: u8, p: &[u8]) { self.hub.from_client(id, &frame(ty, seq, p)); }
    fn radio(&self, ty: u8, seq: u8, p: &[u8]) { self.hub.from_radio(&frame(ty, seq, p)) }
    fn wait(&self, ms: u64) {
        *lock(&self.at) += Duration::from_millis(ms);
        self.hub.tick();
    }
    /// What the radio was asked for since, of the streams; each is answered as the radio does.
    fn asked(&self) -> Vec<Vec<u8>> {
        let l: Vec<Frame> = lock(&self.to).drain(..).filter(|f| f.ty == t::SUBSCRIBE).collect();
        l.iter().for_each(|f| self.radio(t::SUBSCRIBED, f.seq, &f.payload));
        l.into_iter().map(|f| f.payload).collect()
    }
}
fn heard(e: &Ear, ty: u8) -> Vec<Frame> {
    let mut g = lock(e);
    let (a, b) = g.drain(..).partition(|f| f.ty == ty);
    *g = b;
    a
}
/// A row of the radio's own, 512 points.
fn own() -> Vec<u8> {
    let mut p = vec![0; HEAD + 512];
    p[14] = 2;
    p
}

#[test]
fn the_hub_reads_the_iq_only_while_somebody_asks_for_more() {
    let (f, page, ear) = Fake::new(true);
    f.says(page, t::SUBSCRIBE, &[3, 10, 0, 2]);
    assert_eq!(f.asked(), [[3, 10, 0, 2]], "512 points are the radio's own");
    let (a, sa) = sink();
    let (b, sb) = sink();
    let (ia, ib) = (f.hub.attach_remote(Level::Listen, sa), f.hub.attach_remote(Level::Listen, sb));
    f.asked();
    let w = wish(1400, MIDDLE, 6000);
    f.numbered(ia, t::SUBSCRIBE, 1, &w.bytes());
    f.numbered(ib, t::SUBSCRIBE, 1, &w.bytes());
    assert_eq!(f.asked(), [[7, 1, 0, 0]], "once for both, and nothing of the zoom reaches the radio");
    assert_eq!(heard(&a, t::SUBSCRIBED).iter().find(|f| f.payload[0] == 3).unwrap().payload, [3, 15, 0x78, 5]);
    f.radio(t::IQ, 0, &band(1, &[])[0]);
    assert!(heard(&ear, t::IQ).is_empty() && heard(&a, t::IQ).is_empty(), "nobody asked for the I/Q itself");
    f.hub.fine_row(&w, own());
    f.radio(t::SPECTRUM, 0, &own());
    assert_eq!([&a, &b, &ear].map(|e| heard(e, t::SPECTRUM).len()), [1, 1, 1], "a fine one or the radio's own, not both");
    f.wait(1100);
    f.radio(t::SPECTRUM, 0, &own());
    assert_eq!(heard(&a, t::SPECTRUM).len(), 1, "no fine one came for a second: the radio's own");
    let wrong = Wish { points: 5000, ..w };
    f.numbered(ia, t::SUBSCRIBE, 2, &wrong.bytes());
    assert_eq!(heard(&a, t::ERROR).pop().unwrap().payload, [15, t::SUBSCRIBE, 2, 2]);
    f.hub.detach(ia);
    f.wait(5000);
    assert!(!f.asked().contains(&vec![7, 0, 0, 0]), "the other one still reads");
    f.numbered(ib, t::SUBSCRIBE, 2, &[3, 0, 0, 0]);
    f.wait(1900);
    assert!(!f.asked().contains(&vec![7, 0, 0, 0]));
    f.wait(200);
    assert!(f.asked().contains(&vec![7, 0, 0, 0]), "two seconds after the last one");
}

#[test]
fn the_pages_own_iq_and_the_hubs_do_not_end_each_other() {
    let (f, page, ear) = Fake::new(true);
    f.says(page, t::SUBSCRIBE, &[7, 1, 0, 0]);
    let (_a, s) = sink();
    let id = f.hub.attach_remote(Level::Listen, s);
    f.numbered(id, t::SUBSCRIBE, 1, &[3, 15, 0, 8]);
    f.asked();
    f.radio(t::IQ, 0, &band(1, &[])[0]);
    assert_eq!(heard(&ear, t::IQ).len(), 1);
    f.says(page, t::SUBSCRIBE, &[7, 0, 0, 0]);
    assert!(f.asked().is_empty(), "the hub reads on");
    assert_eq!(heard(&ear, t::SUBSCRIBED).last().unwrap().payload, [7, 0, 0, 0]);
    f.says(page, t::SUBSCRIBE, &[7, 1, 0, 0]);
    f.asked();
    f.hub.detach(id);
    f.wait(2100);
    f.wait(2100);
    assert!(!f.asked().contains(&vec![7, 0, 0, 0]), "the page reads on");
}

#[test]
fn a_radio_without_the_iq_gives_its_own_rows() {
    for has in [false, true] {
        let (f, page, ear) = Fake::new(has);
        f.says(page, t::SUBSCRIBE, &[3, 15, 0, 8]);
        if has {
            let q = lock(&f.to).iter().find(|f| f.payload.starts_with(&[7])).unwrap().seq;
            f.radio(t::ERROR, q, &[3, t::SUBSCRIBE, q, 0]);
            assert!(heard(&ear, t::ERROR).is_empty(), "the hub's own question");
            lock(&f.to).retain(|f| f.payload[0] != 7);
        }
        assert_eq!(f.asked(), [[3, 15, 0, 2]]);
        assert_eq!(heard(&ear, t::SUBSCRIBED).last().unwrap().payload, [3, 15, 0, 2]);
        f.wait(20_000);
        assert!(f.asked().is_empty());
        f.radio(t::SPECTRUM, 0, &own());
        assert_eq!(heard(&ear, t::SPECTRUM).len(), 1);
    }
}

#[test]
fn a_long_row_goes_through_whole_and_only_where_it_is_expected() {
    let b = frame(t::SPECTRUM, 1, &vec![5; ROW_MAX]);
    assert_eq!(Decoder::long().feed(&b, Instant::now()).pop().unwrap().payload.len(), ROW_MAX);
    assert!(Decoder::default().feed(&b, Instant::now()).is_empty());
    assert_eq!(frame(t::STATE, 1, &vec![5; ROW_MAX]).len(), 1024 + HEADER + 2);
}

/// Through the thread, as in the app. It pushes samples until a row comes; a minute is the cap, not the pace.
#[test]
fn a_row_comes_through_the_thread() {
    let (f, page, ear) = Fake::new(true);
    f.says(page, t::SUBSCRIBE, &[3, 15, 0x78, 5]);
    let (l, t0, mut m) = (band(200, &[]), Instant::now(), 0u16);
    loop {
        let mut p = l[m as usize % l.len()].clone();
        p[..2].copy_from_slice(&m.to_le_bytes());
        f.radio(t::IQ, 0, &p);
        m = m.wrapping_add(1);
        std::thread::yield_now();
        if let Some(r) = heard(&ear, t::SPECTRUM).first() {
            return assert_eq!((r.payload.len(), &r.payload[13..15]), (HEAD + 1400, &[0x78, 5][..]));
        }
        assert!(t0.elapsed() < Duration::from_secs(60), "no row from {m} messages");
    }
}

/// What it costs, and what a packing would save: `OPENPMR_IQ=band.cf32 cargo test --release fine -- --ignored --nocapture`
/// (tools/record-iq.py makes such a file; without one, the made-up band).
#[test]
#[ignore]
fn what_it_costs() {
    let l = match std::env::var("OPENPMR_IQ") {
        Err(_) => band(2140, &[]),
        Ok(f) => std::fs::read(f).unwrap().chunks_exact(MSG * 8).enumerate().map(|(m, b)| {
            let mut p = (m as u16).to_le_bytes().to_vec();
            p.extend([1, 0]);
            p.extend(MIDDLE.to_le_bytes());
            p.extend([3; 7]);
            p.push(0);
            p.extend(b.chunks_exact(4).flat_map(|x| ((f32::from_le_bytes(x.try_into().unwrap()) * 32768.0 * 8.0).round() as i16).to_le_bytes()));
            p
        }).collect(),
    };
    let secs = l.len() as f64 * MSG as f64 / FS;
    for points in [1400, 2048, 4096] {
        let t = Instant::now();
        let r = rows(&l, wish(points, 0, 0));
        let ms = t.elapsed().as_secs_f64() * 1000.0;
        let bits = |l: &mut dyn Iterator<Item = u8>| {
            let (mut h, mut n) = ([0f64; 256], 0.0);
            l.for_each(|b| { h[b as usize] += 1.0; n += 1.0; });
            h.iter().filter(|c| **c > 0.0).map(|c| -c / n * (c / n).log2()).sum::<f64>()
        };
        let whole = bits(&mut r.iter().flat_map(|p| p[HEAD..].iter().copied()));
        let down = bits(&mut r.windows(2).flat_map(|w| w[1][HEAD..].iter().zip(&w[0][HEAD..]).map(|(a, b)| a.wrapping_sub(*b)).collect::<Vec<_>>()));
        let along = bits(&mut r.iter().flat_map(|p| p[HEAD..].windows(2).map(|w| w[1].wrapping_sub(w[0])).collect::<Vec<_>>()));
        println!("{points} points: {} rows, {:.2} ms a row, {:.1} % of one processor; {:.0} bytes/s; bits a point at best: as it is {whole:.2}, less the row before {down:.2}, less the point before {along:.2}",
            r.len(), ms / r.len() as f64, ms / 10.0 / secs, r.iter().map(|p| p.len() + 8).sum::<usize>() as f64 / secs);
    }
}

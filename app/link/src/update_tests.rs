use super::*;
use std::sync::{Arc, Mutex};

const MODEL: u8 = 6;

/// A made-up image that the radio could start, for the PMR-171.
fn image(size: usize) -> Vec<u8> {
    let mut b: Vec<u8> = (0..size).map(|i| (i * 7 % 251) as u8).collect();
    b[0..4].copy_from_slice(&0x2408_0000u32.to_le_bytes());
    b[4..8].copy_from_slice(&(BASE + 0x401).to_le_bytes());
    b[0x1C..0x20].copy_from_slice(&0x4D50_4F40u32.to_le_bytes());
    b
}
fn job(b: &[u8]) -> Job {
    Job { size: b.len(), sha256: sha256(b), model: MODEL, release: "new".into(), stock: false, erase: false, ended: false, radio: None }
}
fn radio(caps: &[u32]) -> Radio { Radio { model: MODEL, caps: caps.iter().fold(0, |a, b| a | 1 << b), release: "old".into(), max: 1024 } }
fn folder(name: &str) -> std::path::PathBuf {
    let d = std::env::temp_dir().join(format!("openpmr-update-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&d);
    fs::create_dir_all(&d).unwrap();
    d
}
/// `f` changes the image, and the job says what it is then: only the rule under test can refuse it.
fn with(size: usize, f: impl Fn(&mut Vec<u8>)) -> (Vec<u8>, Job) {
    let mut b = image(size);
    f(&mut b);
    let j = job(&b);
    (b, j)
}

#[test]
fn an_image_is_checked_here_too() {
    let r = radio(&[28]);
    let ok = |b: &(Vec<u8>, Job), r: &Radio| check(&b.0, &b.1, r, &[]);
    let good = with(4096, |_| {});
    assert_eq!(ok(&good, &r), Ok(()));
    let says = |b: &(Vec<u8>, Job), r: &Radio, word: &str| {
        let e = ok(b, r).expect_err(word);
        assert!(e.contains(word), "{e}");
    };
    says(&good, &radio(&[30, 31]), "can't write a new one");
    says(&(good.0[..4064].to_vec(), good.1.clone()), &r, "whole");
    let mut one = good.0.clone();
    one[2000] ^= 1;
    says(&(one, good.1.clone()), &r, "whole");
    says(&with(4090, |_| {}), &r, "size");
    says(&with(MOST + 32, |_| {}), &radio(&[28, 30, 31]), "size");
    says(&with(4096, |b| b[3] = 0x20), &r, "start it");
    says(&with(4096, |b| b[0..4].copy_from_slice(&0x2410_0000u32.to_le_bytes())), &r, "start it");
    says(&with(4096, |b| b[4] = 0), &r, "start it");
    says(&with(4096, |b| b[4..8].copy_from_slice(&(BASE + 4097).to_le_bytes())), &r, "start it");
    says(&with(4096, |b| b[4..8].copy_from_slice(&0x0800_0401u32.to_le_bytes())), &r, "start it"); // sector 0
    says(&with(4096, |b| b[0x1F] = 0), &r, "which model");
    says(&with(4096, |b| b[0x1C] = 0x20), &r, "another model");
    says(&(good.0.clone(), Job { model: 5, ..good.1.clone() }), &r, "another model");
    says(&good, &Radio { model: 5, ..r.clone() }, "another model");
    // past sector 9
    let big = with(NINE + 32, |_| {});
    says(&big, &r, "too big");
    says(&big, &radio(&[28, 31]), "settings and keys");
    assert_eq!(ok(&big, &radio(&[28, 30, 31])), Ok(()));
    assert_eq!(ok(&big, &Radio { release: UPDATER.into(), ..radio(&[28, 31]) }), Ok(()));
    assert_eq!(ok(&with(MOST, |_| {}), &radio(&[28, 30, 31])), Ok(()));
}

#[test]
fn a_stock_file_only_when_it_is_known_and_only_as_stock() {
    let mut raw = image(4100);
    raw[0x1C..0x20].fill(0);
    let sha: &'static str = Box::leak(sha256(&raw).into_boxed_str());
    let known = [Known { model: MODEL, name: "PMR-171 V0", size: 4100, sha256: sha }];
    let mut b = raw.clone();
    b.resize(4128, 0xFF);
    let (r, plain) = (radio(&[28]), job(&b));
    let stock = Job { stock: true, ..plain.clone() };
    assert_eq!(check(&b, &stock, &r, &known), Ok(()));
    assert!(check(&b, &plain, &r, &known).unwrap_err().contains("PMR-171 V0"));
    assert!(check(&b, &stock, &r, &[]).unwrap_err().contains("isn't a stock release"));
    assert!(check(&b, &stock, &Radio { model: 5, ..r.clone() }, &known).unwrap_err().contains("isn't a stock release"));
    b.resize(4160, 0xFF); // longer than the radio's own list has it
    assert!(check(&b, &Job { stock: true, ..job(&b) }, &r, &known).unwrap_err().contains("isn't a stock release"));
    assert!(check(&b, &job(&b), &r, &known).unwrap_err().contains("PMR-171 V0"));
    let ours = image(4096); // an image of ours, called stock
    assert!(check(&ours, &Job { stock: true, ..job(&ours) }, &r, &known).unwrap_err().contains("isn't a stock release"));
}

#[test]
fn pieces_in_order_and_whole_or_nothing() {
    let b = image(1024);
    let j = job(&b);
    let mut k = Taker::default();
    assert!(k.piece(0, &b).is_err());
    let fill = |k: &mut Taker| {
        k.start(j.clone()).unwrap();
        for (n, c) in b.chunks(300).enumerate() {
            k.piece(n as u64, c).unwrap();
        }
    };
    fill(&mut k);
    assert_eq!(k.whole(&j.sha256), Some((j.clone(), b.clone())));
    assert_eq!(k.whole(&j.sha256), None); // once
    fill(&mut k);
    assert_eq!(k.whole(&sha256(b"another")), None);
    fill(&mut k);
    assert!(k.piece(4, &[0]).is_err()); // more than it said
    assert_eq!(k.whole(&j.sha256), None);
    k.start(j.clone()).unwrap();
    k.piece(0, &b[..300]).unwrap();
    assert_eq!(k.whole(&j.sha256), None); // some are missing
    k.start(j.clone()).unwrap();
    k.piece(0, &b[..300]).unwrap();
    assert!(k.piece(2, &b[600..900]).is_err());
    assert!(k.piece(1, &b[300..600]).is_err()); // all of it is gone
    let mut wrong = b.clone();
    wrong[500] ^= 1;
    k.start(j.clone()).unwrap();
    k.piece(0, &wrong).unwrap();
    assert_eq!(k.whole(&j.sha256), None);
    for size in [0, 33, MOST + 32] {
        assert!(k.start(Job { size, ..j.clone() }).is_err());
    }
    assert!(k.start(Job { sha256: "0".repeat(63), ..j.clone() }).is_err());
}

#[test]
fn the_note_and_its_image_or_neither() {
    let d = folder("note");
    let b = image(4096);
    let j = Job { radio: Some("R1".into()), ..job(&b) };
    assert_eq!(kept(&d), None);
    keep(&d, &j, &b).unwrap();
    assert_eq!(kept(&d), Some((j.clone(), b.clone())));
    let mut wrong = b.clone();
    wrong[100] ^= 1;
    fs::write(d.join(IMAGE), &wrong).unwrap();
    assert_eq!(kept(&d), None);
    assert!(!d.join(NOTE).exists());
    keep(&d, &j, &b).unwrap();
    fs::write(d.join(NOTE), b"{\"size\":").unwrap();
    assert_eq!(kept(&d), None);
    assert!(!d.join(IMAGE).exists());
    assert!(keep(&d.join(NOTE).join("x"), &j, &b).is_ok()); // a folder that wasn't there
    fs::write(d.join("file"), b"").unwrap();
    assert!(keep(&d.join("file"), &j, &b).unwrap_err().contains("Nothing was written"));
    let _ = fs::remove_dir_all(&d);
}

#[cfg(target_os = "linux")]
#[test]
fn one_program_writes_at_a_time() {
    let d = folder("lock");
    let first = hold(&d);
    assert!(first.is_some());
    assert!(hold(&d).is_none());
    drop(first);
    assert!(hold(&d).is_some());
    let _ = fs::remove_dir_all(&d);
}

#[test]
fn the_same_radio_under_another_name() {
    let f = |path: &str, serial: Option<&str>| Found {
        path: path.into(), model: "PMR-171".into(), vid: 0x5680, pid: 0x5740, serial: serial.map(Into::into), product: None,
    };
    let (a, b) = (f("/dev/ttyACM0", Some("R1")), f("/dev/ttyACM1", Some("R2")));
    let is = |r: Result<String, String>, p: &str| assert_eq!(r.as_deref(), Ok(p));
    is(place("", None, &[a.clone()]), "/dev/ttyACM0");
    is(place("", Some("R2"), &[a.clone(), b.clone()]), "/dev/ttyACM1");
    is(place("/dev/ttyACM0", Some("R2"), &[a.clone(), b.clone()]), "/dev/ttyACM1");
    assert!(place("", None, &[a.clone(), b.clone()]).unwrap_err().contains("More than one"));
    // another radio, and none: never written to
    assert!(place("", Some("R2"), &[a.clone()]).is_err());
    assert!(place("/dev/ttyACM0", Some("R2"), &[a.clone()]).is_err());
    assert!(place("/dev/not-there", None, &[]).is_err());
    assert!(place("", None, &[]).is_err());
}

#[test]
fn crc_as_zlib_has_it() { assert_eq!(crc32(b"123456789"), 0xCBF4_3926); }

/// The radio's side of a line: it runs its firmware or its writer, follows the writer's order, and dies where it is told to.
struct Fake {
    flash: Vec<u8>,
    next: usize,
    size: usize,
    sha: Vec<u8>,
    state: u8,
    updater: bool,
    release: String,
    begins: usize,
    chunks: usize,
    /// The link goes after so many more chunks; and at the hand-over, as the real one's does.
    cut: Option<usize>,
    refuse: u8,
    /// One chunk is refused for its CRC once.
    noise: Option<usize>,
    /// Frames it got while its new firmware was the stock one.
    stock: bool,
    heard_by_stock: usize,
    lose_end: bool,
    /// It loses the link at each start, and knows nothing of that start after.
    forgets: bool,
    /// Whether it transmits, as its STATE says; None: it doesn't answer that.
    sends: Option<bool>,
    /// The link goes, so many times, as it is asked that.
    cut_asked: usize,
}
impl Fake {
    fn new() -> Fake {
        Fake { flash: vec![0xFF; MOST], next: 0, size: 0, sha: vec![0; 32], state: st::IDLE, updater: false, release: "old".into(), begins: 0,
            chunks: 0, cut: None, refuse: 0, noise: None, stock: false, heard_by_stock: 0, lose_end: false, forgets: false, sends: Some(false), cut_asked: 0 }
    }
    fn status(&self, sha: &[u8]) -> (u8, Vec<u8>) {
        let mut p = vec![self.state, self.refuse];
        p.extend_from_slice(&(self.next as u32).to_le_bytes());
        p.extend_from_slice(&(self.size as u32).to_le_bytes());
        p.extend_from_slice(sha);
        p.extend_from_slice(&[1, 1, 0, 0]);
        (UPDATE_STATE, p)
    }
    /// Its answers, and whether the link goes with them.
    fn take(&mut self, f: &Frame) -> (Vec<(u8, Vec<u8>)>, bool) {
        let p = &f.payload[..];
        if self.stock {
            self.heard_by_stock += 1;
            return (vec![], false);
        }
        match f.ty {
            t::HELLO => {
                let name = if self.updater { UPDATER } else { &self.release };
                let mut a = vec![1, 6, 0, 4, MODEL, 0];
                a.extend_from_slice(&(1u32 << 28 | 1 << 31).to_le_bytes());
                a.extend_from_slice(&[0, name.len() as u8]);
                a.extend_from_slice(name.as_bytes());
                let mut said = vec![(t::HELLO_ACK, a)];
                if self.updater {
                    said.push(self.status(&self.sha.clone())); // the writer says it unasked (fwprog.c, on_hello)
                }
                (said, false)
            }
            t::CONTROL => (vec![(t::ACCESS, vec![CONTROL, 0])], false),
            t::STATE_GET if self.cut_asked > 0 => {
                self.cut_asked -= 1;
                (vec![], true)
            }
            t::STATE_GET => (self.sends.map(|on| (t::STATE, [&[0; 9][..], &[on as u8, 0, 0, 0, 0, 0]].concat())).into_iter().collect(), false),
            t::UPDATE_GET if p.len() == 4 => {
                let sha = ring::digest::digest(&ring::digest::SHA256, &self.flash[..u32le(p, 0) as usize]);
                self.size = u32le(p, 0) as usize;
                (vec![self.status(sha.as_ref())], false)
            }
            t::UPDATE_GET => (vec![self.status(&self.sha.clone())], false),
            t::UPDATE_BEGIN => {
                self.begins += 1;
                if self.forgets {
                    return (vec![], true);
                }
                if self.refuse != 0 {
                    self.state = st::REFUSED;
                    return (vec![self.status(&[0; 32])], false);
                }
                (self.size, self.sha, self.next) = (u32le(p, 0) as usize, p[4..36].to_vec(), 0);
                let first = !self.updater;
                self.updater = true;
                self.flash.fill(0xFF);
                self.state = if first { st::CONFIRM } else { st::ERASING };
                let a = self.status(&self.sha.clone());
                self.state = st::RECEIVING;
                (vec![a, if first { (t::PONG, vec![]) } else { self.status(&self.sha.clone()) }], first)
            }
            t::UPDATE_CHUNK => {
                if self.cut == Some(0) {
                    self.cut = None;
                    self.state = st::WAITING;
                    return (vec![], true);
                }
                self.cut = self.cut.map(|n| n - 1);
                self.chunks += 1;
                let (at, data) = (u32le(p, 0) as usize, &p[8..]);
                let mut status = if at != self.next { 2 } else if crc32(data) != u32le(p, 4) { 1 } else { 0 };
                if status == 0 && self.noise == Some(at) {
                    self.noise = None;
                    status = 1;
                }
                if status == 0 {
                    self.flash[at..at + data.len()].copy_from_slice(data);
                    self.next += data.len();
                }
                let mut a = (self.next as u32).to_le_bytes().to_vec();
                a.push(status);
                (vec![(t::UPDATE_ACK, a)], false)
            }
            t::UPDATE_END if self.lose_end => {
                self.lose_end = false;
                (vec![], false)
            }
            t::UPDATE_END => {
                let whole = ring::digest::digest(&ring::digest::SHA256, &self.flash[..self.size]).as_ref() == &self.sha[..];
                self.state = if whole { st::DONE } else { st::FAILED };
                let a = self.status(&self.sha.clone());
                if whole {
                    (self.updater, self.state, self.release) = (false, st::IDLE, "new".into());
                }
                (vec![a], false)
            }
            _ => (vec![], false),
        }
    }
}
struct End2 {
    radio: Arc<Mutex<Fake>>,
    dec: Decoder,
    out: VecDeque<u8>,
    dead: bool,
}
impl Read for End2 {
    fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> {
        if self.out.is_empty() {
            if self.dead {
                return Err(ErrorKind::BrokenPipe.into());
            }
            std::thread::sleep(Duration::from_millis(1));
            return Err(ErrorKind::TimedOut.into());
        }
        let n = self.out.len().min(b.len());
        self.out.drain(..n).zip(b).for_each(|(x, y)| *y = x);
        Ok(n)
    }
}
impl Write for End2 {
    fn write(&mut self, b: &[u8]) -> std::io::Result<usize> {
        if self.dead {
            return Err(ErrorKind::BrokenPipe.into());
        }
        for f in self.dec.feed(b, Instant::now()) {
            let (said, dead) = self.radio.lock().unwrap().take(&f);
            for (ty, p) in said {
                self.out.extend(frame(ty, f.seq, &p));
            }
            self.dead |= dead;
        }
        Ok(b.len())
    }
    fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
}

fn fast() -> Times {
    let m = Duration::from_millis;
    Times { answer: m(60), ack: m(60), confirm: m(200), back: m(1500), alone: m(3000), alone_gone: m(200), quiet: m(0) }
}
/// One start of the writer at that radio. `there`: the port can be opened; `at`: called with each step.
fn write(r: &Arc<Mutex<Fake>>, d: &Path, fresh: Option<(Job, Vec<u8>)>, flags: &Flags, known: &[Known], there: impl Fn() -> bool, at: impl FnMut(Step)) -> End {
    let is = fresh.is_some();
    let (job, image) = fresh.or_else(|| kept(d)).expect("a kept update");
    if is {
        keep(d, &job, &image).unwrap();
    }
    let radio = r.clone();
    let open = move || {
        if there() { Ok(Box::new(End2 { radio: radio.clone(), dec: Decoder::default(), out: VecDeque::new(), dead: false }) as Box<dyn Port>) } else { Err("The cable is out.".into()) }
    };
    Writer { job, image, fresh: is, dir: d, flags, known, times: fast(), open: Box::new(open), say: Box::new(at) }.run()
}
/// What `f` gives, or a failure: a writer that never ends would hang the tests.
fn within<T: Send + 'static>(most: Duration, f: impl FnOnce() -> T + Send + 'static) -> T {
    let (tx, rx) = std::sync::mpsc::channel();
    std::thread::spawn(move || tx.send(f()));
    rx.recv_timeout(most).expect("it did not end in time")
}
fn whole(r: &Arc<Mutex<Fake>>, b: &[u8]) -> bool { r.lock().unwrap().flash[..b.len()] == *b }
fn done() -> End { End::Done { release: "new".into(), stock: false } }

#[test]
fn an_update_through_a_cut_link_noise_and_a_lost_end() {
    let d = folder("whole");
    let b = image(100_000 / 32 * 32);
    let r = Arc::new(Mutex::new(Fake { cut: Some(30), noise: Some(992 * 40), lose_end: true, ..Fake::new() }));
    let (flags, mut steps) = (Flags::default(), Vec::new());
    let end = write(&r, &d, Some((job(&b), b.clone())), &flags, &[], || true, |s| steps.push(s));
    assert_eq!(end, done());
    assert!(whole(&r, &b));
    assert_eq!(r.lock().unwrap().begins, 1); // it carried on
    assert!(steps.contains(&Step::Write(b.len(), b.len())) && steps.contains(&Step::Restart));
    assert_eq!(kept(&d), None);
    let _ = fs::remove_dir_all(&d);
}

#[test]
fn the_next_start_carries_on_and_begins_at_no_running_firmware() {
    let d = folder("next");
    let b = image(64_000);
    let r = Arc::new(Mutex::new(Fake { cut: Some(20), ..Fake::new() }));
    let (flags, cut) = (Flags::default(), r.clone());
    // the cable is out for good, and Dashboard gone
    let there = move || { let g = cut.lock().unwrap(); g.chunks == 0 || g.cut.is_some() };
    flags.leave.store(false, Ordering::Relaxed);
    let end = write(&r, &d, Some((job(&b), b.clone())), &flags, &[], there, |s| {
        if matches!(s, Step::Gone(_)) {
            flags.leave.store(true, Ordering::Relaxed);
        }
    });
    assert!(matches!(&end, End::Waiting(w) if w.contains(KEEP_ON)), "{end:?}");
    assert!(kept(&d).is_some());
    let chunks = r.lock().unwrap().chunks;
    assert_eq!(write(&r, &d, None, &Flags::default(), &[], || true, |_| {}), done());
    assert!(whole(&r, &b));
    let g = r.lock().unwrap();
    assert_eq!((g.begins, g.chunks), (1, b.len().div_ceil(992)));
    assert!(chunks > 0);
    drop(g);
    // the radio went back to a firmware of its own meanwhile (the stick): the note goes, nothing is begun
    keep(&d, &job(&b), &b).unwrap();
    let other = Arc::new(Mutex::new(Fake::new()));
    let end = write(&other, &d, None, &Flags::default(), &[], || true, |_| {});
    assert!(matches!(&end, End::Refused(w) if w.contains("dropped")), "{end:?}");
    assert_eq!((other.lock().unwrap().begins, kept(&d)), (0, None));
    let _ = fs::remove_dir_all(&d);
}

#[test]
fn a_refusal_and_a_leaving_before_it_began_change_nothing() {
    let d = folder("refused");
    let b = image(64_000);
    let r = Arc::new(Mutex::new(Fake { refuse: 3, ..Fake::new() }));
    let end = write(&r, &d, Some((job(&b), b.clone())), &Flags::default(), &[], || true, |_| {});
    assert!(matches!(&end, End::Refused(w) if w.contains("battery")), "{end:?}");
    assert_eq!((r.lock().unwrap().updater, kept(&d)), (false, None));
    for (sends, word) in [(Some(true), "is sending"), (None, "whether it is sending")] {
        let r = Arc::new(Mutex::new(Fake { sends, ..Fake::new() }));
        let end = write(&r, &d, Some((job(&b), b.clone())), &Flags::default(), &[], || true, |_| {});
        assert!(matches!(&end, End::Refused(w) if w.contains(word) && w.contains("Nothing was written")), "{end:?}");
        assert_eq!((r.lock().unwrap().begins, kept(&d)), (0, None));
    }
    let r = Arc::new(Mutex::new(Fake::new()));
    let flags = Flags { leave: true.into(), ..Flags::default() };
    let end = write(&r, &d, Some((job(&b), b.clone())), &flags, &[], || true, |_| {});
    assert!(matches!(end, End::Refused(_)));
    assert_eq!(r.lock().unwrap().begins, 0);
    let _ = fs::remove_dir_all(&d);
}

#[test]
fn a_radio_whose_last_update_failed_is_written_again() {
    let d = folder("again");
    let b = image(64_000);
    let r = Arc::new(Mutex::new(Fake { updater: true, state: st::FAILED, ..Fake::new() }));
    let end = write(&r, &d, Some((job(&b), b.clone())), &Flags::default(), &[], || true, |_| {});
    assert_eq!(end, done());
    assert!(whole(&r, &b));
    assert_eq!(r.lock().unwrap().begins, 1);
    let _ = fs::remove_dir_all(&d);
}

#[test]
fn a_start_that_never_holds_is_not_tried_for_ever() {
    let d = folder("forgets");
    let b = image(64_000);
    let r = Arc::new(Mutex::new(Fake { updater: true, forgets: true, ..Fake::new() }));
    let (its, at) = (r.clone(), d.clone());
    let end = within(Duration::from_secs(20), move || {
        let there = its.clone();
        write(&its, &at, Some((job(&b), b.clone())), &Flags::default(), &[], move || there.lock().unwrap().begins < 6, |_| {})
    });
    assert!(matches!(&end, End::Stopped(w) if w.contains("again and again")), "{end:?}");
    assert_eq!(r.lock().unwrap().begins, 2);
    let _ = fs::remove_dir_all(&d);
}

#[test]
fn a_link_that_goes_just_before_the_start_began_nothing() {
    let b = image(64_000);
    // the cable out for good then; the cable back each time, and the link gone at the same place; and once only
    for (name, cut_asked, back) in [("out", 1, false), ("breaks", usize::MAX, true), ("once", 1, true)] {
        let d = folder(name);
        let r = Arc::new(Mutex::new(Fake { cut_asked, ..Fake::new() }));
        let (its, at, b2) = (r.clone(), d.clone(), b.clone());
        let (end, begun) = within(Duration::from_secs(20), move || {
            let (flags, there, asked) = (Flags::default(), its.clone(), its.lock().unwrap().cut_asked);
            let mut begun = false;
            let end = write(&its, &at, Some((job(&b2), b2.clone())), &flags, &[], move || back || there.lock().unwrap().cut_asked == asked,
                |s| begun |= matches!(s, Step::Gone(_)) && flags.begun.load(Ordering::Relaxed));
            (end, begun || !back && flags.begun.load(Ordering::Relaxed))
        });
        assert!(!begun, "{name}: told as an update under way");
        if name == "once" {
            assert_eq!((end, r.lock().unwrap().begins), (done(), 1));
        } else {
            assert!(matches!(&end, End::Refused(w) if w.contains("Nothing was written")), "{name}: {end:?}");
            assert_eq!((r.lock().unwrap().begins, kept(&d)), (0, None));
        }
        let _ = fs::remove_dir_all(&d);
    }
}

#[test]
fn nothing_goes_to_a_stock_firmware() {
    let d = folder("stock");
    let mut b = image(64_000);
    b[0x1C..0x20].fill(0);
    let known = [Known { model: MODEL, name: "V0", size: b.len(), sha256: Box::leak(sha256(&b).into_boxed_str()) }];
    let j = Job { stock: true, ..job(&b) };
    let r = Arc::new(Mutex::new(Fake::new()));
    let end = write(&r, &d, Some((j.clone(), b.clone())), &Flags::default(), &known, || true, |_| {});
    assert_eq!(end, End::Done { release: "new".into(), stock: true });
    assert!(whole(&r, &b));
    // all of it was sent, and the end not seen: the stock firmware may run
    keep(&d, &Job { ended: true, ..j }, &b).unwrap();
    let r = Arc::new(Mutex::new(Fake { stock: true, ..Fake::new() }));
    let end = write(&r, &d, None, &Flags::default(), &known, || true, |_| {});
    assert!(matches!(&end, End::Unsure(w) if w.contains("stock firmware")), "{end:?}");
    assert_eq!((r.lock().unwrap().heard_by_stock, kept(&d)), (0, None));
    let _ = fs::remove_dir_all(&d);
}

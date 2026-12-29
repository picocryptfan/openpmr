use super::book::{Book, Pair};
use super::question::{ask, read, Told};
use super::record::*;
use super::*;
use std::net::{Ipv4Addr, SocketAddrV4};
use std::time::{Duration, Instant};

pub(crate) struct Dir(pub std::path::PathBuf);
impl Dir {
    pub fn new() -> Dir {
        let d = std::env::temp_dir().join(format!("far-{}", crate::remote::hex(&random::<8>().unwrap())));
        std::fs::create_dir(&d).unwrap();
        Dir(d)
    }
}
impl Drop for Dir {
    fn drop(&mut self) { let _ = std::fs::remove_dir_all(&self.0); }
}

/// Numbers that look random and are the same in every run.
pub(crate) struct Dice(pub u64);
impl Dice {
    pub fn next(&mut self) -> u64 {
        (self.0 ^= self.0 << 13, self.0 ^= self.0 >> 7, self.0 ^= self.0 << 17);
        self.0
    }
    pub fn bytes(&mut self, n: usize) -> Vec<u8> { (0..n).map(|_| self.next() as u8).collect() }
}

fn at(s: &str) -> SocketAddrV4 { s.parse().unwrap() }

/// The first test from away (once.rs) is in no program that anybody is given: nothing that builds one asks for the
/// feature, no other feature brings it, and a finished program that has it all the same is found by its mark.
#[test]
fn the_test_from_away_stays_out_of_every_program() {
    let top = std::path::Path::new(concat!(env!("CARGO_MANIFEST_DIR"), "/../.."));
    let read = |f: &str| std::fs::read_to_string(top.join(f)).unwrap();
    let mut looked = 0;
    for dir in [".github/workflows", "tools", "app"] {
        for f in std::fs::read_dir(top.join(dir)).unwrap().map(|f| f.unwrap().path()).filter(|f| f.is_file()) {
            let Ok(text) = std::fs::read_to_string(&f) else { continue }; // no text
            if f.ends_with("Cargo.lock") {
                continue;
            }
            looked += 1;
            for word in ["away-test", "away_test", "all-features", "debug-assertions", "debug_assertions"] {
                assert!(!text.contains(word), "{}: {word}", f.display());
            }
        }
    }
    assert!(looked > 20, "{looked}");
    assert!(!std::fs::read_dir(top.join("app")).unwrap().any(|f| f.unwrap().file_name() == ".cargo"), "a config there could turn it on: read it here");
    let named = |f: &str| read(f).lines().filter(|l| !l.starts_with('#') && l.contains("away-test")).map(String::from).collect::<Vec<_>>();
    assert_eq!(named("app/link/Cargo.toml"), [r#"away-test = ["dep:curve25519-dalek"]"#]);
    assert_eq!(named("app/connector/Cargo.toml"), [r#"required-features = ["away-test"]"#, r#"away-test = ["openpmr-link/away-test"]"#]);
    assert!(read("app/link/src/lib.rs").contains("#[cfg(all(feature = \"away-test\", not(debug_assertions)))]\ncompile_error!("));
    assert!(read("app/src/main.rs").contains("const _: () = assert!(!openpmr_link::far::AWAY_TEST,"), "the app with its window");
    let mark = read("app/link/src/far/once.rs").lines().find_map(|l| l.strip_prefix("pub const MARK: &str = \"").map(|l| l.trim_end_matches("\";").to_string())).unwrap();
    for f in [".github/workflows/windows-app.yml", "tools/build-app-portable.sh"] {
        assert!(read(f).contains(&format!("'{mark}'")), "{f} doesn't look for the mark");
    }
}

#[test]
#[cfg(not(feature = "away-test"))]
fn the_road_is_switched_off() {
    const { assert!(!FAR, "off until the security review is through and the owner says yes") };
    use crate::far::{LINUX, MACOS, WINDOWS};
    const { assert!(!LINUX, "off until Linux has been tried on the real lookup network and the owner says yes") };
    const { assert!(!WINDOWS, "off until a call to a real Windows home has been tried and the owner says yes") };
    const { assert!(!MACOS, "off until macOS can say what a network card is and the owner says yes") };
    assert!(allowed().is_none());
}

/// Every socket of this road is opened in one of three places, and two of them ask for an `Allowed`; the third is the
/// pipe, which never leaves the computer. `many.rs` connects one that `gate::socket` made: only so is "nobody listens" heard.
/// Three places send: the gate, and `many.rs` to the home's one address.
#[test]
fn nothing_else_opens_a_socket() {
    let src = std::path::Path::new(concat!(env!("CARGO_MANIFEST_DIR"), "/src/far"));
    let mut l = Vec::new();
    for f in std::fs::read_dir(src).unwrap().map(|f| f.unwrap().path()) {
        let name = f.file_name().unwrap().to_str().unwrap().to_string();
        if name.ends_with("_tests.rs") || name == "lab.rs" {
            continue;
        }
        let text = std::fs::read_to_string(&f).unwrap();
        for mark in ["UdpSocket::bind", "Dht::new", "Dht::builder", "Dht::client", "TcpListener::bind", "TcpStream::connect", ".connect(", ".send_to(", ".send(word)", "lookup_host", "Allowed(())"] {
            l.extend(text.matches(mark).map(|m| format!("{name} {m}")));
        }
    }
    l.sort();
    // many.rs opens none there: the socket comes from the gate, with its `Allowed`. It is connected to the home's one address
    // because only a connected socket is told that nobody listens there.
    let many = std::fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"), "/src/far/many.rs")).unwrap();
    assert_eq!(many.matches("let Ok(s) = super::gate::socket(ok, None).and_then(tokio::net::UdpSocket::from_std) else { return false };\n    if s.connect(home)").count(), 1);
    assert_eq!(l, ["gate.rs .send_to(", "gate.rs UdpSocket::bind", "lookup.rs Dht::new", "lookup.rs Dht::new", "lookup.rs lookup_host", "many.rs .connect(", "many.rs .send(word)", "many.rs .send_to(", "mod.rs Allowed(())", "mod.rs Allowed(())", "mod.rs Allowed(())", "pipe.rs .connect(", "pipe.rs TcpListener::bind"]);
}

#[test]
fn a_note_opens_only_with_its_secret_its_side_and_its_number() {
    let (s, other) = ([7; 32], [8; 32]);
    let k = Keys::of(&s, Side::Device, 0);
    let n = Note { say: Say::Call, ways: vec![Way { ip: Ipv4Addr::new(20, 1, 2, 3), ports: vec![4000, 5000], kept: false }] };
    let b = k.seal(&n, 5).unwrap();
    assert_eq!(b.len(), SEALED);
    assert_eq!(k.open(&b, 5), Some(n.clone()));
    assert_eq!(k.open(&b, 6), None, "an old note under a new number");
    assert_eq!(Keys::of(&other, Side::Device, 0).open(&b, 5), None);
    assert_eq!(Keys::of(&s, Side::Home, 0).open(&b, 5), None);
    assert_ne!(Keys::of(&s, Side::Home, 0).place(), k.place());
    for i in 0..b.len() {
        let mut x = b.clone();
        x[i] ^= 1;
        assert_eq!(k.open(&x, 5), None, "byte {i} changed");
    }
    assert_ne!(k.seal(&n, 5).unwrap(), b, "the same words never look the same twice");
    let off = k.seal(&Note { say: Say::Off, ways: vec![] }, 6).unwrap();
    assert_eq!(off.len(), SEALED, "always as long, whatever it says");
}

#[test]
fn a_note_names_only_the_open_internet() {
    let k = Keys::of(&[7; 32], Side::Device, 0);
    let one = |ip: [u8; 4], ports: Vec<u16>, kept| k.open(&k.seal(&Note { say: Say::Call, ways: vec![Way { ip: ip.into(), ports, kept }] }, 1).unwrap(), 1).is_some();
    assert!(one([20, 1, 2, 3], vec![4000], true));
    assert!(one([20, 1, 2, 3], (4000..4008).collect(), false));
    for ip in [[10, 0, 0, 1], [192, 168, 1, 1], [172, 16, 0, 1], [100, 64, 0, 1], [169, 254, 1, 1], [224, 0, 0, 1], [255; 4], [0; 4]] {
        assert!(!one(ip, vec![4000], true), "{ip:?}");
    }
    for bad in [vec![], vec![0], vec![53], vec![1023]] {
        assert!(!one([20, 1, 2, 3], bad.clone(), false), "{bad:?}");
    }
    assert!(!one([20, 1, 2, 3], vec![4000, 4001], true), "kept, and two ports");
}

#[test]
fn a_word_is_the_pairs_and_goes_one_way() {
    let k = Keys::of(&[7; 32], Side::Device, 0);
    let w = k.word(9);
    assert_eq!(w[0] & 0x40, 0, "no QUIC packet starts so");
    assert_eq!(k.is_word(&w), Some(9));
    assert_eq!(Keys::of(&[7; 32], Side::Home, 0).is_word(&w), None);
    assert_eq!(Keys::of(&[8; 32], Side::Device, 0).is_word(&w), None);
    for i in 0..w.len() {
        let mut x = w;
        x[i] ^= 1;
        assert_eq!(k.is_word(&x), None);
    }
}

#[test]
fn numbers_only_rise_also_after_a_restart_and_a_backup() {
    let d = Dir::new();
    let mut b = Book::load(&d.0, "b.json").unwrap();
    b.put(Pair::new("a").unwrap()).unwrap();
    assert!(!b.get("a").unwrap().away, "off until ticked");
    assert_eq!(b.next("a", 1000, 0).unwrap(), 1000);
    assert_eq!(b.next("a", 1000, 0).unwrap(), 1001);
    assert_eq!(b.next("a", 10, 0).unwrap(), 1002, "a clock that went back");
    assert_eq!(b.next("a", 10, 5000).unwrap(), 5001, "seen in the network, from before a backup");
    assert!(b.next("a", 10, i64::MAX).is_err());
    assert!(b.counts("a", 7).unwrap());
    let mut b = Book::load(&d.0, "b.json").unwrap();
    assert_eq!(b.next("a", 10, 0).unwrap(), 5002);
    assert!(!b.counts("a", 7).unwrap(), "the same call again, after a restart");
    assert!(!b.counts("a", 6).unwrap());
    assert!(b.counts("a", 8).unwrap());
    assert!(b.counts("nobody", 8).is_ok_and(|c| !c));
    b.remove("a").unwrap();
    assert!(!std::fs::read_to_string(d.0.join("b.json")).unwrap().contains("secret"), "the secret goes with the pair");
    std::fs::write(d.0.join("b.json"), b"{").unwrap();
    assert!(Book::load(&d.0, "b.json").is_err(), "a broken book is no empty book");
}
#[cfg(unix)]
#[test]
fn a_number_that_is_not_on_disk_does_not_count() {
    let d = Dir::new();
    let mut b = Book::load(&d.0, "b.json").unwrap();
    b.put(Pair::new("a").unwrap()).unwrap();
    std::fs::remove_dir_all(&d.0).unwrap();
    std::fs::write(&d.0, b"").unwrap(); // no folder can be there now
    assert!(b.next("a", 1000, 0).is_err());
    assert!(b.counts("a", 7).is_err());
    assert_eq!((b.get("a").unwrap().sent, b.get("a").unwrap().heard), (0, 0));
    std::fs::remove_file(&d.0).unwrap();
}

fn answer(no: u32, ip: Option<&str>, note: Option<i64>) -> Vec<u8> {
    let mut b = b"d".to_vec();
    if let Some(a) = ip.map(at) {
        b.extend(b"2:ip6:");
        b.extend(a.ip().octets());
        b.extend(a.port().to_be_bytes());
    }
    b.extend(b"1:rd2:id20:aaaaaaaaaaaaaaaaaaaa");
    if let Some(n) = note {
        b.extend(format!("3:seqi{n}e3:sig64:").bytes());
        b.extend([1; 64]);
    }
    b.extend(b"e1:t4:");
    b.extend(no.to_be_bytes());
    b.extend(b"1:y1:re");
    b
}

#[test]
fn the_question_reads_three_marks_and_nothing_else() {
    let q = ask(&[1; 20], &[2; 20], 77, 5);
    assert!(q.windows(8).any(|w| w == b"3:seqi77") && q.windows(6).any(|w| w == b"2:roi1") && q.len() < 120);
    let a = read(&answer(5, Some("20.1.2.3:4000"), Some(78)), 5).unwrap();
    assert_eq!((a.me, a.note), (Some(at("20.1.2.3:4000")), Some(78)));
    assert_eq!(read(&answer(5, None, None), 5).unwrap().note, None);
    assert_eq!(read(&answer(5, None, None), 6), None, "the answer to another question");
    assert_eq!(read(&answer(5, Some("192.168.1.1:4000"), None), 5).unwrap().me, None);
    assert_eq!(read(b"", 5), None);
    // cut short, changed and made up: no panic, and nothing out of range
    let (full, mut dice) = (answer(5, Some("20.1.2.3:4000"), Some(i64::MAX)), Dice(1));
    for i in 0..200_000 {
        let mut b = full.clone();
        b.truncate(dice.next() as usize % (full.len() + 1));
        for _ in 0..i % 4 {
            if !b.is_empty() {
                let k = dice.next() as usize % b.len();
                b[k] = dice.next() as u8;
            }
        }
        if let Some(a) = read(&b, 5) {
            assert!(a.me.map_or(true, outside) && a.note.map_or(true, |n| n >= 0));
        }
    }
}

#[test]
fn one_node_can_not_lie_about_the_address() {
    let now = Instant::now();
    let node = |i: u8| SocketAddrV4::new([30, 0, 0, i].into(), 6881);
    let mut t = Told::default();
    t.add(node(1), at("20.1.2.3:4000"), now);
    assert_eq!(t.way(now), None, "one alone");
    t.add(node(2), at("9.9.9.9:4000"), now);
    assert_eq!(t.way(now), None);
    t.add(node(3), at("20.1.2.3:4000"), now);
    assert_eq!(t.way(now), Some(Way { ip: [20, 1, 2, 3].into(), ports: vec![4000], kept: true }), "the liar has no say");
    t.add(node(4), at("20.1.2.3:4001"), now);
    assert!(!t.way(now).unwrap().kept, "two of three");
    t.add(node(5), at("20.1.2.3:4000"), now);
    assert!(t.way(now).unwrap().kept, "three of four");
    let later = now + Duration::from_secs(41);
    assert_eq!(t.way(later), None, "old words");
    for i in 0..12 {
        t.add(node(i), SocketAddrV4::new([20, 1, 2, 3].into(), 5000 + i as u16), later);
    }
    let w = t.way(later).unwrap();
    assert!(!w.kept && w.ports.len() == PORTS);
}

/// As in the owner's run of 29 Dec 2026: of the nodes asked in turn one was gone, and at its 256th question the home's task
/// for that device ended.
#[test]
fn a_node_that_is_silent_for_hours_ends_nothing() {
    let l: Vec<SocketAddrV4> = (1..=5).map(|i| SocketAddrV4::new([20, 0, 0, i].into(), 4000)).collect();
    let mut m = super::port::Meet::new(l.clone());
    for _ in 0..2000 {
        let n = m.next().unwrap();
        if n != l[0] {
            m.answered(n);
        }
        assert!(!m.worn(), "the four others answer");
    }
}

#[test]
fn a_node_with_two_false_alarms_is_out() {
    let node = |i: u8| SocketAddrV4::new([30, 0, 0, i].into(), 6881);
    let mut m = super::port::Meet::new((1..=5).map(node).collect());
    m.false_alarm(node(2));
    m.answered(node(2)); // what it says in between doesn't clear it
    m.false_alarm(node(4)); // one each is a mistake
    assert_eq!(m.nodes.len(), 5);
    m.false_alarm(node(2));
    assert_eq!(m.nodes, [node(1), node(3), node(4), node(5)]);
    assert!((0..20).all(|_| m.next() != Some(node(2))), "never asked again");
    assert!((0..20).all(|_| m.next().is_some()));
}

/// The one way in from the rest of the program, as everybody gets it: nothing is kept, and nothing is told.
#[test]
#[cfg(not(feature = "away-test"))] // there the road is on
fn switched_off_the_book_stays_shut() {
    let d = Dir::new();
    std::fs::write(d.0.join(super::book::DEVICES), b"{").unwrap(); // reading it would be an error
    std::fs::write(d.0.join(super::book::HOMES), b"{").unwrap();
    let r = crate::remote::Remotes::default();
    r.status(&d.0).unwrap();
    r.remove(&d.0, "x").unwrap();
    r.cut(&d.0).unwrap();
    assert_eq!(r.away(&d.0, "x", true), Err("off".into()));
    crate::road::keep_home(&d.0, crate::road::Home { name: "h".into(), address: "a".into(), pin: "p".into(), code: String::new() }).unwrap();
    crate::road::forget_home(&d.0, "h").unwrap();
    for n in [super::book::DEVICES, super::book::HOMES] {
        assert_eq!(std::fs::read(d.0.join(n)).unwrap(), b"{");
    }
}

#[test]
fn nothing_of_one_day_is_seen_on_the_next() {
    for side in [Side::Home, Side::Device] {
        let (a, b) = (Keys::of(&[7; 32], side, 20_000), Keys::of(&[7; 32], side, 20_001));
        assert!(a.place() != b.place() && a.public() != b.public() && a.marks != b.marks);
        let n = Note { say: Say::Here, ways: vec![] };
        let note = a.seal(&n, 5).unwrap();
        assert_eq!((a.open(&note, 5), b.open(&note, 5)), (Some(n), None));
        // a word runs between the two ends alone, over midnight too
        assert_eq!(b.is_word(&a.word(3)), Some(3));
        // the last call's number is shown at its own day's place only
        let last = 20_000 * DAY + 77;
        assert_eq!((a.above(last), b.above(last), a.above(last - 78)), (last, 0, 0));
        let ask = |k: &Keys| ask(&k.marks, k.place().as_bytes(), k.above(last), 1);
        let (x, y) = (ask(&a), ask(&b));
        for part in [&a.marks[..], &a.place().as_bytes()[..], last.to_string().as_bytes()] {
            let has = |q: &[u8]| q.windows(part.len()).any(|w| w == part);
            assert!(has(&x) && !has(&y));
        }
    }
    assert_eq!((day(-1), day(0), day(DAY - 1), day(DAY)), (-1, 0, 0, 1));
}

#[test]
fn a_node_that_rang_falsely_stays_out_when_nodes_are_chosen_anew() {
    use super::port::Meet;
    let l: Vec<SocketAddrV4> = (1..=5).map(|i| at(&format!("20.0.0.{i}:6881"))).collect();
    let mut m = Meet::new(l.clone());
    (0..2).for_each(|_| m.false_alarm(l[1]));
    m.false_alarm(l[2]);
    m.renew(l.clone());
    assert_eq!(l.iter().map(|n| m.honest(n)).collect::<Vec<_>>(), [true, false, true, true, true]);
    m.false_alarm(l[2]);
    assert!(!m.nodes.contains(&l[2]) && !m.nodes.contains(&l[1]) && m.nodes.len() == 3);
}

#[cfg(unix)]
#[test]
fn a_file_from_a_backup_is_its_owners_alone_again() {
    use std::os::unix::fs::PermissionsExt;
    let d = Dir::new();
    let p = d.0.join("b.json");
    Book::load(&d.0, "b.json").unwrap().put(Pair::new("a").unwrap()).unwrap();
    std::fs::set_permissions(&p, std::fs::Permissions::from_mode(0o644)).unwrap();
    Book::load(&d.0, "b.json").unwrap();
    assert_eq!(std::fs::metadata(&p).unwrap().permissions().mode() & 0o777, 0o600);
}

/// The folder can be read and not written, as on a full disk: the reading before each change works, the writing doesn't.
#[cfg(unix)]
#[test]
fn a_number_counts_only_once_it_is_written() {
    use std::os::unix::fs::PermissionsExt;
    let d = Dir::new();
    let mut b = Book::load(&d.0, "b.json").unwrap();
    b.put(Pair::new("a").unwrap()).unwrap();
    let mode = |m| std::fs::set_permissions(&d.0, std::fs::Permissions::from_mode(m)).unwrap();
    mode(0o500);
    let (next, counts, now) = (b.next("a", 1000, 0), b.counts("a", 7), b.get("a").map(|p| (p.sent, p.heard)));
    mode(0o700);
    assert!(next.is_err() && counts.is_err());
    assert_eq!(now, Some((0, 0)));
}

//! One line for each try to get a line from away, kept in this end's own folder: when, what was found, how the port did, and
//! how it ended. No address, no key and no name of a device or a network is in it. A person can read it when a line doesn't
//! come, and send it to somebody. It does say when this device was used from away, so it goes when a person removes a device
//! at home, or forgets the home on the device.
use super::record::Way;
use std::path::{Path, PathBuf};
use std::time::Instant;

pub const FILE: &str = "remote-far-tries.txt";
/// The oldest go.
const LINES: usize = 50;

/// The person removed a device, or forgot a home: nothing in a line says whose it is, so all of them go.
pub fn clear(dir: &Path) {
    let _one = super::lock(&WRITES);
    let _ = std::fs::remove_file(dir.join(FILE));
}

/// A try. It writes its line when it ends, also when it is ended from outside, but not for a pair that is gone by then.
pub struct Tale {
    /// The book the pair is in, and its key there.
    of: (&'static str, String),
    path: PathBuf,
    /// Unix s, for the line's first word.
    at: i64,
    began: Instant,
    steps: Vec<String>,
    port: Option<bool>,
    end: Option<String>,
}
impl Tale {
    pub fn new(dir: &Path, of: (&'static str, &str), who: &str, at: i64) -> Tale { Tale { of: (of.0, of.1.into()), path: dir.join(FILE), at, began: Instant::now(), steps: vec![who.to_string()], port: None, end: None } }
    fn after(&self) -> String { format!("{:.1} s", self.began.elapsed().as_secs_f32()) }
    /// `what` happened now. The same thing again is said once.
    pub fn step(&mut self, what: &str) {
        if !self.steps.iter().any(|s| s.starts_with(what)) {
            self.steps.push(format!("{what} {}", self.after()));
        }
    }
    /// What this end's own port does, as far as the lookup nodes say.
    pub fn port(&mut self, w: Option<&Way>) {
        if let Some(w) = w.filter(|w| self.port != Some(w.kept)) {
            self.port = Some(w.kept);
            self.steps.push(format!("own port {}", if w.kept { "steady" } else { "changing" }));
        }
    }
    pub fn say(&mut self, what: String) { self.steps.push(what) }
    /// Why it is over; the line is written now.
    pub fn over(mut self, why: &str) { self.end = Some(format!("{why} after {}", self.after())); }
}
impl Drop for Tale {
    fn drop(&mut self) {
        let dir = self.path.parent().unwrap_or(Path::new(""));
        if super::book::Book::load(dir, self.of.0).is_ok_and(|b| b.get(&self.of.1).is_none()) {
            return;
        }
        let end = self.end.take().unwrap_or_else(|| format!("ended here after {}", self.after()));
        // what can't be written is no reason for a line to fail
        let _ = add(&self.path, &format!("{} {}; {end}", utc(self.at), self.steps.join("; ")));
    }
}

static WRITES: std::sync::Mutex<()> = std::sync::Mutex::new(());
fn add(p: &Path, line: &str) -> std::io::Result<()> {
    let _one = super::lock(&WRITES);
    let old = std::fs::read_to_string(p).unwrap_or_default();
    let mut l: Vec<&str> = old.lines().collect();
    l.push(line);
    let l = &l[l.len().saturating_sub(LINES)..];
    crate::remote::write_private(p, (l.join("\n") + "\n").as_bytes())
}

/// Unix s as "2026-12-29 16:05:09Z".
pub fn utc(s: i64) -> String {
    let (d, t) = (s.div_euclid(super::DAY), s.rem_euclid(super::DAY));
    // days since 1 March of the year 0, as each 400 years have the same number
    let z = d + 719_468;
    let (era, e) = (z.div_euclid(146_097), z.rem_euclid(146_097));
    let y = (e - e / 1460 + e / 36_524 - e / 146_096) / 365;
    let n = e - (365 * y + y / 4 - y / 100);
    let m = (5 * n + 2) / 153;
    let (day, month) = (n - (153 * m + 2) / 5 + 1, if m < 10 { m + 3 } else { m - 9 });
    format!("{:04}-{month:02}-{day:02} {:02}:{:02}:{:02}Z", y + era * 400 + i64::from(month <= 2), t / 3600, t / 60 % 60, t % 60)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn a_time_in_words() {
        for (s, w) in [(0, "1970-01-01 00:00:00Z"), (951_782_399, "2000-02-28 23:59:59Z"), (951_782_400, "2000-02-29 00:00:00Z"), (1_798_560_309, "2026-12-29 16:05:09Z"), (4_107_542_400, "2100-03-01 00:00:00Z")] {
            assert_eq!(utc(s), w);
        }
    }
    #[test]
    fn the_last_fifty_tries_stay_and_no_address_is_in_them() {
        use crate::far::book::{Book, Pair, HOMES};
        let d = crate::far::tests::Dir::new();
        let mut b = Book::load(&d.0, HOMES).unwrap();
        b.put(Pair::new("home").unwrap()).unwrap();
        for i in 0..53 {
            let mut t = Tale::new(&d.0, (HOMES, "home"), "device", i);
            t.step("note found at");
            t.step("note found at");
            t.port(Some(&Way { ip: [36, 0, 0, 1].into(), ports: vec![40001], kept: i % 2 == 0 }));
            if i % 2 == 0 {
                t.over("a line");
            }
        }
        let l = std::fs::read_to_string(d.0.join(FILE)).unwrap();
        let l: Vec<&str> = l.lines().collect();
        assert_eq!((l.len(), l[0]), (50, "1970-01-01 00:00:03Z device; note found at 0.0 s; own port changing; ended here after 0.0 s"));
        assert_eq!(l[49], "1970-01-01 00:00:52Z device; note found at 0.0 s; own port steady; a line after 0.0 s");
        assert!(!l.concat().contains("40001") && !l.concat().contains("36.0"));
        #[cfg(unix)]
        {
            use std::os::unix::fs::PermissionsExt;
            assert_eq!(std::fs::metadata(d.0.join(FILE)).unwrap().permissions().mode() & 0o777, 0o600);
        }
        // forgotten while a try runs: that one leaves no line behind
        let t = Tale::new(&d.0, (HOMES, "home"), "device", 60);
        b.remove("home").unwrap();
        clear(&d.0);
        drop(t);
        assert!(!d.0.join(FILE).exists());
    }
}

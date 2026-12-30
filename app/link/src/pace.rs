//! How many waterfall rows are on their way to a paired device at once. A line has one queue for all that is written to it,
//! so a row written too early makes the sound behind it late. A WebSocket ping goes behind each row: its echo says that the
//! row is through, and how long it stood in the line. While echoes come back quick the rows go out one after another, more of
//! them at once the longer the way; after a late one none goes until a ping on its own comes back quick, which is when the
//! line is empty again. Nothing here waits or sleeps: remote.rs asks, and hands in the time.
use std::collections::VecDeque;
use std::time::{Duration, Instant};

/// A ping's first byte. The sound's own are four bytes, these five (sound.rs, `Talker::echo`).
const MARK: u8 = b'R';
/// An echo this much later than the quickest one leaves room for one more row, and this much means that the line is behind.
const NEAR: Duration = Duration::from_millis(50);
const LATE: Duration = Duration::from_millis(80);
/// Rows on their way at the most: 15 a second over a way there and back of half a second.
const MOST: usize = 8;
/// The quickest echo is that of this long, and of as long before: the way may change.
const HALF: Duration = Duration::from_secs(30);
const NEVER: Duration = Duration::from_secs(3600);

pub struct Pace {
    out: VecDeque<(u32, Instant)>,
    no: u32,
    most: usize,
    late: bool,
    trips: [Duration; 2],
    turned: Instant,
}
impl Pace {
    /// Nothing is known of the line yet: a ping goes before the first row.
    pub fn new(now: Instant) -> Pace { Pace { out: VecDeque::new(), no: 0, most: 1, late: true, trips: [NEVER; 2], turned: now } }
    pub fn may(&self) -> bool { !self.late && self.out.len() < self.most }
    /// A ping is out for so long that nobody can be there any more. (Rows used to fill the line until a write gave up.)
    pub fn lost(&self, now: Instant, after: Duration) -> bool { self.out.front().map_or(false, |o| now.saturating_duration_since(o.1) >= after) }
    /// The ping that goes right behind a row.
    pub fn sent(&mut self, now: Instant) -> Vec<u8> {
        self.no = self.no.wrapping_add(1);
        self.out.push_back((self.no, now));
        let mut b = vec![MARK];
        b.extend(self.no.to_le_bytes());
        b
    }
    /// The ping on its own, while rows wait for a line that was behind.
    pub fn probe(&mut self, now: Instant) -> Option<Vec<u8>> { (self.late && self.out.is_empty()).then(|| self.sent(now)) }
    pub fn echoed(&mut self, b: &[u8], now: Instant) {
        let Some(i) = self.out.iter().position(|o| b.first() == Some(&MARK) && b[1..] == o.0.to_le_bytes()) else { return };
        let at = self.out.drain(..=i).last().map_or(now, |o| o.1);
        let took = now.saturating_duration_since(at);
        if now.saturating_duration_since(self.turned) >= HALF {
            self.turned = now;
            self.trips = [NEVER, self.trips[0]];
        }
        self.trips[0] = took.min(self.trips[0]);
        let over = took - self.trips[0].min(self.trips[1]).min(took);
        self.late = over > LATE;
        if self.late {
            self.most = 1;
        } else if over < NEAR {
            self.most = (self.most + 1).min(MOST);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn rows_wait_for_a_line_that_is_behind_and_go_on_when_it_is_empty() {
        let t0 = Instant::now();
        let at = |ms: u64| t0 + Duration::from_millis(ms);
        let mut p = Pace::new(t0);
        assert!(!p.may());
        let a = p.probe(t0).unwrap();
        assert!(p.probe(at(5)).is_none(), "one at a time");
        assert!(!p.lost(at(14_999), Duration::from_secs(15)) && p.lost(at(15_000), Duration::from_secs(15)));
        p.echoed(&a, at(50));
        assert!(p.may());
        let (b, c) = (p.sent(at(50)), p.sent(at(50)));
        assert!(!p.may(), "two are on their way");
        p.echoed(&b[1..], at(60)); // the sound's own, or anybody's
        assert!(!p.may());
        p.echoed(&b, at(100));
        p.echoed(&c, at(300)); // 200 ms over the quickest
        assert!(!p.may());
        let d = p.probe(at(300)).unwrap();
        p.echoed(&d, at(900));
        assert!(!p.may());
        let e = p.probe(at(900)).unwrap();
        p.echoed(&e, at(955));
        assert!(p.may());
        // a longer way for good: known as such after a minute at the most
        let mut t = 1000;
        for _ in 0..200 {
            if let Some(b) = p.probe(at(t)) {
                p.echoed(&b, at(t + 400));
            }
            t += 400;
        }
        assert!(p.may());
    }
}

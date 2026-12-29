//! A real radio in the test from away (`openpmr-away-home --real`, docs/reports/far-road.md). Only a build with the feature
//! `away-test` has this, and it is the only way such a build opens one: `road::cable` stays shut there.
//!
//! Three things stand between the line from away and a transmission: the hub's rule for paired devices, a second look at
//! every frame just before the port (`passes`), and the radio's own TX lock, which must be on before anything is shared and
//! is read again every 2 s.
use crate::hub::{frame, remote_rule, t, Decoder, Delivery, Level, Role, STARTS_TX};
use crate::road::{self, Road};
use std::collections::HashMap;
use std::path::Path;
use std::sync::{Arc, Mutex, MutexGuard};
use std::time::{Duration, Instant};

/// The settings row "TX lock" (web/settings-table.js; `hub::HOLDS_TX` has it too).
pub const TX_LOCK: u16 = 16553;
/// In this file's folder only, by away_test.py: the app's own folder never has it.
pub const MADE: &str = "away-test-folder";
/// No run is longer unless `--hours` says so, a pretended radio's neither.
pub const LONGEST: Duration = Duration::from_secs(6 * 3600);
/// How often the lock is read, and how old its last reading may be.
const ASK: Duration = Duration::from_secs(2);
const OLD: Duration = Duration::from_secs(5);

/// Whether a run may begin at all, and how long it lasts: None until it is stopped, which only `--hours 0` gives.
/// `devices`: how many are on the list, for a real radio.
pub fn may(dir: &Path, minutes: f64, hours: Option<f64>, real: bool, again: bool, devices: usize) -> Result<Option<Duration>, String> {
    // In the app's own folder the device would stay on the app's list, and the app would let it in.
    if !dir.join(MADE).is_file() {
        return Err("FOLDER is none that away_test.py has made".into());
    }
    if !(minutes > 0.0 && minutes * 60.0 <= LONGEST.as_secs_f64()) {
        return Err("MINUTES is more than 0 and 360 at the most. For longer there is --hours".into());
    }
    if hours.is_some_and(|h| !(0.0..=8760.0).contains(&h)) {
        return Err("--hours is from 0, which is until it is stopped, to 8760".into());
    }
    // Whoever sees a text first can pair with it. So a text is only ever used on the pretended radio.
    if real && !again {
        return Err("--real only with --again: a device is paired on the pretended radio first".into());
    }
    if real && devices != 1 {
        return Err(format!("--real only with exactly one device on the list, and there are {devices}"));
    }
    Ok(Some(hours.unwrap_or(minutes / 60.0)).filter(|h| *h > 0.0).map(|h| Duration::from_secs_f64(h * 3600.0)))
}

/// "Stay reachable from away" for a run of this length: the shortest choice that is longer than the run, else always. The
/// folder is the test's alone, so nothing stays reachable once the program has ended.
pub fn stays(length: Option<Duration>) -> u32 {
    let longer = |h: &u32| *h > 0 && length.is_some_and(|l| Duration::from_secs(u64::from(*h) * 3600) > l);
    crate::far::book::STAYS.into_iter().filter(longer).min().unwrap_or(0)
}

/// Whether these bytes, one whole frame from the hub, may go to the real radio: what a paired device may send, and the
/// question for a settings row. Everything else ends here, whoever asked for it: PTT on, stores, updates, other rows.
fn passes(b: &[u8]) -> bool {
    let [0xC3, 0x5A, lo, hi, ty, _, rest @ ..] = b else { return false };
    let n = u16::from_le_bytes([*lo, *hi]) as usize;
    if rest.len() != n + 2 {
        return false;
    }
    (*ty == t::SET_GET && n == 2) || remote_rule(false, Level::Tune, *ty, &rest[..n]).is_none()
}

type Rows = Arc<Mutex<HashMap<u16, (i32, Instant)>>>;
fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

pub struct Real {
    pub road: Road,
    id: u32,
    rows: Rows,
    asked: Mutex<Instant>,
}
impl Drop for Real {
    fn drop(&mut self) { self.road.hub.close() }
}
impl Real {
    /// The radio at `path`, once its TX lock has been read as on and the rows that let it send by itself as off.
    pub fn open(path: &str) -> Result<Real, String> {
        let pretended = std::fs::canonicalize(path).map_or(false, |p| p.starts_with("/dev/pts"));
        if !pretended && !crate::serial::list_radios()?.iter().any(|f| f.path == path) {
            return Err(format!("{path} is not a radio's port"));
        }
        let road = road::wire(path, 115_200, true, false, passes)?;
        let (rows, dec): (Rows, _) = (Rows::default(), Mutex::new(Decoder::default()));
        let r2 = rows.clone();
        let id = road.hub.attach(Role::Local, Box::new(move |d| {
            let Delivery::Bytes(b) = d else { return true };
            for f in lock(&dec).feed(&b, Instant::now()) {
                // bit 0 of the flags: the value holds (docs/protocol.md, SETTING)
                let (t::SETTING, [lo, hi, flags, a, b, c, d, ..]) = (f.ty, &f.payload[..]) else { continue };
                if flags & 1 == 1 {
                    lock(&r2).insert(u16::from_le_bytes([*lo, *hi]), (i32::from_le_bytes([*a, *b, *c, *d]), Instant::now()));
                }
            }
            true
        }));
        let r = Real { road, id, rows, asked: Mutex::new(Instant::now()) };
        r.road.hub.from_client(id, &frame(t::HELLO, 1, &[1, 6, 0, 4, 0]));
        if !until(OLD, || r.road.hub.session_open()) {
            return Err("the radio is silent".into());
        }
        let on = |v| if v == 0 { "off" } else { "on" };
        for (row, want) in std::iter::once((TX_LOCK, 1)).chain(STARTS_TX.iter().map(|r| (*r, 0))) {
            r.ask(row);
            until(OLD, || lock(&r.rows).contains_key(&row));
            let name = name(row);
            match lock(&r.rows).get(&row) {
                Some((v, _)) if *v == want => {}
                Some(_) => return Err(format!("{name} is {} on the radio. Turn it {} there first", on(1 - want), on(want))),
                None => return Err(format!("the radio doesn't say whether {name} is {}", on(want))),
            }
        }
        Ok(r)
    }
    fn ask(&self, row: u16) { self.road.hub.from_client(self.id, &frame(t::SET_GET, 2, &row.to_le_bytes())); }
    /// Every tenth of a second or so: reads the TX lock again when it is time. An error ends the run.
    pub fn watch(&self) -> Result<(), String> {
        if let Some(f) = lock(&self.road.end).as_ref() {
            return Err(format!("the radio is gone. {}", f.why));
        }
        match lock(&self.rows).get(&TX_LOCK) {
            Some((1, at)) if at.elapsed() <= OLD => {}
            Some((1, _)) | None => return Err("TX lock can't be read any more".into()),
            Some(_) => return Err("TX lock was switched off on the radio".into()),
        }
        let mut asked = lock(&self.asked);
        if asked.elapsed() >= ASK {
            *asked = Instant::now();
            self.ask(TX_LOCK);
        }
        Ok(())
    }
}

fn until(most: Duration, there: impl Fn() -> bool) -> bool {
    let t0 = Instant::now();
    while !there() {
        if t0.elapsed() > most {
            return false;
        }
        std::thread::sleep(Duration::from_millis(10));
    }
    true
}
/// The rows' names in the radio's menu.
fn name(row: u16) -> &'static str {
    match row {
        TX_LOCK => "TX lock",
        4127 => "CW beacon",
        16928 => "APRS beacon",
        16932 => "KISS TNC",
        16890 => "VOX",
        16793 => "PTT by USB RTS",
        _ => "a row that lets the radio send by itself",
    }
}

#[cfg(all(test, unix))]
#[path = "real_tests.rs"]
mod tests;

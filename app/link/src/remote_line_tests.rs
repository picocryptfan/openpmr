//! What a slow line and one that stood still carry, in made-up time: no test here sleeps.
use super::*;
use crate::sound::unpack;

fn audio(n: u16) -> Delivery {
    let mut p = n.to_le_bytes().to_vec();
    p.push(FORMAT);
    p.extend((0..240).flat_map(|i| ((((n as f64 * 240.0 + i as f64) * 0.35).sin() * 8000.0) as i16).to_le_bytes()));
    Delivery::Bytes(frame(t::AUDIO, 0, &p))
}
fn row(n: u16) -> Delivery {
    let mut p = n.to_le_bytes().to_vec();
    p.resize(1415, 100);
    Delivery::Bytes(frame(t::SPECTRUM, 0, &p))
}
fn asks(o: &Outbox) { [2, 3, STREAM_AUDIO].iter().for_each(|s| o.wants(*s, true)) }
/// What a message costs on the way beside its own bytes: WebSocket, TLS, TCP and IP.
const WRAP: usize = 4 + 22 + 52;

/// `bits` a second and 40 ms each way, for `secs`: when each frame of sound and each row arrived, ms after it was made.
fn over(bits: f64, secs: u64) -> (Vec<(u16, u64)>, Vec<(u16, u64)>) {
    let t0 = Instant::now();
    let at = |ms: u64| t0 + Duration::from_millis(ms);
    let (o, mut talker, mut pace) = (Outbox::default(), Talker::new(t0), Pace::new(t0));
    asks(&o);
    let mut free = 0f64; // when the line has sent all that was written to it
    let mut echoes: VecDeque<(u64, Vec<u8>)> = VecDeque::new();
    let (mut sound, mut rows) = (Vec::new(), Vec::new());
    for ms in 0..secs * 1000 {
        if ms % 20 == 0 {
            assert!(o.put_at(audio((ms / 20) as u16), at(ms)));
        }
        if ms % 66 == 0 {
            assert!(o.put_at(row((ms / 66) as u16), at(ms)));
        }
        if ms % 5 != 0 {
            continue;
        }
        while echoes.front().map_or(false, |e| e.0 <= ms) {
            let b = echoes.pop_front().unwrap().1;
            talker.echoed(&b, at(ms));
            pace.echoed(&b, at(ms));
        }
        let mut write = |n: usize| {
            free = free.max(ms as f64) + (n + WRAP) as f64 * 8000.0 / bits;
            free as u64 + 40
        };
        let held = talker.held(at(ms));
        while let Some(b) = next_out(&o, &mut talker, &pace, true, held, at(ms)) {
            let there = write(b.len());
            let echo = if b[0] == MARK {
                let (first, _, l) = unpack(&b).unwrap();
                (0..l.len() as u16).for_each(|i| sound.push((first + i, there - (first + i) as u64 * 20)));
                talker.echo(at(ms))
            } else {
                let n = u16::from_le_bytes([b[6], b[7]]);
                rows.push((n, there - n as u64 * 66));
                Some(pace.sent(at(ms)))
            };
            if let Some(e) = echo {
                echoes.push_back((write(e.len()) + 40, e));
            }
        }
        if let Some(e) = o.row_waits().then(|| pace.probe(at(ms))).flatten() {
            echoes.push_back((write(e.len()) + 40, e));
        }
    }
    (sound, rows)
}

#[test]
fn on_a_line_of_40_kbit_the_sound_has_no_gap_and_the_rows_give_way() {
    let (sound, rows) = over(40_000.0, 60);
    let gaps = sound.windows(2).filter(|w| w[1].0 != w[0].0 + 1).count();
    let late = sound.iter().map(|s| s.1).max().unwrap();
    println!("40 kbit/s: {gaps} gaps, the latest sound {late} ms, {} of 910 rows, the oldest {} ms", rows.len(), rows.iter().map(|r| r.1).max().unwrap());
    assert_eq!(gaps, 0);
    // the player waits for sound up to `MOST` ms after the quickest (sound.rs): later than that would be a gap to the ear
    assert!(sound.len() > 2950 && (late as f64) < crate::sound::MOST, "{} frames, {late} ms", sound.len());
    assert!((10..300).contains(&rows.len()), "{} rows", rows.len());
}

#[test]
fn a_good_line_carries_every_row() {
    let (sound, rows) = over(1_000_000.0, 20);
    println!("1 Mbit/s: {} of 304 rows", rows.len());
    assert!(rows.len() > 290 && sound.windows(2).all(|w| w[1].0 == w[0].0 + 1));
    assert!(rows.iter().map(|r| r.1).max().unwrap() < 300);
}

#[test]
fn after_a_stall_come_the_newest_and_every_word() {
    let t0 = Instant::now();
    let at = |ms: u64| t0 + Duration::from_millis(ms);
    let o = Outbox::default();
    asks(&o);
    for ms in 0..60_000u64 {
        if ms % 20 == 0 {
            o.put_at(audio((ms / 20) as u16), at(ms));
        }
        if ms % 66 == 0 {
            o.put_at(row((ms / 66) as u16), at(ms));
        }
        if ms % 250 == 0 {
            o.put_at(Delivery::Bytes(frame(t::METERS, (ms / 250) as u8, &[0; 8])), at(ms));
        }
        if ms == 59_000 {
            o.put_at(Delivery::Bytes(frame(t::TX_STATE, 9, &[0; 8])), at(ms));
        }
        if ms % 1000 == 0 {
            o.put_at(Delivery::Bytes(frame(t::STATE, (ms / 1000) as u8, &[0; 15])), at(ms));
        }
    }
    let now = at(60_000);
    let (mut talker, mut pace) = (Talker::new(t0), Pace::new(t0));
    let p = pace.probe(now).unwrap();
    pace.echoed(&p, now);
    let l: Vec<Vec<u8>> = std::iter::from_fn(|| next_out(&o, &mut talker, &pace, true, false, now)).collect();
    let of = |ty: u8| l.iter().filter(|b| b[0] != MARK && b[4] == ty).collect::<Vec<_>>();
    assert_eq!(of(t::STATE).iter().map(|b| b[5]).collect::<Vec<_>>(), (0..60).collect::<Vec<u8>>(), "every word, in its order");
    assert!(l[..60].iter().all(|b| b[4] == t::STATE), "and before all else");
    assert_eq!(of(t::METERS).iter().map(|b| b[5]).collect::<Vec<_>>(), [(59_750u64 / 250) as u8], "the last reading");
    assert_eq!(of(t::TX_STATE).len(), 1, "rows never push it out");
    assert!(of(t::SPECTRUM).iter().all(|b| u16::from_le_bytes([b[6], b[7]]) >= 905), "no row older than 250 ms");
    let first = l.iter().find(|b| b[0] == MARK).map(|b| unpack(b).unwrap().0).unwrap();
    assert!(first as u64 * 20 >= 59_000, "no sound older than a second: {first}");
    // and when the radio's own sound stopped with the line, the old rest of it goes nowhere
    o.put_at(audio(7), at(60_000));
    assert!(o.sound_at(3, at(61_500)).is_none());
}

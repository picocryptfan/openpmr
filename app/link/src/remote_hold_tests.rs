// What must hold at home while a device is paired: nothing changes under something that may send by itself, a person or a
// program at home comes first, and the lines, the list and the names are kept as said. Loopback and the stand-in radio.
use super::*;
use crate::hub::{KEY_HOLD, LOOP_HOLD, PING_EVERY};

const S: fn(u64) -> Duration = Duration::from_secs;

fn raw_ws(d: &mut Dev, b: &[u8]) -> io::Result<()> { d.r.ws.get_mut().write_all(b).and_then(|_| d.r.ws.get_mut().flush()) }
impl Desk {
    fn went(&self, ty: u8) -> usize { lock(&self.radio).seen.iter().filter(|(_, f)| f.ty == ty).count() }
    /// The hub's answer to the device's last frame when it is an ERROR: code and detail.
    fn no(&self) -> Option<(u8, u8)> { lock(&self.dev.1).last().filter(|f| f.ty == t::ERROR).map(|f| (f.payload[0], f.payload[3])) }
    fn set(&self, row: u16, v: i32) {
        lock(&self.radio).rows.insert(row, v);
        self.later(PING_EVERY);
    }
}

#[test]
fn no_change_from_afar_while_a_row_that_sends_by_itself_is_on() {
    for (i, r) in STARTS_TX.iter().enumerate() {
        let d = Desk::new();
        d.set(*r, 10);
        d.dev(t::CONTROL, &[1]);
        assert_eq!((d.holds(), d.no()), (false, Some((ERR_BUSY, why::ROW + i as u8))), "row {r}");
        assert_eq!(d.hub.holds_off(), r.to_string());
        // turned off at the radio's front panel: free again; on again under a device in control: nothing more changes
        d.set(*r, 0);
        assert_eq!(d.hub.holds_off(), "");
        d.dev(t::CONTROL, &[1]);
        assert!(d.holds());
        d.dev(t::STATE_SET, &tune(7_100_000));
        assert_eq!(d.went(t::STATE_SET), 1);
        d.set(*r, 1);
        d.dev(t::STATE_SET, &[0x05, 0x40, 0x0D, 0x9A, 0x08, 4]);
        assert_eq!(d.no(), Some((ERR_BUSY, why::ROW + i as u8)));
        d.dev(t::SET_VALUE, &row(REMOTE_ROWS[0].0, 5));
        assert_eq!(d.no(), Some((ERR_BUSY, why::ROW + i as u8)));
        assert_eq!((d.went(t::STATE_SET), d.went(t::SET_VALUE)), (1, 0), "row {r}");
    }
}

#[test]
fn a_row_the_radio_pushes_counts_at_once() {
    let d = Desk::new();
    d.dev(t::CONTROL, &[1]);
    d.push(t::SETTING, &[&STARTS_TX[1].to_le_bytes()[..], &[3, 10, 0, 0, 0]].concat());
    d.dev(t::STATE_SET, &tune(7_100_000));
    assert_eq!(d.went(t::STATE_SET), 0);
    assert_eq!(d.no(), Some((ERR_BUSY, why::ROW + 1)));
}

#[test]
fn no_change_from_afar_until_the_radio_has_told_the_rows() {
    let d = Desk::new();
    lock(&d.radio).quiet = true;
    d.page(t::HELLO, &[1, 6, 0, 4, 0]); // a new session on the radio: what was known is over
    d.later(S(300));
    d.dev(t::CONTROL, &[1]);
    assert_eq!((d.holds(), d.no()), (false, Some((ERR_BUSY, why::NOT_KNOWN))));
    lock(&d.radio).quiet = false;
    d.later(PING_EVERY);
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
    // a radio without those rows says so, and nothing of them can send
    let d = Desk::new();
    lock(&d.radio).no_rows = true;
    d.page(t::HELLO, &[1, 6, 0, 4, 0]);
    d.later(PING_EVERY);
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
}

#[test]
fn no_change_from_afar_while_a_schedule_or_replies_run() {
    for (ty, p) in [(t::WSPR_STATE, vec![1, 0, 5]), (t::JS8_TX, vec![0, 0, 0, 0, 2]), (t::FT8_TX, vec![1])] {
        let d = Desk::new();
        d.push(ty, &p);
        d.dev(t::CONTROL, &[1]);
        assert_eq!((d.holds(), d.no()), (false, Some((ERR_BUSY, why::SENDING))), "{ty:#x}");
    }
}

#[test]
fn after_a_key_up_at_home_the_device_waits_longer_than_the_next_one_takes() {
    // the radio's own: a mic, A-CALL or the voice keyer's loop, whose longest gap is in keyer.h
    let gap = include_str!("../../../firmware/keyer/keyer.h").lines().find_map(|l| l.strip_prefix("#define KEYER_LOOP_GAP_MS_MAX")).unwrap();
    assert!(LOOP_HOLD > Duration::from_millis(gap.trim().trim_end_matches('u').parse().unwrap()));
    let d = Desk::new();
    d.dev(t::CONTROL, &[1]);
    d.push(t::PTT_STATE, &[1, 0, 0]);
    assert!(!d.holds());
    d.later(S(200)); // a long over: the wait counts from its end
    d.push(t::PTT_STATE, &[0, 0, 0]);
    d.dev(t::CONTROL, &[1]);
    assert_eq!(d.dev_access(), Some(vec![LISTEN, REASON_TAKEN_BACK, 125]), "the seconds left go with the answer");
    d.later(LOOP_HOLD - Duration::from_millis(1100));
    d.dev(t::CONTROL, &[1]);
    assert_eq!(d.dev_access(), Some(vec![LISTEN, REASON_TAKEN_BACK, 2]), "a part of a second counts as one");
    d.later(Duration::from_millis(100));
    d.dev(t::CONTROL, &[1]);
    assert_eq!(d.dev_access(), Some(vec![LISTEN, REASON_TAKEN_BACK, 1]));
    assert!(!d.holds());
    d.later(S(1));
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
    // the page's
    let d = Desk::new();
    d.page(t::PTT, &[1]);
    d.later(Duration::from_millis(900));
    d.page(t::PTT, &[0]);
    d.later(KEY_HOLD - S(1));
    d.dev(t::CONTROL, &[1]);
    assert_eq!((d.holds(), d.dev_access()), (false, Some(vec![LISTEN, REASON_TAKEN_BACK, 1])));
    d.later(S(1));
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
}

#[test]
fn no_control_from_afar_while_a_program_is_connected() {
    let d = Desk::new();
    d.page(t::CONTROL, &[1]);
    d.hub.programs(1);
    d.later(HOME_IDLE);
    d.dev(t::CONTROL, &[1]);
    assert_eq!((d.holds(), d.hub.holds_off()), (false, "program".to_string()));
    d.hub.programs(0);
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
}

#[test]
fn the_program_server_counts_its_programs_for_the_hub() {
    let rig = Rig::new();
    let link = Arc::new(crate::hub::HubLink::with_slot(rig.slot()));
    crate::rigctld::Link::clients(&*link, 1);
    assert_eq!(rig.hub.holds_off(), "program");
    crate::rigctld::Link::clients(&*link, 0);
    assert_ne!(rig.hub.holds_off(), "program");
}

#[test]
fn a_hand_shows_under_a_stream_of_the_devices_changes() {
    let mode = |hz: u32, m: u8| [&[0x05][..], &hz.to_le_bytes(), &[m]].concat();
    for flip in [0, 1] {
        let d = Desk::new();
        d.dev(t::CONTROL, &[1]);
        let steps = (0..6u32).take_while(|i| {
            let m = 1 - (*i as u8 % 2) * flip;
            d.dev(t::STATE_SET, &mode(HZ, m));
            d.later(Duration::from_millis(250));
            d.push(t::STATE, &state(HZ + 50 * (i + 1), m, 0));
            d.holds()
        });
        assert!(steps.count() < 6, "the knob, with the mode changed too: {flip}");
        let d = Desk::new();
        d.dev(t::CONTROL, &[1]);
        let turns = (0..3).take_while(|_| {
            d.dev(t::STATE_SET, &mode(HZ, 1));
            d.later(Duration::from_millis(250));
            d.push(t::SETTING, &[0xF1, 0x43, 3, 1, 0, 0, 0]);
            d.holds()
        });
        assert!(turns.count() < 3, "a menu row");
    }
}

/// The real radio pushes its clock's rows as the time goes, the second once a second. Taken for a hand, no device ever tuned.
#[test]
fn the_radios_clock_is_no_hand() {
    let pushed = |row: u16, v: u8| [&row.to_le_bytes()[..], &[3, v, 0, 0, 0]].concat();
    let table = include_str!("../../../web/settings-table.js");
    for (row, name) in [(4123, "Time: hour"), (4124, "Time: minute"), (4125, "Time: second")] {
        assert!(table.lines().any(|l| l.trim_start().starts_with(&format!("[{row},")) && l.contains(name)), "{name} is row {row}");
    }
    let d = Desk::new();
    for i in 0..10u8 {
        d.push(t::SETTING, &pushed(4125, i));
        d.later(Duration::from_millis(500));
    }
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds(), "nobody was at the radio: the device gets control");
    for row in [4123, 4124, 4125, 4125] {
        d.push(t::SETTING, &pushed(row, 7));
        assert!(d.holds(), "row {row}");
    }
    for row in [4122, 4126] {
        let d = Desk::new();
        d.dev(t::CONTROL, &[1]);
        assert!(d.holds());
        d.push(t::SETTING, &pushed(row, 7));
        assert!(!d.holds(), "row {row} was turned by somebody");
    }
}

/// On the real radio, beside a busy computer, the row "Mode" came so late after a device's own change of mode that it was
/// taken for a hand, and the next change was refused.
#[test]
fn a_row_that_comes_late_after_a_devices_change_is_no_hand() {
    let pushed = |row: u16, v: u8| [&row.to_le_bytes()[..], &[3, v, 0, 0, 0]].concat();
    let table = include_str!("../../../web/settings-table.js");
    assert!(table.lines().any(|l| l.trim_start().starts_with("[4145,") && l.contains("\"Mode\"")), "row 4145 is Mode");
    let set = |ms: u64| {
        let d = Desk::new();
        d.dev(t::CONTROL, &[1]);
        d.dev(t::STATE_SET, &[&[0x05][..], &HZ.to_le_bytes(), &[2]].concat());
        d.later(Duration::from_millis(ms));
        assert!(d.holds());
        d
    };
    for ms in [0, 900, 1900, 2400, 20_000] {
        let d = set(ms);
        d.push(t::SETTING, &pushed(4145, 2));
        assert!(d.holds(), "the mode's own row, {ms} ms after");
        d.push(t::STATE, &state(HZ, 3, 0));
        assert!(!d.holds(), "another mode is somebody at the radio, {ms} ms after");
    }
    for (ms, excused) in [(1900, true), (2400, true), (2600, false)] {
        let d = set(ms);
        d.push(t::SETTING, &pushed(4126, 7));
        assert_eq!(d.holds(), excused, "a row {ms} ms after");
        d.push(t::SETTING, &pushed(4126, 8));
        assert!(!d.holds(), "the same row again is turned by hand, {ms} ms after");
    }
}

#[test]
fn a_dial_that_moves_after_a_mode_is_no_hand_twice_a_second_at_most() {
    let d = Desk::new();
    d.dev(t::CONTROL, &[1]);
    for i in 0..3u32 {
        let m = i as u8 % 2; // it was 1, so each one is another mode
        d.dev(t::STATE_SET, &[&[0x05][..], &HZ.to_le_bytes(), &[m]].concat());
        d.push(t::STATE, &state(HZ + 50 * (i + 1), m, 0));
        assert_eq!(d.holds(), i < 2, "move {i}: the third within a second is somebody at the radio");
        d.later(Duration::from_millis(100));
    }
}

#[test]
fn a_stop_from_afar_ends_the_pages_tune() {
    let d = Desk::new();
    d.page(t::CONTROL, &[1]);
    d.page(t::TUNER_CTL, &[1]);
    d.push(t::TUNER_STATE, &[2]);
    d.dev(t::PTT, &[0]);
    assert!(lock(&d.radio).seen.iter().any(|(_, f)| f.ty == t::TUNER_CTL && f.payload == [0]));
}

#[test]
fn an_update_goes_on_alone_with_a_device_that_asks_all_the_time() {
    let d = Desk::new();
    d.page(t::CONTROL, &[1]);
    d.page(t::UPDATE_BEGIN, &[0; 39]);
    lock(&d.radio).seen.clear();
    for i in 0..1000u32 {
        d.page(t::UPDATE_CHUNK, &[&(i * 32).to_le_bytes()[..], &[0; 36]].concat());
        assert_eq!(Desk::last(&d.page.1, t::UPDATE_ACK).unwrap()[..4], (i * 32).to_le_bytes(), "each answer reaches the page");
        d.dev(t::STATE_GET, &[]);
        assert_eq!(d.no(), Some((ERR_BUSY, why::UPDATING)));
        assert_eq!(d.hub.holds_off(), "update", "the page says what is in the way");
        d.dev(t::CHAN_READ, &[0, 0, 1, 0]);
        d.dev(t::SUBSCRIBE, &[1, 5, 0, 0]);
        d.later(Duration::from_millis(20));
    }
    let g = lock(&d.radio).seen.iter().filter(|(_, f)| f.ty != t::UPDATE_CHUNK && f.ty != t::PING).count();
    assert_eq!(g, 0);
    // a stop still goes while something is sent, and all of it goes on after
    d.push(t::PTT_STATE, &[1, 0, 0]);
    d.dev(t::PTT, &[0]);
    assert_eq!(d.went(t::PTT), 1);
    d.push(t::PTT_STATE, &[0, 0, 0]);
    d.later(S(30));
    d.dev(t::STATE_GET, &[]);
    assert_eq!(d.went(t::STATE_GET), 1);
}

#[test]
fn a_message_in_endless_pieces_ends_with_the_line() {
    let rig = Rig::new();
    let s = rig.server();
    let mut d = paired(&s, Level::Listen);
    raw_ws(&mut d, &[0x02, 0x80, 0, 0, 0, 0]).unwrap();
    let sent = Arc::new(AtomicU64::new(0));
    let n = sent.clone();
    let th = std::thread::spawn(move || {
        let t0 = Instant::now();
        while t0.elapsed() < W * 2 {
            n.fetch_add(1, Ordering::Relaxed);
            if raw_ws(&mut d, &[0x00, 0x80, 0, 0, 0, 0]).is_err() {
                return true;
            }
            std::thread::sleep(Duration::from_millis(2));
        }
        false
    });
    assert!(soon(|| sent.load(Ordering::Relaxed) > 100));
    rig.later(IDLE);
    assert!(soon(|| s.conns() == 0), "the idle limit");
    assert!(th.join().unwrap());
}

#[test]
fn the_one_key_also_takes_a_device_that_left_a_moment_ago() {
    let rig = Rig::new();
    let dir = folder("cut-back");
    let r = Remotes::default();
    r.switch(rig.slot(), &dir, "127.0.0.1:0".parse().unwrap(), true).unwrap();
    r.code(true).unwrap();
    let own = Own::make().unwrap();
    let (addr, pin, digits) = {
        let g = lock(&r.server);
        let s = g.as_ref().unwrap();
        (s.addr(), s.pin(), code(s))
    };
    let mut l = Remote::connect(addr, None, &own).unwrap();
    l.pair(&digits, "visitor").unwrap();
    assert!(soon(|| r.status(&dir).unwrap().devices[0].here));
    l.close();
    assert!(soon(|| !r.status(&dir).unwrap().devices[0].here));
    r.cut(&dir).unwrap();
    assert!(r.status(&dir).unwrap().devices[0].rec.cut);
    let a = Remote::connect(addr, Some(&pin), &own).unwrap().hello().unwrap();
    assert_eq!((a.ok, a.why.as_str()), (false, "cut"));
    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn a_paired_device_gets_a_seat_whatever_strangers_or_a_cut_device_hold() {
    let rig = Rig::new();
    let s = rig.server();
    let (bad, good) = (paired(&s, Level::Listen), paired(&s, Level::Listen));
    let (bad, good) = (bad.own.clone(), good.own.clone());
    lock(&s.sh.store).set(&bad.pin(), |p| p.cut = true).unwrap();
    s.end(&|_| true, "cut");
    assert!(soon(|| s.conns() == 0));
    // a cut device's lines count against its address, as a stranger's
    // (counted at the server: on a slow computer the first are past their 5 s before the last come)
    let cut: Vec<_> = (0..24).map(|_| (Remote::connect(s.addr(), Some(&s.pin()), &bad).ok(), s.conns())).collect();
    assert!(cut.iter().all(|c| c.1 <= MAX_STRANGERS), "{:?}", cut.iter().map(|c| c.1).collect::<Vec<_>>());
    drop(cut);
    assert!(soon(|| s.conns() == 0));
    let mut held = Vec::new();
    for host in 2..5u8 {
        for _ in 0..MAX_STRANGERS {
            let k = socket2::Socket::new(socket2::Domain::IPV4, socket2::Type::STREAM, None).unwrap();
            k.bind(&SocketAddr::from(([127, 0, 0, host], 0)).into()).unwrap();
            k.connect(&s.addr().into()).unwrap();
            held.push(k);
        }
    }
    assert!(soon(|| s.conns() == MAX_CONNS - KEPT));
    let _d = Dev::again(&s, &good); // it asserts the welcome
}

#[test]
fn a_second_device_of_a_name_gets_a_number_and_seen_is_written_once_a_minute() {
    let rig = Rig::new();
    let s = rig.server();
    let a = paired(&s, Level::Listen);
    let b = paired(&s, Level::Listen);
    let name = |o: &Own| lock(&s.sh.store).find(&o.pin()).unwrap().name.clone();
    assert!(soon(|| name(&a.own) == "test device" && name(&b.own) == "test device 2"));
    let seen = |o: &Own| lock(&s.sh.store).find(&o.pin()).unwrap().seen_s;
    let first = seen(&a.own);
    rig.wall.fetch_add(SEEN_EVERY - 1, Ordering::Relaxed);
    let own = a.own.clone();
    let _d = Dev::again(&s, &own);
    assert_eq!(seen(&own), first);
    rig.wall.fetch_add(1, Ordering::Relaxed);
    let _d = Dev::again(&s, &own);
    assert_eq!(seen(&own), first + SEEN_EVERY);
}

#[test]
fn two_devices_whose_names_never_come_are_told_apart() {
    let rig = Rig::new();
    let s = rig.server();
    let named = [0, 1].map(|_| {
        let own = Own::make().unwrap();
        s.new_code().unwrap();
        let mut r = Remote::connect(s.addr(), None, &own).unwrap();
        let _ = r.pair(&code(&s), &"x".repeat(MAX_MESSAGE + 1)); // the name comes last, and this one is not taken
        let name = lock(&s.sh.store).find(&own.pin()).unwrap().name.clone();
        name
    });
    assert_eq!(named, [clean_name(""), clean_name("") + " 2"]);
}

#[test]
fn a_channel_goes_out_without_the_dmr_id_and_the_raw_record() {
    let tags = [&[3, 0][..], &[0x01, 4, 1, 2, 3, 4], &[0x10, 3, 9, 9, 9], &[0x11, 1, 5], &[0x7F, 2, 9, 9], &[0x03, 1, 4]].concat();
    let o = Outbox::default();
    assert!(o.put(Delivery::Bytes(frame(t::CHAN, 7, &tags))));
    let f = one_frame(&o.take().unwrap()).unwrap();
    assert_eq!((f.seq, f.payload), (7, [&[3, 0][..], &[0x01, 4, 1, 2, 3, 4], &[0x11, 1, 5], &[0x03, 1, 4]].concat()));
    assert_eq!(channel_told(&[3, 0, 0x10, 200, 9]), vec![3, 0], "a tag cut short isn't told");
}

#[test]
fn the_certificate_and_the_pairing_messages_name_nobody() {
    let own = Own::make().unwrap();
    let der = unhex(&own.cert).unwrap();
    assert!(!der.windows(7).any(|w| w.eq_ignore_ascii_case(b"openpmr")));
    // the wrong code: the device ends it before its name is said, and the list stays empty
    let rig = Rig::new();
    let s = rig.server();
    s.new_code().unwrap();
    let wrong = if code(&s) == "00000000" { "00000001" } else { "00000000" };
    assert!(Remote::connect(s.addr(), None, &own).unwrap().pair(wrong, "a computer's name").is_err());
    assert!(lock(&s.sh.store).list().is_empty());
    // its name goes in one place, after the check of the computer's own confirmation
    let src = include_str!("remote.rs");
    let pair = &src[src.find("pub fn pair(&mut self").unwrap()..];
    let pair = &pair[..pair.find("\n    }\n").unwrap()];
    assert_eq!(pair.matches("name.into()").count(), 1);
    assert!(pair.find("not the computer with the code").unwrap() < pair.find("name.into()").unwrap());
}

/// The connector's words for what is in the way at home are the page's, and there is one for each row of `STARTS_TX`.
#[test]
fn the_page_and_the_connector_say_the_same_about_what_is_in_the_way() {
    let page = include_str!("../../../web/link.js");
    let (rows, others): (Vec<u8>, _) = ((0..STARTS_TX.len()).map(|i| why::ROW + i as u8).collect(), [why::NOT_KNOWN, why::SENDING, why::UPDATING]);
    let mut seen = Vec::new();
    for d in rows.into_iter().chain(others) {
        let said = crate::hub::busy(d);
        let (name, row) = (said.trim_end_matches(" is on at home. Turn it off there to tune from here."), d >= why::ROW);
        let q = if row { format!("0x{d:X}: row('{name}')") } else if said.contains('\'') { format!("0x{d:X}: \"{said}\"") } else { format!("0x{d:X}: '{said}'") };
        assert!(page.contains(&q), "{q}");
        assert!(!seen.contains(&said) && said != crate::hub::busy(0), "{d:X}");
        assert!(!crate::hub::near(said).contains("home") && !crate::hub::near(said).contains("there"), "{d:X}");
        seen.push(said);
    }
    assert_eq!(crate::hub::used(100), "Your radio was used at home. Tuning from here in 1:40.");
    assert_eq!(crate::hub::near(crate::hub::busy(why::ROW + 1)), "The APRS beacon is on. Turn it off to tune from here.");
}

/// A row whose words change and whose value doesn't was turned by nobody: the satellite's next pass, and the watts that the
/// radio gives at the frequency a device has just tuned to.
#[test]
fn words_that_change_by_themselves_are_no_hand() {
    let pushed = |row: u16, v: u8, words: &str| [&row.to_le_bytes()[..], &[3, v, 0, 0, 0, 0, 0, 0, 0, 15, 0, 0, 0, words.len() as u8], words.as_bytes()].concat();
    let table = include_str!("../../../web/settings-table.js");
    for (row, name) in [(4116, "Satellite"), (16697, "Tune power"), (17373, "Power in watts")] {
        assert!(table.lines().any(|l| l.trim_start().starts_with(&format!("[{row},")) && l.contains(&format!("\"{name}\""))), "{name} is row {row}");
    }
    for (row, words) in [(4116, ["ISS 12:10Z 40deg", "ISS now 40deg", "ISS ..."]), (17373, ["20W", "15W MAX (20)", "~18W"])] {
        let d = Desk::new();
        d.push(t::SETTING, &pushed(row, 3, "before"));
        d.later(S(6));
        d.dev(t::CONTROL, &[1]);
        assert!(d.holds());
        for (i, w) in words.iter().enumerate() {
            d.dev(t::STATE_SET, &tune(7_100_000 + 3_000_000 * i as u32));
            d.push(t::SETTING, &pushed(row, 3, w));
            assert!(d.holds(), "row {row}: {w}");
            d.later(S(2));
        }
        d.later(S(1)); // past the time in which a device's change may still move a row
        d.push(t::SETTING, &pushed(row, 4, words[0]));
        assert!(!d.holds(), "row {row} turned by somebody");
        // somebody turned it, and the page read it before the radio's own push came
        d.later(S(60));
        d.dev(t::CONTROL, &[1]);
        assert!(d.holds());
        d.push(t::SETTING, &{
            let mut read = pushed(row, 5, words[1]);
            read[2] = 1;
            read
        });
        assert!(d.holds(), "row {row}: an answer is no hand");
        d.push(t::SETTING, &pushed(row, 5, words[1]));
        assert!(!d.holds(), "row {row} turned by somebody, and read first");
    }
}

/// The table says itself which rows' words or range the radio may make up as it goes: each is in `WORDS_MOVE`, or here
/// with what alone moves it. A new one has to be put in one of the two.
#[test]
fn every_row_whose_words_may_move_is_known() {
    let table = include_str!("../../../web/settings-table.js");
    let list = |name: &str| -> Vec<u16> {
        let l = table.lines().find_map(|l| l.trim_start().strip_prefix(&format!("{name}: ["))).unwrap();
        l[..l.find(']').unwrap()].split(',').map(|n| n.trim().parse().unwrap()).collect()
    };
    let by_hand = [
        (16463, "Line in gain: the choice of microphone"),
        (4152, "Point step: the board"),
        (4153, "Point watts: its value"),
    ];
    let mut rows: Vec<u16> = ["live", "glue", "tenths"].iter().flat_map(|n| list(n)).collect();
    rows.sort();
    rows.dedup();
    let mut known: Vec<u16> = crate::hub::WORDS_MOVE.iter().copied().chain(by_hand.iter().map(|r| r.0)).collect();
    known.sort();
    assert_eq!(rows, known);
}

/// The hub asks for the value of each row of `WORDS_MOVE` once, before its words first move.
#[test]
fn the_first_words_that_move_are_no_hand_either() {
    let d = Desk::new();
    d.later(S(6));
    d.dev(t::CONTROL, &[1]);
    assert!(d.holds());
    // the stand-in radio has answered 0
    d.push(t::SETTING, &[&4116u16.to_le_bytes()[..], &[3, 0, 0, 0, 0, 0, 0, 0, 0, 15, 0, 0, 0, 3], b"ISS"].concat());
    assert!(d.holds(), "the first pass that begins");
}

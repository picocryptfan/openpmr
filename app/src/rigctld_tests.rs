// rigctld.rs on a fake link: each command, its mapping onto the link and Hamlib's error codes; the server over TCP,
// a client that drops while keyed, the page bridge, and Hamlib's own rigctl (model 2) when it is installed.
use super::*;
use std::io::{BufRead, BufReader, Read, Write};
use std::time::Instant;

/// A radio behind the link: STATE as the firmware keeps it, the latest METERS, the tuner row, and every op asked.
struct Fake {
    st: Mutex<Answer>,
    meters: Mutex<Answer>,
    tuner: Mutex<i32>,
    /// "100 % means 20 W"; None: a radio without the row.
    pct: Mutex<Option<i32>>,
    ops: Mutex<Vec<Op>>,
    fail: Mutex<Option<LinkErr>>,
    refuse: Mutex<Option<u8>>,
    /// STATE panics, as any bug in a client's thread could.
    boom: Mutex<bool>,
}

fn fake() -> Arc<Fake> {
    Arc::new(Fake {
        st: Mutex::new(Answer {
            rx_hz: Some(14_074_000),
            tx_hz: Some(14_074_000),
            mode: Some(7),
            flags: Some(0),
            filter_hz: Some(3000),
            power_step: Some(10),
            ..Default::default()
        }),
        meters: Mutex::new(Answer {
            signal_dbm_x10: Some(-930),
            fwd_dw: Some(0),
            swr_x100: Some(0),
            age_ms: Some(200),
            ..Default::default()
        }),
        tuner: Mutex::new(1),
        pct: Mutex::new(None),
        ops: Mutex::new(Vec::new()),
        fail: Mutex::new(None),
        refuse: Mutex::new(None),
        boom: Mutex::new(false),
    })
}

impl Link for Fake {
    fn call(&self, op: Op) -> Result<Answer, LinkErr> {
        self.ops.lock().unwrap().push(op.clone());
        if *self.boom.lock().unwrap() && op == Op::State {
            panic!("test: the link panicked");
        }
        if let Some(e) = self.fail.lock().unwrap().clone() {
            return Err(e);
        }
        let mut st = self.st.lock().unwrap();
        match op {
            Op::State => Ok(st.clone()),
            Op::SetState { fields: f } => {
                let split = st.flags.unwrap() & 2 != 0;
                if let Some(rx) = f.rx_hz {
                    // onto another band: voice on the band's own side, before the message's mode, as the firmware does
                    if rx.abs_diff(st.rx_hz.unwrap()) > 1_000_000 && st.mode.unwrap() < 2 {
                        st.mode = Some((rx >= 10_000_000) as u8);
                    }
                    st.rx_hz = Some(rx);
                    if !split {
                        st.tx_hz = Some(rx); // without split TX is RX, as the firmware keeps it
                    }
                }
                if f.tx_hz.is_some() && split {
                    st.tx_hz = f.tx_hz;
                }
                st.mode = f.mode.or(st.mode);
                st.filter_hz = f.filter_hz.or(st.filter_hz);
                st.power_step = f.power_step.or(st.power_step);
                st.power_dw = if f.power_step.is_some() { None } else { f.power_dw.or(st.power_dw) };
                Ok(st.clone())
            }
            Op::Meters => Ok(self.meters.lock().unwrap().clone()),
            Op::Ptt { on } => {
                if on {
                    if let Some(reason) = *self.refuse.lock().unwrap() {
                        return Err(LinkErr::Refused { reason });
                    }
                }
                st.flags = Some(if on { st.flags.unwrap() | 1 } else { st.flags.unwrap() & !1 });
                Ok(Answer { on: Some(on), ..Default::default() })
            }
            Op::GetSetting { item: 0x43F6 } => match *self.pct.lock().unwrap() {
                Some(v) if v < 0 => Err(LinkErr::Radio { code: -v as u8 }),
                Some(v) => Ok(Answer { value: Some(v), ..Default::default() }),
                None => Err(LinkErr::Radio { code: 3 }),
            },
            Op::GetSetting { .. } => Ok(Answer { value: Some(*self.tuner.lock().unwrap()), ..Default::default() }),
            Op::SetSetting { value, .. } => {
                *self.tuner.lock().unwrap() = value;
                Ok(Answer { value: Some(value), ..Default::default() })
            }
        }
    }
}

impl Fake {
    fn flags(&self, f: u8) { self.st.lock().unwrap().flags = Some(f); }
    fn last(&self) -> Op { self.ops.lock().unwrap().last().unwrap().clone() }
    fn count(&self, op: &Op) -> usize { self.ops.lock().unwrap().iter().filter(|o| *o == op).count() }
}

fn shared(link: Arc<Fake>) -> Shared { Shared::new(link, Some(KEY_QUIET)) }

fn ask(sh: &Shared, line: &str) -> String { sh.handle(1, line).0 }

#[test]
fn chk_vfo_and_dump_state_in_netrigctls_order() {
    let sh = shared(fake());
    assert_eq!(ask(&sh, "\\chk_vfo\n"), "0\n");
    let d = ask(&sh, "\\dump_state\n");
    let lines: Vec<&str> = d.lines().collect();
    assert_eq!(&lines[..3], ["1", "2", "0"]); // protocol 1, model 2, ITU region
    assert_eq!(lines[3], "0.000000 4294967295.000000 0xc2f -1 -1 0x3 0x1");
    assert_eq!(lines[4], "0 0 0 0 0 0 0");
    assert_eq!(&lines[7..11], ["0xc2f 1", "0 0", "0xc2f 0", "0 0"]);
    assert_eq!(&lines[11..17], ["0", "0", "0", "0", "", ""]);
    // has_get_func, has_set_func: TUNER; get_level: RFPOWER, SWR, STRENGTH, RFPOWER_METER_WATTS; set_level: RFPOWER
    assert_eq!(&lines[17..23], ["0x40000000", "0x40000000", "0x8050001000", "0x1000", "0x0", "0x0"]);
    assert!(lines.contains(&"ptt_type=0x1"));
    assert_eq!(*lines.last().unwrap(), "done");
}

#[test]
fn frequency_reads_and_sets_rx() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "f\n"), "14074000\n");
    assert_eq!(ask(&sh, "F 7074000.000000\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { rx_hz: Some(7_074_000), ..Default::default() } });
    assert_eq!(ask(&sh, "\\get_freq\n"), "7074000\n");
    assert_eq!(ask(&sh, "F banana\n"), "RPRT -1\n");
    assert_eq!(ask(&sh, "F -5\n"), "RPRT -1\n");
    assert_eq!(ask(&sh, "F 5000000000\n"), "RPRT -1\n");
}

#[test]
fn mode_and_passband() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "m\n"), "PKTUSB\n3000\n");
    assert_eq!(ask(&sh, "M USB 2400\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { mode: Some(1), filter_hz: Some(2400), ..Default::default() } });
    assert_eq!(ask(&sh, "M LSB 0\n"), "RPRT 0\n"); // RIG_PASSBAND_NORMAL: the filter stays
    assert_eq!(f.last(), Op::SetState { fields: SetFields { mode: Some(0), ..Default::default() } });
    assert_eq!(ask(&sh, "M PKTLSB -1\n"), "RPRT 0\n");
    assert_eq!(ask(&sh, "m\n"), "PKTLSB\n2400\n");
    for (name, code) in [("CW", 2), ("AM", 4), ("FM", 5)] {
        assert_eq!(ask(&sh, &format!("M {name} 0\n")), "RPRT 0\n");
        assert_eq!(f.st.lock().unwrap().mode, Some(code));
    }
    f.st.lock().unwrap().mode = Some(3); // CW reverse is taken as CW
    assert_eq!(ask(&sh, "m\n"), "CW\n2400\n");
    let n = f.ops.lock().unwrap().len();
    assert_eq!(ask(&sh, "M CWR 0\n"), "RPRT -11\n"); // no CW sideband: CW is its own mode
    assert_eq!(ask(&sh, "M RTTY 0\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "M USB 70000\n"), "RPRT -1\n");
    assert_eq!(f.ops.lock().unwrap().len(), n, "a refused mode asks nothing of the link");
    assert_eq!(ask(&sh, "M ?\n"), "LSB USB CW AM FM PKTLSB PKTUSB\n");
    f.st.lock().unwrap().mode = Some(9);
    assert_eq!(ask(&sh, "m\n"), "RPRT -8\n");
}

/// `lines` to a radio on 14.074 MHz in USB, `touch` before the last of them; the mode it ends in.
fn mode_after(lines: &[&str], touch: impl Fn(&mut Answer)) -> String {
    let f = fake();
    f.st.lock().unwrap().mode = Some(1);
    let sh = shared(f.clone());
    let (last, first) = lines.split_last().unwrap();
    for l in first {
        assert_eq!(ask(&sh, l), "RPRT 0\n", "{l}");
    }
    touch(&mut f.st.lock().unwrap());
    assert_eq!(ask(&sh, last), "RPRT 0\n", "{last}");
    ask(&sh, "m").lines().next().unwrap().to_string()
}

#[test]
fn a_mode_set_holds_through_the_next_frequency() {
    let same = |_: &mut Answer| {};
    assert_eq!(mode_after(&["M USB 0", "F 7150000"], same), "USB"); // the mode in use set again counts too
    assert_eq!(mode_after(&["M LSB 0", "F 21200000"], same), "LSB");
    assert_eq!(mode_after(&["M AM 0", "F 7150000"], same), "AM");
    // F alone, and F then M, as before
    assert_eq!(mode_after(&["F 7150000"], same), "LSB");
    assert_eq!(mode_after(&["F 7150000", "M USB 0"], same), "USB");
    // only the next one; the frequency it is on already is none
    assert_eq!(mode_after(&["M USB 0", "F 7150000", "F 3700000"], same), "LSB");
    assert_eq!(mode_after(&["M USB 0", "F 14100000", "F 7150000"], same), "LSB");
    assert_eq!(mode_after(&["M USB 0", "F 14074000", "F 7150000"], same), "USB");
    // not once the mode, the band or the VFO was changed since; a dial turned within the band changes nothing
    assert_eq!(mode_after(&["M USB 0", "F 7150000"], |s| s.rx_hz = Some(14_250_000)), "USB");
    assert_eq!(mode_after(&["M LSB 0", "F 21200000"], |s| s.mode = Some(1)), "USB");
    assert_eq!(mode_after(&["M USB 0", "F 7150000"], |s| s.rx_hz = Some(21_200_000)), "LSB");
    assert_eq!(mode_after(&["M USB 0", "F 7150000"], |s| s.flags = Some(4)), "LSB");
}

#[test]
fn a_busy_radio_never_turns_a_percent_into_a_step() {
    let f = fake();
    let sh = shared(f.clone());
    *f.pct.lock().unwrap() = Some(-7); // busy: whether the row is there isn't known
    for line in ["L RFPOWER 1.0", "\\power2mW 0.5 14074000 USB", "\\mW2power 5000 14074000 USB"] {
        assert_eq!(ask(&sh, line), "RPRT -9\n", "{line}");
    }
    assert!(!f.ops.lock().unwrap().iter().any(|o| matches!(o, Op::SetState { .. })), "a power was set");
    *f.pct.lock().unwrap() = Some(1);
    assert_eq!(ask(&sh, "L RFPOWER 1.0"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { power_dw: Some(200), ..Default::default() } });
}

#[test]
fn a_mode_set_is_kept_for_a_frequency_that_failed() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "M USB 0"), "RPRT 0\n");
    *f.fail.lock().unwrap() = Some(LinkErr::Radio { code: 7 }); // busy: transmitting
    assert_eq!(ask(&sh, "F 7150000"), "RPRT -9\n");
    assert_eq!(ask(&sh, "M LSB 0"), "RPRT -9\n"); // refused: no mode was set
    *f.fail.lock().unwrap() = None;
    assert_eq!(ask(&sh, "F 7150000"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { rx_hz: Some(7_150_000), mode: Some(1), ..Default::default() } });
    assert_eq!(ask(&sh, "F 3700000"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { rx_hz: Some(3_700_000), ..Default::default() } });
}

#[test]
fn vfo_reads_and_only_the_one_in_use_is_set() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "v\n"), "VFOA\n");
    assert_eq!(ask(&sh, "V VFOA\n"), "RPRT 0\n");
    assert_eq!(ask(&sh, "V currVFO\n"), "RPRT 0\n");
    assert_eq!(ask(&sh, "V VFOB\n"), "RPRT -11\n");
    f.flags(4);
    assert_eq!(ask(&sh, "v\n"), "VFOB\n");
    assert_eq!(ask(&sh, "V VFOB\n"), "RPRT 0\n");
}

#[test]
fn split_reads_and_sets_tx_only_in_split() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "s\n"), "0\nNone\n");
    assert_eq!(ask(&sh, "S 0 VFOA\n"), "RPRT 0\n");
    assert_eq!(ask(&sh, "S 1 VFOB\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "I 14080000\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "i\n"), "14074000\n");
    f.flags(2);
    assert_eq!(ask(&sh, "s\n"), "1\nVFOB\n");
    assert_eq!(ask(&sh, "S 1 VFOB\n"), "RPRT 0\n");
    assert_eq!(ask(&sh, "S 0 VFOA\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "I 14080000\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { tx_hz: Some(14_080_000), ..Default::default() } });
    assert_eq!(ask(&sh, "i\n"), "14080000\n");
    assert_eq!(ask(&sh, "x\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "X USB 0\n"), "RPRT -11\n");
}

/// watts-app: by steps as ever, and what the radio says of the power in use; with the radio's row on, watts.
#[test]
fn power_in_watts() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "2 0.4 14074000 PKTUSB\n"), "RPRT -11\n"); // an older radio says no watts
    for pct in [None, Some(0)] {
        *f.pct.lock().unwrap() = pct;
        assert_eq!(ask(&sh, "L RFPOWER 0.4\n"), "RPRT 0\n");
        assert_eq!(f.last(), Op::SetState { fields: SetFields { power_step: Some(10), ..Default::default() } });
        f.st.lock().unwrap().drive_dw = Some(32);
        assert_eq!(ask(&sh, "l RFPOWER\n"), "0.400000\n");
        assert_eq!(ask(&sh, "\\power2mW 0.400 14074000 PKTUSB\n"), "3200\n");
        assert_eq!(ask(&sh, "4 3200 14074000 PKTUSB\n"), "0.400000\n");
        assert_eq!(ask(&sh, "2 0.8 14074000 PKTUSB\n"), "RPRT -11\n"); // another step's watts: not known
        assert_eq!(ask(&sh, "2 0.4 7074000 PKTUSB\n"), "RPRT -11\n"); // nor another band's
        assert_eq!(ask(&sh, "4 5000 14074000 PKTUSB\n"), "RPRT -11\n");
        assert_eq!(ask(&sh, "2 1.5 14074000 PKTUSB\n"), "RPRT -1\n");
    }
    *f.pct.lock().unwrap() = Some(1);
    assert_eq!(ask(&sh, "l RFPOWER\n"), "0.160000\n"); // a step still set: the 3.2 W it gives
    assert_eq!(ask(&sh, "L RFPOWER 0.25\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { power_dw: Some(50), ..Default::default() } });
    assert_eq!(ask(&sh, "l RFPOWER\n"), "0.250000\n");
    assert_eq!(ask(&sh, "2 0.25 7074000 USB\n"), "5000\n"); // any band: the radio's own rule
    assert_eq!(ask(&sh, "4 5000 7074000 USB\n"), "0.250000\n");
    assert_eq!(ask(&sh, "4 25000 7074000 USB\n"), "RPRT -1\n");
    assert_eq!(ask(&sh, "L RFPOWER 0\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { power_dw: Some(1), ..Default::default() } });
}

#[test]
fn levels_from_state_and_meters() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "l RFPOWER\n"), "0.400000\n"); // step 10 of 25
    assert_eq!(ask(&sh, "L RFPOWER 1\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetState { fields: SetFields { power_step: Some(25), ..Default::default() } });
    assert_eq!(ask(&sh, "L RFPOWER 0\n"), "RPRT 0\n"); // held to step 1
    assert_eq!(f.st.lock().unwrap().power_step, Some(1));
    assert_eq!(ask(&sh, "L RFPOWER 1.5\n"), "RPRT -1\n");
    assert_eq!(ask(&sh, "l STRENGTH\n"), "-20\n"); // -93 dBm on 20 m: 20 dB under S9 (-73 dBm)
    f.st.lock().unwrap().rx_hz = Some(145_500_000);
    assert_eq!(ask(&sh, "l STRENGTH\n"), "0\n"); // S9 is -93 dBm above 30 MHz
    assert_eq!(ask(&sh, "l SWR\n"), "RPRT -11\n"); // no reading while receiving
    assert_eq!(ask(&sh, "l RFPOWER_METER_WATTS\n"), "0.000000\n");
    *f.meters.lock().unwrap() = Answer { signal_dbm_x10: Some(-500), fwd_dw: Some(48), swr_x100: Some(150), age_ms: Some(100), ..Default::default() };
    assert_eq!(ask(&sh, "l SWR\n"), "1.500000\n");
    assert_eq!(ask(&sh, "l RFPOWER_METER_WATTS\n"), "4.800000\n");
    assert_eq!(ask(&sh, "l RFPOWER_METER\n"), "RPRT -11\n"); // no full-scale watts on the link
    assert_eq!(ask(&sh, "l AF\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "L AF 0.5\n"), "RPRT -11\n");
    f.meters.lock().unwrap().age_ms = Some(5000);
    assert_eq!(ask(&sh, "l STRENGTH\n"), "RPRT -11\n"); // stale
    *f.meters.lock().unwrap() = Answer::default();
    assert_eq!(ask(&sh, "l SWR\n"), "RPRT -11\n"); // none yet
    f.st.lock().unwrap().power_step = None; // a radio whose power isn't steps
    assert_eq!(ask(&sh, "l RFPOWER\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "L RFPOWER 0.5\n"), "RPRT -11\n");
}

#[test]
fn tuner_function_is_the_antenna_tuner_row() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "u TUNER\n"), "1\n");
    assert_eq!(f.last(), Op::GetSetting { item: 0x4236 });
    assert_eq!(ask(&sh, "U TUNER 0\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::SetSetting { item: 0x4236, value: 0 });
    assert_eq!(ask(&sh, "u TUNER\n"), "0\n");
    assert_eq!(ask(&sh, "U TUNER 2\n"), "RPRT -1\n");
    assert_eq!(ask(&sh, "u NB\n"), "RPRT -11\n");
}

#[test]
fn ptt_keys_through_the_link_and_a_refusal_is_rejected() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(ask(&sh, "t\n"), "0\n");
    assert_eq!(ask(&sh, "T 1\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::Ptt { on: true });
    assert_eq!(*sh.ptt.lock().unwrap(), Some(1));
    assert_eq!(ask(&sh, "t\n"), "1\n");
    assert_eq!(ask(&sh, "T 0\n"), "RPRT 0\n");
    assert_eq!(f.last(), Op::Ptt { on: false });
    assert_eq!(*sh.ptt.lock().unwrap(), None);
    *f.refuse.lock().unwrap() = Some(1); // the radio's TX check said no
    assert_eq!(ask(&sh, "T 1\n"), "RPRT -9\n");
    assert_eq!(*sh.ptt.lock().unwrap(), None);
    assert_eq!(ask(&sh, "T 7\n"), "RPRT -1\n");
}

#[test]
fn link_errors_become_hamlib_codes() {
    let f = fake();
    let sh = shared(f.clone());
    for (e, want) in [
        (LinkErr::Link, "RPRT -6\n"),
        (LinkErr::Control, "RPRT -9\n"),
        (LinkErr::Timeout, "RPRT -5\n"),
        (LinkErr::Page, "RPRT -7\n"),
        (LinkErr::Radio { code: 4 }, "RPRT -9\n"),
        (LinkErr::Radio { code: 7 }, "RPRT -9\n"),
        (LinkErr::Radio { code: 3 }, "RPRT -1\n"),
        (LinkErr::Radio { code: 14 }, "RPRT -11\n"),
        (LinkErr::Radio { code: 99 }, "RPRT -8\n"),
    ] {
        *f.fail.lock().unwrap() = Some(e.clone());
        assert_eq!(ask(&sh, "f\n"), want, "{e:?}");
        assert_eq!(ask(&sh, "F 7074000\n"), want, "{e:?}");
    }
    assert_eq!(ask(&sh, "\\dump_state\n").lines().last(), Some("done")); // needs no link
}

#[test]
fn extended_replies_and_unmapped_commands() {
    let sh = shared(fake());
    assert_eq!(ask(&sh, "+f\n"), "get_freq:\nFrequency: 14074000\nRPRT 0\n");
    assert_eq!(ask(&sh, "+\\get_mode\n"), "get_mode:\nMode: PKTUSB\nPassband: 3000\nRPRT 0\n");
    assert_eq!(ask(&sh, "+s\n"), "get_split_vfo:\nSplit: 0\nTX VFO: None\nRPRT 0\n");
    assert_eq!(ask(&sh, "+F 7074000\n"), "set_freq: 7074000\nRPRT 0\n");
    assert_eq!(ask(&sh, "+l SWR\n"), "get_level: SWR\nRPRT -11\n");
    assert_eq!(ask(&sh, "\\get_powerstat\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "+\\stream_caps\n"), "stream_caps:\nRPRT -11\n");
    assert_eq!(ask(&sh, "Z\n"), "RPRT -11\n");
    assert_eq!(ask(&sh, "\\get_lock_mode\n"), "0\nRPRT 0\n"); // as rigctld 4.7.2: netrigctl reads both lines
    assert_eq!(ask(&sh, "+\\get_lock_mode\n"), "get_lock_mode:\nLocked: 0\nRPRT 0\n");
    assert_eq!(ask(&sh, "\n"), "");
    assert_eq!(ask(&sh, "f\r\n"), "7074000\n"); // the fake kept "+F 7074000" above
    assert!(sh.handle(1, "q\n").1);
    assert!(sh.handle(1, "\\quit\n").1);
}

/// A client on 127.0.0.1: writes `line`, reads `n` reply lines.
fn talk(rd: &mut BufReader<TcpStream>, line: &str, n: usize) -> Vec<String> {
    rd.get_mut().write_all(line.as_bytes()).unwrap();
    (0..n)
        .map(|_| {
            let mut s = String::new();
            rd.read_line(&mut s).unwrap();
            s.trim_end().to_string()
        })
        .collect()
}

/// Waits up to 2 s for `cond`.
fn within_2s(cond: impl Fn() -> bool) -> bool {
    let end = Instant::now() + Duration::from_secs(2);
    while Instant::now() < end {
        if cond() {
            return true;
        }
        std::thread::sleep(Duration::from_millis(10));
    }
    cond()
}

fn connect(port: u16) -> BufReader<TcpStream> {
    let s = TcpStream::connect(("127.0.0.1", port)).unwrap();
    s.set_read_timeout(Some(Duration::from_secs(5))).unwrap();
    BufReader::new(s)
}

#[test]
fn server_unkeys_when_the_keying_client_drops() {
    let f = fake();
    let mut srv = Server::start(0, f.clone()).unwrap();
    let mut a = connect(srv.port());
    let mut b = connect(srv.port());
    assert_eq!(talk(&mut a, "f\nm\n", 3), ["14074000", "PKTUSB", "3000"]);
    assert_eq!(talk(&mut a, "T 1\n", 1), ["RPRT 0"]);
    drop(b.get_mut().shutdown(Shutdown::Both)); // a client that never keyed goes: nothing unkeys
    drop(b);
    assert_eq!(talk(&mut a, "t\n", 1), ["1"]);
    assert_eq!(f.count(&Op::Ptt { on: false }), 0);
    drop(a); // the keying client goes without T 0
    assert!(within_2s(|| f.count(&Op::Ptt { on: false }) == 1), "the radio was not unkeyed");
    assert_eq!(f.st.lock().unwrap().flags, Some(0));
    srv.stop();
    assert!(TcpStream::connect(("127.0.0.1", srv.port())).is_err(), "still listening after stop");
}

#[test]
fn stopping_the_server_unkeys_and_closes_clients() {
    let f = fake();
    let mut srv = Server::start(0, f.clone()).unwrap();
    let mut a = connect(srv.port());
    assert_eq!(talk(&mut a, "T 1\n", 1), ["RPRT 0"]);
    srv.stop();
    assert!(f.count(&Op::Ptt { on: false }) >= 1);
    let mut s = String::new();
    assert_eq!(a.read_line(&mut s).unwrap_or(0), 0, "the client was not closed");
}

#[test]
fn a_port_in_use_is_named_plainly() {
    let taken = std::net::TcpListener::bind(("127.0.0.1", 0)).unwrap();
    let port = taken.local_addr().unwrap().port();
    let e = Server::start(port, fake()).err().expect("started on a port in use");
    assert_eq!(e.kind(), std::io::ErrorKind::AddrInUse);
    assert!(start_error(port, &e).starts_with(&format!("Port {port} on 127.0.0.1 is already in use")));
}

#[test]
fn a_line_with_no_end_closes_the_client() {
    let mut srv = Server::start(0, fake()).unwrap();
    let mut a = connect(srv.port());
    a.get_mut().write_all(&[b'x'; 5000]).unwrap();
    let mut s = String::new();
    assert_eq!(a.read_line(&mut s).unwrap_or(0), 0);
    srv.stop();
}

#[test]
fn page_link_waits_for_the_reply_with_its_id() {
    let sent: Arc<Mutex<Vec<Request>>> = Arc::default();
    let s2 = sent.clone();
    let link = Arc::new(PageLink::new(Box::new(move |r| { s2.lock().unwrap().push(r); true }), Duration::from_millis(300)));
    let l2 = link.clone();
    let t = std::thread::spawn(move || l2.call(Op::Ptt { on: true }));
    assert!(within_2s(|| !sent.lock().unwrap().is_empty()));
    let req = sent.lock().unwrap()[0].clone();
    assert_eq!(req.op, Op::Ptt { on: true });
    link.reply(req.id + 100, Ok(Answer::default())); // another id: ignored
    link.reply(req.id, Ok(Answer { on: Some(true), ..Default::default() }));
    assert_eq!(t.join().unwrap(), Ok(Answer { on: Some(true), ..Default::default() }));
    assert_eq!(link.call(Op::State), Err(LinkErr::Timeout)); // no reply
    let gone = PageLink::new(Box::new(|_| false), Duration::from_millis(300));
    assert_eq!(gone.call(Op::State), Err(LinkErr::Page));
}

#[test]
fn requests_and_answers_in_the_pages_json() {
    let r = Request { id: 3, op: Op::SetState { fields: SetFields { rx_hz: Some(7_074_000), ..Default::default() } } };
    assert_eq!(serde_json::to_string(&r).unwrap(), r#"{"id":3,"op":"set_state","fields":{"rx_hz":7074000}}"#);
    let r = Request { id: 4, op: Op::SetSetting { item: TUNER_ITEM, value: 1 } };
    assert_eq!(serde_json::to_string(&r).unwrap(), r#"{"id":4,"op":"set_setting","item":16950,"value":1}"#);
    let a: Answer = serde_json::from_str(r#"{"rx_hz":7074000,"flags":2,"age_ms":40}"#).unwrap();
    assert_eq!((a.rx_hz, a.flags, a.age_ms, a.mode), (Some(7_074_000), Some(2), Some(40), None));
    let e: LinkErr = serde_json::from_str(r#"{"why":"radio","code":7}"#).unwrap();
    assert_eq!(e, LinkErr::Radio { code: 7 });
    let e: LinkErr = serde_json::from_str(r#"{"why":"refused","reason":1}"#).unwrap();
    assert_eq!(e.code(), ERJCTED);
}

/// Hamlib's rigctl with the NET rigctl model against the server, when rigctl is installed.
#[test]
fn hamlib_rigctl_model_2_against_the_server() {
    let have = std::process::Command::new("rigctl").arg("--version").output().is_ok();
    if !have {
        eprintln!("rigctl not installed: skipped");
        return;
    }
    let f = fake();
    let mut srv = Server::start(0, f.clone()).unwrap();
    let addr = format!("127.0.0.1:{}", srv.port());
    let cmds = ["f", "m", "v", "t", "s", "i", "l", "RFPOWER", "l", "STRENGTH", "u", "TUNER", "F", "7074000", "f",
        "M", "PKTUSB", "0", "m", "L", "RFPOWER", "0.2", "T", "1", "t", "T", "0", "t"];
    let out = std::process::Command::new("timeout")
        .args(["20", "rigctl", "-m", "2", "-r", &addr])
        .args(cmds)
        .stdin(std::process::Stdio::null())
        .output()
        .unwrap();
    let text = String::from_utf8_lossy(&out.stdout);
    assert!(out.status.success(), "rigctl failed: {:?}\n{}\n{}", out.status, text, String::from_utf8_lossy(&out.stderr));
    let lines: Vec<&str> = text.lines().collect();
    assert_eq!(
        lines,
        // `i` is answered by Hamlib itself, 0 while split is off (rig.c rig_get_split_freq); levels print as %g.
        ["14074000", "PKTUSB", "3000", "VFOA", "0", "0", "None", "0", "0.4", "-20", "1", "7074000",
            "PKTUSB", "3000", "1", "0"],
        "{text}"
    );
    assert_eq!(f.st.lock().unwrap().power_step, Some(5));
    assert!(f.count(&Op::Ptt { on: true }) == 1 && f.count(&Op::Ptt { on: false }) >= 1);
    srv.stop();
}

/// Hamlib's own client with has_power2mW=1: it asks the server and hands on the answer. Told 0, it works the figure out itself
/// from \\dump_state's range, whose power is -1 (not stated): 0 mW, or 4294967295 for 1.0.
#[test]
fn hamlib_rigctl_model_2_asks_the_server_for_mw() {
    if std::process::Command::new("rigctl").arg("--version").output().is_err() {
        eprintln!("rigctl not installed: skipped");
        return;
    }
    let f = fake();
    let mut srv = Server::start(0, f.clone()).unwrap();
    let addr = format!("127.0.0.1:{}", srv.port());
    let rig = |cmds: &[&str]| {
        let out = std::process::Command::new("timeout")
            .args(["20", "rigctl", "-m", "2", "-r", &addr])
            .args(cmds)
            .stdin(std::process::Stdio::null())
            .output()
            .unwrap();
        let text = String::from_utf8_lossy(&out.stdout).trim().to_string();
        (out.status.success() && !text.contains("error"), text)
    };
    let old = rig(&["2", "0.4", "14074000", "PKTUSB"]);
    assert!(!old.0 && old.1.starts_with("error = "), "an older radio says no watts: an error, never a figure: {old:?}");
    f.st.lock().unwrap().drive_dw = Some(32);
    assert_eq!(rig(&["2", "0.4", "14074000", "PKTUSB"]), (true, "3200".into()));
    assert_eq!(rig(&["4", "3200", "14074000", "PKTUSB"]), (true, "0.400000".into()));
    assert!(!rig(&["2", "1.0", "14074000", "PKTUSB"]).0, "another step's watts are not known");
    *f.pct.lock().unwrap() = Some(1);
    assert_eq!(rig(&["2", "0.275", "7074000", "USB"]), (true, "5500".into()));
    assert_eq!(rig(&["4", "5500", "7074000", "USB"]), (true, "0.275000".into()));
    srv.stop();
}

#[test]
fn lines_that_panicked_the_parser_are_answered() {
    let f = fake();
    let sh = shared(f.clone());
    for l in ["+\n", "+ \n", "\\ éé\n", "\\ \u{fffd}x 1\n", "+\\\n", "\\\n", "é\n", "\\ \u{fffd}\u{fffd}\n"] {
        assert!(ask(&sh, l).contains("RPRT -"), "{l:?}");
    }
    assert_eq!(ask(&sh, "\\ set_freq 7074000\n"), "RPRT 0\n");
    assert_eq!(f.st.lock().unwrap().rx_hz, Some(7_074_000));
}

#[test]
fn a_client_thread_that_panics_unkeys_and_closes() {
    let f = fake();
    let mut srv = Server::start(0, f.clone()).unwrap();
    let mut a = connect(srv.port());
    assert_eq!(talk(&mut a, "T 1\n", 1), ["RPRT 0"]);
    *f.boom.lock().unwrap() = true;
    a.get_mut().write_all(b"f\n").unwrap();
    assert!(within_2s(|| f.count(&Op::Ptt { on: false }) == 1), "a panicked client left the radio keyed");
    let mut s = String::new();
    assert_eq!(a.read_line(&mut s).unwrap_or(0), 0, "the client was not closed");
    *f.boom.lock().unwrap() = false;
    srv.stop();
}

#[test]
fn a_key_up_with_no_answer_is_unkeyed() {
    let f = fake();
    let sh = shared(f.clone());
    *f.fail.lock().unwrap() = Some(LinkErr::Timeout);
    assert_eq!(ask(&sh, "T 1\n"), "RPRT -5\n");
    assert_eq!(f.count(&Op::Ptt { on: false }), 1, "a key-up that may still land was not unkeyed");
    assert_eq!(*sh.ptt.lock().unwrap(), None);
}

#[test]
fn a_late_key_up_answer_asks_the_page_to_unkey_and_ids_never_repeat() {
    let sent: Arc<Mutex<Vec<Request>>> = Arc::default();
    let s2 = sent.clone();
    let link = PageLink::new(Box::new(move |r| { s2.lock().unwrap().push(r); true }), Duration::from_millis(100));
    assert_eq!(link.call(Op::Ptt { on: true }), Err(LinkErr::Timeout));
    let late = sent.lock().unwrap()[0].id;
    assert!(link.reply(late, Ok(Answer { on: Some(true), ..Default::default() })), "a late key-up was left keyed");
    assert!(!link.reply(late, Ok(Answer { on: Some(false), ..Default::default() })));
    // A new server's link (a restart) goes on from the old ids, so the late answer can't reach its calls.
    let s3 = sent.clone();
    let next = PageLink::new(Box::new(move |r| { s3.lock().unwrap().push(r); true }), Duration::from_millis(10));
    let _ = next.call(Op::State);
    assert!(sent.lock().unwrap()[1].id > late, "a restarted server reused an id");
}

#[test]
fn a_web_request_is_closed_before_any_command_runs() {
    let f = fake();
    let mut srv = Server::start(0, f.clone()).unwrap();
    for req in [
        &b"POST / HTTP/1.1\r\nHost: 127.0.0.1:4532\r\nContent-Type: text/plain\r\n\r\nT 1\nF 7074000\n"[..],
        &b"Origin: http://example.com\r\nT 1\n"[..],
    ] {
        let mut a = connect(srv.port());
        a.get_mut().write_all(req).unwrap();
        let mut s = String::new();
        assert_eq!(a.read_line(&mut s).unwrap_or(0), 0, "answered a web request: {s:?}");
    }
    assert_eq!(f.count(&Op::Ptt { on: true }), 0);
    assert_eq!(f.st.lock().unwrap().rx_hz, Some(14_074_000));
    let mut b = connect(srv.port());
    assert_eq!(talk(&mut b, "f\n", 1), ["14074000"]);
    srv.stop();
}

/// Closed: the next read ends, with nothing answered before it.
fn closed_unanswered(a: &mut BufReader<TcpStream>) -> bool {
    a.get_ref().set_read_timeout(Some(Duration::from_secs(5))).unwrap();
    let mut s = Vec::new();
    match a.read_to_end(&mut s) {
        Ok(_) => s.is_empty(),
        Err(e) => s.is_empty() && e.kind() == std::io::ErrorKind::ConnectionReset,
    }
}

#[test]
fn bytes_no_rig_program_sends_close_the_connection() {
    let f = fake();
    let mut srv = Server::start(0, f.clone()).unwrap();
    // Every such byte: at the start of a line, inside one, and before a key-up in the same write or a later one.
    for b in (0u8..=255).filter(|b| (b.is_ascii_control() && !b"\r\n\t".contains(b)) || !b.is_ascii()) {
        for (head, tail) in [(&b""[..], &b"\nT 1\n"[..]), (b"f", b" 1\nT 1\n"), (b"T 1", b"\n")] {
            let mut a = connect(srv.port());
            a.get_mut().write_all(&[head, &[b], tail].concat()).unwrap();
            assert!(closed_unanswered(&mut a), "byte {b:#04x} after {head:?} was answered or left open");
        }
    }
    // With no line end the connection doesn't stay open, holding a client's place.
    let mut a = connect(srv.port());
    a.get_mut().write_all(b"\x16\x03\x01\x02\x00").unwrap();
    assert!(closed_unanswered(&mut a), "a connection with no line end was left open");
    // A line answered before such a byte: its key-up ends with the connection.
    let mut a = connect(srv.port());
    assert_eq!(talk(&mut a, "T 1\n", 1), ["RPRT 0"]);
    a.get_mut().write_all(b"\x00\nF 7074000\n").unwrap();
    assert!(closed_unanswered(&mut a));
    assert!(within_2s(|| f.count(&Op::Ptt { on: false }) == 1), "the key-up outlived its connection");
    assert_eq!(f.count(&Op::Ptt { on: true }), 1);
    assert_eq!(f.st.lock().unwrap().rx_hz, Some(14_074_000));
    // What a rig program does send: CR LF ends, a tab, a line in two writes, a last line with no end.
    let mut a = connect(srv.port());
    assert_eq!(talk(&mut a, "f\r\n", 1), ["14074000"]);
    assert_eq!(talk(&mut a, "F\t7074000\n", 1), ["RPRT 0"]);
    a.get_mut().write_all(b"F 1407").unwrap();
    std::thread::sleep(Duration::from_millis(50));
    assert_eq!(talk(&mut a, "4000\nf\n", 2), ["RPRT 0", "14074000"]);
    a.get_mut().write_all(b"f").unwrap();
    a.get_ref().shutdown(std::net::Shutdown::Write).unwrap();
    let mut s = String::new();
    a.read_line(&mut s).unwrap();
    assert_eq!(s, "14074000\n");
    srv.stop();
}

#[test]
fn a_quiet_program_is_unkeyed() {
    let f = fake();
    let mut srv = Server::start_limited(0, f.clone(), Some(Duration::from_millis(300))).unwrap();
    let mut a = connect(srv.port());
    assert_eq!(talk(&mut a, "T 1\n", 1), ["RPRT 0"]);
    assert!(within_2s(|| f.count(&Op::Ptt { on: false }) == 1), "the key-up outlived its quiet time");
    assert_eq!(talk(&mut a, "t\n", 1), ["0"]);
    srv.stop();
}

#[test]
fn a_key_up_lasts_while_the_program_keeps_talking() {
    // A WSPR transmission (about 110 s) at 1/100 scale: 1.1 s keyed, the program polling every 0.1 s, a 0.5 s quiet time.
    let f = fake();
    let mut srv = Server::start_limited(0, f.clone(), Some(Duration::from_millis(500))).unwrap();
    let mut a = connect(srv.port());
    assert_eq!(talk(&mut a, "T 1\n", 1), ["RPRT 0"]);
    let start = Instant::now();
    while start.elapsed() < Duration::from_millis(1100) {
        std::thread::sleep(Duration::from_millis(100));
        assert_eq!(talk(&mut a, "t\n", 1), ["1"], "the key-up ended while the program still talked");
    }
    assert_eq!(f.count(&Op::Ptt { on: false }), 0);
    // Then it goes quiet: unkeyed after the quiet time.
    assert!(within_2s(|| f.count(&Op::Ptt { on: false }) == 1), "a quiet program kept the radio keyed");
    srv.stop();
}

#[test]
fn a_second_client_cannot_take_a_key_up() {
    let f = fake();
    let sh = shared(f.clone());
    assert_eq!(sh.handle(1, "T 1\n").0, "RPRT 0\n");
    assert_eq!(sh.handle(2, "T 1\n").0, "RPRT -9\n");
    assert_eq!(*sh.ptt.lock().unwrap(), Some(1));
    assert_eq!(sh.handle(2, "T 0\n").0, "RPRT 0\n"); // an unkey is carried out, whoever keyed
    assert_eq!(*sh.ptt.lock().unwrap(), None);
}

/// A Shared on a fake clock: the returned offset is how far the test has moved it on.
fn clocked(link: Arc<Fake>, quiet: Option<Duration>) -> (Shared, Arc<Mutex<Duration>>) {
    let base = Instant::now();
    let t = Arc::new(Mutex::new(Duration::ZERO));
    let t2 = t.clone();
    (Shared::with_clock(link, quiet, Box::new(move || base + *t2.lock().unwrap())), t)
}

fn wait(t: &Mutex<Duration>, d: Duration) { *t.lock().unwrap() += d; }

const MIN: Duration = Duration::from_secs(60);

#[test]
fn the_quiet_time_is_2_min_by_default() {
    assert_eq!(quiet_setting(None), Some(2 * MIN), "the page gave none");
    let srv = Server::start(0, fake()).unwrap();
    assert_eq!(*srv.shared.quiet.lock().unwrap(), Some(2 * MIN));
    let (sh, t) = clocked(fake(), quiet_setting(None));
    assert_eq!(sh.handle(1, "T 1\n").0, "RPRT 0\n");
    wait(&t, 2 * MIN - Duration::from_secs(1));
    assert_eq!(sh.key_left(1), Some(Duration::from_secs(1)));
    wait(&t, Duration::from_secs(1));
    assert_eq!(sh.key_left(1), Some(Duration::ZERO), "still keyed after 2 min of quiet");
}

#[test]
fn each_quiet_time_is_honoured() {
    for (secs, want) in [(120, 2 * MIN), (300, 5 * MIN), (600, 10 * MIN), (1800, 30 * MIN)] {
        let (sh, t) = clocked(fake(), quiet_setting(Some(secs)));
        assert_eq!(sh.handle(1, "T 1\n").0, "RPRT 0\n");
        wait(&t, want - Duration::from_secs(1));
        assert_eq!(sh.key_left(1), Some(Duration::from_secs(1)), "{secs} s: ended early");
        sh.heard(1); // the program polls: its quiet time starts again
        wait(&t, want - Duration::from_secs(1));
        assert_eq!(sh.key_left(1), Some(Duration::from_secs(1)), "{secs} s: a poll didn't start it again");
        wait(&t, Duration::from_secs(1));
        assert_eq!(sh.key_left(1), Some(Duration::ZERO), "{secs} s: still keyed after its quiet time");
    }
}

#[test]
fn off_never_unkeys_a_quiet_program_while_it_stays_connected() {
    assert_eq!(quiet_setting(Some(0)), None);
    let (sh, t) = clocked(fake(), quiet_setting(Some(0)));
    assert_eq!(sh.handle(1, "T 1\n").0, "RPRT 0\n");
    for _ in 0..4 {
        wait(&t, 24 * 60 * MIN);
        assert_eq!(sh.key_left(1), None, "Off set a time limit"); // serve then waits on the client with no timeout
        assert_eq!(*sh.ptt.lock().unwrap(), Some(1));
    }
}

#[test]
fn a_disconnect_still_unkeys_with_the_quiet_time_off() {
    let f = fake();
    let mut srv = Server::start_limited(0, f.clone(), None).unwrap();
    let mut a = connect(srv.port());
    assert_eq!(talk(&mut a, "T 1\n", 1), ["RPRT 0"]);
    assert_eq!(talk(&mut a, "t\n", 1), ["1"]);
    drop(a);
    assert!(within_2s(|| f.count(&Op::Ptt { on: false }) == 1), "a program that went kept the radio keyed");
    srv.stop();
}

#[test]
fn a_new_quiet_time_applies_from_the_next_key_up() {
    let f = fake();
    let (sh, t) = clocked(f.clone(), Some(2 * MIN));
    assert_eq!(sh.handle(1, "T 1\n").0, "RPRT 0\n");
    *sh.quiet.lock().unwrap() = Some(10 * MIN); // as Server::set_quiet
    wait(&t, 2 * MIN);
    assert_eq!(sh.key_left(1), Some(Duration::ZERO), "the running key-up took the new quiet time");
    sh.release(1);
    assert_eq!(sh.handle(1, "T 1\n").0, "RPRT 0\n");
    wait(&t, 2 * MIN);
    assert_eq!(sh.key_left(1), Some(8 * MIN), "the next key-up kept the old quiet time");
    let srv = Server::start(0, f).unwrap();
    srv.set_quiet(None);
    assert_eq!(*srv.shared.quiet.lock().unwrap(), None);
}

/// A link whose key-up waits for the test's go (2 s at most), as the radio's PTT_STATE wait does.
struct Gate {
    inner: Arc<Fake>,
    entered: Mutex<mpsc::Sender<()>>,
    go: Mutex<mpsc::Receiver<()>>,
}

impl Link for Gate {
    fn call(&self, op: Op) -> Result<Answer, LinkErr> {
        if op == (Op::Ptt { on: true }) {
            let _ = self.entered.lock().unwrap().send(());
            let _ = self.go.lock().unwrap().recv_timeout(Duration::from_secs(2));
        }
        self.inner.call(op)
    }
}

fn gated() -> (Arc<Shared>, Arc<Fake>, mpsc::Receiver<()>, mpsc::Sender<()>) {
    let f = fake();
    let (entered, entered_rx) = mpsc::channel();
    let (go, go_rx) = mpsc::channel();
    let g = Arc::new(Gate { inner: f.clone(), entered: Mutex::new(entered), go: Mutex::new(go_rx) });
    (Arc::new(Shared::new(g, Some(KEY_QUIET))), f, entered_rx, go)
}

#[test]
fn two_clients_keying_at_once_cannot_both_hold() {
    let (sh, f, entered, go) = gated();
    let s1 = sh.clone();
    let first = std::thread::spawn(move || s1.handle(1, "T 1\n").0);
    entered.recv_timeout(Duration::from_secs(2)).unwrap(); // client 1 is inside its key-up call
    assert_eq!(sh.handle(2, "T 1\n").0, "RPRT -9\n"); // refused at once, not a second key-up behind the first
    go.send(()).unwrap();
    assert_eq!(first.join().unwrap(), "RPRT 0\n");
    assert_eq!(*sh.ptt.lock().unwrap(), Some(1));
    assert_eq!(f.count(&Op::Ptt { on: true }), 1);
    sh.release(1); // the program on the air goes: its key-up ends with it
    assert_eq!(f.last(), Op::Ptt { on: false });
    assert_eq!(*sh.ptt.lock().unwrap(), None);
}

#[test]
fn an_unkey_during_a_key_up_call_wins() {
    let (sh, f, entered, go) = gated();
    let s1 = sh.clone();
    let first = std::thread::spawn(move || s1.handle(1, "T 1\n").0);
    entered.recv_timeout(Duration::from_secs(2)).unwrap();
    assert_eq!(sh.handle(2, "T 0\n").0, "RPRT 0\n");
    go.send(()).unwrap();
    assert_eq!(first.join().unwrap(), "RPRT 0\n");
    assert_eq!(f.last(), Op::Ptt { on: false }); // the key-up answered after the unkey is unkeyed again
    assert_eq!(*sh.ptt.lock().unwrap(), None);
}

#[test]
fn a_refused_key_up_leaves_nobody_holding() {
    let f = fake();
    let sh = shared(f.clone());
    *f.refuse.lock().unwrap() = Some(1);
    assert_ne!(sh.handle(1, "T 1\n").0, "RPRT 0\n");
    assert_eq!(*sh.ptt.lock().unwrap(), None);
    *f.refuse.lock().unwrap() = None;
    assert_eq!(sh.handle(2, "T 1\n").0, "RPRT 0\n"); // the claim of the refused key-up doesn't block the next
}

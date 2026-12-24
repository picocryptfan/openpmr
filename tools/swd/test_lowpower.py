"""No tool keys at more power than the step it asked for: link.py ptt, steptable.py and run.py tx-row against a radio
with a tuner floor (test_link.py's FakeRadio, a kept step under 14 driving at 14 while the Low power row is off)."""
import json
import os
import signal
import subprocess
import sys
import time

import pytest

import lowpower
import steplimit
import test_link as tl
import test_run as tr
from test_link import keyed_first, o, radio, run_link, st  # noqa: F401  (radio is a fixture)
from test_run import rig  # noqa: F401  (a fixture)

HERE = os.path.dirname(os.path.abspath(__file__))
FLOOR = dict(kept=1, floor=14, low=0)


def floor_radio(radio, on_ptt=keyed_first, **kw):
    rd = radio(on_ptt)
    for k, v in dict(FLOOR, **kw).items():
        setattr(rd, k, v)
    return rd


def record():
    f = lowpower.record_path()
    return json.load(open(f)) if os.path.exists(f) else None


# link.py ptt SECONDS STEP

@pytest.mark.parametrize("kw,why", [
    (dict(), "the step in use is 14, over the 1 asked"),
    (dict(low=1, kept=2), "the step in use is 2, over the 1 asked"),
    (dict(steps_known=False), "the step in use could not be read"),
    (dict(low=1, kept=0), "the step in use could not be read"),
    (dict(low=1, meters=False), "the radio sent no METERS"),
])
def test_ptt_never_keys_over_the_step_or_blind(radio, kw, why):
    rd = floor_radio(radio, **kw)
    code, out, _ = run_link(rd.port, "ptt", 1, 1)
    assert code == 7 and "not keyed: " in out and why in out, out
    assert rd.ptt_ons() == 0


@pytest.mark.parametrize("watts,why", [
    (50, "Power in watts is 5.0 W, not at steps"),
    ("mute", "Power in watts could not be read (no answer to SET_GET for item 0x43dd)"),
])
def test_ptt_never_keys_with_the_power_in_watts(radio, watts, why):
    """review-364, medium 9: STATE says step 1 while the drive is the watts set."""
    rd = floor_radio(radio, low=1, watts=watts)
    code, out, _ = run_link(rd.port, "ptt", 1, 1)
    assert code == 7 and "not keyed: " + why in out, out
    assert rd.ptt_ons() == 0


def test_ptt_keys_with_the_watts_row_at_steps(radio):
    rd = floor_radio(radio, low=1, watts=0)
    code, out, _ = run_link(rd.port, "ptt", 1, 1)
    assert code == 0 and rd.ptt_ons() > 0, out


def test_ptt_needs_the_step(radio):
    rd = floor_radio(radio, low=1)
    code, out, _ = run_link(rd.port, "ptt", 1)
    assert code == 1 and "nothing keyed" in out and rd.ptt_ons() == 0, out


def test_ptt_at_the_step_asked_keys(radio):
    rd = floor_radio(radio, low=1, fwd_dw=10)             # 1.0 W, the most step 1 may show on 40 m
    code, out, _ = run_link(rd.port, "ptt", 1, 1)
    assert code == 0 and "step in use 1, asked 1, at 7165000 Hz" in out, out


def test_ptt_ends_at_once_on_too_many_watts(radio):
    rd = floor_radio(radio, low=1, fwd_dw=11)
    code, out, took = run_link(rd.port, "ptt", 10, 1)
    assert code == 8 and "more power than step 1 asks: forward now 1.10 W" in out, out
    assert took < 5 and [g[2]["on"] for g in rd.got if g[1] == o.T.PTT][-1] == 0


def test_ptt_ends_when_the_step_in_use_goes_up(radio):
    def on(n, dt, r):
        if n == 1:
            r.reply(r.ptt_state(1))
            r.low = 0                                    # a person turns the row off: STATE says 14
            r.reply(r.state())
    rd = floor_radio(radio, on, low=1)
    code, out, took = run_link(rd.port, "ptt", 10, 1)
    assert code == 8 and "the step in use is 14, not 1 or lower" in out and took < 5, out


def test_ptt_ends_when_the_meters_stop(radio):
    def on(n, dt, r):
        r.meters = False
        keyed_first(n, dt, r)
    code, out, took = run_link(floor_radio(radio, on, low=1).port, "ptt", 10, 1)
    assert code == 8 and "no METERS for 1.0 s" in out and took < 6, out


# lowpower.LowPower

def test_low_power_on_then_back(radio):
    rd, said = floor_radio(radio), []
    with lowpower.LowPower(rd.port, "t", said.append) as low:
        assert low.has_row and rd.low == 1 and record()["was"] == 0 and low.state()["power_step"] == 1
    assert rd.low == 0 and record() is None and low.lost == "", said


def test_low_power_back_after_an_error(radio):
    rd = floor_radio(radio)
    with pytest.raises(KeyError):
        with lowpower.LowPower(rd.port, "t"):
            raise KeyError("x")
    assert rd.low == 0 and record() is None


@pytest.mark.parametrize("low", [1, None])
def test_low_power_as_found_or_no_row_writes_nothing(radio, low):
    rd = floor_radio(radio, low=low)
    with lowpower.LowPower(rd.port, "t") as lp:
        assert lp.has_row == (low == 1) and record() is None
    assert not [g for g in rd.got if g[1] == o.T.SET_VALUE] and rd.low == low


def test_low_power_not_taken_is_refused(radio):
    rd = floor_radio(radio, stick=True)
    with pytest.raises(lowpower.Failed, match="read back 0, not on"):
        with lowpower.LowPower(rd.port, "t"):
            pytest.fail("the block ran")


def test_low_power_not_put_back_while_transmitting_said_loudly_then_next_run_does(radio, monkeypatch):
    monkeypatch.setattr(lowpower, "BACK_WAIT_S", 0)
    rd, said = floor_radio(radio), []
    with lowpower.LowPower(rd.port, "t", said.append) as lp:
        rd.flags = 1
    assert rd.low == 1 and record()["was"] == 0
    assert "LOW POWER IS STILL ON, it was off" in lp.lost and lp.lost == said[-1] and "transmitting" in lp.lost
    rd.flags, said[:] = 0, []
    with lowpower.LowPower(rd.port, "t", said.append):
        assert "an earlier run left LOW POWER ON" in said[0]
    assert rd.low == 0 and record() is None


def test_low_power_radio_lost_is_said(radio, monkeypatch):
    monkeypatch.setattr(lowpower, "BACK_WAIT_S", 0)
    rd = floor_radio(radio)
    with lowpower.LowPower(rd.port, "t") as lp:
        lp.port = "/dev/pts/none"
    assert "LOW POWER IS STILL ON" in lp.lost and record()["was"] == 0


def test_low_power_back_on_sigterm(radio):
    rd = floor_radio(radio)
    p = subprocess.Popen([sys.executable, "-c", "import sys, time; sys.path.insert(0, %r); import lowpower\n"
                          "with lowpower.LowPower(%r, 't'):\n    print('in', flush=True); time.sleep(30)" % (HERE, rd.port)],
                         stdout=subprocess.PIPE, text=True)
    while p.stdout.readline().strip() != "in":
        assert p.poll() is None
    assert rd.low == 1
    p.send_signal(signal.SIGTERM)
    assert p.wait(15) == 128 + signal.SIGTERM and rd.low == 0 and record() is None


def test_low_power_never_uses_the_machines_own_record(monkeypatch):
    monkeypatch.delenv("OPENPMR_KEY_DIR")
    with pytest.raises(lowpower.Failed, match="a test never uses"):
        lowpower.mark()


# steptable.py

def table(monkeypatch, tmp_path, rd, rec, step=1):
    """main() with the real link.py and Low power row against rd; rec(rd) gives each pmr171_txlast read."""
    monkeypatch.setenv("LINK_PORT", rd.port)
    monkeypatch.setenv("KEY_S", "3")
    monkeypatch.setenv("STEPTABLE_LOG", str(tmp_path / "t.log"))
    monkeypatch.setattr(st, "txlast", lambda elf, timeout=90: (time.sleep(0.05), rec(rd))[1])
    code = 0
    try:
        st.main(["steptable.py", "--owner-watching", "--swr-skip-owner", "7165000", str(step)])
    except SystemExit as e:
        code = e.code
    return code, (tmp_path / "t.log").read_text()


def txl(rd, **kw):
    on = rd.ptt_ons() > 0
    r = dict(keyups=41 + on, tx_hz=7165000, keyed_ms=3000, fwd=0.01, rev=0.0, swr=0.0, step=1, flags=0, t_key=30,
             t_peak=31, t_un=30, scale=1.0)
    return dict(r, **kw) if on else r


def test_table_turns_low_power_on_and_puts_it_back(radio, monkeypatch, tmp_path):
    rd = floor_radio(radio)
    code, log = table(monkeypatch, tmp_path, rd, txl)
    assert code == 0 and rd.ptt_ons() > 5 and "step in use 1, asked 1" in log and "Low power put back off" in log, log
    assert rd.low == 0


@pytest.mark.parametrize("watts,why", [
    (50, "Power in watts is 5.0 W, not at steps"),
    ("mute", "Power in watts could not be read"),
])
def test_table_refuses_the_power_in_watts(radio, monkeypatch, tmp_path, watts, why):
    rd = floor_radio(radio, watts=watts)
    code, log = table(monkeypatch, tmp_path, rd, txl)
    assert code == 8 and why in log and "nothing keyed" in log and "keying" not in log, log
    assert rd.ptt_ons() == 0 and rd.low == 0 and record() is None


@pytest.mark.parametrize("kw,why", [
    (dict(step=14), "the radio drives at step 14, not 1"),
    (dict(fwd=0.29), "more power than step 1 asks: the record's peak forward 0.29 W, at most 0.12 W (40 m)"),
    (dict(fwd=1.0, scale=5.0), "the record's peak forward 0.20 W"),
    (None, "pmr171_txlast not read while keyed"),
])
def test_table_record_over_the_step_stops_link(radio, monkeypatch, tmp_path, kw, why):
    rd = floor_radio(radio)
    t = time.monotonic()
    code, log = table(monkeypatch, tmp_path, rd, lambda r: None if kw is None and r.ptt_ons() else txl(r, **(kw or {})))
    assert code == (3 if kw is None else 4) and "steptable.py stopped link.py: " in log and why in log, log
    assert rd.low == 0 and rd.ptt_ons() < 10 and time.monotonic() - t < 10


def test_table_final_record_over_the_step_stops(monkeypatch, tmp_path):
    r = dict(tx_hz=7165000, step=1, flags=0, t_key=30, t_peak=31, t_un=30, keyed_ms=5000, fwd=0.29, rev=0.0, swr=1.0,
             scale=1.0)
    assert any("more power than step 1 asks" in w for w in st.stop_reasons(r, 7165000, 1, None, 5))


def test_table_needs_the_port(monkeypatch, tmp_path):
    with pytest.raises(SystemExit, match="LINK_PORT is not set"):
        st.main(["steptable.py", "--owner-watching", "7165000", "1"])


# run.py tx-row

def tx(rig, rd, n, *a, **kw):
    if rd:
        rig.env["LINK_PORT"] = rd.port
    elf = tr.tx_rig(rig, **kw)
    return tr.tx_run(rig, n, elf, *a)


def test_tx_row_turns_low_power_on_and_puts_it_back(rig, radio):
    rd = floor_radio(radio, kept=5)
    p = tx(rig, rd, "5", low=1)                 # the probe reads it on, as the link set it
    assert p.returncode == 0 and "Low power turned on and read back" in p.stdout, p.stdout
    assert "Low power put back off" in p.stdout and rd.low == 0, p.stdout
    tr.no_writes(rig)


@pytest.mark.parametrize("rkw,kw,why", [
    (dict(kept=5), dict(low=0), "the Low power row is off"),                      # the link says on, the probe off
    (dict(kept=6, low=1), dict(low=1), "the step in use is 6 (the link's STATE), over the row's 5"),
    (dict(kept=5, steps_known=False), dict(low=1), "the step in use is None"),
    (dict(kept=5, low=None), dict(low=1), "the radio has no Low power row, the ELF one"),
    (dict(kept=5), dict(), "not the running image's ELF"),
    (dict(kept=5, stick=True), dict(low=1), "Low power read back 0, not on"),
])
def test_tx_row_refuses_a_step_in_use_not_known(rig, radio, rkw, kw, why):
    rd = floor_radio(radio, **rkw)
    before = rd.low
    p = tx(rig, rd, "5", **kw)
    assert p.returncode == 2 and why in p.stdout and "keys now" not in p.stdout, p.stdout
    assert rd.low == before


def test_tx_row_low_power_on_already_needs_no_port(rig):
    p = tx(rig, None, "5", low=1, watts=0)
    assert p.returncode == 0, p.stdout


def test_tx_row_low_power_off_in_the_wait_says_do_not_key(rig):
    elf = tr.tx_rig(rig, low=1, count=(0, 0, 0, 1), flags=(0, 0, 0, 1, 0))   # diag, state, a first pass not keyed
    rig.mem["persist"]["0x%08x" % tr.LOWP] = [1, 0]
    p = tr.tx_run(rig, "5", elf)
    assert p.returncode == 3 and "do not key up: the Low power row is off" in p.stdout, p.stdout


def test_tx_row_too_many_watts_says_unkey_now(rig):
    elf = tr.tx_rig(rig)
    rig.mem["words"]["0x%08x" % (tr.TXL + 16)] = 9000          # 0.18 W uncorrected at scale 5000
    p = tr.tx_run(rig, "5", elf)
    assert p.returncode == 3, p.stdout
    assert "more power than step 5 asks: the record's peak forward 0.18 W, at most 0.12 W (40 m): unkey now" in p.stdout, p.stdout


def test_tx_row_curve_image_record_is_not_scaled(rig):
    """review-364, low 13: 0.2 W in a curve image's record is 0.2 W at any meter scale, over step 5's."""
    elf = tr.tx_rig(rig, txl3=tr.TXL3_RAW, curve=(62.0, 0.343, 0.002125), scale=200)
    rig.mem["words"]["0x%08x" % (tr.TXL + 16)] = 200
    p = tr.tx_run(rig, "5", elf)
    assert p.returncode == 3, p.stdout
    assert "the record's peak forward 0.20 W, at most 0.12 W (40 m): unkey now" in p.stdout, p.stdout


def test_steplimit_step_1_is_under_the_floor():
    """Step 1's bound is under what the tuner's lowest step reads on the five bands measured (16 Dec 2026)."""
    for hz, floor in ((1900000, 8), (3600000, 9), (7165000, 14), (14200000, 14), (18100000, 13)):
        band = next(n for n, lo, hi in steplimit.BANDS if lo <= hz <= hi)
        assert steplimit.over(hz, 1, steplimit.RAW_W[band][floor - 1] * 1000, 100), band
        assert steplimit.over(hz, 1, shown_w=steplimit.OWNER_W[band][floor - 1]), band
        assert steplimit.over(hz, 1, 10, 100, 0.1) is None, band

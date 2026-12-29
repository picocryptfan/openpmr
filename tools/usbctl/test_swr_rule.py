"""The SWR rule of our own key-ups (tools/swr_rule.py) on a made-up radio: the test key-up, a reading under 1.5, then the row."""
import io
import math
import os
import types

import pytest

import test_usbctl as B
from test_usbctl import U, _key_dir  # noqa: F401  (_key_dir: its records in the test's own folder)

R = U.rule
READY, STEPS = U.swr_ready, U.test_steps         # the real ones: test_usbctl's own tests stand in for them
HZ = 7165000


@pytest.fixture(autouse=True)
def _real(_key_dir, monkeypatch):  # noqa: F811
    monkeypatch.setattr(U, "swr_ready", READY)
    monkeypatch.setattr(U, "test_steps", STEPS)
    monkeypatch.setattr(U, "step_limit", lambda: types.SimpleNamespace(over=lambda *a: None))   # the watts a step may show: test_usbctl.py


class SRadio(B.KRadio):
    """watts: the forward power it shows, by step; swrs: the SWR of each key-up in turn, the last one kept."""

    def __init__(self, clock):
        super().__init__(clock)
        self.watts, self.swrs, self.ups = {1: 0.5, 2: 0.6, 11: 3.0}, [1.2], []

    fwd = property(lambda self: self.watts[self.step], lambda self, v: None)

    def key(self, src):
        ok = super().key(src)
        if ok:
            self.swr = self.swrs.pop(0) if len(self.swrs) > 1 else self.swrs[0]
            self.ups.append([self.step, self.ma, 0])
        return ok

    def unkey(self, *a, **k):
        was = self.tx
        got = super().unkey(*a, **k)
        if was and not self.tx:
            self.ups[-1][2] = self.keyed_ms
        return got

    @property
    def steps(self):
        return [s for s, _, _ in self.ups]


@pytest.fixture
def go(tmp_path):
    clock = B.Clock()
    radio = SRadio(clock)
    radio.asleep = 0.0

    def boot():
        return clock() + radio.asleep

    def run(row, *argv, step="11"):
        out = io.StringIO()
        t = ["--mode", "6", "--hold", "3"] if row[0] == "T" else ["--bands", "40m=7030000"] if row == "K4" else []
        code = U.main([row, "--run", str(tmp_path / "run"), "--port", "fake", "--gap-file", str(tmp_path / "gap"), "--tx", *t]
                      + (["--test-step", step] if step else []) + list(argv),
                      opener=lambda path: B.FakePort(radio), clock=clock, sleep=clock.sleep, out=out,
                      probe=B.KProbe(radio), rig_run=radio.rigctl, wall=boot, boot=boot)
        return code, out.getvalue()
    return radio, run


def tries_file():
    path = os.path.join(U.KEY_DIR, R.TRIES_FILE)
    return open(path).read().splitlines() if os.path.exists(path) else []


# --- the rule itself
@pytest.mark.parametrize("read,go_", [
    ({"swr": 1.49}, True), ({"swr": 1.0}, True), ({"swr": 1.5}, False), ({"swr": 1.51}, False), ({"swr": 1.99}, False),
    ({"swr": math.nan}, False), ({"swr": 0.9}, False), ({"swr": 1.0, "watts": 0.5}, False), ({"watts": 1.99}, False),
    ({"watts": math.nan}, False), ({"t": 880.0}, True), ({"t": 879.0}, False), ({"t": 1001.0}, False), ({"hz": HZ + 1}, False)])
def test_no_go(read, go_):
    assert (R.no_go({"swr": 1.2, "watts": 3.0, "hz": HZ, "t": 990.0, **read}, HZ, 1000.0) is None) == go_


def test_no_reading_is_no_go():
    assert "no SWR reading" in R.no_go(None, HZ, 0.0)


@pytest.mark.parametrize("swr,watts,since,most", [
    (1.49, 3, 1, None), (1.5, 3, 1, 1.5), (1.99, 3, 0.4, None), (3.0, 3, 0.4, 3.0), (1.99, 1.9, 1, None), (2.0, 1.9, 1, 2.0),
    (1.6, None, 1, 1.5), (math.nan, 3, 1, 1.5), (None, 3, 1, None)])
def test_over(swr, watts, since, most):
    assert R.over(swr, watts, since) == most


@pytest.mark.parametrize("takes,reads", [
    ([(1.4, 3, 0.6), (1.2, 3, 1.1)], 1.4), ([(1.2, 3, 0.6)], None), ([(1.2, 3, 0.6), (1.2, 3, 0.8)], None),
    ([(2.5, 3, 0.2), (1.2, 3, 0.6), (1.2, 3, 1.1)], 1.2), ([(1.0, 0.5, 0.6), (1.0, 0.5, 1.6)], None), ([], None),
    ([(1.2, 3, 0.6), (math.nan, 3, 1.1)], math.inf)])
def test_reading(takes, reads):
    m = R.KeyUp()
    for t in takes:
        m.take(*t)
    assert m.reading() == reads


def test_tries_counts_an_hour_of_one_band(tmp_path):
    p = str(tmp_path / "t.tsv")
    assert R.tries(p, "40m", 5000) == 0
    for band, t in (("40m", 1000), ("40m", 1401), ("20m", 2000), ("40m", 4000)):
        R.note_try(p, band, t, "usbctl")
    assert R.tries(p, "40m", 5000) == 2
    with open(p, "a") as f:
        f.write("not a carrier\n")
    with pytest.raises(ValueError):
        R.tries(p, "40m", 5000)


# --- the order: a test key-up, its reading, then the row
@pytest.mark.parametrize("swr", [1.0, 1.49])
def test_x_keys_after_a_reading_under_the_go(go, swr):
    radio, run = go
    radio.swrs = [swr, 1.0]
    code, out = run("X")
    assert code == 0 and radio.steps == [11, 1], out
    assert 0 < radio.ups[0][2] <= 3000 and radio.key_at[1] - radio.key_at[0] >= 30


@pytest.mark.parametrize("swr", [1.5, 1.51, 1.99, 2.5, 9.0])
def test_x_leaves_the_band_over_the_go(go, swr):
    radio, run = go
    radio.swrs = [swr]
    code, out = run("X")
    assert code != 0 and radio.steps == [11] and "the band is left" in out, out
    assert radio.ups[0][2] < 1000 and not radio.tx and not tries_file()          # ended at once, and no carrier


@pytest.mark.parametrize("case", ["no field", "1.00 at 0.5 W"])
def test_x_leaves_the_band_without_a_reading(go, case, monkeypatch):
    radio, run = go
    if case == "no field":
        monkeypatch.setattr(U, "X_OPTIONAL", {"swr"})
        radio.no_live, radio.swrs = True, [0.0]
    else:
        radio.watts[11], radio.swrs = 0.5, [1.0]
    code, out = run("X", *B.SAID)
    assert code != 0 and radio.steps == [11] and "no SWR reading of a test key-up" in out and "--test-step" in out, out
    assert not tries_file()                      # too little power is no mismatch: no carrier for it


def test_x_never_keys_on_an_old_reading(go):
    radio, run = go
    code, out = run("X", "--gap", "125")
    assert code == 2 and radio.steps == [11] and "s ago, not in the last 120 s" in out, out


def test_x_reads_again_before_a_reading_is_too_old(go):
    radio, run = go
    code, out = run("X", "--gap", "60", "--max-step", "2", "--swr-blind-ok", "40m")
    assert code == 0 and radio.steps == [11, 1, 11, 2], out


def test_x_reads_again_when_the_time_would_run_out_before_the_keyup(go):
    radio, run = go
    radio.watts[3] = 0.7
    code, out = run("X", "--gap", "36", "--max-step", "3", "--swr-blind-ok", "40m")
    assert code == 0 and radio.steps == [11, 1, 2, 11, 3], out


def test_a_trip_in_the_rows_keyup_takes_the_reading_away(go):
    radio, run = go
    was = radio.key

    def key(src):
        radio.swr_trips = int(len(radio.ups) == 1)          # the row's own first key-up
        return was(src)
    radio.key = key
    code, out = run("X", *B.SAID)
    assert code == 0 and radio.steps == [11, 1, 11, 1] and not tries_file(), out


def test_x_a_rows_own_reading_stands_too(go):
    radio, run = go
    radio.watts = {n: 2.5 for n in range(1, 26)}
    code, out = run("X", "--max-step", "3", step="3")
    assert code == 0 and radio.steps == [3, 1, 2, 3], out


@pytest.mark.parametrize("swr,watts,stops", [(1.51, 2.5, True), (1.99, 2.5, True), (1.99, 1.5, False), (2.0, 1.5, True), (1.49, 2.5, False)])
def test_x_the_rows_own_keyup_ends_at_the_limit(go, swr, watts, stops):
    radio, run = go
    radio.watts[1], radio.swrs = watts, [1.2, swr]
    code, out = run("X")
    assert radio.steps == [11, 1] and (code != 0) == stops, out
    assert (radio.ups[1][2] < 1000) == stops and not radio.tx


def test_each_band_has_its_own_test(go):
    radio, run = go
    radio.swrs = [1.8, 1.2]
    code, out = run("X", "--bands", "40m,20m=14250000", step="40m=11,20m=2")
    assert radio.steps[0] == 11 and radio.steps[1] == 2 and "40m: SWR 1.80" in out, out


@pytest.mark.parametrize("row,rest", [("K1", [1]), ("K4", [1]), ("T2", [1, 1]), ("T3", [1])])
def test_every_keyed_row_reads_first(go, row, rest):
    radio, run = go
    if row == "T2":
        code, out = run(row, "--paths", "cat", "--count", "2")
    else:
        code, out = run(row)
    assert radio.steps[0] == 11 and radio.ups[0][1] == 6 and radio.ups[0][2] <= 3000, out     # an FM carrier in K4 too
    assert [s for s in radio.steps if s != 11] == rest and radio.ups[1][1] == (3 if row == "K4" else 6) or row == "K4", out
    assert "!!!" not in out and code == 0, out


def test_k2_reads_before_each_press(go):
    """A press moves the tuner's relays: the reading before it is another match's."""
    radio, run = go
    code, out = run("K2")
    assert code == 0 and radio.steps == [11] * 4 and "none keyed" in out, out


@pytest.mark.parametrize("row", ["X", "K1", "K2", "K4", "T2", "T3"])
@pytest.mark.parametrize("bad", [None, {"swr": 1.51}, {"t": -121.0}, {"hz": 1}, {"watts": 0.5, "swr": 1.0}])
def test_the_gate_is_in_the_keyup_itself(go, row, bad, monkeypatch):
    """Whatever a row does before it, x_keyup and k2_press key nothing without a reading that stands."""
    radio, run = go

    def ready(ctx, name, hz, *a, **k):
        ctx.swr_at = bad and {"swr": 1.2, "watts": 3.0, "hz": hz, **bad, "t": ctx.clock() + bad.get("t", 0.0)}
        return True
    monkeypatch.setattr(U, "swr_ready", ready)
    code, out = run(row, *(["--paths", "cat"] if row == "T2" else []))
    assert code == 3 and radio.steps == [] and not any(a[0] == "U" for a in radio.rig_cmds), out


@pytest.mark.parametrize("step", ["", "0", "26", "x", "40m=", "40m=9,40m=10", "20m=11"])
def test_no_test_step_no_keyup(go, step):
    radio, run = go
    code, out = run("X", step=step)
    assert code == 3 and radio.steps == [] and "--test-step" in out, out


def test_a_computer_that_slept_has_no_reading(go):
    """The program's clock stands still while the computer sleeps, so the reading would look seconds old."""
    radio, run = go
    was = radio.clock.sleep

    def sleep(s):
        if len(radio.ups) == 1 and not radio.tx and not radio.asleep:
            radio.asleep = 3600.0
        was(s)
    radio.clock.sleep = sleep
    code, out = run("X")
    assert code == 2 and radio.steps == [11] and "s ago, not in the last 120 s" in out, out


@pytest.mark.parametrize("watts,keys", [(7.9, True), (8.0, False), (40.0, False)])
def test_a_short_keyup_is_no_full_power(go, watts, keys):
    radio, run = go
    radio.watts[11] = watts
    code, out = run("X")
    assert radio.steps == ([11, 1] if keys else [11]) and (code == 0) == keys, out
    assert keys or radio.ups[0][2] < 1000 and "a lower --test-step" in out, out


@pytest.mark.parametrize("word,go_", [
    ("1970-01-02T00:00Z", True), ("1970-01-01T22:00Z", True), ("1970-01-01T21:59Z", False), ("1970-01-02T00:01Z", False), ("1", False), ("yes", False), ("", False)])
def test_the_word_runs_out(word, go_):
    assert (R.word(word, 86400.0) is None) == go_


@pytest.mark.parametrize("row", ["X", "K3"])
def test_a_saved_command_keys_no_carrier(go, row):
    radio, run = go
    radio.clock.now += 86400
    radio.swrs = [1.8]
    code, out = run(row, "--owner-said-tune", "1970-01-01T18:00Z")
    assert radio.steps == ([11] if row == "X" else []) and "is not from the last 2 h" in out and not tries_file(), out


def test_a_sleep_in_the_keyup_ages_its_reading(go):
    """The lid shut while the test key-up is on the air, or as it unkeys: the reading is from before the sleep."""
    radio, run = go
    was = radio.unkey

    def unkey(*a, **k):
        radio.asleep = 3600.0 if radio.tx else radio.asleep
        return was(*a, **k)
    radio.unkey = unkey
    code, out = run("X")
    assert code != 0 and radio.steps == [11] and "s ago, not in the last 120 s" in out, out


def test_a_carrier_is_no_full_power(go):
    radio, run = go
    radio.watts[1] = 8.0
    code, out = run("K3", *B.SAID)
    assert radio.steps == [1] and code == 2 and radio.ups[0][2] < 1000 and "a tune key-up shows 8.0 W" in out, out


# --- tuning carriers: off unless the maintainer said so, 3 s and 3 tries at most
def test_no_carrier_without_the_word(go):
    radio, run = go
    radio.swrs = [1.8, 1.8, 1.2]
    code, out = run("X")
    assert radio.steps == [11] and "--owner-said-tune" in out and not tries_file(), out


def test_a_carrier_then_the_test_again(go):
    radio, run = go
    radio.swrs = [1.8, 1.8, 1.2, 1.2]
    code, out = run("X", *B.SAID)
    assert code == 0 and radio.steps == [11, 11, 11, 1] and len(tries_file()) == 1, out
    assert radio.ups[0][2] < 1000 and 2500 <= radio.ups[1][2] <= 3000             # the carrier whole, over the limit or not
    assert min(b - a for a, b in zip(radio.key_at, radio.key_at[1:])) >= 30


def test_three_carriers_at_most_and_the_hour_holds_over_runs(go):
    radio, run = go
    radio.swrs = [1.8]
    code, out = run("X", *B.SAID)
    assert code != 0 and len(radio.steps) == 7 and len(tries_file()) == 3 and "40m had 3 in this run" in out, out
    assert max(ms for _, _, ms in radio.ups) <= 3000
    code, out = run("X", *B.SAID)
    assert len(radio.steps) == 8 and len(tries_file()) == 3 and "40m had 3 in the last hour" in out, out
    radio.clock.now += 3700
    run("X", *B.SAID)
    assert len(tries_file()) == 6


def test_no_carrier_when_the_count_is_not_known(go):
    radio, run = go
    radio.swrs = [1.8]
    os.makedirs(U.KEY_DIR, exist_ok=True)
    with open(os.path.join(U.KEY_DIR, R.TRIES_FILE), "w") as f:
        f.write("no carrier's line\n")
    code, out = run("X", *B.SAID)
    assert radio.steps == [11] and "is not known" in out, out


def test_the_radios_trip_ends_a_carrier_and_it_counts(go):
    radio, run = go
    radio.swrs, radio.swr_trips = [1.2], 2       # the test's and the carrier's
    code, out = run("X", *B.SAID)
    assert code == 0 and radio.steps == [11, 11, 11, 1] and len(tries_file()) == 1, out


def test_k3_is_a_carrier(go):
    radio, run = go
    code, out = run("K3")
    assert code == 3 and radio.steps == [] and "--owner-said-tune" in out, out
    radio.swrs, radio.tune_s = [2.6], None
    code, out = run("K3", *B.SAID)
    assert radio.steps == [1] and 2500 <= radio.ups[0][2] <= 3000 and len(tries_file()) == 1, out


def test_dry_says_the_test_and_keys_nothing(go):
    radio, run = go
    code, out = run("X", "--dry")
    assert code == 0 and radio.steps == [] and "would first read the SWR at 7165000 Hz" in out, out

"""watts.py on usbctl's own stand-in radio (test_usbctl.py's XRadio): no radio, no port."""
import csv
import io

import pytest

import test_usbctl as TU
import watts

U = TU.U
_key_dir = TU._key_dir          # usbctl's own tests' autouse fixture: a KEY_DIR of the test's
WATCHED = ("--tx", "--reset", "--owner-watching")


class Probe(TU.XProbe):
    """The record's 22 words, as a TXL4 image gives them."""
    def _words(self, sym, off, n, timeout=120):
        r = self.r
        w = TU.XWatch(r).next(0)[1]["txl"] + [0] * 7
        w[0], w[9], w[14], w[17] = U.TXL_MAGIC, 88, 31 << 16 | 410, 30 << 16 | 402
        w[20], w[21] = 1280 << 16 | 1321, 40 << 16 | 1275
        return w[:n]


@pytest.fixture
def rig(tmp_path):
    clock = TU.Clock()
    radio = TU.XRadio(clock)
    radio.fwd, radio.scale = 0.5, 500       # as shown; a fifth of it by the record, as at the low steps
    radio.lens, radio.steps, radio.modes, radio.timers, radio.srcs = [], [], [], [], []
    radio.at = {}                   # key-up number: what happens, and how far into it
    key, unkey = radio.key, radio.unkey

    def on(src):
        was = radio.tx
        ok = key(src)
        if radio.tx and not was:
            radio.steps.append(radio.step), radio.modes.append(radio.ma), radio.timers.append(radio.settings[437][0])
            radio.srcs.append(src)
            if radio.keyups in radio.at:
                radio.events.append(radio.at[radio.keyups])
        return ok

    def off(src, reason=0):
        was, since = radio.tx, radio.since
        r = unkey(src, reason)
        if was and not radio.tx:
            radio.lens.append((since, clock()))
        return r
    radio.key, radio.unkey = on, off
    elf = tmp_path / "elf"
    elf.write_bytes(b"image")

    def run(*argv, band="40m", probe=None):
        out = io.StringIO()
        code = watts.run(U, ["T2", "--elf", str(elf), "--run", str(tmp_path / "run"), "--port", "fake", "--gap-file", str(tmp_path / "gap"),
                             "--sheet", str(tmp_path / "sheet"), "--band", band, *argv],
                         opener=lambda path: TU.FakePort(radio), clock=clock, sleep=clock.sleep, out=out,
                         probe=probe or Probe(radio), rig_run=radio.rigctl, wall=clock, boot=clock)
        return code, out.getvalue()
    return radio, run, tmp_path


def rows(tmp):
    with open(tmp / "run" / "watts.csv") as f:
        return list(csv.DictReader(f))


def trip(r):
    r.unkey("swr", reason=1)
    r.flags_x = 4


def test_the_whole_band(rig):
    radio, run, tmp = rig
    before = (radio.fa, radio.ma, radio.step, radio.settings[437][0])
    code, out = run(*WATCHED)
    assert code == 0 and not radio.tx, out
    assert radio.steps == [14, 10, 13, 15, 20] and radio.modes == [6, 2, 2, 6, 2]
    assert radio.srcs == ["link", "cat", "cat", "link", "cat"] and radio.timers == [40] * 5
    lens = [b - a for a, b in radio.lens]
    assert 2.9 < lens[0] < 3.6 and all(4.95 <= x < 5.6 for x in lens[1:]), lens
    assert all(b[0] - a[1] >= 30 for a, b in zip(radio.lens, radio.lens[1:])), radio.lens
    got = rows(tmp)
    assert [(r["mode"], r["step"]) for r in got] == [("CW", "10"), ("CW", "13"), ("FM", "15"), ("CW", "20")]
    r = got[0]
    assert (r["radio_w"], r["fwd_counts"], r["ref_counts"], r["drive"], r["volts_before"], r["volts_keyed"], r["volts_low"], r["pa_c"],
            r["swr"]) == ("0.50", "402", "30", "0.088", "13.21", "12.80", "12.75", "30", "1.20"), r
    lines = [x for x in (tmp / "sheet").read_text().splitlines() if "METER ____ W" in x]
    assert len(lines) == 4 and "expected 1.1 (range 1) / 1.4 W (range 0) | radio 0.50 W" in lines[0] and "after the unkey" in lines[0]
    assert (radio.fa, radio.ma, radio.step, radio.settings[437][0]) == before
    assert U.X_KEY_MAX_S == 5.0 and U.X_SWR_MAX == 3.0 and U.X_TRY_S == 1.0 and U.ROWS["T2"] is U.row_T2


def test_dry_keys_nothing(rig):
    radio, run, tmp = rig
    radio.settings[169][0] = 1                  # TX lock on, as a dry run leaves it
    code, out = run("--dry")
    assert code == 0 and radio.keyups == 0 and "for 4 key-downs, nothing keyed" in out and rows(tmp) == [], out
    assert "for 5.00 s by cat, CW step 20" in out


@pytest.mark.parametrize("argv,band", [
    (["--tx", "--reset"], "40m"), (["--tx", "--reset"], "160m"), (["--tx", "--reset", "--steps", "20"], "20m"),
    (["--tx", "--reset", "--steps", "12"], "17m"), (["--tx", "--reset", "--steps", "10"], "12m"),
    (["--tx", "--owner-watching"], "40m"), ([], "40m"), (["--dry", "--tx"], "40m"),
    (["--dry", "--steps", "25"], "40m"), (["--dry", "--steps", "10,10"], "40m")])
def test_refused_before_anything(rig, argv, band):
    radio, run, _ = rig
    code, out = run(*argv, band=band)
    assert code == 3 and "WATTS refused" in out and radio.keyups == 0 and not radio.sent, out


def test_a_band_with_no_reading_runs_watched(rig):
    radio, run, _ = rig
    probe = Probe(radio)
    plans = probe.plans()
    probe.plans = lambda: {k: v + [(24890000, 24990000, "12 m")] for k, v in plans.items()}
    code, out = run(*WATCHED, probe=probe, band="12m")
    assert code == 0 and radio.keyups == 3 and out.count("not measured (range 0)") == 2, out


def test_alone_only_the_low_steps(rig):
    radio, run, _ = rig
    code, out = run("--tx", "--reset", "--steps", "10")
    assert code == 0 and radio.steps == [14, 10], out


def test_another_image_or_the_lock_on_keys_nothing(rig):
    radio, run, _ = rig
    probe = Probe(radio)
    probe.image_differs = lambda: "the radio runs another image"
    code, out = run(*WATCHED, probe=probe)
    assert code == 3 and "another image" in out and radio.keyups == 0, out
    radio.settings[169][0] = 1
    code, out = run(*WATCHED)
    assert code == 3 and "TX lock" in out and radio.keyups == 0, out


def test_the_tuner_gets_three_tries(rig):
    radio, run, tmp = rig
    radio.at = {n: (2.0, trip) for n in (1, 2, 3)}
    code, out = run(*WATCHED)
    assert code == 1 and radio.keyups == 3 and not radio.tx and "NO MATCH after 3 tries" in out and rows(tmp) == [], out


def test_matched_on_the_second_try(rig):
    radio, run, _ = rig
    radio.at = {1: (2.0, trip)}
    code, out = run(*WATCHED, "--steps", "10")
    assert code == 0 and radio.steps == [14, 14, 10] and "matched on try 2" in out, out


def test_a_high_swr_while_the_tuner_works_is_the_radio_s_to_end(rig):
    radio, run, _ = rig
    radio.at = {1: (0.5, lambda r: (setattr(r, "swr", 6.0), r.events.append((2.0, lambda r: setattr(r, "swr", 1.4)))))}
    code, out = run(*WATCHED, "--steps", "10")
    assert code == 0 and radio.steps == [14, 10] and "matched on try 1: SWR 1.40" in out, out


STOPS = {"trip": (2.5, trip, "a trip or limit: reason 1"),
         "swr": (2.5, lambda r: setattr(r, "swr", 3.4), "SWR 3.40"),
         "pa": (2.5, lambda r: setattr(r, "pa", 50), "PA 50 C"),
         "volts": (2.5, lambda r: setattr(r, "mv", 11400), "supply 11400 mV"),
         "late read": (2.5, lambda r: setattr(r.clock, "now", r.clock.now + 0.4), "a failed probe read: 500 ms between reads"),
         "lost read": (2.5, lambda r: setattr(r, "bad_read", True), "a failed probe read: openocd"),
         "knob": (2.5, lambda r: r.touch.__setitem__("detents", 41), "a front-panel change while keyed: knob detents 40 -> 41"),
         "ptt": (2.5, lambda r: r.touch.__setitem__("ptt", r.touch["ptt"] + 1), "a front-panel change while keyed: PTT or key presses"),
         "let go": (2.5, lambda r: r.unkey("mic"), "the radio unkeyed by itself"),
         "unkey": (2.5, lambda r: setattr(r, "stuck", {"cat"}), "the unkey was not seen by the probe within 1 s"),
         "no carrier": (0.0, lambda r: setattr(r, "fwd", 0.01), "the radio read no carrier")}


@pytest.mark.parametrize("what", list(STOPS))
def test_stops(rig, what):
    """In the first CW key-down: nothing keys after it, TX is off, and the words say which."""
    radio, run, tmp = rig
    at, act, words = STOPS[what]
    radio.at = {2: (at, act)}
    code, out = run(*WATCHED)
    assert code == 2 and radio.keyups == 2 and not radio.tx and rows(tmp) == [], out
    ended = [x for x in out.splitlines() if x.startswith("WATTS 40m ENDED after 0 of 4")]
    assert len(ended) == 1 and words in ended[0], out
    if what != "no carrier":
        assert "unkey sent on every path" in ended[0], out
    a, b = radio.lens[1]
    assert b - a < (6.6 if what == "unkey" else 5.6 if what == "no carrier" else 4.0), (b - a, out)


def test_touched_between_two_key_downs(rig):
    radio, run, tmp = rig
    unkey = radio.unkey

    def off(src, reason=0):
        r = unkey(src, reason)
        if radio.keyups == 2:
            radio.at_clock = radio.clock() + 10
        return r
    radio.unkey, radio.at_clock, tick = off, None, radio.tick

    def later():
        if radio.at_clock and radio.clock() > radio.at_clock:
            radio.touch["keys"], radio.at_clock = 8, None
        tick()
    radio.tick = later
    code, out = run(*WATCHED)
    assert code == 2 and radio.keyups == 2 and len(rows(tmp)) == 1 and "the radio was touched: key events 7 -> 8" in out, out

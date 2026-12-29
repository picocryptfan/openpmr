"""Host tests for link.py and steptable.py: a fake radio on a pseudo-terminal answers the link, no radio needed.
LINK_PY and STEPTABLE_PY in the environment run the tests against another copy of link.py or steptable.py
(to check an old one fails)."""

import importlib.util
import signal
import io
import os
import re
import subprocess
import sys
import threading
import time
import tty

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "pmr171"))
from pmr171 import oproto as o  # noqa: E402

LINK_PY = os.environ.get("LINK_PY", os.path.join(HERE, "link.py"))
spec = importlib.util.spec_from_file_location("pmr171_steptable", os.environ.get("STEPTABLE_PY", os.path.join(HERE, "steptable.py")))
st = importlib.util.module_from_spec(spec)
spec.loader.exec_module(st)


class FakeRadio:
    """Answers HELLO with HELLO_ACK; each PTT on goes to on_ptt(n, seconds since the first, reply);
    a PTT off gets PTT_STATE off, reason off_reason (0 unless a test sets it). It has a tuner floor: a kept step under
    floor reads as floor in STATE while the Low power row (low; None: an image without it) is off. watts is the
    Power in watts row (0.1 W, 0 in steps; None: an image without it; "mute": never answered). METERS go out
    every 50 ms once asked for, with fwd_dw while PTT is on. at(seconds, frames) sends frames that long after the first PTT on."""

    def __init__(self, on_ptt=None):
        self.master, self.slave = os.openpty()
        tty.setraw(self.slave)
        self.port = os.ttyname(self.slave)
        self.on_ptt, self.seq, self.got, self.timed = on_ptt, 0, [], []
        self.t_first, self.off_reason = None, 0
        self.kept, self.floor, self.low, self.hz, self.flags = 19, 0, None, 7165000, 0
        self.watts, self.swr_x100 = None, 0
        self.steps_known, self.meters, self.fwd_dw, self.sub, self.t_m, self.stick = True, True, 0, False, 0, False
        self.stop = threading.Event()
        self.th = threading.Thread(target=self.loop, daemon=True)
        self.th.start()

    def frame(self, t, fields=None):
        self.seq = (self.seq + 1) & 0xFF
        return o.encode(t, self.seq, fields)

    def ptt_state(self, on, reason=0, txcheck=0):
        return self.frame(o.T.PTT_STATE, {"on": on, "reason": reason, "txcheck": txcheck})

    def used(self):
        return max(self.kept, 0 if self.low else self.floor)

    def state(self):
        f = {"rx_hz": self.hz, "tx_hz": self.hz, "mode": 5, "flags": self.flags, "filter_hz": 0, "power_dw": 0}
        return self.frame(o.T.STATE, dict(f, power_step=self.used()) if self.steps_known else f)

    def setting(self, f, t):
        if f["item"] == 0x4000 + 989 and self.watts is not None:
            return b"" if self.watts == "mute" else self.frame(o.T.SETTING, {
                "item": f["item"], "flags": 0, "value": self.watts, "min": 0, "max": 500, "text": "Power in watts"})
        if f["item"] != 0x4000 + 996 or self.low is None:
            return self.frame(o.T.ERROR, {"code": 3, "about_type": t, "about_seq": 0, "detail": 0})
        if t == o.T.SET_VALUE and not self.stick:
            self.low = f["value"]
        return self.frame(o.T.SETTING, {"item": f["item"], "flags": 0, "value": self.low, "min": 0, "max": 1,
                                        "text": "Low power"})

    def reply(self, *frames):
        os.write(self.master, b"".join(frames))     # one write: the frames reach the link in one read

    def at(self, secs, *frames):
        self.timed.append((secs, b"".join(frames)))

    def loop(self):
        import select
        dec = o.Decoder()
        while not self.stop.is_set():
            if self.t_first is not None:
                for item in [x for x in self.timed if time.monotonic() - self.t_first >= x[0]]:
                    self.timed.remove(item)
                    os.write(self.master, item[1])
            if self.sub and self.meters and time.monotonic() - self.t_m > 0.05:
                self.t_m = time.monotonic()
                self.reply(self.frame(o.T.METERS, {"signal_dbm_x10": 0, "fwd_dw": self.fwd_dw if self.ptt_ons() else 0,
                                                   "swr_x100": self.swr_x100, "battery_mv": 8000, "pa_temp_x10": 300}))
            r, _, _ = select.select([self.master], [], [], 0.01)
            if not r:
                continue
            try:
                data = os.read(self.master, 4096)
            except OSError:
                continue
            for t, _, p in dec.feed(data, int(time.monotonic() * 1000)):
                f = o.decode_payload(t, p)
                self.got.append((time.monotonic(), t, f))
                if t == o.T.HELLO:
                    self.reply(self.frame(o.T.HELLO_ACK, {"major": 1, "minor": 6, "max_payload": 1024, "model": 1,
                                                          "variant": 0, "caps": 0, "access": 0}))
                elif t == o.T.STATE_GET:
                    self.reply(self.state())
                elif t == o.T.STATE_SET:
                    self.kept = f.get("power_step", self.kept)
                    self.reply(self.state())
                elif t in (o.T.SET_GET, o.T.SET_VALUE):
                    self.reply(self.setting(f, t))
                elif t == o.T.SUBSCRIBE and f["stream"] == o.Stream.METERS:
                    self.sub = True
                elif t == o.T.PTT and f["on"]:
                    if self.t_first is None:
                        self.t_first = time.monotonic()
                    n = sum(1 for g in self.got if g[1] == o.T.PTT and g[2]["on"])
                    if self.on_ptt:
                        self.on_ptt(n, time.monotonic() - self.t_first, self)
                elif t == o.T.PTT:
                    self.reply(self.ptt_state(0, self.off_reason, 0))

    def ptt_ons(self):
        return sum(1 for g in self.got if g[1] == o.T.PTT and g[2]["on"])

    def close(self):
        self.stop.set()
        self.th.join(2)
        os.close(self.master)
        os.close(self.slave)


@pytest.fixture
def radio():
    made = []

    def make(on_ptt=None):
        made.append(FakeRadio(on_ptt))
        return made[-1]
    yield make
    for r in made:
        r.close()


STANDS = object()


def reading(swr=1.2, watts=5.0, hz=7165000, age=5):
    return "%.2f,%.1f,%d,%d" % (swr, watts, hz, time.time() - age)


def run_link(port, *args, timeout=20, read=STANDS):
    """read: ptt's READING, one that stands when not given (these key-ups are at step 19), None for none."""
    env = dict(os.environ, LINK_PORT=port)
    if args[0] == "ptt" and len(args) > 2 and read is not None:
        args += (reading() if read is STANDS else read,)
    t = time.monotonic()
    r = subprocess.run([sys.executable, LINK_PY] + [str(a) for a in args], env=env, capture_output=True, text=True,
                       timeout=timeout, stdin=subprocess.DEVNULL)
    return r.returncode, r.stdout + r.stderr, time.monotonic() - t


def keyed_first(n, dt, rd):
    if n == 1:
        rd.reply(rd.ptt_state(1))


def test_hold_keyed_prints_every_state(radio):
    rd = radio(keyed_first)
    code, out, took = run_link(rd.port, "ptt", 1.0, 19)
    assert code == 0, out
    assert "PTT_STATE on reason 0 (as asked) txcheck 0 at +0." in out
    assert "PTT off after 1." in out
    assert "PTT_STATE off reason 0 (as asked)" in out          # the answer to the closing PTT off is printed
    assert rd.ptt_ons() >= 4                                    # repeats every 250 ms


def test_refusal_at_once_ends_hold(radio):
    rd = radio(lambda n, dt, r: r.reply(r.ptt_state(0, 1, 51)) if n == 1 else None)
    code, out, took = run_link(rd.port, "ptt", 5.0, 19)
    assert code == 3, out
    assert "PTT_STATE off reason 1 (refused by the TX check) txcheck 51 at +0." in out
    assert "radio reports PTT off: reason 1 (refused by the TX check) txcheck 51" in out
    assert "no key-up" in out
    assert took < 4.5 and rd.ptt_ons() == 1                     # not the whole 5 s hold


def test_off_inside_first_half_second_after_on(radio):
    def f(n, dt, rd):
        if n == 1:
            rd.reply(rd.ptt_state(1))
            rd.at(0.3, rd.ptt_state(0, 1, 17))
    rd = radio(f)
    code, out, took = run_link(rd.port, "ptt", 5.0, 19)
    assert code == 3, out
    assert "radio reports PTT off: reason 1 (refused by the TX check) txcheck 17 at 0." in out
    assert took < 4.5                                           # not the whole 5 s hold


def test_on_and_off_in_one_read_no_hang(radio):
    rd = radio(lambda n, dt, r: r.reply(r.ptt_state(1), r.ptt_state(0, 1, 51)) if n == 1 else None)
    code, out, took = run_link(rd.port, "ptt", 6.0, 19)
    assert code == 3, out
    assert out.index("PTT_STATE on") < out.index("PTT_STATE off reason 1")
    assert took < 5.5                                           # not the whole 6 s hold


def test_trip_later_ends_hold(radio):
    def f(n, dt, rd):
        if n == 1:
            rd.reply(rd.ptt_state(1))
            rd.at(1.5, rd.ptt_state(0, 1, 47))
    rd = radio(f)
    code, out, took = run_link(rd.port, "ptt", 10.0, 19)
    assert code == 3, out
    assert "radio reports PTT off: reason 1 (refused by the TX check) txcheck 47 at 1." in out
    assert "no key-up" not in out
    assert took < 4.5


def test_no_reply_says_so(radio):
    rd = radio(None)
    code, out, took = run_link(rd.port, "ptt", 1.0, 19)
    assert code == 4, out
    assert "no PTT_STATE answered the PTT request" in out


# steptable.py


def fake_low(monkeypatch):
    """No radio for the Low power row here: test_lowpower.py has it."""
    class Low:
        lost = ""

        def __init__(self, port, who, say):
            assert port == "a port"

        def __enter__(self):
            return self

        def steps_only(self):
            pass

        def __exit__(self, *exc):
            return False
    monkeypatch.setenv("LINK_PORT", "a port")
    monkeypatch.setattr(st.lowpower, "LowPower", Low)


def setup_table(monkeypatch, tmp_path, ptt_result, keyups_after):
    monkeypatch.setenv("GAP_S", "35")
    fake_low(monkeypatch)
    monkeypatch.setenv("STEPTABLE_LOG", str(tmp_path / "steptable.log"))
    idle = dict(keyups=41, t_un=30, flags=0)        # at the start and just before the key-up
    reads = iter([idle, idle, dict(keyups=keyups_after, tx_hz=7165000, keyed_ms=2600, fwd=1.0, rev=0.004, swr=1.14,
                                   step=19, flags=0, t_key=30, t_peak=33, t_un=31, scale=1.0)])
    monkeypatch.setattr(st, "txlast", lambda *a: next(reads))

    def link(*args, watch=None):
        if args[0] == "step":
            return 0, "hello ack: model 1 variant 0 access 1\nstate: {'rx_hz': 7165000, 'tx_hz': 7165000, " \
                      "'mode': 5, 'power_step': 19}\n"
        return ptt_result
    monkeypatch.setattr(st, "link", link)


def test_table_refusal_logged_whole(monkeypatch, tmp_path):
    out = ("hello ack: model 1 variant 0 access 1\nPTT on 5.0 s at 16:59:05.100 UTC\n"
           "PTT_STATE off reason 1 (refused by the TX check) txcheck 51 at +0.010 s, 16:59:05.110 UTC\n"
           "radio reports PTT off: reason 1 (refused by the TX check) txcheck 51 at 0.011 s: hold ended, no key-up\n")
    setup_table(monkeypatch, tmp_path, (3, out), 41)
    with pytest.raises(SystemExit) as e:
        st.main(["steptable.py", "--owner-watching", "7165000", "19"])
    assert e.value.code == 3
    log = (tmp_path / "steptable.log").read_text()
    for line in out.splitlines():
        assert "  | " + line in log
    assert "step 19: link.py ptt exit 3, its output:" in log
    assert "step 19: the PTT request got NO key-up (radio reports PTT off: reason 1" in log
    assert "no new key-up read" in log


def test_table_keyed_record(monkeypatch, tmp_path):
    out = ("PTT on 5.0 s at 17:00:00.000 UTC\nPTT_STATE on reason 0 (as asked) txcheck 0 at +0.012 s, 17:00:00.012 UTC\n"
           "PTT off after 5.0 s (keyed at 0.012 s)\n")
    setup_table(monkeypatch, tmp_path, (0, out), 42)
    st.main(["steptable.py", "--owner-watching", "7165000", "19"])
    log = (tmp_path / "steptable.log").read_text()
    assert "  | PTT_STATE on reason 0 (as asked)" in log and "NO key-up" not in log
    assert "step 19: keyed 2600 ms" in log and log.rstrip().endswith("band done")


def test_table_link_hang_logged(monkeypatch, tmp_path):
    def hang(*a, **k):
        raise subprocess.TimeoutExpired(a[0], 60, output=b"PTT on 5.0 s at 17:00:00.000 UTC\n", stderr=None)
    monkeypatch.setattr(st.subprocess, "run", hang)
    code, out = st.link("ptt", 5)
    assert code is None and "PTT on 5.0 s" in out and "did not end within 60 s" in out
    st.log = open(tmp_path / "l.log", "a")
    monkeypatch.setattr(st, "link", lambda *a, **k: (code, out))
    assert st.ptt_record(19, 5)[0] is False
    st.log.close()
    log = (tmp_path / "l.log").read_text()
    assert "link.py ptt stopped" in log and "got NO key-up (link.py did not end within 60 s" in log


def test_table_with_real_link(radio, monkeypatch, tmp_path):
    rd = radio(lambda n, dt, r: r.reply(r.ptt_state(1), r.ptt_state(0, 1, 51)) if n == 1 else None)
    monkeypatch.setenv("LINK_PORT", rd.port)
    st.log = open(tmp_path / "r.log", "a")
    assert st.ptt_record(19, 3, read=(reading(),))[0] is True                         # keyed, then tripped: a key-up was reported
    st.log.close()
    log = (tmp_path / "r.log").read_text()
    assert "link.py ptt exit 3" in log and "  | radio reports PTT off: reason 1" in log


# steptable.py's stop rules (Aram's review of #94): a stand-in link.py and txlast, a clock that doesn't wait

CLEAN = ("PTT on 5.0 s at 17:00:00.000 UTC\nPTT_STATE on reason 0 (as asked) txcheck 0 at +0.012 s, 17:00:00.012 UTC\n"
         "PTT off after 5.0 s (keyed at 0.012 s)\n")
OWNER_OFF = ("PTT on 5.0 s at 17:00:00.000 UTC\nPTT_STATE on reason 0 (as asked) txcheck 0 at +0.012 s, 17:00:00.012 UTC\n"
             "PTT_STATE off reason 6 (the operator unkeyed) txcheck 0 at +2.000 s, 17:00:02.000 UTC\n"
             "radio reports PTT off: reason 6 (the operator unkeyed) txcheck 0 at 2.001 s: hold ended\n")


class Clock:
    strftime, gmtime = staticmethod(time.strftime), staticmethod(time.gmtime)

    def __init__(self):
        self.now, self.slept = 1000.0, []

    def time(self):
        return self.now

    def sleep(self, secs):
        self.slept.append(secs)
        self.now += secs


def table(monkeypatch, tmp_path, steps, freq=7165000, ptt=None, over=None, key_s=5, watching=True, gap_s=35,
          extra=(), on_read=None, step_code=0, owner=None, stdin=None):
    """main() on steps; ptt(step) gives link.py ptt's (exit code, output); over[step] changes that step's record;
    on_read(s, clock) runs at each pmr171_txlast read; step_code is link.py step's exit code; owner[step] is the
    line typed in for the owner's SWR reading of that step, "STEP 1.3" when not given, None for the input closed;
    stdin, when given, is the whole input as typed, read by the real ask() instead.
    Returns (exit code, the steps keyed, the log, the clock)."""
    monkeypatch.setenv("GAP_S", str(gap_s))
    fake_low(monkeypatch)
    monkeypatch.setenv("KEY_S", str(key_s))
    monkeypatch.setenv("STEPTABLE_LOG", str(tmp_path / "steptable.log"))
    clock = Clock()
    monkeypatch.setattr(st, "time", clock)
    s = dict(keyups=41, step=None, keyed=[], flags=0)

    def link(*args, watch=None):
        if args[0] == "step":
            s["step"] = int(args[1])
            return step_code, "hello ack: model 1 variant 0 access 1\nstate: {'rx_hz': %d, 'tx_hz': %d, 'mode': 5, " \
                      "'power_step': %d}\n" % (freq, freq, s["step"])
        s["keyed"].append(s["step"])
        s["keyups"] += 1
        s["secs"] = args[1]
        s.setdefault("held", []).append(args[1])
        s.setdefault("read", []).append(args[3:])
        clock.now += args[1]
        assert args[2] == s["step"], "link.py was not told the step"
        why = watch()
        if why:
            return 6, CLEAN + "steptable.py stopped link.py: %s\n" % why
        return ptt(s["step"]) if ptt else (0, CLEAN)

    def txlast(elf, timeout=90):
        if on_read:
            on_read(s, clock)
        if s.get("unread"):
            return None
        if not s["keyed"]:
            return dict(keyups=s["keyups"], t_un=30, flags=s["flags"])
        rec = dict(keyups=s["keyups"], tx_hz=freq, keyed_ms=s["secs"] * 1000 - 100, fwd=1.0, rev=0.004, swr=1.14,
                   step=s["step"], flags=s["flags"], t_key=30, t_peak=33, t_un=31, scale=1.0)
        rec.update((over or {}).get(s["step"], {}))
        return rec
    def ask(prompt):
        s.setdefault("asked", []).append(s["step"])
        return (owner or {}).get(s["step"], "%d 1.3" % s["step"])
    monkeypatch.setattr(st, "link", link)
    monkeypatch.setattr(st, "txlast", txlast)
    if stdin is None:
        monkeypatch.setattr(st, "ask", ask, raising=False)
    else:
        monkeypatch.setattr(sys, "stdin", io.StringIO(stdin))
    code = 0
    try:
        st.main(["steptable.py"] + (["--owner-watching"] if watching else []) + list(extra) + [str(freq)] + [str(x) for x in steps])
    except SystemExit as e:
        code = e.code
    logf = tmp_path / "steptable.log"
    clock.held, clock.read = s.get("held", []), s.get("read", [])
    return code, s["keyed"], logf.read_text() if logf.exists() else "", clock


def test_table_clean_run_every_step_rest_after_keyup(monkeypatch, tmp_path):
    code, keyed, log, clock = table(monkeypatch, tmp_path, [19, 20, 21], key_s=40)
    assert code == 0 and keyed == [19, 20, 21] and log.rstrip().endswith("band done")
    assert clock.slept == [5] * 14          # each rest 35 s from the end of the key-up, read every 5 s; none after the last


def test_table_owner_ptt_stop_keys_nothing_more(monkeypatch, tmp_path):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21],
                                ptt=lambda n: (3, OWNER_OFF) if n == 20 else (0, CLEAN))
    assert code == 5 and keyed == [19, 20]
    assert "step 20: the key-up did not end as asked, stopping, no later step keyed: link.py ptt exit 3 " \
           "(radio reports PTT off: reason 6 (the operator unkeyed)" in log
    assert "band done" not in log


@pytest.mark.parametrize("code_out", [(3, OWNER_OFF), (4, CLEAN), (5, CLEAN + "port closed: x\n"), (1, CLEAN),
                                      (None, CLEAN + "link.py did not end within 60 s and was stopped\n")])
def test_table_any_unclean_link_end_stops(monkeypatch, tmp_path, code_out):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20], ptt=lambda n: code_out)
    assert code == 5 and keyed == [19] and "no later step keyed" in log


@pytest.mark.parametrize("flags", [r << 8 for r in range(1, 16)] + [0xFF00, 0x8, 0x2, 0x4, 0x10])
def test_table_any_trip_stops(monkeypatch, tmp_path, flags):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20], over={19: dict(flags=flags)})
    assert code == 4 and keyed == [19] and "trip flags 0x%x" % flags in log and "no later step keyed" in log


def test_table_no_swr_trip_of_16_dec_stops(monkeypatch, tmp_path):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20], over={19: dict(flags=0xC00)})
    assert code == 4 and keyed == [19] and "reason 12 (NO_SWR)" in log


@pytest.mark.parametrize("field", ["t_key", "t_peak", "t_un"])
def test_table_unknown_pa_temperature_stops(monkeypatch, tmp_path, field):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20], over={19: {field: -32768}})
    assert code == 4 and keyed == [19] and "PA temperature not known" in log


@pytest.mark.parametrize("rec", [dict(swr=1.81), dict(fwd=0.9, rev=0.11), dict(rev=0.12), dict(fwd=0.04, swr=1.0),
                                 dict(fwd=0.1, scale=2.0, swr=1.0), dict(swr=0.0)])
def test_table_swr_limits_of_pa_safety(monkeypatch, tmp_path, rec):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21], over={20: rec})
    assert code == 4 and keyed == [19, 20]


def test_table_needs_owner_watching(monkeypatch, tmp_path):
    code, keyed, _, _ = table(monkeypatch, tmp_path, [19], watching=False)
    assert code and "--owner-watching" in str(code) and keyed == []


def test_table_outside_ham_bands_keys_nothing(monkeypatch, tmp_path):
    code, keyed, _, _ = table(monkeypatch, tmp_path, [19], freq=7400000)
    assert code and "ham bands" in str(code) and keyed == []


def test_table_kill_ends_link(tmp_path):
    prog = ("import importlib.util, subprocess; sp = importlib.util.spec_from_file_location('s', %r); "
            "m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m); "
            "p = subprocess.Popen(['sleep', '30'], preexec_fn=m._die_with_parent); print(p.pid, flush=True)"
            % spec.origin)
    r = subprocess.run([sys.executable, "-c", prog], capture_output=True, text=True, timeout=10)
    pid = int(r.stdout)
    t, gone = time.monotonic(), False
    while time.monotonic() - t < 5 and not gone:
        try:
            gone = open("/proc/%d/stat" % pid).read().split(") ")[1][0] == "Z"
        except OSError:
            gone = True
        time.sleep(0.05)
    if not gone:
        os.kill(pid, signal.SIGKILL)
    assert gone, "link.py's stand-in outlived steptable.py"


def test_link_sigterm_sends_ptt_off(radio):
    rd = radio(keyed_first)
    p = subprocess.Popen([sys.executable, LINK_PY, "ptt", "10", "19", reading()], env=dict(os.environ, LINK_PORT=rd.port),
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, text=True)
    t = time.monotonic()
    while rd.ptt_ons() < 2 and time.monotonic() - t < 5:
        time.sleep(0.02)
    p.send_signal(signal.SIGTERM)
    out, _ = p.communicate(timeout=5)
    time.sleep(0.1)
    assert p.returncode == 6, out
    assert any(g[1] == o.T.PTT and not g[2]["on"] for g in rd.got)


# Aram's review of 7acbabfe (#94): the rest watched, no SWR reading stops, the record keyed, the setup checked

REST_HITS = {"the owner's PTT": lambda s: s.update(keyups=s["keyups"] + 1), "keyed now": lambda s: s.update(flags=1),
             "not read": lambda s: s.update(unread=True)}


@pytest.mark.parametrize("when", ["rest", "before the key-up"])
@pytest.mark.parametrize("hit", sorted(REST_HITS))
def test_table_rest_watched_stops_before_next_key_up(monkeypatch, tmp_path, hit, when):
    def on_read(s, clock):
        due = clock.now >= 1015 if when == "rest" else s["step"] == 20
        if s["keyed"] == [19] and due and not s.get("hit"):
            s["hit"] = True
            REST_HITS[hit](s)
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21], on_read=on_read)
    assert code == 6 and keyed == [19], log
    assert ("in the rest after step 19" if when == "rest" else "before step 20's key-up") in log
    assert "no later step keyed" in log and "band done" not in log


def test_table_keyed_after_hold_stops_by_name(monkeypatch, tmp_path):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20], over={19: dict(flags=0x1)})
    assert code == 4 and keyed == [19] and "the record still says keyed after the hold (KEYED" in log


@pytest.mark.parametrize("keyed_ms", [3900, 6100, 60000])
def test_table_keyed_time_checked(monkeypatch, tmp_path, keyed_ms):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20], over={19: dict(keyed_ms=keyed_ms)})
    assert code == 4 and keyed == [19] and "keyed %d ms" % keyed_ms in log


def test_table_no_swr_reading_stops_unless_owner_skips_first(monkeypatch, tmp_path):
    none, low = dict(fwd=0.04, swr=1.0), dict(fwd=0.1)      # 0.1 W: an SWR reading, and within steps 2 and 3
    for d in "abc":
        (tmp_path / d).mkdir()
    code, keyed, log, _ = table(monkeypatch, tmp_path / "a", [19, 20], over={19: none})
    assert code == 4 and keyed == [19] and "no SWR reading" in log
    code, keyed, log, _ = table(monkeypatch, tmp_path / "b", [1, 2, 3], extra=["--swr-skip-owner"], over={1: none, 2: low, 3: low})
    assert code == 0 and keyed == [1, 2, 3], log
    code, keyed, log, _ = table(monkeypatch, tmp_path / "c", [1, 2, 3], extra=["--swr-skip-owner"],
                                over={1: none, 2: none})
    assert code == 4 and keyed == [1, 2] and "no SWR reading" in log


@pytest.mark.parametrize("steps", [[2, 3], [19, 20, 25], [20]])
def test_table_swr_skip_owner_only_from_power_step_1(monkeypatch, tmp_path, steps):
    code, keyed, _, _ = table(monkeypatch, tmp_path, steps, extra=["--swr-skip-owner"], over={steps[0]: dict(fwd=0.04)})
    assert isinstance(code, str) and "power step 1" in code and "nothing keyed" in code and keyed == []


@pytest.mark.parametrize("rec", [dict(rev=0.1), dict(rev=0.05), dict(fwd=0.9, rev=0.09)])
def test_table_backstop_is_a_ninth_of_forward(monkeypatch, tmp_path, rec):
    """Reflected a tenth or less of forward on the record (SWR 1.9 or under there) is a good run, not a stop."""
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21], over={20: rec})
    assert code == 0 and keyed == [19, 20, 21], log


def test_table_owner_swr_asked_before_each_higher_step_and_logged(monkeypatch, tmp_path):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21], owner={19: "19 1.3", 20: "20 2.0"})
    assert code == 0 and keyed == [19, 20, 21], log
    assert "step 19: SWR on the owner's meter 1.30, the record's 1.14" in log
    assert "step 20: SWR on the owner's meter 2.00, the record's 1.14" in log
    assert "step 21: SWR on the owner's meter" not in log        # no step after it: not asked


@pytest.mark.parametrize("text,why", [("19 2.01", "over 2.0"), ("19 2.6", "over 2.0"), ("", "no SWR reading"),
                                      (None, "no SWR reading"), ("19 high", "no SWR reading"),
                                      ("19 0.5", "no SWR reading"), ("19 nan", "no SWR reading"),
                                      ("1.3", "no SWR reading"), ("19", "no SWR reading"),
                                      ("19 1.3 x", "no SWR reading"), ("20 1.3", "names step 20, not step 19"),
                                      ("18 1.3", "names step 18, not step 19")])
def test_table_owner_swr_over_2_or_missing_stops(monkeypatch, tmp_path, text, why):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21], owner={19: text})
    assert code == 7 and keyed == [19], log
    assert "before step 20: " in log and why in log and "no later step keyed" in log and "band done" not in log


def test_table_line_sent_twice_stops_at_the_next_step(monkeypatch, tmp_path):
    """Aram's review of 77dca5dc: through the FIFO a line sent twice answers the next step's question too.
    The reading names its step, so the second copy stops the run before step 21 keys."""
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21], stdin="19 1.3\n19 1.3\n20 1.3\n")
    assert code == 7 and keyed == [19, 20], log
    assert "step 19: SWR on the owner's meter 1.30" in log
    assert "before step 21: the owner's reading names step 19, not step 20" in log and "band done" not in log


def test_table_readings_typed_in_through_stdin(monkeypatch, tmp_path):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19, 20, 21], stdin="19 1.3\n20 1.5\n")
    assert code == 0 and keyed == [19, 20, 21] and "step 20: SWR on the owner's meter 1.50" in log, log


def symbol_out(words):
    """run.py symbol's output for these words, four to a line."""
    return "".join("+%03x: %s\n" % (i * 4, " ".join("%08x" % w for w in words[i:i + 4])) for i in range(0, len(words), 4))


def txl_words(magic):
    """A record in #71's (pa-record) layout: TXL3 has 17 words, the last two the supply; TXL2 the first 15."""
    w = [magic, 42, 7165000, 4900, 5100, 120, 114, 19, 900 | 905 << 16, 1000, 512 | 100 << 16, 0x1 << 8 | 0x4,
         30 | 33 << 16, 31, 700 | 12 << 16]
    return w + [1380 | 1310 << 16, 1290 | 250 << 16] if magic == 0x54584C33 else w


@pytest.mark.parametrize("magic", [0x54584C32, 0x54584C33, 0x54584C34])
def test_txlast_reads_txl2_and_txl3(monkeypatch, magic):
    """#71 (pa-record) makes the record TXL3, 17 words: the first 14 as TXL2's, so both read the same.
    pa-record-2: TXL4 (#159's 20 words and the supply, 22) keeps the same first 14 and reads the same too."""
    asked = []

    def run(cmd, **k):
        asked.append(cmd)
        n = int(cmd[cmd.index("--words") + 1])
        return subprocess.CompletedProcess(cmd, 0, symbol_out(txl_words(magic)[:n]), "")
    monkeypatch.setattr(st.subprocess, "run", run)
    r = st.txlast("fw.elf")
    assert r is not None and asked[0][asked[0].index("--sym") + 1] == "pmr171_txlast"
    assert (r["keyups"], r["tx_hz"], r["keyed_ms"], r["step"], r["flags"]) == (42, 7165000, 4900, 19, 0x104)
    assert (r["fwd"], r["rev"], r["swr"], r["t_key"], r["t_peak"], r["t_un"], r["scale"]) == (5.1, 0.12, 1.14, 30, 33, 31, 1.0)


CURVE = [0x42780000, 0x3EAF9DB2, 0x3B0B4396]      # 62.0, 0.343, 0.002125: the PMR-171's live counts curve


def curve_run(curve, scale_x100=200, hz=7165000):
    """run.py symbol's stand-in: the record, and the curve's words, None (an image without it) or an error's text."""
    words = [0x54584C34, 42, hz, 4900, 2000, 30, 125, 19, 0, 0, scale_x100 << 16 | 100, 0x401, 33 << 16 | 30, 31]

    def run(cmd, **k):
        run.asked.append(cmd[cmd.index("--sym") + 1])
        if run.asked[-1] == "pmr171_txlast":
            return subprocess.CompletedProcess(cmd, 0, symbol_out(words), "")
        if isinstance(curve, list):
            return subprocess.CompletedProcess(cmd, 0, symbol_out(curve), "")
        return subprocess.CompletedProcess(cmd, 2, "", curve or "refused: x.elf has no pmr171_meter_curve_live symbol (nm exit 0)")
    run.asked = []
    getattr(st, "_curve", {}).clear()
    return run


@pytest.mark.parametrize("curve,hz,scale", [
    (CURVE, 7165000, 1.0),                      # the record on a curve image is not scaled (meters.c)
    (CURVE, 145000000, 2.0),                    # the curve is off at V/UHF
    ([0, 0, 0], 7165000, 2.0), (None, 7165000, 2.0)])
def test_txlast_takes_the_meter_scale_out_only_where_it_is_in(monkeypatch, curve, hz, scale):
    """review-364, low 13: 2.0 W is 2.0 W uncorrected on a curve image at a scale of 200, not 1.0 W."""
    run = curve_run(curve, hz=hz)
    monkeypatch.setattr(st.subprocess, "run", run)
    assert st.txlast("x.elf")["scale"] == scale and st.txlast("x.elf")["scale"] == scale
    assert run.asked.count("pmr171_meter_curve_live") == 1          # read once, before the first key-up


def test_txlast_curve_not_read_is_no_record(monkeypatch):
    monkeypatch.setattr(st.subprocess, "run", curve_run("error: openocd failed"))
    assert st.txlast("x.elf") is None


@pytest.mark.parametrize("magic", [0x54584C31, 0x54584C35, 0])   # pa-record-2: TXL4 reads now; TXL5 is not known
def test_txlast_other_records_not_read(monkeypatch, magic):
    monkeypatch.setattr(st.subprocess, "run",
                        lambda cmd, **k: subprocess.CompletedProcess(cmd, 0, symbol_out(txl_words(magic)[:14]), ""))
    assert st.txlast("fw.elf") is None


def test_ask_reads_one_line_none_when_closed(monkeypatch):
    monkeypatch.setattr(sys, "stdin", io.StringIO("1.4\n"))
    assert st.ask("?") == "1.4" and st.ask("?") is None


@pytest.mark.parametrize("steps,key_s,gap_s", [([20, 19], 5, 35), ([19, 19], 5, 35), ([19, 26], 5, 35),
                                               ([0, 19], 5, 35), ([19], 5, 0), ([19], 5, -1), ([19], 0, 35),
                                               ([19], 51, 35)])
def test_table_refuses_bad_setup(monkeypatch, tmp_path, steps, key_s, gap_s):
    code, keyed, _, _ = table(monkeypatch, tmp_path, steps, key_s=key_s, gap_s=gap_s)
    assert isinstance(code, str) and "nothing keyed" in code and keyed == []


def test_table_step_exit_code_checked(monkeypatch, tmp_path):
    code, keyed, log, _ = table(monkeypatch, tmp_path, [19], step_code=1)
    assert code == 2 and keyed == [] and "state wrong before step 19 (link.py step exit 1)" in log


def test_table_link_dies_with_the_table(monkeypatch, tmp_path):
    (tmp_path / "link.py").write_text("import ctypes\nv = ctypes.c_int(0)\nctypes.CDLL(None).prctl(2, ctypes.byref(v))\n"
                                      "print('pdeathsig', v.value)\n")
    monkeypatch.setattr(st, "S", str(tmp_path))
    code, out = st.link("ptt", 1)
    assert code == 0 and "pdeathsig %d" % signal.SIGTERM in out, out


@pytest.mark.parametrize("scale_x100,scale", [(200, 2.0), (100, 1.0), (20, 1.0)])
def test_txlast_reads_the_record(monkeypatch, scale_x100, scale):
    words = [0x54584C32, 42, 7165000, 4900, 2000, 30, 125, 19, 0, 0, scale_x100 << 16 | 100, 0x401, 33 << 16 | 30, 31]
    out = "".join("+%03x: %s\n" % (4 * i, " ".join("%08x" % w for w in words[i:i + 4])) for i in range(0, 14, 4))
    monkeypatch.setattr(st.subprocess, "run", lambda cmd, **k: subprocess.CompletedProcess(cmd, 0, out, "")
                        if "pmr171_txlast" in cmd else curve_run(None)(cmd))
    r = st.txlast("x.elf")
    assert (r["keyups"], r["fwd"], r["rev"], r["swr"], r["flags"], r["t_key"], r["t_peak"], r["scale"]) == \
        (42, 2.0, 0.03, 1.25, 0x401, 30, 33, scale)


def test_off_in_closing_drain_not_clean(radio):
    rd = radio(keyed_first)
    rd.off_reason = 6           # the owner's PTT right at the end of the hold
    code, out, _ = run_link(rd.port, "ptt", 1.0, 19)
    assert code == 3, out
    assert "radio reports PTT off: reason 6 (the operator unkeyed) txcheck 0 in the closing drain" in out


def test_trip_reasons_are_the_firmwares():
    """TRIP_REASONS holds every txpr_reason_t, in its order: a record's reason is never "unknown" for one we have."""
    head = open(os.path.join(HERE, "..", "..", "firmware", "txprotect", "txprotect.h")).read()
    body = head[head.index("TXPR_OK = 0"):head.index("TXPR_REASON_COUNT\n")]
    names = [ln.split(",")[0].split("=")[0].strip()[5:] for ln in body.splitlines() if ln.strip().startswith("TXPR_")]
    assert ("none",) + tuple(names[1:]) == st.TRIP_REASONS


# --- own-tx-6: the SWR rule (tools/swr_rule.py) in link.py's hold and the step table
def swr_radio(radio, fwd_dw, swr_x100):
    rd = radio(lambda n, dt, r: r.reply(r.ptt_state(1)) if n == 1 else None)
    rd.fwd_dw, rd.swr_x100 = fwd_dw, swr_x100
    return rd


@pytest.mark.parametrize("fwd_dw,swr,ends", [
    (25, 149, None), (25, 150, "SWR 1.50 at 2.5 W, over this script's limit of 1.5"), (25, 151, "SWR 1.51 at 2.5 W, over this script's limit of 1.5"),
    (25, 199, "SWR 1.99 at 2.5 W, over this script's limit of 1.5"), (15, 199, None), (15, 200, "SWR 2.00 at 1.5 W, over this script's limit of 2")])
def test_link_hold_ends_at_the_rules_limit(radio, fwd_dw, swr, ends):
    rd = swr_radio(radio, fwd_dw, swr)
    code, out, took = run_link(rd.port, "ptt", 1.5, 19)
    if ends:
        assert code == 8 and "hold ended at" in out and ends in out and "SWR while keyed" not in out, out
    else:
        assert code == 0 and ("SWR while keyed 1.49 at 2.5 W" in out) == (swr == 149), out


@pytest.mark.parametrize("fwd_dw,swr", [(5, 100), (25, 0)])
def test_link_hold_past_3_s_needs_a_reading(radio, fwd_dw, swr):
    """1.00 at 0.5 W is what the radio shows for any load, and 0 is none at all."""
    rd = swr_radio(radio, fwd_dw, swr)
    code, out, took = run_link(rd.port, "ptt", 5.0, 19)
    assert code == 8 and "no SWR read at 2 W or more in the first 3 s" in out, out
    assert float(re.search(r"hold ended at ([\d.]+) s", out)[1]) < 2.98, out        # ended early enough to be off the air by 3 s


def test_link_hold_goes_on_with_a_reading(radio):
    rd = swr_radio(radio, 25, 120)
    code, out, took = run_link(rd.port, "ptt", 3.6, 19)
    assert code == 0 and "PTT off after 3." in out and "SWR while keyed 1.20 at 2.5 W" in out, out


@pytest.mark.parametrize("said,owner_s,held", [
    ("SWR while keyed 1.49 at 2.5 W", 0, [2.7, 5]), ("SWR while keyed 1.50 at 2.5 W", 0, [2.7, 2.7]),
    ("SWR while keyed 1.00 at 0.5 W", 0, [2.7, 2.7]), ("", 0, [2.7, 2.7]), ("SWR while keyed 1.20 at 2.5 W", 130, [2.7, 2.7])])
def test_table_full_time_only_on_a_reading_that_stands(monkeypatch, tmp_path, said, owner_s, held):
    code, keyed, log, clock = table(monkeypatch, tmp_path, [19, 20], gap_s=35 + owner_s, ptt=lambda n: (0, CLEAN + said + "\n"))
    assert code == 0 and keyed == [19, 20] and clock.held == held, log
    assert clock.read == [(), (("1.49,2.5,7165000,1002",) if held[1] == 5 else ())]      # what stands goes to link.py, no other


# --- own-tx-6c: no full power into an SWR not yet read
def test_the_test_steps():
    import steplimit
    assert [steplimit.test_step(hz) for hz in (1850000, 3700000, 7165000, 14200000, 18100000)] == [8, 9, 15, 14, 12]
    assert steplimit.test_step(145000000) == steplimit.test_step(28500000) == 8       # not measured: the lowest of the five


@pytest.mark.parametrize("read,why", [
    (None, "no SWR reading of a test key-up"), (dict(age=130), "s ago, not in the last 120 s"), (dict(age=-60), "s ago, not in"),
    (dict(hz=7164000), "read at 7164000 Hz, not 7165000"), (dict(swr=1.5), "SWR 1.50, not under 1.5"),
    (dict(swr=float("nan")), "SWR nan"), (dict(watts=1.9), "at 1.9 W, under 2 W")])
def test_link_high_step_not_keyed_without_a_reading(radio, read, why):
    rd = swr_radio(radio, 100, 120)
    code, out, took = run_link(rd.port, "ptt", 1.0, 19, read=read and reading(**read))
    assert code == 7 and "not keyed: " in out and why in out and "first a key-up at step 15 or lower" in out, out
    assert rd.ptt_ons() == 0


@pytest.mark.parametrize("read", ["1.2", "1.2,5,7165000", "a,b,c,d", ""])
def test_link_a_reading_that_is_none_is_a_usage_error(radio, read):
    rd = swr_radio(radio, 25, 120)
    code, out, took = run_link(rd.port, "ptt", 1.0, 15, read=read)
    assert code == 1 and "nothing keyed" in out and rd.ptt_ons() == 0, out


@pytest.mark.parametrize("fwd_dw,ends", [(79, False), (80, True), (110, True)])
def test_link_8_w_ends_a_hold_with_no_reading_before_it(radio, fwd_dw, ends):
    """Step 15 may show 12 W by steplimit, so only this stop ends it; the radio shows a good SWR all along."""
    rd = swr_radio(radio, fwd_dw, 120)
    rd.kept = 15
    code, out, took = run_link(rd.port, "ptt", 1.5, 15, read=None)
    assert code == (8 if ends else 0) and ("8 W or more, with no SWR read before this key-up" in out) == ends, out
    if ends:
        assert float(re.search(r"hold ended at ([\d.]+) s", out)[1]) < 0.5, out


def test_link_a_holds_own_reading_lets_the_next_go_high(radio):
    rd = swr_radio(radio, 50, 120)
    rd.kept = 15
    code, out, took = run_link(rd.port, "ptt", 1.5, 15, read=None)
    got = re.search(r"^its READING, for 120 s: (\S+)$", out, re.M)
    assert code == 0 and got, out
    rd = swr_radio(radio, 110, 120)
    code, out, took = run_link(rd.port, "ptt", 1.5, 19, read=got[1])
    assert code == 0 and "SWR while keyed 1.20 at 11.0 W" in out, out

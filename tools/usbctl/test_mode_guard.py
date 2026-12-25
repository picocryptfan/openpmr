"""mode_send.py and mode_guard.py as real processes on the real clock, over a pty to a radio made of Python that outlives
them: killed, stopped and hung in each phase. No port of a radio is opened. This file is also the two programs (main)."""

import json
import os
import signal
import subprocess
import sys
import termios
import time
import tty

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mode_guard as G  # noqa: E402
import mode_send as M  # noqa: E402
import test_mode_send as TM  # noqa: E402

U, T = M.uc, M.T
LOCK = U.ITEM + U.TX_ITEMS["tx_lock"]
SEVEN = [signal.SIGINT, signal.SIGTERM, signal.SIGHUP, signal.SIGQUIT, signal.SIGUSR1, signal.SIGALRM, signal.SIGTSTP]


# --- the radio, a program of its own --------------------------------------------------------------------------
class Real(TM.Radio):
    t = property(lambda s: time.monotonic(), lambda s, v: None)


def radio(d, stuck):
    """Sends that never end by themselves. A closed port ends them only when HUPCL is on, as DTR falls only then."""
    U.KEY_DIR = os.path.join(d, "keys")                 # the made-up radio has the firmware's defaults, not a real record's
    master, slave = os.openpty()
    tty.setraw(slave)
    r = Real()
    r.no_end, r.stuck = True, int(stuck)
    name, last, was_open = os.ttyname(slave), None, False
    os.set_blocking(master, False)
    os.close(slave)
    with open(os.path.join(d, "port.new"), "w") as f:
        f.write(name)
    os.replace(os.path.join(d, "port.new"), os.path.join(d, "port"))
    end = time.monotonic() + 100
    ended = 0
    while time.monotonic() < end:
        try:
            got = os.read(master, 4096)
            was_open = True
        except BlockingIOError:
            got, was_open = b"", True
        except OSError:                                  # no program has the port open
            got = b""
            if was_open and termios.tcgetattr(master)[2] & termios.HUPCL and (r.on or r.plan):
                r.on = r.plan = None
                ended += 1
            was_open, r.out = False, b""
        if got:
            r.write(got)
        r.tick()
        if was_open and r.out:
            out, r.out = r.out, b""
            try:
                os.write(master, out)
            except OSError:
                pass
        now = {"on": r.on is not None or r.plan is not None, "lock": r.items[LOCK], "keyups": r.keyups - 5, "dtr": ended}
        if now != last:
            last = now
            with open(os.path.join(d, "state.new"), "w") as f:
                json.dump(now, f)
            os.replace(os.path.join(d, "state.new"), os.path.join(d, "state"))
        time.sleep(0.003)


# --- the script, with one thing going wrong at one place ------------------------------------------------------
def send(d, how, where):
    U.KEY_DIR = os.path.join(d, "keys")
    os.makedirs(U.KEY_DIR, exist_ok=True)
    now = time.clock_gettime(time.CLOCK_BOOTTIME)
    with open(os.path.join(U.KEY_DIR, U.KEY_RECORD), "w") as f:
        f.write(f"{time.time() - 1000:.3f} {now - 1000:.3f} off\n")
    M.guard_run = lambda unit: ["setsid", "-f"]          # a test's own: no systemd unit
    U.RadioPort.excl = lambda _s: None                   # a pty keeps TIOCEXCL past its last close (the radio holds its other end); a serial port does not
    if how == "stuck":
        M.UNKEY_S = 1.5
    if how.startswith("stalled"):                        # the guard with a disk that takes 6 s a sync
        M.guard_run = lambda unit: ["setsid", "-f", sys.executable, os.path.abspath(__file__), "stalled"]
        how, M.GUARD_START_S = how.split()[1], 40.0      # this one loads pytest too: over 8 s on a busy computer
    if how == "slowguard":
        M.GUARD_START_S, M.guard_run = 1.0, lambda unit: ["true"]

    def hit(at):
        if at != where:
            return
        open(os.path.join(d, "hit"), "w").close()
        if how == "kill":
            os.kill(os.getpid(), signal.SIGKILL)
        if how == "stop":
            os.kill(os.getpid(), signal.SIGSTOP)
        if how == "hang":
            for s in M.CATCH:
                signal.signal(s, signal.SIG_IGN)
            while True:
                time.sleep(1)
        if how == "signals":
            signal.pthread_sigmask(signal.SIG_BLOCK, SEVEN)
            for s in SEVEN:
                os.kill(os.getpid(), s)
            signal.pthread_sigmask(signal.SIG_UNBLOCK, SEVEN)

    def wrap(cls, name, at, after=False, only=lambda s, *a: True):
        real = getattr(cls, name)

        def f(self, *a, **k):
            if not after and only(self, *a):
                hit(at)
            got = real(self, *a, **k)
            if after and only(self, *a):
                hit(at)
            return got
        setattr(cls, name, f)
    S = M.Sender
    wrap(S, "setup", "setup", after=True)
    wrap(S, "may_key", "armed", after=True)
    wrap(S, "set_item", "lock off", after=True, only=lambda s, n, v: n == "tx_lock" and v == 0)
    wrap(S, "ptt", "keyed", only=lambda s: s.on_t is not None and s.clock() - s.on_t > 0.4)
    wrap(S, "unkey", "unkey")
    wrap(S, "unkey", "unkeyed", after=True)
    wrap(S, "lock_on", "locked", after=True)
    wrap(S, "put_back", "put back")
    wrap(S, "stop_write", "record", only=lambda s, t: "next run waits" in t)
    if where in ("unkey", "unkeyed", "locked", "put back", "record") or how == "stuck":   # a stop that touches nothing
        M.MODES["olivia"].longest, M.MODES["olivia"].margin = 0.5, 0.1
        M.olivia_secs = lambda *_a: 0.1
    with open(os.path.join(d, "station"), "w") as f:
        f.write("CALL=Q0TEST\nGRID=AA00\n")
    with open(os.path.join(d, "port")) as f:
        port = f.read()
    sys.exit(M.main(["olivia", "--hz", "14080000", "--step", "15", "--port", port, "--run", os.path.join(d, "run"), "--key", "--bench",
                     "--station", os.path.join(d, "station")]))


# --- the runs -------------------------------------------------------------------------------------------------
class Run:
    def __init__(self, d, how, where, stuck=0):
        self.d, self.how, self.where = str(d), how, where
        os.makedirs(self.d, exist_ok=True)
        self.env = dict(os.environ, OPENPMR_RADIO_LOCK=os.path.join(self.d, "radio.lock"), OPENPMR_TEST="1")
        self.radio = self.start("radio", str(stuck))
        self.until(lambda: os.path.exists(self.path("port")), 20)
        self.script = self.start("send", how, where)

    def path(self, *a): return os.path.join(self.d, *a)

    def start(self, *a):
        with open(self.path(a[0] + ".log"), "w") as f:
            return subprocess.Popen([sys.executable, os.path.abspath(__file__), a[0], self.d, *a[1:]], stdin=subprocess.DEVNULL, stdout=f,
                                    stderr=subprocess.STDOUT, env=self.env, start_new_session=True)

    @staticmethod
    def until(f, s):
        end = time.monotonic() + s
        while not f():
            if time.monotonic() > end:
                return False
            time.sleep(0.02)
        return True

    def state(self):
        with open(self.path("state")) as f:
            return json.load(f)

    def stop(self):
        try:
            with open(self.path("keys", M.STOP_FILE)) as f:
                return f.read()
        except OSError:
            return ""

    def end(self):
        for p in (self.script, self.radio):
            p.kill()
            p.wait()


PHASES = ["setup", "armed", "lock off", "keyed", "unkey", "unkeyed", "locked", "put back", "record"]
SENDING = {"lock off", "keyed", "unkey", "unkeyed"}      # TX lock may be off: the guard has to act


@pytest.mark.parametrize("how", ["kill", "stop", "hang"])
def test_the_radio_is_unkeyed_and_locked_whatever_happens_to_the_script(tmp_path, how):
    bad = []
    for some in (PHASES[:5], PHASES[5:]):
        runs = [Run(tmp_path / p.replace(" ", "-"), how, p) for p in some]
        try:
            for r in runs:
                if not r.until(lambda: os.path.exists(r.path("hit")), 25):
                    bad.append((r.where, "never got there", open(r.path("send.log")).read()[-300:]))
                    continue
                t = time.monotonic()
                acts = r.where in SENDING
                ok = r.until(lambda: not r.state()["on"] and r.state()["lock"] == 1 and (not acts or "TX lock on" in r.stop()), 9)
                if not ok or bool(r.stop()) is (r.where in ("setup", "armed")) or r.state()["keyups"] > 1:
                    bad.append((r.where, ok, f"{time.monotonic() - t:.1f} s", r.state(), r.stop()))
                if acts and r.script.poll() is None:
                    bad.append((r.where, "the script still runs"))
        finally:
            for r in runs:
                r.end()
    assert not bad, bad


def test_seven_signals_at_once_in_the_send_and_in_the_unkey(tmp_path):
    runs = [Run(tmp_path / p, "signals", p) for p in ("keyed", "unkey", "locked")]
    try:
        for r in runs:
            assert r.script.wait(40) == 2, open(r.path("send.log")).read()[-500:]
            assert not r.state()["on"] and r.state()["lock"] == 1 and r.state()["dtr"] == 0 and "STOPPED" in r.stop()
            fig = next(f for f in os.listdir(r.path("run")) if f.endswith(".json") and not f.endswith(".found.json"))
            with open(r.path("run", fig)) as f:
                assert json.load(f)["unkeyed"]
    finally:
        for r in runs:
            r.end()


def test_the_guard_goes_on_where_the_script_gave_up_and_no_guard_no_send(tmp_path):
    a, b = Run(tmp_path / "a", "stuck", "", stuck=10 ** 9), Run(tmp_path / "b", "slowguard", "")
    try:
        assert a.script.wait(40) == 2 and "UNKEY NOT CONFIRMED" in open(a.path("send.log")).read()
        assert a.until(lambda: "mode_guard" in a.stop() and "TX lock on" in a.stop(), 25), a.stop()     # its close ended the send
        assert b.script.wait(40) == 3 and b.state()["keyups"] == 0 and "watchdog" in open(b.path("send.log")).read() and not b.stop()
    finally:
        a.end()
        b.end()


@pytest.mark.parametrize("how", ["kill", "stop"])
def test_a_stalled_disk_and_a_held_lock_do_not_hold_the_unkey_up(tmp_path, monkeypatch, how):
    """N1. The program that started the script holds the radio's lock all along, as "radiolock.py run --" does."""
    monkeypatch.setenv("OPENPMR_RADIO_LOCK", str(tmp_path / "radio.lock"))
    with M.rx.RL.hold("the test"):
        r = Run(tmp_path, "stalled " + how, "keyed")
        try:
            assert r.until(lambda: os.path.exists(r.path("hit")), 60), open(r.path("send.log")).read()[-300:]
            t = time.monotonic()
            assert r.until(lambda: not r.state()["on"] and r.state()["lock"] == 1, 3.0), r.state()
            assert time.monotonic() - t < 3.0 and "mode_send, pid" in r.stop()               # no file yet, the key-up's own is there
            assert r.until(lambda: "TX lock on" in r.stop(), 25) and "s after it acted" in r.stop()
        finally:
            r.end()


def test_the_next_tries_do_not_wait_for_the_disk_or_the_lock(tmp_path, monkeypatch):
    monkeypatch.setenv("OPENPMR_RADIO_LOCK", str(tmp_path / "lock"))
    n, t, whole = [], time.monotonic(), M.write_whole

    def attempt(path, log, done):
        n.append(time.monotonic() - t)
        if len(n) < 3:
            raise OSError("no such port")
        done.update(off=True, lock=True)
    monkeypatch.setattr(G, "attempt", attempt)
    monkeypatch.setattr(M, "write_whole", lambda *a: (time.sleep(1.5 if "Not confirmed yet" in a[1] else 0), whole(*a)))
    p = subprocess.Popen(["sleep", "60"])
    other = subprocess.Popen([sys.executable, "-c", "import fcntl,sys,time; f = open(sys.argv[1], 'w'); fcntl.flock(f, 2); "
                              "print(1, flush=True); time.sleep(60)", str(tmp_path / "lock")], stdout=subprocess.PIPE)
    try:
        other.stdout.readline()
        t = time.monotonic()
        off, lock, line = G.act("x", os.pidfd_open(p.pid), "P", str(tmp_path / "stop"), str(tmp_path / "note"), waits=(0.01,) * 6)
    finally:
        for q in (p, other):
            q.kill()
            q.wait()
    time.sleep(max(0.0, t + 2.5 - time.monotonic()))
    assert off and lock and n[2] < 1.0 and (tmp_path / "stop").read_text() == line + "\n"          # the first note never last


# --- the guard's parts ----------------------------------------------------------------------------------------
@pytest.mark.parametrize("phase,age,since,gone,want", [
    ("rest", 0, 0, False, None), ("rest", 50, 0, False, None), ("rest", 0, 0, True, ""), ("rest", 0, 301, False, "phase"), ("done", 9, 0, False, ""),
    ("send", 0.9, 5, False, None), ("send", 1.6, 5, False, "no sign"), ("send", 0, 5, True, "ended"), ("send", 0, 41, False, "phase"),
    ("out", 0, 41, False, None), ("out", 1.6, 0, False, "no sign"), ("out", 0, 121, False, "phase"), ("over", 0, 0, False, "could not"),
    ("over", 0, 0, True, "could not")])
def test_when_the_guard_acts(phase, age, since, gone, want):
    got = G.why_act((phase, 1000.0 - age), [phase, 1000.0 - since], gone, 1000.0, 40.0)
    assert got == want or want and want in got


def test_the_guard_tries_again_until_the_radio_is_back(tmp_path, monkeypatch):
    n = []

    def attempt(path, log, done):
        n.append(path)
        if len(n) < 4:
            raise OSError("no such port")
        done.update(off=True, lock=True)
    monkeypatch.setattr(G, "attempt", attempt)
    monkeypatch.setenv("OPENPMR_RADIO_LOCK", str(tmp_path / "lock"))
    p = subprocess.Popen(["sleep", "60"])
    fd = os.pidfd_open(p.pid)
    off, lock, line = G.act("no sign of life", fd, "P", str(tmp_path / "stop"), str(tmp_path / "note"), waits=(0.01,) * 6)
    assert off and lock and "try 4" in line and p.wait(5) == -signal.SIGKILL and line in (tmp_path / "stop").read_text()
    n[:] = [0] * -10
    monkeypatch.setattr(G, "attempt", lambda *_a: 1 / 0)
    off, lock, line = G.act("x", fd, "P", str(tmp_path / "stop"), "/nowhere/at/all", waits=(0.01,) * 3)
    assert not off and "UNKEY NOT CONFIRMED" in line and "TX LOCK NOT CONFIRMED" in (tmp_path / "stop").read_text()


def test_hupcl_goes_on_and_back_and_no_other_program_gets_the_port(monkeypatch):
    m, s = os.openpty()
    path = os.ttyname(s)
    t = termios.tcgetattr(s)
    t[2] &= ~termios.HUPCL                               # as a Hamlib program leaves it
    termios.tcsetattr(s, termios.TCSANOW, t)
    port = U.RadioPort(path)
    assert M.hold_dtr(port) == 0 and termios.tcgetattr(port.fd)[2] & termios.HUPCL
    if os.geteuid():
        with pytest.raises(OSError):
            os.open(path, os.O_RDWR | os.O_NOCTTY)
    keep = subprocess.Popen(["sleep", "30"], stdin=s)
    try:
        assert M.others_on(port) == [keep.pid]
    finally:
        keep.kill()
        keep.wait()
    assert M.others_on(port) == []
    k = M.Sender.__new__(M.Sender)
    for clean, want in ((False, termios.HUPCL), (True, 0)):
        k.k, k.port, k.hup_was, k.log_bad = None, port, 0, ""
        monkeypatch.setattr(port, "close", lambda: None)
        k.close(clean=clean)
        assert termios.tcgetattr(s)[2] & termios.HUPCL == want
    os.close(m)


def stalled(*argv):
    """mode_guard.py on a computer whose disk takes 6 s a sync. argv: as the script starts it."""
    os.fsync = lambda _fd: time.sleep(6)
    sys.exit(G.main(list(argv[3:])))


if __name__ == "__main__":
    {"radio": radio, "send": send, "stalled": stalled}[sys.argv[1]](*sys.argv[2:])

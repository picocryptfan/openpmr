"""tools/radiolock.py, and run.py under it, against stand-ins only: no probe, no radio."""
import importlib.util
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import pytest

from test_run import Rig

HERE = Path(__file__).resolve().parent
LOCK = HERE.parent / "radiolock.py"
_spec = importlib.util.spec_from_file_location("radiolock_under_test", LOCK)
RL = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(RL)

SLEEPER = [sys.executable, "-I", "-c", "import time; time.sleep(60)"]


def status():
    p = subprocess.run([sys.executable, "-I", str(LOCK), "status"], capture_output=True, text=True,
                       stdin=subprocess.DEVNULL, timeout=30)
    return p.stdout.strip()


def until(cond, what, cap=20.0):
    end = time.monotonic() + cap
    while time.monotonic() < end:
        if cond():
            return
        time.sleep(0.05)
    raise AssertionError("gave up after %g s waiting for %s" % (cap, what))


def children(pid):
    try:
        return [int(c) for c in Path("/proc/%d/task/%d/children" % (pid, pid)).read_text().split()]
    except OSError:
        return []


def stop(p):
    """Stop a holder started in its own session, every process of it, and reap it."""
    try:
        os.killpg(p.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    p.wait(timeout=30)


@pytest.fixture
def holder():
    """A holder: radiolock.py run with a sleeper as its child, in a session of its own."""
    started = []

    def start(cmd=SLEEPER):
        p = subprocess.Popen([sys.executable, "-I", str(LOCK), "run", "--"] + cmd, stdin=subprocess.DEVNULL,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        started.append(p)
        until(lambda: status().startswith("held: pid %d " % p.pid), "the holder's line")
        return p
    yield start
    for p in started:
        stop(p)


def test_free_then_held_then_free():
    assert status() == "free"
    with RL.hold("first") as how:
        assert how == "held"
        assert status().startswith("held: pid %d since " % os.getpid())
        assert status().endswith(": first")
        assert os.environ[RL.ENV_HOLDER] == str(os.getpid())
    assert status() == "free"
    assert RL.ENV_HOLDER not in os.environ


def test_second_run_waits_then_refuses_naming_the_holder(tmp_path, holder, monkeypatch):
    h = holder()
    monkeypatch.setenv(RL.ENV_WAIT, "1")
    rig = Rig(tmp_path)
    t0 = time.monotonic()
    p = rig.run("heartbeat")
    assert time.monotonic() - t0 >= 1.0              # it waited its cap
    assert p.returncode == 2, p.stdout
    line = p.stdout.splitlines()[0]
    assert line.startswith("refused: the radio is busy: pid %d since " % h.pid), line
    assert "time.sleep(60)" in line and "waited 1 s" in line
    assert rig.calls() == []                          # no openocd started: nothing touched the probe
    with pytest.raises(RL.Busy, match="pid %d " % h.pid):
        with RL.hold("in-process", wait=0.3):
            pass


def test_waiter_goes_ahead_when_the_holder_ends(tmp_path, holder, monkeypatch):
    h = holder([sys.executable, "-I", "-c", "import time; time.sleep(1.5)"])
    monkeypatch.setenv(RL.ENV_WAIT, "30")
    p = Rig(tmp_path).run("heartbeat")
    assert "radio is busy" not in p.stdout, p.stdout
    assert h.wait(timeout=30) == 0


def test_kill_9_of_the_holder_and_its_child_frees_the_lock(holder):
    h = holder()
    kids = children(h.pid)
    assert len(kids) == 1
    os.kill(h.pid, signal.SIGKILL)                    # the parent alone: its child still holds it
    h.wait(timeout=30)
    assert status().startswith("held: pid %d " % h.pid)
    os.kill(kids[0], signal.SIGKILL)
    until(lambda: status() == "free", "the lock to be free after the child's kill -9")
    with RL.hold("after", wait=0) as how:
        assert how == "held"


def test_nested_calls_go_ahead_under_the_lock(tmp_path):
    with RL.hold("outer") as outer:
        assert outer == "held"
        with RL.hold("inner", wait=0) as inner:      # the same process
            assert inner == "nested"
        assert status().endswith(": outer")           # the inner call left the holder's line alone
        rig = Rig(tmp_path)
        p = rig.run("heartbeat")                      # a child, as rx-trial.py runs run.py
        assert "radio is busy" not in p.stdout, p.stdout
        assert rig.calls(), "the nested run started no openocd"
    assert status() == "free"


def test_radiolock_run_wraps_run_py(tmp_path):
    rig = Rig(tmp_path)
    p = subprocess.run([sys.executable, "-I", str(LOCK), "run", "--"] + rig.argv("heartbeat"),
                       env=rig.environ(), capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=120)
    assert "radio is busy" not in p.stdout + p.stderr, p.stdout + p.stderr
    assert rig.calls(), "run.py under radiolock.py run started no openocd"
    assert status() == "free"


def test_openocd_holds_the_lock_after_run_py_is_killed(tmp_path):
    rig = Rig(tmp_path)
    rig.env.update(STANDIN_HANG="init")               # the stand-in openocd hangs at its first command
    p = subprocess.Popen(rig.argv("heartbeat"), env=rig.environ(), stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    try:
        until(lambda: status().startswith("held: pid %d " % p.pid) and children(p.pid), "run.py and its openocd")
        ocd = children(p.pid)[0]
        os.kill(p.pid, signal.SIGKILL)
        p.wait(timeout=30)
        assert status().startswith("held: pid %d " % p.pid)    # the orphaned openocd keeps the radio busy
        os.kill(ocd, signal.SIGKILL)
        until(lambda: status() == "free", "the lock to be free after openocd's kill -9")
    finally:
        stop(p)


def test_dry_run_takes_no_lock(tmp_path, holder, monkeypatch):
    holder()
    monkeypatch.setenv(RL.ENV_WAIT, "0")
    p = Rig(tmp_path).run("heartbeat", "--dry-run")
    assert p.returncode == 0 and "radio is busy" not in p.stdout, p.stdout

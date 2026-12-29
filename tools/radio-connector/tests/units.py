"""The guard of the Hamlib connector gets a systemd unit of its own, leaves none behind, and runs also where there is no systemd.
No radio and no rigctl here: the guards are never told that something sends.
Usage: python3 units.py [FOLDER of the connector] [how many, 100 without it]"""
import importlib.util
import os
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import time
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE + "/..")
import check  # noqa: E402

FOLDER, MANY = sys.argv[1] if sys.argv[1:] else HERE + "/../hamlib", int(sys.argv[2]) if sys.argv[2:] else 100
spec = importlib.util.spec_from_file_location("connector", f"{FOLDER}/connector.py")
connector = importlib.util.module_from_spec(spec)
spec.loader.exec_module(connector)
PATH = os.environ["PATH"]
wrong = 0


def say(ok, what):
    global wrong
    wrong += not ok
    print("  ok    " if ok else "  WRONG ", what, flush=True)


def guard(more=""):
    """One guard, started as the connector does it, and the seconds that took."""
    line = types.SimpleNamespace(settings={"address": "127.0.0.1:1", "more": more}, address="127.0.0.1:1", memory=False, into=None, out=None)
    t = time.monotonic()
    p = connector.Sender(None, line).guard
    return p, time.monotonic() - t


def struck(p):
    """A logout in its first moment."""
    for s in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        p.send_signal(s)
    time.sleep(0.01)
    return p.poll() is None


def over(p):
    """The connector is gone: None when the guard ended by itself with 0, or what it did."""
    p.stdin.close()
    try:
        code = p.wait(10)
        return f"one ended with {code}" if code else None
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()
        return "one still ran after 10 s"


def there(name):
    return subprocess.run(["systemctl", "--user", "show", "-p", "LoadState", "--value", name], capture_output=True, text=True).stdout.strip() != "not-found"


def words(kind, script):
    """The words that start_guard gives systemd-run, and whether the guard got a unit. `script` stands before the real one."""
    with tempfile.TemporaryDirectory(prefix="units-") as d:
        with open(f"{d}/systemd-run", "w") as f:
            f.write(f'#!/bin/sh\necho "$*" >> {d}/words\n{script}\nexec {shutil.which("systemd-run")} "$@"\n')
        os.chmod(f"{d}/systemd-run", 0o700)
        os.environ["PATH"] = f"{d}:{PATH}"
        try:
            p, _ = guard(DOLLARS)
        finally:
            os.environ["PATH"] = PATH
        with open(f"/proc/{p.pid}/cmdline", encoding="utf-8") as f:
            has = f.read().split("\0")                 # nothing at all in a guard that has ended
        got = connector.json.loads(has[-2])[0]["more"] if "--guard" in has else None
        name, bad = check.unit(p.pid), over(p)
        with open(f"{d}/words", encoding="utf-8") as f:
            asked = ["--expand-environment=no" in ln.split(" -- ")[0].split() for ln in f]
    return bool(name), got == DOLLARS and not bad, asked


# systemd-run without --expand-environment=no makes the second and the third into something else, and the last where it stands alone
DOLLARS = "a$HOME ${HOME} $$ $HOME"


def many():
    unit, same, asked = words("the one here", "")
    say(unit and same and asked[0], "systemd-run is asked first to leave a $ alone; " + ("the guard has a unit" if unit else "NO unit") + f", and a setting with {DOLLARS} comes " + ("as it is" if same else "CHANGED"))
    # as one older than systemd 254 does it
    unit, same, asked = words("older", 'case " $* " in *" --expand-environment"*) echo "unrecognized option" >&2; exit 1;; esac')
    say(unit and same and asked == [True, False], "one that doesn't know that word: " + ("the guard has a unit" if unit else "the guard has NO unit") + " all the same, and the setting comes " + ("as it is" if same else "CHANGED"))
    p = subprocess.run(check.apart(["printf", "%s|", *DOLLARS.split()]), capture_output=True, text=True)
    say(p.stdout == DOLLARS.replace(" ", "|") + "|", f"check.py starts a connector with those words as they are: {p.stdout or p.stderr}")
    names, took, bad, lived = [], [], None, 0
    for _ in range(MANY):
        p, t = guard()
        took.append(t)
        names.append(check.unit(p.pid))
        lived += struck(p)
        bad = over(p)
        if bad:
            break
    say(all(names) and len(set(names)) == MANY, f"{sum(map(bool, names))} of {len(names)} guards had a unit of their own, there after {statistics.median(took) * 1000:.0f} ms (the slowest {max(took) * 1000:.0f} ms)")
    say(lived == MANY and not bad, f"{lived} of {len(names)} outlived the three signals of a logout, and " + (bad or "all ended by themselves with 0"))
    end = time.monotonic() + 5
    while (left := [n for n in names if n and there(n)]) and time.monotonic() < end:
        time.sleep(0.2)
    say(not left, f"{len(left)} units left behind")


def without(what, script, most):
    """Where systemd-run isn't there, fails, or never answers: a guard all the same."""
    with tempfile.TemporaryDirectory(prefix="units-") as d:
        if script:
            with open(f"{d}/systemd-run", "w") as f:
                f.write(f"#!/bin/sh\n{script}\n")
            os.chmod(f"{d}/systemd-run", 0o700)
        os.environ["PATH"] = d
        try:
            p, t = guard()
            alive = struck(p)
            time.sleep(0.3)
            alive, bad = alive and p.poll() is None, over(p)
            say(alive and not bad and t < most, f"systemd-run {what}: a guard " + ("is there" if alive else "is NOT there") + f" after {t:.1f} s, a logout or not" + (f", but {bad}" if bad else ""))
        except OSError as e:
            say(False, f"systemd-run {what}: {e}")
        finally:
            os.environ["PATH"] = PATH


if check.units():
    many()
else:
    print("  --     no systemd gives units here: that part isn't run")
without("isn't there", None, 1)
without("fails", "exit 1", 1)
without("never answers", "exec /bin/sleep 20", 4.5)
print(f"{wrong} wrong")
sys.exit(wrong > 0)

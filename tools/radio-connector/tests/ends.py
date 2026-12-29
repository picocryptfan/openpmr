"""check.py runs one connector at a time and leaves none behind. A real cable belongs to one program, which Hamlib's made-up radio
and a pseudo-terminal don't show, so the copies of the example here hold a lock for as long as they run.
Usage: python3 ends.py [CHECK.PY]"""
import concurrent.futures
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
CHECK = os.path.realpath(sys.argv[1] if sys.argv[1:] else HERE + "/../check.py")
RUN = "\nConnector().run()"
CABLE = '\nimport fcntl\ncable = open("cable", "w")\ntry:\n    fcntl.flock(cable, fcntl.LOCK_EX | fcntl.LOCK_NB)\nexcept OSError:\n    open("two", "w").close()\n    sys.exit("another program has the cable")'
# The first one started can't go back to where the radio was; the next one can
STUCK = '\nstuck = not os.path.exists("before")\nopen("before", "w").close()'
TUNE = '        if self.key:\n            return "The radio is sending, so'
DEAF = "import signal\nimport time\nsignal.signal(signal.SIGHUP, signal.SIG_IGN)\ntime.sleep(200)\n"


def left(folder):
    """How many programs still run in that folder."""
    n = 0
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            n += os.readlink(f"/proc/{pid}/cwd") == folder
        except OSError:
            pass
    return n


def copy(d, edits=(), whole=None):
    folder = shutil.copytree(f"{HERE}/../example", os.path.realpath(d) + "/example")
    s = open(f"{folder}/connector.py").read()
    for old, new in edits:
        assert s.count(old) == 1, old
        s = s.replace(old, new)
    with open(f"{folder}/connector.py", "w") as f:
        f.write(whole or s)
    j = open(f"{folder}/connector.json").read()
    assert j.count('  "settings"') == 1
    with open(f"{folder}/connector.json", "w") as f:
        f.write(j.replace('  "settings"', '  "listen": ["--listen-only"],\n  "settings"'))
    return folder


def check(folder, *words, after=None):
    """check.py's answer and what it printed; with `after`, Ctrl-C so many seconds after the connector's start."""
    p = subprocess.Popen([sys.executable, "-B", CHECK, folder, *words], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, start_new_session=True)
    if after:
        end = time.monotonic() + 30
        while not left(folder) and time.monotonic() < end:
            time.sleep(0.05)
        time.sleep(after)
        assert p.poll() is None and left(folder) == 1, "it wasn't running"
        p.send_signal(signal.SIGINT)
    out = p.communicate(timeout=200)[0]
    return p.returncode, out, [ln.strip() for ln in out.splitlines() if "WRONG" in ln]


def everything(d):
    folder = copy(d, [(RUN, CABLE + RUN)])
    code, out, wrong = check(folder, "--send")
    two = os.path.exists(folder + "/two")
    return code == 0 and not two and not left(folder), f"a cable for one program at a time, everything and sending | exit {code}, " + ("two ran at once, " if two else "") + (wrong[0] if wrong else out.splitlines()[-1])


def back(d):
    folder = copy(d, [(RUN, CABLE + STUCK + RUN), (TUNE, '        if stuck and hz == 7_100_000 and m.get("mode"):\n            return "Not now."\n' + TUNE),
                      ('can=["tune", "centre", "send", ', 'can=["tune", "centre", ')])
    code, out, wrong = check(folder, "--listen-only")
    two = os.path.exists(folder + "/two")
    return code == 0 and "are back: 7100000" in out and not two and not left(folder), f"a fresh one puts the radio back, once the first has let go of the cable | exit {code}, " + ("two ran at once, " if two else "") + (wrong[0] if wrong else out.splitlines()[-1])


def deaf(d):
    folder = copy(d, whole=DEAF)
    code, _, wrong = check(folder)
    n = left(folder)
    return code == 1 and wrong and not n, f"one that never answers and never ends isn't left running | exit {code}, {n} left"


def ctrl_c(d):
    folder = copy(d, [(RUN, "\nimport signal\nsignal.signal(signal.SIGHUP, signal.SIG_IGN)" + RUN), ('m is None or m.get("type") == "bye"', "False")])
    code, _, _ = check(folder, after=2)
    n = left(folder)
    return code and not n, f"after Ctrl-C one that never ends isn't left running | exit {code}, {n} left"


def one(work):
    with tempfile.TemporaryDirectory(prefix="ends-") as d:
        try:
            ok, what = work(d)
        except (AssertionError, subprocess.TimeoutExpired) as e:
            ok, what = False, f"{work.__name__}: {e}"
        for pid in filter(str.isdigit, os.listdir("/proc")):        # whatever a wrong check.py has left in our own folder
            try:
                if os.readlink(f"/proc/{pid}/cwd").startswith(os.path.realpath(d) + "/"):
                    os.kill(int(pid), signal.SIGKILL)
            except OSError:
                pass
    print("  ok    " if ok else "  WRONG ", what, flush=True)
    return bool(ok)


if __name__ == "__main__":
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        done = list(pool.map(one, (everything, back, deaf, ctrl_c)))
    print(f"{done.count(False)} wrong")
    sys.exit(not all(done))

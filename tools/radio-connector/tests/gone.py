"""Nothing of ours stays behind when the connector ends and its rigctl doesn't. Hamlib 4.7.2's rigctl does that when the radio's port
has gone: it goes round and round at full speed, whatever its input and SIGTERM say. A stand-in here does as much (but sleeps).
Usage: python3 gone.py [FOLDER of the connector]"""
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/.."]
import check  # noqa: E402
from with_radio import alone  # noqa: E402

FOLDER = os.path.realpath(sys.argv[1] if sys.argv[1:] else HERE + "/../hamlib")
HANGS = """#!{python} -I
import signal, subprocess, sys, time
signal.signal(signal.SIGTERM, signal.SIG_IGN)
subprocess.run([{real!r}, *sys.argv[1:]])
time.sleep(200)
"""
wrong = 0


def say(ok, what):
    global wrong
    wrong += not ok
    print("  ok    " if ok else "  WRONG ", what, flush=True)


def marked(mark):
    """The programs with that word in their environment."""
    found = []
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            with open(f"/proc/{pid}/environ", "rb") as f:
                if mark in f.read().split(b"\0"):
                    found.append(int(pid))
        except OSError:
            pass
    return found


def none_left(find, seconds):
    end = time.monotonic() + seconds
    while (left := find()) and time.monotonic() < end:
        time.sleep(0.1)
    return left


def one(about, listen, how, folder=FOLDER, what=""):
    c = check.Talk(folder, about, {"model": "1"}, listen=listen)
    there = c.wait(lambda m: m.get("type") == "state" and m["hz"], 20)
    n, t = len(c.left()), time.monotonic()
    if how == "bye":
        c.say(type="bye")
    elif how == "killed":
        c.p.send_signal(signal.SIGKILL)
    else:
        c.strike(how)
    c.out.put(None)
    time.sleep(2 if how == "killed" else 0)
    early = how == "killed" and not c.left()        # the guard may still need it, for 10 s
    left = none_left(c.left, 16)

    def said():
        c.err.seek(0)
        return c.err.read()[-200:].decode(errors="replace").strip()
    say(bool(there) and n > 1 and not early and not left, f"{'only listening' if listen else 'may send'}, {how}{what}: "
        + ("" if there else f"it named no frequency ({c.p.poll()}, {said()}); ") + f"of {n} programs " + (f"{len(left)} left" if left else f"nothing left after {time.monotonic() - t:.1f} s") + (", but rigctl was ended while a guard may need it" if early else ""))
    for pid in left:
        os.kill(pid, signal.SIGKILL)
    c.p.wait()


def main():
    alone()
    with tempfile.TemporaryDirectory(prefix="gone-") as d:
        with open(f"{d}/rigctl", "w") as f:
            f.write(HANGS.format(python=sys.executable, real=shutil.which("rigctl")))
        os.chmod(f"{d}/rigctl", 0o755)
        os.environ["PATH"] = d + os.pathsep + os.environ["PATH"]
        with open(FOLDER + "/connector.json") as f:
            about = json.load(f)
        check.units()                               # tried once, before the threads
        work = [threading.Thread(target=one, args=(about, listen, how)) for listen in (True, False) for how in ("killed", "logout", "oom", "bye")]
        for w in work:
            w.start()
        for w in work:
            w.join()
        # a system that has no pidfd_open, or says no to it (Linux before 5.3, some sandboxes): no keeper, but a radio all the same
        work = []
        for n, (what, instead) in enumerate(((", pidfd_open refused", "def no(*_):\n    raise PermissionError(1, 'no')\nos.pidfd_open = no\n"), (", no pidfd_open", "del os.pidfd_open\n"))):
            copy = shutil.copytree(FOLDER, f"{d}/{n}")
            with open(f"{copy}/connector.py") as f:
                s = f.read()
            assert s.count("\nimport os\n") == 1
            with open(f"{copy}/connector.py", "w") as f:
                f.write(s.replace("\nimport os\n", "\nimport os\n" + instead))
            work += [threading.Thread(target=one, args=(about, listen, "bye", copy, what)) for listen in (True, False)]
        for w in work:
            w.start()
        for w in work:
            w.join()
        # a test of ours that is killed in the middle, as by its time limit
        mark = f"GONE_TEST={os.getpid()}"
        p = subprocess.Popen([sys.executable, "-B", HERE + "/with_radio.py", "kept", FOLDER, "--send", "--hz", "14200000"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, env={**os.environ, "GONE_TEST": str(os.getpid())})
        time.sleep(6)
        n = len(marked(mark.encode()))
        p.kill()
        p.wait()
        left = none_left(lambda: marked(mark.encode()), 20)
        say(n > 3 and not left, f"a test killed in the middle, with {n} programs: {len(left)} left")
        for pid in left:
            os.kill(pid, signal.SIGKILL)
    print(f"{wrong} wrong")
    sys.exit(wrong > 0)


if __name__ == "__main__":
    main()

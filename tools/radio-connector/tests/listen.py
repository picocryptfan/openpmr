"""Only listening: nothing that makes a radio send ever reaches Hamlib. A stand-in for rigctl writes down every word it gets, on its
command line too, and hands it on to the real rigctl with a radio that doesn't exist.
Usage: python3 listen.py [KIND]     KIND as in with_radio.py: kept (without one), or sim"""
import contextlib
import fcntl
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import termios
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/.."]
from check import Talk  # noqa: E402
from with_radio import PORT, alone, rigctld, simulated  # noqa: E402

FOLDER = os.path.realpath(HERE + "/../hamlib")
STAND_IN = """#!{python} -I
import ctypes, os, subprocess, sys, threading
log = open({log!r}, "a", buffering=1)
log.write("ARGS " + " ".join(sys.argv[1:]) + "\\n")
p = subprocess.Popen([{real!r}, *sys.argv[1:]], stdin=subprocess.PIPE, preexec_fn=lambda: ctypes.CDLL(None).prctl(1, 9))      # it ends with this one
def on():
    while data := os.read(0, 65536):
        log.write(data.decode())
        p.stdin.write(data)
        p.stdin.flush()
    p.stdin.close()
threading.Thread(target=on, daemon=True).start()
sys.exit(p.wait())
"""
bad = 0


def say(what, ok, seen=""):
    global bad
    bad += not ok
    print("  ok    " if ok else "  WRONG ", what, "|" if seen else "", seen, flush=True)


def stand_in(d, real=None):
    """A folder for the front of PATH, and the file with every word."""
    log = f"{d}/words"
    os.makedirs(f"{d}/bin", exist_ok=True)
    with open(f"{d}/bin/rigctl", "w") as f:
        f.write(STAND_IN.format(python=sys.executable, log=log, real=real or shutil.which("rigctl")))
    os.chmod(f"{d}/bin/rigctl", 0o755)
    open(log, "a").close()
    return f"{d}/bin", log


def keyed(log):
    """The lines that could make a radio send, or change more than frequency and mode."""
    with open(log) as f:
        lines = f.read().splitlines()
    fine = re.compile(r"ARGS (-m|-r|-s) [^T]*|[fmt]|l \w+|F \d+|M [\w-]+ \d+|T 0|\\(chk_vfo|get_cache|dump_caps|dump_state|set_cache \d+)|")
    return [ln for ln in lines if not fine.fullmatch(ln) or re.search(r"\bT 1|ptt|power", ln)], len(lines)


def names(pids):
    """What those programs are, by their command lines."""
    out = []
    for pid in pids:
        with contextlib.suppress(OSError), open(f"/proc/{pid}/cmdline", encoding="utf-8", errors="replace") as f:
            out.append(" ".join(os.path.basename(w) for w in f.read().split("\0")[:3]).strip())
    return "; ".join(out)


def main():
    alone()
    kind, started = (sys.argv[1:] or ["kept"])[0], []
    with tempfile.TemporaryDirectory() as d, tempfile.TemporaryFile("w+") as simlog:
        path, log = stand_in(d)
        if kind == "sim":
            p, model, pty = simulated(simlog)
            settings = {"model": model, "port": pty, "speed": "115200"}
        else:
            p, settings = rigctld(), {"model": "2", "port": f"127.0.0.1:{PORT}"}
        started.append(p)
        os.environ["PATH"] = path + os.pathsep + os.environ["PATH"]
        words = [w for k, v in settings.items() for w in ("--set", f"{k}={v}")]
        check = [sys.executable, "-I", f"{HERE}/../check.py"]

        c = Talk(FOLDER, about := json.load(open(FOLDER + "/connector.json")), settings, listen=True)
        first = c.wait(lambda m: m.get("type") == "state" and m["hz"], 10)
        c.ask(type="tune", hz=14074000, mode="USB")
        c.end()

        print("-- check.py --listen-only", flush=True)
        r = subprocess.run([*check, FOLDER, "--listen-only", "--log", f"{d}/lines", *words], capture_output=True, text=True)
        print(r.stdout, end="")
        say("nothing wrong", first and r.returncode == 0, r.stderr[-300:])
        with open(f"{d}/lines") as f:
            lines = f.read().splitlines()
        say("the lines both ways are in the file, with rising times, and no send", len(lines) > 60 and [float(ln.split()[0]) for ln in lines] == sorted(float(ln.split()[0]) for ln in lines)
            and {ln.split()[1] for ln in lines} == {"<", ">"} and not any('"send"' in ln for ln in lines), f"{len(lines)} lines")
        for name in ("SIGINT", "SIGTERM"):
            p = subprocess.Popen([*check, FOLDER, "--listen-only", *words], stdout=subprocess.PIPE, text=True, env={**os.environ, "PYTHONUNBUFFERED": "1"})
            time.sleep(9)
            p.send_signal(getattr(signal, name))
            time.sleep(0.3)
            p.send_signal(getattr(signal, name))
            out = p.communicate(timeout=60)[0]
            say(f"{name}, twice, in the middle of the tunes: put back", p.returncode == 1 and "stopped before the end" in out and "are back: 14074000 Hz USB" in out)

        print("-- whatever it is told", flush=True)
        with contextlib.suppress(FileNotFoundError):
            os.remove(f"{d}/lines")
        c = Talk(FOLDER, about, settings, listen=True)
        c.listen = False                        # from here on it is told to send, in every way there is
        m = c.wait(lambda m: m.get("type") == "radio" and m.get("name"), 10)
        say("no send in can, and nowhere to send", m and "send" not in m["can"] and not m["sends"], m and str(m["can"]))
        a = [c.ask(type="send", press=i, on=True) for i in (1, 2)] + [c.ask(type=t, **w) for t, w in (
            ("page", {"data": {"what": "talk", "on": True}, "press": 3, "down": True}), ("set", {"control": "power", "value": 5}), ("tune", {"hz": 7100000, "mode": "USB\nT 1"}),
            ("tune", {"hz": "7100000\nT 1"}), ("tune", {"hz": 7100000, "mode": "USB", "width": "0\nT 1"}), ("powerstat", {"value": 0}))]
        say("all of it is refused", all(x and x["type"] == "refused" for x in a), a[0] and a[0].get("why"))
        t = time.monotonic()
        c.say(type="stop")
        say("Stop is answered", c.sending(False, 2, t))
        c.end()
        for more in ("T 1", "-- T 1", "-C ptt_type=RIG T 1", "--set-conf=rts_state=OFF T 1"):
            c = Talk(FOLDER, about, {**settings, "more": more}, listen=True)
            m = c.wait(lambda m: m.get("type") == "radio", 10)
            say(f'"{more}" as words for rigctl: it isn\'t started', m and m["name"] is None and "only listening" in m["why"])
            c.end()

        print("-- a copy that has lost its other locks", flush=True)
        copy = shutil.copytree(FOLDER, d + "/copy", ignore=shutil.ignore_patterns("__pycache__"))
        with open(copy + "/connector.py") as f:
            text = f.read()
        for was, now in (('        return "This radio can\'t be made to send from here."', '        self.line.do("T 1")'), ("            self.sends = []\n", "            pass\n")):
            assert text.count(was) == 1, was
            text = text.replace(was, now)
        with open(copy + "/connector.py", "w") as f:
            f.write(text)
        c = Talk(copy, about, settings, listen=True)
        c.wait(lambda m: m.get("type") == "state" and m["hz"], 10)
        c.listen = False
        a = c.ask(type="send", press=9, on=True)
        time.sleep(1)
        say("with Sender and guard at work, and do_send saying T 1 itself: no sending", a and not c.sending(True, 0.5, 0), a and (a.get("why") or a["type"]))
        c.end()
        print("-- the line dies without a word", flush=True)
        c = Talk(FOLDER, {**about, "listen": ["--listen-only", "--alone", "3"]}, settings, listen=True)
        c.wait(lambda m: m.get("type") == "radio" and m.get("name"), 10)
        for _ in range(5):
            time.sleep(1)
            here = c.ask(type="ping", seconds=1)
        t = time.monotonic()
        with contextlib.suppress(subprocess.TimeoutExpired):
            c.p.wait(10)
        took = time.monotonic() - t
        time.sleep(1)
        say("while pings come it stays; 3 s after the last it ends by itself, not with 0, and leaves nothing", here and c.p.returncode == 4 and 2.5 < took < 4.5 and not c.left(), f"{c.p.returncode} after {took:.1f} s, the last ping " + ("answered" if here else "not answered in 1 s") + f", left: {names(c.left()) or None}")
        c.end()

        wrong, n = keyed(log)
        say(f"of {n} lines that Hamlib got, none but questions, frequencies, modes and T 0", n > 200 and not wrong, "; ".join(wrong[:3]))
        with open(log, "a") as f:
            f.write("T 1\n")
        say("(this look at the lines does find a T 1)", keyed(log)[0] == ["T 1"])
        if kind == "sim":
            both = os.openpty()                 # the simulated radio takes "only for me" off its own cable, so this is another one
            fcntl.ioctl(both[1], termios.TIOCEXCL)
            c = Talk(FOLDER, about, {**settings, "port": os.ttyname(both[1])}, listen=True)
            m = c.wait(lambda m: m.get("type") == "radio", 20)
            say("another program has the cable: no name, and why", m and m["name"] is None and "other program" in m["why"], m and m.get("why"))
            c.end()
            simlog.seek(0)
            say("the simulated radio was never told to send", "PTT 1" not in simlog.read())
        for p in started:
            p.kill()
    print(f"{bad} wrong")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()

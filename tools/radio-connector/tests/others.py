"""What check.py can't see in the Hamlib connector: other programs and hands at the radio, a radio that comes and goes, and what
the radio itself does. With Hamlib's made-up radio in a rigctld; the last part needs a simulated radio (see with_radio.py).
Usage: python3 others.py [FOLDER]"""
import json
import os
import shutil
import signal
import socket
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/.."]
from check import Talk  # noqa: E402
from with_radio import PORT, alone, rigctld, simulated  # noqa: E402

FOLDER = os.path.realpath(sys.argv[1] if sys.argv[1:] else HERE + "/../hamlib")
ABOUT = json.load(open(FOLDER + "/connector.json"))
ADDRESS = f"127.0.0.1:{PORT}"
PIPE, SHARED = {"model": "2", "port": ADDRESS}, {"address": ADDRESS}
bad = 0


def rig(cmd):
    with socket.create_connection(("127.0.0.1", PORT), 2) as s:
        s.sendall(cmd.encode() + b"\n")
        return s.makefile().readline().strip()


def say(what, ok, seen=""):
    global bad
    bad += not ok
    print("  ok    " if ok else "  WRONG ", what, "|" if seen else "", seen, flush=True)


def radio(c, there, since, seconds=8):
    return c.wait(lambda m: m.get("type") == "radio" and (m.get("name") is not None) is there, seconds, since)


def why(settings, part, what, folder=FOLDER):
    t = time.monotonic()
    c = Talk(folder, ABOUT, settings)
    m = radio(c, False, t, 14)
    say(what, m and part in m["why"], m and m["why"])
    c.end()


def soon(test, seconds=3):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if test():
            return True
        time.sleep(0.05)
    return False


def beside(settings, how):
    """Another program or a hand moves the radio, keys it, and ends our sending; and rigctld goes away in the middle of it."""
    print(f"-- {how}")
    t = time.monotonic()
    c = Talk(FOLDER, ABOUT, settings)
    m = radio(c, False, t)
    say("no radio yet: it says so", m and ADDRESS in m["why"], m and m["why"])
    t = time.monotonic()
    r = rigctld()
    m = radio(c, True, t)
    say("the radio appears by itself", m and bool(m["shares"]) == ("address" in settings), m and f"after {m['_t'] - t:.1f} s, can {m['can']}, shares {m['shares']}")

    a = c.ask(type="tune", hz=7100000, mode="LSB")
    say("our tuning is called ours", a["type"] == "done" and c.last("state").get("moved_by") == "dashboard")
    t = time.monotonic()
    rig("F 14074000")
    m = c.wait(lambda m: m.get("type") == "state" and m["hz"] == 14074000, 4, t)
    say("somebody else tunes: the screen follows, and it isn't called ours", m and m.get("moved_by") != "dashboard", m and f"after {m['_t'] - t:.1f} s")
    t = time.monotonic()
    rig("T 1")
    m = c.sending(True, 4, t)
    say("somebody else sends: it says so", m and m["by"].startswith("another"), m and f"after {m['_t'] - t:.1f} s: {m['by']}")
    a = c.ask(type="send", press=1, on=True)
    say("the button can't join in", a and a["type"] == "refused", a and a.get("why"))
    t = time.monotonic()
    rig("T 0")
    m = c.sending(False, 4, t)
    say("they end it themselves: released", m and m.get("ended") == "released", m and f"after {m['_t'] - t:.1f} s")
    rig("T 1")
    c.sending(True, 4, t)
    t = time.monotonic()
    c.say(type="stop")
    m = c.sending(False, 2, t)
    say("Stop ends their sending", m and rig("t") == "0" and m.get("ended") == "stop", m and f"after {m['_t'] - t:.2f} s")

    c.ask(type="send", press=2, on=True)
    t = time.monotonic()
    rig("T 0")
    while time.monotonic() < t + 2 and not c.sending(False, 0.2, t):
        c.say(type="send", press=2, on=True)
    m = c.sending(False, 0.1, t)
    say("the radio ends our sending itself: radio", m and m.get("ended") == "radio" and not c.sending(True, 1, m["_t"] + 0.01), m and f"after {m['_t'] - t:.1f} s, although the button was still held")

    c.ask(type="send", press=3, on=True)
    t = time.monotonic()
    r.kill()
    r.wait()
    m = radio(c, False, t, 20)
    note = c.wait(lambda m: m.get("type") == "note", 12, t)
    say("the radio goes away in the middle of sending: it says so", m and note and "Switch it off" in note["text"], m and f"after {m['_t'] - t:.1f} s; note: {note and note['text']}")
    a = c.ask(type="ping", seconds=1)
    say("it still answers", a and a["type"] == "done")
    t = time.monotonic()
    r = rigctld()
    say("and it comes back", radio(c, True, t, 12), f"ptt {rig('t')}")
    a = c.ask(type="send", press=3, on=True)
    say("the old press doesn't start it on the new connection", a and a["type"] == "refused" and rig("t") == "0", a and a.get("why"))
    say("it ends cleanly", c.end() == (0, False))
    r.kill()
    r.wait()


def at_once():
    """A press in the very moment the radio is said to be there: it must find the true frequency."""
    print("-- a press at the first word of the radio")
    for settings, how in (({"model": "1"}, "Hamlib's made-up radio"), (PIPE, "through rigctld")):
        r = rigctld()
        rig("F 14074000")
        c = Talk(FOLDER, ABOUT, settings, hello=False)
        c.say(type="hello", speaks=1, settings=settings)
        m = c.wait(lambda m: m.get("type") == "radio" and "send" in (m.get("can") or []), 10)
        a, s = c.ask(type="send", press=1, on=True), c.wait(lambda m: m.get("type") == "state", 3)
        say(f"{how}: it sends, and the first state has a frequency", m and a and a["type"] == "done" and s and s["hz"] > 0, a and (a.get("why") or f"{s and s['hz']} Hz"))
        c.say(type="stop")
        c.end()
        r.kill()
        r.wait()


def children(c):
    """The programs that the connector runs, by name."""
    out = {}
    for pid in c.left():
        with open(f"/proc/{pid}/cmdline", "rb") as f:
            words = f.read().split(b"\0")
        out["rigctl" if words[0] == b"rigctl" else "guard" if b"--guard" in words else "keeper" if b"--keeper" in words else "connector"] = pid
    return out


def killed():
    print("-- killed while it sends, on a pipe")
    r = rigctld()
    for what in ("the connector", "the connector and its rigctl", "rigctl alone"):
        c = Talk(FOLDER, ABOUT, PIPE)
        c.wait(lambda m: m.get("type") == "state", 10)
        c.ask(type="tune", hz=14200000)
        c.ask(type="send", press=1, on=True)
        on, t, pids = rig("t") == "1", time.monotonic(), children(c)
        for name in ("connector", "rigctl"):
            if name in what:
                os.kill(pids[name], signal.SIGKILL)
        quiet = soon(lambda: rig("t") == "0", 8)
        say(f"{what}: the radio goes quiet", on and set(pids) == {"rigctl", "guard", "keeper", "connector"} and quiet, f"after {time.monotonic() - t:.2f} s")
        gone = soon(lambda: not c.left(), 6) if "connector" in what else c.end() == (0, False)
        say("and nothing is left running", gone)
    r.kill()
    r.wait()


def main():
    global bad
    alone()
    offers = {s["id"]: s.get("suggest") for s in ABOUT["settings"]}
    say("its settings, and the two that Dashboard has a list for", offers == {"model": "hamlib-radios", "port": "serial-ports", "speed": None, "more": None, "address": None}, offers)
    why({}, "No radio is chosen", "no settings: it says what to do")
    why({"model": "99999"}, "Hamlib can't open radio 99999", "a number that no radio has")
    why({"model": "3073", "port": "/dev/no-such-cable"}, "There is no /dev/no-such-cable", "a cable that isn't there")
    beside(PIPE, "through rigctl on a pipe")
    beside(SHARED, "through a shared rigctld")
    killed()
    at_once()

    print("-- wrong ends of a shared one")
    r = rigctld("-m", "1", "-o")
    why(SHARED, "--vfo", "rigctld with --vfo: it says what to do")
    r.kill()
    r.wait()
    with socket.create_server(("127.0.0.1", PORT)) as s:
        t = time.monotonic()
        c = Talk(FOLDER, ABOUT, SHARED)
        s.settimeout(5)
        k, _ = s.accept()
        k.sendall(b"SSH-2.0-x\r\n" * 40)
        time.sleep(1)
        k.close()
        m = radio(c, False, t, 20)
        say("something else on that port", m, m and m["why"])
        c.end()

    if not os.environ.get("RADIO_SIM"):
        print("  --     a radio that turns a key-up down: not checked, RADIO_SIM names no simulated radio")
    else:
        # The radio turns a key-up down while Hamlib says it is done; the simulated one does so on 162.550 MHz. The connector would
        # refuse there by Hamlib's list already, so this copy has that line taken out.
        print("-- a radio that turns a key-up down")
        with tempfile.TemporaryDirectory(dir=HERE, prefix="broken-") as d, tempfile.TemporaryFile("w+") as log:
            sim, model, pty = simulated(log)
            copy = shutil.copytree(FOLDER, d + "/hamlib")
            text = open(copy + "/connector.py").read()
            line = "        if not inside(self.app.sends, hz):"
            assert text.count(line) == 1
            open(copy + "/connector.py", "w").write(text.replace(line, "        if False:"))
            c = Talk(copy, ABOUT, {"model": model, "port": pty, "speed": "115200"})
            c.wait(lambda m: m.get("type") == "state", 10)
            a = c.ask(type="tune", hz=162550000, mode="FM")
            t = time.monotonic()
            k = c.ask(type="send", press=1, on=True)
            say("Hamlib says done, and the connector refuses", a["type"] == "done" and k and k["type"] == "refused" and "didn't start" in k["why"] and not c.sending(True, 1, t), k and (k.get("why") or k["type"]))
            c.end()
            sim.kill()
    print(f"{bad} wrong")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()

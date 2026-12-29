"""Radios that have one CW and call it CWR (or one RTTY, PSK or packet FM, the same way), radios that have both, and radios that go
to the other sideband: what the Hamlib connector makes of each. Hamlib's made-up radio has CW and RTTY both ways, so a stand-in between it and
the connector changes the orders on their way, and gives some modes other names. With RADIO_SIM (see with_radio.py) also the simulated radio, whose one CW is CWR.
Usage: python3 modes.py [FOLDER]"""
import json
import os
import re
import socket
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/.."]
from check import Talk  # noqa: E402
from with_radio import PORT, alone, rigctld, simulated  # noqa: E402

FOLDER = os.path.realpath(sys.argv[1] if sys.argv[1:] else HERE + "/../hamlib")
ABOUT = json.load(open(FOLDER + "/connector.json"))
# The made-up radio has no PSK, packet FM or data modes: a second look at it, with these names on six of its modes
MASK = {"RTTY": "PSK", "RTTYR": "PSKR", "FM": "FM-D", "WFM": "PKTFMN", "USB": "PKTUSB", "LSB": "PKTLSB"}
bad = 0


def say(what, ok, seen=""):
    global bad
    bad += not ok
    print("  ok    " if ok else "  WRONG ", what, "|" if seen else "", seen, flush=True)


def rig(cmd):
    """Straight to the radio, past the stand-in and Hamlib's memory: a hand at the radio."""
    with socket.create_connection(("127.0.0.1", PORT), 2) as s:
        f = s.makefile()
        for order in ("\\set_cache 0", cmd):
            s.sendall(order.encode() + b"\n")
            got = f.readline().strip()
        return got


class StandIn:
    """Passes everything on to rigctld, and turns the modes in `turns` into others: a radio that has no such mode. `mask` gives modes other names."""

    def __init__(self):
        self.turns, self.mask, self.s = {}, {}, socket.create_server(("127.0.0.1", 0))
        self.address = f"127.0.0.1:{self.s.getsockname()[1]}"
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            a, _ = self.s.accept()
            b = socket.create_connection(("127.0.0.1", PORT))
            for work in (self.orders, self.answers):
                threading.Thread(target=work, args=(a, b), daemon=True).start()

    def true(self, mode):
        mode = self.turns.get(mode, mode)
        return {v: k for k, v in self.mask.items()}.get(mode, mode)

    def mode(self):
        """What the radio itself is on, past Hamlib's memory."""
        now = rig("m")
        return self.mask.get(now, now)

    def orders(self, a, b):
        for line in a.makefile("rb"):
            b.sendall(re.sub(rb"^(\+?M )(\S+)", lambda m: m[1] + self.true(m[2].decode()).encode(), line))
        b.shutdown(socket.SHUT_WR)

    def answers(self, a, b):
        for line in b.makefile("rb"):
            if line.startswith((b"Mode: ", b"Mode list:")):
                line = b" ".join(self.mask.get(w.decode(), w.decode()).encode() for w in line.rstrip().split(b" ")) + b"\n"
            a.sendall(line)


def told(c, mode):
    """Asks for the mode as a tap does. What the connector said, the mode it shows 1.6 s later (Hamlib's memory is over then), and whether the mode is still in its list."""
    a = c.ask(type="tune", hz=14_050_000, mode=mode)
    time.sleep(1.6)
    return a and a["type"], c.last("state").get("mode"), mode in c.last("radio").get("modes", [])


def shows(c, mode):
    t = time.monotonic()
    return c.last("state").get("mode") == mode or c.wait(lambda m: m.get("type") == "state" and m["mode"] == mode, 3, t)


def one_of_two(way, pairs, aside):
    print("-- a radio that has one of the two, and calls it by the other name:", ", ".join(pairs))
    way.turns = {}
    c = Talk(FOLDER, ABOUT, {"address": way.address})
    has = c.wait(lambda m: m.get("type") == "radio", 10)["modes"]
    say("the radio has the modes this needs", {aside, *pairs, *pairs.values()} <= set(has), " ".join(has))
    way.turns = dict(pairs)
    for plain, other in pairs.items():
        c.ask(type="tune", hz=14_050_000, mode=aside)
        got = told(c, plain)
        say(f"told {plain}, the radio is on {other}, and the page keeps {plain}", got == ("done", plain, True) and way.mode() == other, str(got))
    a = c.ask(type="tune", hz=14_060_000)
    time.sleep(1.6)
    s = c.last("state")
    say(f"tuned without a mode, it still says {plain}, and that Dashboard did it", a["type"] == "done" and s["mode"] == plain and s.get("moved_by") == "dashboard", s["mode"])
    rig(f"M {way.true(aside)} 0")
    say(f"somebody turns the radio to {aside}: it says {aside}", shows(c, aside))
    rig(f"M {way.true(other)} 0")
    say(f"and back: it says what the radio calls it, {other}", shows(c, other))
    for mode in (plain, other):
        got = told(c, mode)
        say(f"asked for {mode} while the radio is there already", got == ("done", mode, True), str(got))
    c.end()


def both(way, pairs):
    print("-- a radio that has both:", ", ".join(pairs))
    way.turns = {}
    c = Talk(FOLDER, ABOUT, {"address": way.address})
    c.wait(lambda m: m.get("type") == "state", 10)
    for mode in [m for plain, other in pairs.items() for m in (plain, other, plain)]:
        got = told(c, mode)
        say(f"{mode}: the radio is there, and the page says so", got == ("done", mode, True) and way.mode() == mode, str(got))
    for plain, other in pairs.items():
        way.turns = {}
        told(c, other)
        way.turns = {plain: other}
        got = told(c, plain)
        say(f"it had shown a {plain} of its own, and now stays on {other}: refused, and the page says {other}", got[:2] == ("refused", other), str(got))
    c.end()


def sideband(way, one, two):
    print("-- a radio that goes to the other sideband hasn't done what it was told")
    c = Talk(FOLDER, ABOUT, {"address": way.address})
    c.wait(lambda m: m.get("type") == "state", 10)
    for asked, gets in ((one, two), (two, one)):
        way.turns = {}
        c.ask(type="tune", hz=14_050_000, mode="AM")
        way.turns = {asked: gets}
        had = asked in c.last("radio")["modes"]
        got = told(c, asked)
        say(f"told {asked}, the radio is on {gets}: refused, and the radio is back", had and got == ("refused", "AM", False) and way.mode() == "AM", str(got))
        way.turns = {}
    c.end()


def main():
    alone()
    r, way = rigctld(), StandIn()
    for mask, pairs, sides in (({}, {"CW": "CWR", "RTTY": "RTTYR"}, ("USB", "LSB")), (MASK, {"PSK": "PSKR", "FM-D": "PKTFMN"}, ("PKTUSB", "PKTLSB"))):
        way.mask = mask
        one_of_two(way, pairs, sides[0])
        both(way, pairs)
        sideband(way, *sides)
    r.kill()
    r.wait()

    if not os.environ.get("RADIO_SIM"):
        print("  --     the simulated radio: not checked, RADIO_SIM names none")
    else:
        print("-- the simulated radio")
        with tempfile.TemporaryFile("w+") as log:
            sim, model, pty = simulated(log)
            c = Talk(FOLDER, ABOUT, {"model": model, "port": pty, "speed": "115200"})
            c.wait(lambda m: m.get("type") == "state", 10)
            for mode in ("USB", "CW", "CWR", "LSB", "CW"):
                got = told(c, mode)
                say(mode, got == ("done", mode, True), str(got))
            c.end()
            sim.kill()
    print(f"{bad} wrong")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()

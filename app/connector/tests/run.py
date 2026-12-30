#!/usr/bin/env python3
"""openpmr-connector on both roads, end to end on a simulated radio (sim_radio.py): no radio, no network but this computer's own.

    python3 run.py CONNECTOR HOME-TEST [--check CHECK.PY] [--only WORD] [--net] [--ears WORK]

--net needs the program `openssl` as well: without it the run ends at once and says so.

CONNECTOR is the built program: `cargo build -p openpmr-connector` in app/. HOME-TEST is the link's test program, which
`cargo test -p openpmr-link --no-run` builds and names (its place differs by cargo's version); its ignored test
`road::tests::home_end` plays the computer at home. Neither needs Tauri or a web view. CHECK.PY is tools/radio-connector/check.py. The line goes over Road, a
pretended bad line with a delay that can stall and break. --net adds the sound over a line that really loses packets
(netem), and a pairing over a network that isn't the home's: run it as root of networks of its own,
`unshare -rn sh -c "ip link set lo up && python3 run.py ... --net"`. --ears is a
folder ears.py built its decoders in: FT8 recordings are then read from the far sound. The two ends pair
over 127.0.0.1 because HOME-TEST is a test program: the real app refuses that (../../link/src/near.rs). Ends with the counts; 0 when nothing failed.
"""
import argparse
import array
import base64
import hashlib
import json
import os
import pathlib
import queue
import re
import shutil
import random
import signal
import socket
import statistics
import struct
import subprocess
import sys
import tempfile
import threading
import time

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sim_radio  # noqa: E402

HOME, CABLE = "My radio at home", "This computer's cable"
CABLE_GONE = "The radio's cable or its power went away."
BROKE = "The line to the other computer broke."


class Road:
    """The line between two computers, `delay` seconds long. stalled: nothing arrives, nothing closes."""

    def __init__(self, to, delay=0.12):
        self.to, self.delay, self.stalled, self.pairs, self.came = to, delay, False, [], 0
        self.lags = []                          # (time, seconds that a piece went on later than its delay): this test's own lateness
        self.s = socket.create_server(("127.0.0.1", 0))
        self.port = self.s.getsockname()[1]
        threading.Thread(target=self.go, daemon=True).start()

    def go(self):
        while True:
            a = self.s.accept()[0]
            self.came += 1
            if self.stalled:
                self.pairs.append((a, a))
                continue
            try:
                b = socket.create_connection(("127.0.0.1", self.to))
            except OSError:
                a.close()
                continue
            self.pairs.append((a, b))
            for x, y in ((a, b), (b, a)):
                threading.Thread(target=self.carry, args=(x, y), daemon=True).start()

    def carry(self, x, y):
        q = queue.Queue()

        def out():
            while True:
                at, d = q.get()
                time.sleep(max(0, at - time.monotonic()))
                while self.stalled:
                    time.sleep(0.05)
                self.lags.append((time.monotonic(), time.monotonic() - at))
                try:
                    y.sendall(d) if d else y.shutdown(socket.SHUT_WR)
                except OSError:
                    return
                if not d:
                    return
        threading.Thread(target=out, daemon=True).start()
        while True:
            try:
                d = x.recv(65536)
            except OSError:
                d = b""
            q.put((time.monotonic() + self.delay, d))
            if not d:
                return

    def cut(self):
        for pair in self.pairs:
            for z in pair:
                try:
                    z.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
        self.pairs.clear()


class Home:
    """The app at home, without its window, on the simulated radio."""

    def __init__(self, program, port, folder, bind="127.0.0.1"):
        self.p = subprocess.Popen([program, "road::tests::home_end", "--exact", "--ignored", "--nocapture"], stdin=subprocess.PIPE,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, env={**os.environ, "HOME_PORT": port, "HOME_DIR": folder, "HOME_BIND": bind})
        self.port = int(self.line())

    def line(self):
        while line := self.p.stderr.readline():
            if line.startswith("home: "):
                return line[6:].strip()
        raise RuntimeError("the home end is gone")

    def do(self, order):
        self.p.stdin.write(order + "\n")
        self.p.stdin.flush()
        return self.line()

    def end(self):
        self.p.kill()
        self.p.wait()


class Talk:
    """The connector as Dashboard runs it."""

    def __init__(self, program, folder, settings, words=(), inside=()):
        self.p = subprocess.Popen([*inside, program, *words], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        self.got, self.n, self.cond = [], 0, threading.Condition()
        self.clock = time.time() - time.monotonic()
        threading.Thread(target=self.read, daemon=True).start()
        self.hello = self.ask(type="hello", speaks=1, program="run.py", settings=settings, language="en", units=["km"], folder=folder)

    def read(self):
        for line in self.p.stdout:
            with self.cond:
                self.got.append((time.monotonic(), json.loads(line)))
                self.cond.notify_all()
        with self.cond:
            self.got.append((time.monotonic(), {"type": "over"}))
            self.cond.notify_all()

    def say(self, **m):
        try:
            self.p.stdin.write((json.dumps(m) + "\n").encode())
            self.p.stdin.flush()
        except OSError:
            pass

    def wait(self, test, seconds=8, since=0.0):
        end = time.monotonic() + seconds
        with self.cond:
            while True:
                for at, m in self.got:
                    if at >= since and test(m):
                        return m
                left = end - time.monotonic()
                if left <= 0:
                    return None
                self.cond.wait(left)

    def ask(self, seconds=8, **m):
        self.n += 1
        self.say(**m, id=self.n)
        return self.wait(lambda x, n=self.n: x.get("id") == n, seconds)

    def later(self, **m):
        """Says it and returns its number, without waiting."""
        self.n += 1
        self.say(**m, id=self.n)
        return self.n

    def radio(self, there=True, seconds=10, since=0.0):
        return self.wait(lambda m: m["type"] == "radio" and (m["name"] is not None) == there, seconds, since)

    def hz(self, hz, seconds=4, since=0.0):
        return self.wait(lambda m: m["type"] == "state" and m["hz"] == hz, seconds, since)

    def state(self):
        with self.cond:
            return next((m for _, m in reversed(self.got) if m["type"] == "state"), {})

    def end(self, seconds=4):
        self.say(type="bye")
        try:
            return self.p.wait(seconds)
        except subprocess.TimeoutExpired:
            self.p.kill()
            return None


class Row:
    """One case: a radio of its own, and what it needs around it."""
    good, bad = 0, []

    def __init__(self, name, a, delay=0.12, home=True, bind="127.0.0.1", caps2=0):
        self.name, self.a, self.talks, self.home, self.road = name, a, [], None, None
        self.folder = pathlib.Path(tempfile.mkdtemp(prefix="openpmr-run-"))
        (self.folder / "home").mkdir()
        (self.folder / "far").mkdir()
        self.radio = sim_radio.Radio()
        self.radio.caps2 = caps2                # before the home end opens its session
        threading.Thread(target=self.radio.run, daemon=True).start()
        if home:
            self.home = Home(a.home, self.radio.port, str(self.folder / "home"), bind)
            self.road = Road(self.home.port, delay)

    def __enter__(self):
        print(self.name, flush=True)
        return self

    def __exit__(self, kind, e, _):
        if e:
            self.ok(False, f"{kind.__name__}: {e}")
        for t in self.talks:
            t.p.kill()
        if self.home:
            self.home.end()
        shutil.rmtree(self.folder)
        return kind is None or issubclass(kind, Exception)

    def ok(self, yes, what):
        print(("  ok     " if yes else "  FAILED ") + what, flush=True)
        if yes:
            Row.good += 1
        else:
            Row.bad.append(f"{self.name}: {what}")
        return yes

    def talk(self, code="", words=(), **settings):
        s = {"road": HOME, "address": f"127.0.0.1:{self.road.port}", "code": code} if self.road else {"road": CABLE, "port": self.radio.port}
        self.talks.append(Talk(self.a.connector, str(self.folder / "far"), {**s, **settings}, words))
        return self.talks[-1]

    def paired(self, tune=True):
        c = self.talk(self.home.do("code"))
        self.ok(bool(c.radio()), "paired by the code, and the radio is there")
        if tune:
            self.home.do("tune")
        return c

    def sent(self, kind):
        return [p for _, k, p in list(self.radio.log) if k == kind]


def line_works(a):
    with Row("over the line", a) as r:
        c = r.paired(tune=False)
        can = c.radio()["can"]
        r.ok("send" not in can and "tune" in can and "spectrum" in can, f"can: {can}")
        no = c.ask(type="tune", hz=7_100_000)
        r.ok(no["type"] == "refused" and "only listen" in no["why"], f"a new device listens only: {no.get('why')}")
        r.home.do("tune")
        bad = sum(c.ask(type="tune", hz=7_000_000 + 1000 * i, mode="USB")["type"] != "done" or r.radio.hz != 7_000_000 + 1000 * i for i in range(1, 21))
        r.ok(bad == 0, f"20 tunes with the delay, {bad} wrong")
        r.ok(c.state().get("moved_by") == "dashboard", "moved_by dashboard")
        r.radio.order("knob 7050000")
        s = c.hz(7_050_000)
        r.ok(bool(s) and s["moved_by"] == "radio", "the knob turned at home moves the far end, moved_by radio")
        no = c.ask(type="tune", hz=7_060_000)
        r.ok(no["type"] == "refused" and "used at home. Tuning from here in 0:0" in no["why"], f"just after a hand on the radio: {no.get('why')}")
        c.ask(type="want", list=["meter", {"stream": "spectrum", "points": 200, "per_second": 10}, "heard", "supply"])
        for kind in ("meter", "spectrum", "heard", "supply"):
            r.ok(bool(c.wait(lambda m, k=kind: m["type"] == k)), f"{kind} comes over the line")
        first = [m["hz"] for _, m in list(c.got) if m["type"] == "state"][:3]
        r.ok(bool(first) and all(first), f"no state before the radio has said where it is: {first}")
        t0 = time.monotonic()
        time.sleep(4)
        rows = sum(1 for at, m in list(c.got) if m["type"] == "spectrum" and at > t0)
        r.ok(8 <= rows <= 26, f"{rows} spectrum rows in 4 s: thinned to 5 a second")
        c.ask(type="want", list=[])
        time.sleep(1)
        t0 = time.monotonic()
        time.sleep(1.5)
        kinds = {m["type"] for at, m in list(c.got) if at > t0}
        r.ok(not kinds & {"meter", "spectrum", "heard", "supply"} and not any(r.radio.streams.get(i, (0, 0))[0] for i in (2, 3, 4)), "an empty want: nothing comes, and the radio is told to stop")
        time.sleep(3)                           # past the hand's 5 s
        c.ask(type="set", control="volume", value=7)
        r.ok(sim_radio.ROWS[4154][0] == 7 and c.state()["controls"]["volume"] == 7, "the volume is set")
        r.radio.order("row 16928 5")
        time.sleep(0.5)
        no = c.ask(type="tune", hz=7_065_000)
        r.ok(no.get("why") == "The APRS beacon is on at home. Turn it off there to tune from here." and r.radio.hz != 7_065_000, f"a beacon at home: {no.get('why')}")
        r.radio.order("row 16928 0")
        time.sleep(5.5)                         # a row turned at the radio is a hand on it
        r.ok(c.ask(type="tune", hz=7_066_000)["type"] == "done" and r.radio.hz == 7_066_000, "the beacon off: it tunes again")
        no = c.ask(type="send", press=1, on=True)
        c.say(type="send", press=1, on=True)
        r.ok(no["type"] == "refused" and not r.sent(sim_radio.PTT), f"send: {no.get('why')} Nothing reached the radio.")
        r.radio.order("ptt 1")
        r.ok(bool(c.wait(lambda m: m["type"] == "state" and m["sending"])), "someone at home sends: the state says so")
        no = c.ask(type="tune", hz=7_070_000)
        r.ok(no["type"] == "refused" and r.radio.hz != 7_070_000, f"no tuning under it: {no.get('why')}")
        r.ok(r.home.do("who") == "", "nobody stopped anything yet")
        t0 = time.monotonic()
        yes = c.ask(type="stop")
        took = time.monotonic() - t0
        r.ok(yes["type"] == "done" and not r.radio.keyed and took < 1, f"stop ends it, after {took:.2f} s")
        r.ok(c.state()["sending"] is False and c.state()["ended"] == "stop", "the state says so, ended by stop")
        time.sleep(0.5)
        no = c.ask(type="tune", hz=7_071_000)
        r.ok(no["type"] == "refused" and "Tuning from here in 2:0" in no["why"], f"after a key-up at home: {no.get('why')}")
        r.ok(r.sent(sim_radio.PTT) == [b"\0"], "one PTT off is all of that kind that went to the radio")
        r.ok(r.home.do("who") != "", "the page at home says who")
        r.home.do("listen")
        r.radio.order("ptt 1")
        c.wait(lambda m: m["type"] == "state" and m["sending"], 3, t0 + took)
        r.ok(c.ask(type="stop")["type"] == "done" and not r.radio.keyed, "a device that only listens may stop too")
        r.radio.deaf = True
        r.radio.order("ptt 1")
        c.wait(lambda m: m["type"] == "state" and m["sending"], 3, time.monotonic() - 0.1)
        no = c.ask(type="stop")
        r.ok(no["type"] == "refused" and c.state()["sending"], f"a key somebody holds down stays: {no.get('why')}")
        r.radio.deaf = False
        r.radio.order("ptt 0")
        r.ok(c.end() == 0, "bye ends it with 0")
        t0 = time.monotonic()
        c = r.talk("")
        r.ok(bool(c.radio()), "started again without a code: the pairing is kept")
        mode = (r.folder / "far" / "remote-key.json").stat().st_mode & 0o777
        r.ok(mode == 0o600, f"its key is for this user only ({mode:o})")


def fine_rows(a):
    """The waterfall's fine rows: made at home from the I/Q, and the radio's own where it has none."""
    def asked(c, n, **part):
        t0 = time.monotonic()
        c.ask(type="want", list=[{"stream": "spectrum", "points": 1400, "per_second": 15, **part}])
        return c.wait(lambda m: m["type"] == "spectrum" and len(base64.b64decode(m["points"])) == n and abs(m["span"] - part.get("span", 48_000)) < 20, 8, t0)
    with Row("fine rows", a, caps2=1 << 9) as r:
        c = r.paired(tune=False)
        c.radio()
        for part in ({}, {"hz": 7_100_000, "span": 6000}):
            r.ok(bool(asked(c, 1400, **part)), f"1400 points over the line, made at home from the I/Q ({part or 'all of it'})")
            r.ok(r.radio.streams.get(7, (0, 0))[0] and r.radio.streams[3][1] == 512, f"the radio is asked for its I/Q, and for no more points than it has: {r.radio.streams}")
        c.ask(type="want", list=["meter"])
        time.sleep(3)
        r.ok(not r.radio.streams.get(7, (0, 0))[0], "nobody asks for fine rows: the I/Q is let go")
    with Row("fine rows, a radio without the I/Q", a) as r:
        c = r.paired(tune=False)
        c.radio()
        r.ok(bool(asked(c, 512)), "the radio's own 512 points")
        r.ok(7 not in r.radio.streams, "and no question for an I/Q it hasn't")


def line_breaks(a):
    with Row("a line that breaks", a) as r:
        c = r.paired()
        c.ask(type="want", list=["meter"])
        c.ask(type="tune", hz=7_010_000)
        r.road.stalled = True
        t0 = time.monotonic()
        late = c.later(type="tune", hz=7_020_000)
        r.ok(c.ask(0.5, type="ping") is not None and c.ask(0.5, type="stop")["type"] == "done", "ping and stop are answered at once on a dead line")
        gone = c.radio(False, 25, t0)
        took = time.monotonic() - t0
        r.ok(bool(gone) and 12 < took < 19, f"stalled: the far end knows after {took:.1f} s: {gone and gone['why']}")
        r.ok(c.wait(lambda m: m.get("id") == late)["type"] == "refused", "the tune on its way was refused")
        with c.cond:
            got = [m for _, m in c.got]
        got = [m for m in got[got.index(gone):] if m["type"] == "state"] if gone else ["no word of it"]
        r.ok(not got and c.state()["sending"] is False, f"no state without a radio, as it sent nothing: {got}")
        r.ok("no radio" in c.ask(type="tune", hz=7_030_000)["why"].lower(), "a tune without a line is refused")
        r.road.stalled = False
        r.road.cut()
        t1 = time.monotonic()
        r.ok(bool(c.radio(True, 12, t1)), f"back by itself after {time.monotonic() - t1:.1f} s")
        r.ok(r.radio.hz == 7_010_000, "nothing old was played to the radio")
        r.ok(bool(c.wait(lambda m: m["type"] == "meter", 5, t1 + 0.1)), "the wish for the meter was said again")
        for i in range(3):
            t1 = time.monotonic()
            late = c.later(type="tune", hz=7_040_000)   # the connector may read it just before or just after the line breaks
            r.road.cut()
            no = c.wait(lambda m: m.get("id") == late)
            back = c.radio(True, 8, t1)
            r.ok(bool(back) and time.monotonic() - t1 < 6 and (no["type"] == "done" or no["why"] in (BROKE, "There is no radio now.")), f"cut in the middle: {no.get('why', 'done')} Back after {time.monotonic() - t1:.1f} s")
        came = r.road.came
        c.p.send_signal(signal.SIGKILL)
        time.sleep(3)
        r.ok(not r.radio.streams.get(2, (0, 0))[0], "the far end killed: the home end lets go of its streams")
        r.ok(r.road.came == came, "and nothing connects any more")


class Pings:
    """A ping every 0.2 s, as Dashboard asks whether the connector still lives, and how long each answer took."""

    def __init__(self, c):
        self.c, self.asked, self.on = c, [], True
        self.t = threading.Thread(target=self.go, daemon=True)
        self.t.start()

    def go(self):
        while self.on:
            t = time.monotonic()                # before the number: an answer can't be older than its question
            self.asked.append((t, self.c.later(type="ping")))
            time.sleep(0.2)

    def end(self):
        """How many, and the longest wait for an answer; one that never came counts as 99 s."""
        self.on = False
        self.t.join()
        self.c.wait(lambda m: m.get("id") == self.asked[-1][1], 12)
        with self.c.cond:
            came = {m["id"]: at for at, m in self.c.got if m.get("id") and m["type"] == "done"}
        return len(self.asked), max(came.get(n, t + 99) - t for t, n in self.asked)


def after_a_break(r, c, t0, what, why, seconds=25):
    """What Dashboard is told when a radio that sends goes away: the first word is no radio and why, then one state, with where it
    was, that doesn't send."""
    with c.cond:
        was = next((m for at, m in reversed(c.got) if m["type"] == "state" and m["sending"]), {})
    gone = c.radio(False, seconds, t0)
    c.wait(lambda m: m["type"] == "state" and not m["sending"], 2, t0)
    time.sleep(0.5)
    with c.cond:
        got = [m for at, m in c.got if at >= t0 and m["type"] in ("radio", "state")]
    first = next((i for i, m in enumerate(got) if m["type"] == "radio"), len(got))
    r.ok(bool(gone) and got[first] is gone and gone["name"] is None and gone["why"] in why, f"{what}: no radio, and why: {gone and gone['why']}")
    states = [m for m in got[first:] if m["type"] == "state"]
    r.ok([(m["hz"], m["mode"], m["sending"], m.get("ended")) for m in states] == [(was.get("hz"), was.get("mode"), False, "radio")], f"{what}: one state after it, where it was, sending false, ended radio: {states}")


def after_a_quiet_break(r, c, t0, what, seconds=25):
    """The same for a radio that sends nothing: no state at all, the radio message says it."""
    gone = c.radio(False, seconds, t0)
    time.sleep(0.5)
    with c.cond:
        got = [m for at, m in c.got if at >= t0 and m["type"] == "state"]
    r.ok(bool(gone) and gone["name"] is None and bool(gone["why"]) and not got, f"{what}: no radio and why, and no state: {got}")
    return gone


# Dashboard ends a connector that leaves a ping without an answer for 10 s, or for 2 s while its last state says sending
PING, PING_SENDING = 10, 2


def limits(a):
    with Row("Dashboard's limits: a line that breaks while the radio at home sends", a) as r:
        c = r.paired()
        r.radio.order("ptt 1")
        r.ok(bool(c.wait(lambda m: m["type"] == "state" and m["sending"])), "someone at home sends")
        pings = Pings(c)
        r.road.stalled = True                   # nothing arrives and nothing closes: it goes on saying sending until it knows
        t0 = time.monotonic()
        after_a_break(r, c, t0, "stalled", ("The computer at home stopped answering.",))
        n, most = pings.end()
        r.ok(most < PING_SENDING, f"{n} pings until then, the longest answer after {most * 1000:.0f} ms")
        pings, tries = Pings(c), r.road.came
        time.sleep(3 + 5 + 10 + 4)              # the first three pauses; each try gets no answer
        tries, (n, most) = r.road.came - tries, pings.end()
        r.ok(tries >= 1 and most < PING, f"{n} pings through {tries} tries that nobody answers, the longest after {most * 1000:.0f} ms")
        r.road.stalled = False
        r.road.cut()
        t1 = time.monotonic()
        r.ok(bool(c.radio(True, 45, t1)) and bool(c.wait(lambda m: m["type"] == "state" and m["sending"], 5, t1)), "back, and the radio at home sends still")
        t0 = time.monotonic()
        pings = Pings(c)
        r.home.end()                            # the computer at home goes down: each try is refused at once
        r.road.cut()
        after_a_break(r, c, t0, "cut", (BROKE,))
        time.sleep(3 + 5 + 2)
        n, most = pings.end()
        r.ok(most < PING_SENDING and c.p.poll() is None, f"{n} pings through tries that are refused, the longest after {most * 1000:.0f} ms")

    with Row("Dashboard's limits: the cable pulled out while this screen sends", a, home=False) as r:
        c = r.talk()
        c.radio()
        r.ok(c.ask(type="send", press=1, on=True)["type"] == "done" and c.state()["sending"], "it sends")
        pings = Pings(c)
        time.sleep(0.4)
        c.say(type="send", press=1, on=True)
        t0 = time.monotonic()
        r.radio.order("pull")
        after_a_break(r, c, t0, "pulled out", (CABLE_GONE,), 5)
        for _ in range(12):                     # the finger is still down, and Dashboard says so
            c.say(type="send", press=1, on=True)
            time.sleep(0.25)
        r.ok(c.state()["sending"] is False, "the finger still down changes nothing")
        time.sleep(6)
        n, most = pings.end()
        r.ok(most < PING_SENDING and c.p.poll() is None, f"{n} pings, before and through the tries, the longest after {most * 1000:.0f} ms")


def line_ends(a):
    for order, word in (("cut", "cut off"), ("remove", "doesn't know"), ("off", "turned off")):
        with Row(f"ended at home: {order}", a) as r:
            c = r.paired()
            t0 = time.monotonic()
            r.home.do(order)
            gone = after_a_quiet_break(r, c, t0, order, 5)
            r.ok(bool(gone) and word in gone["why"], f"the far end hears: {gone and gone['why']}")
            r.ok(bool(c.wait(lambda m: m["type"] == "note" and word in m["text"], 2)) and c.p.wait(5) == 0, "a note, and it ends with 0: no new session by itself")
            if order != "off":
                c = r.talk("")
                gone = c.radio(False)
                r.ok(bool(gone) and word in gone["why"] and c.p.wait(5) == 0, f"started again: {gone and gone['why']}")


def home_closes(a):
    with Row("the app at home closed, then open again", a) as r:
        c = r.paired()
        t0 = time.monotonic()
        r.home.do("close")
        gone = after_a_quiet_break(r, c, t0, "closed at home", 5)
        r.ok(bool(gone) and "closed" in gone["why"], f"the far end hears: {gone and gone['why']}")
        time.sleep(4)
        r.ok(c.p.poll() is None, "it goes on by itself")
        t0 = time.monotonic()
        r.home.do("open")
        r.ok(bool(c.radio(True, 12, t0)), f"and is back {time.monotonic() - t0:.1f} s after the app is")
        r.ok(c.ask(type="tune", hz=7_033_000)["type"] == "done", "and tunes")
        t0 = time.monotonic()
        r.home.end()                            # the computer goes down without a word
        gone = c.radio(False, 20, t0)
        time.sleep(1)
        r.ok(bool(gone) and c.p.poll() is None, f"gone without a word: {gone and gone['why']} It tries on.")


def looks_away(a):
    """With the line from away switched on, a home that isn't at its address is looked for from away, and that is the first word."""
    return subprocess.run([a.connector, "--internet"], capture_output=True, text=True).stdout.strip() != "[]"


def codes(a):
    with Row("codes and addresses", a) as r:
        c = r.talk("")
        r.ok("isn't paired" in c.radio(False)["why"] and c.p.wait(5) == 0, "without a code it says how to pair")
        code = r.home.do("code")
        wrong = f"{(int(code) + 1) % 10**8:08}"
        c = r.talk(wrong)
        r.ok("not taken" in c.radio(False)["why"] and c.p.wait(5) == 0, "a wrong code is said once, and never tried again by itself")
        r.ok(not (r.folder / "far" / "remote-homes.json").exists(), "nothing was kept")
        c = r.talk(code)
        r.ok("pause after a wrong code" in c.radio(False)["why"] and c.p.wait(5) == 0, "straight after it, even the right one hears to wait")
        time.sleep(5)                           # remote.rs Config::backoff, the first one
        c = r.talk(code)
        r.ok(bool(c.radio()), "the right one still works")
        c.end()
        c = r.talk(code)
        r.ok(bool(c.radio()), "the used code still in the settings doesn't matter")
        c.end()
        port = r.road.port
        c = r.talk("", address="127.0.0.1:1")
        t0 = time.monotonic()
        gone = c.radio(False)
        time.sleep(4)
        r.ok(("Looking for the computer at home from away" if looks_away(a) else "doesn't let other devices in") in gone["why"] and c.p.poll() is None, "refused at the door: said, and tried again")
        c.end()
        c = r.talk("", address="no-such-computer.invalid")
        r.ok(("Looking for the computer at home from away" if looks_away(a) else "was found") in c.radio(False)["why"] and c.p.poll() is None, "a name nobody knows: said, and tried again")
        r.ok(c.end() == 0 and port and t0, "bye in between ends it")


def cable(a):
    with Row("on the cable", a, home=False) as r:
        c = r.talk()
        can = c.radio()["can"]
        r.ok("send" in can, f"can: {can}")
        r.ok(c.ask(type="tune", hz=7_100_000, mode="LSB")["type"] == "done" and (r.radio.hz, r.radio.mode) == (7_100_000, 0), "tuned")
        ok = c.ask(type="send", press=1, on=True)["type"] == "done"
        for _ in range(8):
            time.sleep(0.25)
            c.say(type="send", press=1, on=True)
        r.ok(ok and r.radio.keyed and c.state()["sending"], "held for 2 s, it sends")
        t0 = time.monotonic()
        c.say(type="send", press=1, on=False)
        s = c.wait(lambda m: m["type"] == "state" and not m["sending"], 2, t0)
        r.ok(bool(s) and s["ended"] == "released" and not r.radio.keyed, "released")
        r.ok(c.ask(type="send", press=1, on=True)["type"] == "refused", "a press that is over never sends again")
        c.ask(type="send", press=2, on=True)
        t0 = time.monotonic()
        s = c.wait(lambda m: m["type"] == "state" and not m["sending"], 3, t0)
        r.ok(bool(s) and s["ended"] == "no-repeat" and time.monotonic() - t0 < 1.4, f"no repeats: off after {time.monotonic() - t0:.2f} s")
        c.ask(type="send", press=3, on=True)
        t0 = time.monotonic()
        s = c.ask(type="stop") and c.wait(lambda m: m["type"] == "state" and not m["sending"], 1, t0)
        r.ok(bool(s) and s["ended"] == "stop" and not r.radio.keyed, "stop")
        c.ask(type="send", press=4, on=True)
        t0 = time.monotonic()
        c.p.send_signal(signal.SIGKILL)
        while r.radio.keyed and time.monotonic() - t0 < 3:
            time.sleep(0.01)
        r.ok(not r.radio.keyed and time.monotonic() - t0 < 1.4, f"killed while sending: the radio is off after {time.monotonic() - t0:.2f} s")
        time.sleep(0.2)
        r.radio.log.clear()
        c = r.talk(words=["--listen-only"])
        can = c.radio()["can"]
        no = c.ask(type="send", press=1, on=True)
        tuned = c.ask(type="tune", hz=7_111_000)["type"]
        r.ok("send" not in can and no["type"] == "refused" and tuned == "done" and not r.sent(sim_radio.PTT), "--listen-only: tunes, and no PTT reaches the radio")
        r.radio.order("ptt 1")
        c.wait(lambda m: m["type"] == "state" and m["sending"], 3)
        r.ok(c.ask(type="stop")["type"] == "done" and not r.radio.keyed and set(r.sent(sim_radio.PTT)) == {b"\0"}, "--listen-only: stop ends what somebody else sends")
        time.sleep(0.5)
        no = c.ask(type="tune", hz=7_112_000)
        r.ok("Your radio was used. Tuning from here in 2:0" in no.get("why", ""), f"--listen-only, after a key-up at the radio: {no.get('why')}")
        c.end()                                 # a new one knows of no key-up
        c = r.talk(words=["--listen-only"])
        c.radio()
        r.radio.order("quiet 1")
        r.ok(c.ask(6, type="tune", hz=7_112_000).get("why") == "The radio did not answer.", "a silent radio: the tune is refused")


class Ear:
    """What a device heard from `t0` to now, against what the radio made."""

    def __init__(self, r, c, t0):
        self.t0, self.t1 = t0, time.monotonic()
        with c.cond:
            got = [(at, m) for at, m in c.got if at >= t0 and m["type"] == "sound"]
        self.n = [m["n"] for _, m in got]
        self.at = [at for at, _ in got]
        # Where lateness came from: the line of this test, and the way from the connector's word (its `at` is its buffer's delay
        # and 20 ms before it) to this program. A computer that is too busy for the test shows here, not in the connector
        self.line = max((x for at, x in r.road.lags if t0 <= at <= self.t1), default=0.0) if r.road else 0.0
        self.read = max((at + c.clock - m["at"] for at, m in got), default=0.0)
        self.pcm = [array.array("h", base64.b64decode(m["data"])) for _, m in got]
        self.good = all(m["rate"] == 12000 and len(p) == 240 for (_, m), p in zip(got, self.pcm))
        self.silent = max(0.0, 1 - len(got) * 0.02 / (self.t1 - t0))
        loud = [sum(abs(v) for v in p) / 240 > 1500 for p in self.pcm]
        rises = []                              # each beep that begins here, and which it is, by its pitch
        for i in range(len(loud) - 3):
            if loud[i] and not (i and loud[i - 1]):
                p = self.pcm[i + 1] + self.pcm[i + 2]
                hz = sum(1 for a, b in zip(p, p[1:]) if (a < 0) != (b < 0)) * 12000 / 2 / len(p)
                rises.append((self.at[i], min(range(5), key=lambda k: abs(sim_radio.TONES[k] - hz))))
        self.late, self.missing = [], 0         # each beep that the radio began, at the far end
        for s, k in [s for s in r.radio.starts if t0 <= s[0] < self.t1 - 2]:
            here = [x - s for x, which in rises if which == k and 0 <= x - s < 4]
            if here:
                self.late.append(here[0])
            else:
                self.missing += 1

    def __str__(self):
        late = f"{statistics.median(self.late) * 1000:.0f} ms late, {max(self.late) * 1000:.0f} at most" if self.late else "no beep heard"
        return (f"{late}, {self.missing} of {len(self.late) + self.missing} beeps missing, silent {self.silent:.1%} of the time"
                f" (the test's own line up to {self.line * 1000:.0f} ms late, read up to {self.read * 1000:.0f} ms after the time in it)")


def listen(r, c, seconds, first=2.0):
    """The sound asked for, left to settle, then heard for `seconds`."""
    c.ask(type="want", list=["sound"])
    time.sleep(first)
    t0 = time.monotonic()
    time.sleep(seconds)
    return Ear(r, c, t0)


def told(r):
    """What the radio was last asked about its sound."""
    return next((p[1] for p in reversed(r.sent(sim_radio.SUBSCRIBE)) if p[0] == 5), None)


def soon(f, seconds=2.0):
    end = time.monotonic() + seconds
    while not f() and time.monotonic() < end:
        time.sleep(0.01)
    return f()


def sound(a):
    with Row("the radio's sound over the line", a) as r:
        c = r.paired(tune=False)
        r.ok("sound" in c.radio()["can"] and "flat" not in c.radio()["can"], "can: sound, not flat")
        r.ok(told(r) is None, "nobody asked, so the radio sends none")
        no = c.ask(type="want", list=[{"stream": "sound", "flat": True}])
        r.ok(no["type"] == "refused" and told(r) is None, f"flat: {no.get('why')}")
        e = listen(r, c, 10)
        r.ok(e.good and e.n == list(range(e.n[0], e.n[0] + len(e.n))), "20 ms a message, 12 kHz, no number missing")
        r.ok(len(e.late) >= 7 and not e.missing and e.silent < 0.01 and max(e.late) < 0.4, f"120 ms each way: {e}")
        first = c.wait(lambda m: m["type"] == "sound")
        r.ok(first["n"] == 0 and 0 < time.time() - first["at"] < 60, "it counts from 0")
        other = r.home.do("code")
        (r.folder / "far2").mkdir()
        d = Talk(a.connector, str(r.folder / "far2"), {"road": HOME, "address": f"127.0.0.1:{r.road.port}", "code": other})
        r.talks.append(d)
        r.ok(bool(d.radio()), "a second device")
        listen(r, d, 6)
        t0 = time.monotonic() - 6
        both = [Ear(r, x, t0) for x in (c, d)]
        r.ok(all(e.late and not e.missing and e.silent < 0.02 for e in both), f"both at once: {both[0]}; {both[1]}")
        c.ask(type="want", list=[])
        time.sleep(1)
        t0 = time.monotonic()
        time.sleep(3)
        r.ok(not Ear(r, c, t0).n and Ear(r, d, t0).silent < 0.02 and told(r) == 1, "one stops: the other goes on, and the radio too")
        d.p.kill()
        r.ok(soon(lambda: told(r) == 0), "the other is killed: the radio is told to stop")

    with Row("the sound and a key at home", a) as r:
        c = r.paired(tune=False)
        listen(r, c, 1)
        r.radio.order("ptt 1")
        c.wait(lambda m: m["type"] == "state" and m["sending"])
        time.sleep(1)
        t0 = time.monotonic()
        time.sleep(1)
        r.ok(not Ear(r, c, t0).n, "silent while the radio sends")
        t0 = time.monotonic()
        yes = c.ask(type="stop")
        r.ok(yes["type"] == "done" and time.monotonic() - t0 < 0.6, f"stop, with the sound on, after {time.monotonic() - t0:.2f} s")
        time.sleep(1)
        t0 = time.monotonic()
        time.sleep(5)
        e = Ear(r, c, t0)
        r.ok(e.late and max(e.late) < 0.4 and e.silent < 0.01, f"then it goes on, no later than before: {e}")

    with Row("the sound on a line that breaks", a) as r:
        c = r.paired(tune=False)
        listen(r, c, 2)
        t0 = time.monotonic()
        r.road.cut()
        time.sleep(2)
        e = Ear(r, c, t0)
        r.ok(not e.at or e.at[-1] - t0 < 0.5, f"cut in the middle: silent after {(e.at or [t0])[-1] - t0:.2f} s")
        r.ok(told(r) == 0, "nobody listens then, and the radio is told")
        r.ok(bool(c.wait(lambda m: m["type"] == "sound", 10, t0 + 2)), "back by itself, and the sound with it")
        time.sleep(2)
        t0 = time.monotonic()
        r.road.stalled = True
        time.sleep(4)
        e = Ear(r, c, t0)
        r.ok(e.at[-1] - t0 < 1 and sum(map(abs, e.pcm[-1])) / 240 < 1500, f"stalled: silent after {e.at[-1] - t0:.2f} s")
        r.road.stalled = False
        time.sleep(3)
        t0 = time.monotonic()
        time.sleep(6)
        e = Ear(r, c, t0)
        r.ok(e.late and max(e.late) < 1.0 and not e.missing, f"on again after 4 s: {e}")
        with c.cond:
            top = max(sum(1 for x, m in c.got if m["type"] == "sound" and s <= x < s + 1) for s in range(int(t0) - 4, int(t0)))
        r.ok(top <= 60, f"what was missed isn't played in a rush: {top} frames in a second at most")

    for order in ("cut", "remove", "off", "close"):
        with Row(f"the sound, and the device ended at home: {order}", a) as r:
            c = r.paired(tune=False)
            listen(r, c, 2)
            t0 = time.monotonic()
            r.home.do(order)
            time.sleep(2)
            e = Ear(r, c, t0)
            r.ok(not e.at or e.at[-1] - t0 < 0.5, f"silent after {(e.at or [t0])[-1] - t0:.2f} s, 0.12 s of it the way")
            r.ok(told(r) == 0, "and the radio is told to stop")

    with Row("the sound on the cable", a, home=False) as r:
        c = r.talk()
        c.radio()
        e = listen(r, c, 5, 1)
        r.ok(e.good and e.late and not e.missing and max(e.late) < 0.1 and e.silent < 0.02, str(e))
        c.ask(type="want", list=["meter"])
        r.ok(soon(lambda: told(r) == 0), "not wanted any more: the radio is told")


class Net:
    """Three computers' networks in this one's kernel: home, a router whose way out loses and delays packets, and the
    device. The delay is the router's, not the sender's: TCP lets few packets wait in its own computer."""

    def __init__(self):
        self.held = [subprocess.Popen(["unshare", "-n", "cat"], stdin=subprocess.PIPE) for _ in range(2)]
        me = os.readlink("/proc/self/ns/net")
        soon(lambda: all(os.readlink(f"/proc/{p.pid}/ns/net") != me for p in self.held))
        self.router, self.far = (["nsenter", "-t", str(p.pid), "-n"] for p in self.held)
        r, f = (str(p.pid) for p in self.held)
        for w in (["ip", "link", "add", "h0", "type", "veth", "peer", "name", "h1", "netns", r],
                  [*self.router, "ip", "link", "add", "d1", "type", "veth", "peer", "name", "d0", "netns", f],
                  ["ip", "addr", "add", "10.9.1.1/24", "dev", "h0"], [*self.router, "ip", "addr", "add", "10.9.1.2/24", "dev", "h1"],
                  [*self.router, "ip", "addr", "add", "10.9.2.2/24", "dev", "d1"], [*self.far, "ip", "addr", "add", "10.9.2.1/24", "dev", "d0"],
                  ["ip", "link", "set", "h0", "up"], [*self.router, "ip", "link", "set", "h1", "up"], [*self.router, "ip", "link", "set", "d1", "up"],
                  [*self.far, "ip", "link", "set", "d0", "up"], ["ip", "route", "add", "10.9.2.0/24", "via", "10.9.1.2"],
                  [*self.far, "ip", "route", "add", "default", "via", "10.9.2.2"], [*self.router, "sysctl", "-qw", "net.ipv4.ip_forward=1"]):
            subprocess.run(w, check=True)

    def line(self, ms, loss):
        for d in ("h1", "d1"):
            subprocess.run([*self.router, "tc", "qdisc", "replace", "dev", d, "root", "netem", "delay", f"{ms}ms", "loss", f"{loss}%", "limit", "10000"], check=True)

    def bytes(self):
        return sum(json.loads(subprocess.run([*self.router, "tc", "-s", "-j", "qdisc", "show", "dev", d], capture_output=True, text=True).stdout)[0]["bytes"] for d in ("h1", "d1"))

    def end(self):
        for p in self.held:
            p.kill()
            p.wait()


def ticks(p):
    """The CPU time of a program so far, in s."""
    f = pathlib.Path(f"/proc/{p.pid}/stat").read_text().rsplit(")", 1)[1].split()
    return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")


def lossy(a):
    """The line without Road: real TCP through a router that loses packets and delays each by the same time, both ways."""
    if not a.net:
        return print("the sound with real lost packets: not run (no --net)")
    airs = []
    if a.ears:
        import wave
        import ears
        work = pathlib.Path(a.ears)
        for f in sorted(ears.LIB.glob("test/wav/20m_busy/*.wav"))[:4]:
            with wave.open(str(f)) as w:
                airs.append(w.readframes(w.getnframes()))
        was = [ears.ft8(work, x) for x in airs]
    net = Net()
    for ms, loss in [x for x in ((0, 0), (20, 0), (20, 1), (20, 5), (20, 10), (300, 0), (300, 1)) if not a.line or a.line == f"{x[0]},{x[1]}"]:
        with Row(f"the sound at {ms} ms each way, {loss} % lost", a, bind="0.0.0.0") as r:
            net.line(ms, loss)
            code = r.home.do("code")
            c = r.talk(code)                    # paired at home first, then away
            r.ok(bool(c.radio()) and c.end() == 0, "paired near")
            c = Talk(a.connector, str(r.folder / "far"), {"road": HOME, "address": f"10.9.1.1:{r.home.port}", "code": code}, inside=net.far)
            r.talks.append(c)
            r.ok(bool(c.radio(seconds=20)), "the paired device gets in from another network")
            time.sleep(2)
            time.sleep(3)
            cpu, b0, t0 = [ticks(r.home.p), ticks(c.p)], net.bytes(), time.monotonic()
            time.sleep(10)
            idle = (net.bytes() - b0) / (time.monotonic() - t0)
            still = [(ticks(p) - x) / (time.monotonic() - t0) for p, x in zip((r.home.p, c.p), cpu)]
            c.ask(20, type="want", list=["sound"])
            time.sleep(5)
            cpu, b0, t0 = [ticks(r.home.p), ticks(c.p)], net.bytes(), time.monotonic()
            time.sleep(a.seconds)
            busy = [(ticks(p) - x) / (time.monotonic() - t0) for p, x in zip((r.home.p, c.p), cpu)]
            rate = (net.bytes() - b0) / (time.monotonic() - t0) - idle
            e = Ear(r, c, t0)
            print(f"         {e}")
            print(f"         {rate * 60 / 1000:.0f} kB a minute on the wire, both ways, {rate * 3600 / 1e6:.0f} MB an hour; "
                  f"CPU s an hour: home {3600 * (busy[0] - still[0]):.0f}, far {3600 * (busy[1] - still[1]):.0f}")
            r.ok(e.late and max(e.late) < 1.1 + ms / 1000, "never more than a second behind the line")
            r.ok(e.silent < 0.01 or loss, "no hole without a loss")
            if airs:
                kept = 0
                for x, w in zip(airs, was):
                    r.radio.pcm, r.radio.at = x + bytes(480 * 100), 0
                    t0 = time.monotonic()
                    time.sleep(len(x) / 24000 + 1.5)
                    kept += len(ears.ft8(work, b"".join(p.tobytes() for p in Ear(r, c, t0).pcm)[:360_000]) & w)
                print(f"         FT8: {kept} of {sum(map(len, was))} messages read from the far sound", flush=True)
    net.end()


def apart(a):
    """The rule about pairing (near.rs) in a finished connector and in the home end, on cards that aren't hardware."""
    if not a.net:
        return print("pairing from another network: not run (no --net)")
    with subprocess.Popen(["unshare", "-n", "cat"], stdin=subprocess.PIPE) as held, Row("pairing from another network", a, bind="0.0.0.0") as r:
        me = os.readlink("/proc/self/ns/net")
        soon(lambda: os.readlink(f"/proc/{held.pid}/ns/net") != me)
        far = ["nsenter", "-t", str(held.pid), "-n"]
        for w in (["ip", "link", "add", "p0", "type", "veth", "peer", "name", "p1", "netns", str(held.pid)], ["ip", "addr", "add", "10.9.3.1/24", "dev", "p0"],
                  [*far, "ip", "addr", "add", "10.9.3.2/24", "dev", "p1"], ["ip", "link", "set", "p0", "up"], [*far, "ip", "link", "set", "p1", "up"]):
            subprocess.run(w, check=True)
        code, at = r.home.do("code"), f"10.9.3.1:{r.home.port}"
        c = Talk(a.connector, str(r.folder / "far"), {"road": HOME, "address": at, "code": code}, inside=far)
        r.talks.append(c)
        r.ok(c.radio(False)["why"].startswith("Both devices have to be on the same home network to pair.") and c.p.wait(5) == 0, "the device says what to do, and doesn't try again")
        r.ok(r.home.do("far") == "false" and not (r.folder / "far" / "remote-homes.json").exists(), "it sent nothing, and kept nothing")
        # A device that doesn't look first: a key of its own, straight to TLS.
        key, cert = str(r.folder / "k.pem"), str(r.folder / "c.pem")
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-subj", "/CN=x", "-keyout", key, "-out", cert], check=True, capture_output=True)
        ask = f"sleep 2 | openssl s_client -connect {{}} -tls1_3 -cert {cert} -key {key}"
        p = subprocess.run([*far, "sh", "-c", ask.format(at)], capture_output=True, text=True, timeout=30)
        r.ok("alert" in p.stderr and r.home.do("far") == "true", "the home end refuses one that asks all the same, and says so")
        p = subprocess.run(["sh", "-c", ask.format(f"127.0.0.1:{r.home.port}")], capture_output=True, text=True, timeout=30)
        r.ok("alert" not in p.stderr, "the same key gets through TLS when it is near")
        r.ok(bool(r.talk(code).radio()), "the same code still pairs a device that is near")
        held.kill()


# A program on the radio's cable: it writes what its input says, in hex, a line each.
WRITER = "import os,sys\nf=os.open(sys.argv[1],os.O_RDWR|os.O_NOCTTY)\nfor x in sys.stdin: os.write(f,bytes.fromhex(x))"


def rules(a):
    """The simulated radio ends a sending as the firmware does: the firmware's own numbers, and the port let go."""
    with Row("the simulated radio's rules", a, home=False) as r:
        top = HERE.parents[2] / "firmware"
        for file, name, ours in (("oproto/oproto.h", "OPROTO_PTT_TIMEOUT_MS", sim_radio.LAPSE), ("rtsrule/rtsrule.h", "RTSRULE_IDLE_MS", sim_radio.SILENT)):
            n = re.findall(rf"^#define {name}\s+(\d+)u", (top / file).read_text(), re.M)
            r.ok(n == [str(round(ours * 1000))], f"{name} in the firmware is {n}, here {ours} s")

        def program():
            p = subprocess.Popen([sys.executable, "-c", WRITER, r.radio.port], stdin=subprocess.PIPE, text=True)

            def put(kind, payload):
                p.stdin.write(sim_radio.frame(kind, 1, payload).hex() + "\n")
                p.stdin.flush()
            put(sim_radio.HELLO, bytes([1, 6, 0, 4, 0]))
            put(sim_radio.CONTROL, b"\1")
            put(sim_radio.PTT, b"\1")
            return p, put, r.ok(soon(lambda: r.radio.keyed and r.radio.control), "a program keys it")

        p, put, _ = program()
        t0 = r.radio.last_ptt
        while r.radio.keyed and time.monotonic() < t0 + 3:
            time.sleep(0.2)
            put(sim_radio.PING, b"")
        t, by = r.radio.offs[-1]
        r.ok(by == "repeats" and 1 <= t - t0 < 1.1, f"no PTT on any more, though pings come: off by \"{by}\" after {t - t0:.2f} s")
        while r.radio.open and time.monotonic() < t0 + 12:
            time.sleep(0.01)
        r.ok(5 <= time.monotonic() - r.radio.heard < 5.1, f"nothing comes: the session is over after {time.monotonic() - r.radio.heard:.2f} s")
        p.kill()
        for on, want, least, most in ((True, "port", 0, 0.1), (False, "repeats", 0.8, 1.1)):
            r.radio.hang_up(on)
            p, _, _ = program()
            t0 = time.monotonic()
            p.kill()
            soon(lambda: not r.radio.keyed)
            t, by = r.radio.offs[-1]
            r.ok(by == want and least <= t - t0 < most, f"the program is killed, and DTR {'falls' if on else 'stays, as after Hamlib'}: off by \"{by}\" after {t - t0:.2f} s")
        r.radio.hang_up(True)
        soon(lambda: not r.radio.open, 6)       # DTR stayed, so the last session runs on for its 5 s
        r.radio.order("ptt 1")
        p, put, _ = program()
        p.kill()
        time.sleep(1.5)
        r.ok(r.radio.keyed and not r.radio.open, "a hand on the radio's own key: it goes on when the program is gone")


def everybody(pid):
    """That program and all it started, the first one last."""
    out = []
    for f in pathlib.Path(f"/proc/{pid}/task").glob("*/children"):
        for child in f.read_text().split():
            out += everybody(int(child))
    return [*out, pid]


def over(r, how, t0, by, most):
    """What ended the sending, and when."""
    soon(lambda: not r.radio.keyed)
    if not r.radio.offs:
        return r.ok(False, f"{how}: " + ("it still sends" if r.radio.keyed else "nothing was sent, so nothing ended"))
    t, was = r.radio.offs[-1]
    r.ok(not r.radio.keyed and was == by and t - t0 < most, f"{how}: off by \"{was}\" after {t - t0:.2f} s")


def ends(a):
    """All the ways the connector can end while it sends, and what ends the sending. A logout is SIGTERM to every program at
    once, and when memory runs out all of them are killed at once."""
    with Row("how the connector ends while it sends, on the cable", a, home=False) as r:
        for how, sig, by, most, code in (("its input ends", None, "asked", 0.5, 0), ("killed", signal.SIGKILL, "port", 0.2, -9),
                                         ("logout", signal.SIGTERM, "asked", 0.5, 143), ("out of memory", signal.SIGKILL, "port", 0.2, -9),
                                         ("killed, on a port that Hamlib had used before", signal.SIGKILL, "repeats", 1.1, -9)):
            r.radio.offs.clear()
            r.radio.hang_up("Hamlib" not in how)
            c = r.talk()
            c.radio()
            got = c.ask(type="send", press=1, on=True) or {"type": "no answer"}
            on, why = got["type"] == "done", got.get("why", got["type"])
            for _ in range(3):
                time.sleep(0.25)
                c.say(type="send", press=1, on=True)
            all_of_it = everybody(c.p.pid)
            r.ok(on and r.radio.keyed and not r.radio.offs and len(all_of_it) == 1, f"it sends ({why}), and has started {len(all_of_it) - 1} other programs")
            t0 = time.monotonic()
            if sig is None:
                c.p.stdin.close()
            else:
                for pid in all_of_it:
                    os.kill(pid, sig)
            over(r, how, t0, by, most)
            try:
                got = c.p.wait(4)
            except subprocess.TimeoutExpired:
                got = None
            r.ok(got == code, f"it ended with {got} after {time.monotonic() - t0:.2f} s")
        r.radio.hang_up(True)
        c = r.talk()
        r.ok(bool(c.radio()) and not c.state()["sending"], "started again, it finds the radio quiet")
        t0 = time.monotonic()
        c.p.send_signal(signal.SIGTERM)
        r.ok(c.p.wait(4) == 143, f"SIGTERM with nothing sent: it ends after {time.monotonic() - t0:.2f} s")


def home_ends(a):
    """The same for the home app without its window, on the radio's cable, keyed by its own page."""
    for how, sig, by, most in (("the page is gone, the app isn't", "loose", "asked", 1.4), ("the window closes", "quit", "asked", 0.5), ("killed", signal.SIGKILL, "port", 0.2),
                               ("logout", signal.SIGTERM, "port", 0.2), ("out of memory", signal.SIGKILL, "port", 0.2)):
        with Row(f"how the home app ends while its page sends: {how}", a) as r:
            # The app and the radio both end a key-up 1 s after its last repeat, and either may be first. Here the radio waits
            # longer, so that it is the app that does it; the radio's own second is in "rules"
            r.radio.lapse = 3.0 if sig == "loose" else sim_radio.LAPSE
            r.home.do("page")
            r.home.do("hold")
            time.sleep(1.3)
            all_of_it = everybody(r.home.p.pid)
            r.ok(r.radio.keyed and not r.radio.offs and len(all_of_it) == 1, f"it sends, and has started {len(all_of_it) - 1} other programs")
            t0 = time.monotonic()
            if isinstance(sig, str):
                r.home.p.stdin.write(sig + "\n")
                r.home.p.stdin.flush()
            else:
                for pid in all_of_it:
                    os.kill(pid, sig)
            over(r, how, t0, by, most)


def checker(a):
    if not a.check:
        return print("check.py: not run (no --check)")
    for name, home, words in (("check.py over the line", True, []), ("check.py over the line, listening only", True, ["--listen-only"]),
                              ("check.py on the cable, sending", False, ["--send"]), ("check.py on the cable, listening only", False, ["--listen-only"])):
        with Row(name, a, delay=0.05, home=home) as r:
            f = r.folder / "connector"
            f.mkdir()
            about = json.loads((HERE.parent / "connector.json").read_text())
            about["run"] = [str(pathlib.Path(a.connector).resolve())]
            (f / "connector.json").write_text(json.dumps(about))
            shutil.copytree(HERE.parents[2] / "web", f / "page", ignore=shutil.ignore_patterns("test"))     # as pack.sh does
            keep = {}
            if home:
                keep = {"road": HOME, "address": f"127.0.0.1:{r.road.port}", "code": r.home.do("code")}
                # check.py starts the program several times, each time with the same settings
                threading.Thread(target=lambda: [time.sleep(0.2) or r.home.do("tune") for _ in range(20)], daemon=True).start()
            else:
                keep = {"road": CABLE, "port": r.radio.port}
            p = subprocess.run([sys.executable, a.check, str(f), *words, *(x for k, v in keep.items() for x in ("--set", f"{k}={v}"))],
                               capture_output=True, text=True, timeout=400)
            for line in p.stdout.splitlines():
                if not line.strip().startswith("ok") and (a.verbose or "WRONG" in line.upper()):
                    print("    " + line)
            r.ok(p.returncode == 0, f"answer {p.returncode}: {(p.stdout.splitlines() or [p.stderr[-300:]])[-1]}")


def first_press(a):
    """A press that comes as soon as the connector names the radio, on a radio that takes 60 ms over each frame."""
    with Row("the first press, at once", a, home=False) as r:
        r.radio.pace = 0.06
        c = r.talk()
        c.radio()
        got = c.ask(type="send", press=1, on=True) or {"type": "no answer"}
        r.ok(got["type"] == "done" and bool(r.sent(sim_radio.PTT)), f"it sends ({got.get('why', got['type'])})")
        c.say(type="send", press=1, on=False)
        r.ok(soon(lambda: r.radio.offs and not r.radio.keyed), "and stops")
        c.end()
        r.radio.mute.add(sim_radio.CONTROL)
        r.radio.log.clear()
        c = r.talk()
        c.radio()
        got = c.ask(type="send", press=1, on=True) or {"type": "no answer"}
        r.ok("has not said yet" in got.get("why", "") and not any(p[0] for p in r.sent(sim_radio.PTT)), f"no answer about control: {got.get('why', got['type'])}")


def by_itself(a):
    """The radio ends a sending by itself: its timer, its protection, its own second, or a hand on it. It then takes no PTT on
    before a PTT off. That off must go out with the next press alone, never while a hand sends."""
    def ptts():
        return b"".join(r.sent(sim_radio.PTT))

    def press(n):
        r.radio.log.clear()
        return c.ask(type="send", press=n, on=True) or {"type": "no answer"}

    with Row("the radio ends a sending by itself, and the next press sends", a, home=False) as r:
        r.radio.lapse = 0.7                     # so that the radio's second is over before the connector's
        c = r.talk()
        c.radio()
        ended = False
        for n, (how, by) in enumerate((("trip", "radio"), ("trip", "radio"), ("trip state", "radio"), ("", "repeats"), ("", "repeats"), ("let go", "asked"), ("let go", "asked")), 1):
            got = press(n)
            r.ok(got["type"] == "done" and r.radio.keyed and ptts() == (b"\0\1" if ended else b"\1"),
                 f"press {n} sends ({got.get('why', got['type'])}), {'a PTT off before it' if ended else 'and no PTT off before it'}: {ptts().hex()}")
            ended = how != "let go"
            r.radio.log.clear()
            if ended:
                if how:
                    r.radio.order(how)
                soon(lambda: not r.radio.keyed)
                time.sleep(0.3)                 # the finger is still down: nothing goes out for that
                c.say(type="send", press=n, on=False)
                time.sleep(0.1)
                r.ok(b"\0" not in ptts(), "no PTT off goes out by itself")
            else:
                c.say(type="send", press=n, on=False)
            r.ok(soon(lambda: not r.radio.keyed and c.state()["sending"] is False) and bool(r.radio.offs) and r.radio.offs[-1][1] == by, f"it ends by \"{by}\", and the connector says so")
            time.sleep(0.2)
    with Row("a hand on the radio takes over from the link", a, home=False) as r:
        c = r.talk()
        c.radio()
        r.ok(press(1)["type"] == "done" and r.radio.keyed, "press 1 sends")
        r.radio.order("ptt 1")
        for _ in range(3):                      # the finger's repeats go on
            time.sleep(0.2)
            c.say(type="send", press=1, on=True)
        c.say(type="send", press=1, on=False)
        r.ok(soon(lambda: c.state().get("by") == "the radio itself") and c.state()["sending"], "the state says that the radio itself sends")
        no = press(2)
        c.say(type="send", press=2, on=False)
        time.sleep(1.2)
        r.ok(no["type"] == "refused" and r.radio.keyed and not ptts() and r.radio.offs[-1][1] == "hand" and len(r.radio.offs) == 1, f"the hand sends on: no PTT reached the radio ({no.get('why')})")
        r.radio.order("ptt 0")
        soon(lambda: c.state()["sending"] is False)
        no = press(3)
        r.ok(no["type"] == "refused" and "control" in no["why"] and not r.radio.keyed and not ptts(), f"after it control is asked for again: {no.get('why')}")
        time.sleep(0.2)
        yes = press(4)
        r.ok(yes["type"] == "done" and r.radio.keyed and ptts() == b"\0\1", f"and the next press sends ({yes.get('why', yes['type'])})")
        t0 = time.monotonic()
        yes = c.ask(type="stop") or {"type": "no answer"}
        r.ok(yes["type"] == "done" and soon(lambda: not r.radio.keyed, 0.5), f"Stop ends it, after {time.monotonic() - t0:.2f} s")
        r.radio.order("take")
        time.sleep(0.2)
        no = press(5)
        time.sleep(0.2)
        r.ok(no["type"] == "refused" and "control" in no["why"] and not ptts(), f"control taken back with nothing sent: {no.get('why')}")
        yes = press(6)
        r.ok(yes["type"] == "done" and r.radio.keyed and ptts() == b"\0\1", f"and the next press sends ({yes.get('why', yes['type'])})")


class Page:
    """Our own page as Dashboard holds it: window.radioPage at one end, the connector's `page` messages at the other."""

    def __init__(self, c):
        self.c, self.seq, self.since, self.asleep = c, 0, time.monotonic(), False
        self.press, self.down = 0, False         # the last touch in the page, which Dashboard tells with every message
        threading.Thread(target=self.tell, daemon=True).start()

    def tell(self):
        """As link.js does: how much it has got since the last {"up"}. Not while it is `asleep`."""
        told, beats = 0, 0
        while self.c.p.poll() is None:
            time.sleep(0.05)
            n = 0
            with self.c.cond:
                asked = sum(m["type"] == "page" and isinstance(m["data"], dict) and bool(m["data"].get("beat")) for _, m in self.c.got)
                for _, m in reversed(self.c.got):
                    if m["type"] == "page" and isinstance(m["data"], dict) and m["data"].get("up"):
                        break
                    if m["type"] == "page" and isinstance(m["data"], str):
                        n += len(m["data"])
            if (n != told or asked != beats) and not self.asleep:
                told, beats = n, asked
                try:
                    self.c.say(type="page", data={"got": n})
                except (OSError, ValueError):       # the connector ended meanwhile
                    return

    def frames(self, since=None):
        """(time, kind, number, payload) of every frame that came, in order. A message holds whole frames only."""
        out = []
        with self.c.cond:
            got = [(t, m["data"]) for t, m in self.c.got if m["type"] == "page" and t >= (self.since if since is None else since)]
        for t, d in got:
            if not isinstance(d, str):
                continue
            b = base64.b64decode(d, validate=True)
            while b:
                n = int.from_bytes(b[2:4], "little")
                if b[:2] != b"\xc3\x5a" or len(b) < n + 8 or sim_radio.crc(b[2:6 + n]) != int.from_bytes(b[6 + n:8 + n], "little"):
                    raise RuntimeError("a page message that isn't whole frames")
                out.append((t, b[4], b[5], b[6:6 + n]))
                b = b[8 + n:]
        return out

    def words(self, since=None):
        with self.c.cond:
            return [m["data"] for t, m in self.c.got if m["type"] == "page" and isinstance(m["data"], dict) and t >= (self.since if since is None else since)]

    def send(self, kind, payload=b""):
        self.seq = (self.seq + 1) & 0xFF
        self.c.say(type="page", data=base64.b64encode(sim_radio.frame(kind, self.seq, payload)).decode(), press=self.press, down=self.down)
        return self.seq

    def ask(self, kind, payload=b"", seconds=5):
        """The answer: (kind, payload), or None."""
        t0 = time.monotonic()
        seq = self.send(kind, payload)
        got = []
        soon(lambda: got.extend(f for f in self.frames(t0) if f[2] == seq and f[1] not in STREAMS) or got, seconds)
        return (got[0][1], got[0][3]) if got else None

    def open(self, seconds=8):
        """As link.js does it: {"open"} until the connector says that there is a radio, then HELLO."""
        t0 = time.monotonic()

        def up():
            self.c.say(type="page", data={"open": True, "shown": True})
            return soon(lambda: any(w.get("up") for w in self.words(t0)), 0.5)
        if not soon(up, seconds):
            return None
        a = self.ask(sim_radio.HELLO, bytes([1, 6, 0, 4, 1]) + b"p")
        return a[1] if a and a[0] == sim_radio.ACK else None

    def want(self, *streams):
        return all((self.ask(sim_radio.SUBSCRIBE, struct.pack("<BBH", *s)) or (0,))[0] == sim_radio.SUBSCRIBED for s in streams)


S, R = struct, sim_radio
STREAMS = {R.AUDIO, R.IQ, R.SPECTRUM, R.METERS, R.TEXT}     # these carry the radio's own numbers
# What the page asks for on its Radio page: state, meters, spectrum and text; the sound; and the I/Q
VIEW, SOUND, FINE = [(1, 10, 0), (2, 5, 0), (3, 20, 512), (4, 1, 0)], (5, 1, 0), (7, 1, 0)


def tunes(r, p, hz, mode):
    a = p.ask(R.STATE_SET, S.pack("<BIB", 5, hz, mode))
    r.ok(a and a[0] == R.STATE and S.unpack_from("<I", a[1])[0] == hz and a[1][8] == mode and (r.radio.hz, r.radio.mode) == (hz, mode), f"it tunes the radio to {hz} Hz and sets the mode" + ("" if a and a[0] == R.STATE else f": {a and (a[0], a[1][:8])}"))


def rates(p, seconds=4.0):
    """Frames and bytes a second by kind, and the bytes a second of the lines as Dashboard reads them."""
    t0 = time.monotonic()
    time.sleep(seconds)
    n, size = {}, {}
    for t, kind, _, b in p.frames(t0):
        if t >= t0 + seconds:
            break
        n[kind], size[kind] = n.get(kind, 0) + 1, size.get(kind, 0) + len(b) + 8
    with p.c.cond:
        lines = sum(len(json.dumps(m)) for t, m in p.c.got if t0 <= t < t0 + seconds and m["type"] == "page")
    return {k: v / seconds for k, v in n.items()}, {k: v / seconds for k, v in size.items()}, lines / seconds


def page(a):
    """Our own page: the same on both roads, with Dashboard's own streams beside it."""
    for home in (False, True):
        where = "over the line" if home else "on the cable"
        with Row(f"our own page, {where}", a, home=home) as r:
            r.radio.caps, r.radio.caps2 = R.CAPS | 1 << 13 | 1 << 19, 1 << 9
            c = r.paired() if home else r.talk()
            c.radio()
            p = Page(c)
            ack = p.open()
            r.ok(bool(ack), "it connects by itself")
            caps, caps2 = S.unpack_from("<I", ack, 6)[0], S.unpack_from("<I", ack, 12 + ack[11])[0]
            r.ok(bool(caps & 1 << 2) != home and not caps & 1 << 19 and caps & 1 << 13 and caps2 == (0 if home else 1 << 9), f"it is offered {'nothing that sends and no I/Q' if home else 'the PTT and the I/Q'}, and never the encryption keys: {caps:#x} {caps2:#x}")
            r.ok(p.want(*VIEW, SOUND, *([] if home else [FINE])), "the streams are taken")
            tunes(r, p, 7_076_000, 0)
            time.sleep(1.5)
            row = r.radio.row
            n, size, line = rates(p)
            row = (r.radio.row - row) / 4       # against what the radio sent: on a busy computer it is late itself
            r.ok(row > 1 and n.get(R.SPECTRUM, 0) > 0.8 * row - 1 and 45 < n.get(R.AUDIO, 0) < 55 and n.get(R.METERS, 0) > 3 and (home or n.get(R.IQ, 0) > 200),
                 "spectrum, sound" + ("" if home else ", I/Q") + " and meters come: " + ", ".join(f"0x{k:02X} {v:.0f}/s {size[k]:.0f} B/s" for k, v in sorted(n.items())) + f"; as lines {line:.0f} B/s")
            c.ask(type="want", list=["meter", {"stream": "spectrum", "points": 256, "per_second": 4}, "sound"])
            t0 = time.monotonic()
            time.sleep(2)
            r.ok(all(c.wait(lambda m, k=k: m["type"] == k, 3, t0) for k in ("meter", "spectrum", "sound")), "Dashboard's own page has its streams beside it")
            c.ask(type="want", list=[])
            row = r.radio.row
            n, _, _ = rates(p, 2.0)
            row = (r.radio.row - row) / 2
            r.ok(row > 1 and n.get(R.SPECTRUM, 0) > 0.8 * row - 1 and n.get(R.AUDIO, 0) > 45, "and stopping those takes none from ours")
            t0 = time.monotonic()
            r.radio.order("decode CQ TEST AA00")
            r.ok(soon(lambda: any(k == R.FT8_LIST and b.endswith(b"CQ TEST AA00") for _, k, _, b in p.frames(t0)), 3), "a decoded FT8 line comes")
            p.asleep = True                     # a page that falls behind: its web view takes the messages and does nothing
            t0 = time.monotonic()
            soon(lambda: False, 6 if home else 3)
            n, _, line = rates(p, 1.5)
            a_ = p.ask(R.STATE_GET)
            r.ok((home or not n.get(R.IQ)) and (home or n.get(R.AUDIO, 0) > 40) and a_ and a_[0] == R.STATE, f"a page that falls behind: {line:.0f} B/s of it are left, sound {n.get(R.AUDIO, 0):.0f}/s, pictures {n.get(R.IQ, 0) + n.get(R.SPECTRUM, 0):.0f}/s, and it is still answered")
            p.asleep = False
            r.ok(soon(lambda t0=time.monotonic(): any(k == R.SPECTRUM for _, k, _, _ in p.frames(t0)), 3), "awake again: the pictures are back")
            for word in ({"shown": False}, None):
                c.say(type="page", data=word) if word else c.say(type="page", shown=False)
                time.sleep(0.7)
                n, _, line = rates(p, 1.5)
                r.ok(not set(n) & {R.SPECTRUM, R.AUDIO, R.METERS, R.IQ, R.TEXT} and not any(v[0] for k, v in r.radio.streams.items() if k != 1), f"not shown ({'the page' if word else 'Dashboard'} says so): no stream runs, {line:.0f} B/s")
                c.say(type="page", data={"shown": True}) if word else c.say(type="page", shown=True)
                r.ok(soon(lambda t0=time.monotonic(): any(k == R.SPECTRUM for _, k, _, _ in p.frames(t0)), 3), "shown again: they are back")
            c.p.kill()
            c.p.wait()
            c = r.talk()
            c.radio()
            p = Page(c)
            p.send(R.PING, bytes(4))
            r.ok(soon(lambda: any(w.get("up") is False for w in p.words()), 2), "a new connector says at the page's next frame that it is new")
            r.ok(bool(p.open()) and p.want(*VIEW), "and the page is back")
            tunes(r, p, 14_074_000, 1)
            if home:
                t0 = time.monotonic()
                r.road.cut()
                r.ok(soon(lambda: any(w.get("up") is False and w["why"] for w in p.words(t0)), 12), "the line broke: the page hears why: " + (p.words(t0) or [{}])[0].get("why", ""))
                r.ok(bool(p.open(40)) and p.want(*VIEW), f"and is back {time.monotonic() - t0:.0f} s after the cut")
                tunes(r, p, 7_074_000, 1)
                r.home.do("listen")
                a_ = p.ask(R.STATE_SET, S.pack("<BI", 1, 7_075_000))
                r.ok(a_ and a_[0] == R.ERROR and a_[1][0] == 15 and a_[1][3] == 3, f"a device that may only listen is told so: {a_}")
            else:
                t0 = time.monotonic()
                r.radio.order("pull")
                r.ok(soon(lambda: any(w.get("up") is False and w["why"] == CABLE_GONE for w in p.words(t0)), 6), "the cable is pulled: the page hears it")


def page_whole(a):
    """On the cable the page may what the app's own window may: it has a client of its own at the hub."""
    with Row("what our page may do on the cable", a, home=False) as r:
        r.radio.caps = r.radio.caps2 = 0xFFFFFFFF
        c = r.talk()
        c.radio()
        p = Page(c)
        ack = p.open()
        r.ok(ack and ack[10] == 2 and any(w.get("whole") for w in p.words()), "it is connected, with control, and told that it has the whole radio")
        one, two = S.unpack_from("<I", ack, 6)[0], S.unpack_from("<I", ack, 12 + ack[11])[0]
        r.ok(one == 0xFFFFFFFF & ~0x80000 and two == 0xFFFFFFFF, f"all is offered but the encryption keys ({one:#x}, {two:#x})")
        seq = p.send(R.MENU_READ, S.pack("<HH", 4096, 3))
        r.ok(soon(lambda: [k for _, k, q, _ in p.frames() if q == seq] == [R.MENU_ITEM] * 3 + [R.MENU_END]), "an answer of several frames comes whole, under the page's own number")
        was = R.ROWS[4154][0]
        got = p.ask(R.SET_VALUE, S.pack("<Hi", 4154, 7 if was != 7 else 8))
        r.ok(got and got[0] == R.SETTING and soon(lambda: c.state()["controls"]["volume"] == R.ROWS[4154][0] != was), "a setting changes, and Dashboard's Radio page shows it")
        tunes(r, p, 14_074_000, 1)
        r.ok(soon(lambda: c.state()["hz"] == 14_074_000 and c.state().get("moved_by") == "dashboard"), "a move of the page's is told as Dashboard's, not as the radio's knob")
        r.ok(p.want((6, 1, 0)) and soon(lambda: any(k == R.SUBSCRIBE and b[0] == 6 for _, k, b in r.radio.log)), "it may ask for the radio's GPS")
        for item in STARTS:
            got = p.ask(R.SET_VALUE, S.pack("<Hi", item, 1))
            r.ok(got and got[0] == R.SETTING and R.ROWS[item][0] == 1, f"the row {item}, which makes the radio send by itself, is turned on")
        tunes(r, p, 14_076_000, 5)
        r.ok(c.ask(type="tune", hz=14_077_000, mode="CW")["type"] == "done", "with all of them on the page tunes, and Dashboard too")
        for item in STARTS:
            p.ask(R.SET_VALUE, S.pack("<Hi", item, 0))
        yes = c.ask(type="send", press=1, on=True)
        r.ok(yes["type"] == "done" and r.radio.keyed, "Dashboard's Hold to talk sends")
        got = p.ask(R.SET_VALUE, S.pack("<Hi", 4154, was)), p.ask(R.MENU_READ, S.pack("<HH", 4096, 1))
        r.ok(got[0] and got[0][0] == R.SETTING and got[1] and got[1][0] == R.MENU_ITEM, "while it sends the page reads and changes, and the radio has the word")
        p.press, p.down = 1, True
        got = p.ask(R.PTT, b"\1")
        p.down = False
        r.ok(got and got[0] == R.ERROR and got[1][0] == 7, "a second key-up, from the page, is refused")
        c.ask(type="send", press=1, on=False)
        r.ok(soon(lambda: not r.radio.keyed), "it ends at the lift")
        p.down = True
        p.send(R.PTT, b"\1")
        r.ok(not soon(lambda: r.radio.keyed, 1), "and the touch that was refused keys nothing after it")
        p.down = False
        at = time.monotonic()
        p.send(R.BYE)
        r.ok(p.open() and not any(k in (R.HELLO, R.BYE) for t, k, _ in r.radio.log if t > at), "the page leaves and comes back without ending the radio's session")
        r.ok(c.ask(type="tune", hz=7_074_000, mode="USB")["type"] == "done", "and Dashboard still tunes")


def page_stops(a):
    """A Stop goes out whether or not the radio is known to send: between two slots, or in a beacon's pause, it says that it
    doesn't. From Dashboard and from the page, on the cable and from away."""
    for home in (False, True):
        with Row("a Stop between two sends, " + ("from away" if home else "on the cable"), a, home=home) as r:
            r.radio.caps = r.radio.caps2 = 0xFFFFFFFF
            c = r.paired() if home else r.talk()
            c.radio()
            p = Page(c)
            r.ok(bool(p.open()), "it is connected")
            r.radio.say(0x97, b"\1" + bytes(30))                     # an FT8 sequence runs, and its slot is over
            time.sleep(0.3)
            r.ok(not c.state()["sending"], "the radio doesn't send now")
            beacon = sim_radio.ROWS[16928]
            beacon[0] = 5
            for who, press in (("Dashboard's", lambda: c.ask(type="stop")), ("the page's", lambda: p.send(R.PTT, b"\0"))):
                mark = len(r.radio.log)
                press()
                heard = lambda: {(k, b[:1]) for _, k, b in list(r.radio.log)[mark:]}
                r.ok(soon(lambda: who != "Dashboard's" and not home and (R.PTT, b"\0") in heard() or {(R.PTT, b"\0"), (0x96, b"\0")} <= heard()), f"{who} Stop ends the sequence at the radio ({sorted(heard())})")
                if who == "Dashboard's":
                    said = lambda: [m["text"] for _, m in list(c.got) if m["type"] == "note" and "beacon" in m["text"]]
                    time.sleep(0.3)
                    r.ok(beacon[0] == 5 and not said(), "the APRS beacon stays as it was, as nothing was sent: Dashboard says stop before the computer sleeps too")
                r.radio.say(0x97, b"\1" + bytes(30))
                time.sleep(0.3)
            if not home:
                r.radio.sends, r.radio.going = True, 0x51
                r.radio.key(True)
                r.ok(soon(lambda: c.state()["sending"]) and beacon[0] == 5, "the beacon itself sends")
                c.ask(type="stop")
                r.ok(soon(lambda: not r.radio.keyed and beacon[0] == 0 and said()) and "every 5 minutes" in said()[0], f"Dashboard's Stop ends it and turns the APRS beacon off, and says so: {said()}")
            beacon[0] = 0


TAPS = {"FT8": (0x96, b"\1\0\0\0CQ"), "JS8": (0x9E, b"\1\0\0HI"), "a picture": (0xB1, b"\1\1"), "WSPR": (0xDA, b"\1" + bytes(6)), "TUNE": (0xD7, b"\1"), "a CW text": (0x51, b"\1\1CQ"),
        "RTTY or PSK": (0x51, b"\3\1CQ"), "Olivia": (0x51, b"\4\1CQ"), "Hell": (0x51, b"\5\1CQ")}


def sender(r, **settings):
    r.radio.caps = r.radio.caps2 = 0xFFFFFFFF
    r.radio.sends = True
    c = r.talk(**settings)
    c.radio()
    p = Page(c)
    r.ok(bool(p.open()), "it is connected")
    return c, p


def off(r, least, most, t0, what):
    ok = soon(lambda: not r.radio.keyed, most + 2)
    t = r.radio.offs[-1][0] - t0 if ok and r.radio.offs else 99
    r.ok(ok and least <= t <= most, f"{what}: off after {t:.2f} s")
    r.radio.going = None


def page_taps(a):
    """What a tap in our page starts, each kind: it sends, and it ends with its own stop, with Dashboard's Stop, 3 s after the
    last word from Dashboard, and with the page, Dashboard, the connector or the cable."""
    with Row("what a tap in our page starts", a, home=False) as r:
        c, p = sender(r)
        for name, (kind, body) in TAPS.items():
            stop = bytes([body[0], 2]) if kind == 0x51 else b"\0" * 7
            for how in ("its own stop", "Dashboard's Stop", "the page gone", "Dashboard silent"):
                p.send(kind, body)                                  # by Enter: no touch goes with it
                r.ok(soon(lambda: r.radio.keyed and c.state()["sending"]), f"{name} sends")
                r.ok(c.state().get("by") == "this screen", "by this screen")
                if how != "Dashboard silent":
                    time.sleep(0.2)
                t0 = time.monotonic()
                if how == "its own stop":
                    p.send(kind, stop)
                elif how == "Dashboard's Stop":
                    c.ask(type="stop")
                elif how == "the page gone":
                    r.ok(bool(p.open()), "another page opens")
                else:
                    p.asleep = True
                off(r, *((2.8, 4.2) if how == "Dashboard silent" else (0, 0.7)), t0, f"{name}, {how}")
                p.asleep = False
                time.sleep(0.1)
        # words from Dashboard keep it going, without a touch
        p.send(*TAPS["FT8"])
        soon(lambda: r.radio.keyed)
        for _ in range(9):
            c.ask(type="ping")
            time.sleep(0.5)
        r.ok(r.radio.keyed, "while Dashboard's pings come, it goes on")
        c.ask(type="stop")
        soon(lambda: not r.radio.keyed and not c.state()["sending"])
        # a run of the page's is over; then somebody takes the radio's own key
        p.send(*TAPS["FT8"])
        r.ok(soon(lambda: r.radio.keyed and c.state().get("by") == "this screen"), "the page's run is by this screen")
        p.send(0x96, bytes(7))
        r.ok(soon(lambda: not r.radio.keyed and r.radio.going is None and not c.state()["sending"]), "and ends at its own stop")
        r.radio.order("ptt 1")      # a hand: without that the made-up radio ends a key-up that nobody repeats, at once
        r.ok(soon(lambda: c.state()["sending"]) and c.state().get("by") == "the radio itself", f"a hand on the radio's key after it is not: {c.state().get('by')}")
        r.radio.order("ptt 0")
        soon(lambda: not c.state()["sending"])
        # what somebody started at the radio isn't the page's
        r.radio.going = 0x96
        r.radio.key(True)
        p.open()
        p.asleep = True
        time.sleep(3.6)
        r.ok(r.radio.keyed, "what was started at the radio goes on when the page goes and Dashboard is silent")
        p.asleep = False
        c.ask(type="stop")
        r.ok(soon(lambda: not r.radio.keyed), "Dashboard's Stop ends that too")
        # a key of the front panel may have started anything
        p.send(R.KEY, b"\1\0\0")
        r.radio.going = 0x51
        r.radio.key(True)
        time.sleep(0.2)
        p.open()
        r.ok(soon(lambda: not r.radio.keyed), "after a key of the front panel all stops go out with the page")
    for how in ("its input ends", "bye", "SIGTERM", "killed", "the cable"):
        with Row(f"a send of the page's when {how}", a, home=False) as r:
            c, p = sender(r)
            p.send(*TAPS["TUNE"])
            soon(lambda: r.radio.keyed)
            t0 = time.monotonic()
            if how == "its input ends":
                c.p.stdin.close()
            elif how == "bye":
                c.say(type="bye")
            elif how == "the cable":
                r.radio.todo.append(r.radio.unplug)
                r.ok(soon(lambda: c.state().get("sending") is False, 8), "Dashboard hears that it is off")
                continue
            else:
                c.p.send_signal(signal.SIGTERM if how == "SIGTERM" else signal.SIGKILL)
            off(r, 0, 5.5 if how == "killed" else 0.7, t0, how)


def page_held(a):
    """Hold to talk in our page: by a finger or the mouse, which Dashboard tells in the same words, and every way it ends. Nothing
    else starts it: no key of the keyboard, no word of the page's own, no repeat, and no touch twice."""
    with Row("our page's own Hold to talk", a, home=False) as r:
        c, p = sender(r)
        n = [0]
        ons = lambda since: [b for _, k, b in list(r.radio.log)[since:] if k == R.PTT and b[:1] == b"\1"]
        def nothing(what, times=5):
            """The page says over and over that it is held, and no PTT on reaches the radio."""
            mark = len(r.radio.log)
            for _ in range(times):
                c.say(type="page", data={"key": True})      # the word an older page has for a key that went down
                p.send(R.PTT, b"\1")
                time.sleep(0.25)
            r.ok(not ons(mark) and not r.radio.keyed, f"nothing keys: {what}")
        def hold():
            """Keys, repeats as the page and as Dashboard's screen do, and gives what ends the repeats."""
            n[0] += 1
            p.press, p.down = n[0], True
            go = {"page": True, "screen": True}
            press = n[0]
            def repeat():
                while go["page"] or go["screen"]:
                    if go["page"]:
                        p.send(R.PTT, b"\1")
                    if go["screen"]:
                        c.say(type="page", press=press, down=True)
                    time.sleep(0.25)
            threading.Thread(target=repeat, daemon=True).start()
            r.ok(soon(lambda: r.radio.keyed), "it sends")
            time.sleep(1.4)
            r.ok(r.radio.keyed and c.state()["sending"] and c.state().get("by") == "this screen", "and goes on while it is held")
            return go
        def rest(go):
            go["page"] = go["screen"] = False
            time.sleep(0.3)
            p.down = False
            p.send(R.PTT, b"\0")
            time.sleep(0.2)
        nothing("the space bar, before any touch")
        go = hold()
        go["page"] = go["screen"] = False
        time.sleep(0.02)
        t0 = time.monotonic()
        p.send(R.PTT, b"\0")
        off(r, 0, 0.4, t0, "the page's own lift")
        nothing("an off and an on again under the same touch")
        p.down = False
        nothing("the space bar, after a touch")
        for how in ("Dashboard's Stop", "another page of Dashboard's", "the page's repeats end"):
            go = hold()
            t0 = time.monotonic()
            if how == "Dashboard's Stop":
                c.ask(type="stop")
            elif how == "the page's repeats end":
                go["page"] = go["screen"] = False
            else:
                c.say(type="page", shown=False)
            off(r, *((0.6, 1.4) if "repeats" in how else (0, 0.4)), t0, how)
            time.sleep(0.6)
            r.ok(not r.radio.keyed, "and the repeats that still come don't key it again")
            c.say(type="page", shown=True)
            rest(go)
        # The mouse: `press` and `down` as a finger has them. A pointer that left the window with its button down, and a window
        # that isn't drawn any more, have no lift: there the screen's word just ends.
        for how in ("the finger's lift", "the mouse button's lift, outside the window", "another touch", "the screen's word ends: the mouse out of the window"):
            go = hold()
            go["screen"] = False
            time.sleep(0.3)
            t0 = time.monotonic()
            if "lift" in how:
                p.down = False
                c.say(type="page", press=n[0], down=False)
            elif how == "another touch":
                n[0] += 1
                p.press = n[0]
                c.say(type="page", press=n[0], down=True)
            # else the page goes on, and Dashboard puts `down: true` beside what it sends
            off(r, *((0.4, 1.4) if "word" in how else (0, 0.4)), t0, how + ", whatever the page says")
            rest(go)
        # the page stands still, its key-up ends, and one repeat of it comes 2 s late
        for how in ("the finger still down", "the finger lifted", "another page of Dashboard's shown"):
            go = hold()
            go["page"] = go["screen"] = False
            time.sleep(0.02)
            t0 = time.monotonic()
            if how == "the finger lifted":
                p.down = False
                c.say(type="page", press=n[0], down=False)
            elif how == "another page of Dashboard's shown":
                c.say(type="page", shown=False)
            off(r, 0, 1.4, t0, how)
            time.sleep(2)
            t0 = time.monotonic()
            p.send(R.PTT, b"\1")
            r.ok(not soon(lambda: r.radio.keyed, 1), f"a repeat 2 s late doesn't key it again: {how}")
            r.ok(any(k == R.PTT_STATE and b[:1] == b"\0" for _, k, _, b in p.frames(t0)), "and the page is told that it is off")
            n[0] += 1
            p.press, p.down = n[0], True
            c.say(type="page", shown=True, press=n[0], down=True)
            p.send(R.PTT, b"\1")
            r.ok(soon(lambda: r.radio.keyed, 1), "a new touch does")
            p.down = False
            p.send(R.PTT, b"\0")
            r.ok(soon(lambda: not r.radio.keyed), "and ends")
            time.sleep(0.2)
        # the page stands still, a finger comes and goes, and the page wakes and says what it was told: nobody is there any more
        n[0] += 1
        c.say(type="page", press=n[0], down=True)
        time.sleep(0.15)
        c.say(type="page", press=n[0], down=False)
        p.press, p.down = n[0], False
        nothing("a page that wakes after the finger came and went")
        # another page opens under the finger, and a repeat of the one before comes just after
        go = hold()
        t0 = time.monotonic()
        go["page"] = False
        mark = len(r.radio.log)
        c.say(type="page", data={"open": True, "shown": True}, press=n[0], down=True)
        p.send(R.PTT, b"\1")
        off(r, 0, 0.4, t0, "another page opens")
        r.ok(bool(p.open()), "it is connected")
        p.send(R.PTT, b"\1")
        time.sleep(0.5)
        r.ok(not r.radio.keyed and not ons(mark), "and no repeat that comes just after keys it, under the same finger")
        rest(go)
        # the radio ends Dashboard's own Hold to talk: it wants a PTT off before the next PTT on
        press = 50
        def dash():
            nonlocal press
            press += 1
            return c.ask(type="send", press=press, on=True)["type"] == "done" and r.radio.keyed
        def touch():
            n[0] += 1
            p.press, p.down = n[0], True
            mark = len(r.radio.log)
            p.send(R.PTT, b"\1")
            soon(lambda: r.radio.keyed, 0.7)
            time.sleep(0.3)
            return b"".join(b[:1] for _, k, b in list(r.radio.log)[mark:] if k == R.PTT)
        r.ok(dash(), "Dashboard's Hold to talk sends")
        r.radio.order("trip")
        r.ok(soon(lambda: not r.radio.keyed and c.state()["sending"] is False), "and the radio ends it")
        c.say(type="send", press=press, on=False)
        time.sleep(0.2)
        got = touch()
        r.ok(r.radio.keyed and got == b"\0\1", f"the first press in the page sends then: {got.hex()}")
        p.down = False
        p.send(R.PTT, b"\0")
        r.ok(soon(lambda: not r.radio.keyed and c.state()["sending"] is False), "and ends")
        go = hold()
        t0 = time.monotonic()
        r.radio.order("trip")
        off(r, 0, 0.4, t0, "the radio ends the page's own")
        time.sleep(0.6)
        r.ok(not r.radio.keyed, "and the repeats that still come don't key it again")
        rest(go)
        touch()
        r.ok(r.radio.keyed, "the next press does")
        p.down = False
        p.send(R.PTT, b"\0")
        r.ok(soon(lambda: not r.radio.keyed and c.state()["sending"] is False), "and ends")
        r.ok(dash(), "Dashboard's Hold to talk sends again")
        r.radio.order("ptt 1")
        soon(lambda: c.state().get("by") == "the radio itself")
        c.say(type="send", press=press, on=False)
        time.sleep(0.2)
        got = touch()
        r.ok(b"\0" not in got and r.radio.keyed, f"no such PTT off goes out while a hand at the radio sends: {got.hex()}")
        p.down = False
        p.send(R.PTT, b"\0")
        r.radio.order("ptt 0")
        soon(lambda: not r.radio.keyed and c.state()["sending"] is False)
        r.ok((p.ask(R.CONTROL, b"\1") or (0, b"\0"))[1][:1] == b"\2", "the page has control again")
        c.ask(type="send", press=60, on=True)       # turned down: with it Dashboard's own side asks for control again
        c.say(type="send", press=60, on=False)
        time.sleep(0.3)
        # split: it sends where the radio sends
        r.ok("sends_on" not in c.state(), "with no split no other frequency is named")
        r.radio.hz, r.radio.tx = 14_100_000, 14_200_000
        r.radio.state()
        r.ok(soon(lambda: c.state().get("sends_on") == 14_200_000), "with split on the state says where a press goes out")
        go = hold()
        rest(go)
        r.ok(soon(lambda: not r.radio.keyed), "with split on it sends, and ends")
        r.ok(c.ask(type="send", press=99, on=True)["type"] == "done" and r.radio.keyed, "and so does Dashboard's Hold to talk")
        r.ok(any(m["type"] == "note" and "14.200000" in m["text"] and "14.100000" in m["text"] for _, m in list(c.got)), "with a note that names both frequencies")
        p.send(R.PTT, b"\0")
        r.ok(soon(lambda: not r.radio.keyed) and soon(lambda: c.state().get("ended") == "stop"), "the page's red key ends that")
    with Row("the cable out and in again under a finger", a, home=False) as r:
        link = r.folder / "port"
        link.symlink_to(r.radio.port)
        c, p = sender(r, port=str(link))
        p.press, p.down = 1, True
        lift = threading.Event()
        def repeat():
            while not lift.wait(0.25):
                p.send(R.PTT, b"\1")
                c.say(type="page", press=1, down=True)
        threading.Thread(target=repeat, daemon=True).start()
        r.ok(soon(lambda: r.radio.keyed), "it sends")
        t0 = time.monotonic()
        r.radio.todo.append(r.radio.unplug)
        r.ok(bool(c.radio(False, 15, t0)) and not r.radio.keyed, "the cable is out")
        mark, t0 = len(r.radio.log), time.monotonic()
        r.radio.todo.append(lambda: r.radio.plug(link))
        r.ok(bool(c.radio(True, 20, t0)) and bool(p.open()), "it is in again, and the page is back")
        time.sleep(1)
        r.ok(not r.radio.keyed and not [b for _, k, b in list(r.radio.log)[mark:] if k == R.PTT and b[:1] == b"\1"], "the same touch, still told by the page and by Dashboard, keys nothing there")
        lift.set()
        time.sleep(0.3)
        p.press = 2
        p.send(R.PTT, b"\1")
        r.ok(soon(lambda: r.radio.keyed), "a new one does")
        p.down = False
        p.send(R.PTT, b"\0")
        r.ok(soon(lambda: not r.radio.keyed), "and ends")


# hub.rs, STARTS_TX, by hand: CW beacon, APRS beacon, KISS TNC, VOX, PTT by USB RTS
STARTS = (4127, 16928, 16932, 16890, 16793)
# What stays shut on the cable, written down here a second time on purpose: the encryption keys, and what writes the firmware
SHUT = {0xA0, 0xA1, 0xA2} | set(range(0xB6, 0xBD))


def page_rules(a):
    """From away and to listen nothing the page sends can start a sending; nowhere an update, or a word of the keys: every kind of frame, with every first byte that means
    something, and what the radio then heard. It is asked at the radio, so a hole anywhere on the way shows."""
    may = {R.HELLO, R.PING, R.CONTROL, R.STATE_GET, R.STATE_SET, R.SUBSCRIBE, R.SET_GET, R.SET_VALUE, R.BYE, R.PONG, 0x60, 0x63, 0x65}
    for words, home in (((), False), (("--listen-only",), False), ((), True)):
        with Row("what our page may not send, " + ("over the line" if home else "on the cable" + " ".join(("",) + words)), a, home=home) as r:
            r.radio.caps2 = 1 << 9
            whole = not home and not words
            c = r.paired() if home else r.talk(words=words)
            c.radio()
            p = Page(c)
            r.ok(bool(p.open()), "it is connected")
            tunes(r, p, 7_075_000, 1)
            if not home:
                r.ok(p.want(FINE) and soon(lambda: any(k == R.IQ for _, k, _, _ in p.frames())), "the I/Q comes on the cable")
                p.want((7, 0, 0))
            time.sleep(0.3)
            mark = len(r.radio.log)
            for kind in range(256):
                if kind == R.BYE:
                    continue
                for body in (b"", b"\1", b"\2", b"\1\0", bytes([1, 1]) + b"CQ", bytes([4, 1]), bytes([1] * 6), bytes([1] * 12)):
                    p.send(kind, body)
            for item in STARTS + (16553, 16874, 17057, 16822, 17201):     # and HOLDS_TX, LETS_IN
                p.send(R.SET_VALUE, S.pack("<Hi", item, 1))
                p.send(0x85, S.pack("<Hb", item, 1))
            p.send(R.STATE_SET, S.pack("<BI", 2, 7_100_000))            # the transmit frequency, the watts
            p.send(R.STATE_SET, S.pack("<BH", 16, 50))
            p.send(R.STATE_GET)
            r.ok(soon(lambda: any(k == R.STATE and q == p.seq for _, k, q, _ in p.frames()), 60), "it is still answered after all of them")
            time.sleep(0.5)
            log = list(r.radio.log)[mark:]
            bad = [(k, b[:6]) for _, k, b in log if k not in may or (k == R.STATE_SET and (len(b) < 2 or b[0] & 0x32)) or (k == R.SET_VALUE and b[:2] not in (S.pack("<H", 4154), S.pack("<H", 16688)))]
            if whole:
                bad = [(k, b[:6]) for _, k, b in log if k in SHUT]
                came = {k for _, k, _ in log}
                r.ok({0x96, 0x9E, 0xB1, 0xDA, 0xD7, 0x51, R.PTT, R.KEY, 0x62, 0xD2, 0xBD, 0xBF} <= came, "all that sends goes on, and FLASH_READ and UPDATE_GET")
            else:
                r.ok(not {0xBD, 0xBF} & {k for _, k, _ in log}, "FLASH_READ and UPDATE_GET don't")
            bad = [x for x in bad if not (x[0] == R.PTT and x[1] == b"\0")]
            r.ok(not bad and (whole or not r.radio.keyed and not r.radio.offs), f"none reached the radio but what is let on ({len(log)} frames came, not allowed: {sorted({k for k, _ in bad})})")
            if whole:
                for item in STARTS + (16553, 16874, 17057, 16822, 17201):     # they went on: off again, for the next row too
                    p.ask(R.SET_VALUE, S.pack("<Hi", item, 0))
                r.ok(soon(lambda: not c.state()["sending"]) and not r.radio.keyed, "the last PTT on, never repeated, ended by itself")
                tunes(r, p, 7_075_000, 1)
                yes = c.ask(type="send", press=1, on=True)
                r.ok(yes["type"] == "done" and r.radio.keyed, f"Dashboard's own Hold to talk still sends: {yes.get('why')}")
                p.send(R.PTT, b"\0")
                r.ok(soon(lambda: not r.radio.keyed) and soon(lambda: c.state().get("ended") == "stop"), "and the page's Stop ends it")


firm = R.firm
OLD, NEW = firm(200 * 1024, "old-1", 1), firm(400 * 1024, "new-2", 2)
UPDATES = R.UPDATES


class Update:
    """A radio with a flash, the connector and our page, for one row."""

    def __init__(self, r, open_=True, words=(), **settings):
        self.r, self.f = r, R.Flash(r.folder, OLD)
        self.f.link = r.folder / "radio-port"
        self.f.link.symlink_to(r.radio.port)
        os.set_blocking(r.radio.master, False)
        r.radio.caps, r.radio.flash = r.radio.caps | UPDATES, self.f
        self.start(open_, words, **settings)

    def start(self, open_=True, words=(), **settings):
        self.at = time.monotonic()
        self.c = self.r.talk(words=words, port=str(self.f.link), **settings)
        self.p = Page(self.c)
        if open_:
            self.r.ok(bool(self.c.radio()) and bool(self.p.open()), "the radio is there and the page is open")

    def word(self, data, finger=False):
        self.p.press += finger is True
        if finger is True:
            self.c.say(type="page", press=self.p.press, down=True)
        self.c.say(type="page", data=data, press=self.p.press, down=bool(finger))

    def hand(self, image, finger=True, leave_out=False, of=None, **says):
        """The image as the page hands it over, then its start: the first refusal, or None once it began."""
        sha, t0 = hashlib.sha256(of or image).hexdigest(), time.monotonic()
        self.at = t0
        no = lambda: next((w["update"]["why"] for w in self.p.words(t0) if w.get("update", {}).get("end") == "refused"), None)
        self.word({"image": {"size": len(image), "sha256": sha, "model": 6, "release": "new", "stock": False, "erase": False, **says}})
        pieces = [image[i:i + 30_000] for i in range(0, len(image), 30_000)]
        for n, b in enumerate(pieces[:-1] if leave_out else pieces):
            self.word({"piece": n, "data": base64.b64encode(b).decode()})
            if not soon(lambda: no() or any(w.get("piece") == n for w in self.p.words(t0)), 5) or no():
                return no() or "no answer to a piece"
        self.word({"write": sha}, finger)
        self.c.say(type="page", press=self.p.press, down=False)     # and the finger is lifted
        soon(lambda: no() or any(w.get("update", {}).get("step") for w in self.p.words(t0)), 5)
        return no()

    def cut(self, what, at=NEW):
        """Hands a new firmware over, and does `what` once a third of it is written."""
        done = threading.Event()
        self.r.radio.cut_at = (done.set, len(at) // 3)
        no = self.hand(at)
        self.r.ok(no is None and done.wait(30), f"a third of it is written{f': {no}' if no else ''}")
        what()

    def do(self, what):
        """In the radio's own thread."""
        done = threading.Event()
        self.r.radio.todo += [what, done.set]
        done.wait(5)

    def over(self, seconds=60):
        """How the last one ended, as the page and Dashboard hear it."""
        m = self.c.wait(lambda m: m["type"] == "note" and "radio" in m["text"].lower(), seconds, self.at)
        return m["text"] if m else None

    def whole(self, image=NEW):
        """The flash holds the image, and nothing else of the radio was touched."""
        last = -(-len(image) // R.Flash.SECTOR)
        return self.f.image(len(image)) == image and self.f.others() == self.f.kept and not any(self.f.erased[last + 1:]) and not self.f.erased[0]

    def same(self):
        return self.f.image(len(OLD)) == OLD and not any(self.f.erased) and not any(self.f.programmed) and self.f.others() == self.f.kept

    def left(self):
        """What is kept for a next start."""
        d = self.r.folder / "far" / "firmware"
        return sorted(x.name for x in d.iterdir() if x.name != "update.lock") if d.exists() else []


def firm_writes(a):
    """A firmware from our page, through the connector, into the radio's own writer."""
    for image, what in ((NEW, "a small one"), (firm(1_300_000 // 32 * 32, "new-big", 3), "one that reaches sector 11")):
        with Row(f"the radio's firmware from our page: {what}", a, home=False) as r:
            u = Update(r)
            r.ok(any(w.get("writes") and w.get("model") == 6 and "waits" not in w for w in u.p.words()), "the page hears that it can be written here")
            port, t0 = r.radio.port, time.monotonic()
            no = u.hand(image)
            r.ok(no is None, f"it began{f': {no}' if no else ''}")
            end = u.over()
            name = image[R.Flash.NAME + 1:][:image[R.Flash.NAME]].decode()
            r.ok(end == f"The radio runs {name}.", f"it ended after {time.monotonic() - t0:.0f} s: {end}")
            r.ok(u.whole(image), "byte for byte in the flash; sectors 0 and 12 to 15 as before, none erased that it doesn't need")
            r.ok(max(u.f.erased) == 1, f"no sector was erased twice: {list(u.f.erased)}")
            steps = [w["update"].get("step") or w["update"]["end"] for w in u.p.words(t0) if "update" in w]
            order = [s for i, s in enumerate(steps) if not i or steps[i - 1] != s]
            r.ok([s for s in order if s in ("confirm", "write", "done")] == ["confirm", "write", "done"] and not {"refused", "gone"} & set(order), f"the page heard: {', '.join(order)}")
            with u.c.cond:
                busy = [m for t, m in u.c.got if m["type"] == "busy" and t > t0]
            r.ok(any(b["on"] and not b["interrupt"] and b.get("part") for b in busy) and busy[-1]["on"] is False, "Dashboard heard that it must not be cut off, how far it is, and its end")
            r.ok(r.radio.port != port or u.f.starts == 2, "the radio's port came back twice")
            r.ok(u.left() == [], f"nothing is kept: {u.left()}")
            r.ok(bool(u.c.radio(since=t0 + 1)) and bool(u.p.open()), "the radio is there again, and the page with it")
            tunes(r, u.p, 7_100_000, 1)


def firm_refused(a):
    """What must not be written ends before the radio changes, with words that say why."""
    with Row("a firmware that must not be written", a, home=False) as r:
        u = Update(r)
        bent = bytearray(NEW)
        bent[100_000] ^= 1
        beacon = lambda on: (R.ROWS[4127].__setitem__(0, on), r.radio.setting(4127))
        def hand_on(on):
            r.radio.order(f"ptt {on}")
            time.sleep(0.4)
        def unsaid():
            """It sends, and its word of it was lost on the way: `state` goes on saying that nothing is sent."""
            r.radio.hand = r.radio.keyed = True
        def in_notice():
            threading.Thread(target=lambda: (soon(lambda: u.f.go_at, 10), hand_on(1)), daemon=True).start()
        nothing = lambda: None
        for what, words, before, after, args in (
            ("for another model", "another model of radio", nothing, nothing, dict(image=firm(len(NEW), "tbr", 4, 0x20))),
            ("said to be for another model", "another model of radio", nothing, nothing, dict(image=NEW, model=5)),
            ("an older one, which names no model", "which model of radio", nothing, nothing, dict(image=firm(len(NEW), "older", 5, 0))),
            ("one byte wrong on its way", "didn't get here whole", nothing, nothing, dict(image=bytes(bent), of=NEW)),
            ("its last piece missing", "didn't get here whole", nothing, nothing, dict(image=NEW, leave_out=True)),
            ("cut short, and said to be whole", "its size is wrong", nothing, nothing, dict(image=NEW[:32])),
            ("past the last sector it may have", "That is no firmware for this radio", nothing, nothing, dict(image=firm(0x16_0020, "big", 6))),
            ("no start in it", "couldn't start it", nothing, nothing, dict(image=b"\0" * 4096)),
            ("said to be a stock release", "isn't a stock release", nothing, nothing, dict(image=NEW, stock=True)),
            ("no finger on the page", "finger on the page", lambda: time.sleep(1.2), nothing, dict(image=NEW, finger=False)),
            ("a button let go outside the window, still down in the words beside the page's own", "finger on the page", lambda: time.sleep(1.2), nothing, dict(image=NEW, finger="old")),
            ("the radio sends", "The radio is sending. Nothing was written", lambda: hand_on(1), lambda: hand_on(0), dict(image=NEW)),
            ("it sends, and its word of that was lost", "The radio is sending. Nothing was written", unsaid, lambda: hand_on(0), dict(image=NEW)),
            ("keyed as the start gets there", "it is transmitting", lambda: setattr(u.f, "asked", lambda: r.radio.order("ptt 1")), lambda: hand_on(0), dict(image=NEW)),
            ("keyed during its notice", "it is transmitting", in_notice, lambda: hand_on(0), dict(image=NEW)),
            ("a beacon is on", "beacon", lambda: beacon(1), lambda: beacon(0), dict(image=NEW)),
            ("a full disk", "No space left", lambda: ((r.folder / "far/firmware").mkdir(exist_ok=True), (r.folder / "far/firmware/update.bin.new").symlink_to("/dev/full")), nothing, dict(image=NEW)),
            ("the radio's battery too low", "too low for an update", lambda: setattr(u.f, "mv", 10_000), lambda: setattr(u.f, "mv", 14_000), dict(image=NEW)),
        ):
            before()
            time.sleep(0.3)
            t0 = time.monotonic()
            no = u.hand(**args)
            if no is None:                      # it began: the radio itself says no
                no = u.over(20) or ""
                r.ok(bool(u.c.radio(since=t0 + 0.1)) and bool(u.p.open()), "the radio is there again")
            after()
            time.sleep(0.3)
            r.ok(words in no and ("Nothing was written" in no or "Nothing changed" in no) and u.same() and u.left() == [], f"{what}: {no}")
        r.ok(u.hand(NEW) is None and u.over() == "The radio runs new-2." and u.whole(), "and after all of them a right one is written")
    for words, home in ((("--listen-only",), False), ((), True)):
        with Row("no firmware " + ("from away" if home else "with --listen-only"), a, home=home) as r:
            if home:                            # the radio at home could take one, but not from here
                r.radio.caps |= UPDATES
                c = r.paired()
                p = Page(c)
                r.ok(bool(p.open()), "the page is open")
                u = Update.__new__(Update)
                u.r, u.c, u.p = r, c, p
            else:
                u = Update(r, words=words)
            r.ok(not any(w.get("writes") for w in u.p.words()), "the page isn't told that it could")
            u.word({"write": hashlib.sha256(NEW).hexdigest()}, True)
            no = u.hand(NEW)
            r.ok("only at the computer that has the radio's cable" in (no or "") and not any(k in (0xB8, 0xBA, 0xBB) for _, k, _ in r.radio.log), f"refused: {no}")


def firm_deaths(a):
    """What is left on the radio, what carries on by itself, and what the person reads, whoever dies at a third."""
    def row(name):
        return Row("while a firmware is written: " + name, a, home=False)
    with row("the page goes") as r:
        u = Update(r)
        u.cut(lambda: u.word({"open": False, "shown": False}))
        r.ok(u.over() == "The radio runs new-2." and u.whole(), "it is finished without it")
    for name, how in (("Dashboard goes", lambda u: u.c.p.stdin.close()), ("the computer's session ends", lambda u: u.c.p.send_signal(signal.SIGTERM))):
        with row(name) as r:
            u = Update(r)
            u.f.slow = 0.12                     # so that what is left takes longer than the 4 s a signal is given
            u.cut(lambda: how(u))
            try:
                code = u.c.p.wait(60)
            except subprocess.TimeoutExpired:
                code = None
            r.ok(code is not None and u.whole() and u.left() == [], f"it is finished, and the connector ends by itself after ({code})")
    with row("the connector is killed") as r:
        u = Update(r)
        u.cut(u.c.p.kill)
        u.c.p.wait()
        time.sleep(1)
        got = sum(u.f.programmed) * 32
        r.ok(u.f.writer and u.f.runs() is None and u.left() == ["update.bin", "update.json"], f"the radio waits in its writer with {got} bytes, and the copy is kept")
        t0 = time.monotonic()
        u.start(open_=False)
        r.ok(u.over() == "The radio runs new-2." and u.whole() and u.left() == [], f"the next start carries on by itself, with no page and no finger, {time.monotonic() - t0:.0f} s")
        r.ok(max(u.f.erased) == 1, "from where it was: nothing was erased again")
        r.ok(bool(u.c.radio(since=t0)), "then the radio is there")
    with row("the connector is killed before the radio begins") as r:
        u = Update(r)
        u.f.notice = 60
        r.ok(u.hand(NEW) is None and soon(lambda: u.f.go_at, 5), "the radio shows its notice")
        u.c.p.kill()
        u.c.p.wait()
        r.ok(soon(lambda: u.f.go_at is None, 8) and u.same(), "its notice goes with the link: nothing changed")
        u.start(open_=False)
        end = u.over()
        r.ok(end == "The radio runs old-1, so the update that didn't finish was dropped." and u.same() and u.left() == [], f"the next start begins nothing by itself: {end}")
    with row("the connector is killed as the radio restarts with it") as r:
        u = Update(r)
        r.ok(u.hand(NEW) is None and soon(lambda: u.f.starts == 2, 40), "the radio restarts with its new firmware")
        u.c.p.kill()
        u.c.p.wait()
        u.start(open_=False)
        r.ok(u.over() == "The radio runs new-2." and u.whole() and u.left() == [], "the next start finds it done")
    with row("the cable comes out") as r:
        u = Update(r)
        t0 = time.monotonic()
        u.cut(lambda: u.do(r.radio.pull))
        m = u.c.wait(lambda m: m["type"] == "busy" and m["on"] and "waits for the rest" in m["why"], 12, t0)
        r.ok(bool(m) and m["interrupt"] and "The radio's cable is out" in m["why"] and "Leave the radio on" in m["why"], f"it says so: {m and m['why']}")
        u.do(lambda: r.radio.pull(False))
        r.ok(u.over() == "The radio runs new-2." and u.whole() and max(u.f.erased) == 1, "the cable in again: it carries on by itself, from where it was")
    with row("the cable comes out, and Dashboard goes") as r:
        u = Update(r)
        u.cut(lambda: (u.do(r.radio.pull), u.c.p.stdin.close()))
        t0 = time.monotonic()
        code = None
        try:
            code = u.c.p.wait(100)
        except subprocess.TimeoutExpired:
            pass
        r.ok(code is not None and 40 < time.monotonic() - t0 < 90 and u.left() == ["update.bin", "update.json"], f"it waits a minute for the cable, then ends ({time.monotonic() - t0:.0f} s), with the copy kept")
        u.do(lambda: r.radio.pull(False))
        u.start(open_=False)
        r.ok(u.over() == "The radio runs new-2." and u.whole(), "the next start, with the cable in, carries on")
    with row("the radio is switched off") as r:
        u = Update(r)
        t0 = time.monotonic()
        u.cut(lambda: u.do(r.radio.power))
        m = u.c.wait(lambda m: m["type"] == "busy" and m["on"] and "waits for the rest" in m["why"], 12, t0)
        r.ok(u.f.dead and bool(m) and "USB stick" in m["why"] and u.f.others() == u.f.kept, f"no firmware starts, only the stick helps, and that is what one reads: {m and m['why']}")
    with row("the disk fills up") as r:
        u = Update(r)
        u.cut(lambda: (r.folder / "far/firmware/update.json.new").symlink_to("/dev/full"))
        r.ok(u.over() == "The radio runs new-2." and u.whole() and u.left() == [], "it is finished all the same")
    with row("a second start of the connector") as r:
        u = Update(r)
        u.cut(lambda: None)
        first, c = u.c, r.talk(port=str(u.f.link))
        m = c.wait(lambda m: m["type"] == "radio" and "another start of this program" in (m.get("why") or ""), 8)
        r.ok(bool(m), f"the second leaves the radio alone: {m and m['why']}")
        u.c = first
        r.ok(u.over() == "The radio runs new-2." and u.whole() and max(u.f.erased) == 1, "and the first finishes")
        r.ok(bool(c.radio(seconds=30)) or bool(first.radio()), "then the radio is there")
    with row("the radio's flash fails") as r:
        u = Update(r)
        u.f.bad.value = 3
        r.ok(u.hand(NEW) is None, "it began")
        end = u.over()
        r.ok("the radio's flash gave an error" in (end or "") and "Leave the radio on" in end and u.f.others() == u.f.kept, f"it says what to do: {end}")
        m = u.c.wait(lambda m: m["type"] == "radio" and m["name"] is None and "flash" in (m.get("why") or ""), 15)
        r.ok(bool(m) and u.f.erased[3] <= 6, f"and goes on saying it; the flash isn't worn ({u.f.erased[3]} tries)")
        u.f.bad.value = -1
        r.ok(u.hand(NEW) is None and u.over() == "The radio runs new-2." and u.whole(), "written again from the page, it is right")


CASES = [firm_writes, firm_refused, firm_deaths, page, page_whole, page_rules, page_stops, page_taps, page_held, line_works, fine_rows, line_breaks, limits, line_ends, home_closes, codes, cable, first_press, by_itself, rules, ends, home_ends, sound, lossy, apart, checker]
if __name__ == "__main__":
    q = argparse.ArgumentParser()
    q.add_argument("connector")
    q.add_argument("home")
    q.add_argument("--check")
    q.add_argument("--only")
    q.add_argument("--verbose", action="store_true")
    q.add_argument("--net", action="store_true")
    q.add_argument("--ears")
    q.add_argument("--line", help="one of --net's lines alone, as 20,5: ms each way and the share lost")
    q.add_argument("--seconds", type=float, default=40)
    args = q.parse_args()
    args.connector = str(pathlib.Path(args.connector).resolve())
    if args.net and not shutil.which("openssl"):
        sys.exit("Nothing was run: --net needs the program openssl, which isn't on this computer. Install it, or leave --net out.")
    for case in CASES:
        if not args.only or args.only in case.__name__:
            case(args)
    print(f"{Row.good} right, {len(Row.bad)} failed" + "".join("\n  " + b for b in Row.bad))
    sys.exit(1 if Row.bad else 0)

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
import json
import os
import pathlib
import queue
import shutil
import signal
import socket
import statistics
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

    def __init__(self, name, a, delay=0.12, home=True, bind="127.0.0.1"):
        self.name, self.a, self.talks, self.home, self.road = name, a, [], None, None
        self.folder = pathlib.Path(tempfile.mkdtemp(prefix="openpmr-run-"))
        (self.folder / "home").mkdir()
        (self.folder / "far").mkdir()
        self.radio = sim_radio.Radio()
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
        r.ok(c.state()["hz"] == 0 and c.state()["sending"] is False, "the state has hz 0")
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
    """What Dashboard is told when a radio that sends goes away: the first word is no radio and why, then a state that doesn't send."""
    gone = c.radio(False, seconds, t0)
    c.wait(lambda m: m["type"] == "state" and not m["sending"], 2, t0)
    time.sleep(0.5)
    with c.cond:
        got = [m for at, m in c.got if at >= t0 and m["type"] in ("radio", "state")]
    first = next((i for i, m in enumerate(got) if m["type"] == "radio"), len(got))
    r.ok(bool(gone) and got[first] is gone and gone["name"] is None and gone["why"] in why, f"{what}: no radio, and why: {gone and gone['why']}")
    states = [m for m in got[first:] if m["type"] == "state"]
    r.ok(bool(states) and states[0]["sending"] is False and not any(m["sending"] for m in states), f"{what}: the first state after it says sending false, and none says true")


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
            gone = c.radio(False, 5, t0)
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
        gone = c.radio(False, 5, t0)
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


def codes(a):
    with Row("codes and addresses", a) as r:
        c = r.talk("")
        r.ok("isn't paired" in c.radio(False)["why"] and c.p.wait(5) == 0, "without a code it says how to pair")
        if "ONE-TIME TEST BUILD" in subprocess.run([a.connector, "--version"], capture_output=True, text=True).stdout:
            c = r.talk("A" * 111)               # a one-time text that lost a letter (link/src/far/once.rs)
            ended = c.p.wait(5)
            time.sleep(0.3)
            said = [m["type"] for _, m in list(c.got) if "isn't whole" in json.dumps(m)]
            r.ok(ended == 0 and said == ["note"], f"a one-time text that isn't whole is said so once: {said}")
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
        r.ok("doesn't let other devices in" in gone["why"] and c.p.poll() is None, "refused at the door: said, and tried again")
        c.end()
        c = r.talk("", address="no-such-computer.invalid")
        r.ok("was found" in c.radio(False)["why"] and c.p.poll() is None, "a name nobody knows: said, and tried again")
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
        return f"{late}, {self.missing} of {len(self.late) + self.missing} beeps missing, silent {self.silent:.1%} of the time"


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


CASES = [line_works, line_breaks, limits, line_ends, home_closes, codes, cable, sound, lossy, apart, checker]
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

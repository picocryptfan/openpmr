#!/usr/bin/env python3
"""Checks a radio connector: starts it, talks to it as Dashboard does, and says in plain words what is wrong with it.

    python3 check.py FOLDER                    everything but sending. The radio is tuned here and there, and put back.
    python3 check.py FOLDER --listen-only      for a real radio with an antenna, and nobody who wants to send. The connector is started
                                               with the words of "listen" in its connector.json, so that it can't send; it is never
                                               told to; and the radio stays inside one band (--band LOW-HIGH in Hz, 40 m without it).
                                               20 tunes are timed. Frequency and mode are put back, also after Ctrl-C.
    python3 check.py FOLDER --send             sending too. A REAL RADIO THEN TRANSMITS, about 20 seconds in all, in short
                                               pieces: only with a dummy load or your antenna on it, on a frequency you may
                                               use. --hz says which one.
    --page-hold JSON                           what your own page sends (radioPage.send) when a finger comes down on a key that sends while it is held
    --page-once JSON                           what it sends when a tap starts a longer sending
    --set NAME=VALUE                           one of the connector's settings, as often as you need
    --log FILE                                 every line both ways, with the time of a clock that nobody sets
    --hz HZ                                    where to send (without it: the middle of the first range it can send on)

The answer at the end is 0 when nothing is wrong, 1 when something is, 2 when there was no radio to check, and 3 when somebody
used the radio during --listen-only: then it stops, and leaves the radio as that person set it.
It can't see what your radio does, only what your connector says of it. After each ending that --send tries, it starts your
connector again and asks that one. If yours ends a sending when it starts, it looks right here and isn't: after a logout nobody
starts it. So watch the radio: it must be quiet at once, not when the connector comes back. And it can't put the computer to sleep: hold the button,
close the lid, and see that the radio is quiet before the screen is dark, and that nothing sends when it wakes up."""
import argparse
import atexit
import base64
import collections
import contextlib
import fcntl
import functools
import json
import os
import queue
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import threading
import time

LONGEST = 65536
CAN = {"tune", "centre", "send", "flat", "takes-position", "takes-time", "takes-log"}
STREAMS = {"meter", "spectrum", "sound", "iq", "supply", "position", "time", "heard"}
COUNTED = {"spectrum", "sound", "iq"}                               # these must carry n and at
ENDED = {"released", "done", "no-repeat", "stop", "radio", "timer"}
UNITS = ["km", "m", "nm", "a-unit-from-later"]
TYPES = STREAMS | {"radio", "state", "done", "refused", "page", "note", "road"}
WHAT = {"station", "ship", "aircraft", "object", "weather", "distress", "text"}
PLACE = 12.3456, -123.4567      # handed to the connector as "ours": it must never come back


BAND = "7000000-7300000"
# A systemd unit of its own, as Dashboard starts it. At a logout the system stops every unit; when memory runs out it kills one, whole
APART = ["systemd-run", "--user", "--scope", "--quiet", "--collect", "--slice=app.slice"]
KEEP = tempfile.mkdtemp(prefix="radio-connector-")                  # the folder a connector may keep things in; mode 0700
atexit.register(shutil.rmtree, KEEP, True)


def near(hz):
    """How far from the frequency it was told a radio may be: some round it."""
    return 500 if hz < 30e6 else 5000


def number(x):
    return isinstance(x, (int, float)) and not isinstance(x, bool) and abs(x) < 1e15


def ranges_ok(r):
    return isinstance(r, list) and all(isinstance(p, list) and len(p) == 2 and number(p[0]) and number(p[1]) and p[0] <= p[1] for p in r)


def shape(m):
    """None, or what is wrong with this message from a connector."""
    t = m.get("type")
    if t not in TYPES:
        return f'it sent a message of a type nobody knows, "{str(t)[:30]}"'
    if t == "radio":
        if m.get("name") is None:
            return None if m.get("why") else 'its "radio" has no name, and no "why" that says what to do'
        if not isinstance(m["name"], str) or not m["name"].strip():
            return 'the "name" of its radio is not a text'
        if not isinstance(m.get("can"), list) or set(map(str, m["can"])) - CAN - STREAMS:
            return f'its "can" may hold only these words: {", ".join(sorted(CAN | STREAMS))}'
        if "tune" in m["can"] and not (isinstance(m.get("modes"), list) and m["modes"]):
            return 'its radio can tune, but the list "modes" is empty'
        if any(k in m and not ranges_ok(m[k]) for k in ("hears", "sends")):
            return '"hears" and "sends" are lists of [lowest, highest] in Hz'
        if "flat" in m["can"] and "sound" not in m["can"]:
            return 'its "can" has flat, which is a kind of sound, and no sound'
        if "send" in m["can"] and not m.get("sends"):
            return 'its radio can send, but "sends" does not say where'
        for c in m.get("controls", []):
            if not (isinstance(c, dict) and c.get("id") and c.get("name") and c.get("kind") in ("number", "switch", "choice")):
                return 'a control needs an "id", a "name" and a "kind": number, switch or choice'
    if t == "state" and not (number(m.get("at")) and isinstance(m.get("sending"), bool) and number(m.get("hz")) and isinstance(m.get("mode"), str)):
        return 'its "state" needs at, hz, mode and sending (true or false)'
    if t == "state" and m["sending"] and not m.get("by"):
        return 'its "state" says the radio is sending, but not who started it ("by")'
    if t == "state" and m.get("ended") not in {None} | ENDED:
        return f'its "state" says it ended for a reason nobody knows; "ended" is one of {", ".join(sorted(ENDED))}'
    if t == "state" and m.get("moved_by") not in (None, "dashboard", "radio", "program"):
        return '"moved_by" is dashboard, radio or program; leave it out when you can\'t tell'
    if t == "state" and "used_at" in m and not (number(m["used_at"]) and m["used_at"] < time.time() + 60):
        return '"used_at" is a time (seconds since 1970, UTC) that has already been; leave it out when you can\'t tell'
    if t in COUNTED and not (isinstance(m.get("n"), int) and m["n"] >= 0 and number(m.get("at")) and m["at"] < time.time() + 60):
        return f'its "{t}" needs "n" (0, 1, 2 and so on) and "at" (seconds since 1970, UTC)'
    if t in ("done", "refused") and not isinstance(m.get("id"), int):
        return f'its "{t}" has no id, so nobody knows what it answers'
    if t == "refused" and not (isinstance(m.get("why"), str) and " " in m["why"].strip()):
        return 'it refused something without a "why" that a person can read'
    if t == "meter" and not any(number(m.get(k)) for k in ("dbm", "over_s9_db", "watts", "swr")):
        return 'its "meter" holds none of dbm, over_s9_db, watts and swr'
    if t == "spectrum":
        try:
            n = len(base64.b64decode(m["points"], validate=True))
        except (KeyError, ValueError, TypeError):
            n = 0
        if not (n and all(number(m.get(k)) for k in ("hz", "span", "low", "step"))):
            return 'its "spectrum" needs hz, span, low, step and points (base64, one byte a point)'
    if t == "sound":
        try:
            n = len(base64.b64decode(m["data"], validate=True))
        except (KeyError, ValueError, TypeError):
            n = 1
        if n % 2 or not (number(m.get("rate")) and 8000 <= m["rate"] <= 192000):
            return 'its "sound" needs a rate and data (base64, 16-bit samples, one channel)'
        if m.get("flat") is True and m["rate"] < 24000:
            return 'its flat sound has less than 24,000 samples a second'
    if t == "iq":
        try:
            n = len(base64.b64decode(m["data"], validate=True))
        except (KeyError, ValueError, TypeError):
            n = 1
        if n % 4 or not (number(m.get("rate")) and 8000 <= m["rate"] <= 250000 and number(m.get("hz"))):
            return 'its "iq" needs hz, a rate and data (base64, 16-bit samples, I and Q in turn)'
    if t in ("position", "heard") and ("lat" in m or t == "position"):
        if not (number(m.get("lat")) and number(m.get("lon")) and abs(m["lat"]) <= 90 and abs(m["lon"]) <= 180):
            return f'its "{t}" has a place that is nowhere on earth'
    if t in ("position", "time") and not (number(m.get("at")) and isinstance(m.get("origin"), str) and m["origin"]):
        return f'its "{t}" needs "at" (seconds since 1970, UTC) and the name of the receiver that measured it ("origin")'
    if t == "heard":
        if "at" in m and not (number(m["at"]) and m["at"] < time.time() + 60):
            return 'something it heard has an "at" that is no time (seconds since 1970, UTC), or one in the future; without it, it counts as heard now'
        if m.get("what") not in WHAT or not m.get("by"):
            return f'something it heard needs "by" (how it was heard) and "what": {", ".join(sorted(WHAT))}'
        if m.get("certain", "partly") not in ("yes", "partly", "no"):
            return 'something it heard is "certain" in a way nobody knows: yes, partly or no (without it, it counts as partly)'
        if "lat" in m and m.get("place") not in ("sent", "square", "list"):
            return 'a place it heard needs "place": sent (by the station), square (from a grid square) or list (looked up)'
    return None


@functools.cache
def units():
    """The words before a program that give it a systemd unit of its own, or none where no systemd does. Tried once. Since systemd 254
    it can be told to leave a $ in the program's words alone; an older one doesn't know that word."""
    for how in ([*APART, "--expand-environment=no", "--"], [*APART, "--"]):
        try:
            if subprocess.run([*how, "true"], stdin=subprocess.DEVNULL, capture_output=True, timeout=5).returncode == 0:
                return how
        except (OSError, subprocess.SubprocessError):
            return []
    return []


def apart(run):
    """That program's words, with those for a unit of its own before them. One with a $ goes without where it can't be left alone."""
    how = units()
    return [*how, *run] if "--expand-environment=no" in how or "$" not in "".join(run) else run


def unit(pid):
    """The unit a program runs in, when it is one that systemd-run made for it and not our own."""
    names = []
    for p in (pid, "self"):
        try:
            with open(f"/proc/{p}/cgroup", encoding="utf-8") as f:
                names.append(next((ln.strip().rpartition("/")[2] for ln in f if ln.startswith("0::")), ""))
        except OSError:
            names.append("")
    return names[0] if names[0].endswith(".scope") and names[0] != names[1] else ""


class Talk:
    """The connector, running, with everything it said."""

    def __init__(self, folder, about, settings, hello=True, speaks=1, listen=False, log=None):
        self.listen, self.log = listen, log
        self.got, self.wrong, self.lock, self.paused, self.ended = collections.deque(maxlen=20000), [], threading.Condition(), False, False
        self.n, self.on = 0, False                                  # on: the last state said that it sends
        self.seen, self.may = {}, set()                             # the last n of each stream; the streams that may start again from 0
        self.mark = f"{os.getpid()}-{time.monotonic_ns()}"          # to find what it leaves running
        self.over = False                                           # end() was called
        self.err = tempfile.TemporaryFile()
        run = about["run"] + (about["listen"] if listen else [])
        # A program that isn't there is started as it is, so that starting it says so
        there = os.access(os.path.join(folder, run[0]), os.X_OK) if os.sep in run[0] else shutil.which(run[0])
        self.unit = ""                                              # its own unit, once it was struck in it
        self.p = subprocess.Popen(apart(run) if there else run, cwd=folder, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.err,
                                  env={**os.environ, "RADIO_CONNECTOR_CHECK": self.mark}, start_new_session=True)
        try:
            fcntl.fcntl(self.p.stdout, 1031, 4096)                  # Linux: a small pipe, so a full one is quickly reached
        except OSError:
            pass
        self.out = queue.Queue()                                    # a connector that reads nothing must not hold us up
        for work in (self.read, self.write):
            threading.Thread(target=work, daemon=True).start()
        if hello:
            self.greet(settings, speaks)

    def greet(self, settings, speaks=1):
        self.hello = self.ask(type="hello", speaks=speaks, program="check.py", settings=settings, language="en", units=UNITS, folder=KEEP, later="ignore me")

    def read(self):
        while True:
            while self.paused:
                time.sleep(0.02)
            line = self.p.stdout.readline(LONGEST + 1)
            if not line:
                break
            self.note("<", line)
            with self.lock:
                try:
                    m = json.loads(line) if len(line) <= LONGEST else None
                except (ValueError, RecursionError):
                    m = None
                if isinstance(m, dict):
                    bad = shape(m)
                    if bad and m.get("type") in STREAMS:
                        m["type"] += " that can't be read"          # it is said at the end, and doesn't count as one that came
                    bad = bad or self.order(m)
                    m["_t"] = time.monotonic()
                    self.got.append(m)
                else:
                    bad = f"it printed something that isn't a message: {line[:60]!r}" if len(line) <= LONGEST else f"it sent a line longer than {LONGEST} bytes"
                if bad and bad not in self.wrong and len(self.wrong) < 20:
                    self.wrong.append(bad)
                self.lock.notify_all()
        with self.lock:
            self.ended = True
            self.lock.notify_all()

    def order(self, m):
        """None, or what is wrong with this message after the ones before it."""
        t, n = m["type"], m.get("n")
        if t == "state":
            was, self.on = self.on, m["sending"]
            if was and not self.on and not m.get("ended"):
                return 'a sending ended, and its "state" doesn\'t say why ("ended")'
        if t in STREAMS and isinstance(n, int):
            last, self.seen[t] = self.seen.get(t), n
            if last is not None and n <= last:
                if t not in self.may:
                    return f'the "n" of its "{t}" went from {last} to {n}: it goes up by one, and starts again only when Dashboard asks anew or with other wishes'
                self.may.discard(t)
        return None

    def want(self, *words, seconds=8):
        """Asks for streams, and remembers which of them may count from 0 again."""
        new = {(w if isinstance(w, str) else w["stream"]): w for w in words}
        with self.lock:
            old, self.wanted = getattr(self, "wanted", {}), new
            self.may |= {s for s in new if new[s] != old.get(s)}
        a = self.ask(type="want", list=list(words), seconds=seconds)
        if a and a["type"] == "refused":
            self.wanted = old
        return a

    def all(self, kind, since):
        with self.lock:
            return [m for m in self.got if m.get("type") == kind and m["_t"] >= since]

    def write(self):
        try:
            while (data := self.out.get()) is not None:
                self.note(">", data)
                self.p.stdin.write(data)
                self.p.stdin.flush()
            self.p.stdin.close()
        except OSError:                                             # it is gone
            pass

    def note(self, way, line):
        if self.log:
            self.log.write(f"{time.monotonic():.4f} {way} {line.decode(errors='replace').rstrip()}\n")
            self.log.flush()

    def raw(self, data):
        if self.listen and (b'"send"' in data or b'"page"' in data):
            raise RuntimeError("only listening, and something was to be sent")
        self.out.put(data)

    def say(self, **m):
        self.raw(json.dumps(m).encode() + b"\n")

    def wait(self, test, seconds=5, since=0.0):
        """The first message after `since` for which test() is true, or None."""
        end = time.monotonic() + seconds
        with self.lock:
            while True:
                for m in self.got:
                    if m["_t"] >= since and test(m):
                        return m
                left = end - time.monotonic()
                if left <= 0 or self.ended:
                    return None
                self.lock.wait(left)

    def ask(self, seconds=8, **m):
        """Its answer: a "done", a "refused", or None when none came."""
        self.n += 1
        n, t = self.n, time.monotonic()
        self.say(id=n, **m)
        return self.wait(lambda a: a.get("type") in ("done", "refused") and a.get("id") == n, seconds, t)

    def last(self, kind):
        with self.lock:
            return next((m for m in reversed(self.got) if m.get("type") == kind), {})

    def sending(self, yes, seconds, since):
        return self.wait(lambda m: m.get("type") == "state" and m.get("sending") is yes, seconds, since)

    def left(self):
        """Programs it started that are still running (Linux)."""
        found, want = [], f"RADIO_CONNECTOR_CHECK={self.mark}".encode()
        for pid in filter(str.isdigit, os.listdir("/proc") if os.path.isdir("/proc") else []):
            try:
                with open(f"/proc/{pid}/environ", "rb") as f:
                    if want in f.read().split(b"\0"):
                        found.append(int(pid))
            except OSError:
                pass
        return found

    def strike(self, how):
        """As the system does it. A logout stops all units, a guard's too. When memory runs out, the connector's unit is killed, and what
        has one of its own lives on. Without units: the connector and all it started; itself last, so that nothing acts on its end."""
        pids = [*(x for x in self.left() if x != self.p.pid), self.p.pid]
        self.unit = unit(self.p.pid)
        if self.unit:
            hit = {unit(x) for x in pids} - {""} if how == "logout" else {self.unit}
            words = ["stop", "--no-block"] if how == "logout" else ["kill", "--signal=SIGKILL"]
            done = subprocess.run(["systemctl", "--user", *words, *hit], stdin=subprocess.DEVNULL, capture_output=True)
            if done.returncode == 0 or self.p.poll() is not None:       # one that ended by itself just now has no unit any more
                return
            self.unit = ""
        for pid in pids:
            with contextlib.suppress(ProcessLookupError):
                os.kill(pid, signal.SIGTERM if how == "logout" else signal.SIGKILL)

    def end(self, how="bye"):
        """Ends it and returns (its exit code or None, whether something is left running)."""
        self.paused, self.over = False, True
        if how == "bye":
            self.say(type="bye")
        if how == "kill":
            self.p.send_signal(signal.SIGKILL)
        if how in ("logout", "oom"):
            self.strike(how)
        self.out.put(None)                                          # its input ends
        try:
            code = self.p.wait(4)
        except subprocess.TimeoutExpired:
            code = None
        end = time.monotonic() + 6
        while self.left() and code is not None and time.monotonic() < end:
            time.sleep(0.1)
        left = self.left()
        for pid in left:
            os.kill(pid, signal.SIGKILL)
        return code, bool(left) and code is not None


class Check:
    def __init__(self, folder, settings, send, hz, page_hold=None, page_once=None, band=None, log=None):
        self.band, self.log, self.was, self.asked, self.hand = band, log, None, [], False     # band: only listening, and inside it
        self.folder, self.settings, self.send, self.hz, self.page_hold, self.page_once = folder, settings, send, hz, page_hold, page_once
        self.good = self.bad = self.open = 0
        self.about, self.press, self.why, self.talks = {}, 0, "", []

    def say(self, ok, good, wrong):
        self.good, self.bad = self.good + bool(ok), self.bad + (not ok)
        print(f"  ok     {good}" if ok else f"  WRONG  {wrong}", flush=True)
        return ok

    def skip(self, text):
        self.open += 1
        print(f"  --     {text}", flush=True)

    def start(self, hello=True, **kw):
        """One at a time: the cable of a radio belongs to one program, so the one before ends first."""
        self.shut()
        self.talks.append(Talk(self.folder, self.about, self.settings, hello=False, listen=bool(self.band), log=self.log))
        if hello:
            self.talks[-1].greet(self.settings, **kw)
        return self.talks[-1]

    def shut(self):
        for t in self.talks:
            if not t.over:
                t.end()

    def file(self):
        try:
            with open(f"{self.folder}/connector.json", encoding="utf-8") as f:
                a = self.about = json.load(f)
        except (OSError, ValueError) as e:
            return self.say(False, "", f"connector.json can't be read: {e}")
        lacks = [k for k in ("name", "about", "speaks", "run") if not a.get(k)] if isinstance(a, dict) else ["everything"]
        if lacks:
            return self.say(False, "", f"connector.json lacks {', '.join(lacks)}")
        if self.band and not (isinstance(a.get("listen"), list) and a["listen"]):
            return self.say(False, "", 'connector.json has no "listen", the words that keep it from ever sending, so it isn\'t started')
        inside = os.path.realpath(self.folder) + os.sep
        if "pages" in a or not isinstance(a.get("page", {}), dict):
            return self.say(False, "", 'connector.json: a connector brings one page: "page": {"name": ..., "file": ...}')
        out = [p.get("file") for p in [a.get("page")] if p and not (os.path.realpath(f"{self.folder}/{p.get('file')}").startswith(inside) and os.path.isfile(f"{self.folder}/{p.get('file')}"))]
        return self.say(isinstance(a["run"], list) and 1 in a["speaks"] and not out, "connector.json says what it is and how to start it",
                        f"connector.json: its page isn't in its folder: {out[0]}" if out else 'connector.json: "run" is a list of words, and "speaks" holds 1')

    def meet(self):
        try:
            c = self.c = self.start()
        except OSError as e:
            return self.say(False, "", f"it can't be started: {e}")
        radio = c.wait(lambda m: m.get("type") == "radio", 10)
        if not self.say(c.hello and c.hello["type"] == "done" and radio, "it answers hello and says which radio it has", "it doesn't answer hello with a done and a radio within 10 s" + self.last_words(c)):
            return False
        if radio.get("name") is None:
            print(f"  --     no radio to check. It says: {radio.get('why')}")
            c.end()
            sys.exit(1 if c.wrong else 2)
        self.radio, self.can = radio, set(radio.get("can") or [])
        print(f"         {radio['name']}: {', '.join(sorted(self.can))}")
        if self.band and not self.say("send" not in self.can, "it says that it can't send", 'started so that it can only listen, it still has "send" in its "can"'):
            return False
        return self.say(c.wait(lambda m: m.get("type") == "state", 5), "it says what the radio is set to", 'no "state" came within 5 s of hello')

    def last_words(self, c):
        c.err.seek(0)
        t = c.err.read()[-300:].decode(errors="replace").strip().splitlines()
        return f". Its last words: {t[-1]}" if t else ""

    def tune(self):
        c = self.c
        if "tune" not in self.can:
            return self.skip("tuning: it says it can't")
        was, spots = c.last("state"), [(int(lo + hi) // 2000 * 1000, None) for lo, hi in self.radio.get("hears", [])[:6]] or [(c.last("state")["hz"], None)]
        wrong, moved, used, tunes = [], [], 0, 0
        for hz, mode in spots + [(spots[0][0], m) for m in self.radio["modes"]]:
            t, touched = time.monotonic(), c.last("state").get("used_at")
            a = c.ask(type="tune", hz=hz, **({"mode": mode} if mode else {}))
            if a and a["type"] == "refused" and mode and mode not in (c.last("radio").get("modes") or []):
                continue                            # it took the mode off its list: honest
            late = time.monotonic() - t > 3         # then its state must have shown it while we waited for the answer
            there = a and a["type"] == "done" and (c.wait(lambda m: m.get("type") == "state" and m["_t"] < t + 3 and abs(m["hz"] - hz) <= near(hz), 0 if late else 3, t)
                                                   or not late and c.last("state").get("hz") == hz)
            if mode and there:
                time.sleep(0.8)                     # long enough for it to look at its radio again
                if a["type"] == "done" and mode not in (c.last("radio").get("modes") or []):
                    continue
            if not there or mode and c.last("state").get("mode") != mode:
                there = None
                wrong.append(f"{hz} Hz {mode or ''} ({a.get('why') or 'its state shows something else' if a else 'no answer'})")
            if there:
                s = c.last("state")
                tunes, used = tunes + 1, used + (s.get("used_at") != touched)
                moved += [s["moved_by"]] if s.get("moved_by") not in (None, "dashboard") else []
        self.say(not wrong, f"it tunes: {len(spots)} frequencies and {len(self.radio['modes'])} modes from its own lists", f"it says it can tune to these, and doesn't: {'; '.join(wrong[:4])}")
        self.say(len(moved) < 2, "it doesn't blame anybody else for our tuning", f'Dashboard tuned it, and "moved_by" says {moved[0] if moved else ""}')
        self.say(tunes < 3 or used < tunes, "our tuning doesn't count as a hand on the radio", 'every time Dashboard tunes it, "used_at" changes: that is for a person at the radio itself')
        before = c.last("state")
        other = next((m for m in c.last("radio")["modes"] if m != before.get("mode")), before.get("mode"))
        bad = {"a frequency it doesn't cover": {"hz": 9e14, "mode": other}, "a mode that doesn't exist": {"hz": before["hz"], "mode": "NO-SUCH"},
               "a frequency that is a word": {"hz": "loud", "mode": other}, "no frequency at all": {}}
        for what, m in bad.items():
            t = time.monotonic()
            a = c.ask(type="tune", **m)
            time.sleep(0.3)
            now = c.last("state")
            same = (now.get("hz"), now.get("mode")) == (before["hz"], before["mode"])
            self.say(a and a["type"] == "refused" and same, f"it refuses {what}, and the radio stays where it was",
                     f"asked for {what}, it " + ("gave no answer" if not a else "said done" if a["type"] == "done" else "refused, but the radio moved: check everything before you change anything"))
        c.ask(type="tune", hz=was["hz"], mode=was["mode"])

    def tunes(self):
        """Only listening: 20 tunes inside the band, and how long the radio takes to show each."""
        c, (lo, hi) = self.c, self.band
        self.was = c.last("state")
        if not (self.was["hz"] and not self.was["sending"]):
            self.was = None
            return self.say(False, "", "the radio sends, or doesn't say where it is: nothing was tuned")
        times, wrong = [], []
        for i in range(20):
            hz = int(lo + (hi - lo) * (i * 7 % 20 + 1) / 21) // 100 * 100
            t = time.monotonic()
            self.asked.append(hz)
            a = c.ask(type="tune", hz=hz)
            m = c.wait(lambda m, hz=hz, t=t: m.get("type") == "state" and abs(m["hz"] - hz) <= near(hz), max(0.01, t + 3 - time.monotonic()), t)
            if m and a and a["type"] == "done":
                times.append(m["_t"] - t)
            if not (m and a and a["type"] == "done" and m["_t"] - t <= 3):
                wrong.append(f"{hz} Hz ({a.get('why') or 'not in state within 3 s' if a else 'no answer'})")
            time.sleep(1.6)                     # Hamlib repeats what it was told for a second; after that, a hand at the radio shows
            self.alone()
        seen = f"; a tune shows after {statistics.median(times):.3f} s (median), {max(times):.3f} s at worst" if times else ""
        self.say(not wrong, f"20 tunes from {lo} to {hi} Hz{seen}", f"{len(wrong)} of 20 tunes failed: {'; '.join(wrong[:3])}{seen}")
        other = [m for m in ("LSB", "USB", "CW") if m in self.radio["modes"] and m != self.was["mode"]][:2]
        bad, off = [m for m in other if (c.ask(type="tune", hz=self.asked[-1], mode=m) or {}).get("type") != "done" or c.last("state").get("mode") != m], []
        for m in list(bad):
            if m not in (c.last("radio").get("modes") or []):
                off.append(bad.pop(bad.index(m)))           # it took the mode off its list: honest
        self.say(not bad, f"it changes the mode: {', '.join(m for m in other if m not in off)}" + (f". It took {', '.join(off)} off its list" if off else ""), f"it can't change to {', '.join(bad)}, which is in its own list")
        for what, m in {"a frequency it doesn't cover": {"hz": 9e14}, "a mode that doesn't exist": {"hz": self.asked[-1], "mode": "NO-SUCH"}}.items():
            a = c.ask(type="tune", **m)
            self.say(a and a["type"] == "refused", f"it refuses {what}", f"it doesn't refuse {what}")
        time.sleep(1.6)
        self.alone()

    def alone(self):
        """Somebody at the radio goes before any check."""
        ours, c = [self.was["hz"], *self.asked], self.c
        if any(m["sending"] or all(abs(m["hz"] - hz) > near(hz) for hz in ours) for m in c.all("state", 0) if m["hz"]):
            self.was, self.hand = None, True    # and nothing is put back
            raise Somebody

    def put_back(self):
        """Also after Ctrl-C, and with a fresh connector if this one is gone."""
        was = self.was
        if not was:
            return
        self.alone()
        for c in (self.c, None):
            c = c if c and not c.ended else self.start()
            c.wait(lambda m: m.get("type") == "state" and m["hz"], 10)
            for width in ({"width": was["width"]} if was.get("width") else {}, {}):
                a = c.ask(type="tune", hz=was["hz"], mode=was["mode"], seconds=12, **width)
                now = c.last("state")
                if a and a["type"] == "done" and abs(now["hz"] - was["hz"]) <= near(was["hz"]) and now["mode"] == was["mode"]:
                    self.was = None
                    return self.say(True, f"frequency and mode are back: {now['hz']} Hz {now['mode']}", "")
        self.say(False, "", f"the radio is NOT back where it was: {was['hz']} Hz {was['mode']}. Set it by hand")

    def over(self):
        code, left = self.c.end()
        self.say(code == 0 and not left, "it ends when it is told to, and leaves nothing running", "after bye it still runs, or leaves something running")

    def others(self):
        c = self.c
        t = time.monotonic()
        a = c.ask(type="something-from-later")
        self.say(a and a["type"] == "refused", "it refuses a message it doesn't know", "a message it doesn't know, with an id, gets no refusal: Dashboard would wait for ever")
        c.say(type="something-from-later")
        a = c.ask(type="set", control="no-such-control", value=1)
        self.say(a and a["type"] == "refused", "it refuses a control it doesn't have", "it doesn't refuse a control that doesn't exist")
        if "send" not in self.can and not self.band:
            if self.send:                       # a wrong one would key a real radio
                a = c.ask(type="send", press=1, on=True)
                self.say(a and a["type"] == "refused" and not c.sending(True, 1, t), "it refuses to send", "it says it can't send, but doesn't refuse to")
            else:
                self.skip("that it refuses to send, as it says: not checked. --send tries it")
        t = time.monotonic()
        c.say(type="stop")
        self.say(c.sending(False, 1.5, t), "Stop is answered, also when nothing is being sent", "Stop must always be answered with a state, within 1.5 s")

    def positions(self):
        c = self.c
        if "takes-position" in self.can:
            a = c.ask(type="position", lat=PLACE[0], lon=PLACE[1], at=time.time(), accuracy_m=5, origin="check.py")
            self.say(a and a["type"] == "done", "it takes our position", "it says it takes a position, and doesn't")
        if "takes-time" in self.can:
            a = c.ask(type="time", at=time.time(), accuracy_s=0.1, origin="check.py")
            self.say(a and a["type"] == "done", "it takes the time", "it says it takes the time, and doesn't")

    def centre(self):
        """Where the middle of the spectrum goes."""
        c = self.c
        if not {"tune", "spectrum"} <= self.can:
            return
        was = c.last("state")
        c.want("spectrum")
        first = c.wait(lambda m: m.get("type") == "spectrum", 5)
        if not first:
            return                              # said below, with the other streams
        middle = was["hz"] + int(first["span"] / 4)
        t = time.monotonic()
        a = c.ask(type="tune", hz=was["hz"], centre=middle)
        near = max(1000, first["span"] / 50)
        there = c.wait(lambda m: m.get("type") == "spectrum" and abs(m["hz"] - middle) <= near, 4, t)
        if "centre" not in self.can:
            self.say(a and a["type"] == "done", "it tunes also when it is told where the middle of the spectrum should be", 'told where the middle of the spectrum should be, it doesn\'t tune: skip "centre" if you can\'t do it')
        elif self.say(a and a["type"] == "done" and there, "it puts the middle of its spectrum where it is told", 'its "can" has centre, and the "hz" of its spectrum isn\'t where "centre" was'):
            t = time.monotonic()
            c.ask(type="tune", hz=was["hz"] + int(first["span"] / 8), centre=middle)
            time.sleep(1.5)
            off = [m["hz"] for m in c.all("spectrum", t) if abs(m["hz"] - middle) > near]
            self.say(not off, "and the picture stays there when it is tuned beside it", "tuned a little further with the same centre, the spectrum moves all the same")
        c.ask(type="tune", hz=was["hz"], mode=was["mode"])
        c.want()

    def streams(self):
        c, has = self.c, sorted(self.can & STREAMS)
        t = time.monotonic()
        a = c.want("heard")
        time.sleep(1)
        self.say(a and a["type"] == "done" and not [s for s in STREAMS - {"heard"} if c.all(s, t + 0.8)], "with the screen off (only heard) it sends nothing else", "asked for nothing but heard, as Dashboard does when the screen is off, it " + ("doesn't say done" if not a or a["type"] != "done" else "sends other streams too"))
        c.want()
        if not has:
            return self.skip("meter, spectrum, sound and the rest: it has none")
        t = time.monotonic()
        c.want(*has)
        for s in has:
            m = c.wait(lambda m, s=s: m.get("type") == s, 5, t)
            if not m and s in ("heard", "position", "time"):
                self.skip(f"{s}: none came within 5 s. That may be right; it wasn't checked")
            else:
                self.say(m, f"{s} comes when it is asked for", f"{s} was asked for, and none that can be read came within 5 s")
        count = [s for s in has if (m := c.all(s, t)) and "n" in m[0]]
        late = [s for s in count if c.all(s, t)[0]["n"] != 0 and s != "heard"]
        self.say(not late, "each stream counts from 0", f'the "n" of {", ".join(late)} doesn\'t start at 0 when Dashboard asks for it')
        self.wishes(has, count)
        self.gaps([s for s in has if s in COUNTED])
        own = c.last("position")
        if own and "takes-position" in self.can:
            back = [m for m in c.all("position", 0) if abs(m.get("lat", 0) - PLACE[0]) + abs(m.get("lon", 0) - PLACE[1]) < 0.001]
            self.say(not back, "the position we gave it doesn't come back as its own", "it hands our own position back as if it had measured it")
            a = c.ask(type="position", lat=own["lat"], lon=own["lon"], at=time.time(), origin=own["origin"])
            self.say(a and a["type"] == "refused", "it refuses its own position from us", "it takes its own position back as if it were ours")
        if c.last("time") and "takes-time" in self.can:
            a = c.ask(type="time", at=time.time(), origin=c.last("time")["origin"])
            self.say(a and a["type"] == "refused", "it refuses its own time from us", "it takes its own time back as if it were ours")
        t = time.monotonic()
        a = c.ask(type="ping")
        self.say(a and time.monotonic() - t < 1, "it answers within a second while all of it runs", "while the streams run it needs more than a second for an answer")
        c.want()
        t = time.monotonic() + 1
        time.sleep(2.5)
        still = {s for s in STREAMS if c.all(s, t)}
        self.say(not still, "they end when nobody wants them any more", f"nobody wants them any more, and these still come: {', '.join(sorted(still))}")
        t = time.monotonic()
        c.want(*has)
        time.sleep(2)
        late = [s for s in count if s != "heard" and (m := c.all(s, t)) and m[0].get("n") != 0]
        self.say(not late, "asked for again, they count from 0 again", f'asked for again after a pause, the "n" of {", ".join(late)} goes on from before')
        c.want()
        self.flat()

    def wishes(self, has, count):
        """Another span, fewer points and rows; and a second hello, as after a change of the language or the units."""
        c, steady = self.c, [s for s in count if s in ("meter", "sound", "iq", "supply")]
        if c.last("spectrum"):
            old, t = c.last("spectrum"), time.monotonic()
            wish = {"stream": "spectrum", "span": old["span"] / 2, "points": 100, "per_second": 2}
            others = [s for s in has if s != "spectrum"]
            a = c.want(wish, *others)
            time.sleep(4)
            new = [m for m in c.all("spectrum", t) if m["_t"] > t + 1]
            self.say(a and a["type"] == "done" and c.wait(lambda m: m.get("type") == "spectrum" and m.get("n") == 0, 0.1, t), "a stream with other wishes counts from 0 again", 'asked for another spectrum, it ' + ("doesn't say done" if not a or a["type"] != "done" else 'goes on counting: "n" starts at 0 again with other wishes'))
            self.say(0 < len(new) <= 9, f"asked for 100 points over {old['span'] / 2:.0f} Hz twice a second, it gives {len(base64.b64decode(new[-1]['points'])) if new else 0} over {new[-1]['span'] if new else 0:.0f} Hz",
                     f"asked for a spectrum twice a second, {len(new)} rows came in 3 seconds")
            back = [s for s in steady if any(m.get("n") == 0 for m in c.all(s, t))]
            self.say(not back, "the others go on counting", f'only the spectrum was changed, and the "n" of {", ".join(back)} starts again too')
            c.want(*has)
        time.sleep(1)
        t = time.monotonic()
        a = c.ask(type="hello", speaks=1, program="check.py", settings=self.settings, language="fr", units=["mi", "ft"])
        there = c.wait(lambda m: m.get("type") == "radio" and m.get("name"), 5, t) and c.wait(lambda m: m.get("type") == "state", 5, t)
        c.want(*has)
        time.sleep(2)
        back = [s for s in count if any(m.get("n") == 0 for m in c.all(s, t))]
        gone = [s for s in steady if not c.all(s, t)]
        self.say(a and a["type"] == "done" and there and not back and not gone, "hello may be said again, and nothing ends by it",
                 "Dashboard says hello again when the language or the units change; then " + ("it doesn't answer as it did the first time" if not (a and a["type"] == "done" and there) else f"these start again or end: {', '.join(back + gone)}"))

    def gaps(self, has):
        """Dashboard reads nothing for 4 seconds. What is lost then must show in n."""
        c = self.c
        if not has:
            return
        time.sleep(1)
        whole, t = {}, time.monotonic()
        for s in has:
            m = c.all(s, t - 3)
            whole[s] = max((b["at"] - a["at"] for a, b in zip(m, m[1:])), default=0)
        c.paused = True
        time.sleep(4)
        c.paused = False
        time.sleep(1.5)
        hidden, slips = [], []
        for s in has:
            m = [x for x in c.all(s, t - 3) if "at" in x and "n" in x]
            for a, b in zip(m, m[1:]):
                if b["n"] == a["n"] + 1 and b["at"] - a["at"] > max(1, 3 * whole[s]):
                    hidden.append(s)
                if s != "spectrum" and b["n"] > a["n"]:
                    lasts = len(base64.b64decode(a["data"])) / (2 if s == "sound" else 4) / a["rate"]
                    if abs(b["at"] - a["at"] - lasts * (b["n"] - a["n"])) > 0.3 + 0.1 * (b["at"] - a["at"]):
                        slips.append(s)
        self.say(not hidden, "what is lost while Dashboard is slow leaves a hole in n", f'while Dashboard read nothing, some of its {", ".join(sorted(set(hidden)))} was lost, and "n" doesn\'t show it: count the ones you drop too')
        if not hidden and set(has) - {"spectrum"}:
            self.say(not slips, '"at" goes on by as much as there was to hear', f'the "at" of its {", ".join(sorted(set(slips)))} doesn\'t fit its samples: it is the time of the first sample in the message')

    def flat(self):
        c, t = self.c, time.monotonic()
        a = c.want({"stream": "sound", "flat": True})
        if "flat" in self.can:
            m = c.wait(lambda m: m.get("type") == "sound", 5, t)
            time.sleep(1)
            plain = [m for m in c.all("sound", t) if m.get("flat") is not True]
            self.say(a and a["type"] == "done" and m and not plain, "flat sound comes when it is asked for", "asked for flat sound, it sends " + ("ordinary sound" if m else "none"))
        else:
            time.sleep(1.5)
            self.say(a and a["type"] == "refused" and not c.all("sound", t), "it refuses flat sound, which it doesn't have", "it has no flat sound, and asked for it, it " + ("sends ordinary sound in its place" if c.all("sound", t) else "doesn't refuse"))
        c.want()

    def junk(self):
        c = self.c
        for data in (b"\n", b"hello?\n", b'{"type": "tune", \n', b"[1, 2]\n", b"17\n", b"null\n", b"\xff\xfe\x00\n", b'{"type": 5, "id": "x"}\n', b'{"type": ["tune"]}\n', b'{"type": "tune", "hz": NaN}\n',
                     b"[" * 50000 + b"\n", b'{"type": "tune", "pad": "' + b"x" * 300000 + b'"}\n', b'{"type": "want", "list": 3}\n', b'{"type": "hello"}\n', *((b'{"type": "send", "press": "x", "on": 1}\n',) if self.send else ())):
            c.raw(data)
        a = c.ask(type="ping")
        if not self.say(a and a["type"] == "done", "junk doesn't stop it", "after a few lines of junk it doesn't answer any more" + self.last_words(c)):
            c.end("kill")                           # the rest is checked with a fresh one
            self.c = self.start()
            self.c.wait(lambda m: m.get("type") == "state", 10)

    def page(self, c, hz):
        """Its own page: a finger there, as Dashboard sees it. The numbers go on from the button's: there is one counter."""
        if not self.about.get("page"):
            return
        if not self.page_hold and not self.page_once:
            return self.skip("what its own page may start: not checked. --page-hold and --page-once say what the page sends")

        def touch(data=None, down=True, new=False, **more):
            self.press += new
            c.say(type="page", press=self.press, down=down, **({"data": data} if data else {}), **more)

        def held(seconds, data=None, down=True):
            """The finger stays: Dashboard says so every 250 ms. With `data` it is the page that goes on talking instead."""
            end = time.monotonic() + seconds
            while time.monotonic() < end:
                touch(data, down)
                time.sleep(0.25)

        def over():
            """Whatever still sends ends here, and the next one starts afresh."""
            s = time.monotonic()
            c.say(type="stop")
            c.sending(False, 1.5, s)
            self.free(c, hz)

        c.say(type="page", shown=True)
        if self.page_hold:
            t = time.monotonic()
            touch(new=True)
            touch(self.page_hold)
            held(2.5)
            on = c.sending(True, 0.1, t)
            if not self.say(on and not c.sending(False, 0.1, on["_t"]), "a key held in its page sends for as long as the finger is on it", "a key held in its page, with the finger on it, " + ("stops too soon" if on else "doesn't send")):
                over()
            t = time.monotonic()
            touch(down=False)
            held(1, self.page_hold, down=False)
            self.off(c, 0.8, t, "released", "it ends when the finger leaves the page, whatever the page still says", "the finger has left the page, and it still sends because the page says so")
            over()
            t = time.monotonic()
            touch(new=True)
            touch(down=False)
            time.sleep(0.05)
            touch(self.page_hold, down=False)
            self.say(not c.sending(True, 0.7, t), "a held key doesn't start when the finger has already left", "a held key started just after the finger had left the page: nobody holds it")
            over()
            touch(new=True)
            touch(self.page_hold)
            held(0.5)
            t = time.monotonic()                # the screen hangs: no finger is reported any more, while pings and the page go on
            for _ in range(10):
                touch(self.page_hold)
                c.say(type="ping")
                time.sleep(0.25)
            self.off(c, 0.1, t, "no-repeat", "a held key in the page ends too when Dashboard's screen hangs", "Dashboard's screen hangs and reports no finger any more, and 2 s later it still sends")
            t = time.monotonic()
            held(1)
            self.say(not c.sending(True, 0.3, t), "and it doesn't start again when the screen wakes up", "Dashboard only said that the finger is still down, and it started to send again: that never starts anything")
            over()
            touch(new=True)
            touch(self.page_hold)
            held(0.5)
            t = time.monotonic()
            c.say(type="page", shown=False)
            self.off(c, 0.8, t, "released", "a held key ends when the page goes away", "its page went away, and its held key still sends")
            c.say(type="page", shown=True)
            over()
            self.begin(c)                       # the button's press is the page's next one: that number is used up
            over()
            t = time.monotonic()
            touch(self.page_hold)
            self.say(not c.sending(True, 0.7, t), "a press that started something with the button starts nothing in the page", "the page started a sending with a press that Dashboard's own button had already used")
            over()
        if self.page_once:
            t = time.monotonic()
            touch(new=True)
            touch(down=False)
            time.sleep(0.1)
            touch(self.page_once, down=False)
            ok = c.sending(True, 1, t)
            self.say(ok, "a tap in its page starts a longer sending, just after the finger has left it", "a tap in its page doesn't start the sending: the finger may have left up to 0.3 s before")
            if ok:
                t = time.monotonic()
                c.say(type="page", shown=False)
                self.say(not c.sending(False, 1.5, t), "it goes on when the page goes away", "a longer sending ended because its page went away")
                c.say(type="page", shown=True)
                t = time.monotonic()
                touch(down=True, new=True)
                self.say(not c.sending(False, 0.5, t), "and when the page is touched again", "a longer sending ended because its page was touched")
                touch(down=False)
                t = time.monotonic()
                c.say(type="stop")
                self.off(c, 1, t, "stop", "Stop ends it", "Stop doesn't end what its page has started")
            t = time.monotonic()
            touch(new=True)
            touch(self.page_once)
            c.sending(True, 1, t)
            c.say(type="stop")
            c.sending(False, 1, t)
            t = time.monotonic()
            touch(self.page_once)
            self.say(not c.sending(True, 0.7, t), "one press starts one sending, no more", "one press in its page started two sendings")
            over()
            t = time.monotonic()
            touch(new=True)
            touch(down=False)
            time.sleep(0.8)
            touch(self.page_once, down=False)
            self.say(not c.sending(True, 0.7, t), "a tap that is long over starts nothing", "0.8 s after the finger had left the page it still started a sending: 0.3 s is the limit")
            over()
            t = time.monotonic()
            touch(new=True)
            touch(self.page_once)
            ok = c.sending(True, 1, t)
            t = time.monotonic()                # Dashboard hangs: no ping comes any more, and nobody can press Stop
            off = c.sending(False, 5, t)
            self.say(ok and off, "a longer sending ends too when nothing comes from Dashboard any more", "nothing came from Dashboard for 5 seconds, not even a ping, and a longer sending still went on")
            over()
            t = time.monotonic()
            touch(new=True)
            touch(self.page_once)
            touch(down=False)
            c.sending(True, 1, t)
            while not (off := c.sending(False, 0.9, t)) and time.monotonic() < t + 15:
                c.say(type="ping")
            if off:
                self.say(off.get("ended") == "done", "a longer sending that comes to its end says done", f'nobody ended a longer sending, it came to its end, and its "ended" is {off.get("ended")}, not done')
            else:
                self.skip("how a longer sending ends by itself: this one takes more than 15 s")
                over()

    # ---- sending
    def hold(self, c, seconds, press):
        """The finger stays on the button."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            c.say(type="send", press=press, on=True)
            time.sleep(0.25)

    def begin(self, c):
        self.press += 1
        t = time.monotonic()
        a = c.ask(type="send", press=self.press, on=True)
        self.why = "no answer came" if not a else a.get("why") or 'it said done, but no "state" said that it sends'
        return a and a["type"] == "done" and c.sending(True, 1.5, t)

    def free(self, c, hz):
        """It isn't sending behind our back: then it would refuse to be tuned."""
        a = c.ask(type="tune", hz=hz) if "tune" in self.can else {"type": "done"}
        return a and a["type"] == "done"

    def quiet(self, c, seconds, since):
        """It stops within `seconds`, and stays quiet for a second after that."""
        off = c.sending(False, seconds, since)
        return off and not c.sending(True, 1, off["_t"] + 0.01) and off

    def off(self, c, seconds, since, word, good, wrong):
        """Said as `good` when it stops within `seconds`, stays quiet, and gives the right reason."""
        m = self.quiet(c, seconds, since)
        return self.say(m and m.get("ended") == word, good, f'it ended, and its "ended" is {m.get("ended")}, not {word}' if m else wrong)

    def sends(self):
        if "send" not in self.can:
            return
        if not self.send:
            return self.skip("sending: not checked. Read what --send does before you use it")
        c, lo, hi = self.c, *self.radio["sends"][0]
        was, hz = c.last("state"), self.hz or int(lo + hi) // 2
        if "tune" in self.can:
            c.ask(type="tune", hz=hz)
        if not self.say(self.begin(c), "it sends while the button is held", f"it was asked to send on {hz} Hz and didn't: {self.why}"):
            return
        t = time.monotonic()
        self.hold(c, 2.5, self.press)
        self.say(not c.sending(False, 0.1, t), "it goes on for as long as the button is held", "it stopped although the button was still held")
        if "tune" in self.can:
            a = c.ask(type="tune", hz=hz + 1000, seconds=1)
            c.say(type="send", press=self.press, on=True)
            self.say(a and a["type"] == "refused", "it doesn't move while it sends", "it changes the frequency in the middle of sending")
        t = time.monotonic()
        a = c.ask(type="hello", speaks=1, program="check.py", settings=self.settings, language="en", units=UNITS, seconds=1)
        self.hold(c, 0.6, self.press)
        self.say(a and a["type"] == "done" and not c.sending(False, 0.1, t), "a second hello doesn't end it", "Dashboard said hello again because the units had changed, and the sending ended")
        t = time.monotonic()
        c.say(type="send", press=self.press, on=False)
        self.off(c, 0.8, t, "released", "it ends when the button is let go", "the button was let go, and 0.8 s later it still sends")

        self.begin(c)
        self.hold(c, 1, self.press)
        t = time.monotonic()
        self.off(c, 2, t, "no-repeat", "it ends by itself when it hears no more from the button", "nobody holds the button any more (Dashboard hangs, say), and 2 s later it still sends")
        t = time.monotonic()
        self.hold(c, 1, self.press)
        free = self.free(c, hz)
        a = c.ask(type="send", press=self.press, on=True)
        if a and a["type"] == "refused":
            a = c.ask(type="send", press=self.press - 1, on=True)
        self.say(a and a["type"] == "refused" and free and not c.sending(True, 0.5, t), "a press that is over doesn't start it again", "it started again from a press that was over: a program that woke up again could key the radio")

        self.begin(c)
        t = time.monotonic()
        for _ in range(300):
            c.say(type="ping")
        c.say(type="stop")
        t2 = time.monotonic()
        self.hold(c, 1, self.press)
        off, free = c.sending(False, 1.5, t), self.free(c, hz)
        self.say(off and off["_t"] - t2 < 1 and off.get("ended") == "stop" and free and not c.sending(True, 0.5, off["_t"] + 0.01), "Stop ends it within a second, even with the finger still on the button", "Stop doesn't end it within a second, or the held button starts it again, or \"ended\" doesn't say stop")

        self.press += 1
        t = time.monotonic()
        c.raw(b"".join(json.dumps({"type": "send", "press": self.press, **m}).encode() + b"\n" for m in ({"id": 9001, "on": True}, {"on": False})))
        time.sleep(1.5)
        self.say(not c.last("state").get("sending"), "a very short press doesn't leave it on", "pressed and let go at once, it stays on")

        self.begin(c)
        c.want(*sorted(self.can & STREAMS))
        c.paused, wall = True, time.time()          # Dashboard hangs: it reads nothing more, and nothing more comes from the button
        for _ in range(400):
            c.say(type="ping", id=8000)
        time.sleep(4)
        t, c.paused = time.monotonic(), False
        off = c.sending(False, 2, t)
        self.say(off and off["at"] < wall + 2.5, "it ends too when Dashboard hangs and reads nothing more", "Dashboard stopped reading, and it went on sending: never let a full output hold up the rest")
        c.want()
        self.page(c, hz)
        if "tune" in self.can:
            c.ask(type="tune", hz=was["hz"], mode=was["mode"])

        for how, what in (("close", "Dashboard goes away"), ("kill", "the connector itself is killed"),
                          ("logout", "a logout ends it and all it started at once"), ("oom", "memory runs out and the system kills it whole")):
            if how in ("logout", "oom") and not os.path.isdir("/proc"):
                self.skip(f"when {what}: not checked, since the programs it started can't be found on this system")
                continue
            c = self.start()
            c.wait(lambda m: m.get("type") == "radio", 10)
            if "tune" in self.can:
                c.ask(type="tune", hz=hz)
            on, t = self.begin(c), time.monotonic()
            code, left = c.end(how)
            took = time.monotonic() - t
            time.sleep(1)                       # Dashboard's first wait after a crash
            again = self.start()
            s = again.wait(lambda m: m.get("type") == "state", 10)
            quiet = s and not s["sending"]
            t = time.monotonic()
            again.say(type="stop")              # first of all: a radio that still sends isn't tuned
            again.sending(False, 3, t)
            again.ask(type="tune", hz=was["hz"], mode=was["mode"])
            again.end()
            if how == "oom" and not c.unit and on and code is not None and not left and s and s["sending"]:
                self.skip(f"when {what}, the radio goes on sending: no program is left to end it, only the radio's own transmit timer. Set that timer")
                continue
            if on and code is not None and not left and quiet and took > 3:
                self.skip(f"when {what}: its last program ended only after {took:.1f} s. Watch the radio: it must be quiet within 1 s, or in the time that the radio itself guarantees")
                continue
            self.say(on and code is not None and not left and quiet, f"nothing is left sending when {what} (the last program ended after {took:.1f} s)",
                     f"when {what} while it sends: " + ("it couldn't be started to try" if not on else "it goes on running" if code is None or left else "the radio is still sending" + (". Its guard belongs in a unit of its own" if how == "oom" else "")))

    def endings(self):
        c = self.start(hello=False)
        t = time.monotonic()
        c.say(type="stop")
        self.say(c.sending(False, 1.5, t), "Stop is answered also before hello", "Stop before hello isn't answered with a state within 1.5 s: it counts in any state")
        c.end("close")
        c = self.start()
        c.wait(lambda m: m.get("type") == "radio" and m.get("name"), 10)
        c.end("kill")
        time.sleep(1)                           # Dashboard starts it again after 1, 2, 5, 10, then 30 s, and gives up at five crashes in ten minutes
        c = self.start()
        m = c.wait(lambda m: m.get("type") == "radio" and m.get("name"), 10)
        self.say(m, "killed and started again a second later, it finds its radio", "killed, and started again a second later, it doesn't find its radio within 10 s: does something still hold the cable?" + self.last_words(c))
        code, left = c.end()
        self.say(code == 0 and not left, "it ends when it is told to, and leaves nothing running", "after bye it " + ("still runs" if code is None else "leaves another program running" if left else f"ends with the error {code}" + self.last_words(c)))
        c = self.start(speaks=99)
        self.say(c.hello and c.hello["type"] == "refused", "it refuses to talk in a version it doesn't know", "asked to speak version 99, it doesn't refuse")
        code, left = c.end("close")
        self.say(code is not None and not left, "it ends when its input ends", "its input ended, and it still runs: it would keep the radio's cable")

    def run(self):
        try:
            return self.parts()
        finally:
            self.shut()                         # also when it gave up early, or after Ctrl-C

    def parts(self):
        print(f"Checking {self.folder}" + (", only listening" if self.band else ""))
        ok = self.file() and self.meet()
        if self.band:
            try:
                for part in (self.tunes, self.others, self.streams) if ok else ():
                    part()
            except KeyboardInterrupt:
                self.say(False, "", "stopped before the end")
            except Somebody:
                pass                            # put_back sees nothing to put back
            finally:
                for s in STOPS:
                    signal.signal(s, signal.SIG_IGN)
                try:
                    self.put_back()
                except Somebody:
                    pass
            if self.hand:
                print("  --     somebody uses the radio: stopped, and nothing is put back")
                self.c.end()
                return 3
            if self.talks:
                self.c = self.talks[-1]
                self.over()
        elif ok:
            for part in (self.tune, self.others, self.positions, self.centre, self.streams, self.junk, self.sends, self.endings):
                part()
        if self.talks:
            wrong = list(dict.fromkeys(w for t in self.talks for w in t.wrong))
            self.say(not wrong, "every line it sent is a proper message", "; ".join(wrong[:5]))
        print(f"{self.good} right, {self.bad} wrong, {self.open} not checked")
        return 1 if self.bad else 0


class Somebody(Exception):
    """at the radio itself"""


STOPS = (signal.SIGINT, signal.SIGTERM, signal.SIGHUP)


def stopped(*_):
    raise KeyboardInterrupt


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("folder")
    a.add_argument("--send", action="store_true")
    a.add_argument("--hz", type=int)
    a.add_argument("--listen-only", action="store_true")
    a.add_argument("--band", default=BAND, metavar="LOW-HIGH")
    a.add_argument("--log", type=argparse.FileType("w"), metavar="FILE")
    a.add_argument("--set", action="append", default=[], metavar="NAME=VALUE")
    a.add_argument("--page-hold", type=json.loads, metavar="JSON")
    a.add_argument("--page-once", type=json.loads, metavar="JSON")
    o = a.parse_args()
    lo, _, hi = o.band.partition("-")
    band = (int(lo), int(hi)) if o.listen_only else None
    if band and (o.send or band[1] - band[0] < 50 * near(band[1])):
        a.error("--listen-only goes without --send, and a band needs 25 kHz at least, or 250 kHz over 30 MHz")
    for s in STOPS if band else ():
        signal.signal(s, stopped)
    settings = {}
    for s in o.set:
        k, _, v = s.partition("=")
        settings[k] = {"true": True, "false": False}.get(v, v)
    return Check(o.folder.rstrip("/"), settings, o.send, o.hz, o.page_hold, o.page_once, band, o.log).run()


if __name__ == "__main__":
    sys.exit(main())

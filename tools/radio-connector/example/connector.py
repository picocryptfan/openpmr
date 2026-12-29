#!/usr/bin/env python3
"""A radio connector for a radio that doesn't exist. Copy it and put your own radio's commands where "the radio" is.

Dashboard starts this program and talks to it over standard input and output: one message a line, each a JSON object with
a "type". Nothing else may be printed there; notes for yourself go to sys.stderr. Try: python3 check.py example --send"""
import base64
import json
import math
import os
import queue
import random
import sys
import threading
import time

LONGEST = 65536         # bytes in a line, both ways
HOLD = 1.0              # seconds: a held key ends this long after the last sign of the finger
SLIDE = 0.3             # seconds after the finger has left a page in which a tap there may still start a message
ALONE = 3.0             # seconds without a word from Dashboard, which says something every second while we send
TICK = 0.1              # seconds of sound, raw signal and spectrum in one message
STREAMS = ("meter", "spectrum", "sound", "iq", "supply", "position", "time", "heard")
# ---- the radio: what it can do, in Hz
NAME = "Made-up radio"
MODES = ["LSB", "USB", "CW", "AM", "FM"]
HEARS = [[100_000, 30_000_000], [144_000_000, 148_000_000]]
SENDS = [[7_000_000, 7_300_000], [144_000_000, 148_000_000]]
SPANS = [24_000, 48_000, 96_000, 192_000]       # the widths its spectrum can have
ORIGIN = "made-up-radio-gps"                    # the name of its own GPS: it goes with every position it measures


def wave(rate, hz, parts):
    """TICK seconds of a tone as 16-bit numbers, low byte first; two parts are I and Q."""
    return base64.b64encode(b"".join(int(3000 * math.cos(2 * math.pi * (i * hz / rate - p / 4))).to_bytes(2, "little", signed=True)
                                     for i in range(int(rate * TICK)) for p in range(parts))).decode()


SOUND, FLAT, IQ = wave(12000, 600, 1), wave(24000, 600, 1), wave(48000, 1000, 2)
inbox, outbox, count = queue.Queue(), queue.Queue(), dict.fromkeys(STREAMS, 0)


def tell(**message):
    """Hand a message to the writer. A slow Dashboard loses some of the streams, never anything else, and never holds us up."""
    kind = message["type"]
    if kind in STREAMS:
        message["n"], count[kind] = count[kind], count[kind] + 1        # one that is dropped is counted too: the hole shows it
        if outbox.qsize() >= 50 and kind != "heard":                    # what was heard may be a distress call
            return
    outbox.put(message)


def write():
    while True:                     # it ends with an error when Dashboard is gone; the reader notices that too
        print(json.dumps(outbox.get()), flush=True)


def read():
    """What isn't a message is skipped. The end of the input means Dashboard is gone."""
    f = sys.stdin.buffer
    while line := f.readline(LONGEST + 1):
        if len(line) > LONGEST:
            while line and not line.endswith(b"\n"):
                line = f.readline(LONGEST)
            continue
        try:
            message = json.loads(line)
        except (ValueError, RecursionError):
            continue
        if isinstance(message, dict):
            inbox.put(message)
    inbox.put(None)


def inside(ranges, hz):
    return isinstance(hz, (int, float)) and any(low <= hz <= high for low, high in ranges)


class Connector:
    def __init__(self):
        self.met, self.there = False, True      # hello was said; the radio is plugged in
        self.hz, self.mode, self.width, self.middle, self.power = 7_100_000, "LSB", 2400, 7_100_000, 5
        self.want, self.next, self.tick, self.at = {}, 0.0, 0, 0.0
        self.last = {}                          # what there may be nothing to say about yet: moved_by, used_at, ended
        self.press = 0                          # the newest press that started something, or is over
        self.key, self.until, self.word = None, 0.0, 0.0        # what sends ("button", "page", "message"), its end, Dashboard's last word
        self.touch, self.down, self.lifted = 0, False, 0.0      # the last touch in our page

    def state(self):
        tell(type="state", at=time.time(), hz=self.hz, mode=self.mode, width=self.width, sending=self.key is not None,
             by="this screen" if self.key else None, controls={"power": self.power},
             **{k: v for k, v in self.last.items() if k != "ended" or not self.key})

    # ---- sending
    def start(self, key, press, seconds):
        if press <= self.press:
            return "That press is over. Press again."
        if self.key:
            return "The radio is sending already."
        if not inside(SENDS, self.hz):
            return "The made-up radio can't send on this frequency."
        self.press, self.key, self.until = press, key, time.monotonic() + seconds   # the radio: start sending
        self.state()

    def unkey(self, why):
        if self.key:
            self.key, self.last["ended"] = None, why
        self.state()                            # the radio: stop sending, whoever started it

    # ---- one function for each message; it returns None when it is done, or why not, in words for the person at the screen
    def do_hello(self, m):
        """Also said again, when the language or the units change: nothing ends by it, neither a stream nor the sending."""
        if m.get("speaks") != 1:
            return "This connector speaks version 1 only."
        self.met, self.there = True, m.get("settings", {}).get("plugged_in") is not False
        if not self.there:
            return tell(type="radio", name=None, why="The made-up radio isn't plugged in.")
        tell(type="radio", name=NAME, maker="Nobody", modes=MODES, hears=HEARS, sends=SENDS,
             can=["tune", "centre", "send", "flat", "takes-position", "takes-time", *STREAMS],
             controls=[{"id": "power", "name": "Power", "kind": "number", "low": 1, "high": 10, "step": 1, "unit": "W"}])
        self.state()

    def do_tune(self, m):
        hz, mode, width, middle = m["hz"], m.get("mode") or self.mode, m.get("width") or self.width, m.get("centre") or self.middle
        if self.key:
            return "The radio is sending, so it stays where it is."
        if not inside(HEARS, hz):
            return "The made-up radio doesn't cover that frequency."
        if mode not in MODES:
            return f"The made-up radio has no mode called {str(mode)[:12]}."
        if not inside([[100, 20_000]], width):
            return "The made-up radio can't make its filter that wide."
        self.middle = int(middle)
        self.mode, self.width, self.hz = mode, int(width), int(hz)      # the radio: the mode first, since some move when it changes
        self.last["moved_by"] = "dashboard"
        self.state()

    def do_set(self, m):
        if m["control"] != "power":
            return "The made-up radio has no such control."
        if not inside([[1, 10]], m["value"]):
            return "The power goes from 1 to 10 W."
        self.power = m["value"]                 # the radio: set the power
        self.state()

    def do_send(self, m):
        press = int(m["press"])
        if m["on"] is not True:                 # the finger is up: this press, and every one before it, is over
            self.press = max(self.press, press)
            return self.unkey("released") if self.key == "button" else None
        if m.get("id") is not None:
            return self.start("button", press, HOLD)
        if self.key == "button" and press == self.press:        # the finger is still there; this never starts anything
            self.until = time.monotonic() + HOLD

    def do_stop(self, m):
        self.unkey("stop")

    def do_want(self, m):
        """All of the list or nothing: a wish that can't be met at all makes an error here, before anything has changed."""
        want = {}
        for w in m["list"]:
            w = w if isinstance(w, dict) else {"stream": w}
            span, points, often = float(w.get("span", 96_000)), int(w.get("points", 256)), float(w.get("per_second", 4))
            if w["stream"] in STREAMS:          # the nearest we can give, and the wish itself, to see whether it is a new one
                want[w["stream"]] = (min(SPANS, key=lambda s: abs(s - span)), min(max(points, 16), 1000), round(1 / TICK / min(max(often, 0.5), 10)), w)
        for s in want:
            if want[s] != self.want.get(s):
                count[s] = 0
        self.want = want

    def do_position(self, m):
        if m["origin"] == ORIGIN:
            return "That position came from this radio's own GPS."
        float(m["lat"]), float(m["lon"])        # the radio: here is where we are

    def do_time(self, m):
        return "That time came from this radio's own GPS." if m["origin"] == ORIGIN else None     # the radio: set the clock

    def do_page(self, m):
        """From our own page. "press" and "down" are what Dashboard itself saw of the finger, so a script can't pretend."""
        now, press, down, data = time.monotonic(), m.get("press") or 0, m.get("down") is True, m.get("data")
        if press > self.touch:                  # a new touch: the finger before it is lost sight of
            self.touch, self.down, self.lifted = press, down, now - SLIDE
            if self.key == "page":
                self.unkey("released")
        if self.down and not down:
            self.down, self.lifted = False, now
        if self.key == "page" and (not self.down or m.get("shown") is False):
            self.unkey("released")
        if self.key == "page" and "data" not in m and press == self.press:
            self.until = now + HOLD             # Dashboard repeats this while the finger is down; what the page itself says doesn't count
        if not isinstance(data, dict):
            return None
        if data.get("what") == "time":
            return tell(type="page", data={"clock": time.strftime("%H:%M:%S")})
        if data.get("what") == "knob":          # as if a hand had turned the radio's own knob
            self.hz, self.last["moved_by"], self.last["used_at"] = self.hz + 1000, "radio", time.time()
            return self.state()
        if data.get("what") not in ("talk", "message"):
            return "The made-up radio's page asked for something unknown."
        if data["what"] == "talk" and data["on"] is not True:
            return self.unkey("released") if self.key == "page" else None
        if press != self.touch or not self.down and (data["what"] == "talk" or now - self.lifted >= SLIDE):
            return "Only a finger on the screen can start that."
        return self.start("page", press, HOLD) if data["what"] == "talk" else self.start("message", press, 8)

    def do_ping(self, m):
        pass                                    # being answered is all it wants

    def take(self, m):
        kind, number = m.get("type"), m.get("id") if isinstance(m.get("id"), int) else None
        do = getattr(self, f"do_{kind}", None) if isinstance(kind, str) else None
        try:
            if not do:
                why = "The made-up radio doesn't know that message."
            elif not self.met and kind not in ("hello", "stop"):
                why = "Dashboard must say hello first."
            elif not self.there and kind in ("tune", "set", "send", "page"):
                why = "The made-up radio isn't plugged in."
            else:
                why = do(m)
        except (KeyError, TypeError, ValueError, AttributeError, OverflowError):
            why = "Something is missing or wrong in that message."
        if number is not None:
            tell(type="refused", id=number, why=why) if why else tell(type="done", id=number)
        elif why and kind == "page":
            tell(type="page", data={"why": why})

    def streams(self):
        """What Dashboard asked for, a tick's worth of it. All of it is made up."""
        now, noise, due = time.time(), (lambda: random.uniform(-3, 3)), self.tick % 5 == 0
        self.tick, self.at = self.tick + 1, self.at + TICK
        if abs(now - self.at) > 0.5:            # the first time, after a pause, and when somebody has set the clock
            self.at = now
        if "sound" in self.want:
            flat = self.want["sound"][3].get("flat") is True
            tell(type="sound", at=self.at, rate=24000 if flat else 12000, flat=flat, data=FLAT if flat else SOUND)
        if "iq" in self.want:
            tell(type="iq", at=self.at, hz=self.hz, rate=48000, data=IQ)
        if "spectrum" in self.want and self.tick % self.want["spectrum"][2] == 0:      # one byte a point: level = low + step x byte
            span, points = self.want["spectrum"][:2]
            middle = self.middle if abs(self.middle - self.hz) < span / 2 else self.hz
            peak = (self.hz - middle + span / 2) / span * points
            row = bytes(int(40 + noise() + 80 * math.exp(-((i - peak) / 3) ** 2)) for i in range(points))
            tell(type="spectrum", at=self.at, hz=middle, span=span, low=-140, step=0.5, points=base64.b64encode(row).decode())
        if due and "meter" in self.want:
            tell(type="meter", at=now, **({"watts": self.power, "swr": 1.3} if self.key else {"dbm": round(-95 + noise(), 1)}))
        if due and "supply" in self.want:
            tell(type="supply", at=now, volts=12.6)
        if due and "position" in self.want:
            tell(type="position", lat=45.0, lon=-30.0, at=now, accuracy_m=10, origin=ORIGIN)
        if due and "time" in self.want:
            tell(type="time", at=now, accuracy_s=0.1, origin=ORIGIN)
        if due and "heard" in self.want:        # "test" keeps the made-up ship from looking real
            tell(type="heard", key="made-up-ship", what="ship", by="made up", at=now, name="Made-up ship", text="Nobody sent this",
                 lat=45.1, lon=-30.1, place="sent", certain="yes", test=True)

    def run(self):
        for work in (read, write):
            threading.Thread(target=work, daemon=True).start()
        while True:
            try:
                m = inbox.get(timeout=0.02)
            except queue.Empty:
                m = {}
            if m is None or m.get("type") == "bye":
                break
            now = time.monotonic()              # it stands still while the computer sleeps, and nobody can set it
            if m:
                self.word = now
                self.take(m)
            if self.key and now > self.until:   # no sign of the finger, or the message is through
                self.unkey("done" if self.key == "message" else "no-repeat")
            if self.key and now - self.word > ALONE:
                self.unkey("no-repeat")
            if now >= self.next:
                self.next = max(self.next, now - 1) + TICK
                self.streams()
        self.unkey("no-repeat")                 # whatever ended it, nothing is left sending
        time.sleep(0.2)
        os._exit(0)


Connector().run()

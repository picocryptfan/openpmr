#!/usr/bin/env python3
"""A radio connector for every radio that Hamlib knows. It runs Hamlib's program rigctl on a pipe, so there is no port that
anything else could reach. With an address in its settings it uses a rigctld that is already running, to share the radio.

Four parts, so that a slow radio never holds up Stop longer than one question:
  the main loop   tunes, and asks the radio every half second what it is set to
  Sender          everything about sending; its questions go before those of the main loop
  the guard       a second small program that ends the sending if this one is killed (Hamlib itself doesn't: a radio keyed by a
                  program that then goes away stays keyed; tried with Hamlib 4.7.2). It has a systemd unit of its own, so it lives
                  on when memory runs out and the system kills everything in this program's unit
  the keeper      one more, for each rigctl: it ends that when it outlives this program. When the radio's port has gone, a rigctl
                  can go round and round at full speed, and then it heeds neither the end of its input nor SIGTERM. Seen with
                  Hamlib 4.7.2 (the PMR-171 and the FT-817) and a 5.0.0~git (the FT-817). A rigctld does the same with both,
                  and has no keeper: whoever starts one has to end it

Words on its command line, for a radio that is only listened to, and for a Dashboard far away:
  --listen-only     it can't send, whatever it is told: no Sender and no guard run, and Line.put lets only LISTENS through
  --alone SECONDS   it ends by itself, and not with 0, when nothing at all has come in for so long though the pipe is still open:
                    for a Dashboard on another computer, whose line may die without a word
  --settings FILE   the settings are the JSON object in this file, and those that hello brings don't count (see far.py)"""
import contextlib
import json
import os
import queue
import re
import select
import shlex
import signal
import socket
import subprocess
import sys
import threading
import time

LONGEST = 65536
ENDS = {signal.SIGTERM, signal.SIGINT, signal.SIGHUP}     # what a logout or a closed terminal sends to every program at once
# A systemd unit of its own. When memory runs out the system kills a whole unit, whatever sessions are in it. systemd-run turns into
# the program itself: the same number, the same pipes. Since systemd 254 it can fill in ${NAME} and make $$ into $ in the program's
# words; told not to, it leaves them alone, and an older one, which doesn't know that word, ends at once
APART = ["systemd-run", "--user", "--scope", "--quiet", "--collect", "--slice=app.slice"]
WAYS = ([*APART, "--expand-environment=no", "--"], [*APART, "--"], [])
KEEP = 12               # seconds that a rigctl may outlive this program; the guard may need it for 10
HOLD = 1.0
EVERY = 0.5             # seconds between two looks at the radio
AGAIN = 3               # seconds before the next try when there is no radio
PATIENCE = 10           # seconds for one answer; after that Hamlib counts as stuck and is started again
PROMPT = b"Rig command: "       # rigctl says this when it is ready for the next question
# A radio with only one of the two calls it by the second name, also when it was told the first. Not PKTUSB and PKTLSB, nor USB
# and LSB: those are two sides of the frequency, and a radio on the other one didn't do what it was told.
ONE_OF = {"CW": "CWR", "RTTY": "RTTYR", "PSK": "PSKR", "PKTFM": "PKTFMN", "FM-D": "PKTFMN"}
METERS = {"STRENGTH": "over_s9_db", "RFPOWER_METER_WATTS": "watts", "SWR": "swr"}
SETTINGS = ("model", "port", "speed", "more", "address")
LISTEN_ONLY = "--listen-only" in sys.argv[1:]
# All that Hamlib may ever hear with --listen-only: questions, a frequency, a mode, and the end of a sending. Never "T 1".
LISTENS = re.compile(r"[fmt]|l [A-Z_]+|F \d+|M [A-Za-z0-9-]+ \d+|T 0|\\(chk_vfo|get_cache|dump_caps|dump_state|set_cache \d+)")
# Words for rigctl itself. Any other could be an order: rigctl takes them on its command line too.
HARMLESS = re.compile(r"(-C|--set-conf=)[a-z_]+=[A-Za-z0-9_.]+|--civaddr=[0-9A-Fa-fx]+")

inbox, outbox, count = queue.Queue(), queue.Queue(), {"meter": 0, "supply": 0}


def tell(**message):
    kind = message["type"]
    if kind in count:
        message["n"], count[kind] = count[kind], count[kind] + 1        # one that is dropped is counted too
        if outbox.qsize() >= 50:
            return
    outbox.put(message)


def write():
    while True:
        try:
            sys.stdout.write(json.dumps(outbox.get()) + "\n")
            sys.stdout.flush()
        except OSError:
            return


class NoRadio(Exception):
    """Why there is no radio, in words for the person at the screen."""


def mhz(hz):
    return f"{hz / 1e6:.3f} MHz"


def near(hz):
    """How far from the frequency it was told a radio may end up: some round it."""
    return 500 if hz < 30e6 else 5000


def inside(ranges, hz):
    return not ranges or any(low <= hz <= high for low, high in ranges)


class Line:
    """The way to Hamlib. One question at a time: the next goes out only after the last answer is in."""

    def __init__(self, settings):
        self.settings, self.address = settings, settings.get("address") or ""
        self.memory = 1000      # ms: for so long Hamlib repeats what it was told or heard last, without asking the radio
        self.lock, self.hurry = threading.RLock(), threading.Event()    # hurry: the Sender has something to say, so the rest waits
        self.p = self.s = self.keeper = None
        self.over = False                                               # nobody opens it again
        self.into, self.out = -1, -1                                    # where questions go in, and answers come out
        self.open()

    def open(self):
        with self.lock:
            self.close()
            if self.over:
                raise OSError("given up")
            if self.address:
                host, _, port = self.address.rpartition(":")
                self.s = socket.create_connection((host or "127.0.0.1", int(port)), 3)
                self.into = self.out = self.s.fileno()
                return
            s = self.settings
            words, more = [w for key, flag in (("port", "-r"), ("speed", "-s")) if s.get(key) for w in (flag, s[key])], shlex.split(s.get("more") or "")
            if LISTEN_ONLY and not all(HARMLESS.fullmatch(w) for w in more):
                raise NoRadio("While only listening, the words for rigctl may be only --set-conf=name=value and --civaddr=number.")
            # Its own session, so that nothing aimed at this program hits it: the guard still needs it
            self.p = subprocess.Popen(["rigctl", "-m", s["model"], *words, *more], stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE, start_new_session=True)
            self.into, self.out = self.p.stdin.fileno(), self.p.stdout.fileno()
            self.keep()
            self.until(PROMPT, 15)

    def keep(self):
        """Starts the keeper of this rigctl. Its input ends when this program does, however that happens."""
        try:
            fd = os.pidfd_open(self.p.pid)      # it stands for this one program, also when the number is given out again
        except (AttributeError, OSError):       # not Linux, or one older than 5.3, or a sandbox that says no: no keeper, but a radio
            return
        was = signal.pthread_sigmask(signal.SIG_BLOCK, ENDS)
        try:
            self.keeper = subprocess.Popen([sys.executable, "-I", os.path.abspath(__file__), "--keeper", str(fd)], stdin=subprocess.PIPE,
                                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True, pass_fds=(fd,))
        finally:
            signal.pthread_sigmask(signal.SIG_SETMASK, was)
            os.close(fd)

    def close(self):
        """Lets go of the cable: rigctl ends by itself when its input does."""
        if self.s:
            self.s.close()
        if self.p:
            with contextlib.suppress(OSError):
                self.p.stdin.close()
            try:
                self.p.wait(2)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait()
            self.p.stdout.close()
        if self.keeper:                                                 # it ends with rigctl
            self.keeper.stdin.close()
            self.keeper.wait()
        self.s = self.p = self.keeper = None

    def until(self, mark, seconds):
        """What comes up to the mark, or OSError. After one that came too late nothing fits together any more, so it is ended."""
        got, end = b"", time.monotonic() + seconds
        while not got.endswith(mark) and not (got.endswith(b"\n") and got.splitlines()[-1].startswith(b"RPRT ")):
            if not select.select([self.out], [], [], max(0, end - time.monotonic()))[0]:
                if self.p:
                    self.p.kill()
                raise OSError("Hamlib doesn't answer")
            piece = os.read(self.out, 65536)
            if not piece:
                raise OSError("Hamlib has gone")
            got += piece
        return got.decode(errors="replace")

    def put(self, words, plus=""):
        """The one place where anything goes to Hamlib (but for the guard, which only ends a sending)."""
        if LISTEN_ONLY and not LISTENS.fullmatch(words):
            raise ValueError("only listening")
        os.write(self.into, f"{plus}{words}\n".encode())

    @contextlib.contextmanager
    def turn(self):
        """The main loop lets the Sender go first."""
        end = time.monotonic() + 5
        while self.hurry.is_set() and threading.current_thread().name != "sender" and time.monotonic() < end:
            time.sleep(0.005)
        with self.lock:
            if not self.s and not self.p:
                raise OSError("not connected")
            yield

    def lines(self, question, seconds=PATIENCE):
        """The lines of the answer, or None if Hamlib calls it an error."""
        with self.turn():
            if self.address:                    # with the plus, rigctld answers in the words of rigctl, and ends with RPRT
                self.put(question, "+")
                *got, last = self.until(b"\0", seconds).strip().splitlines()
                return got[1:] if last.strip() == "RPRT 0" else None
            self.put(question)
            got = [ln for ln in self.until(PROMPT, seconds)[:-len(PROMPT)].splitlines() if ln.strip()]
            if got and got[0].strip() == question:      # some builds repeat the question
                got = got[1:]
            return None if any("error = " in ln for ln in got) else got

    def with_vfo(self):
        """Was rigctld started with --vfo? This one answer has no end mark."""
        with self.turn():
            self.put("\\chk_vfo")
            return self.until(b"\n", PATIENCE).strip().endswith("1")

    def ask(self, question, seconds=PATIENCE):
        """The values of a short answer, such as ["USB", "2400"], or None if the radio can't say."""
        got = self.lines(question, seconds)
        return [ln.split(": ", 1)[-1].strip() for ln in got] if got else None

    def do(self, order, seconds=PATIENCE):
        """False if Hamlib calls it an error. True means little: only reading back shows what the radio did."""
        return self.lines(order, seconds) is not None

    def value(self, level):
        try:
            return float(self.ask(f"l {level}")[0])
        except (TypeError, ValueError):
            return None

    def fresh(self, question, seconds=PATIENCE):
        """The answer from the radio itself. From its memory, Hamlib says yes also when the radio didn't do what it was told."""
        with self.turn():
            self.do("\\set_cache 0", seconds)
            got = self.ask(question, seconds)
            self.do(f"\\set_cache {self.memory}", seconds)
            return got

    def quiet(self):
        """Ends the sending. True when the radio agrees, or can't tell."""
        self.do("T 0", 3)
        return self.fresh("t", 3) in (None, ["0"])


class Sender(threading.Thread):
    def __init__(self, app, line):
        super().__init__(name="sender", daemon=True)
        self.app, self.line = app, line
        self.jobs, self.until, self.turns = queue.Queue(), None, 0
        self.starting, self.look = False, 0.0   # starting: told to send, and not yet sure that the radio does
        self.guard = self.start_guard()

    def start_guard(self):
        """In a unit of its own; where there is no systemd to give it one, only in a session of its own."""
        line = self.line
        what = json.dumps([line.settings, line.memory, line.into, line.out]).replace("$", "\\u0024")        # for the second of WAYS
        words = [sys.executable, "-I", os.path.abspath(__file__), "--guard", what]
        end = time.monotonic() + 3
        for how in WAYS:
            if how and time.monotonic() >= end:
                continue                        # it never answered, and wouldn't the other way either
            # stdout must not be ours: Dashboard would think we are still there. It holds rigctl's pipes too, so rigctl outlives us for it
            # ENDS are held back while it starts, since a new program takes that over; guard() then ignores them
            was = signal.pthread_sigmask(signal.SIG_BLOCK, ENDS)
            try:
                p = subprocess.Popen(how + words, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, start_new_session=True,
                                     pass_fds=() if line.address else (line.into, line.out))
            except OSError:
                if how:
                    continue                    # there is no systemd-run
                raise
            finally:
                signal.pthread_sigmask(signal.SIG_SETMASK, was)
            # It says when it is there: until then it is still in our unit, or systemd-run waits for something
            if not how or select.select([p.stdout], [], [], max(0, end - time.monotonic()))[0] and p.stdout.read(1):
                return p
            p.kill()
            p.communicate()

    def warn(self, keyed):
        """Told before the radio is keyed, and after it is quiet."""
        try:
            self.guard.stdin.write(b"1\n" if keyed else b"0\n")
            self.guard.stdin.flush()
            return True
        except OSError:
            return False

    def unkey(self, why):
        if self.until or self.app.now["other"]:
            self.app.ended = why
        self.until, self.turns = None, self.turns + 1
        end = time.monotonic() + 10
        while time.monotonic() < end and not self.line.over:
            try:
                if self.line.quiet():
                    self.warn(False)
                    break
            except OSError:
                with contextlib.suppress(OSError):
                    self.line.open()
            time.sleep(0.2)
        else:
            tell(type="note", text="The radio may still be sending, and it can't be reached. Switch it off at the radio.")
        self.app.now["other"] = False
        self.app.state()

    def key(self, m):
        press = int(m["press"])
        if m["on"] is not True:
            self.app.press = max(self.app.press, press)
            return self.unkey("released") if self.until else None
        if m.get("id") is None:
            if self.until and press == self.app.press:
                self.until = time.monotonic() + HOLD
            return None
        if press <= self.app.press:
            return "That press is over. Press again."
        if self.until or self.app.now["other"]:
            return "The radio is sending already."
        hz = self.app.now["hz"]
        if not inside(self.app.sends, hz):
            return f"{self.app.name} doesn't send on {mhz(hz)}."
        if not self.warn(True):
            return "The guard that ends the sending isn't running, so nothing is sent."
        self.app.press, self.turns, self.starting = press, self.turns + 1, True
        try:
            if not self.line.do("T 1") or self.line.fresh("t") == ["0"]:
                self.unkey("radio")
                return f"{self.app.name} didn't start sending on {mhz(hz)}. It may not be allowed to there."
            self.until = time.monotonic() + HOLD
            self.look = time.monotonic() + 1
        finally:
            self.starting = False
        self.app.state()
        return None

    def still(self):
        """Once a second: does the radio still send? Its own timer or protection may have ended it. A slow one isn't asked again."""
        t = time.monotonic()
        on = self.line.fresh("t")
        self.look = time.monotonic() + (1 if time.monotonic() - t < 0.3 else 3600)
        if on == ["0"]:
            self.unkey("radio")

    def run(self):
        while True:
            try:
                m = self.jobs.get(timeout=0.05)
            except queue.Empty:
                m = {}
                self.line.hurry.clear()
            if m is None:
                break
            why = None
            try:
                if m.get("type") == "stop":
                    self.unkey("stop")
                elif m:
                    why = self.key(m)
                elif self.until and time.monotonic() > self.look:
                    self.still()
            except (KeyError, TypeError, ValueError, OverflowError):
                why = "Something is missing or wrong in that message."
            except OSError:
                self.unkey("radio")
                why = "The radio can't be reached."
            if isinstance(m.get("id"), int):
                tell(type="refused", id=m["id"], why=why) if why else tell(type="done", id=m["id"])
            if self.until and time.monotonic() > self.until:
                self.unkey("no-repeat")
        if self.until:
            self.unkey("no-repeat")
        self.line.hurry.clear()
        self.guard.stdin.close()

    def finish(self):
        self.jobs.put(None)
        self.join(4)
        with contextlib.suppress(subprocess.TimeoutExpired):
            self.guard.wait(1)                  # so that nobody holds rigctl's pipes any more


class App:
    def __init__(self):
        self.settings, self.met, self.alive, self.heard, self.over = {}, False, time.monotonic(), time.monotonic(), False
        self.line = self.sender = self.why = self.ended = self.moved = None
        self.want, self.press, self.next, self.stop = {}, 0, 0.0, False
        self.name, self.maker, self.modes, self.hears, self.sends, self.can = "The radio", "", [], [], [], []
        self.now, self.told = {"hz": 0, "mode": "", "width": 0, "other": False}, None
        self.asked, self.both = ("", ""), set()     # the mode Dashboard asked for, and the radio's name for it; names of ONE_OF it has shown

    def state(self):
        n, mine = self.now, bool(self.sender and self.sender.until)
        s = {"hz": n["hz"], "mode": n["mode"], "width": n["width"], "sending": mine or n["other"],
             "by": "this screen" if mine else "another program, or the radio's own key" if n["other"] else None}
        if self.moved:                          # Hamlib can't say who else moved it, nor when somebody touched the radio
            s["moved_by"] = self.moved
        if self.ended and not s["sending"]:
            s["ended"] = self.ended
        self.told = s
        tell(type="state", at=time.time(), **s)

    # ---- the radio comes and goes
    def ranges(self, lines):
        """Where it hears and where it sends: two lists in Hamlib's description, each ended by a line of zeros."""
        both, part = [], set()
        for line in lines or []:
            f = line.split()
            if len(f) != 7 or len(both) == 2:
                continue
            if float(f[1]) == 0:
                both.append(sorted(part))
                part = set()
            else:
                part.add((int(float(f[0])), int(float(f[1]))))
        return [[list(r) for r in p] for p in (both + [[], []])[:2]]

    def reach(self):
        """Opens the way to Hamlib, or says what to do about it."""
        s, port = self.settings, self.settings.get("port", "")
        if s.get("address"):
            try:
                return Line(s)
            except (OSError, ValueError):
                raise NoRadio(f"Nothing answers at {s['address']}. Start rigctld for your radio, or empty the address.") from None
        if not s.get("model", "").isdigit():
            raise NoRadio("No radio is chosen yet. Put your radio's number from Hamlib's list into the settings: rigctl -l shows them all.")
        try:
            return Line(s)
        except FileNotFoundError:
            raise NoRadio("Hamlib isn't on this computer: there is no program called rigctl.") from None
        except (OSError, ValueError):
            if port.startswith("/") and not os.path.exists(port):
                raise NoRadio(f"There is no {port}. Plug the radio's cable in, or change the setting.") from None
            if port.startswith("/") and not os.access(port, os.R_OK | os.W_OK):
                raise NoRadio(f"This user may not use {port}. On most systems it has to be in the group dialout or uucp.") from None
            raise NoRadio(f"Hamlib can't open radio {s['model']}{' at ' + port if port else ''}. Is it switched on, is the number right, "
                          "and does no other program have its cable?") from None

    def connect(self):
        line = self.line = self.reach()
        if line.address and line.with_vfo():
            raise NoRadio("rigctld was started with --vfo, which this connector can't use. Start it without.")
        memory = (line.ask("\\get_cache") or [""])[0]
        line.memory = int(memory) if memory.isdigit() else line.memory
        says = dict(ln.split(":", 1) for ln in line.lines("\\dump_caps") or [] if ":" in ln)
        word = {k: says.get(k, "").strip() for k in ("Model name", "Mfg name", "Mode list", "Can set PTT", "Can get PTT")}
        self.hears, self.sends = self.ranges(line.lines("\\dump_state"))
        if line.ask("f") is None:
            raise NoRadio("Hamlib is running, but the radio doesn't answer. Is it switched on and plugged in?")
        self.name, self.modes = word["Model name"] or "Radio through Hamlib", word["Mode list"].split() or ["LSB", "USB", "CW", "AM", "FM"]
        self.can = ["tune"]
        if any(line.value(x) is not None for x in METERS):
            self.can.append("meter")
        if line.value("VD_METER"):
            self.can.append("supply")
        if LISTEN_ONLY:
            self.sends = []
        self.maker, self.why = word["Mfg name"], None
        if self.stop:                           # Stop was pressed before the radio was there
            line.quiet()
            self.stop = False
        self.settings_now(tell_it=False)        # before anybody hears of the radio: a press may come at once, and it needs the true frequency
        if self.sends and word["Can set PTT"][:1] == "Y" and word["Can get PTT"][:1] == "Y":
            sender = Sender(self, line)
            sender.start()
            self.can.append("send")
            self.sender = sender
        self.introduce()
        self.state()

    def introduce(self):
        if self.why:
            return tell(type="radio", name=None, why=self.why)
        tell(type="radio", name=self.name, maker=self.maker, can=self.can, modes=self.modes, hears=self.hears, sends=self.sends,
             shares=[self.line.address] if self.line.address else [])

    def lost(self, why):
        self.drop()
        self.next = time.monotonic() + AGAIN
        if why != self.why:
            self.why = why
            self.introduce()

    def drop(self):
        sender, line, self.sender = self.sender, self.line, None
        if sender:
            sender.finish()
        if line:
            line.over = True
            line.close()
        self.line = self.told = None

    def look(self):
        """What the radio is set to now; somebody may have turned its knob."""
        if self.stop:                           # Stop was pressed before the radio was there
            self.line.quiet()
            self.stop = False
        if not (self.sender and (self.sender.until or self.sender.starting)):       # every question would hold up Stop, and it can't be tuned now
            self.settings_now()
        if "meter" in self.want:
            found = {name: v for level, name in METERS.items() if (v := self.line.value(level)) is not None}
            if found:
                tell(type="meter", at=time.time(), **found)
        if "supply" in self.want and (volts := self.line.value("VD_METER")):
            tell(type="supply", at=time.time(), volts=round(volts, 2))

    def settings_now(self, tell_it=True):
        turns, n = self.sender.turns if self.sender else 0, self.now
        hz, mode, t = self.line.ask("f"), self.line.ask("m"), self.line.ask("t")
        if hz is None or mode is None or len(mode) < 2:
            raise NoRadio("The radio doesn't answer any more. Is it still switched on?")
        if mode[0] not in self.asked:
            self.asked = "", ""                 # somebody chose another one
        new = {"hz": int(float(hz[0])), "mode": self.asked[0] or mode[0], "width": int(mode[1])}
        if self.told and (new["hz"], new["mode"]) != (n["hz"], n["mode"]):
            self.moved = None                   # it wasn't us
        n.update(new)
        if not self.sender or turns == self.sender.turns and not self.sender.starting:      # else the answer is older than the last press
            other = t == ["1"] and not (self.sender and self.sender.until)
            if n["other"] and not other:
                self.ended = "released"
            n["other"] = other
        old, mine = self.told, bool(self.sender and self.sender.until)
        if tell_it and (not old or (old["hz"], old["mode"], old["width"], old["sending"]) != (n["hz"], n["mode"], n["width"], n["other"] or mine)):
            self.state()

    # ---- what Dashboard asks
    def do_hello(self, m):
        """Also said again, when the language or the units change: then the cable stays open, and nothing ends."""
        if m.get("speaks") != 1:
            return "This connector speaks version 1 only."
        given = m.get("settings", {}) if FIXED is None else FIXED
        settings = {k: str(given.get(k) if given.get(k) is not None else "").strip() for k in SETTINGS}
        if self.met and settings == self.settings:
            if self.line or self.why:
                self.introduce()
                self.state()
            return None
        self.drop()
        self.settings, self.met, self.next, self.why = settings, True, 0.0, None
        self.asked, self.both = ("", ""), set()     # it may be another radio

    def do_tune(self, m):
        hz, mode, width, was = int(m["hz"]), m.get("mode"), int(m.get("width") or 0), dict(self.now)
        if self.line.fresh("t") == ["1"]:
            return "The radio is sending, so it stays where it is."
        if not inside(self.hears, hz):
            return f"{self.name} doesn't cover {mhz(hz)}."
        if mode is not None and mode not in self.modes:
            return f"{self.name} has no mode called {str(mode)[:12]}."
        mode, got = mode or was["mode"], None
        if mode != was["mode"] or width and width != was["width"]:      # first, since some radios move when the mode changes
            taken = self.line.do(f"M {mode} {width}")
            got = self.line.fresh("m") or [was["mode"], was["width"]]   # Hamlib says done to a mode the radio doesn't have, too
            if got[0] == mode:
                self.both.add(mode)             # it tells this one from its other half, so from now on the other half is a no
            elif got[0] != ONE_OF.get(mode) or mode in self.both:
                if taken:
                    self.modes = [x for x in self.modes if x != mode]
                    self.introduce()
                self.line.do(f"M {was['mode']} {was['width']}")
                return f"{self.name} didn't change to {mode}. It is on {was['mode']}."
        done, at = self.line.do(f"F {hz}"), self.line.fresh("f")
        if not done or not at or abs(float(at[0]) - hz) > near(hz):
            self.line.do(f"M {was['mode']} {was['width']}")
            self.line.do(f"F {was['hz']}")
            return f"{self.name} didn't take {mhz(hz)}."
        self.next, self.moved, self.asked = 0.0, "dashboard", (mode, got[0]) if got else self.asked
        self.now.update(hz=int(float(at[0])), mode=mode, width=int(got[1]) if got and len(got) > 1 else was["width"])
        self.state()

    def do_want(self, m):
        want = {w["stream"]: w for w in ({"stream": w} if isinstance(w, str) else w for w in m["list"])}
        if want.get("sound", {}).get("flat"):
            return f"{self.name} gives no sound here."
        for s in count:
            if s in want and want[s] != self.want.get(s):
                count[s] = 0
        self.want = want

    def do_send(self, m):
        return "This radio can't be made to send from here."

    def do_stop(self, m):
        """Reached only while there is no Sender. It is remembered for when the radio is there."""
        self.stop = True
        self.state()

    def do_ping(self, m):
        return None

    def take(self, m):
        kind = m.get("type")
        do = getattr(self, f"do_{kind}", None) if isinstance(kind, str) else None
        try:
            if not do:
                why = f"{self.name} can't do that."
            elif not self.met and kind not in ("hello", "stop"):
                why = "Dashboard must say hello first."
            elif not self.line and kind in ("tune", "send"):
                why = "The radio isn't connected."
            else:
                why = do(m)
        except (KeyError, TypeError, ValueError, AttributeError, OverflowError):
            why = "Something is missing or wrong in that message."
        except OSError:
            why = "The radio can't be reached."
            self.next = 0.0
        if isinstance(m.get("id"), int):
            tell(type="refused", id=m["id"], why=why) if why else tell(type="done", id=m["id"])

    def read(self):
        """Stop, the button and the pings don't wait for the main loop, which may be waiting for a slow radio."""
        f = sys.stdin.buffer
        while line := f.readline(LONGEST + 1):
            self.heard = time.monotonic()
            if len(line) > LONGEST:
                while line and not line.endswith(b"\n"):
                    line = f.readline(LONGEST)
                continue
            try:
                m = json.loads(line)
            except (ValueError, RecursionError):
                continue
            if not isinstance(m, dict):
                continue
            sender, kind = self.sender, m.get("type")
            if sender and kind in ("send", "stop"):
                sender.line.hurry.set()
                sender.jobs.put(m)
            elif kind == "stop" or kind == "ping" and self.met and time.monotonic() - self.alive < 40:
                self.take(m)
            else:
                inbox.put(m)
        inbox.put(None)

    def run(self):
        for work in (self.read, write, self.watch):
            threading.Thread(target=work, daemon=True).start()
        while True:
            self.alive = time.monotonic()
            try:
                m = inbox.get(timeout=0.1)
            except queue.Empty:
                m = {}
            if m is None or m.get("type") == "bye":
                break
            if m:
                self.take(m)
            if self.met and time.monotonic() >= self.next:
                self.next = time.monotonic() + EVERY
                try:
                    if not self.line:
                        self.connect()
                    self.look()
                except NoRadio as e:
                    self.lost(str(e))
                except OSError:
                    self.lost("Hamlib has stopped answering. Is the radio still switched on and plugged in?")
                except (ValueError, TypeError, IndexError):
                    self.lost("What answers there doesn't talk like Hamlib.")
        self.over = True
        self.drop()
        time.sleep(0.2)
        os._exit(0)                             # over on purpose; any other end means: try again

    def watch(self):
        """Has the line to Dashboard died? In a thread of its own, since the main loop may be waiting for a slow radio."""
        while ALONE and time.monotonic() - self.heard < ALONE:
            time.sleep(0.2)
        if ALONE and not self.over:
            print("nothing has come from Dashboard for too long", file=sys.stderr)
            sender = self.sender
            if sender:
                sender.jobs.put(None)           # ends a sending
                sender.join(4)
            os._exit(4)                         # rigctl ends with its input; the guard ends a sending that is left


def guard(settings, memory, into, out):
    """Reads 1 (keyed) and 0 (quiet) from the connector. When that ends while the radio is keyed, it is made quiet from here:
    first through the rigctl that is still running, since a new one can take seconds to open the radio. A logout ends every
    program at once; this one ignores that. It starts no new try 10 seconds after the connector has gone; with a Hamlib that never
    answers, the last one takes 15 more. A program that uses the radio by then has its sending ended too."""
    for s in ENDS:
        signal.signal(s, signal.SIG_IGN)
    signal.pthread_sigmask(signal.SIG_UNBLOCK, ENDS)
    with contextlib.suppress(OSError):          # the connector may be gone already
        os.write(1, b"1")
    keyed = False
    for line in sys.stdin:
        keyed = line.startswith("1")
    end, line = time.monotonic() + 10, None
    if keyed and not settings.get("address"):
        line = Line.__new__(Line)
        line.address, line.memory, line.lock, line.hurry = "", memory, threading.RLock(), threading.Event()
        line.s, line.p, line.keeper, line.settings, line.into, line.out = True, None, None, settings, into, out
        try:
            os.write(into, b"T 0\n\\set_cache 4321\n\\get_cache\n")    # an answer may still be on its way to the one that died
            line.until(b"4321\n\n" + PROMPT, 3)
            if line.quiet():
                return
        except OSError:
            pass
        os.close(into)
        os.close(out)
    while keyed and time.monotonic() < end:
        try:
            line = Line(settings)
            line.memory = memory
            if line.quiet():
                return line.close()
        except (OSError, ValueError):
            pass
        time.sleep(0.2)


def keeper(fd):
    """Waits until rigctl has ended, or this program's input has: then rigctl gets KEEP seconds more. A logout doesn't end it."""
    for s in ENDS:
        signal.signal(s, signal.SIG_IGN)
    signal.pthread_sigmask(signal.SIG_UNBLOCK, ENDS)
    if fd not in select.select([fd, 0], [], [])[0] and not select.select([fd], [], [], KEEP)[0]:
        signal.pidfd_send_signal(fd, signal.SIGKILL)


FIXED, ALONE = None, None
if "--alone" in sys.argv[1:-1]:
    ALONE = float(sys.argv[sys.argv.index("--alone") + 1])
if "--settings" in sys.argv[1:-1]:
    with open(sys.argv[sys.argv.index("--settings") + 1], encoding="utf-8") as f:
        FIXED = json.load(f)

if __name__ == "__main__":
    if sys.argv[1:2] == ["--keeper"]:
        sys.exit(keeper(int(sys.argv[2])))
    guard(*json.loads(sys.argv[2])) if sys.argv[1:2] == ["--guard"] else App().run()

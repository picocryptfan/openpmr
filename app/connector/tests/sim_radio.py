#!/usr/bin/env python3
"""A simulated radio on a pseudo-terminal, speaking docs/protocol.md as far as the connector and the home app need it.

    python3 sim_radio.py    prints the port to open, then runs until its input ends. Orders, a line each:
                            knob HZ (a hand on the dial), ptt 1 or ptt 0 (a hand on the radio's key), quiet 1 or 0 (it stops answering)
"""
import binascii
import ctypes
import fcntl
import functools
import json
import math
import os
import pathlib
import random
import select
import struct
import subprocess
import sys
import termios
import threading
import time
import tty

HELLO, ACK, BYE, PING, PONG, ERROR, CONTROL, ACCESS = 1, 2, 3, 4, 5, 6, 0x10, 0x11
STATE_GET, STATE, STATE_SET, METERS, SUBSCRIBE, SUBSCRIBED = 0x20, 0x21, 0x22, 0x23, 0x24, 0x25
AUDIO, IQ, FT8_LIST = 0x70, 0xDC, 0x90
MENU_READ, MENU_ITEM, MENU_END = 0x80, 0x81, 0x82
CHAN_INFO_GET, CHAN_INFO, CHAN_READ, CHAN, CHAN_END, CHAN_SET = 0x63, 0x64, 0x65, 0x66, 0x67, 0x6C
UPDATE_BEGIN, UPDATE_STATE, FLASH_READ, FLASH_DATA, UPDATE_GET = 0xB8, 0xB9, 0xBD, 0xBE, 0xBF
MODEL = 6                                       # FW_MODEL_PMR171 (firmware/fwwriter/fwwriter.h)
PTT, PTT_STATE, SPECTRUM, TEXT, SET_GET, SETTING, SET_VALUE = 0x30, 0x31, 0x40, 0x50, 0x83, 0x84, 0x86
KEY = 0x32
# How long a key-up outlives its last repeat, and a session its last frame, in seconds: OPROTO_PTT_TIMEOUT_MS
# (firmware/oproto/oproto.h) and RTSRULE_IDLE_MS (firmware/rtsrule/rtsrule.h). run.py's "rules" holds them against those files.
LAPSE, SILENT = 1.0, 5.0
CAPS = 1 | 2 | 4 | 8 | 16 | 1 << 8 | 1 << 10    # state, meters, PTT, spectrum, text, sound, settings
# Volume, FM squelch, and the rows that let the radio send by itself: CW beacon, APRS beacon, KISS TNC, VOX, PTT by USB RTS
ROWS = {4154: [15, 0, 30], 16688: [3, 0, 20], 4127: [0, 0, 1], 16928: [0, 0, 60], 16932: [0, 0, 1], 16890: [0, 0, 1], 16793: [0, 0, 1], 16822: [0, 0, 7], 4145: [1, 0, 14]}


TONES = (600, 900, 1200, 1500, 1800)
# 224 pairs of I and Q: a carrier 3 kHz up
WAVE = b"".join(struct.pack("<hh", int(9000 * math.cos(math.tau * i / 16)), int(9000 * math.sin(math.tau * i / 16))) for i in range(224))


def beeps():
    """The radio's sound: each second 0.1 s of a tone, one of TONES in turn, then faint noise. 12 kHz, 16-bit."""
    dice = random.Random(1)
    return b"".join(struct.pack("<h", int(8000 * math.sin(i * math.tau * hz / 12000)) if i < 1200 else dice.randint(-30, 30)) for hz in TONES for i in range(12000))


def crc(data):
    return binascii.crc_hqx(data, 0xFFFF)       # bit by bit in Python, 200 kB of I/Q a second took most of a core


def frame(kind, seq, payload=b""):
    body = struct.pack("<HBB", len(payload), kind, seq & 255) + payload
    return b"\xc3\x5a" + body + struct.pack("<H", crc(body))


MORSE = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", (
    ".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. --.- .-. ... - ..- ...- .-- -..- -.-- --.. "
    "----- .---- ..--- ...-- ....- ..... -.... --... ---.. ----.").split()))
UPDATES = 1 << 28 | 1 << 30 | 1 << 31           # HELLO_ACK: takes a firmware, its settings moved, takes the big ones


def firm(size, name, seed, mark=0x40):
    """A made-up firmware that the radio could start, for the PMR-171: its name is where Flash looks for it."""
    b = bytearray(random.Random(seed).randbytes(size))
    b[0:8], b[0x1C:0x20] = struct.pack("<II", 0x2408_0000, 0x0802_0401), struct.pack("<I", 0x4D504F00 | mark if mark else 0)
    b[Flash.NAME:Flash.NAME + 1 + len(name)] = bytes([len(name)]) + name.encode()
    return bytes(b)


def own(does):
    """What a test has the radio do is done in the radio's own thread. Two threads at one port that doesn't wait (O_NONBLOCK) lose
    frames, as the second gets EAGAIN; and a STATE made before a key-up could go out after it, and say that nothing is sent."""
    @functools.wraps(does)
    def there(self, *a, **k):
        if self.thread in (None, threading.current_thread()) or self.gone:
            return does(self, *a, **k)
        done, got = threading.Event(), []
        self.todo.append(lambda: (got.append(does(self, *a, **k)), done.set()))
        done.wait(5)
        return got[0] if got else None
    return there


class Flash:
    """A radio that takes a firmware over its cable: the firmware's own rules and its own writer (writer.c), on a made-up flash.
    One to a process. What runs is what is in the flash: `release` is the name a test's image has at NAME."""
    SECTOR, NAME = 0x20000, 0x400

    def __init__(self, work, image):
        fw = pathlib.Path(__file__).resolve().parents[3] / "firmware"
        lib = pathlib.Path(work) / "writer.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-O2", "-Wall", "-Werror", *(f"-I{fw / d}" for d in ("fwwriter", "fwupdate", "oproto", "include")), "-o", lib, pathlib.Path(__file__).with_name("writer.c"),
                        *(fw / f for f in ("fwwriter/fwwriter.c", "fwwriter/fwprog.c", "fwupdate/serupd.c", "fwupdate/fwupdate.c", "oproto/oproto.c"))], check=True)
        self.c = ctypes.CDLL(str(lib))
        self.mem = (ctypes.c_uint8 * (16 * self.SECTOR)).in_dll(self.c, "w_flash")
        self.erased, self.programmed = ((ctypes.c_uint32 * 16).in_dll(self.c, n) for n in ("w_erased", "w_programmed"))
        self.bad = ctypes.c_int.in_dll(self.c, "w_bad")
        dice = random.Random(2)                 # sectors 0 and 12 to 15: the radio's own, and never an update's
        ctypes.memmove(self.mem, dice.randbytes(self.SECTOR) + (image + b"\xff" * (9 * self.SECTOR))[:9 * self.SECTOR] + b"\xff" * 2 * self.SECTOR + dice.randbytes(4 * self.SECTOR), 16 * self.SECTOR)
        self.kept = self.others()
        self.out = ctypes.create_string_buffer(1 << 20)
        self.writer = False                     # the writer runs, not a firmware
        self.dead = False                       # it was switched off half written: nothing starts it but the stick
        self.notice = 1.0                       # seconds that the firmware shows its notice (5 on the radio)
        self.erase = 0.05                       # seconds for a sector
        self.slow = 0.0                         # seconds that its writer takes over each read from the cable
        self.away = 0.4                         # seconds that its port is gone at a restart
        self.link = None                        # the port's name in the settings, a link to wherever it is now
        self.mv, self.in_use, self.go_at, self.back_at, self.next = 14_000, 1, None, None, 0.0
        self.strays = b""                       # what came while a stock firmware ran, which would read it as commands
        self.pulled = False                     # the cable is out; the radio is on
        self.asked = None                       # what happens at the radio just before it reads an UPDATE_BEGIN, once
        self.starts = 0

    def others(self):
        return self.bytes(0, self.SECTOR) + self.bytes(12 * self.SECTOR, 4 * self.SECTOR)

    def image(self, size):
        return self.bytes(self.SECTOR, size)

    def bytes(self, at, n):                     # a slice of the array itself makes a list first, 1.4 million numbers for one read near its end
        return ctypes.string_at(ctypes.addressof(self.mem) + at, n)

    def show(self):
        return {"runs": self.runs(), "writer": self.writer, "erased": list(self.erased), "kept": self.others() == self.kept}

    def runs(self):
        """What the flash holds: a release's name, "" for the stock's, None for nothing that starts."""
        head = self.bytes(self.SECTOR, self.NAME + 33)
        if head[:4] == b"\xff" * 4:
            return None
        return head[self.NAME + 1:self.NAME + 1 + head[self.NAME]].decode() if head[0x1D:0x20] == b"OPM" else ""


class Radio:
    def __init__(self):
        self.master, self.slave = os.openpty()
        tty.setraw(self.master, termios.TCSANOW)
        tty.setraw(self.slave, termios.TCSANOW)
        self.port = os.ttyname(self.slave)
        self.hang_up(True)
        self.who = []                           # the programs that had the port open when the session began
        self.offs = []                          # (time, what ended it) of every key-up: asked, bye, hello, repeats, silence, port
        self.buf, self.hz, self.mode, self.width = b"", 7_074_000, 1, 2700
        self.tx = None                          # where a key-up sends, when that isn't where it hears: split
        self.streams, self.due, self.control, self.keyed, self.hand, self.last_ptt, self.heard = {}, {}, 0, False, False, 0.0, 0.0
        self.open, self.silent, self.seq, self.row = False, False, 0, 0
        self.gone = False                       # the cable is out
        self.thread = None                      # its own, once it runs
        self.full = False                       # nobody took its last frame within a second
        self.pace = 0.0                         # seconds it takes over each frame before it answers
        self.mute = set()                       # the kinds of frame that it never answers
        self.lapse = LAPSE                      # longer than the firmware's: to see what a program does by itself
        self.sends, self.going = False, None      # whether a start keys it (FT8, JS8, a picture, a text, WSPR, the tuner), and which runs
        self.wpm = 0                            # with a speed, it keys CW text as the firmware does: a queue, and TEXT_STATE
        self.cw, self.cw_at, self.cw_off, self.cw_told, self.cw_had, self.cw_took = "", 0.0, None, 0.0, False, False
        self.said = []                          # (time, character) of every one it keyed
        self.ons = []                           # when it went on the air
        self.deaf = False                       # a key held down on the radio itself: no link's PTT off ends it
        self.off_first = 0                      # why it ended a link's key-up by itself: no PTT on counts until a PTT off (need_off in firmware/opctl)
        # its receive sound: what it hears, over and over; the frame it is at, the frames made, when the last one was
        self.pcm, self.at, self.made, self.made_at = beeps(), 0, 0, time.monotonic()
        self.second = 0                         # its clock's: it pushes that row (4125) as the time goes, with nobody there
        self.starts = []                        # when each second of `pcm` began, and which it is
        self.log = []                           # (time, kind, payload) of every frame that came
        self.caps, self.caps2 = CAPS, 0         # HELLO_ACK's two words
        self.chans = {}                         # its channels' tags as they came, by number: none until the order "stores"
        self.menu = {}                          # and its menu's rows by name, for a page that reads the settings
        self.iq_at, self.iq_no = time.monotonic(), 0    # its I/Q (stream 7), which it has with bit 9 of caps2
        self.flash = None                       # with one (Flash), it takes a firmware over the cable
        self.todo = []                          # what a test has it do between two ticks, in its own thread
        self.cut_at = None                      # (what, done): the first is done once so many bytes of an image are written

    @own
    def say(self, kind, payload=b"", seq=None):
        if self.silent or self.master is None:
            return
        self.seq += 1
        b, end = frame(kind, self.seq if seq is None else seq, payload), time.monotonic() + (0 if self.full else 1)
        while b:                                # whole: a port that doesn't wait takes a part of a frame, or none, when it is full
            try:
                b = b[os.write(self.master, b):]
            except BlockingIOError:
                if time.monotonic() >= end:
                    break
                time.sleep(0.001)
            except OSError:
                return
        self.full = bool(b)

    @own
    def state(self, seq=None):
        self.say(STATE, struct.pack("<IIBBHHB", self.hz, self.tx or self.hz, self.mode, int(self.keyed), self.width, 0, 5), seq)

    @own
    def setting(self, item, seq=None):
        self.say(SETTING, struct.pack("<HBiiiB", item, 1 if seq is not None else 3, *ROWS[item], 0), seq)

    def upd(self, state, why=0, seq=None, size=0, sha=bytes(32)):
        self.say(UPDATE_STATE, struct.pack("<BBII", state, why, 0, size) + sha + bytes(4), seq)

    def updates(self, kind, seq, p):
        """The running firmware's part of an update."""
        f = self.flash
        if kind == UPDATE_BEGIN:
            if self.control != 2:
                return self.say(ERROR, bytes([4, kind, seq, 0]), seq)
            if f.asked:
                what, f.asked = f.asked, None
                what()
            why = f.c.w_ask(p, len(p), f.mv, f.in_use, self.keyed)
            if why < 0:
                return self.say(ERROR, bytes([3, kind, seq, 0]), seq)
            if not why:                         # the stock's question waits for a finger on the radio: the order "yes"
                f.go_at = math.inf if f.c.w_stock() else time.monotonic() + f.notice
            return self.upd(2 if why else 1, why, seq)
        if kind == UPDATE_GET and p:
            size, sha = int.from_bytes(p, "little"), ctypes.create_string_buffer(32)
            f.c.w_hash(size, sha)
            return self.upd(0, 0, seq, size, sha.raw)
        if kind == UPDATE_GET:
            return self.upd(1 if f.go_at else 0, 0, seq)
        at, n = struct.unpack("<IH", p)
        if at + n > 11 * f.SECTOR:              # sectors 1 to 11, as the firmware (oproto.c, upd_span_ok)
            return self.say(ERROR, bytes([3, kind, seq, 0]), seq)
        return self.say(FLASH_DATA, p[:4] + f.bytes(f.SECTOR + at, n), seq)

    def unplug(self):
        if self.master is not None:
            self.drop("port")
            os.close(self.master)
            os.close(self.slave)
            self.master, self.who, self.buf = None, [], b""
            if self.flash:
                self.flash.link.unlink(missing_ok=True)
                self.flash.c.w_lost() if self.flash.writer else None

    def plug(self, link=None):
        """Its port again, under another name; `link`, or the flash's, leads to it."""
        self.master, self.slave = os.openpty()
        tty.setraw(self.master, termios.TCSANOW)
        tty.setraw(self.slave, termios.TCSANOW)
        os.set_blocking(self.master, False)
        self.port = os.ttyname(self.slave)
        self.hang_up(True)
        link = link or self.flash.link
        link.unlink(missing_ok=True)
        link.symlink_to(self.port)

    def restart(self):
        f = self.flash
        self.unplug()
        f.go_at, f.starts = None, f.starts + 1
        f.dead = not f.writer and f.runs() is None
        f.back_at = math.inf if f.dead else time.monotonic() + f.away

    def answer(self):
        """The writer's bytes to the cable, all of them."""
        n = self.flash.c.w_take(self.flash.out)
        b = self.flash.out.raw[:n] if n else b""
        while b and self.master is not None:
            try:
                b = b[os.write(self.master, b):]
            except BlockingIOError:
                time.sleep(0.001)

    def update_tick(self, now):
        f = self.flash
        if f.back_at and now >= f.back_at and not f.pulled:
            f.back_at = None
            self.plug()
        if f.go_at and now >= f.go_at:
            why = f.c.w_go(f.mv, f.in_use, self.keyed)
            f.go_at = None
            if why:
                return self.upd(2, why)
            f.writer = True
            return self.restart()
        if f.writer and now >= f.next and not f.back_at:
            f.next = now + f.erase
            f.c.w_poll(int(now * 1000) & 0xFFFFFFFF)
            self.answer()
            if f.c.w_done():
                time.sleep(0.2)
                f.writer = False
                self.restart()
        if self.cut_at and sum(f.programmed) * 32 >= self.cut_at[1]:
            (what, _), self.cut_at = self.cut_at, None
            what()

    def pull(self, out=True):
        """The cable, out or in again. The radio stays on."""
        self.flash.pulled = out
        if out:
            self.unplug()
        elif not self.flash.dead:
            self.flash.back_at = time.monotonic()

    def power(self):
        """Off and on: a writer is gone with it, for it lives in memory."""
        self.flash.writer = False
        self.restart()

    def hang_up(self, on):
        """DTR falls when the last program lets go of the port, as Linux has it for a USB port. Hamlib turns that off."""
        a = termios.tcgetattr(self.slave)
        a[2] = a[2] | termios.HUPCL if on else a[2] & ~termios.HUPCL
        termios.tcsetattr(self.slave, termios.TCSANOW, a)

    def has(self, pid):
        """Does that program have the port open? One that was killed has nothing open, waited for or not. The name alone doesn't
        say: a program in a sandbox has a /dev/pts/5 of its own."""
        ours = os.fstat(self.slave)
        try:
            fds = os.listdir(f"/proc/{pid}/fd")
        except OSError:
            return False
        for n in fds:
            try:
                if os.readlink(f"/proc/{pid}/fd/{n}") == self.port and os.path.samestat(os.stat(f"/proc/{pid}/fd/{n}"), ours):
                    return True
            except OSError:
                pass
        return False

    def drop(self, by):
        """The session is over, and with it a key-up over the link; a hand on the radio's own key keeps it down."""
        if self.flash:
            self.flash.go_at = None             # its notice goes away with the link
        if not self.hand:
            self.key(False, 5, by=by)
        self.cw, self.cw_off = "", None
        self.open, self.control, self.streams, self.off_first, self.going = False, 0, {}, 0, None

    @own
    def key(self, on, why=0, seq=None, by="asked"):
        if on != self.keyed:
            self.keyed = on
            if on:
                self.ons.append(time.monotonic())
            if not on:
                self.offs.append((time.monotonic(), by))
                if by in ("repeats", "radio", "hand"):
                    self.off_first = why
            self.say(PTT_STATE, bytes([on, why, 0]), seq)
            self.state()

    def text_state(self, seq=None):
        self.say(0x52, struct.pack("<BBHH", 1, self.wpm, len(self.cw), 128 - len(self.cw)), seq)

    def text_stop(self, by, why=0):
        """Its queue emptied, and off the air at once. Whoever stopped it isn't named: the queue is just empty (ct_poll in pmr171_cwtext_glue.c)."""
        self.cw, self.cw_off = "", None
        if self.keyed and not self.hand:
            self.key(False, why, by=by)

    def text_tick(self, now):
        if self.cw_took and self.cw:            # the operator's key is still down: text that comes is dropped, and nothing says so
            self.cw = ""
        while self.cw and now >= self.cw_at:    # a character leaves the queue as it begins
            c, self.cw = self.cw[0], self.cw[1:]
            if not self.keyed:
                self.cw_at = now
                self.key(True)
            m = MORSE.get(c, "")
            dits = 4 if c == " " else sum(3 if x == "-" else 1 for x in m) + len(m) + 2
            self.cw_at = max(self.cw_at, now - 0.1) + dits * 1.2 / self.wpm
            self.said.append((now, c))
            self.cw_off = self.cw_at + 0.5      # the break timer
        if self.cw and now - self.cw_told >= 0.5:
            self.cw_told, self.cw_had = now, True
            self.text_state()
        elif not self.cw and self.cw_had:
            self.cw_had = False
            self.text_state()
        if self.cw_off and not self.cw and now >= self.cw_off:
            self.text_stop("asked")

    def locked(self):
        """TX lock is on: it sends nothing, whoever asks and however."""
        return bool(ROWS.get(16553, [0])[0])

    def take(self, kind, seq, p):
        time.sleep(self.pace)
        now = time.monotonic()
        if kind in self.mute:
            return None
        self.log.append((now, kind, p))
        del self.log[:-5000]
        self.heard = now
        if kind == HELLO:
            self.drop("hello")
            self.open, self.who = True, [p for p in os.listdir("/proc") if p.isdigit() and int(p) != os.getpid() and self.has(p)]
            name = self.flash.runs().encode() if self.flash else b"sim"
            return self.say(ACK, struct.pack("<BBHBBIB", 1, 6, 1024, MODEL, 0, self.caps, 0) + bytes([len(name)]) + name + struct.pack("<I", self.caps2), seq)
        if kind == PING:
            return self.say(PONG, p, seq)
        if kind == BYE:
            return self.drop("bye")
        if not self.open:
            return self.say(ERROR, bytes([5, kind, seq, 0]), seq)
        if self.flash and kind in (UPDATE_BEGIN, UPDATE_GET, FLASH_READ):
            return self.updates(kind, seq, p)
        if kind == CONTROL:
            self.control = 2 if p[0] else 0
            return self.say(ACCESS, bytes([self.control, 1 if p[0] else 5]), seq)
        if kind == STATE_GET:
            return self.state(seq)
        if kind == SUBSCRIBE:
            stream, rate, points = struct.unpack("<BBH", p)
            points = min(max(points, 32), 512)
            self.streams[stream] = (rate, points)
            if stream == 5:
                rate, points = 50 if rate else 0, 0
            return self.say(SUBSCRIBED, struct.pack("<BBH", stream, rate, points if stream == 3 else 0), seq)
        if kind == MENU_READ and len(p) == 4:           # one item a frame, then the end
            first, n = struct.unpack("<HH", p)
            if self.menu:                               # flags: in use, and TX for TX lock
                for item, name in list(self.menu.items())[first:first + n]:
                    self.say(MENU_ITEM, struct.pack("<HHBBB", item, 0, 2, 3 if item == 16553 else 1, len(name)) + name.encode(), seq)
                return self.say(MENU_END, struct.pack("<H", max(first, len(self.menu))), seq)
            for i in range(first, first + min(n, 50)):
                self.say(MENU_ITEM, struct.pack("<H", i) + b"row", seq)
            return self.say(MENU_END, struct.pack("<H", first + n), seq)
        if kind == CHAN_INFO_GET and self.chans:        # names of 10, 100 kHz to 470 MHz, four powers, no raw
            return self.say(CHAN_INFO, struct.pack("<HBBI", len(self.chans), 10, 0, 0x7FF) + b"\xff" * 20 + struct.pack("<BIIB4H", 1, 100_000, 470_000_000, 4, 10, 50, 100, 200), seq)
        if kind == CHAN_READ and self.chans:
            first, n = struct.unpack("<HH", p)
            for i in range(first, min(first + n, len(self.chans))):
                self.say(CHAN, struct.pack("<H", i) + self.chans[i], seq)
            return self.say(CHAN_END, struct.pack("<H", min(first + n, len(self.chans))), seq)
        if kind == SET_GET and struct.unpack("<H", p)[0] in ROWS:
            return self.setting(struct.unpack("<H", p)[0], seq)
        if self.wpm and kind == 0x53:
            return self.text_state(seq)
        if self.wpm and kind == 0x51 and p[0] == 1:
            if p[1] & 2:
                self.text_stop("asked")
            if p[2:]:
                if self.control != 2 or self.locked():
                    return self.say(ERROR, bytes([9, kind, seq, 2] if self.control == 2 else [4, kind, seq, 0]), seq)
                self.cw += p[2:].decode()
            return self.text_state(seq)
        if self.sends and kind in (0x96, 0x9E, 0xB1, 0xDA, 0xD7, 0x51) and p:
            if not p[0] or kind == 0x51 and p[1:] == b"\2" or kind == 0x9E and p[0] == 4:
                if self.going == kind and (kind, p[0]) != (0x9E, 4):
                    self.going = None
                    self.key(False, seq=seq)
                    if kind == 0x96:
                        self.say(0x97, bytes(31), seq)          # FT8_TX: its run is over
            elif self.control != 2:
                self.say(ERROR, bytes([4, kind, seq, 0]), seq)
            elif self.locked():
                self.say(ERROR, bytes([9, kind, seq, 2]), seq)
            elif not self.keyed:
                self.going = kind
                if kind == 0x96:
                    self.say(0x97, b"\1" + bytes(30), seq)
                self.key(True, seq=seq)
            return None
        if kind == PTT and self.going:
            return self.say(PTT_STATE, bytes([1, 0, 0]), seq)       # a run has its own stop
        if kind == PTT and not p[0]:
            self.off_first = 0
            if not self.keyed:
                return self.say(PTT_STATE, bytes(3), seq)
            if not self.deaf:
                self.key(False, seq=seq)
            return None
        if kind == PTT and not self.keyed and (no := 2 if self.control != 2 else self.off_first):
            return self.say(PTT_STATE, bytes([0, no, 0]), seq)
        if kind in (STATE_SET, SET_VALUE, PTT, CHAN_SET) and self.control != 2:
            return self.say(ERROR, bytes([4, kind, seq, 0]), seq)
        if kind == PTT and self.locked():
            return self.say(PTT_STATE, bytes([0, 1, 2]), seq)
        if kind == PTT:
            self.last_ptt = now
            return self.key(True, seq=seq)
        if kind == STATE_SET:
            at = 1
            for bit, size, name in ((1, 4, "hz"), (2, 4, ""), (4, 1, "mode"), (8, 2, "width"), (16, 2, ""), (32, 1, ""), (64, 1, "")):
                if p[0] & bit:
                    if name:
                        setattr(self, name, int.from_bytes(p[at:at + size], "little"))
                    at += size
            return self.state(seq)
        if kind == CHAN_SET and len(p) > 2 and struct.unpack_from("<H", p)[0] in self.chans:
            self.chans[struct.unpack_from("<H", p)[0]] = p[2:]
            return self.say(CHAN, p, seq)
        if kind == SET_VALUE and struct.unpack_from("<H", p)[0] in ROWS:
            item, v = struct.unpack("<Hi", p)
            ROWS[item][0] = min(max(v, ROWS[item][1]), ROWS[item][2])
            return self.setting(item, seq)
        return self.say(ERROR, bytes([2, kind, seq, 0]), seq)

    def feed(self, data):
        if self.flash and self.flash.writer:
            time.sleep(self.flash.slow)
            self.flash.c.w_rx(data, len(data), int(time.monotonic() * 1000) & 0xFFFFFFFF)
            return self.answer()
        if self.flash and not self.flash.runs():
            self.flash.strays += data
            return None
        self.buf += data
        while (i := self.buf.find(b"\xc3\x5a")) >= 0 and len(self.buf) >= i + 8:
            n = struct.unpack_from("<H", self.buf, i + 2)[0]
            if len(self.buf) < i + 8 + n:
                break
            body, tail = self.buf[i + 2:i + 6 + n], self.buf[i + 6 + n:i + 8 + n]
            if struct.pack("<H", crc(body)) == tail:
                self.buf = self.buf[i + 8 + n:]
                try:
                    self.take(body[2], body[3], body[4:])
                except (IndexError, struct.error):      # a payload that is too short, as nothing but a broken program sends
                    self.say(ERROR, bytes([3, body[2], body[3], 0]), body[3])
            else:
                self.buf = self.buf[i + 1:]

    def tick(self):
        now = time.monotonic()
        if self.flash:
            self.update_tick(now)
            if self.master is None or self.flash.writer or not self.flash.runs():
                if self.master is not None:
                    fcntl.ioctl(self.slave, termios.TIOCNXCL)
                return
        if self.master is None:                 # the cable is out
            return
        # A program that is killed leaves its hold on the port (TIOCEXCL) as long as anybody has it open, which here is this
        # file. On a real port nobody else has it, and the hold goes with the program.
        fcntl.ioctl(self.slave, termios.TIOCNXCL)
        while self.made_at + 0.02 <= now:
            self.made_at += 0.02
            if self.keyed:                      # no sound while it sends, and its counter waits
                continue
            self.made += 1
            if self.at % 50 == 0:
                self.starts.append((now, self.at // 50))
            piece = self.pcm[480 * self.at:480 * self.at + 480]
            self.at = self.at + 1 if 480 * (self.at + 2) <= len(self.pcm) else 0
            if self.open and self.streams.get(5, (0, 0))[0]:
                self.say(AUDIO, struct.pack("<HB", self.made & 0xFFFF, 2) + piece)
        while self.iq_at + 224 / 48000 <= now:
            self.iq_at += 224 / 48000
            if self.open and not self.keyed and self.streams.get(7, (0, 0))[0]:
                self.iq_no += 1
                self.say(IQ, struct.pack("<HBBI8x", self.iq_no & 0xFFFF, 1, 0, self.hz) + WAVE)
        if self.keyed and not self.hand and not self.going and not self.cw_off and now - self.last_ptt >= self.lapse:
            self.key(False, 3, by="repeats")    # the radio ends a held key by itself
        if self.open and now - self.heard >= SILENT:
            self.drop("silence")
        if self.who and not any(map(self.has, self.who)):
            self.who = []
            if termios.tcgetattr(self.slave)[2] & termios.HUPCL:
                self.drop("port")               # DTR fell
        if self.open and int(now) != self.second:
            self.second = int(now)
            self.say(SETTING, struct.pack("<HBiiiB", 4125, 3, self.second % 60, 0, 59, 0))
        if self.wpm:
            self.text_tick(now)
        for stream, (rate, points) in list(self.streams.items()) if self.open else ():
            if not rate or now < self.due.get(stream, 0):
                continue
            self.due[stream] = now + 1 / rate
            if stream == 2:
                sending = (-1270, 50, 130) if self.keyed else (-955, 0, 0)
                self.say(METERS, struct.pack("<hHHHh", *sending, 12600, 310))
            if stream == 3 and not self.keyed:
                self.row += 1
                row = bytes(40 + (i * 7 + self.row) % 9 + (90 if abs(i - points // 2) < 2 else 0) for i in range(points))
                self.say(SPECTRUM, struct.pack("<HIIhBH", self.row & 0xFFFF, self.hz, 48000, -1300, 5, points) + row)
            if stream == 4:
                self.say(TEXT, bytes([1, 1]) + b"NOBODY SENT THIS")

    @own
    def order(self, line):
        word, _, rest = line.strip().partition(" ")
        if word == "knob":
            self.hz = int(rest)
            self.state()
        if word == "row":
            item, v = map(int, rest.split())
            ROWS[item][0] = v
            self.setting(item)
        if word == "stores":                    # four channels, the first two in use, and a menu of three rows
            fm = lambda hz, name: struct.pack("<BBIBBIBBB", 1, 4, hz, 2, 4, hz, 3, 1, 5) + bytes([8, len(name)]) + name.encode()
            self.chans = {0: fm(146_520_000, "CALLING"), 1: fm(446_000_000, "SHOP"), 2: bytes([1, 4, 0, 0, 0, 0]), 3: bytes([1, 4, 0, 0, 0, 0])}
            ROWS[16553] = [1, 0, 1]
            self.menu = {4154: "Volume", 16553: "TX lock", 16890: "VOX"}
        if word == "ptt":
            if rest == "1" and self.keyed and not self.hand:    # the operator takes over from the link, and control with it
                self.key(False, 6, by="hand")
                self.control = 0
                self.say(ACCESS, bytes([0, 6]))
            self.hand = rest == "1"
            self.key(self.hand)
        if word == "unsaid":
            self.said, self.ons = [], []
        if word == "lock":                      # TX lock, on its own keys: what it sends ends, and it says that the row changed
            ROWS[16553] = [1, 0, 1]
            self.text_stop("lock")
            self.setting(16553)
        if word == "wpm":
            self.wpm = int(rest)
        if word == "press":                     # its own PTT, while it sends by itself: the send ends, and the press keys nothing (pmr171_pttstop_glue.c)
            self.cw_took = rest == "1"
            if self.cw_took:
                self.text_stop("press")
        if word == "take":                      # the operator takes control back while nothing is sent
            self.control, self.off_first = 0, 6
            self.say(ACCESS, bytes([0, 6]))
        if word == "trip":                      # its transmit timer or a protection ends what a link sends
            if rest == "state":                 # and its state happens to say so first
                self.keyed = False
                self.state()
                self.keyed = True
            if self.wpm:                        # with a text, the reason is the protection's own: 34 the TX timer, 33 SWR
                self.say(PTT_STATE, bytes([0, 1, 34]))
                return self.text_stop("radio", 1)
            self.key(False, 6, by="radio")
        if word == "decode":                    # one line of FT8, the last part of its slot
            self.say(FT8_LIST, struct.pack("<HBBBbhHBB", 100, 1, 1, 1, -9, 20, 1200, 0, len(rest)) + rest.encode())
        if word == "caps":                      # HELLO_ACK's two words, from the next session on
            self.caps, self.caps2 = map(int, rest.split())
        if word == "flash":                     # it takes a firmware over the cable: the port's name in the settings, and a file with what it runs
            link, image = map(pathlib.Path, rest.split())
            self.flash = Flash(link.parent, image.read_bytes())
            self.flash.link = link
            link.symlink_to(self.port)
            os.set_blocking(self.master, False)
        if word == "mv":
            self.flash.mv = int(rest)
        if word == "slow":
            self.flash.slow = float(rest)
        if word == "cut":                       # the cable comes out once so many bytes more are written
            self.cut_at = (self.pull, sum(self.flash.programmed) * 32 + int(rest))
        if word == "in":                        # and in again
            self.pull(False)
        if word == "dump":
            pathlib.Path(rest).write_bytes(self.flash.image(11 * Flash.SECTOR))
        if word == "show":                      # a line about itself, for a test in another process (webview.py)
            print(json.dumps({"asks": sum(k in (PTT, 0x51, 0x96, 0x9E, 0xB1, 0xDA, 0xD7, 0xDD) for _, k, _ in self.log), "flash": self.flash and self.flash.show(), "chans": {i: c.hex() for i, c in self.chans.items()}, "rows": {i: r[0] for i, r in ROWS.items()}, "hz": self.hz, "keyed": self.keyed, "ons": self.ons, "said": self.said, "cw": self.cw, "offs": self.offs, "row": self.row, "iq_no": self.iq_no, "made": self.made, "streams": {str(k): v[0] for k, v in self.streams.items()}}), flush=True)
        if word == "quiet":
            self.silent = rest == "1"
        if word == "pull":
            self.gone = True

    def run(self, orders=None):
        self.thread = threading.current_thread()
        told = b""                              # orders, read past Python's own buffer: select sees nothing of what is in there
        while not self.gone:
            ready = select.select(([] if self.master is None else [self.master]) + ([orders] if orders else []), [], [], 0.02)[0]
            while self.todo:
                self.todo.pop(0)()
            if self.master is not None and self.master in ready:
                try:
                    self.feed(os.read(self.master, 4096))
                except OSError:
                    time.sleep(0.05)
            if orders in ready:
                got = os.read(orders.fileno(), 65536)
                if not got:
                    return
                *lines, told = (told + got).split(b"\n")
                for line in lines:
                    self.order(line.decode())
            self.tick()
        if self.master is not None:
            os.close(self.master)
            os.close(self.slave)


if __name__ == "__main__":
    radio = Radio()
    print(radio.port, flush=True)
    radio.run(sys.stdin)

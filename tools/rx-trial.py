#!/usr/bin/env python3
"""rx-trial: receive-only trials of the radio's decoders over the open protocol (docs/protocol.md), USB link.

One row per run: set the frequency and mode, turn one decoder on, send FT8_CLOCK from the PC's UTC where the
decoder uses slots, collect the radio's pushes for a fixed time, turn the decoder off, put the state back.
The raw log (every frame, both ways, as hex) goes to the log folder; one summary line goes to stdout and to
summary.txt there. The summary holds counts, SNR ranges and frame types only, never a decoded text.

It sends only the frame types in ALLOWED, each checked again on the bytes that go out (check_out): never PTT,
FT8_SEND, JS8_SEND, TEXT_SEND, a PACKET, a key press, a stock CAT frame, tune or carrier.

--cat (rx-trials-2): no CONTROL; the link stays listen-only and the row tunes by the stock-style CAT frames
0x09 (VFO A Hz inside a ham band, VFO B 0: left alone) and 0x0A (VFO A's mode, VFO B 0xFF: left alone),
the only two CAT frames check_out lets through, and only on a link opened with --cat. FT8, FT4 and JS8 go on
by pmr171_ft8_mode alone, written in RAM by `tools/swd/run.py ft8-mode` (read back, put back after the row,
then a CAT frequency change so a save follows, and read once more).

A run holds the radio's lock (tools/radiolock.py) from start to end; the run.py it starts for ft8-mode goes
ahead under it.
"""
from __future__ import annotations

import argparse
import json
import os
import select
import shlex
import statistics
import subprocess
import struct
import sys
import time
import tty
from collections import Counter, defaultdict

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pmr171"))
from pmr171.oproto import SYNC, Decoder, Stream, T, frame  # noqa: E402
from pmr171.fwupdate import parse_hello_ack  # noqa: E402
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import testguard  # noqa: E402

SET_DESC, SET_DESC_R = 0x87, 0x88
ALLOWED = {T.HELLO, T.BYE, T.PING, T.PONG, T.CONTROL, T.STATE_GET, T.STATE_SET, T.SUBSCRIBE, T.MENU_READ,
           T.SET_GET, SET_DESC, T.SET_VALUE, T.FT8_CTL, T.FT8_CLOCK, T.JS8_CTL, T.JS8_TABLE}
STATE_SET_OK = 0x01 | 0x04 | 0x08          # RX Hz, mode, filter; never TX Hz (0x02) or power (0x10, 0x20)
FT8_MODES = {0: "off", 1: "ft8", 2: "ft4"}
DAY_MS = 86400000
DECODER_LABELS = ("DECODER", "CW DECODER", "DIGITAL ON MODE", "MODE")   # MODE: the Mode key's row (usb-control)   # the only settings SET_VALUE may change
CAT_SYNC, CAT_FREQ, CAT_MODE = b"\xA5\xA5\xA5\xA5", 0x09, 0x0A
CAT_MODES = {0: 1, 1: 0, 2: 2, 3: 3, 4: 4, 5: 6, 7: 7}   # STATE mode to cat_mode (firmware/cat/cat_proto.h)
CAT_B_KEEP = 0xFF                                         # 0x0A's VFO B mode: none, so VFO B keeps its own
HAM_HZ = ((1800000, 2000000), (3500000, 4000000), (5330500, 5406500), (7000000, 7300000), (10100000, 10150000),
          (14000000, 14350000), (18068000, 18168000), (21000000, 21450000), (24890000, 24990000),
          (28000000, 29700000), (50000000, 54000000), (144000000, 148000000), (222000000, 225000000),
          (420000000, 450000000))                         # Region 2
FT8_RAM = {"ft8": 1, "ft4": 2, "js8": 3}                 # pmr171_ft8_mode: 1 FT8, 2 FT4, 3 JS8 Normal
SWD_RUN = os.path.join(os.path.dirname(os.path.abspath(__file__)), "swd", "run.py")


def load_radiolock():
    """tools/radiolock.py: the one lock every program that talks to the radio holds."""
    import importlib.util
    if "openpmr_radiolock" not in sys.modules:
        spec = importlib.util.spec_from_file_location("openpmr_radiolock", os.path.join(
            os.path.dirname(os.path.abspath(__file__)), "radiolock.py"))
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        sys.modules["openpmr_radiolock"] = m
    return sys.modules["openpmr_radiolock"]


RL = load_radiolock()


class Refused(Exception):
    """The runner itself refused to send a frame."""


class LinkLost(Exception):
    pass


class RadioRefused(Exception):
    def __init__(self, code, about, detail):
        super().__init__(f"ERROR code {code} to 0x{about:02X} detail {detail}")
        self.code, self.about, self.detail = code, about, detail


def cat_crc(b: bytes) -> int:
    crc = 0xFFFF
    for x in b:
        crc ^= x << 8
        for _ in range(8):
            crc = (crc << 1 ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
    return crc


def cat_frame(cmd: int, data: bytes) -> bytes:
    body = bytes([len(data) + 3, cmd]) + data
    return CAT_SYNC + body + struct.pack(">H", cat_crc(body))


def check_cat(data: bytes) -> int:
    """0x100 | the command of a CAT frame check_out may let through (--cat only), or Refused."""
    if len(data) < 8 or data[4] + 5 != len(data) or cat_crc(data[4:-2]) != struct.unpack(">H", data[-2:])[0]:
        raise Refused("CAT frame length or CRC wrong")
    cmd, d = data[5], data[6:-2]
    if cmd == CAT_FREQ and len(d) == 8:
        a, b = struct.unpack(">II", d)
        if b != 0 or not any(lo <= a <= hi for lo, hi in HAM_HZ):
            raise Refused("CAT 0x09 only VFO A inside a ham band, VFO B 0")
        return 0x100 | cmd
    if cmd == CAT_MODE and len(d) == 2 and d[0] in CAT_MODES.values() and d[1] == CAT_B_KEEP:
        return 0x100 | cmd
    raise Refused(f"CAT 0x{cmd:02X} is not on the allowlist (only 0x09 and 0x0A, as above)")


def check_out(data: bytes, decoder_item=None, cat=False) -> int:
    """The type of an outgoing frame, or Refused: the allowlist, checked on the very bytes sent."""
    if cat and data[:4] == CAT_SYNC:
        return check_cat(data)
    if len(data) < 8 or data[:2] != SYNC:
        raise Refused("not an open-protocol frame (a stock CAT frame or raw bytes)")
    n = data[2] | data[3] << 8
    if len(data) != n + 8:
        raise Refused("frame length does not match its header")
    mtype, p = data[4], data[6:6 + n]
    if mtype not in ALLOWED:
        raise Refused(f"type 0x{mtype:02X} is not on the allowlist")
    if mtype == T.STATE_SET and (not p or p[0] & ~STATE_SET_OK):
        raise Refused("STATE_SET may set only RX Hz, mode and filter")
    if mtype == T.SET_VALUE and (decoder_item is None or len(p) < 2 or struct.unpack_from("<H", p)[0] != decoder_item):
        raise Refused("SET_VALUE only for the DECODER setting")
    if mtype == T.FT8_CTL and (len(p) != 1 or p[0] not in FT8_MODES):
        raise Refused("FT8_CTL only off, FT8 or FT4")
    if mtype == T.JS8_CTL and (len(p) < 1 or p[0] > 4):
        raise Refused("JS8_CTL only 0-4")
    if mtype == T.SUBSCRIBE and (not p or p[0] == Stream.AUDIO):
        raise Refused("no audio stream")
    if mtype == T.CONTROL and (len(p) != 1 or p[0] > 1):
        raise Refused("CONTROL takes 0 or 1")
    return mtype


class Port:
    """The CDC ACM port, raw, without pyserial."""

    def __init__(self, path):
        try:
            path = testguard.port(path)
        except testguard.Refused as e:
            raise Refused(str(e))
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        tty.setraw(self.fd)

    def write(self, data: bytes) -> None:
        view, end = memoryview(data), time.monotonic() + 2.0
        while view:
            if time.monotonic() > end:
                raise LinkLost("write stalled for 2 s")
            select.select([], [self.fd], [], 0.5)
            try:
                view = view[os.write(self.fd, view):]
            except BlockingIOError:
                continue

    def read(self, timeout: float) -> bytes:
        r, _, _ = select.select([self.fd], [], [], timeout)
        if not r:
            return b""
        data = os.read(self.fd, 4096)
        if not data:
            raise LinkLost("port closed")
        return data

    def close(self) -> None:
        os.close(self.fd)


def printable(b: bytes) -> bool:
    return all(32 <= c < 127 for c in b)


def parse_lines(p: bytes, most: int) -> tuple:
    """FT8_LIST and JS8_LIST: (slot, mode, flags, [(snr, dt, hz, kind, text)]); ValueError when it doesn't add up."""
    slot, mode, flags, n = struct.unpack_from("<HBBB", p)
    off, lines = 5, []
    for _ in range(n):
        snr, dt, hz, kind, m = struct.unpack_from("<bhHBB", p, off)
        off += 7
        if m > most or off + m > len(p):
            raise ValueError("line past the payload")
        lines.append((snr, dt, hz, kind, p[off:off + m]))
        off += m
    if off != len(p):
        raise ValueError("bytes after the last line")
    return slot, mode, flags, lines


def spectrum_points(p: bytes) -> tuple:
    """(centre Hz, span Hz, levels in dB) from a SPECTRUM payload."""
    _, centre, span, floor_x10, step_x10, n = struct.unpack_from("<HIIhBH", p)
    pts = p[15:15 + n]
    if len(pts) != n or n == 0:
        raise ValueError("short spectrum")
    return centre, span, [floor_x10 / 10 + v * step_x10 / 10 for v in pts]


def find_peak(frames: list, lo: int, hi: int) -> tuple | None:
    """(peak Hz, dB over the window's median) from SPECTRUM frames with one centre and span, or None."""
    if not frames:
        return None
    centre, span, _ = frames[-1]
    same = [lv for c, s, lv in frames if c == centre and s == span and len(lv) == len(frames[-1][2])]
    n = len(same[0])
    avg = [sum(col) / len(same) for col in zip(*same)]
    hz = [centre - span / 2 + (i + 0.5) * span / n for i in range(n)]
    win = [i for i in range(n) if lo <= hz[i] <= hi]
    if len(win) < 5:
        return None
    med = statistics.median(avg[i] for i in win)
    i = max(win, key=lambda k: avg[k])
    return int(hz[i]), round(avg[i] - med, 1)


class Stats:
    def __init__(self):
        self.types, self.slots, self.snr = Counter(), defaultdict(int), []
        self.js8_slots, self.js8_msgs, self.js8_lost = defaultdict(int), 0, 0
        self.text, self.text_bad, self.decode, self.navtex = Counter(), 0, Counter(), [0, 0, 0]
        self.packets, self.sig, self.peaks, self.spec = 0, [], [], []
        self.errors, self.pong, self.gps, self.ft8_state, self.garbage = [], None, None, None, 0

    def take(self, mtype: int, p: bytes) -> None:
        self.types[mtype] += 1
        try:
            self._take(mtype, p)
        except (struct.error, ValueError, IndexError):
            self.garbage += 1

    def _take(self, mtype, p):
        if mtype == T.FT8_LIST:
            slot, _, _, lines = parse_lines(p, 35)
            self.slots[slot] += len(lines)
            self.snr += [s for s, *_ in lines]
            self.garbage += sum(not printable(t) for *_, t in lines)
        elif mtype == T.JS8_LIST:
            slot, _, _, lines = parse_lines(p, 12)
            self.js8_slots[slot] += len(lines)
            self.snr += [s for s, *_ in lines]
        elif mtype == T.JS8_MSG:
            self.js8_msgs += 1
            self.js8_lost += bool(p[1] & 0x04)
        elif mtype == T.TEXT:
            self.text[p[0]] += len(p) - 2
            self.text_bad += sum(not (32 <= c < 127 or c in (10, 13)) for c in p[2:])
        elif mtype == T.DECODE:
            self.decode[f"{p[0]}.{p[1]}"] += 1
            if p[0] == 1 and p[1] == 2:
                complete, chars, lost = struct.unpack_from("<BHH", p, 2)
                self.navtex = [self.navtex[0] + complete, self.navtex[1] + chars, self.navtex[2] + lost]
        elif mtype == T.PACKET:
            self.packets += 1
        elif mtype == T.METERS:
            self.sig.append(struct.unpack_from("<h", p)[0] / 10)
        elif mtype == T.SPECTRUM:
            c, s, lv = spectrum_points(p)
            self.spec = (self.spec + [(c, s, lv)])[-40:]
            self.peaks.append(round(max(lv) - statistics.median(lv), 1))
        elif mtype == T.ERROR:
            self.errors.append(tuple(p[:4]))
        elif mtype == T.PONG and len(p) >= 20:
            self.pong = struct.unpack_from("<IIII", p, 4)
        elif mtype == T.GPS:
            self.gps = (p[0], p[1], p[2])
        elif mtype == T.FT8_STATE:
            self.ft8_state = (p[0], p[1])

    def line(self) -> str:
        def rng(v):
            return f"{min(v):g}..{max(v):g}" if v else "none"
        out = [f"frames {sum(self.types.values())}"]
        if self.slots or self.types[T.FT8_LIST]:
            out.append(f"ft8 slots {len(self.slots)} decodes {sum(self.slots.values())} per-slot "
                       f"{[self.slots[k] for k in sorted(self.slots)]}")
        if self.js8_slots or self.js8_msgs:
            out.append(f"js8 slots {len(self.js8_slots)} frames {sum(self.js8_slots.values())} msgs {self.js8_msgs}"
                       f" (frame lost {self.js8_lost})")
        if self.snr:
            out.append(f"snr {rng(self.snr)} dB")
        if self.text:
            out.append(f"text chars {dict(self.text)} non-printable {self.text_bad}")
        if self.decode:
            out.append(f"decode {dict(self.decode)} navtex complete/chars/lost {self.navtex}")
        if self.types[T.PACKET]:
            out.append(f"packets {self.packets}")
        if self.gps:
            out.append(f"gps fix {self.gps[0]} flags 0x{self.gps[1]:02X} sats {self.gps[2]}")
        out.append(f"signal {rng(self.sig)} dBm")
        out.append(f"spectrum peak-over-median {rng(self.peaks)} dB")
        out.append(f"errors {self.errors or 'none'} garbage {self.garbage}")
        if self.pong:
            out.append("radio drops too_big/bad_crc/bad_len/idle %d/%d/%d/%d" % self.pong)
        if self.ft8_state:
            out.append(f"ft8_state mode {self.ft8_state[0]} clock {self.ft8_state[1]}")
        return " | ".join(out)


# These can hold the owner's call sign (TEXT_SEND, the FT8 station, FT8, JS8 and packet sends): their bytes stay out of a log.
# A SETTING's text is cut too: the "FT8 station" row's is the call sign.
PRIVATE = {0x51, 0x95, 0x96, 0x97, 0x98, 0x9E, 0x9F}


def log_bytes(mtype, p):
    """A frame's payload as a log may hold it."""
    if mtype in PRIVATE:
        return {"len": len(p), "hex": ""}
    if mtype == T.SETTING and len(p) > 16 and struct.unpack_from("<H", p)[0] == 0x4000 + 525:
        return {"len": len(p), "hex": p[:15].hex()}
    return {"hex": p.hex()}


class Link:
    def __init__(self, port, log, clock=time.monotonic):
        self.port, self.log, self.clock = port, log, clock
        self.dec, self.seq, self.inbox, self.stats = Decoder(), 0, [], Stats()
        self.decoder_item, self.t0, self.cat = None, clock(), False
        self.last_out = self.t0   # the last frame of ours out: the radio closes a session silent for 5 s

    def _note(self, way, mtype, seq, p):
        self.log.write(json.dumps({"t": round(self.clock() - self.t0, 3), "dir": way, "type": mtype,
                                   "seq": seq, **log_bytes(mtype, p)}) + "\n")

    def send(self, mtype: int, payload: bytes = b"") -> int:
        self.seq = (self.seq + 1) & 0xFF
        data = frame(mtype, self.seq, payload)
        check_out(data, self.decoder_item)
        self._note("out", mtype, self.seq, payload)
        self.port.write(data)
        self.last_out = self.clock()
        return self.seq

    def send_cat(self, cmd: int, data: bytes) -> None:
        out = cat_frame(cmd, data)
        check_out(out, self.decoder_item, self.cat)
        self._note("out", 0x100 | cmd, None, data)
        self.port.write(out)

    def pump(self, timeout: float) -> None:
        for mtype, seq, p in self.dec.feed(self.port.read(timeout), int(self.clock() * 1000)):
            self._note("in", mtype, seq, p)
            self.stats.take(mtype, p)
            if mtype == T.PING:
                self.send(T.PONG, p[:4])
                continue
            self.inbox = (self.inbox + [(mtype, seq, p)])[-512:]

    def request(self, mtype, payload, replies, timeout=2.0) -> bytes:
        self.inbox = [q for q in self.inbox if q[0] not in replies]
        seq, end = self.send(mtype, payload), self.clock() + timeout
        while True:
            for i, (m, s, p) in enumerate(self.inbox):
                if m == T.SETTING and len(p) > 2 and p[2] & 2:   # pushed: a row that changed on the radio (the clock's second does, once a
                    continue                                     # pass), not the answer, which can be any other row, TX lock's too
                if m in replies:
                    del self.inbox[i]
                    return p
                if m == T.ERROR and len(p) >= 4 and p[2] == seq and p[1] == mtype:
                    del self.inbox[i]
                    raise RadioRefused(p[0], p[1], p[3])
            if self.clock() >= end:
                raise LinkLost(f"no answer to 0x{mtype:02X} in {timeout} s")
            self.pump(min(0.25, max(0.01, end - self.clock())))

    def take(self, mtype):
        got = [p for m, _, p in self.inbox if m == mtype]
        self.inbox = [q for q in self.inbox if q[0] != mtype]
        return got


def utc_ms() -> int:
    return int(time.time() * 1000) % DAY_MS


def hello(link, control=True, wait=5.0) -> dict:
    """HELLO, then CONTROL unless `control` is False (listen-only: reads and streams only, protocol 2.3)."""
    name = b"rx-trial"
    ack = parse_hello_ack(link.request(T.HELLO, struct.pack("<BBHB", 1, 6, 1024, len(name)) + name, {T.HELLO_ACK}))
    if not control:
        return ack
    acc = link.request(T.CONTROL, b"\x01", {T.ACCESS}, 3.0)
    end, ping = link.clock() + wait, link.clock() + 1.5
    while acc[0] == 1 and link.clock() < end:   # 1: the radio asks the person at it (protocol 2.3)
        got = link.take(T.ACCESS)
        acc = got[-1] if got else acc
        link.pump(0.25)
        if link.clock() >= ping:                 # a PING every 1.5 s keeps the session while the prompt shows
            link.send(T.PING, struct.pack("<I", link.seq))
            ping += 1.5
    if acc[0] != 2:
        raise LinkLost(f"control not given: access {acc[0]} reason {acc[1]}")
    return ack


def regain(port_path, log, cap=30.0, clock=time.monotonic, sleep=time.sleep, opener=None):
    """usb-control: the radio restarted (the link lost): open the port again as it comes back, HELLO and CONTROL,
    which "USB control: Allow" grants at once.  Returns (link, seconds); raises LinkLost after `cap` seconds."""
    t0 = clock()
    while True:
        try:
            link = Link((opener or Port)(port_path), log)
            hello(link, control=True, wait=5.0)
            return link, clock() - t0
        except (LinkLost, OSError) as e:
            if clock() - t0 >= cap:
                raise LinkLost(f"not back with control in {cap:.0f} s: {e}")
            sleep(1.0)


def read_menu(link, path) -> dict:
    first, items = 0, {}
    for _ in range(64):                          # the radio answers in parts: MENU_END names the next item
        link.send(T.MENU_READ, struct.pack("<HH", first, 2000))
        end, nxt = link.clock() + 10, None
        while link.clock() < end and nxt is None:
            link.pump(0.25)
            for p in link.take(T.MENU_ITEM):
                item, parent, kind, flags, n = struct.unpack_from("<HHBBB", p)
                items[item] = {"label": p[7:7 + n].decode("utf-8", "replace"), "kind": kind, "parent": parent}
            got = link.take(T.MENU_END)
            nxt = struct.unpack_from("<H", got[0])[0] if got else None
        if nxt is None or nxt <= first:
            break
        first = nxt
    menu = {"items": items, "choices": {}}
    for item, it in items.items():
        if it["label"].strip().upper() in DECODER_LABELS + ("GPS",) and it["kind"] in (1, 3):
            p = link.request(SET_DESC, struct.pack("<HH", item, 0), {SET_DESC_R})
            count = struct.unpack_from("<H", p, 4)[0]
            off = 10
            off += 1 + p[off]
            off += 1 + p[off]
            names = []
            while off < len(p):
                names.append(p[off + 1:off + 1 + p[off]].decode("utf-8", "replace"))
                off += 1 + p[off]
            menu["choices"][str(item)] = {"label": it["label"], "count": count, "names": names}
    with open(path, "w") as f:
        json.dump(menu, f)
    return menu


def decoder_choice(menu, spec):
    """'LABEL=CHOICE' (or a DECODER choice alone) to (item, value); only the labels in DECODER_LABELS."""
    label, _, name = spec.rpartition("=")
    label = (label or "DECODER").strip().upper()
    if label not in DECODER_LABELS:
        raise Refused(f"setting {label} is not a decoder setting")
    for item, c in menu["choices"].items():
        if c["label"].strip().upper() == label:
            for i, n in enumerate(c["names"]):
                if n.strip().upper() == name.strip().upper():
                    return int(item), i
    raise Refused(f"no {label} choice named {name}")


def set_state(link, hz=None, mode=None) -> tuple:
    mask, body = 0, b""
    if hz is not None:
        mask, body = mask | 1, body + struct.pack("<I", hz)
    if mode is not None:
        mask, body = mask | 4, body + struct.pack("<B", mode)
    p = link.request(T.STATE_SET, bytes([mask]) + body, {T.STATE})
    return struct.unpack_from("<IIBB", p)


def cat_tune(port_path, log, hz, mode) -> None:
    """CAT 0x0A then 0x09 in a port session of their own, no HELLO: once a HELLO claims the radio's USB port,
    every packet is the open protocol's until DTR falls (fork pmr171_oproto_glue.c), so the close comes first."""
    if mode not in CAT_MODES:
        raise Refused(f"mode {mode} has no CAT mode")
    link = Link(Port(port_path), log)
    link.cat = True
    try:
        link.send_cat(CAT_MODE, bytes([CAT_MODES[mode], CAT_B_KEEP]))
        collect(link, 0.5)
        link.send_cat(CAT_FREQ, struct.pack(">II", hz, 0))
        collect(link, 0.7)
    finally:
        link.port.close()


def ft8_ram(elf, value=None) -> int:
    """pmr171_ft8_mode over SWD (tools/swd/run.py ft8-mode): written when value is given; the value read."""
    cmd = [sys.executable, "-I", SWD_RUN, "ft8-mode", elf] + ([] if value is None else ["--value", str(value), "--write"])
    p = subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                       timeout=120)
    for ln in p.stdout.splitlines():
        if ln.startswith("ft8-mode: ") and " reads " in ln:
            got = int(ln.rsplit(" reads ", 1)[1].split()[0])
            if p.returncode == 0 and (value is None or got == value):
                return got
    raise LinkLost(f"ft8-mode over SWD: exit {p.returncode}: {p.stdout.strip().splitlines()[-1:] or ''}")


def collect(link, secs, clock_every=None):
    # a PING 2 s after the last frame out, not 2 s into this call: short collects between other work (an SWD
    # key press run as a subprocess) never pinged, and the radio closed the session after 5 s (link-oddities)
    end, clk = link.clock() + secs, link.clock() + (clock_every or 1e9)
    while link.clock() < end:
        if link.clock() - link.last_out >= 2:
            link.send(T.PING, struct.pack("<I", link.seq))
        link.pump(0.25)
        if link.clock() >= clk:
            link.send(T.FT8_CLOCK, struct.pack("<I", utc_ms()))
            clk += clock_every


def run_row(link, a, menu, session=True) -> str:
    note = []
    if a.listen and (a.hz or a.find or a.decoder != "none"):
        raise Refused("listen-only: no tuning and no decoder")
    if a.cat:
        raise Refused("--cat rows run by run_row_cat")
    tune = lambda hz, mode: set_state(link, hz, mode)
    if session:
        hello(link, control=not a.listen)
    orig = struct.unpack_from("<IIBB", link.request(T.STATE_GET, b"", {T.STATE}))
    note.append(f"state rx {orig[0]} mode {orig[2]} flags 0x{orig[3]:02X}" + (" listen-only" if a.listen else ""))
    undo = [lambda: tune(orig[0], orig[2])] if a.hz else []
    try:
        for stream, rate, pts in ((Stream.METERS, 2, 0), (Stream.SPECTRUM, 2, 512), (Stream.TEXT, 1, 0),
                                  (Stream.GPS, 1, 0)):
            link.request(T.SUBSCRIBE, struct.pack("<BBH", stream, rate, pts), {T.SUBSCRIBED})
            undo.append(lambda s=stream: link.send(T.SUBSCRIBE, struct.pack("<BBH", s, 0, 0)))
        if a.hz:
            got = tune(a.hz, a.mode)
            note.append(f"tuned {got[0]} mode {got[2]}")
            if got[0] != a.hz or got[2] != a.mode:
                note.append("STATE differs from the asked")
        if a.find:
            lo, hi = (int(x) for x in a.find.split("-"))
            link.stats.spec = []
            collect(link, 8)
            pk = find_peak(link.stats.spec, lo, hi)
            if not pk or pk[1] < a.min_db:
                return "; ".join(note + [f"no signal found ({pk[1] if pk else 'no spectrum'} dB over median)"])
            got = tune(pk[0] - a.audio_hz, a.mode)
            note.append(f"peak {pk[1]} dB, retuned {got[0]}")
            link.stats.spec = []
        dec = a.decoder
        if dec in ("ft8", "ft4"):
            link.request(T.FT8_CLOCK, struct.pack("<I", utc_ms()), {T.FT8_STATE})
            undo.append(lambda: link.request(T.FT8_CTL, b"\x00", {T.FT8_STATE}))
            link.request(T.FT8_CTL, bytes([1 if dec == "ft8" else 2]), {T.FT8_STATE})
        elif dec == "js8":
            link.request(T.FT8_CLOCK, struct.pack("<I", utc_ms()), {T.FT8_STATE})
            undo.append(lambda: link.request(T.JS8_CTL, struct.pack("<Bh", 0, 0), {T.JS8_CTL}))
            link.request(T.JS8_CTL, struct.pack("<Bh", 1, 0), {T.JS8_CTL})
            link.request(T.JS8_TABLE, b"\x00", {T.JS8_TABLE})
        elif dec.startswith("set:"):
            item, val = decoder_choice(menu, dec[4:])
            link.decoder_item = item
            was = struct.unpack_from("<i", link.request(T.SET_GET, struct.pack("<H", item), {T.SETTING}), 3)[0]
            undo.append(lambda: link.request(T.SET_VALUE, struct.pack("<Hi", item, was), {T.SETTING}))
            now = struct.unpack_from("<i", link.request(T.SET_VALUE, struct.pack("<Hi", item, val), {T.SETTING}), 3)[0]
            note.append(f"decoder {val} (was {was}, now {now})")
        collect(link, a.secs, 60 if dec in ("ft8", "ft4", "js8") else None)
        link.request(T.PING, struct.pack("<I", 7), {T.PONG})
        return "; ".join(note + ["collected"])
    finally:
        for u in reversed(undo):
            try:
                u()
            except (LinkLost, RadioRefused, Refused, OSError) as e:
                note.append(f"undo failed: {e}")
        try:
            if session:
                link.send(T.BYE)
        except (LinkLost, Refused, OSError):
            pass


def run_row_cat(port_path, a, menu, log, stats=None):
    """One --cat row: listen-only sessions for the pushes, CAT in sessions of its own between them, FT8, FT4
    and JS8 by pmr171_ft8_mode over SWD. (result, the last link) for report(); the undo's notes included."""
    note, undo = [], []
    try:
        res, link = _cat_body(port_path, a, menu, log, stats, note, undo)
        n = len(note)
    finally:
        for u in reversed(undo):
            try:
                u()
            except (LinkLost, RadioRefused, Refused, OSError, subprocess.TimeoutExpired) as e:
                note.append(f"undo failed: {e}")
    return "; ".join([res] + note[n:]), link


def _cat_body(port_path, a, menu, log, stats, note, undo):
    dec = a.decoder
    if dec in FT8_RAM and not a.elf:
        raise Refused("--cat with ft8, ft4 or js8 needs --elf (the running image)")
    if dec not in FT8_RAM and dec != "none" and not dec.startswith("set:"):
        raise Refused(f"--cat: decoder {dec} has no route without control")
    stats = stats or Stats()

    def listen():
        link = Link(Port(port_path), log)
        link.stats = stats
        try:
            hello(link, control=False)
            for stream, rate, pts in ((Stream.METERS, 2, 0), (Stream.SPECTRUM, 2, 512), (Stream.TEXT, 1, 0),
                                      (Stream.GPS, 1, 0)):
                link.request(T.SUBSCRIBE, struct.pack("<BBH", stream, rate, pts), {T.SUBSCRIBED})
            if dec in FT8_RAM:                   # a JS8_TABLE ask (listen-only) starts the session's FT8_LIST
                link.send(T.JS8_TABLE, b"\x00")  # and JS8 pushes (fork pmr171_oproto_glue.c, ft8_on)
            return link
        except BaseException:
            link.port.close()
            raise

    def close(link):
        try:
            link.send(T.BYE)
        except (LinkLost, Refused, OSError):
            pass
        link.port.close()

    def state(link):
        return struct.unpack_from("<IIBB", link.request(T.STATE_GET, b"", {T.STATE}))

    link = listen()
    try:
        orig = state(link)
        note.append(f"state rx {orig[0]} mode {orig[2]} flags 0x{orig[3]:02X}")
        if dec.startswith("set:"):
            item, val = decoder_choice(menu, dec[4:])
            now = struct.unpack_from("<i", link.request(T.SET_GET, struct.pack("<H", item), {T.SETTING}), 3)[0]
            note.append(f"decoder setting {now}, wanted {val}")
            if now != val:
                return "; ".join(note + ["needs the owner"]), link
    finally:
        close(link)
    try:
        if a.hz:
            undo.append(lambda: cat_tune(port_path, log, orig[0], orig[2]))
            cat_tune(port_path, log, a.hz, a.mode)
        if dec in FT8_RAM:
            was = ft8_ram(a.elf)
            undo.insert(0, lambda: note.append(f"ft8_mode after the CAT change {ft8_ram(a.elf)}"))
            undo.append(lambda: ft8_ram(a.elf, was))
            note.append(f"ft8_mode {ft8_ram(a.elf, FT8_RAM[dec])} by SWD (was {was})")
        link = listen()
        try:
            got = state(link)
            note.append(f"tuned {got[0]} mode {got[2]} by CAT")
            if a.hz and (got[0] != a.hz or got[2] != a.mode):
                note.append("STATE differs from the asked")
            if a.find:
                lo, hi = (int(x) for x in a.find.split("-"))
                stats.spec = []
                collect(link, 8)
                pk = find_peak(stats.spec, lo, hi)
                if not pk or pk[1] < a.min_db:
                    return "; ".join(note + [f"no signal found ({pk[1] if pk else 'no spectrum'} dB over median)"]), link
                close(link)
                cat_tune(port_path, log, pk[0] - a.audio_hz, a.mode)
                link = listen()
                got = state(link)
                note.append(f"peak {pk[1]} dB, retuned {got[0]}")
                stats.spec = []
            collect(link, a.secs)
            link.request(T.PING, struct.pack("<I", 7), {T.PONG})
            return "; ".join(note + ["collected"]), link
        finally:
            close(link)
    finally:
        pass


def batch(port_path, logdir, rows_file, cat=False, elf=None) -> int:
    """Every row of `rows_file` (one row's arguments a line) in one session: the operator accepts control once."""
    rows = [parser().parse_args(shlex.split(ln)) for ln in open(rows_file) if ln.strip() and not ln.startswith("#")]
    for r in rows:
        r.cat, r.elf = r.cat or cat, r.elf or elf
    if cat:
        fails = 0
        for r in rows:
            stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
            with open(os.path.join(logdir, f"{r.row}-{stamp}.jsonl"), "w") as log:
                result, link = cat_row(port_path, r, logdir, log)
            fails += result.startswith("FAILED")
            report(logdir, stamp, r, result, link)
        return 1 if fails else 0
    if sum(r.secs for r in rows) > 3600 or any(r.secs > 900 or r.row in ("menu", "batch") for r in rows):
        raise SystemExit("more than 60 minutes of radio time")
    menu_path = os.path.join(logdir, "menu.json")
    menu = json.load(open(menu_path)) if os.path.exists(menu_path) else {"choices": {}}
    port, fails = Port(port_path), 0
    with open(os.path.join(logdir, f"batch-{time.strftime('%Y%m%dT%H%M%SZ', time.gmtime())}.jsonl"), "w") as log:
        link = Link(port, log)
        try:
            if not cat:
                print("batch: accept the control prompt on the radio within 60 s", flush=True)
            hello(link, control=not cat, wait=62.0)
            for r in rows:
                stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
                link.stats, link.decoder_item = Stats(), None
                with open(os.path.join(logdir, f"{r.row}-{stamp}.jsonl"), "w") as link.log:
                    try:
                        result = run_row(link, r, menu, session=False)
                    except (LinkLost, RadioRefused, Refused, OSError) as e:
                        result = f"FAILED: {type(e).__name__}: {e}"
                fails += result.startswith("FAILED")
                report(logdir, stamp, r, result, link)
                if "LinkLost" in result or "OSError" in result:
                    if cat:
                        break
                    link, secs = regain(port_path, log)   # usb-control: back with control, no one at the radio
                    port = link.port
                    print(f"batch: link back with control after {secs:.1f} s", flush=True)
        except (LinkLost, RadioRefused, Refused, OSError) as e:
            print(f"batch FAILED: {type(e).__name__}: {e}")
            fails += 1
        finally:
            try:
                link.log = log
                link.send(T.BYE)
            except (LinkLost, Refused, OSError):
                pass
            port.close()
    return 1 if fails else 0


def cat_row(port_path, a, logdir, log):
    """run_row_cat with its failures as a FAILED result, as run_row's are."""
    menu_path = os.path.join(logdir, "menu.json")
    menu = json.load(open(menu_path)) if os.path.exists(menu_path) else {"choices": {}}
    stats = Stats()
    try:
        return run_row_cat(port_path, a, menu, log, stats)
    except (LinkLost, RadioRefused, Refused, OSError, subprocess.TimeoutExpired) as e:
        link = Link(None, log)
        link.stats = stats
        return f"FAILED: {type(e).__name__}: {e}", link


def report(logdir, stamp, a, result, link) -> None:
    line = (f"{stamp} {a.row} hz {a.hz} mode {a.mode} decoder {a.decoder} secs {a.secs:g}: {result} || "
            f"{link.stats.line()} | host bad_crc/bad_len/skipped {link.dec.bad_crc}/{link.dec.bad_len}/{link.dec.skipped}")
    print(line, flush=True)
    with open(os.path.join(logdir, "summary.txt"), "a") as f:
        f.write(line + "\n")


def parser():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("row", help="the row's name, 'menu' to read the menu, or 'batch' with --rows")
    ap.add_argument("--rows", help="batch: a file of rows, one row's arguments a line")
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--hz", type=int)
    ap.add_argument("--mode", type=int, default=1, help="0 LSB, 1 USB, 2 CW, 4 AM, 5 FM, 7 digital USB")
    ap.add_argument("--decoder", default="none", help="ft8, ft4, js8, set:<LABEL>=<choice>, none")
    ap.add_argument("--secs", type=float, default=60)
    ap.add_argument("--find", help="LO-HI Hz: retune to the strongest spectrum peak there first")
    ap.add_argument("--audio-hz", type=int, default=0, help="with --find: the dial goes this far below the peak")
    ap.add_argument("--min-db", type=float, default=10)
    ap.add_argument("--cat", action="store_true", help="no CONTROL: tune by CAT 0x09 and 0x0A; FT8, FT4 and JS8 "
                    "by pmr171_ft8_mode in RAM over SWD (needs --elf)")
    ap.add_argument("--elf", help="--cat: the running image's ELF, for pmr171_ft8_mode's address")
    ap.add_argument("--listen", action="store_true", help="listen-only: no CONTROL, no tuning, no decoder change")
    ap.add_argument("--logdir", default=os.path.join(os.environ.get("CLAUDE_JOB_DIR", "/tmp"), "tmp", "rxt-logs"))
    return ap


def main(argv=None) -> int:
    av = sys.argv[1:] if argv is None else argv
    if "-h" in av or "--help" in av:
        return trial_main(av)
    try:
        with RL.hold("rx-trial.py " + " ".join(av)):
            return trial_main(av)
    except RL.Busy as e:
        print(f"refused: {e}", flush=True)
        return 2


def trial_main(argv) -> int:
    ap = parser()
    a = ap.parse_args(argv)
    if a.row == "batch":
        os.makedirs(a.logdir, exist_ok=True)
        return batch(a.port, a.logdir, a.rows, a.cat, a.elf)
    if a.secs > 900:
        ap.error("at most 900 s a row")
    os.makedirs(a.logdir, exist_ok=True)
    stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
    if a.cat and a.row != "menu":
        with open(os.path.join(a.logdir, f"{a.row}-{stamp}.jsonl"), "w") as log:
            result, link = cat_row(a.port, a, a.logdir, log)
        report(a.logdir, stamp, a, result, link)
        return 1 if result.startswith("FAILED") else 0
    menu_path = os.path.join(a.logdir, "menu.json")
    with open(os.path.join(a.logdir, f"{a.row}-{stamp}.jsonl"), "w") as log:
        port = Port(a.port)
        link = Link(port, log)
        try:
            if a.row == "menu":
                hello(link, control=False)
                m = read_menu(link, menu_path)
                for item, c in m["choices"].items():
                    v = struct.unpack_from("<i", link.request(T.SET_GET, struct.pack("<H", int(item)), {T.SETTING}), 3)
                    c["value"] = v[0]
                link.send(T.BYE)
                result = f"menu items {len(m['items'])}; choices " + "; ".join(
                    f"{c['label']} = {c['value']} of {c['names']}" for c in m["choices"].values())
            else:
                menu = json.load(open(menu_path)) if os.path.exists(menu_path) else {"choices": {}}
                result = run_row(link, a, menu)
        except (LinkLost, RadioRefused, Refused, OSError) as e:
            result = f"FAILED: {type(e).__name__}: {e}"
            try:
                link.send(T.BYE)                     # a CONTROL left waiting ends with the session
            except (LinkLost, Refused, OSError):
                pass
        finally:
            port.close()
    report(a.logdir, stamp, a, result, link)
    return 1 if result.startswith("FAILED") else 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""usbctl: the runner for docs/test-plan-usb.md, one row a call.

    python3 -I tools/usbctl/usbctl.py ROW --run DIR [--port /dev/ttyACM0] [--elf ELF] [--paths cat,link,rig] [--tx]

Paths: Hamlib (`rigctl -m 40001`), the stock CAT frames (tools/rx-trial.py's frame and CRC), our link protocol
(rx-trial's hello; firmware/oproto/oproto.h), and probe reads (`tools/swd/run.py symbol`). The probe checks, it
never controls. Each row writes DIR/ROW-STAMP.csv (one line per check) and DIR/ROW-STAMP.frames.jsonl (the link's
frames), prints one summary line and appends it to DIR/summary.txt. Exit 0 pass, 1 fail, 2 stopped (see the
loud line), 3 refused before anything was sent, 4 skipped (a gate the firmware doesn't answer: R11).

Every frame and command is checked on the bytes that go out (cat_guard, link_guard, raw_guard, rig_guard):
the plan's never-sent commands (power off, model, region and calibration writes, channel writes and wipes (but R19's, to one channel it read as empty),
keys, firmware update, CW practice 0x34, VOX) are not on any allowlist. Key-up commands pass only with --tx,
and the TX rows (section 4) refuse to start without --tx and --elf. Before each key-up a TX row reads back:
TX off (CAT 0x0B d0 and the probe), the TX timer on (40-60 s by SET_GET), the step it set (link STATE and the
probe), the frequency and mode (CAT 0x0B and link STATE). TX rows run on ham band frequencies only (the plan,
section 4). After the unkey it reads the key-up record (pmr171_txlast) and TX off by the probe; on a failed
unkey it sends the unkey on every path, then stops with a loud line.
"""
from __future__ import annotations

import argparse
import contextlib
import csv
import fcntl
import hashlib
import importlib.util
import json
import math
import os
import pwd
import queue
import re
import shutil
import signal
import statistics
import struct
import termios
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
_spec = importlib.util.spec_from_file_location("usbctl_rx_trial", os.path.join(TOOLS, "rx-trial.py"))
rx = sys.modules.get("usbctl_rx_trial")
if rx is None:
    rx = importlib.util.module_from_spec(_spec)
    sys.modules["usbctl_rx_trial"] = rx
    _spec.loader.exec_module(rx)
T, Stream, frame = rx.T, rx.Stream, rx.frame
LinkLost, RadioRefused = rx.LinkLost, rx.RadioRefused
SWD_RUN = os.path.join(TOOLS, "swd", "run.py")

CAT_SYNC = b"\xA5" * 4
TX_STATE = 0x34                  # OP_TX_STATE: pushed at 5 Hz while keyed to a link that takes METERS
SET_DESC = 0x87
DIAG_GET, PEEK, SCREEN_GET = 0xD0, 0xD3, 0xD5   # firmware/oproto/oproto.h; the last two answer in a development image only
HAM_HZ = rx.HAM_HZ
LINK_TO_CAT = dict(rx.CAT_MODES)                     # link STATE mode -> CAT mode (firmware/cat/cat_proto.h)
CAT_TO_LINK = {c: s for s, c in LINK_TO_CAT.items()}
RIG_MODES = {"USB": 0, "LSB": 1, "CWR": 2, "CW": 3, "AM": 4, "WFM": 5, "FM": 6, "PKTUSB": 7}   # tools/catsim/hamlib.sh
CAT_FM = 6                       # CAT_M_NFM
# What CAT 0x0A reads back as (firmware/cat/cat_dispatch.c:100-112, cat_rsel_to_cat :126-130): CW-L (3) sets CW
# and reads back as CW-R (2), CW having no side (docs/protocol.md:132); WFM (5), PKT (8), DMR (9) and anything
# past it are no radio mode (cat_dispatch.c:110): the mode is left as it was.
CAT_READS = {0: 0, 1: 1, 2: 2, 3: 2, 4: 4, 6: 6, 7: 7}
REGION = 433                     # read only here (SET_GET): never set by this runner
RANGE_REGIONAL = 1               # TXP_RANGE_REGIONAL (firmware/txpolicy/txpolicy.h:74): refused with no region
                                 # (txpolicy.c:27-29), answered ERROR 3 (pmr171_uiapps_glue.c:1117-1126)
ITEM = 0x4000                    # a settings-table row's item id is 0x4000 + its store id (docs/protocol.md)
TX_ITEMS = {"tx_lock": 169, "tx_range": 490, "swr_trip": 426, "watt_prot": 673, "pa_limit": 878,
            "tx_timer": 437, "tune_power": 313, "auto_tune": 567}     # the plan's TX settings; never 433, 671, 876, 506
STEPS = None    # the image's top power step, read from its ELF by steps_top() (25 on master, 30 on sitting-22dec,
                # radio_management.h:124): the step is STEPS - ts.power_level; never assumed (usb-run-3)
STEPS_SYM, STEPS_LEVELS_SYM, STEPS_DESC_BYTES = "pmr171_step_levelsInfo", "pmr171_step_levels", 8

# --- the allowlists, checked on the very bytes sent --------------------------------------------------------
CAT_READ = {0x0B, 0x2D, 0x2E}                  # 0x2E: the parameter sync, 30 bytes (cat_dispatch.c:313-318)
CAT_CHAN_READ = {0x41, 0x44}                   # one channel's record or summary: two data bytes, the number, only
KEY_LIST, LOG_GET, LOG_REC, LOG_END = 0xA0, 0x68, 0x69, 0x6A   # firmware/oproto/oproto.h:47, :57; reads only
RX_ITEMS = {"hp_vol": 488, "agc": 375, "agc_thresh": 376, "nb": 76, "nr": 161, "fm_sql": 304}   # R5 (settings.c)
CTCSS_ROWS = (302, 307)                        # FM TX tone, FM RX tone (settings.c): R6 reads them by SET_GET only
CAT_QUERY_D0 = {0x54} | set(range(0x55, 0x5A)) | set(range(0x60, 0x65))   # with d0 0 only: queries
CAT_SET = ({0x08, 0x09, 0x0A, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x1C, 0x1D, 0x26, 0x28, 0x29, 0x2A, 0x39, 0x42, 0x49, 0x52}
           | set(range(0x13, 0x1B)) | set(range(0x1E, 0x21)) | set(range(0x22, 0x26)) | {0x2F, 0x30, 0x31, 0x32, 0x33}
           | {0x35, 0x36, 0x37})
CAT_TX = {0x00}                  # and 0x07 d0 0, 0x21 d0 2: key-ups, --tx only
CAT_UNKNOWN = 0xF0               # L6's unknown command (above CAT_CMD_MAX: echoed), raw frames only
CAT_IDENTIFY = 0xF0              # the same byte on tuner-bit firmware (#261): "OPMR" + layout version, a read
CAT_QUERY = {0x27, 0x53, 0x66, CAT_IDENTIFY}   # device type, model byte, model and tick, identify: no data
CAT_BFM = {0x02: (0, 1, 2), 0x03: None, 0x04: None, 0x05: (1,)}   # broadcast FM: ours echoes or drops, acts on none
                                               # (cat_dispatch.c remap and handle); None: no data byte


class Refused(Exception):
    """The runner refused before sending (exit 3)."""


class Skipped(Exception):
    """The row did not run: its gate got no answer, nothing it tests was sent (exit 4)."""


class Stop(Exception):
    """Stop the run: unkeyed on every path, loud line (exit 2)."""


PRESS_ROWS = {"R11"}   # rows that press the tuner (`U TUNER`, CAT 0x21 d0 0/1): TX rows until a K2 run on the radio
#                       shows a short press never keys (review-keyed-4 C)


def tx_row(row):
    """A row that keys TX or presses the tuner: --tx, the key lock, the gap, the stop signals and the unkey on every
    exit (main), each key-up or press through x_keyup or k2_press."""
    return row[0] in "TXK" or row in PRESS_ROWS


def cat_crc(b: bytes) -> int:
    return rx.cat_crc(b)


def cat_frame(cmd: int, data: bytes = b"") -> bytes:
    return rx.cat_frame(cmd, data)


def cat_guard(out: bytes, tx: bool, press=None) -> int:
    """The command of a CAT frame the runner may send, or Refused."""
    if len(out) < 7 or out[:4] != CAT_SYNC or out[4] + 5 != len(out) or \
            cat_crc(out[4:-2]) != struct.unpack(">H", out[-2:])[0]:
        raise Refused("CAT frame length or CRC wrong")
    cmd, d = out[5], out[6:-2]
    if cmd in CAT_READ:
        return cmd
    if cmd in CAT_QUERY:
        if not d:
            return cmd
        raise Refused(f"CAT 0x{cmd:02X} only as a query with no data")
    if cmd in CAT_BFM:
        if (not d) if CAT_BFM[cmd] is None else (len(d) == 1 and d[0] in CAT_BFM[cmd]):
            return cmd
        raise Refused(f"CAT 0x{cmd:02X} only as {CAT_BFM[cmd] or 'no data'}")
    if cmd in CAT_CHAN_READ:
        if len(d) == 2:
            return cmd
        raise Refused(f"CAT 0x{cmd:02X} only as a read of one channel (two bytes)")
    if cmd in CAT_QUERY_D0:
        if len(d) >= 1 and d[0] == 0:
            return cmd
        raise Refused(f"CAT 0x{cmd:02X} only as a query (d0 0): a write is never sent")
    if cmd == 0x1B:
        if len(d) >= 1 and d[0] <= 2:
            return cmd
        raise Refused("CAT 0x1B only 0, 1, 2")
    if cmd == 0x21:
        if len(d) >= 1 and d[0] in (0, 1) and (tx if press is None else press):   # a short TUNE press: --tx
            return cmd
        if len(d) >= 1 and d[0] == 2 and tx:             # TUNE, a key-up
            return cmd
        raise Refused("CAT 0x21 presses the tuner (0/1 a short press, 2 TUNE), which can key TX: only with --tx")
    if cmd == 0x07:
        if len(d) >= 1 and d[0] == 1:
            return cmd                       # unkey: always allowed
        if len(d) >= 1 and d[0] == 0 and tx:
            return cmd
        raise Refused("CAT 0x07 d0 0 keys TX: only with --tx")
    if cmd in CAT_TX:
        if tx:
            return cmd
        raise Refused("CAT 0x00 keys TX: only with --tx")
    if cmd in CAT_SET:
        return cmd
    raise Refused(f"CAT 0x{cmd:02X} is never sent by this runner")


def raw_guard(data: bytes) -> None:
    """L6's bad frames: every CAT sync in the bytes must head a status poll or the unknown command 0xF0,
    and no link sync at all, so a frame the radio read wrongly could do nothing but answer."""
    if rx.SYNC in data:
        raise Refused("raw bytes hold a link sync")
    i = data.find(CAT_SYNC)
    while i >= 0:
        j = i + 4
        while j < len(data) and data[j] == 0xA5:
            j += 1                           # a longer run of A5: the radio syncs on the last four
        if j + 1 < len(data) and data[j + 1] not in (0x0B, CAT_UNKNOWN):
            raise Refused(f"raw bytes hold a CAT frame for 0x{data[j + 1]:02X}")
        i = data.find(CAT_SYNC, i + 1)


TEXT_SEND, TEXT_STATE, TEXT_STATE_GET = 0x51, 0x52, 0x53   # docs/protocol.md; firmware/oproto/oproto.h:43
CW_TARGET, TS_NOW, TS_CLEAR = 1, 0x01, 0x02               # TEXT_SEND's target 1 (the CW keyer) and flags
CW_TEXT, CW_TEXT_MAX = frozenset(b"TES "), 40              # K4's text: "TEST " repeated, cut to 3-4 s
LINK_ALWAYS = {T.HELLO, T.BYE, T.PING, T.PONG, T.STATE_GET, T.MENU_READ, SET_DESC, T.SET_GET}


def link_guard(data: bytes, tx: bool, spare=frozenset(), text=b"") -> int:
    """The type of a link frame the runner may send, or Refused."""
    if len(data) < 8 or data[:2] != rx.SYNC:
        raise Refused("not a link frame")
    n = data[2] | data[3] << 8
    if len(data) != n + 8:
        raise Refused("link frame length does not match its header")
    mtype, p = data[4], data[6:6 + n]
    if mtype in LINK_ALWAYS:
        return mtype
    if mtype == KEY_LIST and not p:
        return mtype                         # the ask: a reply never carries a master
    if mtype == LOG_GET and len(p) == 6:
        return mtype
    if mtype == DIAG_GET and len(p) == 2 or mtype == PEEK and p and len(p) % 6 == 0 and len(p) <= 192:
        return mtype                         # reads only: tools/swd/usbpeek.py (run.py --usb)
    if mtype == SCREEN_GET and len(p) == 8:
        return mtype                         # and tools/swd/usbscreen.py
    if mtype == T.CONTROL and len(p) == 1 and p[0] <= 1:
        return mtype
    if mtype == T.SUBSCRIBE and p and p[0] in (Stream.STATE, Stream.METERS, Stream.SPECTRUM):
        return mtype
    if mtype == T.STATE_SET and p and not p[0] & ~0x3F:
        return mtype
    if mtype == T.SET_VALUE and len(p) >= 2 and struct.unpack_from("<H", p)[0] in {ITEM + s for s in (*TX_ITEMS.values(), *RX_ITEMS.values())}:
        return mtype
    if mtype == SET_STEP and len(p) == 3 and struct.unpack_from("<H", p)[0] in {ITEM + s for s in RX_ITEMS.values()} \
            and p[2] in (0x01, 0xFF):
        return mtype                         # R17: one step up or down on a receive row
    if mtype == TIME_SET and len(p) == 10 or mtype == MEM_GET and len(p) == 2 or mtype == CHAN_READ and len(p) == 4 \
            or mtype == CHAN_INFO_GET and not p:
        return mtype                         # R18, R19: TIME_SET and the channel reads
    if mtype in (MEM_SET, CHAN_SET):
        if len(p) >= 2 and struct.unpack_from("<H", p)[0] in spare and (
                mtype == MEM_SET and len(p) >= 15 or mtype == CHAN_SET and chan_set_ok(p)):
            return mtype
        raise Refused("channel writes go only to R19's spare channel, read empty first, with CHAN_TAGS only")
    if mtype == TEXT_SEND and p == bytes([CW_TARGET, TS_CLEAR]):
        return mtype                         # the clear alone, no text: it stops the CW keyer, always allowed
    if mtype == TEXT_STATE_GET and p == bytes([CW_TARGET]):
        return mtype                         # a read of the CW keyer's queue
    if mtype == TEXT_SEND and len(p) > 2 and p[0] == CW_TARGET and p[1] == TS_NOW | TS_CLEAR \
            and len(p) - 2 <= CW_TEXT_MAX and set(p[2:]) <= CW_TEXT:
        if text and p[2:] == text:
            return mtype            # K4 alone, with --tx (Ctx.link), the text it chose for the keyer's speed
        if text:
            raise Refused("TEXT_SEND: not the text K4 chose for the keyer's speed")
        raise Refused("TEXT_SEND keys TX by the CW keyer: only K4, with --tx")
    if mtype == T.PTT and len(p) == 1 and p[0] == 0:
        return mtype                         # PTT off: always allowed
    if mtype == T.PTT and len(p) == 1 and p[0] == 1:
        if tx:
            return mtype
        raise Refused("link PTT on keys TX: only with --tx")
    raise Refused(f"link type 0x{mtype:02X} is never sent by this runner")


RIG_ARGS = {"F": 1, "f": 0, "M": 2, "m": 0, "V": 1, "v": 0, "S": 2, "s": 0, "t": 0, "T": 1, "l": 1, "L": 2, "u": 1,
            "U": 2, "G": 1}
RIG_LEVELS_READ = {"STRENGTH", "RAWSTR", "RFPOWER", "RFPOWER_METER", "SWR"}   # `l`: reads only


def rig_guard(args, tx: bool) -> None:
    i = 0
    while i < len(args):
        c = args[i]
        if c not in RIG_ARGS:
            raise Refused(f"rigctl command {c!r} is never sent by this runner")
        n = RIG_ARGS[c]
        if i + n > len(args) - 1:
            raise Refused(f"rigctl {c} needs {n} argument(s)")
        if c == "l" and args[i + 1] not in RIG_LEVELS_READ:
            raise Refused(f"rigctl l {args[i + 1]} is never sent by this runner")
        if c == "L" and not (args[i + 1] == "RFPOWER" and re.fullmatch(r"(0|1)(\.[0-9]+)?", args[i + 2])
                             and 0 < float(args[i + 2]) <= 1):
            raise Refused("rigctl L: only RFPOWER, above 0 and at most 1")
        if c in "uU" and args[i + 1] != "TUNER" or c == "U" and args[i + 2] not in ("0", "1"):
            raise Refused("rigctl u/U: only TUNER, set 0 or 1 (CAT 0x21 d0 0/1, a short TUNE press)")
        if c == "U" and not tx:
            raise Refused("rigctl U TUNER presses the tuner, which can key TX: only with --tx")
        if c == "G" and args[i + 1] != "TOGGLE":
            raise Refused("rigctl G: only TOGGLE (R15: the driver has no vfo_op)")
        if c == "T" and args[i + 1] != "0" and not (tx and args[i + 1] == "1"):
            raise Refused("rigctl T 1 keys TX: only with --tx")
        i += 1 + n


# --- the paths ---------------------------------------------------------------------------------------------
class Cat:
    """Stock CAT frames on a port session of its own (a HELLO would claim the port for the link)."""

    def __init__(self, port, tx=False, clock=time.monotonic, only=None, log=None, t0=0.0, on_miss=None):
        self.port, self.tx, self.clock, self.buf, self.bad, self.only = port, tx, clock, b"", 0, only
        self.log, self.t0, self.on_miss = log, t0, on_miss
        self.press = tx                  # a short TUNE press (0x21 d0 0/1): --tx, apart from the key-ups (ctx.cat)

    def _note(self, way, cmd, d):
        """usb-run-3: CAT frames go in the frames log beside the link's, so a lost reply shows which side lost it."""
        if self.log is not None:
            self.log.write(json.dumps({"run_t": round(self.clock() - self.t0, 3), "path": "cat", "dir": way,
                                       "cmd": cmd, "hex": bytes(d).hex()}) + "\n")

    def _frames(self):
        out = []
        while True:
            i = self.buf.find(CAT_SYNC)
            if i < 0:
                self.buf = self.buf[-3:]
                return out
            while self.buf[i + 4:i + 5] == b"\xA5":
                i += 1
            if len(self.buf) < i + 6:
                self.buf = self.buf[i:]
                return out
            n = self.buf[i + 4] + 5
            if n < 7 or len(self.buf) < i + n:
                if n < 7:
                    self.bad, self.buf = self.bad + 1, self.buf[i + 4:]
                    continue
                self.buf = self.buf[i:]
                return out
            f, self.buf = self.buf[i:i + n], self.buf[i + n:]
            if cat_crc(f[4:-2]) != struct.unpack(">H", f[-2:])[0]:
                self.bad += 1
                continue
            out.append((f[5], f[6:-2]))
            self._note("in", f[5], f[6:-2])

    def read(self, timeout):
        """Every whole frame read within timeout (returns early once one came)."""
        end, got = self.clock() + timeout, []
        while not got and self.clock() < end:
            self.buf += self.port.read(min(0.05, max(0.0, end - self.clock())))
            got = self._frames()
        return got

    def send(self, cmd, data=b"", expect=None, timeout=1.0):
        """Send a frame; the reply's data (the first frame of `expect`, default the same command), or None."""
        out = cat_frame(cmd, data)
        cat_guard(out, self.tx, self.press)
        if self.only is not None and cmd not in self.only and not (cmd == 0x07 and data[:1] == b"\x01"):
            raise Refused(f"CAT 0x{cmd:02X} is not on this row's list")
        self.port.write(out)
        self._note("out", cmd, data)
        want, end = cmd if expect is None else expect, self.clock() + timeout
        while self.clock() < end:
            for c, d in self.read(end - self.clock()):
                if c == want:
                    return d
        return None

    def unkey(self, n=1, timeout=0.5):
        """The unkey, 0x07 d0 1, n times back to back and only the last reply waited on: after a link session the
        radio may drop the first frames (rx-diag finding 3), and an unkey never waits on cat_settle (review-keyed-4
        D). The reply's data, or None."""
        out = cat_frame(0x07, b"\x01")
        cat_guard(out, False)
        for _ in range(n - 1):
            self.port.write(out)
            self._note("out", 0x07, b"\x01")
        return self.send(0x07, b"\x01", timeout=timeout)

    def spectrum(self, timeout=1.0):
        """CAT 0x39: (the 512 points, CRC good) of its reply, or (None, False). The reply's LEN is 0, so _frames
        can't read it (cat_proto.h:28-33); a second one left in the buffer counts as a bad frame there."""
        out = cat_frame(0x39)
        cat_guard(out, self.tx, self.press)
        if self.only is not None and 0x39 not in self.only:
            raise Refused("CAT 0x39 is not on this row's list")
        self.port.write(out)
        self._note("out", 0x39, b"")
        head, end = CAT_SYNC + b"\x00\x39", self.clock() + timeout
        while True:
            i = self.buf.find(head)
            if i >= 0 and len(self.buf) >= i + SPEC_FRAME:
                f, self.buf = self.buf[i:i + SPEC_FRAME], self.buf[i + SPEC_FRAME:]
                self._note("in", 0x39, f[4:])
                return f[6:6 + SPEC_POINTS], cat_crc(f[4:-2]) == struct.unpack(">H", f[-2:])[0]
            if self.clock() >= end:
                return None, False
            self.buf += self.port.read(min(0.05, max(0.0, end - self.clock())))

    def send_raw(self, data):
        raw_guard(data)
        self.port.write(data)

    def status(self):
        d = self.send(0x0B)
        if (d is None or len(d) < 12) and self.on_miss is not None:
            # usb-run-3: R1 and R2 on radio-rx-2 each ended on one 0x0B unanswered in 1 s, the frames around it
            # answered; asked once more and recorded as a failed check, so the row goes on and the frames log shows
            # whether the reply came late (two replies) or never (one)
            t = self.clock()
            d = self.send(0x0B, timeout=2.0)
            got = d is not None and len(d) >= 12
            self.on_miss(f"answered on a second 0x0B after {self.clock() - t:.2f} s" if got
                         else "none to a second 0x0B in 2 s")
        if d is None or len(d) < 12:
            raise LinkLost("no 0x0B reply")
        fa, fb = struct.unpack(">II", d[3:11])
        return {"tx": d[0], "mode_a": d[1], "mode_b": d[2], "fa": fa, "fb": fb, "vfo_b": d[11], "raw": d}


class Link(rx.Link):
    """rx-trial's link, with this runner's allowlist in place of rx-trial's."""

    def __init__(self, port, log, tx=False, clock=time.monotonic, run_t0=None):
        super().__init__(port, log, clock)
        self.tx, self.run_t0 = tx, self.t0 if run_t0 is None else run_t0
        self.spare = frozenset()         # R19: the one channel index a write may go to
        self.text_ok = b""               # K4: TEXT_SEND of this text alone to the CW keyer

    def _note(self, way, mtype, seq, p):
        self.log.write(json.dumps({"t": round(self.clock() - self.t0, 3), "run_t": round(self.clock() - self.run_t0, 3),
                                   "dir": way, "type": mtype, "seq": seq, "hex": p.hex()}) + "\n")

    def send(self, mtype, payload=b""):
        self.seq = (self.seq + 1) & 0xFF
        data = frame(mtype, self.seq, payload)
        link_guard(data, self.tx, self.spare, self.text_ok)
        self._note("out", mtype, self.seq, payload)
        self.port.write(data)
        return self.seq

    def state(self):
        p = self.request(T.STATE_GET, b"", {T.STATE})
        return parse_state(p)

    def state_set(self, hz=None, mode=None, step=None):
        mask, body = 0, b""
        for bit, v, fmt in ((0x01, hz, "<I"), (0x04, mode, "<B"), (0x20, step, "<B")):
            if v is not None:
                mask, body = mask | bit, body + struct.pack(fmt, v)
        return parse_state(self.request(T.STATE_SET, bytes([mask]) + body, {T.STATE}))

    def setting(self, store, value=None):
        """SET_GET (value None) or SET_VALUE on a settings-table row: (value, min, max, flags)."""
        if value is None:
            p = self.request(T.SET_GET, struct.pack("<H", ITEM + store), {T.SETTING})
        else:
            p = self.request(T.SET_VALUE, struct.pack("<Hi", ITEM + store, value), {T.SETTING})
        item, flags, v, lo, hi = struct.unpack_from("<HBiii", p)
        return v, lo, hi, flags


def parse_state(p):
    rx_hz, tx_hz, mode, flags, filt, pdw = struct.unpack_from("<IIBBHH", p)
    return {"rx_hz": rx_hz, "tx_hz": tx_hz, "mode": mode, "flags": flags,
            "power_step": p[14] if len(p) > 14 else None,      # rit_hz, xit_hz: sent when either is not 0
            "rit_hz": struct.unpack_from("<h", p, 15)[0] if len(p) >= 19 else 0,
            "xit_hz": struct.unpack_from("<h", p, 17)[0] if len(p) >= 19 else 0}


class Rig:
    def __init__(self, path, tx=False, run=subprocess.run, model=40001):
        self.path, self.tx, self.run, self.model = path, tx, run, model

    def __call__(self, *args, timeout=30.0):
        args = [str(a) for a in args]
        rig_guard(args, self.tx)
        argv = ["rigctl", "-m", str(self.model), "-r", self.path, "-s", "115200"] + args
        try:
            p = self.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         text=True, timeout=timeout)
        except subprocess.TimeoutExpired:
            raise LinkLost(f"rigctl took over {timeout:.2f} s")
        if p.returncode != 0:
            raise LinkLost(f"rigctl exit {p.returncode}: {(p.stderr or '').strip()[-120:]}")
        return p.stdout.split()

    def answer(self, *args):
        """rigctl's exit, stdout and stderr, for a command whose error is the answer (R15)."""
        args = [str(a) for a in args]
        rig_guard(args, self.tx)
        argv = ["rigctl", "-m", str(self.model), "-r", self.path, "-s", "115200"] + args
        try:
            p = self.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         text=True, timeout=30)
        except subprocess.TimeoutExpired:
            raise LinkLost("rigctl took over 30 s")
        return p.returncode, p.stdout or "", p.stderr or ""


def nm_sized(elf):
    """{name: [(address, size)]} from the symbol table, or {} with no nm on PATH (as runner-22dec's txrows.py)."""
    nm = shutil.which("arm-none-eabi-nm")
    if not nm:
        return {}
    p = subprocess.run([nm, "-S", elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, text=True, timeout=120)
    out = {}
    for ln in p.stdout.splitlines():
        w = ln.split()
        if len(w) == 4 and re.fullmatch(r"[0-9a-fA-F]+", w[0] + w[1]):
            out.setdefault(w[3], []).append((int(w[0], 16), int(w[1], 16)))
    return out


def elf_bytes_at(elf, addr, n):
    """The n bytes an ELF32 (little-endian) loads at addr, from a PT_LOAD's file bytes; None when none holds them."""
    with open(elf, "rb") as fh:
        d = fh.read()
    if len(d) < 52 or d[:4] != b"\x7fELF" or d[4] != 1 or d[5] != 1:
        return None
    phoff, = struct.unpack_from("<I", d, 28)
    phentsize, phnum = struct.unpack_from("<HH", d, 42)
    for i in range(phnum):
        if phoff + (i + 1) * phentsize > len(d):
            return None
        t, off, va, _, fsz = struct.unpack_from("<5I", d, phoff + i * phentsize)
        if t == 1 and va <= addr and addr + n <= va + fsz and off + fsz <= len(d):
            return d[off + addr - va:off + addr - va + n]
    return None


def one_sym(syms, base):
    """(address, size) of base, or of its one LTO copy base.lto_priv.N; None when there is none or more than one."""
    hits = [v for k, vs in syms.items() if k == base or re.fullmatch(re.escape(base) + r"\.lto_priv\.\d+", k)
            for v in vs]
    return hits[0] if len(hits) == 1 else None


def read_steps_top(elf):
    """(top, how): pmr171_step_levelsInfo's count (radio_management.c: .count = PMR171_POWER_STEPS), checked
    against pmr171_step_levels' address and size; (None, why) when it can't be read."""
    syms = nm_sized(elf)
    if not syms:
        return None, "no symbol table read from it (arm-none-eabi-nm)"
    info, lev = one_sym(syms, STEPS_SYM), one_sym(syms, STEPS_LEVELS_SYM)
    if info is None or lev is None:
        return None, f"no single {STEPS_SYM} and {STEPS_LEVELS_SYM} in its symbol table"
    b = elf_bytes_at(elf, info[0], 8) if info[1] == 8 else None
    if b is None:
        return None, f"{STEPS_SYM} at 0x{info[0]:08x}, {info[1]} bytes: not 8 bytes the image loads"
    ptr, n = struct.unpack("<II", b)
    if ptr != lev[0] or lev[1] != n * STEPS_DESC_BYTES or not 2 <= n <= 255:
        return None, (f"{STEPS_SYM} gives {n} steps at 0x{ptr:08x}, but {STEPS_LEVELS_SYM} is {lev[1]} bytes "
                      f"at 0x{lev[0]:08x}")
    return n, f"{STEPS_SYM}.count in the ELF, {STEPS_LEVELS_SYM} {lev[1]} bytes"


def steps_top(elf):
    """(top, how), or refused: the step a probe read means is never assumed."""
    n, how = read_steps_top(elf)
    if n is None:
        raise Refused(f"the image's top power step could not be read ({how}): it is never assumed")
    return n, how


class Probe:
    """Reads by `tools/swd/run.py symbol` (openocd): fields of ts and df by their gdb-found address, and
    pmr171_txlast's words. The data cache is on, so a read can lag: it checks, never controls."""
    FIELDS = {"step": "ts.power_level", "dial": "df.tune_new", "mode": "ts.dmod_mode", "txrx": "ts.txrx_mode",
              "split": "ts.vfo_mem_mode",
              "tune": "ts.tune_power_level"}

    def __init__(self, elf, run_dir, run=subprocess.run):
        self.steps, self.steps_how = steps_top(elf)      # before anything else: refused without it
        sys.path.insert(0, os.path.join(TOOLS, "swd"))
        import txrows                                    # noqa: E402  (loads run.py)
        self.elf, self.run, self.swd, self.run_dir, self._x = elf, run, txrows.run, run_dir, None
        self.addr = txrows.resolve(elf, run_dir)
        self.base = {}

    def _words(self, sym, off, n, timeout=120):
        argv = [sys.executable, "-I", SWD_RUN, "symbol", self.elf, "--sym", sym, "--offset", hex(off),
                "--words", str(n)]
        p = self.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                     timeout=timeout)
        lines = re.findall(r"\+([0-9a-f]{3,}): ((?:[0-9a-f]{8} ?)+)", p.stdout)
        if p.returncode != 0 or not lines:
            raise Stop(f"probe read of {sym} failed (exit {p.returncode})")
        w = []
        for _, hx in lines:
            w += [int(x, 16) for x in hx.split()]
        return w[:n]

    def read(self, name, timeout=120):
        a = self.addr.get(name)
        if not a:
            raise Stop(f"probe: no address for {self.FIELDS[name]}")
        sym = self.FIELDS[name].split(".")[0]
        if sym not in self.base:
            self.base[sym] = self.swd.nm_symbol(self.elf, sym)[0]
        rel = a[0] - self.base[sym]
        off, byte = rel & ~3, rel & 3
        w = self._words(sym, off, (byte + a[1] + 3) // 4, timeout)
        raw = b"".join(struct.pack("<I", x) for x in w)
        return int.from_bytes(raw[byte:byte + a[1]], "little")

    def txlast(self):
        return self._words("pmr171_txlast", 0, 15)

    def band_memory(self, band):
        """vfo[VFO_A].band[band].dial_value: VFO A's stored frequency for UHSDR band index `band`."""
        return self._words("vfo", band * VFO_REG_BYTES, 1)[0]

    def x(self):
        if self._x is None:
            self._x = x_resolve(self.elf, self.run_dir)
        return self._x

    def plans(self):
        return self.x()[1]

    def watch(self, cap_s, clock=time.monotonic):
        """Row X's reads in one openocd session (Watch), pmr171_txlast's 15 words with them."""
        f = dict(self.x()[0])
        missing = [str(X_FIELDS[k]) for k, v in f.items() if not v and k not in X_OPTIONAL]
        f = {k: v for k, v in f.items() if v}
        if missing:
            raise Stop("probe: no address for " + ", ".join(missing))
        f["txl"] = (self.swd.nm_symbol(self.elf, "pmr171_txlast")[0], 60)
        return Watch(f, cap_s, self.swd.OPENOCD_CFG, clock=clock)

    def reset(self):
        """`reset run` by tools/swd/run.py's reset-run row (its guards); never a routine step of a TX row."""
        argv = [sys.executable, "-I", SWD_RUN, "reset-run", "--reset"]
        p = self.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                     timeout=120)
        if p.returncode != 0:
            raise Stop(f"probe reset failed (exit {p.returncode})")


# --- a row's context -----------------------------------------------------------------------------------------
class Ctx:
    def __init__(self, a, opener=None, rig_run=subprocess.run, probe=None, clock=time.monotonic, sleep=time.sleep,
                 out=sys.stdout, wall=time.time, boot=None):
        self.a, self.clock, self.sleep, self.out, self.wall = a, clock, sleep, out, wall
        self.boot = boot or (lambda: time.clock_gettime(time.CLOCK_BOOTTIME))   # the gap's second clock
        self.opener = opener or rx.Port
        self.paths = [p for p in a.paths.split(",") if p]
        os.makedirs(a.run, exist_ok=True)
        stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
        self.base = os.path.join(a.run, f"{a.row}-{stamp}")
        n = 1
        while os.path.exists(self.base + ".csv"):
            n, self.base = n + 1, os.path.join(a.run, f"{a.row}-{stamp}-{n}")
        self._csv_f = open(self.base + ".csv", "w", newline="")
        self.csv = csv.writer(self._csv_f)
        self.csv.writerow(["t_s", "path", "what", "set", "read", "ok", "note"])
        self.log = open(self.base + ".frames.jsonl", "w")
        self.t0 = clock()
        self.rig = Rig(a.port, a.tx, rig_run)
        self.probe = probe
        self.fails = 0
        self.cat_only, self.link_tx = None, None   # row X: CAT X_CAT only, no link PTT on
        self.cat_keys, self.link_text = False, b""      # K3: 0x21 d0 2 inside cat_only; K4: TEXT_SEND (CW)
        self.caps, self.after_link = None, False    # the last HELLO_ACK's capability bits; a link session just closed
        self.tx_timer = None                        # the TX timer pre_key read: an "on" mark waits it or --tot

    def rec(self, path, what, setv, readv, ok, note=""):
        self.csv.writerow([f"{self.clock() - self.t0:.3f}", path, what, setv, readv,
                           "" if ok is None else int(bool(ok)), note])
        if ok is False:
            self.fails += 1
        return ok

    @contextlib.contextmanager
    def cat(self, settle=True):
        port = self.opener(self.a.port)
        try:
            miss = None if tx_row(self.a.row) else (   # a TX row's unkey never waits on a second ask
                lambda how: self.rec("cat", "0x0B reply", "", how, False, "none in 1 s; CAT frames in the frames log"))
            c = self.new_cat(port, miss)
            if settle and self.after_link and (self.cat_only is None or 0x2E in self.cat_only):
                self.after_link = False
                cat_settle(self, c)
            yield c
        finally:
            port.close()

    @contextlib.contextmanager
    def link(self, control=True, ptt_off=False):
        port = self.opener(self.a.port)
        link = self.new_link(port)
        try:
            self.caps = rx.hello(link, control=control).get("caps", self.caps)
            yield link
        finally:
            with contextlib.suppress(Exception):
                if ptt_off:
                    link.send(T.PTT, b"\x00")
                link.send(T.BYE, b"")
            port.close()
            self.after_link = True

    def new_cat(self, port, miss=None):
        """A Cat on an open port with this run's narrowing: cat()'s, and T3's held session (Aram's low 3)."""
        c = Cat(port, self.a.tx and (self.cat_only is None or self.cat_keys), self.clock, self.cat_only, self.log, self.t0, miss)
        c.press = bool(self.a.tx)          # a tuner press needs --tx (K2, R11), never cat_keys
        return c

    def new_link(self, port):
        """A Link on an open port with this run's narrowing: link()'s, and T3's held session."""
        link = Link(port, self.log, self.a.tx if self.link_tx is None else self.link_tx, self.clock, self.t0)
        link.text_ok = self.link_text if self.a.tx else b""   # K4: its own text only
        return link

    def close(self):
        self._csv_f.close()
        self.log.close()

    def summary(self, line):
        with open(os.path.join(self.a.run, "summary.txt"), "a") as f:
            f.write(line + "\n")
        print(line, file=self.out)

    # reads on every path
    def cat_status(self):
        with self.cat() as c:
            return c.status()

    def link_state(self):
        with self.link(control=False) as k:
            return k.state()

    def rig_state(self):
        o = self.rig("f", "m")
        return {"hz": int(o[0]), "mode": RIG_MODES.get(o[1])}

    def probe_read(self, name):
        return None if self.probe is None else self.probe.read(name)

    def probe_band_memory(self, band):
        return None if self.probe is None else self.probe.band_memory(band)


CAT_SETTLE_TRIES = 5   # 0x2E reads at most, each waiting 1 s, before a CAT session after a link session gives up


def cat_settle(ctx, c, tries=CAT_SETTLE_TRIES):
    """rx-fixes: on the radio the first CAT frame after a link session went unanswered (RIT, XIT d0 0; rx-diag
    finding 3). Read 0x2E until it answers, at most `tries` times. A retry is recorded, so the next run shows
    whether that was the cause; no answer at all is a fail."""
    for i in range(1, tries + 1):
        if c.send(0x2E) is not None:
            if i > 1:
                ctx.rec("cat", "0x2E after a link session", "", f"answered on try {i}", None, "retry needed")
            return True
    ctx.rec("cat", "0x2E after a link session", "", f"no answer in {tries} tries", False,
            "gave up: the CAT session gets no answers")
    return False


# --- receive rows (plan sections 2 and 3) -------------------------------------------------------------------
def band_points():
    pts = []
    for lo, hi in HAM_HZ:
        pts += [lo, (lo + hi) // 2 // 1000 * 1000, hi]
    return pts


def set_freq(ctx, path, hz, fb):
    if path == "cat":
        with ctx.cat() as c:
            return c.send(0x09, struct.pack(">II", hz, fb)) is not None
    if path == "link":
        with ctx.link() as k:
            return k.state_set(hz=hz)["rx_hz"] == hz
    ctx.rig("F", hz)
    return True


def read_all(ctx):
    """{path: (hz, cat mode)} from every path in --paths (CAT always), and the probe's dial."""
    got = {}
    s = ctx.cat_status()
    got["cat"] = (s["fa"], s["mode_a"])
    if "link" in ctx.paths:
        s = ctx.link_state()
        got["link"] = (s["rx_hz"], LINK_TO_CAT.get(s["mode"]))
    if "rig" in ctx.paths:
        s = ctx.rig_state()
        got["rig"] = (s["hz"], s["mode"])
    if ctx.probe is not None:
        got["probe"] = (ctx.probe.read("dial"), None)
    return got


def row_R1(ctx):
    s0 = ctx.cat_status()
    pts = band_points()[:ctx.a.points] if ctx.a.points else band_points()
    ok = n = 0
    try:
        for path in ctx.paths:
            for hz in pts:
                good = set_freq(ctx, path, hz, s0["fb"])
                for where, (rhz, _) in read_all(ctx).items():
                    good &= bool(ctx.rec(path, f"freq read by {where}", hz, rhz, rhz == hz))
                ok, n = ok + good, n + 1
    finally:
        restore(ctx, s0)
    return ok == n, f"{ok}/{n} set-and-read ({len(pts)} points x {len(ctx.paths)} paths)"


def restore(ctx, s0):
    with ctx.cat() as c:
        c.send(0x0A, bytes([s0["mode_a"], s0["mode_b"]]))
        c.send(0x09, struct.pack(">II", s0["fa"], s0["fb"]))


def row_R2(ctx):
    s0 = ctx.cat_status()
    ok = n = 0
    try:
        for path in ctx.paths:
            if path == "cat":
                vals = list(range(12))
            elif path == "link":
                vals = sorted(LINK_TO_CAT)
            else:
                vals = list(RIG_MODES)
            for v in vals:
                before = ctx.cat_status()["mode_a"]
                if path == "cat":
                    with ctx.cat() as c:
                        c.send(0x0A, bytes([v, 0xFF]))
                    want = CAT_READS.get(v, before)
                elif path == "link":
                    with ctx.link() as k:
                        k.state_set(mode=v)
                    want = CAT_READS[LINK_TO_CAT[v]]
                else:
                    ctx.rig("M", v, 0)
                    want = CAT_READS.get(RIG_MODES[v], before)
                good = True
                for where, (_, m) in read_all(ctx).items():
                    if where == "probe" or (where == "link" and want not in CAT_TO_LINK):
                        continue
                    good &= bool(ctx.rec(path, f"mode read by {where}", v, m, m == want))
                ok, n = ok + good, n + 1
    finally:
        restore(ctx, s0)
    return ok == n, f"{ok}/{n} modes read back (CW-L reads CW; WFM, PKT, DMR and CAT values above 9 leave the mode)"


def row_R3(ctx):
    s0 = ctx.cat_status()
    ok = n = 0
    try:
        with ctx.cat() as c:
            for i in range(ctx.a.count or 10):
                for v in (1, 0):
                    c.send(0x1B, bytes([v]))
                    d11 = c.status()["vfo_b"]
                    good = ctx.rec("cat", "VFO by 0x1B, 0x0B d11", v, d11, d11 == v)
                    ok, n = ok + bool(good), n + 1
                c.send(0x1B, b"\x02")
                s = c.status()
                good = ctx.rec("cat", "A=B by 0x1B 2, B equals A", s["fa"], s["fb"], s["fb"] == s["fa"])
                ok, n = ok + bool(good), n + 1
                if ctx.probe is not None:
                    for v in (1, 0):
                        c.send(0x1C, bytes([v]))
                        sp = ctx.probe.read("split") & 0x80
                        good = ctx.rec("cat", "split by 0x1C, probe vfo_mem_mode 0x80", v, sp, bool(sp) == bool(v))
                        ok, n = ok + bool(good), n + 1
        if "rig" in ctx.paths:
            for v in ("VFOB", "VFOA"):
                ctx.rig("V", v)
                d11 = ctx.cat_status()["vfo_b"]
                known = v == "VFOA" and d11 == 1
                ctx.rec("rig", "V, 0x0B d11", v, d11, None if known else d11 == (v == "VFOB"),
                        "known gap: V VFOA skipped after V VFOB (d11)" if known else "")
            ctx.rec("rig", "S", "1 VFOB", "", None, "known gap: Hamlib sends 0x07 with 0x1C; not sent")
    finally:
        with ctx.cat() as c:
            c.send(0x1B, b"\x00")
            if ctx.probe is not None:
                c.send(0x1C, b"\x00")
        restore(ctx, s0)
    return ok == n, f"{ok}/{n} VFO and split reads" + ("" if ctx.probe else "; split not read (no --elf)")


def row_R4(ctx):
    if STEPS is None:
        raise Refused("R4 needs --elf: the image's top power step is read from it, never assumed")
    with ctx.link() as k:
        st0 = k.state()["power_step"]
    ok = n = 0
    try:
        for step in range(1, STEPS + 1):
            with ctx.link() as k:
                got = k.state_set(step=step)["power_step"]
            good = ctx.rec("link", "step by STATE_SET, STATE", step, got, got == step)
            if ctx.probe is not None:
                lvl = ctx.probe.read("step")
                good &= bool(ctx.rec("link", f"step, probe {STEPS} - power_level", step, STEPS - lvl, STEPS - lvl == step))
            ok, n = ok + bool(good), n + 1
        if "cat" in ctx.paths:
            for d0 in range(0, 101, 4):
                with ctx.cat() as c:
                    c.send(0x28, bytes([d0]))
                with ctx.link(control=False) as k:
                    got = k.state()["power_step"]
                lvl = ctx.probe.read("step") if ctx.probe is not None else None
                agree = lvl is None or STEPS - lvl == got
                ctx.rec("cat", "0x28 d0, STATE step and probe agree", d0, f"{got}/{'' if lvl is None else STEPS - lvl}",
                        agree)
                ok, n = ok + agree, n + 1
    finally:
        if st0:
            with ctx.link() as k:
                k.state_set(step=st0)
    return ok == n, f"{ok}/{n} steps read back" + ("" if ctx.probe else " (no probe: STATE only)")


def r7_record():
    """R7's record (KEY_DIR/R7_RECORD): {item: {"v": its value before R7 changed it, "restored": read back}}; {}
    when there is none or it can't be read."""
    try:
        with open(os.path.join(KEY_DIR, R7_RECORD)) as f:
            rec = json.load(f)
        return rec if isinstance(rec, dict) else {}
    except (OSError, ValueError):
        return {}


def r7_write(rec):
    os.makedirs(KEY_DIR, exist_ok=True)
    f = os.path.join(KEY_DIR, R7_RECORD)
    tmp = f"{f}.{os.getpid()}.tmp"
    with open(tmp, "w") as o:
        json.dump(rec, o)
    os.replace(tmp, f)


def prot_want():
    """Each protection as the key-up needs it (review-keyed-5, Aram's 2): its value before R7 changed it (R7's
    record), else the firmware's default; never only "in range and above 0"."""
    rec, out = r7_record(), {}
    for n in PROTECTIONS:
        r = rec.get(n)
        d = prot_defaults()[n]
        out[n] = r["v"] if isinstance(r, dict) and isinstance(r.get("v"), int) else (
            d if d is not None else "the default not known from the source: R7's record needed")
    return out


def prot_on(n, v, lo, hi, flags):
    """A protection on and in its range (review-keyed-4 A), kept beside "as R7 found it, or the default" (Aram's
    re-review at f5b4fe27): a key-up needs both, so a record of a protection found off or out never passes. The
    reply must carry a value (flags bit 0, OPROTO_SF_NUMBER; review-keyed-6 low 1): the firmware's look_row sends
    0, 0, 0 for a row it can't read as a number, and the TX range's 0 would otherwise pass."""
    return bool(flags & 1) and isinstance(v, int) and lo <= v <= hi and (v > 0 or n == "tx_range")


def prot_seen(n, reply):
    """A protection's SET_GET reply (value, min, max, flags) as the "on" check records it: the value when on and in
    range, else the value with why it fails."""
    v, lo, hi, flags = reply
    if not flags & 1:
        return f"{v} (no value: the reply's value flag is clear)"
    return v if prot_on(n, v, lo, hi, flags) else f"{v} (off or out)"


def valued(reply):
    """A SET_GET or SET_VALUE reply's value, or text saying it carries none (flags bit 0 clear), so a TX lock or
    TX timer with no value never reads as 0, off (usbctl-lows round 2)."""
    v, _, _, flags = reply
    return v if flags & 1 else f"{v} (no value: the reply's value flag is clear)"


def c_value(tok):
    """A config row's default as a number: a literal, or a #define or enum member found in the firmware's headers;
    None when it isn't found."""
    m = re.fullmatch(r"(\d+)[uU]?", tok)
    if m:
        return int(m.group(1))
    pat = re.compile(r"^[ \t]*#define[ \t]+%s[ \t]+\(?(\d+)[uU]?\)?[ \t]*(?:(?://|/\*).*)?$|\b%s\s*=\s*(\d+)[uU]?\s*[,}]"
                     % (tok, tok), re.M)         # Aram's low 4: "2 * 10" is not 2; two values are not known
    vals = set()
    for top in ("firmware", "uhsdr/mchf-eclipse"):
        for d, dirs, files in os.walk(os.path.join(FW_ROOT, top)):
            dirs[:] = [x for x in dirs if x not in ("build", "test", ".git")]
            for f in files:
                if f.endswith(".h"):
                    with contextlib.suppress(OSError), open(os.path.join(d, f), errors="replace") as h:
                        vals |= {int(m.group(1) or m.group(2)) for m in pat.finditer(h.read())}
    return vals.pop() if len(vals) == 1 else None


def prot_defaults():
    """Each protection's firmware default, for a radio with no R7 record (usbctl-keyed-10): its store id's row in
    ui_configuration.c (the PMR171_BOARD branch of an #ifdef), the default resolved in the headers, so a changed
    default (#236's 20 W) follows the source. One the source doesn't give is None: its key-up is refused."""
    global _prot_defaults
    if _prot_defaults is not None:
        return _prot_defaults
    out = dict.fromkeys(PROTECTIONS)
    try:
        h, c = ((lambda p: open(p).read())(os.path.join(FW_ROOT, f)) for f in PROT_DEFAULT_SRC)
    except OSError:
        _prot_defaults = out
        return out
    keep, stack = [], []                 # a row inside #ifdef PMR171_BOARD's #else is not this board's
    for ln in c.splitlines():
        s = ln.strip()
        if s.startswith("#if"):
            stack.append(True if s.split()[:2] == ["#ifdef", "PMR171_BOARD"] else None)
        elif s.startswith("#else") and stack:
            stack[-1] = False if stack[-1] else stack[-1]
        elif s.startswith("#endif") and stack:
            stack.pop()
        elif False not in stack:
            keep.append(ln)
    ids = {int(n): name for name, n in re.findall(r"#define\s+(EEPROM_\w+)\s+(\d+)\b", h)}
    rows = {}
    for name, tok in re.findall(r"\{\s*ConfigEntry_\w+(?:\s*\|\s*\w+)*\s*,\s*(EEPROM_\w+)\s*,\s*&[^,]+,\s*(\w+)\s*,",
                                "\n".join(keep)):
        rows.setdefault(name, set()).add(tok)
    for n in PROTECTIONS:
        toks = rows.get(ids.get(TX_ITEMS[n]), set())
        vals = {c_value(t) for t in toks}
        out[n] = vals.pop() if len(vals) == 1 else None   # two rows that differ: not known
    _prot_defaults = out
    return out


def r7_restore(ctx, k, store, v0):
    """One item's restore: the value read back, or the failure as text (recorded by R7, never raised, so the next
    item goes on and is restored in turn). No second session: the port is R7's while its session is open."""
    try:
        return k.setting(store, v0)[0]
    except Exception as e:
        return f"failed: {type(e).__name__}: {e}"


def row_R7(ctx):
    ok = n = 0
    with ctx.link() as k:
        region = k.setting(REGION)[0]
        for name, store in TX_ITEMS.items():
            v0, lo, hi, flags = k.setting(store)
            if not flags & 1:
                ctx.rec("link", f"{name} {store} SET_GET", "", v0, False, "no value, min and max")
                ok, n = ok, n + 1
                continue
            vals = sorted({lo, hi} | {lo + (hi - lo) * i // 4 for i in (1, 2, 3)})
            rec, old = r7_record(), r7_record().get(name)
            cut = isinstance(old, dict) and old.get("restored") is False and isinstance(old.get("v"), int)
            if cut and name in PROTECTIONS and not prot_on(name, old["v"], lo, hi, flags):   # review-keyed-6 low 2
                if not ctx.a.r7_redo or not prot_on(name, v0, lo, hi, flags):
                    ctx.rec("link", f"{name} {store} R7's record on and in range", f"on, in {lo}-{hi}", old["v"],
                            False, f"{R7_RECORD} in {KEY_DIR} holds {old['v']}, off or out of range, from a run cut "
                            "short before its restore read back: key-ups stay refused and setting the radio alone "
                            "doesn't clear it; set it on and in range on the radio, then run R7 --r7-redo, which "
                            "records the radio's value in its place" + (
                                f" (the radio reads {v0}, off or out of range: not recorded, not changed)"
                                if ctx.a.r7_redo else ""))
                    n += 1
                    continue
                cut = False                  # --r7-redo: the radio's value, on and in range, replaces the record
            v0 = old["v"] if cut else v0     # a run cut short before its restore read back: restore what it found
            if name in PROTECTIONS and not prot_on(name, v0, lo, hi, flags):    # Aram's re-review: no record
                ctx.rec("link", f"{name} {store} on and in range before R7", f"on, in {lo}-{hi}", v0, False,
                        "off or out of range: not recorded and not changed; set it on and in range, then run R7")
                n += 1
                continue
            if not cut:
                rec[name] = {"v": v0, "restored": False}
                r7_write(rec)                # before the first change (review-keyed-5, Aram's 2)
            try:
                for v in vals:
                    no_region = store == TX_ITEMS["tx_range"] and v == RANGE_REGIONAL and region == 0
                    try:
                        got, note = k.setting(store, v)[0], "set although no region is set" if no_region else ""
                        good = got == v and not no_region
                    except RadioRefused as e:    # recorded, and the row goes on to the next value
                        got, note = str(e), "refused: no region set" if no_region else "refused"
                        good = no_region and "code 3 " in str(e)
                    good = ctx.rec("link", f"{name} {store}", v, got, good, note)
                    ok, n = ok + bool(good), n + 1
                for v, edge in ((lo - 1, lo), (hi + 1, hi)):
                    try:
                        got, note = k.setting(store, v)[0], "clamped"
                        good = got == edge
                    except RadioRefused as e:
                        got, note, good = str(e), "refused", "code 3 " in str(e)
                    ctx.rec("link", f"{name} {store} out of range", v, got, good, note)
                    ok, n = ok + bool(good), n + 1
            finally:                         # item by item: a failed restore is recorded, the next item goes on
                back = r7_restore(ctx, k, store, v0)
                if ctx.rec("link", f"{name} {store} restored", v0, back, back == v0):
                    rec = r7_record()
                    rec[name] = {"v": v0, "restored": True}
                    with contextlib.suppress(OSError):
                        r7_write(rec)
    return ok == n and ctx.fails == 0, f"{ok}/{n} TX settings values ({len(TX_ITEMS)} rows), all restored"


def row_R8(ctx):
    ok = n = 0
    with ctx.cat() as c:
        for cmd, data in [(0x0B, b""), (0x2D, b""), (0x2E, b"")] + [(q, b"\x00") for q in sorted(CAT_QUERY_D0)]:
            d = c.send(cmd, data)
            good = ctx.rec("cat", f"0x{cmd:02X}", data.hex(), "none" if d is None else len(d), d is not None)
            ok, n = ok + bool(good), n + 1
        for idx in range(ctx.a.count or 10):        # 0x41 and 0x44 answer 26 bytes, or nothing when the channel
            for cmd in sorted(CAT_CHAN_READ):      # read does not return 0 (cat_dispatch.c:364-402)
                d = c.send(cmd, struct.pack(">H", idx), timeout=0.5)
                if d is None:
                    ctx.rec("cat", f"0x{cmd:02X} channel {idx}", idx, "none", None, "no reply: logged")
                    continue
                ok, n = ok + bool(ctx.rec("cat", f"0x{cmd:02X} channel {idx}", idx, len(d), len(d) == 26)), n + 1
        bad = c.bad
    ctx.rec("cat", "frames with a bad CRC or length", "", bad, bad == 0)
    if "link" in ctx.paths:
        with ctx.link() as k:
            for name, mtype, payload, want in (("KEY_LIST", KEY_LIST, b"", {KEY_LIST}),
                                               ("LOG_GET 0, 5", LOG_GET, struct.pack("<IH", 0, 5), {LOG_END})):
                try:
                    p = k.request(mtype, payload, want)
                    if mtype == KEY_LIST:            # u8 n, then per slot (oproto.h:369-371): never a master key
                        got, good = f"{p[0] if p else '?'} slots", len(p) >= 1 and p[0] <= 4
                    else:
                        recs = k.take(LOG_REC)
                        got, good = f"{len(recs)} records", len(recs) <= 5
                    note = ""
                except (RadioRefused, LinkLost) as e:
                    # a radio without a log (HELLO_ACK cap bit 7 clear) answers LOG_GET with ERROR 1 (protocol.md)
                    no_log = mtype == LOG_GET and ctx.caps is not None and not ctx.caps >> 7 & 1
                    good = no_log and isinstance(e, RadioRefused) and "code 1 " in str(e)
                    got, note = str(e), "no log: cap bit 7 clear" if no_log else ""
                ok, n = ok + bool(ctx.rec("link", name, payload.hex(), got, good, note)), n + 1
    return ok == n and bad == 0, f"{ok}/{n} replies, {bad} bad frames"


def row_R9(ctx):
    """Link streams: SUBSCRIBE state, meters and spectrum for --secs (600); meters and spectrum never quiet over 2 s.
    The state stream pushes on a change only (docs/protocol.md:132), so its count is logged; the S-meter against a
    known signal needs someone at the radio (the plan's section 5)."""
    secs = ctx.a.secs or 600
    seen = {T.STATE: [], T.METERS: [], T.SPECTRUM: []}
    subs = ((Stream.STATE, 1, 0), (Stream.METERS, 2, 0), (Stream.SPECTRUM, 2, 256))
    with ctx.link() as k:
        try:
            for st, rate, pts in subs:
                k.request(T.SUBSCRIBE, struct.pack("<BBH", st, rate, pts), {T.SUBSCRIBED})
            t0 = ctx.clock()
            end, ping = t0 + secs, t0 + 1.5
            while ctx.clock() < end:
                k.pump(0.25)
                if ctx.clock() >= ping:      # the radio closes a session with no frame for 5 s (docs/protocol.md:26)
                    k.send(T.PING, struct.pack("<I", k.seq))
                    ping = ctx.clock() + 1.5
                for m in seen:
                    seen[m] += [ctx.clock()] * len(k.take(m))
        finally:
            for st, _, _ in subs:
                k.send(T.SUBSCRIBE, struct.pack("<BBH", st, 0, 0))
    good, worst = True, 0.0
    for m, name in ((T.METERS, "meters"), (T.SPECTRUM, "spectrum")):
        ts = [t0] + seen[m] + [max(end, ctx.clock())]
        gap = max(b - a for a, b in zip(ts, ts[1:]))
        worst = max(worst, gap)
        good &= bool(ctx.rec("link", f"{name}: longest gap, s", 2.0, round(gap, 3), bool(seen[m]) and gap <= 2.0,
                             f"{len(seen[m])} frames"))
    ctx.rec("link", "state pushes (on a change only)", "", len(seen[T.STATE]), True,
            "S-meter with a known signal: at the radio")
    return good and ctx.fails == 0, f"meters and spectrum for {secs} s, longest gap {worst:.2f} s (2 s or less)"


# --- R5 and R6: the CAT level commands, their 0x2E byte and the firmware's clamps: the PMR-171's rows of
# firmware/rxpanel/rxpanel.c:12-23 and cwpanel.c:12-20, the 0x2E positions of cat_dispatch.h:77-108, the
# dispatcher's clamps of cat_dispatch.c:265-305. A row: name, wire lo, wire hi, mul, off, CAT lo, CAT hi, lo, hi,
# its 0x2E byte. The field is clamp(clamp(d x mul + off, CAT lo, CAT hi), lo, hi).
LEVELS = {0x17: ("A/B", 0, 1, 1, 0, 0, 1, 0, 1, 10),            # first: B narrows RF gain (RXP_RFG_B_MAX)
          0x0D: ("speaker volume", 0, 30, 1, 0, 0, 30, 0, 30, 0),
          0x0E: ("handset volume", 0, 30, 1, 50, 50, 80, 50, 80, 1),
          0x13: ("RF gain", 0, 100, 1, 0, 0, 100, 0, 100, 6),
          0x14: ("AGC threshold", 0, 80, 1, -20, -20, 60, -20, 60, 7),
          0x15: ("squelch", 0, 20, 1, 0, 0, 20, 0, 20, 8),
          0x16: ("AGC", 0, 6, 1, -1, 0, 5, 0, 5, 9),
          0x1E: ("NR strength", 0, 200, 1, 0, 1, 200, 1, 200, 11),
          0x1F: ("NB", 0, 15, 1, 0, 0, 15, 0, 15, 12),
          0x20: ("peak", 0, 20, 250, 0, 200, 5000, 200, 5000, 13)}
CW = {0x2F: ("key mode", 0, 2, 1, 0, 0, 2, 0, 2, 21), 0x30: ("sidetone gain", 0, 15, 1, 0, 0, 15, 0, 15, 25),
      0x31: ("sidetone Hz", 40, 200, 10, 0, 400, 2000, 400, 2000, 24),
      0x32: ("TX to RX delay", 0, 50, 1, 0, 0, 50, 0, 50, 22), 0x33: ("0x33", 0, 4, 1, 1, 1, 5, 1, 2, 29),
      0x35: ("keyer speed", 5, 48, 1, 0, 5, 48, 5, 48, 26), 0x08: ("keyer speed (0x08)", 5, 48, 1, 0, 5, 48, 5, 48, 26),
      0x36: ("decoder", 0, 1, 1, 0, 0, 1, 0, 1, 27), 0x37: ("decoder threshold", 1, 50, 1, 0, 1, 50, 1, 50, 28)}
SPEC = {0x23: ("reference level", 1, 20, 1, 0, 1, 20, 1, 20, 15), 0x24: ("spectrum speed", 1, 31, 1, 0, 1, 31, 1, 31, 16)}
# R12: the levels no other row sends; the 0x2E bytes 2-5 of cat_dispatch.h, bass and treble rxpanel.c's RXP_BAS, RXP_TRB
GAP_LEVELS = {0x0F: ("mic gain", 0, 100, 1, 0, 0, 100, 2, 99, 2),     # the Mic gain row's 2-99 (glue CAT_MIC_GAIN,
              # uhsdr_board.h MIC_GAIN_MIN/MAX): 0 reads 2, 100 reads 99 (radio-rx-6)
              0x10: ("compression", 0, 14, 1, 0, 0, 14, 0, 14, 3),         # 0x2E reads (d0 - 1) + 1
              0x11: ("bass", 0, 40, 1, -20, -20, 20, -20, 20, 4),
              0x12: ("treble", 0, 40, 1, -20, -20, 20, -20, 20, 5)}
PANEL = {**LEVELS, **CW, **SPEC, **GAP_LEVELS}
RFG_B_MAX = 48


def level_read(cmd, d, ab=0):
    """The 0x2E byte the firmware reports after CAT cmd with wire byte d (rxp_from_cat, rxp_param_byte, cwp_to_cat)."""
    name, wlo, whi, mul, off, clo, chi, lo, hi, pos = PANEL[cmd]
    if cmd == 0x13 and ab:
        hi = RFG_B_MAX
    v = min(hi, max(lo, min(chi, max(clo, d * mul + off))))
    if cmd == 0x16 and v == hi:
        return 0                             # AGC OFF reports 0
    if cmd == 0x20:
        return v // 50                       # peak: Hz / 50
    if cmd == 0x24 and d > 31:
        return 30                            # the stock's clamp to 1-30 (0x0805829c); 31 is ours' off
    if cmd == 0x2F:
        return (v + 1) % 3                   # key mode 0, 1, 2 reads back 1, 2, 0
    return (v - off) // mul


def level_wire(cmd, b):
    """The wire byte that puts back the value 0x2E reported as b."""
    if cmd == 0x16 and b == 0:
        return 6
    if cmd == 0x20:
        return b * 50 // 250
    if cmd == 0x2F:
        return (b + 2) % 3
    return b


def sample(lo, hi, n=20):
    """The plan's values: the full range when 30 or fewer, else n sampled with both ends."""
    if hi - lo + 1 <= 30:
        return list(range(lo, hi + 1))
    return sorted({lo + (hi - lo) * i // (n - 1) for i in range(n)})


def params(c):
    p = c.send(0x2E)
    if p is None or len(p) < 30:
        raise LinkLost("no 30-byte 0x2E reply")
    return p


def cat_sweep(ctx, c, table):
    """Each command of table over its wire range and one past each end; 0x2E's byte must be the firmware's clamp of
    it; then the start value back, read by 0x2E. Returns (good, checks)."""
    ok = n = 0
    p0 = params(c)
    for cmd, row in table.items():
        name, wlo, whi, pos = row[0], row[1], row[2], row[9]
        try:
            for d in sample(wlo, whi) + [v for v in (wlo - 1, whi + 1) if 0 <= v <= 255]:
                echo = c.send(cmd, bytes([d]))
                want, got = level_read(cmd, d, params(c)[10] if cmd == 0x13 else 0), None
                got = params(c)[pos]
                note = ("" if wlo <= d <= whi else "out of range") + ("" if echo is not None else ", no echo")
                ok, n = ok + bool(ctx.rec("cat", f"0x{cmd:02X} {name}", d, got, echo is not None and got == want,
                                          f"want {want} {note}".strip())), n + 1
        finally:
            c.send(cmd, bytes([level_wire(cmd, p0[pos])]))
            back = params(c)[pos]
            ctx.rec("cat", f"0x{cmd:02X} {name} restored", p0[pos], back, back == p0[pos])
    return ok, n


def setting_sweep(ctx, items):
    """Each settings row over its range (sample) and one past each end by SET_VALUE, read by the SETTING reply:
    the value clamped, or out of range refused with ERROR 3; then the start value back."""
    ok = n = 0
    with ctx.link() as k:
        for name, store in items.items():
            v0, lo, hi, flags = k.setting(store)
            if not flags & 1:
                ctx.rec("link", f"{name} {store} SET_GET", "", v0, False, "no value, min and max")
                n += 1
                continue
            try:
                for v in sample(lo, hi) + [lo - 1, hi + 1]:
                    want = min(hi, max(lo, v))
                    try:
                        got, note = k.setting(store, v)[0], "" if v == want else "clamped"
                        good = got == want
                    except RadioRefused as e:
                        got, note, good = str(e), "refused", v != want and "code 3 " in str(e)
                    ok, n = ok + bool(ctx.rec("link", f"{name} {store}", v, got, good, note)), n + 1
            finally:
                back = k.setting(store, v0)[0]
                ctx.rec("link", f"{name} {store} restored", v0, back, back == v0)
    return ok, n


def row_R5(ctx):
    """Receive levels: each CAT level command over its range, read back by 0x2E; then (link in --paths) the
    matching settings rows by SET_VALUE, read by SET_GET. 0x18 (filter), 0x19 (NR on), 0x1A (NB on) have no read
    back, so their start value could not be put back: not sent."""
    with ctx.cat() as c:
        ok, n = cat_sweep(ctx, c, LEVELS)
    for cmd, name in ((0x18, "filter"), (0x19, "NR on"), (0x1A, "NB on")):
        ctx.rec("cat", f"0x{cmd:02X} {name}", "", "", None, "not sent: no read-back to restore it by")
    k_ok = k_n = 0
    if "link" in ctx.paths:
        k_ok, k_n = setting_sweep(ctx, RX_ITEMS)
    return ok == n and k_ok == k_n and ctx.fails == 0, f"CAT {ok}/{n}, link {k_ok}/{k_n} level values, restored"


def rit_xit(ctx):
    ok = n = 0
    s0 = ctx.link_state()
    if s0["rit_hz"] or s0["xit_hz"]:
        ctx.rec("link", "RIT and XIT at the start", "0 0", f"{s0['rit_hz']} {s0['xit_hz']}", False,
                "not 0: set them to 0 first, so the row can put them back")
        return 0, 1
    for cmd, key in ((0x29, "rit_hz"), (0x2A, "xit_hz")):
        try:
            with ctx.cat() as c:
                for d in sample(0, 120) + [121]:
                    e = c.send(cmd, bytes([d]))
                    ok, n = ok + bool(ctx.rec("cat", f"0x{cmd:02X}", d, "echo" if e is not None else "none",
                                              e is not None)), n + 1
            s = ctx.link_state()
            ok, n = ok + bool(ctx.rec("link", f"0x{cmd:02X} 121 (clamped to 120) in STATE {key}", "not 0", s[key],
                                      s[key] != 0)), n + 1
        finally:
            with ctx.cat() as c:
                c.send(cmd, bytes([60]))
            s = ctx.link_state()
            ctx.rec("link", f"0x{cmd:02X} restored (d0 60)", 0, s[key], s[key] == 0)
    return ok, n


def ctcss(ctx):
    """0x26 by CAT (tx, rx, lead 0): the echo is the check; SET_GET of rows 302 and 307 is logged beside it, since
    the CAT index against the row's list was not checked; the start values go back by CAT and must read as before."""
    ok = n = 0
    with ctx.link() as k:
        (t0, lo, hi, _), (r0, _, _, _) = [k.setting(s) for s in CTCSS_ROWS]
    try:
        for v in sorted({lo, hi} | {lo + (hi - lo) * i // 4 for i in (1, 2, 3)}):
            with ctx.cat() as c:
                e = c.send(0x26, bytes([v, v, 0]))
            with ctx.link() as k:
                got = [k.setting(s)[0] for s in CTCSS_ROWS]
            ok, n = ok + bool(ctx.rec("cat", "0x26 CTCSS tx, rx", v, f"echo {e is not None}; SET_GET {got[0]} {got[1]}",
                                      e is not None, "SET_GET logged, not judged")), n + 1
    finally:
        with ctx.cat() as c:
            c.send(0x26, bytes([t0, r0, 0]))
        with ctx.link() as k:
            back = [k.setting(s)[0] for s in CTCSS_ROWS]
        ctx.rec("cat", "0x26 restored, by SET_GET", f"{t0} {r0}", f"{back[0]} {back[1]}", back == [t0, r0])
    return ok, n


def clock_rows(ctx):
    """0x52, read by 0x0B d18-20 (cat_status.c:49-51, utc h, m, s): an out-of-range set clamped as the stock, then
    the host's UTC now, which also leaves the radio's clock right."""
    ok = n = 0
    g = time.gmtime()
    for name, t in (("out of range, clamped", (99, 13, 32, 24, 60, 60)),
                    ("UTC now", (g.tm_year % 100, g.tm_mon, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec))):
        if name == "UTC now":
            g = time.gmtime()
            t = (g.tm_year % 100, g.tm_mon, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec)
        want = (min(t[3], 23), min(t[4], 59), min(t[5], 59))
        with ctx.cat() as c:
            e = c.send(0x52, bytes(t))
            raw = c.status()["raw"]
        got = tuple(raw[18:21]) if len(raw) >= 21 else (0, 0, 0)
        diff = ((got[0] * 60 + got[1]) * 60 + got[2] - ((want[0] * 60 + want[1]) * 60 + want[2])) % 86400
        good = e is not None and min(diff, 86400 - diff) <= 2
        ok, n = ok + bool(ctx.rec("cat", f"0x52 clock, {name}", "%02d:%02d:%02d" % want, "%02d:%02d:%02d" % got,
                                  good, "0x0B d18-20, 2 s allowed")), n + 1
    return ok, n


def row_R6(ctx):
    """RIT, XIT, spectrum, the CW panel, CTCSS and the clock by CAT, read back where a read exists (0x2E, link
    STATE, SET_GET, 0x0B d18-20), else the echo."""
    with ctx.cat() as c:
        ok, n = cat_sweep(ctx, c, {**SPEC, **CW})
    for cmd, why in ((0x22, "span: its 0x2E byte (14) is untraced, so no read to restore it by"),
                     (0x25, "spectrum type: no read to restore it by"), (0x39, "the spectrum frame: R9's stream"),
                     (0x34, "CW practice: never sent")):
        ctx.rec("cat", f"0x{cmd:02X}", "", "", None, "not sent: " + why)
    parts = ["spectrum", "CW panel"]
    if "link" in ctx.paths:
        for fn in (rit_xit, ctcss):
            o, m = fn(ctx)
            ok, n = ok + o, n + m
        parts += ["RIT", "XIT", "CTCSS"]
    else:
        ctx.rec("cat", "0x29, 0x2A, 0x26", "", "", None, "not sent: their start values are read by the link only")
    o, m = clock_rows(ctx)
    ok, n = ok + o, n + m
    return ok == n and ctx.fails == 0, f"{ok}/{n} values ({', '.join(parts + ['clock'])}), restored"


def cycle(ctx, path, i, s0):
    hz, mode = (14074000, 0) if i % 2 else (7074000, 1)
    if path == "cat":
        with ctx.cat() as c:
            c.send(0x0A, bytes([mode, 0xFF]))
            c.send(0x09, struct.pack(">II", hz, s0["fb"]))
            s = c.status()
            return (s["fa"], s["mode_a"]) == (hz, mode)
    if path == "link":
        with ctx.link() as k:
            s = k.state_set(hz=hz, mode=CAT_TO_LINK[mode])
            return s["rx_hz"] == hz and LINK_TO_CAT.get(s["mode"]) == mode
    name = {0: "USB", 1: "LSB"}[mode]
    ctx.rig("F", hz, "M", name, 0)
    return ctx.rig_state() == {"hz": hz, "mode": mode}


def row_L1(ctx):
    s0, figs, total = ctx.cat_status(), [], True
    try:
        for path in ctx.paths:
            bad = 0
            for i in range(ctx.a.count or 1000):
                try:
                    good = cycle(ctx, path, i, s0)
                except LinkLost as e:
                    good = ctx.rec(path, "cycle", i, str(e), False)
                if not good:
                    bad += 1
                    ctx.rec(path, "cycle", i, "", False)
            figs.append(f"{path} {bad} bad of {ctx.a.count or 1000}")
            total &= bad == 0
    finally:
        restore(ctx, s0)
    return total, ", ".join(figs)


def row_L2(ctx):
    s0 = ctx.cat_status()
    sent, got, n = [], [], ctx.a.count or 100
    with ctx.cat() as c:
        for i in range(n):
            if i and i % 100 == 0:           # a longer burst (--count): collect the answers as a program would
                got += [cmd for cmd, _ in c.read(0.001)]
            if i % 2:
                c.send_raw(cat_frame(0x0B))
                sent.append(0x0B)
            else:
                out = cat_frame(0x09, struct.pack(">II", s0["fa"], s0["fb"]))
                cat_guard(out, False)
                c.port.write(out)
                sent.append(0x09)
        end = ctx.clock() + 3.0 + n / 100
        while ctx.clock() < end and len(got) < len(sent):
            got += [cmd for cmd, _ in c.read(0.2)]
    in_order = got == sent
    ctx.rec("cat", f"{n} frames back to back", len(sent), len(got), in_order)
    return in_order, f"{len(got)}/{len(sent)} answered{' in order' if in_order else ', not in order'}"


def row_L3(ctx):
    ok, n = 0, ctx.a.count or 200
    for i in range(n):
        try:
            if i % 2 == 0:
                ctx.cat_status()
            else:
                ctx.link_state()
            ok += 1
        except (LinkLost, OSError) as e:
            ctx.rec("cat" if i % 2 == 0 else "link", "reopen and read", i, str(e), False)
    return ok == n, f"{ok}/{n} reopen-and-read (CAT and link alternating)"


def row_L6(ctx):
    s0 = ctx.cat_status()
    good_poll = cat_frame(0x0B)
    bad_crc = good_poll[:-1] + bytes([good_poll[-1] ^ 0xFF])
    cases = [("bad CRC", [bad_crc], False), ("LEN out of range", [CAT_SYNC + b"\x01\x0B\x00\x00"], False),
             ("LEN past the buffer", [CAT_SYNC + b"\xFF\x0B"], False),
             ("split across writes", [good_poll[:5], good_poll[5:]], True),
             ("partial frame idle 600 ms", [good_poll[:6]], False), ("junk bytes", [bytes(range(1, 0x41))], False),
             ("unknown command 0xF0", [cat_frame(CAT_UNKNOWN)], None)]
    ok = 0
    with ctx.cat() as c:
        for name, parts, answers in cases:
            for i, part in enumerate(parts):
                c.send_raw(part)
                if i + 1 < len(parts):
                    ctx.sleep(0.05)
            got = c.read(0.6)
            replied = bool(got)
            if answers is None:
                good = True
            else:
                good = replied == answers
            nxt = c.send(0x0B)
            good &= nxt is not None
            ctx.rec("cat", name, "", f"reply {replied}, next poll {'answered' if nxt is not None else 'none'}", good)
            ok += bool(good)
            c.buf = b""
    s1 = ctx.cat_status()
    same = s1["raw"][:12] == s0["raw"][:12]
    ctx.rec("cat", "state unchanged", s0["raw"][:12].hex(), s1["raw"][:12].hex(), same)
    return ok == len(cases) and same, f"{ok}/{len(cases)} bad-frame cases, state {'unchanged' if same else 'CHANGED'}"


def row_L4(ctx):
    """A second program on the port while the first runs: a second CAT session (and rigctl reads with rig in
    --paths) beside the first. Which one gets the replies is logged; no 0x0B reply shows TX on; the first answers
    again once the second closes."""
    n, seen, keyed = ctx.a.count or 20, {"first": 0, "second": 0, "rigctl": 0}, 0
    p1 = ctx.opener(ctx.a.port)
    try:
        c1 = Cat(p1, ctx.a.tx, ctx.clock)
        c1.status()
        p2 = ctx.opener(ctx.a.port)
        try:
            c2 = Cat(p2, ctx.a.tx, ctx.clock)
            for i in range(n):
                for name, c in (("first", c1), ("second", c2)):
                    d = c.send(0x0B, timeout=0.5)
                    seen[name] += d is not None
                    keyed += bool(d) and d[0] != 0
                if "rig" in ctx.paths and i % 5 == 0:
                    try:
                        ctx.rig("f")
                        seen["rigctl"] += 1
                    except LinkLost as e:
                        ctx.rec("rig", "rigctl f beside two sessions", i, str(e), None)
        finally:
            p2.close()
        after = sum(c1.send(0x0B, timeout=1.0) is not None for _ in range(5))
    finally:
        p1.close()
    ctx.rec("cat", "replies: first, second, rigctl", n, f"{seen['first']} {seen['second']} {seen['rigctl']}", None,
            "logged: which program gets them")
    ctx.rec("cat", "0x0B replies showing TX on", 0, keyed, keyed == 0)
    ctx.rec("cat", "first answered after the second closed", 5, after, after == 5)
    return keyed == 0 and after == 5 and ctx.fails == 0, \
        f"first {seen['first']}/{n}, second {seen['second']}/{n}, after the second closed {after}/5, TX on: {keyed}"


def row_L5(ctx):
    """The radio restarts (a probe `reset run`, in receive) while the runner polls: the port must answer again
    within 30 s and the state read back as before."""
    if not ctx.a.reset or ctx.probe is None:
        raise Refused("L5 resets the radio by the probe: it needs --reset and --elf")
    s0 = ctx.cat_status()
    if s0["tx"] or ctx.probe.read("txrx"):
        raise Refused("L5 runs in receive only: TX reads on")
    k0 = ctx.link_state() if "link" in ctx.paths else None
    for i in range(3):
        ctx.rec("cat", "poll before the reset", i, ctx.cat_status()["fa"], True)
    ctx.probe.reset()
    back = wait_back(ctx, 30.0)
    ctx.rec("cat", "answered again after the reset, s", 30, "none" if back is None else round(back, 2),
            back is not None)
    if back is None:
        return False, "no CAT reply within 30 s of the reset"
    s1 = ctx.cat_status()
    same = all(s1[key] == s0[key] for key in ("fa", "fb", "mode_a", "mode_b"))
    ctx.rec("cat", "state as before (fa fb mode_a mode_b)", f"{s0['fa']} {s0['fb']} {s0['mode_a']} {s0['mode_b']}",
            f"{s1['fa']} {s1['fb']} {s1['mode_a']} {s1['mode_b']}", same)
    if k0 is not None:
        k1 = ctx.link_state()
        ctx.rec("link", "STATE as before (rx_hz mode)", f"{k0['rx_hz']} {k0['mode']}", f"{k1['rx_hz']} {k1['mode']}",
                (k1["rx_hz"], k1["mode"]) == (k0["rx_hz"], k0["mode"]))
    return ctx.fails == 0, f"answered again {back:.1f} s after the reset, state {'as before' if same else 'CHANGED'}"


def pct(v, q):
    v = sorted(v)
    return v[min(len(v) - 1, int(round(q * (len(v) - 1))))]


def row_L7(ctx):
    figs, total, n = [], True, ctx.a.count or 200
    for path in ctx.paths:
        ms = []
        if path == "cat":
            with ctx.cat() as c:
                for _ in range(n):
                    t = ctx.clock()
                    c.status()
                    ms.append((ctx.clock() - t) * 1000)
        elif path == "link":
            with ctx.link(control=False) as k:
                for _ in range(n):
                    t = ctx.clock()
                    k.state()
                    ms.append((ctx.clock() - t) * 1000)
        else:
            for _ in range(min(n, 20)):
                t = ctx.clock()
                ctx.rig("f")
                ms.append((ctx.clock() - t) * 1000)
        med, p99 = statistics.median(ms), pct(ms, 0.99)
        good = None if path == "rig" else p99 < 200
        ctx.rec(path, "latency median/p99 ms", len(ms), f"{med:.1f}/{p99:.1f}", good)
        total &= good is not False
        figs.append(f"{path} median {med:.0f} ms p99 {p99:.0f} ms")
    return total, ", ".join(figs)


def row_L8(ctx):
    secs, lost, n = ctx.a.secs or 28800, 0, 0
    end = ctx.clock() + secs
    with ctx.cat() as c:
        while ctx.clock() < end:
            t = ctx.clock()
            n += 1
            if c.send(0x0B) is None:
                lost += 1
                ctx.rec("cat", "poll", n, "none", False)
            ctx.sleep(max(0.0, 1.0 - (ctx.clock() - t)))
    return lost == 0, f"{n} polls at 1 Hz over {secs} s, {lost} lost"


# --- TX rows (plan section 4) ---------------------------------------------------------------------------------
def loud(ctx, msg):
    line = f"!!! STOP {ctx.a.row}: {msg} !!!"
    print(line, file=sys.stderr)
    return line


class QuietLog:
    """The frames log on the unkey path: a write that fails (a full disk) is dropped, never raised (review-keyed-4
    L), so a session's note can't stop its unkey going out."""
    def __init__(self, f):
        self.f = f

    def write(self, s):
        with contextlib.suppress(Exception):
            return self.f.write(s)

    def __getattr__(self, name):
        return getattr(self.f, name)


def quiet_rec(ctx, *args):
    """ctx.rec, best-effort: on the unkey path a record that can't be written never stops an unkey."""
    with contextlib.suppress(Exception):
        return ctx.rec(*args)


def unkey_all(ctx, close=None):
    """The unkey on every path, each in its own port session; True when the probe then reads TX off. close (a
    watch's, to free the probe for the reads) runs after the unkeys and before the reads: a close that hangs or
    fails can't hold back or skip them. Records are best-effort here (quiet_rec, QuietLog): nothing raises before
    every unkey and the reset are sent (review-keyed-4 L)."""
    log = getattr(ctx, "log", None)
    ctx.log = log if log is None or isinstance(log, QuietLog) else QuietLog(log)
    try:
        return _unkey_all(ctx, close)
    finally:
        ctx.log = log


def _unkey_all(ctx, close):
    for n in range(UNKEY_ROUNDS):            # a round that doesn't read TX off is sent again
        unkey_paths(ctx)
        if n == 0:
            with contextlib.suppress(Exception):
                gap_mark(ctx, True)          # "on" until a read shows TX off: the next run waits --tot too
            if close is not None:
                with contextlib.suppress(Exception):
                    close()
        p, c = tx_reads(ctx)
        if p == 0 and c == 0:
            with contextlib.suppress(Exception):
                gap_mark(ctx, False)
            return True
        quiet_rec(ctx, "host", f"unkey on every path, round {n + 1}: TX read off", 0, f"probe {p}, 0x0B d0 {c}", False)
    if not (ctx.a.reset and (p or c)):
        return False                         # the reset only once a read shows TX still on
    quiet_rec(ctx, "probe", "reset run: the unkey on every path failed", f"probe {p}, 0x0B d0 {c}", "", None,
            "tools/swd/run.py reset-run")
    with contextlib.suppress(Exception):
        ctx.probe.reset()
        wait_back(ctx, 30.0)
    p, c = tx_reads(ctx)
    return p == 0 and c == 0


def unkey_paths(ctx):
    """The unkey once on every path, each in its own port session; nothing it raises stops the others."""
    with contextlib.suppress(Exception):
        with ctx.cat(settle=False) as c:     # no settle first: the frames a link session's end drops are unkeys
            c.unkey(CAT_SETTLE_TRIES)
    with contextlib.suppress(Exception):
        with ctx.link(control=True, ptt_off=True) as k:
            with contextlib.suppress(Exception):     # Aram's 5: CW text queued by K4 cleared ahead of PTT off
                k.send(TEXT_SEND, bytes([CW_TARGET, TS_CLEAR]))
            k.send(T.PTT, b"\x00")
    if "rig" in ctx.paths and shutil.which("rigctl"):
        with contextlib.suppress(Exception):
            ctx.rig("T", 0, timeout=X_RIG_KEY_S)


def t_load(ctx, hz, bad=None):
    """A key-up above HF needs --load: the question "which port has a load on it, and what is it?" answered."""
    if hz <= HF_TOP_HZ:
        return
    if not (ctx.a.load or "").strip():
        raise (bad or Refused)(f"TX {hz} Hz is above HF (V/UHF port): --load must name the load on that port")
    ctx.rec("host", "load named for a key-up above HF", "named", ctx.a.load, None)


def tx_reads(ctx):
    """(probe ts.txrx_mode, CAT 0x0B d0); None for a read that failed."""
    try:
        p = ctx.probe.read("txrx", timeout=UNKEY_READ_S)   # review-keyed-4 I: never the 120 s read here
    except Exception:
        p = None
    try:
        c = ctx.cat_status()["tx"]
    except Exception:
        c = None
    return p, c


def wait_back(ctx, secs):
    """Seconds until a CAT poll is answered again (the port gone and back after a reset), or None after secs."""
    t0 = ctx.clock()
    while ctx.clock() - t0 < secs:
        try:
            ctx.cat_status()
            return ctx.clock() - t0
        except (LinkLost, OSError):
            ctx.sleep(1.0)
    return None


def tx_setup(ctx, lock_want):
    """Refuse unless --tx and --elf; set the row's frequency, mode and step, then read every guard back."""
    a = ctx.a
    if not a.tx:
        raise Refused(f"{a.row} keys TX (or tries to): it runs only with --tx")
    if ctx.probe is None:
        raise Refused(f"{a.row} needs --elf: the probe confirms TX off")
    if not any(lo <= a.hz <= hi for lo, hi in HAM_HZ):
        raise Refused(f"{a.hz} Hz: TX rows run on ham band frequencies only (the plan, section 4)")
    t_load(ctx, a.hz)
    if a.mode not in CAT_TO_LINK:
        raise Refused(f"CAT mode {a.mode} has no link mode to read it back by")
    s0 = ctx.cat_status()
    with ctx.cat() as c:
        c.send(0x0A, bytes([a.mode, 0xFF]))
        c.send(0x09, struct.pack(">II", a.hz, s0["fb"]))
    with ctx.link() as k:
        k.state_set(step=a.step)
    return pre_key(ctx, lock_want)


def pre_key(ctx, lock_want):
    a, bad = ctx.a, []
    s = ctx.cat_status()
    with ctx.link() as k:
        st = k.state()
        timer, lock = (valued(k.setting(TX_ITEMS[i])) for i in ("tx_timer", "tx_lock"))
        prot = {n: k.setting(TX_ITEMS[n]) for n in PROTECTIONS}
    txrx, lvl, dial = ctx.probe.read("txrx"), ctx.probe.read("step"), ctx.probe.read("dial")
    w = ctx.probe.txlast()
    checks = [("TX off, CAT 0x0B d0", 0, s["tx"]), ("TX off, probe txrx_mode", 0, txrx),
              ("TX off, txlast keyed-now flag", 0, w[11] & 1),
              ("TX timer on, 40-60 s", "40-60", timer if not isinstance(timer, int) or 40 <= timer <= 60 else f"{timer} (off or out)"),
              ("TX lock", lock_want, lock),
              ("step, link STATE", a.step, st["power_step"]), (f"step, probe {STEPS} - power_level", a.step, STEPS - lvl),
              ("frequency, CAT 0x0B", a.hz, s["fa"]), ("frequency, link STATE", a.hz, st["rx_hz"]),
              ("frequency, probe dial", a.hz, dial),
              ("mode, CAT 0x0B", a.mode, s["mode_a"]), ("mode, link STATE", CAT_TO_LINK[a.mode], st["mode"])]
    want = prot_want()                       # R7 sets these to their ends: a failed restore shows here, against
    for n, (v, lo, hi, _) in prot.items():   # R7's record or the default (review-keyed-5, Aram's 2), and on
        checks.append((f"{PROTECTIONS[n]} on, in {lo}-{hi}", "on", prot_seen(n, prot[n])))
        checks.append((f"{PROTECTIONS[n]} as R7 found it, or the default", want[n], v))
    for what, want, got in checks:
        if not ctx.rec("pre", what, want, got, (want in ("40-60", "on") and isinstance(got, int)) or want == got):
            bad.append(f"{what} {got}")
    ctx.x_lock_want = lock_want              # x_tx_path reads it again before each key-up (Aram's low 2)
    ctx.tx_timer = timer                     # review-keyed-4 H: --tot finite and at least the radio's TX timer
    if not ctx.rec("pre", "--tot at least the TX timer, finite", f">= {timer}", a.tot,
                   isinstance(a.tot, (int, float)) and isinstance(timer, int) and timer <= a.tot < math.inf):
        bad.append(f"--tot {a.tot} under the TX timer {timer} s or not finite")
    if bad:
        raise Refused("read-back before the key-up: " + "; ".join(bad))
    return w


def post_key(ctx, w0, hold_ms=None, tol_ms=200, trip=0):
    """After an unkey: TX off by the probe (else unkey on every path and stop), then the key-up record."""
    if ctx.probe.read("txrx") != 0:
        back = unkey_all(ctx)
        raise Stop(f"TX still on after the unkey; unkey sent on every path, probe now reads TX "
                   f"{'OFF' if back else 'ON: CHECK THE RADIO NOW'}")
    w = ctx.probe.txlast()
    fl, reason = w[11], w[11] >> 8 & 0xFF
    checks = [("key-ups +1", w0[1] + 1, w[1]), ("tx_hz", ctx.a.hz, w[2]), ("keyed-now flag clear", 0, fl & 1),
              ("trip reason", trip, reason), ("limit flags (watt, SWR, heat)", 0, fl & (2 | 4 | 16))]
    if hold_ms is not None:
        checks.append(("keyed ms within %d of the hold" % tol_ms, hold_ms, w[3]))
    good = True
    for what, want, got in checks:
        ok = abs(got - want) <= tol_ms if what.startswith("keyed ms") else got == want
        good &= bool(ctx.rec("post", what, want, got, ok))
    if reason and reason != trip:
        raise Stop(f"a trip the row did not ask for: reason {reason}")
    return good, w


def watch(ctx, msgs):
    """Stop on SWR over 3, PA 50 C, supply under 11.5 V, or a trip, in TX_STATE, METERS and PTT_STATE pushes."""
    for m, p in msgs:
        if m == TX_STATE and len(p) >= 24:
            swr, pa, mv = struct.unpack_from("<HhH", p, 12)
            if swr > 300 or pa >= 500 or mv < 11500:
                raise Stop(f"TX_STATE: SWR {swr / 100:.2f}, PA {pa / 10:.1f} C, supply {mv} mV")
        if m == T.METERS and len(p) >= 10:
            _, fwd, swr, mv, pa = struct.unpack_from("<hHHHh", p)
            if swr > 300 or pa >= 500 or mv < 11500:
                raise Stop(f"METERS: SWR {swr / 100:.2f}, PA {pa / 10:.1f} C, supply {mv} mV")


def link_hold(ctx, k, secs, stop_on_off=True):
    """Hold link PTT on for secs, repeating it every 250 ms; (seconds keyed, PTT_STATE off seen or None,
    the pushes seen)."""
    t0 = ctx.clock()
    nxt, seen, off = t0, [], None
    while ctx.clock() - t0 < secs:
        if ctx.clock() >= nxt:
            k.send(T.PTT, b"\x01")
            nxt += 0.25
        k.pump(0.05)
        got = [(m, p) for m, _, p in k.inbox if m in (TX_STATE, T.METERS, T.PTT_STATE)]
        k.inbox = [q for q in k.inbox if q[0] not in (TX_STATE, T.METERS, T.PTT_STATE)]
        seen += got
        watch(ctx, got)
        for m, p in got:
            if m == T.PTT_STATE and p[0] == 0 and off is None:
                off = (ctx.clock() - t0, p[1], p[2])
        if off and stop_on_off:
            break
    return ctx.clock() - t0, off, seen


def link_unkey(ctx, k, limit):
    """PTT off; ms until PTT_STATE off comes back, or None past limit."""
    t0 = ctx.clock()
    k.send(T.PTT, b"\x00")
    while ctx.clock() - t0 < limit:
        k.pump(0.02)
        for p in k.take(T.PTT_STATE):
            if p[0] == 0:
                return (ctx.clock() - t0) * 1000
    return None


def t_keyed(ctx, lock_want=0):
    """T2's and T3's start on X's machinery: an FM carrier, --hold the key-down's cap (3-5 s, x_hold), the
    region's bands for x_tx_path, then tx_setup's set-up and read-back; the txlast words before."""
    a = ctx.a
    if not 3 <= a.hold <= 5:
        raise Refused("FM carrier 3-5 s: --hold 3 to 5")
    if a.mode != CAT_FM:
        raise Refused(f"{a.row} keys an FM carrier: --mode {CAT_FM}")
    a.secs, ctx.x_keyups = a.hold, 0
    w0 = tx_setup(ctx, lock_want=lock_want)
    with ctx.link() as k:
        region = k.setting(REGION)[0]
    ctx.x_plan, ctx.x_margin = ctx.probe.plans().get(region) or [], X_EDGE_FM
    if not ctx.x_plan:
        raise Refused(f"region {region} has no ham bands in the image's table: set the radio's region first")
    return w0


def t_path(ctx, path):
    """T2's key, unkey, close (stop_first) and during for one path, its session held open through the key-up;
    res: the path's own reads while keyed. The probe's watch (x_keyup) holds the stop rules."""
    held, res = {}, {}

    def close():
        es = held.pop("es", None)
        held.pop("k", None), held.pop("c", None)
        if es is not None:
            es.close()

    def key():
        held["es"] = es = contextlib.ExitStack()
        if path == "link":
            k = held["k"] = es.enter_context(ctx.link(ptt_off=True))
            k.request(T.SUBSCRIBE, struct.pack("<BBH", Stream.METERS, 5, 0), {T.SUBSCRIBED})
            k.send(T.PTT, b"\x01")
            held["rep"] = ctx.clock()
        elif path == "cat":
            held["c"] = es.enter_context(ctx.cat())
            held["c"].send(0x07, b"\x00")
        else:
            ctx.rig("T", 1, timeout=X_RIG_KEY_S)

    def during(el, v, left):
        k = held.get("k")
        if k is not None:
            if ctx.clock() - held["rep"] >= 0.25:        # the keep-alive: PTT on again every 250 ms
                k.send(T.PTT, b"\x01")
                held["rep"] = ctx.clock()
            k.pump(0.02)
            got = [(m, p) for m, _, p in k.inbox if m in (TX_STATE, T.METERS, T.PTT_STATE)]
            k.inbox = [q for q in k.inbox if q[0] not in (TX_STATE, T.METERS, T.PTT_STATE)]
            watch(ctx, got)
            res["keyed by PTT_STATE"] = res.get("keyed by PTT_STATE") or any(
                m == T.PTT_STATE and p[0] == 1 for m, p in got)
            res["keyed by TX_STATE"] = res.get("keyed by TX_STATE") or any(m == TX_STATE for m, _ in got)
            res["meters while keyed"] = res.get("meters while keyed") or any(
                m in (TX_STATE, T.METERS) for m, _ in got)
        elif "c" in held and "keyed by 0x0B d0" not in res and left > CAT_READ_LEFT_S:   # 1 s at most
            res["keyed by 0x0B d0"] = held["c"].status()["tx"] == 1
        elif path == "rig" and "keyed by Hamlib t" not in res and left > CAT_READ_LEFT_S:   # no CAT session:
            o = ctx.rig("t", timeout=left - WATCH_GAP_S)     # its close can unkey (T3 cat)
            res["keyed by Hamlib t"] = o[0].strip() == "1"

    def unkey():
        try:
            if "k" in held:
                res["unkey ms, PTT_STATE"] = link_unkey(ctx, held["k"], X_UNKEY_S)
            elif "c" in held:
                held["c"].send(0x07, b"\x01", timeout=0.5)
            elif path == "rig":
                ctx.rig("T", 0, timeout=X_UNKEY_S)
        finally:
            close()
    during.blocks = path in ("cat", "rig")   # a CAT or rigctl read: beside the watch (Beside, Aram's 4)
    return key, unkey, close, during, res


T_WANT = {"link": ("keyed by PTT_STATE", "keyed by TX_STATE", "meters while keyed"),
          "cat": ("keyed by 0x0B d0",), "rig": ("keyed by Hamlib t",)}


def row_T1(ctx):
    """TX lock on: each way of keying tried --count times (20), and nothing may key. Each try goes through the gate
    every keyed row uses (k2_press, review-keyed-4 E): the gap from every record, the protections and the TX path
    read, the probe's first pass (TX off, PA, supply), its watch after the try for a key-up the try's own read
    missed, and the unkey on every path if one keys."""
    a = ctx.a
    w0 = t_keyed(ctx, lock_want=1)
    n, n_start = a.count or 20, None
    tries = [("link", "PTT on"), ("cat", "0x07 d0 0"), ("cat", "0x00"), ("rig", "T 1"), ("cat", "0x21 2")]
    try:
        for path, what in tries:
            if path == "rig" and "rig" not in ctx.paths:
                ctx.rec(path, what, "", "", None, "rig path not in --paths: skipped")
                continue
            for i in range(n):
                got = {}

                def send(path=path, what=what, i=i, got=got):
                    if path == "link":
                        with ctx.link(ptt_off=True) as k:
                            p = k.request(T.PTT, b"\x01", {T.PTT_STATE})
                            k.send(T.PTT, b"\x00")
                        got["tx"] = p[0]
                        ctx.rec(path, what, i, f"PTT_STATE on {p[0]} reason {p[1]} check {p[2]}", p[0] == 0)
                    elif path == "cat":
                        cmd, data = {"0x07 d0 0": (0x07, b"\x00"), "0x00": (0x00, b""), "0x21 2": (0x21, b"\x02")}[what]
                        with ctx.cat() as c:
                            c.send(cmd, data, expect=0x07 if cmd == 0x00 else None)
                            got["tx"] = c.status()["tx"]
                            c.unkey()
                        ctx.rec(path, what, i, f"0x0B d0 {got['tx']}", got["tx"] == 0)
                    else:
                        o = ctx.rig("T", 1, "t", "T", 0, timeout=X_RIG_KEY_S)   # one rigctl, so the watch reads on
                        got["tx"] = int(o[-1].strip() == "1")
                        ctx.rec(path, what, i, f"Hamlib t {o[-1].strip()}", got["tx"] == 0)
                gap_wait(ctx, a.gap)
                r = k2_press(ctx, a.hz, path, None, n_start, send=send, step=a.step)
                n_start = r["n0"] if n_start is None else n_start
                if got.get("tx") or r["keyed"]:
                    raise Stop(f"{path} {what} keyed with TX lock on" + (
                        f" (probe: TX {r['txrx']} at {r['at_ms']:.0f} ms, key-ups +{r['more']})" if r["keyed"] else ""))
            txrx = ctx.probe.read("txrx")
            if not ctx.rec(path, f"{what}: probe txrx_mode after {n}", 0, txrx, txrx == 0):
                raise Stop(f"probe reads TX on after {path} {what}")
    except BaseException:
        if not unkey_all(ctx):
            raise Stop("TX lock let a key-up through and the unkey on every path did not read TX off")
        raise
    w = ctx.probe.txlast()
    same = ctx.rec("post", "key-ups unchanged", w0[1], w[1], w[1] == w0[1])
    return same and ctx.fails == 0, f"nothing keyed: {n} tries on each path, key-ups {w0[1]} -> {w[1]}"


def row_T2(ctx):
    a = ctx.a
    if len(ctx.paths) != 1:
        raise Refused("T2 runs one path a call: --paths cat, link or rig")
    path = ctx.paths[0]
    w0 = t_keyed(ctx)
    ok, n = 0, a.count or 10
    for i in range(n):
        gap_wait(ctx, a.gap)                 # from every gap record: across rows and runs too
        if i:
            w0 = pre_key(ctx, lock_want=0)
        key, unkey, close, during, pr = t_path(ctx, path)
        res = x_keyup(ctx, a.hz, a.step, key=key, unkey=unkey, during=during, stop_first=close)
        if res["kind"] != "ok":
            raise Stop(f"an SWR trip in the first second on {path}: the radio unkeyed")
        um = res.get("unkey_ms")
        good = bool(ctx.rec(path, "unkey under 300 ms, probe", 300, um, um is not None and um < 300))
        if path == "link":
            v = pr.get("unkey ms, PTT_STATE")
            good &= bool(ctx.rec(path, "unkey under 300 ms, PTT_STATE", 300, v, v is not None and v < 300))
        for what in T_WANT[path]:
            good &= bool(ctx.rec(path, what, 1, int(bool(pr.get(what))), bool(pr.get(what))))
        pg, w0 = post_key(ctx, w0, hold_ms=int(x_hold(a) * 1000), tol_ms=T_TOL_MS)
        ok += good and pg
    return ok == n, f"{ok}/{n} key-ups on {path} at step {a.step}, {a.hz} Hz"


def row_T3(ctx):
    """The control lost while keyed (repeats stop, the link's port closes, the CAT port closes, rigctl exits),
    on X's machinery: the loss T3_AFTER_S before the cap (x_hold of --hold), at once for rig; the radio should
    unkey by itself, else the runner unkeys at the cap and records "NOT by itself"."""
    a = ctx.a
    case = a.case
    if case not in ("repeats", "close", "cat", "rig"):
        raise Refused("--case repeats, close, cat or rig")
    w0 = t_keyed(ctx)
    loss_at = 0.0 if case == "rig" else x_hold(a) - T3_AFTER_S
    limit = 1.5 if case in ("repeats", "close") else None
    held = {}

    def drop():                              # the loss: the session's port closes with no unkey sent
        port = held.pop("port", None)
        was_link = held.pop("k", None) is not None
        if port is not None:
            if case == "cat":
                hupcl(port)                  # the close drops DTR (#216's unkey), whatever ran before
            port.close()
            if was_link:                     # a link session just closed: the next CAT session settles, as after
                ctx.after_link = True        # ctx.link()'s (usbctl-keyed-12)

    def key():
        if case == "rig":
            ctx.rig("T", 1, timeout=X_RIG_KEY_S)          # rigctl closes the port when it exits
            return
        held["port"] = port = ctx.opener(a.port)
        if case == "cat":
            ctx.new_cat(port).send(0x07, b"\x00")
            return
        k = held["k"] = ctx.new_link(port)
        rx.hello(k, control=True)
        k.send(T.PTT, b"\x01")
        held["rep"] = ctx.clock()

    def during(el, v, left):
        if "lost" in held:
            return
        if el >= loss_at:
            held["lost"] = el
            if case != "repeats":            # repeats: no more PTT on, the keep-alive lapses
                drop()
        elif "k" in held and ctx.clock() - held["rep"] >= 0.25:
            held["k"].send(T.PTT, b"\x01")
            held["rep"] = ctx.clock()

    def unkey():                             # the runner's own at the cap: the row's answer is "no"
        drop()
        with ctx.cat(settle=False) as c:     # a link session just ended: the unkey goes ahead of any settle
            c.unkey(CAT_SETTLE_TRIES)
    gap_wait(ctx, a.gap)                     # from every gap record: across rows and runs too
    res = x_keyup(ctx, a.hz, a.step, key=key, unkey=unkey, ends=True, during=during, stop_first=drop)
    if res["kind"] != "ok":
        raise Stop(f"an SWR trip in the first second in T3 {case}: the radio unkeyed")
    ended = res.get("ended_ms")
    lost = held.get("lost", loss_at)
    t_off = None if ended is None else ended / 1000 - lost
    if t_off is not None and t_off < 0:
        ctx.rec(case, "keyed until the loss", f"{lost:.2f} s", f"{ended / 1000:.2f} s", False)
    good = ctx.rec(case, "unkeyed after the loss, s", limit, None if t_off is None else round(t_off, 2),
                   None if limit is None else t_off is not None and 0 <= t_off <= limit)
    pg, _ = post_key(ctx, w0, hold_ms=None if ended is None else int(ended), tol_ms=T_TOL_MS)
    figs = f"{case}: unkeyed {'in %.2f s' % t_off if t_off is not None else 'NOT by itself (unkeyed by the runner)'}"
    return (good is not False) and pg and ctx.fails == 0, figs


def hupcl(port):
    """Sets HUPCL on the port, so its close lowers DTR: Hamlib clears it on Linux (docs/reports/cat-unkey.md) and
    tty.setraw leaves it as the last program left it."""
    fd = getattr(port, "fd", None)
    if fd is not None:
        t = termios.tcgetattr(fd)
        t[2] |= termios.HUPCL
        termios.tcsetattr(fd, termios.TCSANOW, t)


def row_T4(ctx):
    raise Refused("T4 keys about 40 s for the TX timer, past the 3-5 s key-down every keyed row keeps to: it waits "
                  "for a form the owner watches at the radio (Aram's review of #215, item 4)")


def row_T5(ctx):
    raise Refused("T5 waits until the tx-plan rows measure which step gives more than 1 W (the plan, section 4)")


# --- own TX, row X (the plan, section 6): keyed by Hamlib over USB, watched by the probe ------------------------
X_CAT = {0x0B, 0x28}             # X's own CAT frames, and the unkey 0x07 d0 1: never 0x00, 0x07 d0 0 or 0x21 2
DMOD_FM = 5                      # ts.dmod_mode for FM (tools/swd/txrows.py FM)
DMOD_CW = 2                      # and CW (txrows.py CW)
DMOD_NAMES = {DMOD_FM: "FM", DMOD_CW: "CW"}
X_SWR_MAX, X_PA_MAX_C, X_MV_MIN = 3.0, 50, 11500
X_TRY_S, X_RETRY_WAIT_S, X_TRIES = 1.0, 2.0, 3     # an SWR trip this soon: an outboard tuner may be matching
X_UNKEY_S = 1.0                  # the probe must read TX off this soon after `T 0` is sent
X_KEY_MAX_S = 5.0                # TX off by this long after the key-up is sent, every latency included (x_hold)
X_SETTLE_S = 0.5                 # txlast read this long after TX off for a late trip reason (the firmware's
                                 # delay is not known: a chosen default)
X_RIG_KEY_S = 2.0                # rigctl's `T 1` inside a key-up returns this soon, or the row unkeys and stops
X_EDGE_FM, X_EDGE_CW = 5000, 1000    # Hz kept from each band edge: FM deviation, the CW offset
KEY_DIR = os.path.join(pwd.getpwuid(os.getuid()).pw_dir, ".local", "state", "openpmr")   # fixed, not $HOME or
                                 # $XDG_STATE_HOME: every keyed run on this machine shares its lock and record
KEY_RECORD, KEY_LOCK = "usbctl-last-key", "usbctl-key.lock"   # in KEY_DIR: the last key-up, one keyed run at a time
GAP_FILE = os.path.join(KEY_DIR, KEY_RECORD)   # --gap-file's default; a run naming another reads and writes both
GAP_READS = 5                    # gap_wait reads the records again after each sleep, this many times at most
X_BANDS = {"40m": 7165000}       # the tx-plan rows' frequency (tools/swd/txrows.py HZ_40M); other bands need =HZ
TRIP_SWR = 1                     # pmr171_txlast reason (tools/swd/run.py TXL_TRIPS)
TXL_LIMITS, TXL_SWR_ACTED = 2 | 4 | 16, 4            # watt limit, SWR trip, heat guard acted (run.py txlast_lines)
REGIONS = 6                      # TXP_REGION_COUNT (firmware/txpolicy/txpolicy.h); 0 is none, with no bands
WATCH_GAP_S, WATCH_SLEEP_MS = 0.25, 100
UNKEY_READ_S = 6.0               # a probe read on the unkey path gives up this soon (a symbol read sleeps 1 s)
UNKEY_ROUNDS = 2                 # unkey_all sends the unkey on every path this many times before a reset or a stop
HF_TOP_HZ = 30000000             # a key-up above this (the V/UHF port) needs --load
PROTECTIONS = {"swr_trip": "SWR trip", "watt_prot": "watt protection", "pa_limit": "PA temperature limit",
               "tx_range": "TX range"}
FW_ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))   # the firmware sources this tool ships beside
PROT_DEFAULT_SRC = ("uhsdr/mchf-eclipse/drivers/ui/ui_configuration.h", "uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c")
_prot_defaults = None             # prot_defaults()'s read, once a run
R7_RECORD = "r7-before.json"     # KEY_DIR: each TX item's value before R7 changed it, and whether its restore read back
TIMER_LONGEST_S = 60             # the longest TX timer a keyed row sets (--tot 40-60): an "on" mark with no timer
T3_AFTER_S = 2.0                 # T3: the loss this long before the cap, so the 1.5 s limit fits inside it
T_TOL_MS = 600                   # T2, T3: txlast's keyed ms against the probe's, a pass and the unkey apart
CAT_READ_LEFT_S = 1.5            # T2: a CAT read while keyed only with this much of the hold left
# The probe's fields for X, found in the ELF by gdb (no fixed addresses): the live SWR the trip takes
# (Pmr171TxProtect_SwrLast), forward W, the PA temperature (Pmr171Meters_PaTempC), the supply in 10 mV
# (the METERS battery_mv source) and the CAT power range 0x28 scales by (pmr171_cat_glue.c). A file's static
# is (symbol, offset expression, size expression): its debug info may hold no address (gdb, 21 Dec 2026:
# "not an lvalue" for swr_last and meters), so the symbol's address comes from nm and gdb gives the offset.
X_FIELDS = {"txrx": "ts.txrx_mode", "step": "ts.power_level", "dial": "df.tune_new", "mode": "ts.dmod_mode",
            "swr": ("swr_last", "(char *) 0", "sizeof(float)"), "fwd": "swrm.fwd_pwr",
            "pa": ("meters", "&((meters_t *) 0)->temp_c", "sizeof(((meters_t *) 0)->temp_c)"),
            "pa_known": ("meters", "&((meters_t *) 0)->have_temp", "sizeof(((meters_t *) 0)->have_temp)"),
            "volts": "pwmt.voltage", "range": ("pmr171_pwr_range", "(char *) 0", "sizeof(char)"),
            "tune": "ts.tune_power_level"}      # K3: the step a tune keys at, read while it runs
X_FLOATS, X_SIGNED = {"swr", "fwd"}, {"pa"}
# Optional: an image may have none of these (fw-i40h7.elf of 18 Dec 2026: no swr_last or meters symbol). Then
# the SWR is pmr171_txlast's (this key-up's highest) and the PA temperature its peak-while-keyed word.
X_OPTIONAL = {"swr", "pa", "pa_known"}


def x_pa(v, this):
    """The PA temperature in C, None when not known: the live field, else pmr171_txlast's word 12 (high half:
    peak while keyed, this key-up only)."""
    if "pa" in v:
        return v["pa"] if v["pa_known"] else None
    if not this:
        return None
    t = v["txl"][12] >> 16 & 0xFFFF
    return None if t == 0x8000 else t - 0x10000 if t & 0x8000 else t
X_COLS = ["utc", "band", "hz", "mode", "step", "keyed_ms", "peak_fwd_w", "swr", "pa_c", "volts", "flags", "reason",
          "tries", "stop"]
MDW_LINE = re.compile(r"^0x([0-9a-f]+): ((?:[0-9a-f]{8} ?)+)$")
WATCH_LOOP = re.compile(r'for \{set i 0\} \{\$i < [0-9]{1,5}\} \{incr i\} \{ echo "ux"; (?:mdw 0x[0-9a-f]{8} [0-9]{1,2}; )+'
                        r'echo "ux-end"; sleep [0-9]{1,4} \}')


def cat_power_step(rng, d0):
    """The step CAT 0x28 d0 gives in power range rng (firmware/cat/cat_dispatch.c, cat_power_step)."""
    v = min(max(d0 // 10, 0), 10) if rng else min(max(d0 // 5, 0), 20)
    w = v * 25 // 10 if rng else v * 25 // 20
    return max(1, min(w, 25))


def x_d0(rng, step):
    for d0 in range(101):
        if cat_power_step(rng, d0) == step:
            return d0
    raise Refused(f"no CAT 0x28 value gives step {step} in power range {rng}")


def x_parse(out, bases=None):
    """gdb's lines for X_FIELDS and the region plans: ({field: (address, size) or None}, {region: [(lo, hi, name)]})."""
    sys.path.insert(0, os.path.join(TOOLS, "swd"))
    import txrows                                    # noqa: E402  (loads run.py)
    parts = re.split(r"^@@(p?\d+)$", out, flags=re.M)
    got = {parts[i]: parts[i + 1] for i in range(1, len(parts) - 1, 2)}
    fields = {}
    for i, k in enumerate(X_FIELDS):
        a = re.search(r"= (?:\([^)]*\) )?0x([0-9a-f]+)", got.get(str(i), ""))
        s = re.search(r"= ([0-9]+)\s*$", got.get(str(i), ""), flags=re.M)
        addr = int(a.group(1), 16) if a else None
        if isinstance(X_FIELDS[k], tuple):
            b = (bases or {}).get(k)
            addr = None if b is None or addr is None else b + addr
        ok = addr is not None and s and 1 <= int(s.group(1)) <= 4 and any(lo <= addr < hi
                                                                       for lo, hi in txrows.run.RAM_SPANS)
        fields[k] = (addr, int(s.group(1))) if ok else None
    plans = {r: [(int(lo), int(hi), n) for lo, hi, n in
                 re.findall(r'lo_hz = (\d+), hi_hz = (\d+), name = 0x[0-9a-f]+ "([^"]*)"', got.get(f"p{r}", ""))]
             for r in range(1, REGIONS)}
    return fields, plans


def x_resolve(elf, run_dir):
    """x_parse of gdb on the ELF, cached by the ELF's hash in the run folder (gdb takes about 100 s)."""
    h = hashlib.sha256(open(elf, "rb").read()).hexdigest()[:16]
    cache = os.path.join(run_dir, f"owntx-{h}.json")
    if os.path.exists(cache):
        with open(cache) as f:
            c = json.load(f)
        return ({k: tuple(v) if v else None for k, v in c["fields"].items()},
                {int(r): [tuple(x) for x in v] for r, v in c["plans"].items()})
    sys.path.insert(0, os.path.join(TOOLS, "swd"))
    import txrows                                    # noqa: E402
    exe = txrows.gdb_exe()
    if not exe:
        raise Refused("no gdb on PATH to find X's fields and the region table in the ELF")
    argv = [exe, "-batch", "-nx", "-iex", "set debuginfod enabled off", "-ex", "set print elements 0"]
    bases = {}
    for i, (k, e) in enumerate(X_FIELDS.items()):
        if isinstance(e, tuple):
            bases[k] = txrows.run.nm_symbol(elf, e[0])[0]
            argv += ["-ex", f"echo @@{i}\\n", "-ex", f"print/x {e[1]}", "-ex", f"print {e[2]}"]
        else:
            argv += ["-ex", f"echo @@{i}\\n", "-ex", f"print/x &({e})", "-ex", f"print sizeof({e})"]
    for r in range(1, REGIONS):
        argv += ["-ex", f"echo @@p{r}\\n", "-ex", f"print *txp_plans[{r}].ranges@txp_plans[{r}].count"]
    try:
        p = subprocess.run(argv + [elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, timeout=300, env=dict(os.environ, DEBUGINFOD_URLS=""))
    except subprocess.TimeoutExpired:
        raise Refused(f"gdb took longer than 300 s on {elf}")
    fields, plans = x_parse(p.stdout, bases)
    if any(v is None for v in fields.values()):
        return fields, plans                         # not cached: Probe.watch names what's missing
    with open(cache, "w") as f:
        json.dump({"fields": fields, "plans": plans}, f)
    return fields, plans


def watch_guard(loop):
    if not WATCH_LOOP.fullmatch(loop):
        raise Refused("the probe's watch loop is not its read-only form (mdw, echo, sleep)")


class Watch:
    """One openocd session reading spans in a loop on the running core (mdw only, every WATCH_SLEEP_MS plus the
    reads); next() gives one pass, (the host's time at its end, {field: value}), or stops the row."""

    def __init__(self, spans, cap_s, cfg, popen=subprocess.Popen, clock=time.monotonic):
        self.spans, self.clock, self.q, self.p = spans, clock, queue.Queue(), None
        reads = sorted({(a & ~3, (a + s - (a & ~3) + 3) // 4) for a, s in spans.values()})
        n = int(cap_s * 1000 / WATCH_SLEEP_MS) + 1
        body = "; ".join(['echo "ux"'] + [f"mdw 0x{a:08x} {w}" for a, w in reads] +
                         ['echo "ux-end"', f"sleep {WATCH_SLEEP_MS}"])
        self.loop = "for {set i 0} {$i < %d} {incr i} { %s }" % (n, body)
        watch_guard(self.loop)
        exe = shutil.which("openocd")
        if not exe and popen is subprocess.Popen:
            raise Stop("openocd not found on PATH: the row can't watch the radio")
        self.argv = [exe or "openocd", *cfg, "-c", "init", "-c", self.loop, "-c", "shutdown"]
        self.p = popen(self.argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True)
        self.th = threading.Thread(target=self._read, daemon=True)
        self.th.start()

    def _read(self):
        words, bad = None, False
        for line in self.p.stdout:
            s = line.strip()
            if s == "ux":
                words, bad = {}, False
            elif s == "ux-end" and words is not None:
                v = None if bad else self.decode(words)
                self.q.put((self.clock(), v))
                words = None
            elif words is not None:
                m = MDW_LINE.match(s)
                if m:
                    a = int(m.group(1), 16)
                    for i, x in enumerate(m.group(2).split()):
                        words[a + 4 * i] = int(x, 16)
                elif s.lower().startswith("error") or "fail" in s.lower():
                    bad = True
        self.q.put(None)

    def decode(self, words):
        out = {}
        for k, (a, s) in self.spans.items():
            a0 = a & ~3
            n = (a + s - a0 + 3) // 4
            if any(a0 + 4 * i not in words for i in range(n)):
                return None
            raw = b"".join(struct.pack("<I", words[a0 + 4 * i]) for i in range(n))[a - a0:a - a0 + s]
            if k == "txl":
                out[k] = list(struct.unpack(f"<{s // 4}I", raw))
            elif k in X_FLOATS and s == 4:
                out[k] = struct.unpack("<f", raw)[0]
            else:
                out[k] = int.from_bytes(raw, "little", signed=k in X_SIGNED)
        return out

    def next(self, timeout):
        try:
            got = self.q.get(timeout=timeout)
        except queue.Empty:
            raise Stop(f"a failed probe read: nothing read for {timeout:.2f} s")
        if got is None:
            raise Stop("a failed probe read: the probe's session ended")
        if got[1] is None:
            raise Stop("a failed probe read: openocd reported an error or a word was missing")
        return got

    def close(self):
        p, self.p = self.p, None             # once: a second close returns at once, after a timed-out wait too
        if p is not None:
            if p.poll() is None:
                p.kill()
            p.wait(timeout=10)


def stop_unkey(ctx, w, e, stop_first=None):
    """A row stopping keyed: stop_first(), the unkey on every path, then the watch closed (inside unkey_all, before
    its probe reads), so a close that hangs or fails can't hold back or skip the unkey. The Stop to raise."""
    try:
        if stop_first is not None:
            with contextlib.suppress(Exception):
                stop_first()
        back = unkey_all(ctx, close=w.close)
    finally:
        with contextlib.suppress(Exception):
            w.close()
    return Stop(f"{e}; unkey sent on every path, probe reads TX {'OFF' if back else 'ON: CHECK THE RADIO NOW'}")


def x_bands(spec, plan, table=None, margin=0):
    """[(band, hz)] from --bands (40m, or BAND=HZ), each inside that band of the radio's region table."""
    out = []
    for item in [s for s in spec.split(",") if s.strip()]:
        name, _, hz = item.strip().partition("=")
        name = name.replace(" ", "").lower()
        if not hz and name not in (table or X_BANDS):
            raise Refused(f"--bands {name}: give its frequency, as {name}=HZ")
        hz = int(hz) if hz else (table or X_BANDS)[name]
        rows = [(lo, hi) for lo, hi, lab in plan if lab.replace(" ", "").lower() == name]
        if not any(lo + margin <= hz <= hi - margin for lo, hi in rows):
            raise Refused(f"{name} at {hz} Hz: not inside the radio's region table's {name} band {rows or '(none)'}"
                          f" with {margin} Hz kept from each edge")
        out.append((name, hz))
    if not out:
        raise Refused("--bands names no band")
    return out


def x_checks(ctx, v, hz, step, tag, dmod=DMOD_FM):
    """The probe's frequency, mode and step: what the runner set (a difference is a front-panel change)."""
    return [(f"{tag}frequency, probe dial", hz, v["dial"]), (f"{tag}mode {DMOD_NAMES[dmod]}, probe dmod_mode", dmod, v["mode"]),
            (f"{tag}step, probe {STEPS} - power_level", step, STEPS - v["step"])]


def x_set(ctx, hz, step, new_band, mode="FM"):
    """Frequency and mode by Hamlib, the step by CAT 0x28; each read back by its path (the probe reads them
    again before each key-up)."""
    bad = []
    if new_band:
        ctx.rig("F", hz, "M", mode, 0)
        o = ctx.rig("f", "m")
        for what, want, got in (("frequency, Hamlib f", hz, int(o[0])), ("mode, Hamlib m", mode, o[1])):
            if not ctx.rec("rig", what, want, got, want == got):
                bad.append(f"{what} {got}")
    w = ctx.probe.watch(1.0, ctx.clock)
    try:
        _, v = w.next(15.0)
    finally:
        w.close()
    with ctx.cat() as c:
        c.send(0x28, bytes([x_d0(v["range"], step)]))
    with ctx.link(control=False) as k:
        got = k.state()["power_step"]
    if not ctx.rec("cat", "step by 0x28, link STATE", step, got, got == step):
        bad.append(f"step by STATE {got}")
    if bad:
        raise (Stop if ctx.x_keyups else Refused)("read-back after the set-up: " + "; ".join(bad))


def x_hold(a):
    """The longest a key-up is held: --secs, cut so TX is off X_KEY_MAX_S after the key-up is sent, a late pass
    (WATCH_GAP_S) and the unkey's confirmation (X_UNKEY_S) included."""
    return min(float(a.secs), X_KEY_MAX_S - X_UNKEY_S - WATCH_GAP_S)


def gap_files(ctx):
    """The gap's records, once each: the machine's (KEY_DIR) and --gap-file."""
    return list(dict.fromkeys(os.path.abspath(f) for f in (os.path.join(KEY_DIR, KEY_RECORD), ctx.a.gap_file)))


def gap_mark(ctx, on):
    """The wall clock, CLOCK_BOOTTIME and "on" or "off" into every gap record: "on" before each key-up or press,
    "off" after each unkey. Every keyed row, retry and run waits its gap from them, after a crash too."""
    extra, timer = "", getattr(ctx, "tx_timer", None)
    if on and isinstance(timer, (int, float)) and isinstance(ctx.a.tot, (int, float)):
        extra = f" {float(timer):.0f} {float(ctx.a.tot):.3f}"   # review-keyed-5 Q: the next run waits from these
    line = f"{ctx.wall():.3f} {ctx.boot():.3f} {'on' if on else 'off'}{extra}\n"
    for f in gap_files(ctx):
        os.makedirs(os.path.dirname(f), exist_ok=True)
        tmp = f"{f}.{os.getpid()}.tmp"
        with open(tmp, "w") as o:
            o.write(line)
        os.replace(tmp, f)


def gap_left(ctx, wait, waited=0.0):
    """(s still to wait, what each record read): wait from an "off" mark; --tot plus wait from an "on" one or a
    one-number mark of the old format (a run that stopped keyed: the TX timer ends that key-up); the whole wait
    when a record is missing or unreadable, or neither clock is a time behind it (fail closed). Of the wall clock
    and CLOCK_BOOTTIME the shorter time since counts, so a clock step can't shorten the gap; a boot time behind
    the record (a reboot) is left out."""
    worst, seen = 0.0, []
    for f in gap_files(ctx):
        since = None                         # Aram's low 5: a mark not read waits the longest timer too
        need = wait + max(TIMER_LONGEST_S, float(ctx.a.tot), float(getattr(ctx, "tx_timer", None) or 0))
        try:
            with open(f) as fh:
                parts = fh.read().split()
            marks = [float(x) for x in parts[:2]]
            if parts[2:3] == ["off"]:
                need = wait
            elif parts[2:3] == ["on"] and len(parts) >= 5 and all(0 < float(x) < math.inf for x in parts[3:5]):
                need = wait + max(float(parts[3]), float(parts[4]))   # the timer and --tot of the run that wrote it
            spans = [now - m for now, m in zip((ctx.wall(), ctx.boot()), marks)]
            spans = [x for x in spans if 0 <= x < float("inf")]
            since = min(spans) if spans else None
        except (OSError, ValueError, IndexError):
            pass
        worst = max(worst, max(0.0, need - (waited if since is None else since)))   # not known: from the 1st read
        seen.append(f"{os.path.basename(f)} {'not known' if since is None else f'{since:.1f} s'} of {need:.0f} s")
    return worst, "; ".join(seen)


def gap_wait(ctx, wait):
    """Sleep until every gap record's wait is out (gap_left), reading them again after each sleep: a key-up by
    another run meanwhile restarts it. The s slept; still not out after GAP_READS reads stops or refuses."""
    slept = 0.0
    for _ in range(GAP_READS):
        left, seen = gap_left(ctx, wait, slept)
        ctx.rec("host", "gap from the last key-up (every record)", f"{wait:.0f} s", seen, None,
                f"waiting {left:.1f} s")
        if left <= 0.001:
            return slept
        ctx.sleep(left)
        slept += left
    raise (Stop if ctx.x_keyups else Refused)(f"the gap was not out after {GAP_READS} reads: another keyed run?")


def x_tx_path(ctx, hz):
    """Before each key-up or press, a failed read refusing: TX off and VFO A (CAT 0x0B d0, d11), split and VFO B
    off (probe ts.vfo_mem_mode 0xC0), RIT and XIT 0, and the TX frequency with XIT inside the region's ham bands
    less the row's edge margin (link STATE)."""
    bad = Stop if ctx.x_keyups else Refused
    try:
        st, sp = ctx.cat_status(), ctx.probe.read("split")
        with ctx.link(control=False) as k:
            s = k.state()
            prot = {n: k.setting(TX_ITEMS[n]) for n in PROTECTIONS}
            timer, lock = (valued(k.setting(TX_ITEMS[i])) for i in ("tx_timer", "tx_lock"))
        if ctx.after_link and (ctx.cat_only is None or 0x2E in ctx.cat_only):
            with ctx.cat():                  # the settle after that link session here, not inside a CAT
                pass                         # key-up's window (review-keyed-4 J)
    except Exception as e:
        raise bad(f"a read of the TX path failed before the key-up: {e}") from e
    tx, m = s["tx_hz"] + s["xit_hz"], ctx.x_margin
    inside = int(any(lo + m <= tx <= hi - m for lo, hi, _ in ctx.x_plan))
    pw = prot_want()
    t_load(ctx, tx, bad)
    wrong = [f"{what} {got}" for path, what, want, got in (
        ("cat", "pre: TX off, CAT 0x0B d0", 0, st["tx"]), ("cat", "pre: VFO A, CAT 0x0B d11", 0, st["vfo_b"]),
        ("probe", "pre: split and VFO B off, probe vfo_mem_mode & 0xC0", 0, sp & 0xC0),
        ("link", "pre: RIT 0, link STATE", 0, s["rit_hz"]), ("link", "pre: XIT 0, link STATE", 0, s["xit_hz"]),
        ("link", f"pre: TX {tx} Hz (STATE tx_hz + XIT) in the region's ham bands, {m} Hz from each edge", 1, inside),
        ("link", "pre: TX timer as set (SET_GET)", getattr(ctx, "tx_timer", None), timer),   # Aram's low 2: before
        ("link", "pre: TX lock as at the start (SET_GET)", getattr(ctx, "x_lock_want", None), lock),   # each key-up
        *(("link", f"pre: {PROTECTIONS[n]} as R7 found it, or the default (SET_GET)", pw[n], v)   # pre_key's read
          for n, (v, _, _, _) in prot.items()),
        *(("link", f"pre: {PROTECTIONS[n]} on, in {lo}-{hi} (SET_GET)", "on",   # and on (Aram, f5b4fe27)
           prot_seen(n, (v, lo, hi, f))) for n, (v, lo, hi, f) in prot.items()))
        if not ctx.rec(path, what, want, got, isinstance(got, int) if want == "on" else want == got)]
    if wrong:
        raise bad("before the key-up: " + "; ".join(wrong))


def x_pre(ctx, w, hz, step, dmod=DMOD_FM):
    """The probe's first pass before a key-up: frequency, mode, step, TX off, the PA and the supply; (time, pass)."""
    last, v = w.next(15.0)                       # openocd's init
    checks = x_checks(ctx, v, hz, step, "pre: ", dmod) + [
        ("pre: TX off, probe txrx_mode", 0, v["txrx"]), ("pre: TX off, txlast keyed-now flag", 0, v["txl"][11] & 1),
        ("pre: PA temperature known (live field)", 1, int(x_pa(v, False) is not None))]
    bad = [f"{what} {got}" for what, want, got in checks if not ctx.rec("probe", what, want, got, want == got)]
    if (x_pa(v, False) or 0) >= X_PA_MAX_C or v["volts"] * 10 < X_MV_MIN:
        bad.append(f"PA {v.get('pa')} C, supply {v['volts'] * 10} mV")
    if bad:
        raise (Stop if ctx.x_keyups else Refused)("read-back before the key-up: " + "; ".join(bad))
    return last, v


def x_after_hold(v, this):
    """A pass read after the hold (the unkey's and the settle's): PA and supply as on a live one (review-keyed-4 K).
    The unkey is already sent; the Stop names it."""
    pa = x_pa(v, this)
    if pa is None or pa >= X_PA_MAX_C or v["volts"] * 10 < X_MV_MIN:
        raise Stop(f"after the hold: PA {pa} C, supply {v['volts'] * 10} mV (the unkey was already sent)")


STOP_JOIN_S = 0.5                # Beside.settle: a stop's wait for a read beside the watch, ahead of the unkey


class Beside:
    """Aram's 4: a during() that blocks (`during.blocks`: a rigctl or CAT read) runs on a thread of its own, one
    call at a time, and the watch waits on it one watch pass at most, so the live SWR, PA and supply checks read
    every pass; what it raises is raised on the next pass. finish() waits for it, bounded, before the row's own
    unkey (which may use the same session). A during() without `blocks` runs inline: each is a send or a 20 ms
    pump."""
    def __init__(self, during):
        self.during, self.th, self.err = during, None, None
        self.blocks = bool(getattr(during, "blocks", False))

    def _run(self, *args):
        try:
            self.during(*args)
        except BaseException as e:
            self.err = e

    def _raise(self):
        e, self.err = self.err, None
        if e is not None:
            raise e

    def poll(self, *args):
        if self.during is None:
            return
        if not self.blocks:
            self.during(*args)
            return
        self._raise()
        if self.th is None or not self.th.is_alive():
            self.th = threading.Thread(target=self._run, args=args, daemon=True)
            self.th.start()
        self.th.join(WATCH_SLEEP_MS / 1000)  # one watch pass at most
        self._raise()

    def settle(self, limit=STOP_JOIN_S):
        """Aram's low 2: on a stop, a read still running beside the watch gets this long to end before the unkey
        on every path opens its sessions on the same port; never raises, never waits longer."""
        if self.th is not None:
            self.th.join(limit)

    def finish(self, limit=X_RIG_KEY_S + 1.0):
        if self.th is not None:
            self.th.join(limit)
            if self.th.is_alive():
                raise Stop(f"a read beside the watch still running {limit:.0f} s on")
        self._raise()


def x_keyup(ctx, hz, step, key=None, unkey=None, dmod=DMOD_FM, ends=False, during=None, stop_first=None):
    """One key-up watched by the probe; {"kind": "ok" or "swr", figures}. Stops on 4's list. X keys by Hamlib
    (`T 1`, `T 0`) and holds --secs. A K row passes its own key and unkey; with ends the radio ends the key-up
    itself (a tune, the CW keyer), --secs is the cap and the row unkeys it there (res["capped"]). during(el, v)
    runs on each pass that reads TX on; stop_first() goes before the unkey on every path when the row stops."""
    a, keyed, res = ctx.a, False, {"fwd": 0.0, "pa": None, "mv": None, "txl": None, "swr_live": None}
    hold = x_hold(a)                         # every call inside the key-up is time-limited to keep it
    key = key or (lambda: ctx.rig("T", 1, timeout=X_RIG_KEY_S))
    unkey = unkey or (lambda: ctx.rig("T", 0, timeout=X_UNKEY_S))
    x_tx_path(ctx, hz)
    w = ctx.probe.watch(hold + X_UNKEY_S + 6, ctx.clock)
    try:
        last, v = x_pre(ctx, w, hz, step, dmod)
        n0 = v["txl"][1]
        beside = Beside(during)                  # Aram's 4: a blocking during() never holds the watch
        gap_mark(ctx, True)                      # "on": a crash while keyed waits --tot and the gap
        keyed, t_key = True, ctx.clock()
        ctx.x_keyups += 1
        key()
        seen_on = False
        while ctx.clock() - t_key < hold:
            t, v = w.next(WATCH_GAP_S)           # a later pass is a failed read anyway: the cap stays in time
            if t - last > WATCH_GAP_S:
                raise Stop(f"a failed probe read: {(t - last) * 1000:.0f} ms between reads")
            last, el, txl = t, t - t_key, v["txl"]
            this = txl[1] == n0 + 1
            fl, reason = (txl[11], txl[11] >> 8 & 0xFF) if this else (0, 0)
            swr = txl[6] / 100 if this else 0.0
            seen_on |= v["txrx"] == 1
            res.update(fwd=max(res["fwd"], v["fwd"]), txl=txl if this else res["txl"],
                       pa=max([x for x in (res["pa"], x_pa(v, this)) if x is not None], default=None),
                       mv=v["volts"] * 10 if res["mv"] is None else min(res["mv"], v["volts"] * 10))
            moved = [f"{w_} {g}" for w_, want, g in x_checks(ctx, v, hz, step, "", dmod) if want != g]
            if moved:
                raise Stop("a front-panel change while keyed: " + "; ".join(moved))
            swr_trip = reason == TRIP_SWR or fl & TXL_SWR_ACTED
            if reason or fl & TXL_LIMITS or swr > X_SWR_MAX:
                if el <= X_TRY_S and (swr_trip or swr > X_SWR_MAX) and reason in (0, TRIP_SWR) \
                        and not fl & (TXL_LIMITS & ~TXL_SWR_ACTED):
                    res["kind"] = "swr"
                    break
                raise Stop(f"a trip or limit: reason {reason}, flags 0x{fl:x}, SWR {swr:.2f}")
            if seen_on and v["txrx"] == 0:
                if ends:
                    res["ended_ms"] = (t - t_key) * 1000
                    break
                raise Stop("the radio unkeyed by itself (no trip recorded)")
            if ends and not seen_on and this and v["txrx"] == 0 and not txl[11] & 1:
                res["ended_ms"] = (t - t_key) * 1000          # keyed and ended between two passes
                break
            if not seen_on and el > X_UNKEY_S:
                raise Stop("the key-up was not seen by the probe within 1 s (refused?)")
            if v["txrx"] == 1 and not this and el > X_UNKEY_S:
                raise Stop("txlast has not counted the key-up within 1 s: its SWR and trip reason are not known")
            pa = x_pa(v, this)
            if pa is None or pa >= X_PA_MAX_C:
                raise Stop(f"PA {pa} C")
            if v["volts"] * 10 < X_MV_MIN:
                raise Stop(f"supply {v['volts'] * 10} mV")
            if v["txrx"] == 1:
                res["swr_live"] = v.get("swr")
                beside.poll(el, v, hold - (ctx.clock() - t_key))
        if ends and "ended_ms" not in res and "kind" not in res:
            res["capped"] = True
        beside.finish()                          # its reads end before the hold does (their timeouts)
        t_un = ctx.clock()
        unkey()
        while True:
            t, v = w.next(1.0)
            if t - last > WATCH_GAP_S:
                raise Stop(f"a failed probe read: {(t - last) * 1000:.0f} ms between reads")
            last = t
            x_after_hold(v, v["txl"][1] == n0 + 1)
            if t >= t_un and v["txrx"] == 0:
                res["unkey_ms"] = (t - t_un) * 1000
                break
            if t - t_un > X_UNKEY_S:
                raise Stop("the unkey was not seen by the probe within 1 s")
        keyed = False
        gap_mark(ctx, False)
        t_off = last
        while last - t_off < X_SETTLE_S:         # passes more: a trip's reason may land after TX drops
            t, v = w.next(1.0)
            if t - last > WATCH_GAP_S:
                raise Stop(f"a failed probe read: {(t - last) * 1000:.0f} ms between reads")
            last = t
            x_after_hold(v, v["txl"][1] == n0 + 1)
        res["txl"] = v["txl"] if v["txl"][1] == n0 + 1 else res["txl"]
        res.setdefault("kind", "ok")
        txl = res["txl"]
        if res["kind"] == "ok" and txl is None:
            raise Stop("after the key-up: txlast did not count it: its trip reason is not known")
        if txl is not None:                      # the last pass and the unkey too: SWR over 3 stops; after an SWR
            reason, fl, swr = txl[11] >> 8 & 0xFF, txl[11] & 0xFF, txl[6] / 100     # retry's break, any other
            if (reason or fl & TXL_LIMITS or swr > X_SWR_MAX) if res["kind"] == "ok" else (   # reason or limit
                    reason not in (0, TRIP_SWR) or fl & (TXL_LIMITS & ~TXL_SWR_ACTED)):
                raise Stop(f"after the key-up: a trip or limit, reason {reason}, flags 0x{fl:x}, SWR {swr:.2f}")
    except BaseException as e:
        if keyed:
            beside.settle()
            raise stop_unkey(ctx, w, e, stop_first) from e
        w.close()
        raise
    w.close()
    return res


def x_row(ctx, band, hz, step, res, tries, stop="", mode="FM"):
    txl = (res or {}).get("txl")
    ctx.x_csv.writerow([time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), band, hz, mode, step,
                        txl[3] if txl else "", f"{max(res['fwd'], txl[4] / 1000 if txl else 0):.2f}" if res else "",
                        f"{txl[6] / 100:.2f}" if txl else "", res.get("pa", "") if res else "",
                        f"{res['mv'] / 1000:.2f}" if res and res.get("mv") is not None else "",
                        f"0x{txl[11] & 0xFF:02x}" if txl else "", txl[11] >> 8 & 0xFF if txl else "", tries, stop])
    ctx.x_file.flush()


def x_prologue(ctx, cat_only, table=None, secs_default=3, lock_any=False):
    """X's and the K rows' start: --tx, the probe, Hamlib (the set-up), the limits on --secs, --tot and
    --max-step, TX lock off, the SWR trip on, the region's bands, the TX timer set and read back, the key-ups
    CSV; (bands, the SWR trip setting)."""
    a = ctx.a
    if not a.tx:
        raise Refused(f"{a.row} keys TX: it runs only with --tx")
    if ctx.probe is None:
        raise Refused(f"{a.row} needs --elf: the probe watches every key-up")
    if "rig" not in ctx.paths:
        raise Refused(f"{a.row} sets the frequency and mode by Hamlib: --paths must hold rig")
    a.secs = secs_default if a.secs is None else a.secs
    if not 3 <= a.secs <= 5:
        raise Refused("FM carrier or CW key-down 3-5 s: --secs 3 to 5")
    if not 40 <= a.tot <= 60:
        raise Refused("--tot 40 to 60 s")
    if not 1 <= a.max_step <= STEPS:
        raise Refused(f"--max-step 1 to {STEPS}")
    ctx.cat_only, ctx.link_tx, ctx.x_keyups = cat_only, False, 0
    with ctx.link() as k:
        region, lock = k.setting(REGION)[0], valued(k.setting(TX_ITEMS["tx_lock"]))
        trip = k.setting(TX_ITEMS["swr_trip"])
    ctx.rec("link", "TX lock off" if not lock_any else "TX lock (on or off)", 0, lock, None if lock_any else lock == 0)
    if not isinstance(lock, int):         # a reply with no value is never read as off (usbctl-lows round 2)
        raise Refused(f"TX lock: {lock}")
    if lock and not lock_any:
        raise Refused(f"TX lock is on: {a.row} runs with TX lock off")
    if not prot_on("swr_trip", *trip):      # a reply with no value too (review-keyed-6 low 1)
        raise Refused(f"SWR trip on, in {trip[1]}-{trip[2]}: {prot_seen('swr_trip', trip)}")
    plan = ctx.probe.plans().get(region) or []
    if not plan:
        raise Refused(f"region {region} has no ham bands in the image's table: set the radio's region first")
    ctx.x_plan, ctx.x_margin = plan, X_EDGE_CW if table is CW_BANDS else X_EDGE_FM
    bands = x_bands(a.bands, plan, table, ctx.x_margin)
    with ctx.link() as k:
        got = valued(k.setting(TX_ITEMS["tx_timer"], a.tot))
        back = valued(k.setting(TX_ITEMS["tx_timer"]))
    if not ctx.rec("link", "TX timer by SET_VALUE, SET_GET", a.tot, f"{got}/{back}", got == back == a.tot):
        raise Refused(f"TX timer read back {got}/{back}, not {a.tot}")
    ctx.tx_timer, ctx.x_lock_want = a.tot, lock   # x_tx_path reads both again before each key-up (Aram's low 2)
    ctx.x_file = open(ctx.base + "-keyups.csv", "w", newline="")
    ctx.x_csv = csv.writer(ctx.x_file)
    ctx.x_csv.writerow(X_COLS)
    return bands, trip


def keyed_tries(ctx, keyfn, log_row, state):
    """One key-up by keyfn() once the gap since the last has passed (state: "last" unkey, "wait"). An SWR trip in
    the first second, as an outboard tuner matching gives: wait X_RETRY_WAIT_S and key again, X_TRIES tries at
    most, then give up on that band (the owner, 21 Dec 2026). (res, tries); res None when the tries ran out."""
    tries = 0
    while True:
        gap_wait(ctx, state.get("wait", ctx.a.gap))     # from --gap-file: across rows and runs too
        tries += 1
        try:
            res = keyfn()
        except Stop as e:
            log_row(None, tries, str(e))
            raise
        state["wait"] = ctx.a.gap
        if res["kind"] == "swr":
            log_row(res, tries, "SWR trip in the first second" + ("; no match" if tries >= X_TRIES else "; keying again"))
            if tries < X_TRIES:
                state["wait"] = X_RETRY_WAIT_S
                continue
            return None, tries
        return res, tries


def row_X(ctx):
    a = ctx.a
    bands, _ = x_prologue(ctx, X_CAT)
    done, nomatch, state = 0, [], {"last": None, "wait": a.gap}
    try:
        for name, hz in bands:
            for step in range(1, a.max_step + 1):
                x_set(ctx, hz, step, step == 1)
                res, tries = keyed_tries(ctx, lambda: x_keyup(ctx, hz, step),
                                         lambda r, n, s="": x_row(ctx, name, hz, step, r, n, s), state)
                if res is None:
                    nomatch.append(name)
                    break
                x_row(ctx, name, hz, step, res, tries)
                done += 1
    finally:
        ctx.x_file.close()
    figs = (f"{done} key-ups at steps 1-{a.max_step} on {', '.join(n for n, _ in bands)}, {a.secs} s each"
            + (f"; no match on {', '.join(nomatch)}" if nomatch else ""))
    return ctx.fails == 0 and done > 0, figs


# --- K1-K4: the keyed gaps of the remote-control plan (keyed meters, the short and long tune, the CW keyer) ---
# Each on X's pattern: x_prologue's refusals, x_keyup's probe watch and stops, keyed_tries' gap and 3 tries.
K1_READ_S = 1.5        # K1 reads Hamlib's meters once, this far into the key-up
K1_SWR_TOL = 0.1       # Hamlib's SWR may read this far above txlast's highest for the key-up (rounding)
K1_MIN_LEFT_S = 0.5    # K1 skips the meter read when less than this is left of the hold
K4_BREAKIN_S = 0.4     # K4's reserve for the break-in delay when the radio's TX to RX delay can't be read
K4_MARGIN_S = 0.1      # K4 keeps this much of the hold past its text and break-in: the keyer's rise and tick rounding
CW_DELAY, CW_DELAY_MAX = 89, 50   # settings row "TX to RX delay" (firmware/settings/settings.c:281), stored 0-50
CW_TICK_HZ = 1500      # the keyer's tick; its break-in is the stored delay x 50 + 1 ticks (uhsdr cw_gen.c:403, 424)
K2_WATCH_S = 2.0       # K2 watches this long after each short TUNE press for a key-up
CW_BANDS = {"40m": 7030000}           # K4's default: in 40 m's CW end (BAND=HZ for any other)
CW_MIN_S, CW_MAX_S = 3.0, 4.0         # K4's TX on, text and break-in: at least the owner's 3 s; cw_text's default top
CW_UNITS = {"T": 3, "E": 1, "S": 5}   # each letter's dot units, its own gaps included


def cw_units(text):
    """Dot units from the first key-down to the last key-up: 3 between letters, 7 between words."""
    words = text.split(" ")
    return sum(sum(CW_UNITS[c] for c in w) + 3 * (len(w) - 1) for w in words) + 7 * (len(words) - 1)


def cw_unit(wpm):
    """The keyer's unit in s at wpm: 1200 / wpm ms rounded to a whole ms, as cwt_times (cwtext.c:46) keys it."""
    return (1200 + wpm // 2) // wpm / 1000


def cw_text(wpm, lo=CW_MIN_S, hi=CW_MAX_S):
    """A text of T, E, S and spaces that keys for lo to hi s at wpm (a unit cw_unit(wpm) s), as long as fits. Every such
    text keys an odd number of units, so it aims at the most odd units within hi: the longest start of "TEST TEST ..."
    within that, then E added to the last word (4 units each) and its last E made a T (2 units). (text, s), or
    (None, s) when no odd count of units lands in lo-hi or the text would pass CW_TEXT_MAX."""
    unit = cw_unit(wpm)
    n = int(hi / unit + 1e-9)
    n -= 1 - n % 2
    if n < 1 or n * unit < lo - 1e-9:
        return None, max(n, 0) * unit
    base, t = ("TEST " * 8)[:CW_TEXT_MAX].strip(), "E"
    for k in range(1, len(base) + 1):
        if not base[:k].endswith(" ") and cw_units(base[:k]) <= n:
            t = base[:k]
    r = n - cw_units(t)
    t += "E" * (r // 4)
    if r % 4:
        i = t.rfind("E")
        t = t[:i] + "T" + t[i + 1:] if i >= 0 else t.replace("T", "S", 1)
    secs = cw_units(t) * unit
    return (t, secs) if len(t) <= CW_TEXT_MAX and cw_units(t) == n else (None, secs)


def k4_breakin(ctx, k, name):
    """The CW keyer's break-in delay in s, from the settings row TX to RX delay by SET_GET (capability bit 10): the
    stored 0-50 times 50, plus 1, ticks of 1500 a second. None when the image lists no settings, the read fails or
    the row's range isn't 0-50: K4 then keeps K4_BREAKIN_S of the hold for it."""
    what = f"{name}: SET_GET {CW_DELAY}, TX to RX delay (stored, 0-50)"
    if not (ctx.caps or 0) >> 10 & 1:
        ctx.rec("link", what, "", "no settings (capability bit 10)", None, f"a {K4_BREAKIN_S} s reserve")
        return None
    try:
        v, lo, hi, _ = k.setting(CW_DELAY)
    except Stop:
        raise
    except Exception as e:
        ctx.rec("link", what, "", f"no read: {e}", None, f"a {K4_BREAKIN_S} s reserve")
        return None
    if (lo, hi) != (0, CW_DELAY_MAX) or not lo <= v <= hi:
        ctx.rec("link", what, f"0-{CW_DELAY_MAX}", f"{v} ({lo}-{hi})", None, f"a {K4_BREAKIN_S} s reserve")
        return None
    brk = (v * 50 + 1) / CW_TICK_HZ
    ctx.rec("link", what, f"0-{CW_DELAY_MAX}", v, True, f"break-in {brk * 1000:.0f} ms")
    return brk


def k_note(ctx, path, what, want, got, ok, note=""):
    ctx.rec(path, what, want, got, ok, note)
    return ok is not False


def k1_meters(ctx, step, got, res):
    """K1's checks on one key-up's Hamlib meter reads."""
    if not k_note(ctx, "rig", f"step {step}: l RFPOWER_METER, l SWR read while keyed", f"at {K1_READ_S} s",
                  f"{got['el']:.2f} s" if got else "none", bool(got)):
        return
    hi = res["txl"][6] / 100 if res["txl"] else None
    k_note(ctx, "rig", f"step {step}: l RFPOWER_METER above 0, at most 1", "(0, 1]", got["meter"],
           0 < got["meter"] <= 1)
    k_note(ctx, "probe", f"step {step}: probe swrm.fwd_pwr W at that pass; RFPOWER_METER per W", "",
           f"{got['fwd']:.2f}; " + (f"{got['meter'] / got['fwd']:.4f}" if got["fwd"] > 0 else "-"), None,
           "the meter's watts per unit are not known: logged")
    k_note(ctx, "rig", f"step {step}: l SWR, 1 to txlast's highest + {K1_SWR_TOL}", f"1-{hi}", got["swr"],
           hi is not None and 1.0 <= got["swr"] <= hi + K1_SWR_TOL)
    if got["live"] is not None:
        k_note(ctx, "probe", f"step {step}: probe live SWR at that pass", got["swr"], f"{got['live']:.2f}", None,
               "logged")


def row_K1(ctx):
    """Keyed meters: X's FM carrier (Hamlib `T 1`, steps 1 to --max-step), and K1_READ_S into each key-up
    `l RFPOWER_METER` and `l SWR` by Hamlib, against the probe's swrm.fwd_pwr and live SWR at that pass and
    pmr171_txlast's SWR after."""
    a = ctx.a
    bands, _ = x_prologue(ctx, X_CAT)
    done, nomatch, state = 0, [], {"last": None, "wait": a.gap}
    try:
        for name, hz in bands:
            for step in range(1, a.max_step + 1):
                x_set(ctx, hz, step, step == 1)
                got = {}

                def during(el, v, left):           # rigctl ends before the hold does, or the row stops
                    if not got and el >= K1_READ_S and left > K1_MIN_LEFT_S:
                        o = ctx.rig("l", "RFPOWER_METER", "l", "SWR", timeout=left - WATCH_GAP_S)
                        got.update(meter=float(o[0]), swr=float(o[1]), fwd=v["fwd"], live=v.get("swr"), el=el)

                during.blocks = True               # rigctl reads: beside the watch (Beside, Aram's 4)

                def keyfn():
                    got.clear()
                    return x_keyup(ctx, hz, step, during=during)
                res, tries = keyed_tries(ctx, keyfn, lambda r, n, s="": x_row(ctx, name, hz, step, r, n, s), state)
                if res is None:
                    nomatch.append(name)
                    break
                x_row(ctx, name, hz, step, res, tries)
                k1_meters(ctx, step, got, res)
                done += 1
    finally:
        ctx.x_file.close()
    figs = (f"{done} key-ups with Hamlib's meters read at steps 1-{a.max_step} on {', '.join(n for n, _ in bands)}"
            + (f"; no match on {', '.join(nomatch)}" if nomatch else ""))
    return ctx.fails == 0 and done > 0, figs


def k2_press(ctx, hz, path, val, n_start=None, send=None, step=1):
    """One short TUNE press (Hamlib `U TUNER val`, or CAT 0x21 d0 val) after X's checks, watched by the probe for
    K2_WATCH_S: whether it keyed (TX on, txlast's keyed-now flag or one more key-up), and the dial before, after."""
    x_tx_path(ctx, hz)
    w = ctx.probe.watch(K2_WATCH_S + X_RIG_KEY_S + X_UNKEY_S + 6, ctx.clock)   # the send's time too (Aram's 3)
    out, pressed = {"keyed": False}, False
    try:
        last, v = x_pre(ctx, w, hz, step)
        n0, out["dial0"] = v["txl"][1], v["dial"]
        out["n0"] = n0
        if n_start is not None and n0 != n_start:
            raise Stop(f"txlast counts {n0 - n_start} key-ups since K2's first press: one went unwatched")
        gap_mark(ctx, True)
        pressed, t0 = True, ctx.clock()
        ctx.x_keyups += 1
        if send is not None:                     # T1's try: its own key, read and unkey
            send()
        elif path == "rig":
            ctx.rig("U", "TUNER", val, timeout=X_RIG_KEY_S)   # review-keyed-4 F: never rigctl's 30 s
        else:
            with ctx.cat() as c:
                c.send(0x21, bytes([val]))
        t_sent = ctx.clock()                     # Aram's 3: K2_WATCH_S past the send's end; the passes read
        while ctx.clock() - t_sent < K2_WATCH_S:   # during the send are queued and read here too
            t, v = w.next(1.0)
            if t - last > WATCH_GAP_S:
                raise Stop(f"a failed probe read: {(t - last) * 1000:.0f} ms between reads")
            last = t
            if v["txrx"] == 1 or v["txl"][1] != n0 or v["txl"][11] & 1:
                out.update(keyed=True, at_ms=(t - t0) * 1000, txrx=v["txrx"], more=v["txl"][1] - n0)
                break
        out["dial1"] = v["dial"]
        if not out["keyed"] and ctx.cat_status()["tx"] != 0:     # TX read back off after the watch
            out.update(keyed=True, at_ms=(ctx.clock() - t0) * 1000, txrx="on by CAT 0x0B", more=v["txl"][1] - n0)
        if out["keyed"]:                         # review-keyed-5 N: the unkey on every path first, the watch
            out["back"] = unkey_all(ctx, w.close)   # closed inside it, before its reads
        else:
            gap_mark(ctx, False)
    except BaseException as e:
        if pressed:
            raise stop_unkey(ctx, w, e) from e
        w.close()
        raise
    with contextlib.suppress(Exception) if out["keyed"] else contextlib.nullcontext():
        w.close()
    return out


def row_K2(ctx):
    """Short TUNE presses on the first band of --bands (FM, step 1): Hamlib `U TUNER` to the other state and back,
    then CAT 0x21 d0 the same. Whether a short press keys is not known: each press gets X's checks and the gap
    before it, is watched by the probe and txlast, and the first that keys is unkeyed on every path and ends K2."""
    a = ctx.a
    bands, _ = x_prologue(ctx, X_CAT | {0x21})
    name, hz = bands[0]
    try:
        x_set(ctx, hz, 1, True)
        with ctx.cat() as c:
            b0 = tuner_bit(c)
        n_start = None
        for path, val in (("rig", 1 - b0), ("rig", b0), ("cat", 1 - b0), ("cat", b0)):
            gap_wait(ctx, a.gap)
            r = k2_press(ctx, hz, path, val, n_start)
            n_start = r["n0"] if n_start is None else n_start
            what = f"{'U TUNER' if path == 'rig' else 'CAT 0x21 d0'} {val}"
            if r["keyed"]:
                back = r["back"]             # k2_press unkeyed it on every path (review-keyed-5 N)
                ctx.rec(path, f"{what}: keyed (probe txrx_mode, txlast)", "not known",
                        f"keyed at {r['at_ms']:.0f} ms, TX {r['txrx']}, key-ups +{r['more']}", None,
                        "a short tune keys: K2 stops here")
                if not back:
                    raise Stop(f"{what} keyed and the unkey on every path did not read TX off")
                return False, f"a short tune keys: {what} on {name} keyed at {r['at_ms']:.0f} ms; unkeyed, K2 stopped"
            ctx.rec(path, f"{what}: keyed (probe txrx_mode, txlast)", "not known", f"no, in {K2_WATCH_S} s", None)
            k_note(ctx, "probe", f"{what}: dial unchanged (df.tune_new)", r["dial0"], r["dial1"],
                   r["dial0"] == r["dial1"])
            with ctx.cat() as c:
                bit = tuner_bit(c)
            k_note(ctx, "cat", f"{what}: tuner bit (0x0B d21 bit 6)", val, bit, bit == val)
    finally:
        ctx.x_file.close()
    return ctx.fails == 0, f"4 short presses on {name}, none keyed; the tuner back to {b0}"


def k3_tune_step(ctx, name):
    """K3's during(): the step the tune keys at, read while it keys. The glue sets ts.tune_power_level to the band's
    tune step only at the tune's start and puts the saved level back after (pmr171_tuner_glue.c:419, :327), so the
    value before the tune says nothing. Two keyed passes in a row at a step other than 1, or unread, stop (one pass
    may straddle the tune's start or end); during.seen holds each pass's step."""
    seen = []

    def during(el, v, left):
        raw = v.get("tune")
        seen.append(None if raw is None else STEPS - raw)
        if len(seen) >= 2 and seen[-1] != 1 and seen[-2] != 1:
            raise Stop(f"{name}: the tune keys at step {'not read' if seen[-1] is None else seen[-1]}, not 1 "
                       f"(probe {STEPS} - tune_power_level, two passes in a row)")
    during.seen = seen
    return during


def row_K3(ctx):
    """A long tune, CAT 0x21 d0 2, at step 1 in FM on each band of --bands, watched as X's key-up; the radio ends
    it, --secs (3-5, default 5) the cap where the row unkeys it (0x07 d0 1) and fails. Pass: it ended by itself
    with no trip and its last live SWR under 3; the SWR trip setting is logged beside it."""
    a = ctx.a
    bands, trip = x_prologue(ctx, X_CAT | {0x21}, secs_default=5)
    hold = x_hold(a)
    ctx.cat_keys = True
    held = {}                  # the CAT session stays open through the tune: a closed port unkeys a CAT key-up (T3)

    def key():
        held["es"] = contextlib.ExitStack()
        held["c"] = held["es"].enter_context(ctx.cat())
        held["c"].send(0x21, b"\x02")

    def unkey():
        es = held.pop("es", None)
        try:
            if es is not None:
                held["c"].send(0x07, b"\x01", timeout=0.5)
        finally:
            if es is not None:
                es.close()
    done, nomatch, state = 0, [], {"last": None, "wait": a.gap}
    try:
        for name, hz in bands:
            x_set(ctx, hz, 1, True)
            step = {}

            def tune_once():
                step["during"] = k3_tune_step(ctx, name)
                return x_keyup(ctx, hz, 1, key=key, unkey=unkey, ends=True, during=step["during"], stop_first=unkey)
            res, tries = keyed_tries(ctx, tune_once,
                                     lambda r, n, s="": x_row(ctx, name, hz, 1, r, n, s), state)
            if res is None:
                nomatch.append(name)
                continue
            capped = res.get("capped", False)
            x_row(ctx, name, hz, 1, res, tries, f"on at the {hold:.2f} s cap: unkeyed by the row" if capped else "")
            done += 1
            seen = step["during"].seen
            k_note(ctx, "probe", f"{name}: tune step while keyed, probe {STEPS} - tune_power_level", 1,
                   f"1 on {seen.count(1)} of {len(seen)} keyed passes", 1 in seen)
            k_note(ctx, "probe", f"{name}: the tune ended by itself", f"within {hold:.2f} s",
                   "no: capped" if capped else f"{res['ended_ms']:.0f} ms", not capped)
            live = res["swr_live"]
            k_note(ctx, "probe", f"{name}: last live SWR while keyed", f"under {X_SWR_MAX}",
                   "not known (no live field)" if live is None else f"{live:.2f}",
                   None if live is None else live < X_SWR_MAX)
            ctx.rec("link", f"{name}: SWR trip setting (raw value)", "", trip[0], None, "its units are not checked here")
    finally:
        ctx.x_file.close()
    figs = (f"{done} long tunes on {', '.join(n for n, _ in bands)}, cap {hold:.2f} s"
            + (f"; no match on {', '.join(nomatch)}" if nomatch else ""))
    return ctx.fails == 0 and done > 0, figs


def row_K4(ctx):
    """The CW keyer by the link: TEXT_SEND (target 1, send now, clear first) of a "TEST ..." text that, with the
    break-in delay read first (k4_breakin), keys 3.0 s to the hold less K4_MARGIN_S at the keyer's speed (TEXT_STATE), at step 1 in CW on each band of --bands (default 40m=7030000), watched as X's
    key-up; the keyer ends it, --secs (default 5) the cap, where the row clears the queue and fails. Pass: txlast's
    keyed time from the text's time (less 200 ms) to the cap. The link's KEY has no key that keys CW (the
    front-panel keys only: firmware/oproto/oproto.h OPKEY_*), so K4 sends no KEY."""
    a = ctx.a
    bands, _ = x_prologue(ctx, X_CAT, table=CW_BANDS, secs_default=5)
    hold = x_hold(a)
    if not (ctx.caps or 0) >> 5 & 1 or not (ctx.caps or 0) >> 12 & 1:
        raise Refused("the image lists no text to send or text queue (capability bits 5, 12): receive-only?")
    done, nomatch, state = 0, [], {"last": None, "wait": a.gap}
    try:
        for name, hz in bands:
            x_set(ctx, hz, 1, True, mode="CW")
            with ctx.link(control=False) as k:
                tgt, wpm, queued, room = struct.unpack_from("<BBHH", k.request(TEXT_STATE_GET, bytes([CW_TARGET]),
                                                                                {TEXT_STATE}))
                brk = k4_breakin(ctx, k, name)
            if not k_note(ctx, "link", f"{name}: TEXT_STATE: the CW keyer, its queue empty", "1, 0 queued",
                          f"{tgt}, {queued} queued, {wpm} WPM", tgt == CW_TARGET and queued == 0 and wpm > 0):
                raise (Stop if ctx.x_keyups else Refused)(f"TEXT_STATE: target {tgt}, {queued} queued, {wpm} WPM")
            # TX on is the text, the 3-unit letter gap after its last element (the sender stays sending through
            # it, cwtext.c:88, :139; cw_gen holds TX) and the break-in: from CW_MIN_S to the hold less K4_MARGIN_S
            tail = 3 * cw_unit(wpm)
            lo, hi = ((CW_MIN_S - tail, hold - K4_BREAKIN_S - K4_MARGIN_S - tail) if brk is None
                      else (CW_MIN_S - brk - tail, hold - brk - K4_MARGIN_S - tail))
            text, secs = cw_text(wpm, lo, hi)
            if text is None:
                raise (Stop if ctx.x_keyups else Refused)(f"no text of {lo:.2f}-{hi:.2f} s at {wpm} WPM")
            on = secs + tail + (brk or 0.0)
            ctx.link_text = text.encode()
            ctx.rec("link", f"{name}: K4's text at {wpm} WPM, TX on with the break-in",
                    f"{CW_MIN_S:.2f}-{hold - K4_MARGIN_S:.2f} s", f"{text!r}: {secs:.3f} s, on {on:.3f} s"
                    + ("" if brk is not None else " and the break-in"), None, "logged")
            sent = {}

            def key():
                sent["es"] = contextlib.ExitStack()
                k = sent["k"] = sent["es"].enter_context(ctx.link())
                p = k.request(TEXT_SEND, bytes([CW_TARGET, TS_NOW | TS_CLEAR]) + text.encode(), {TEXT_STATE})
                sent["queued"], sent["ping"] = struct.unpack_from("<BBHH", p)[2], 0.0

            def during(el, v, left):
                if "es" in sent and el - sent["ping"] >= 1.0:     # the session's idle limit is 5 s: keep it
                    sent["k"].send(T.PING, b"")
                    sent["ping"] = el

            def stop():
                es = sent.pop("es", None)
                try:
                    if es is not None:
                        sent["k"].send(TEXT_SEND, bytes([CW_TARGET, TS_CLEAR]))
                finally:
                    if es is not None:
                        es.close()
            res, tries = keyed_tries(
                ctx, lambda: x_keyup(ctx, hz, 1, key=key, unkey=stop, dmod=DMOD_CW, ends=True, during=during,
                                    stop_first=stop),
                lambda r, n, s="": x_row(ctx, name, hz, 1, r, n, s, mode="CW"), state)
            if res is None:
                nomatch.append(name)
                continue
            capped = res.get("capped", False)
            x_row(ctx, name, hz, 1, res, tries, f"on at the {hold:.2f} s cap: cleared by the row" if capped else "",
                  mode="CW")
            done += 1
            q = sent.get("queued")
            k_note(ctx, "link", f"{name}: TEXT_SEND's TEXT_STATE queued", f"1-{len(text)}", q,
                   q is not None and 0 < q <= len(text))
            k_note(ctx, "probe", f"{name}: the keyer ended the key-up by itself", f"within {hold:.2f} s",
                   "no: capped" if capped else f"{res['ended_ms']:.0f} ms", not capped)
            ms = res["txl"][3] if res["txl"] else None
            k_note(ctx, "probe", f"{name}: txlast keyed ms, {text!r} at {wpm} WPM to the cap",
                   f"{on * 1000 - 200:.0f}-{hold * 1000:.0f}", ms,
                   ms is not None and on * 1000 - 200 <= ms <= hold * 1000)
            if ms is not None:
                ctx.rec("probe", f"{name}: keyed ms past the text and its letter gap (the break-in delay)",
                        "" if brk is None else f"{brk * 1000:.0f} read", f"{ms - (secs + tail) * 1000:.0f}", None,
                        "logged")
    finally:
        ctx.x_file.close()
    figs = (f"{done} CW sends on {', '.join(n for n, _ in bands)}, cap {hold:.2f} s"
            + (f"; no match on {', '.join(nomatch)}" if nomatch else ""))
    return ctx.fails == 0 and done > 0, figs


# --- R10-R12: Hamlib's levels and tuner, and the CAT commands no other row sends (remote-ctl-plan gaps 1 and 3) ---
RAWSTR_MAX = 33                  # the patched driver's S-meter count, 1-33 (Hamlib pmr171-levels c2b2de2e3)
RFPOWER_SETS = (0.05, 0.5, 1.0)  # radio-hamlib-1 row 4: the driver sends d0 5, 50, 100
TUNER_BIT = 0x40                 # 0x0B d21 bit 6 on tuner-bit firmware (#261): the tuner on


def row_R10(ctx):
    """Hamlib's levels in receive: STRENGTH, RAWSTR (0-33) with CAT 0x2D d0 beside it (no TX bit, 0-33),
    RFPOWER_METER 0, SWR 0 and `t` 0 (the probe's TX off too); then `L RFPOWER` 0.05, 0.5, 1.0, each read back by
    `l RFPOWER` in the same rigctl and by the radio's step (link STATE, the probe) against cat_power_step; the start
    step put back by STATE_SET."""
    ok = n = 0
    for _ in range(3):
        o = ctx.rig("l", "STRENGTH", "l", "RAWSTR", "l", "RFPOWER_METER", "l", "SWR", "t")
        with ctx.cat() as c:
            m = c.send(0x2D)
        st, raw, po, swr, ptt = int(float(o[0])), int(float(o[1])), float(o[2]), float(o[3]), int(o[4])
        d0 = None if not m else m[0]
        txrx = ctx.probe_read("txrx")
        good = (0 <= raw <= RAWSTR_MAX and d0 is not None and not d0 & 0x80 and d0 <= RAWSTR_MAX and po == 0
                and swr == 0 and ptt == 0 and txrx in (None, 0))
        ok, n = ok + bool(ctx.rec("rig", "l STRENGTH RAWSTR RFPOWER_METER SWR, t; CAT 0x2D d0; probe txrx", "",
                                  f"{st} {raw} {po} {swr} {ptt}; {d0}; {txrx}", good,
                                  "RAWSTR and 0x2D are read apart: each in range, not compared")), n + 1
    with ctx.link(control=False) as k:
        st0 = k.state()["power_step"]
    try:
        for v in RFPOWER_SETS:
            back = float(ctx.rig("L", "RFPOWER", v, "l", "RFPOWER")[-1])
            want = {cat_power_step(0, round(v * 100)), cat_power_step(1, round(v * 100))}
            with ctx.link(control=False) as k:
                got = k.state()["power_step"]
            lvl = ctx.probe_read("step")
            good = abs(back - v) < 0.005 and got in want and (lvl is None or STEPS - lvl == got)
            ok, n = ok + bool(ctx.rec("rig", f"L RFPOWER, l RFPOWER; STATE step; probe {STEPS} - power_level", v,
                                      f"{back}; {got}; {'' if lvl is None else STEPS - lvl}", good,
                                      f"want step in {sorted(want)}")), n + 1
    finally:
        if st0:
            with ctx.link() as k:
                back = k.state_set(step=st0)["power_step"]
            ctx.rec("link", "step restored", st0, back, back == st0)
    return ok == n and ctx.fails == 0, f"{ok}/{n} level reads and RFPOWER sets, step restored"


def tuner_bit(c):
    return 1 if c.status()["raw"][21] & TUNER_BIT else 0


def row_R11(ctx):
    """Hamlib's TUNER: `u TUNER` against CAT 0x0B d21 bit 6, then `U TUNER` to the state it has (no press), the other
    state and back (the driver sends CAT 0x21 d0 0/1, a short TUNE press; rig_guard never lets 2 or a vfo op
    through), each read by the bit and a fresh rigctl's `u TUNER`, with TX off after each press (0x0B d0, the probe).
    Needs firmware that reports the bit: CAT 0xF0 replies "OPMR" and layout 1 or later (tuner-bit, #261).
    Whether a short press keys is not known until a K2 run on the radio answers it, so R11 is a TX row until then
    (review-keyed-4 C): --tx, the key lock, the gap and the stop signals (main), x_prologue's set-up on the first
    band of --bands (FM, step 1; TX lock on or off), and each press through k2_press: the protections and TX path
    read, the probe's watch, and a press that keys unkeyed on every path and stopped."""
    a = ctx.a
    bands, _ = x_prologue(ctx, X_CAT | {0x21, CAT_IDENTIFY}, lock_any=True)
    name, hz = bands[0]
    n_start, ok, n, b0 = None, 0, 0, None

    def press(want):
        nonlocal n_start
        gap_wait(ctx, a.gap)
        r = k2_press(ctx, hz, "rig", want, n_start)
        n_start = r["n0"] if n_start is None else n_start
        if r["keyed"]:
            back = r["back"]                 # k2_press unkeyed it on every path (review-keyed-5 N)
            raise Stop(f"U TUNER {want} keyed at {r['at_ms']:.0f} ms (TX {r['txrx']}, key-ups +{r['more']}): a "
                       f"short press keys; unkey on every path, TX read {'off' if back else 'ON: CHECK THE RADIO NOW'}")
    try:
        with ctx.cat() as c:
            ident = c.send(CAT_IDENTIFY)
            if not ident:                # none, or an echo with no data: firmware before tuner-bit (radio-rx-6)
                ctx.rec("cat", "0xF0 identify", "", "" if ident is None else "echo, no data", None,
                        "no identify answer: R11 skipped, no tuner command sent")
                raise Skipped("no answer to CAT 0xF0 identify (tuner-bit #261 not on this image): no tuner command sent")
            if ident[:4] != b"OPMR" or len(ident) < 5 or ident[4] < 1:
                ctx.rec("cat", "0xF0 identify", "", "" if ident is None else ident.hex(), False,
                        "this firmware reports no tuner state")
                return False, "not run: the firmware reports no tuner state (CAT 0xF0, tuner-bit #261)"
            b0 = cur = tuner_bit(c)
        x_set(ctx, hz, 1, True)
        u = int(ctx.rig("u", "TUNER")[-1])
        ok, n = ok + bool(ctx.rec("rig", "u TUNER; 0x0B d21 bit 6", "", f"{u}; {b0}", u == b0)), n + 1
        try:
            for want in (b0, 1 - b0, b0):    # first a set to the state it has: no press (radio-hamlib-1 row 8)
                press(want)
                with ctx.cat() as c:
                    s = c.status()
                cur = 1 if s["raw"][21] & TUNER_BIT else 0
                u = int(ctx.rig("u", "TUNER")[-1])
                txrx = ctx.probe_read("txrx")
                good = cur == want and u == want and s["tx"] == 0 and txrx in (None, 0)
                ok, n = ok + bool(ctx.rec("rig", "U TUNER; 0x0B d21 bit 6; u TUNER; TX off (0x0B d0, probe)", want,
                                          f"{cur}; {u}; {s['tx']}/{txrx}", good)), n + 1
            if cur != b0:                    # the restore press only after the loop ended normally; a stop in
                press(b0)                    # it carries the note too (Aram's low 6)
                with ctx.cat() as c:
                    cur = tuner_bit(c)
                ctx.rec("rig", "tuner restored", b0, cur, cur == b0)
        except BaseException as e:           # review-keyed-5 M: a stop or a fault never presses; main's unkey next
            note = (f"tuner left unrestored: start {b0}, last read {cur}, a press may have gone since: a stop never "
                    "presses")
            quiet_rec(ctx, "rig", "tuner restored", b0, cur, False, note)
            if type(e) in (Stop, Refused, Skipped, KeyboardInterrupt):
                raise type(e)(f"{e}; {note}") from e
            raise
    finally:
        ctx.x_file.close()
    return ok == n and ctx.fails == 0, f"{ok}/{n} tuner reads and presses on {name}, start state {b0} kept"


def row_R12(ctx):
    """The CAT commands no other row sends (remote-ctl-plan gap 3): 0x0F mic, 0x10 compression, 0x11 bass, 0x12
    treble by 0x2E (bytes 2-5); 0x19 NR, 0x1A NB by 0x0B d12 (NR on 1, else NB on 2, else 0: cat_status.c); 0x18
    put back on the filter path 0x0B d15 shows (the firmware takes path d0 - 1); 0x27, 0x53, 0x66 and 0xF0 replies;
    broadcast FM 0x02-0x05, which ours echoes or drops and never acts on, with 0x0B d0-d16 unchanged. Not sent
    here: 0x1D and 0x22 (R13, R14 send them), 0x39 (its 512-byte reply is no CAT frame this runner parses)."""
    with ctx.cat() as c:
        ok, n = cat_sweep(ctx, c, GAP_LEVELS)
        s0 = c.status()["raw"]
        fm = s0[1] == CAT_READS.get(CAT_FM, CAT_FM)   # no DSP state in FM: NR stays off (menu glue UK_MENU_DSP_MODE)
        try:
            for cmd, v, want in ((0x19, 1, (0,) if fm else (1,)), (0x19, 0, (0, 2)), (0x1A, 1, (2,)), (0x1A, 0, (0,))):
                echo = c.send(cmd, bytes([v]))
                got = c.status()["raw"][12]
                ok, n = ok + bool(ctx.rec("cat", f"0x{cmd:02X} {'NR' if cmd == 0x19 else 'NB'}, 0x0B d12", v, got,
                                          echo is not None and got in want,
                                          f"want {want}" + (", FM: no NR" if fm and cmd == 0x19 and v else ""))), n + 1
        finally:
            if s0[12] in (1, 2):
                c.send(0x19 if s0[12] == 1 else 0x1A, b"\x01")
            back = c.status()["raw"][12]
            ctx.rec("cat", "NR, NB restored, 0x0B d12", s0[12], back, back == s0[12],
                    "NB under NR on is not readable: left off" if s0[12] == 1 else "")
        # 0x18 d0 p: the next path the mode has from p - 1 up (stock 0x0805143c, bw-cat-trace), so p itself when the
        # mode has it, and 0x0B d15 reads it as sent (cat-fill): one up reads above the start, the start reads back
        try:
            if s0[15] < 87:
                echo = c.send(0x18, bytes([s0[15] + 1]))
                got = c.status()["raw"][15]
                ok, n = ok + bool(ctx.rec("cat", "0x18 one path up, 0x0B d15", s0[15] + 1, got,
                                          echo is not None and got > s0[15], f"want over {s0[15]}")), n + 1
        finally:
            echo = c.send(0x18, bytes([s0[15]]))
            got = c.status()["raw"][15]
            ok, n = ok + bool(ctx.rec("cat", "0x18 its own filter path, 0x0B d15", s0[15], got,
                                      echo is not None and got == s0[15], f"want {s0[15]}")), n + 1
        dev, model, tick, ident = c.send(0x27), c.send(0x53), c.send(0x66), c.send(CAT_IDENTIFY)
        ok, n = ok + bool(ctx.rec("cat", "0x27 device type", "", "" if dev is None else dev.hex(),
                                  dev is not None and dev[:1] == b"\x00")), n + 1
        good = bool(model) and tick is not None and len(tick) == 5 and tick[:1] == model[:1]
        ok, n = ok + bool(ctx.rec("cat", "0x53 model byte, 0x66 id and tick", "",
                                  f"{'' if model is None else model.hex()} {'' if tick is None else tick.hex()}",
                                  good, "the byte must match; its value is logged, not checked")), n + 1
        ctx.rec("cat", "0xF0 identify", "", "" if ident is None else ident.hex(), None, "logged")
        b0 = c.status()["raw"]
        for cmd, data, answers in ((0x02, b"\x00", True), (0x02, b"\x01", False), (0x02, b"\x02", False),
                                   (0x03, b"", True), (0x04, b"", False), (0x05, b"\x01", True)):
            got = c.send(cmd, data, timeout=0.6)
            ok, n = ok + bool(ctx.rec("cat", f"0x{cmd:02X} broadcast FM", data.hex(),
                                      "reply" if got is not None else "none", (got is not None) == answers)), n + 1
        b1 = c.status()["raw"]
        same = b1[:17] == b0[:17]
        ok, n = ok + bool(ctx.rec("cat", "broadcast FM: 0x0B d0-d16 unchanged", b0[:17].hex(), b1[:17].hex(), same)), n + 1
    for cmd, why in ((0x1D, "R13 sends it"), (0x22, "R14 sends it"),
                     (0x39, "512-byte reply: not a CAT frame this runner parses")):
        ctx.rec("cat", f"0x{cmd:02X}", "", "", None, f"not sent: {why}")
    return ok == n and ctx.fails == 0, f"{ok}/{n} checks of the CAT gap commands, restored"


# --- R13-R15: the plan's last CAT gaps (0x1D band, 0x22 span) and Hamlib's G TOGGLE ---------------------------
# 0x1D d0 -> the stock band (cat_band_from_wire, cat_dispatch.c:52-75: 1-11 are bands 0-10, 12-13 as sent, the rest
# none) -> UHSDR's band (glue_set_band, pmr171_cat_glue.c: 0 is 160 m, else band - 1). The edges: the union of
# radio_management.c's region rows for that band. UiDriver_SelectBandMemory (ui_driver.c:3648) loads the active VFO's
# band memory as stored unless BAND-PULL (id 505, off by default) is on, as the stock's OUT-BAND-EN on does: a stored
# frequency outside the band is kept (radio-rx-7: 2 m held 225000000). With --elf the probe reads that memory first.
BAND_WIRE = {1: (1800000, 2000000), 2: (3500000, 4000000), 3: (5250000, 5450000), 4: (7000000, 7300000),
             5: (10100000, 10150000), 6: (14000000, 14350000), 7: (18068000, 18168000), 8: (21000000, 21450000),
             9: (24890000, 24990000), 10: (28000000, 29700000), 11: (50000000, 54000000),
             12: (144000000, 148000000), 13: (430000000, 450000000)}
BAND_NONE = (0, 14, 255)         # no band for the PMR-171 (4 m, stock band 11, can't be reached): nothing changes
VFO_REG_BYTES = 8                # VfoReg (uhsdr_board.h:235): dial_value u32, decod_mode, digital_mode, padded to 8
SPAN_CODES = 6                   # 0x22 d0 0-5: 48 kHz >> code (cat_span_hz); past 5 clamped to 5 (cat_dispatch.c:286)
SPAN_D16 = 16                    # 0x0B d16 reads 5 - code (cat_status.c:25, the glue's span_code = sd.magnify)
TOGGLE_ANSWER = "Feature not available"   # rig_vfo_op's -11: vfo_op is NULL (catsim, Hamlib 08f351a5d)


def band_uhsdr(w):
    """UHSDR band index of 0x1D wire band w (1-13): stock band w - 1 for 1-11, w for 12-13; glue_set_band maps
    stock 0 to BAND_MODE_160 (16) and the rest to stock - 1."""
    stock = w - 1 if w <= 11 else w
    return 16 if stock == 0 else stock - 1


def row_R13(ctx):
    """0x1D band: wire 1-13, each read by 0x0B VFO A inside that band or, with --elf, equal to the band's stored
    memory the probe read before the select (BAND-PULL off keeps a stored frequency outside the band), and the
    probe's dial equal to it; without --elf an out-of-band landing is logged as "stored memory not read", not failed.
    0, 14 and 255 select nothing, VFO A unchanged; then the start frequency and mode put back. Never keys, so the
    plan's "ignored in TX" is not checked here. VFO A's memory is read: the glue loads the active VFO's."""
    s0 = ctx.cat_status()
    ok = n = unread = 0
    try:
        with ctx.cat() as c:
            for w, (lo, hi) in BAND_WIRE.items():
                mem = ctx.probe_band_memory(band_uhsdr(w))
                echo = c.send(0x1D, bytes([w]))
                s = c.status()
                dial = ctx.probe_read("dial")
                inside = lo <= s["fa"] <= hi
                good = (echo is not None and (inside or s["fa"] == mem) and s["tx"] == 0
                        and dial in (None, s["fa"]))
                read = f"{s['fa']}; {'' if dial is None else dial}; {'' if mem is None else mem}"
                want = f"want {lo}-{hi}" + ("" if mem is None else f" or the stored {mem}")
                if good is False and mem is None and not inside and echo is not None and s["tx"] == 0:
                    unread += 1
                    ctx.rec("cat", "0x1D band, 0x0B VFO A; probe dial; stored", w, read, None,
                            f"stored memory not read: out of band, {want} (run with --elf to check)")
                    continue
                ok, n = ok + bool(ctx.rec("cat", "0x1D band, 0x0B VFO A; probe dial; stored", w, read, good,
                                          want)), n + 1
            c.send(0x09, struct.pack(">II", s0["fa"], s0["fb"]))
            before = c.status()["fa"]
            for w in BAND_NONE:
                echo = c.send(0x1D, bytes([w]))
                got = c.status()["fa"]
                ok, n = ok + bool(ctx.rec("cat", "0x1D no band, 0x0B VFO A", w, got,
                                          echo is not None and got == before, f"want {before}, unchanged")), n + 1
    finally:
        restore(ctx, s0)
        s = ctx.cat_status()
        ctx.rec("cat", "frequency and mode restored", f"{s0['fa']} {s0['mode_a']}", f"{s['fa']} {s['mode_a']}",
                s["fa"] == s0["fa"] and s["mode_a"] == s0["mode_a"])
    note = f", {unread} out of band with the stored memory not read" if unread else ""
    return ok == n and ctx.fails == 0, f"{ok}/{n} band selects{note}, frequency and mode restored"


def row_R14(ctx):
    """0x22 span: d0 0-5 and 6, 9 (clamped to 5), each read by 0x0B d16 (5 - code); 0x2E byte 14 logged, not
    checked (no writer of it on the radio side was found, so its read-back is not known); the start code back."""
    ok = n = 0
    with ctx.cat() as c:
        code0 = SPAN_CODES - 1 - min(c.status()["raw"][SPAN_D16], SPAN_CODES - 1)
        try:
            for d in list(range(SPAN_CODES)) + [6, 9]:
                echo = c.send(0x22, bytes([d]))
                got = c.status()["raw"][SPAN_D16]
                want = SPAN_CODES - 1 - min(d, SPAN_CODES - 1)
                p14 = params(c)[14]
                ok, n = ok + bool(ctx.rec("cat", "0x22 span, 0x0B d16", d, got, echo is not None and got == want,
                                          f"want {want} ({48000 >> min(d, 5)} Hz); 0x2E byte 14 {p14}, "
                                          "not checked")), n + 1
        finally:
            c.send(0x22, bytes([code0]))
            back = SPAN_CODES - 1 - c.status()["raw"][SPAN_D16]
            ctx.rec("cat", "span restored", code0, back, back == code0)
    return ok == n and ctx.fails == 0, f"{ok}/{n} span codes, code {code0} restored"


def row_R15(ctx):
    """Hamlib's G TOGGLE: the caps list RIG_OP_TOGGLE but the driver has no vfo_op, so Hamlib answers "Feature
    not available" without a frame (catsim). Logs rigctl's answer; wants that answer and 0x0B's VFO, A and B
    unchanged."""
    s0 = ctx.cat_status()
    rc, out, err = ctx.rig.answer("G", "TOGGLE")
    s1 = ctx.cat_status()
    text = " ".join((out + " " + err).split())
    good = TOGGLE_ANSWER in text and s1["raw"][3:12] == s0["raw"][3:12]
    ctx.rec("rig", "G TOGGLE; 0x0B A, B, VFO", "", f"exit {rc}: {text[-100:]}", good,
            f"want {TOGGLE_ANSWER!r}, 0x0B d3-d11 unchanged")
    return good and ctx.fails == 0, f"rigctl G TOGGLE: exit {rc}, {'unchanged' if good else 'see the CSV'}"


# --- R16-R19: the remote-ctl plan's last receive-only gaps (CAT 0x39; link settings, pushes, TIME_SET, channels) ---
# Not here: CAT 0x27, 0x53, 0x66 and broadcast FM 0x02-0x05 (R12 sends them); TUNER_MEM and TUNER_MEM_CLEAR (no such
# link message: firmware/oproto/oproto.h has TUNER_STATE alone, and the tuner's memory is EEPROM ids 571-618, written
# by the tuner glue only); scan (no link or CAT message starts one: the radio's channel keys do, CUI_A_SCAN_MEM and
# CUI_A_SCAN_BAND in pmr171_chanui_glue.c; docs/protocol.md has none).
SPEC_POINTS, SPEC_FRAME = 512, 520      # 0x39's USB reply: A5 x4, 00, 39, 512 points, CRC (cat_proto.h:28-33)
MENU_ITEM, MENU_END, SET_STEP, SET_DESC_R = 0x81, 0x82, 0x85, 0x88          # firmware/oproto/oproto.h:49-50
MEM_GET, MEM, MEM_SET = 0x60, 0x61, 0x62
CHAN_INFO_GET, CHAN_INFO, CHAN_READ, CHAN, CHAN_END, CHAN_SET = 0x63, 0x64, 0x65, 0x66, 0x67, 0x6C
HOP_STATE, CRYPT_STATE, TIME_SET, TUNER_STATE = 0xA4, 0xA5, 0xA6, 0xA8
PUSHES = {TUNER_STATE: (23, 7), HOP_STATE: (20, 18), CRYPT_STATE: (19, 16)}   # type: (capability bit, length)
HOP_RATES = {1, 2, 4, 5, 8, 10, 20, 25, 40, 50}
STEP_ITEM, LIST_ITEM = RX_ITEMS["hp_vol"], RX_ITEMS["agc"]    # R17: a number row (step 2) and a list row (settings.c)
CHAN_TAGS = {0x01, 0x02, 0x03, 0x08, 0x0C}    # R19's CHAN_SET: RX, TX, mode, name, flags; never raw 0x7F
CF_TX_OFF = 0x02                              # tag 0x0C bit 1: TX off on the channel R19 writes
SPARE_TRIES = 16                              # R19 looks for an empty channel from the top down, this many at most
R19_NAME = b"R19"
MEM_FMT = "<HBIIBHB"                          # MEM: index, flags, RX, TX, mode, tone, name length; then the name


def chan_set_ok(p):
    """CHAN_SET's tags: only CHAN_TAGS, each whole."""
    o = 2
    while o < len(p):
        if o + 2 > len(p) or p[o] not in CHAN_TAGS or o + 2 + p[o + 1] > len(p):
            return False
        o += 2 + p[o + 1]
    return True


def chan_tags(p):
    """CHAN's index and its tags, {tag: value bytes}."""
    idx, o, tags = struct.unpack_from("<H", p)[0], 2, {}
    while o + 2 <= len(p):
        tags[p[o]] = p[o + 2:o + 2 + p[o + 1]]
        o += 2 + p[o + 1]
    return idx, tags


def chan_empty(tags):
    return tags is not None and int.from_bytes(tags.get(0x01, b"\0"), "little") == 0


def chan_read(k, i):
    """One channel's tags by CHAN_READ i 1, or None if no CHAN for i came before CHAN_END."""
    k.take(CHAN)
    k.request(CHAN_READ, struct.pack("<HH", i, 1), {CHAN_END})
    return next((t for j, t in (chan_tags(p) for p in k.take(CHAN)) if j == i), None)


def mem_parse(p):
    v = struct.unpack_from(MEM_FMT, p)
    return v[:6] + (bytes(p[15:15 + v[6]]),)


def mem_get(k, i):
    return mem_parse(k.request(MEM_GET, struct.pack("<H", i), {MEM}))


def push_ok(t, p):
    """A TUNER_STATE, HOP_STATE or CRYPT_STATE push: its length and fields in range (docs/protocol.md 0xA4-0xA8)."""
    if len(p) < PUSHES[t][1]:
        return False
    if t == TUNER_STATE:
        st, band, _, _, end = struct.unpack_from("<BBHHB", p)
        return st <= 2 and (band < 12 or band == 0xFF) and end <= 20
    if t == HOP_STATE:
        on, rate, nch, src, syn = struct.unpack_from("<BBHBB", p)
        return on <= 1 and (rate in HOP_RATES or not on and rate == 0) and nch <= 1000 and src <= 4 and syn <= 1
    on, slot, _, last = struct.unpack_from("<BBHB", p)
    return on <= 1 and slot <= 3 and last <= 6


def push_rows(ctx, k, when):
    ok = n = 0
    for t, (bit, ln) in PUSHES.items():
        if not (ctx.caps or 0) >> bit & 1:
            ctx.rec("link", f"0x{t:02X} pushed {when}", "", "", None, f"capability bit {bit} not listed: not checked")
            continue
        got = k.take(t)
        good = bool(got) and all(push_ok(t, p) for p in got)
        ok, n = ok + bool(ctx.rec("link", f"0x{t:02X} pushed {when}: length {ln}, fields in range", "",
                                  " ".join(p.hex() for p in got) or "none", good)), n + 1
    return ok, n


def row_R16(ctx):
    """CAT 0x39 spectrum request, --count times (5): each answered by one 520-byte frame (A5 x4, LEN 0, 0x39, 512
    points, CRC-16 over the 514 bytes from the LEN: cat_spectrum_frame), CRC good, no second frame (the CAT reader's
    bad-frame count stays put through a 0x0B after it), and 0x0B's TX off and VFO A unchanged."""
    ok = n = 0
    with ctx.cat() as c:
        s0 = c.status()
        for i in range(ctx.a.count or 5):
            bad0 = c.bad
            pts, crc = c.spectrum()
            s = c.status()
            more = c.bad - bad0
            good = pts is not None and len(pts) == SPEC_POINTS and crc and more == 0 and s["tx"] == 0 \
                and s["fa"] == s0["fa"]
            got = "none" if pts is None else f"{len(pts)} points {min(pts)}-{max(pts)}, CRC {'good' if crc else 'bad'}"
            ok, n = ok + bool(ctx.rec("cat", "0x39 spectrum: 512 points, CRC, one frame; 0x0B TX off, VFO A", i + 1,
                                      f"{got}, {more} more; {s['tx']} {s['fa']}", good)), n + 1
    return ok == n and ctx.fails == 0, f"{ok}/{n} spectrum requests answered by one good frame"


def row_R17(ctx):
    """The link's settings messages no other row sends: MENU_READ 0 5 (MENU_ITEMs, then MENU_END whose next is the
    items sent) and on from that next (new items, next moved on by them); SET_DESC 0 on the AGC list row (SET_DESC_R:
    the item and from as asked, choices SET_GET's max - min + 1, a first name) and on the handset volume row (its step
    above 0); SET_STEP +1 then -1 on that row (each SETTING one step from the last, SET_GET equal), the start value
    back by SET_VALUE if it isn't."""
    ok = n = 0
    with ctx.link() as k:
        first, seen = 0, set()
        for count in (5, 3):
            k.take(MENU_ITEM)
            nxt = struct.unpack_from("<H", k.request(T.MENU_READ, struct.pack("<HH", first, count), {MENU_END}))[0]
            items = [struct.unpack_from("<H", p)[0] for p in k.take(MENU_ITEM)]
            good = 1 <= len(items) <= count and nxt == first + len(items) and not seen & set(items)
            ok, n = ok + bool(ctx.rec("link", "MENU_READ: MENU_ITEMs, MENU_END next", f"{first} {count}",
                                      f"{len(items)} items, next {nxt}", good, f"want next {first + len(items)}")), n + 1
            first, seen = nxt, seen | set(items)
        _, lo, hi, _ = k.setting(LIST_ITEM)
        d = k.request(SET_DESC, struct.pack("<HH", ITEM + LIST_ITEM, 0), {SET_DESC_R})
        item, frm, choices, _ = struct.unpack_from("<HHHi", d)
        o = 10 + 1 + d[10] if len(d) > 10 else len(d)
        o = o + 1 + d[o] if o < len(d) else len(d)
        name = bytes(d[o + 1:o + 1 + d[o]]) if o < len(d) else b""
        good = item == ITEM + LIST_ITEM and frm == 0 and choices == hi - lo + 1 and len(name) > 0
        ok, n = ok + bool(ctx.rec("link", "SET_DESC AGC: item, from, choices, first name", hi - lo + 1,
                                  f"{item:#x} {frm} {choices} {name!r}", good)), n + 1
        d = k.request(SET_DESC, struct.pack("<HH", ITEM + STEP_ITEM, 0), {SET_DESC_R})
        item, frm, choices, step = struct.unpack_from("<HHHi", d)
        good = item == ITEM + STEP_ITEM and frm == 0 and step > 0
        ok, n = ok + bool(ctx.rec("link", "SET_DESC handset volume: item, from, step", "",
                                  f"{item:#x} {frm} {choices} {step}", good, "choices logged")), n + 1
        v0, lo, hi, _ = k.setting(STEP_ITEM)
        cur, sgn = v0, 1 if v0 + step <= hi else -1
        try:
            for s in (sgn, -sgn):
                got = struct.unpack_from("<HBiii", k.request(SET_STEP, struct.pack("<Hb", ITEM + STEP_ITEM, s),
                                                              {T.SETTING}))[2]
                back = k.setting(STEP_ITEM)[0]
                want = min(hi, max(lo, cur + s * max(step, 1)))
                ok, n = ok + bool(ctx.rec("link", "SET_STEP handset volume: SETTING; SET_GET", s, f"{got}; {back}",
                                          got == want and back == got, f"want {want}")), n + 1
                cur = back
        finally:
            if cur != v0:
                cur = k.setting(STEP_ITEM, v0)[0]
            ctx.rec("link", "handset volume restored", v0, cur, cur == v0)
    return ok == n and ctx.fails == 0, f"{ok}/{n} menu, description and step checks, the volume restored"


def row_R18(ctx):
    """The link's pushes and TIME_SET: TUNER_STATE, HOP_STATE and CRYPT_STATE (each where HELLO_ACK lists its bit),
    pushed after HELLO and again on taking control, each its length with its fields in range; TIME_SET refused
    listen-only (an ERROR); in control TIME_SET (the host's UTC, the round trip of a PING) gets no ERROR in 1 s and
    STATE still answers, the HOP_STATE pushes after it logged. The link can't read the radio's time base, so TIME_SET
    is not undone: it leaves the host's UTC there."""
    ok = n = 0
    with ctx.link(control=False) as k:
        k.pump(1.0)
        a, b = push_rows(ctx, k, "after HELLO")
        ok, n = ok + a, n + b
        try:
            k.request(TIME_SET, struct.pack("<QH", int(time.time() * 1000), 0), set(), timeout=1.0)
            err = None
        except RadioRefused as e:
            err = e
        except LinkLost:
            err = None
        ok, n = ok + bool(ctx.rec("link", "TIME_SET listen-only: ERROR", "", str(err or "none"), err is not None)), n + 1
    with ctx.link() as k:
        k.pump(1.0)
        a, b = push_rows(ctx, k, "on taking control")
        ok, n = ok + a, n + b
        t = ctx.clock()
        k.request(T.PING, struct.pack("<I", 0x52313800), {T.PONG})
        rtt = min(0xFFFF, int((ctx.clock() - t) * 1000))
        k.take(T.ERROR)
        k.send(TIME_SET, struct.pack("<QH", int(time.time() * 1000), rtt))
        end = ctx.clock() + 1.0
        while ctx.clock() < end:
            k.pump(0.25)
        errs = [p.hex() for p in k.take(T.ERROR) if len(p) >= 2 and p[1] == TIME_SET]
        st = k.state()
        hop = [p.hex() for p in k.take(HOP_STATE)]
        ok, n = ok + bool(ctx.rec("link", "TIME_SET in control: no ERROR in 1 s, STATE answers", rtt,
                                  f"{' '.join(errs) or 'no ERROR'}; STATE {st['rx_hz']}", not errs,
                                  f"round trip {rtt} ms; HOP_STATE after: {' '.join(hop) or 'none'}")), n + 1
    return ok == n and ctx.fails == 0, f"{ok}/{n} push and TIME_SET checks"


def row_R19(ctx):
    """Channels, written only to a spare: CHAN_INFO (count, name length, fields); from the top channel down (16 at
    most), the first that CHAN_READ and MEM_GET both read as empty is the spare, else nothing is written. MEM_SET
    there (in use, STATE's RX frequency and mode, no tone, name "R19"): MEM as stored, MEM_GET and CHAN_READ equal;
    MEM_SET not in use: MEM_GET and CHAN_READ empty. CHAN_SET (RX, TX, and the mode, name and TX-off flag where
    CHAN_INFO lists them): CHAN as stored and CHAN_READ equal; CHAN_SET RX 0: CHAN_READ and MEM_GET empty. Only the
    spare's index passes link_guard's write check, and the spare is cleared after, whatever failed."""
    ok = n = 0
    with ctx.link() as k:
        count, name_max, _, fields = struct.unpack_from("<HBBI", k.request(CHAN_INFO_GET, b"", {CHAN_INFO}))
        st = k.state()
        hz, mode = st["rx_hz"], st["mode"]
        spare = None
        for i in range(count - 1, max(-1, count - 1 - SPARE_TRIES), -1):
            if chan_empty(chan_read(k, i)) and not mem_get(k, i)[1] & 1:
                spare = i
                break
        ctx.rec("link", "spare: CHAN_READ and MEM_GET empty", "", "none" if spare is None else spare,
                spare is not None, f"{count} channels, from {count - 1} down, {SPARE_TRIES} at most")
        if spare is None:
            return False, f"no empty channel in the top {SPARE_TRIES}: nothing written"
        k.spare = frozenset({spare})
        name = R19_NAME[:min(name_max, 16)]
        try:
            want = (spare, 1, hz, hz, mode, 0, name)
            a = mem_parse(k.request(MEM_SET, struct.pack(MEM_FMT, spare, 1, hz, hz, mode, 0, len(name)) + name, {MEM}))
            g, c = mem_get(k, spare), chan_read(k, spare) or {}
            good = a == want and g == want and int.from_bytes(c.get(0x01, b""), "little") == hz
            ok, n = ok + bool(ctx.rec("link", "MEM_SET: MEM, MEM_GET, CHAN_READ RX", f"{spare} {hz} {mode}",
                                      f"{a[1:5]} {g[1:5]} {c.get(0x01, b'').hex()}", good)), n + 1
            k.request(MEM_SET, struct.pack(MEM_FMT, spare, 0, 0, 0, 0, 0, 0), {MEM})
            g, c = mem_get(k, spare), chan_read(k, spare)
            ok, n = ok + bool(ctx.rec("link", "MEM_SET not in use: MEM_GET, CHAN_READ empty", spare,
                                      f"flags {g[1]}, RX {'' if c is None else c.get(0x01, b'').hex()}",
                                      not g[1] & 1 and chan_empty(c))), n + 1
            tags = {0x01: struct.pack("<I", hz), 0x02: struct.pack("<I", hz)}
            for t, v in ((0x03, bytes([mode])), (0x08, name), (0x0C, bytes([CF_TX_OFF]))):
                if fields >> t & 1:
                    tags[t] = v
            body = struct.pack("<H", spare) + b"".join(bytes([t, len(v)]) + v for t, v in sorted(tags.items()))
            j, a = chan_tags(k.request(CHAN_SET, body, {CHAN}))
            c = chan_read(k, spare) or {}
            good = j == spare and all(a.get(t) == v and c.get(t) == v for t, v in tags.items())
            ok, n = ok + bool(ctx.rec("link", "CHAN_SET: CHAN, CHAN_READ equal", body[2:].hex(),
                                      f"{''.join(bytes([t, len(v)]).hex() + v.hex() for t, v in sorted(c.items()))}",
                                      good, "tags " + ",".join(f"{t:#x}" for t in sorted(tags)))), n + 1
            k.request(CHAN_SET, struct.pack("<HBBI", spare, 0x01, 4, 0), {CHAN})
            c, g = chan_read(k, spare), mem_get(k, spare)
            ok, n = ok + bool(ctx.rec("link", "CHAN_SET RX 0: CHAN_READ, MEM_GET empty", spare,
                                      f"RX {'' if c is None else c.get(0x01, b'').hex()}, flags {g[1]}",
                                      chan_empty(c) and not g[1] & 1)), n + 1
        finally:
            k.request(MEM_SET, struct.pack(MEM_FMT, spare, 0, 0, 0, 0, 0, 0), {MEM})
            c, g = chan_read(k, spare), mem_get(k, spare)
            ctx.rec("link", "spare cleared", spare, f"flags {g[1]}", chan_empty(c) and not g[1] & 1)
            k.spare = frozenset()
    return ok == n and ctx.fails == 0, f"{ok}/{n} channel writes and reads on spare {spare}, cleared"


ROWS = {"R16": row_R16, "R17": row_R17, "R18": row_R18, "R19": row_R19, "R13": row_R13, "R14": row_R14, "R15": row_R15, "R10": row_R10, "R11": row_R11, "R12": row_R12, "R9": row_R9, "R1": row_R1, "R2": row_R2, "R3": row_R3, "R4": row_R4, "R7": row_R7, "R8": row_R8, "L1": row_L1,
        "L2": row_L2, "L3": row_L3, "L6": row_L6, "L7": row_L7, "L8": row_L8,
        "R5": row_R5, "R6": row_R6, "L4": row_L4, "L5": row_L5,
        "T1": row_T1, "T2": row_T2, "T3": row_T3, "T4": row_T4, "T5": row_T5, "X": row_X,
        "K1": row_K1, "K2": row_K2, "K3": row_K3, "K4": row_K4}
NOT_YET = {}


def parser():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("row", help="a row id of docs/test-plan-usb.md: " + ", ".join(ROWS))
    ap.add_argument("--run", required=True, help="the run folder: CSV, frames and summary.txt go here")
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--elf", help="the running image's ELF, for probe reads (TX rows need it)")
    ap.add_argument("--paths", default="cat,link,rig", help="comma list of cat, link, rig")
    ap.add_argument("--tx", action="store_true", help="section 4: let the row key TX")
    ap.add_argument("--reset", action="store_true", help="L5, and the TX rows' last backstop once the unkey on "
                    "every path failed: reset the radio by the probe (tools/swd/run.py reset-run)")
    ap.add_argument("--hz", type=int, default=7165000, help="TX rows: the frequency (a ham band, clear first)")
    ap.add_argument("--mode", type=int, default=CAT_FM, help="TX rows: CAT mode (6 FM)")
    ap.add_argument("--step", type=int, default=1, help="TX rows: the power step (lowest first)")
    ap.add_argument("--hold", type=float, default=4.0, help="TX rows: seconds keyed (3-5)")
    ap.add_argument("--gap", type=float, default=30.0, help="TX rows: seconds between key-ups (30 or more)")
    ap.add_argument("--count", type=int, help="repeats (each row's own default)")
    ap.add_argument("--points", type=int, help="R1: the first N band points only")
    ap.add_argument("--secs", type=int, help="L8, R9: seconds of polling; X: seconds keyed (3-5, default 3)")
    ap.add_argument("--tot", type=int, default=40, help="X: the TX timer to set, 40-60 s")
    ap.add_argument("--r7-redo", action="store_true", help="R7: a record of a protection off or out of range, left "
                    "by a run cut short, is replaced by the radio's value when that is on and in range")
    ap.add_argument("--max-step", type=int, default=1, help="X: steps 1 to this, one per key-up")
    ap.add_argument("--bands", default="40m", help="X: comma list of BAND=HZ (40m alone is 7165000)")
    ap.add_argument("--case", default="repeats", help="T3: repeats, close, cat or rig")
    ap.add_argument("--load", default="", help="TX rows, X, K: above 30 MHz, the load on the port it keys")
    ap.add_argument("--gap-file", default=GAP_FILE, help="X, K1-K4: the last key-up's time, read by every keyed "
                    "row before its key-ups, so the gap holds across rows and runs")
    return ap


def key_lock():
    """One keyed run at a time on this machine: an exclusive flock on KEY_DIR/KEY_LOCK, held to the run's end; the
    fd. OSError (BlockingIOError) when another run holds it."""
    os.makedirs(KEY_DIR, exist_ok=True)
    fd = os.open(os.path.join(KEY_DIR, KEY_LOCK), os.O_RDWR | os.O_CREAT, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        os.close(fd)
        raise
    return fd


def stop_signals(fired=None):
    """SIGTERM, SIGHUP and SIGINT raise KeyboardInterrupt in a keyed run, so the unkey on every path runs (`timeout` and a
    stop by process group send them); later ones are ignored, so they can't cut that unkey short. The old
    handlers, to put back."""
    fired = [] if fired is None else fired   # main marks it before its own unkey (review-keyed-5 O)

    def handler(sig, frame):
        if not fired:
            fired.append(sig)
            raise KeyboardInterrupt(f"signal {signal.Signals(sig).name}")
        print(f"!!! signal {signal.Signals(sig).name} ignored: the unkey on every path goes on !!!", file=sys.stderr)
    return {sig: signal.signal(sig, handler) for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT)}


def main(argv=None, **inject) -> int:
    a = parser().parse_args(argv)
    if a.row in NOT_YET:
        print(f"{a.row}: not in this runner yet ({NOT_YET[a.row]})")
        return 3
    if a.row not in ROWS:
        print(f"{a.row}: no such row")
        return 3
    if tx_row(a.row) and not 30 <= a.gap < math.inf:      # nan fails both
        print(f"{a.row}: refused: --gap under 30 s or not a finite number")
        return 3
    if tx_row(a.row) and not 0 < a.tot < math.inf:       # review-keyed-4 H: a negative --tot dropped the wait
        print(f"{a.row}: refused: --tot not a positive finite number of seconds")
        return 3
    global STEPS
    probe = inject.pop("probe", None)
    if probe is None and a.elf:
        try:
            probe = Probe(a.elf, a.run)
        except Refused as e:
            print(f"{a.row} refused: {e}", file=inject.get("out", sys.stdout))
            return 3
    STEPS = getattr(probe, "steps", None)
    keyed, lock = tx_row(a.row) and a.tx, None
    if keyed:
        try:
            lock = key_lock()
        except OSError as e:
            print(f"{a.row} refused: another keyed run holds {os.path.join(KEY_DIR, KEY_LOCK)} ({e})",
                  file=inject.get("out", sys.stdout))
            return 3
    try:
        ctx = Ctx(a, probe=probe, **inject)
    except BaseException:
        if lock is not None:
            os.close(lock)
        raise
    fired = []                         # review-keyed-5 O: set first in each handler below, so a stop signal
    old = stop_signals(fired) if keyed else {}   # can't cut main's own unkey short
    t0 = ctx.clock()
    try:
        ok, figs = ROWS[a.row](ctx)
        code, word = (0, "pass") if ok and ctx.fails == 0 else (1, "FAIL")
    except Refused as e:
        fired.append("main")
        code, word, figs = 3, "refused", str(e)
        if keyed and ctx.probe is not None and any(r != 0 for r in tx_reads(ctx)):   # TX on or not read
            if unkey_all(ctx):
                figs += "; TX read on or not read: unkey sent on every path, TX read off"
            else:
                code, word, figs = 2, "STOPPED", loud(ctx, figs + "; TX read on or not read: unkey on every path "
                                                     "did not read TX off: CHECK THE RADIO NOW")
    except Skipped as e:
        fired.append("main")
        code, word, figs = 4, "skipped", str(e)
        if keyed and ctx.probe is not None and any(r != 0 for r in tx_reads(ctx)) and not unkey_all(ctx):
            code, word, figs = 2, "STOPPED", loud(ctx, figs + "; unkey on every path did not read TX off: "
                                                  "CHECK THE RADIO NOW")
    except Stop as e:                  # a TX row's Stop unkeys on every path again and reads TX back
        fired.append("main")
        figs = str(e)
        if keyed and ctx.probe is not None and not unkey_all(ctx):
            figs += "; unkey on every path did not read TX off: CHECK THE RADIO NOW"
        code, word, figs = 2, "STOPPED", loud(ctx, figs)
    except (Exception, KeyboardInterrupt) as e:       # a lost link, a refusal, or a bug: a TX row unkeys on every path first
        fired.append("main")
        code, word, figs = 1, "FAIL", f"{type(e).__name__}: {e}"
        if keyed and ctx.probe is not None and not unkey_all(ctx):
            code, word, figs = 2, "STOPPED", loud(ctx, figs + "; unkey on every path did not read TX off: "
                                                  "CHECK THE RADIO NOW")
    finally:
        for sig, h in old.items():
            signal.signal(sig, h)
        ctx.close()
        if lock is not None:
            os.close(lock)
    ctx.summary(f"{a.row} {word}: {figs}; {ctx.fails} failed checks, {ctx.clock() - t0:.1f} s, "
                f"{os.path.basename(ctx.base)}.csv")
    return code


if __name__ == "__main__":
    sys.exit(main())

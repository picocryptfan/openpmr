#!/usr/bin/env python3
"""mode_send: sends one mode over the USB link, watches it, keeps the record and puts the radio back.

NOT YET REVIEWED FOR TX: nobody keys a radio with this script until its TX review has passed.

    python3 -I tools/usbctl/mode_send.py MODE --hz HZ --step N [--station FILE]                      a dry run: opens no port
    python3 -I tools/usbctl/mode_send.py MODE --hz HZ --step N --station FILE --run DIR --key --bench   one send, a load on the port
    ... --key --air                                                                                  one send, an antenna on it

MODE: cw, rtty, psk31, ft8, ft4, js8, olivia, sstv, packet. docs/reports/mode-send.md has the bench steps.

What keys the radio is a frame from Sender.key_frames(), let out once each by send_guard() after Sender.may_key() passed.
usbctl.py's own allowlist is not touched: it refuses these frames as before, and every other frame here goes through it.
Exit 0 sent and put back, 1 sent with something off, 2 stopped (the last line says why), 3 refused before any key-up.
A stop leaves KEY_DIR/mode-send.stop: no keyed run starts until a person has looked and deleted it.

--station FILE holds CALL=... and GRID=... lines. They are never printed or written to a record.
"""
from __future__ import annotations

import argparse
import contextlib
import importlib.util
import json
import os
import re
import signal
import struct
import subprocess
import sys
import time
import types

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("mode_send_usbctl", os.path.join(HERE, "usbctl.py"))
uc = importlib.util.module_from_spec(_spec)
sys.modules["mode_send_usbctl"] = uc
_spec.loader.exec_module(uc)
rx, T = uc.rx, uc.T

FT8_STATION, FT8_SEND, FT8_TX, PACKET = 0x95, 0x96, 0x97, 0x98
JS8_SEND, JS8_TX = 0x9E, 0x9F
SSTV_SEND, SSTV_PUT, SSTV_TX = 0xB1, 0xB2, 0xB3
MODE_ITEM = 0x1031               # the "Mode" settings row (docs/protocol.md, SET_VALUE)
MODE_NONE = 20                   # it reads this in a mode not on its list: could not be put back
CAPS = {"text": 1 << 12, "ft8": 1 << 14, "packet": 1 << 15, "js8": 1 << 18, "sstv": 1 << 26}

PA_MAX_C, SUPPLY_MIN_MV, SWR_MAX = 50.0, 11500, 3.0
GAP_S = 30.0                     # between sends, from usbctl's own record of the last key-up
HOT_S, COLD_S = 0.5, 2.0         # nothing read for this long, able to key and not
POLL_S = 0.03
UNKEY_S = 75.0                   # the unkey is tried this long: past the radio's own 60 s TX timer
TIMER_S = 60                     # the radio's TX timer, the backstop; every longest send below is under it
PTT_EVERY_S = 0.2                # the radio unkeys 1 s after the last (OPROTO_PTT_TIMEOUT_MS)
STEP_MAX = 25
TEXT_MAX = 60
SSTV_ROBOT36, SSTV_W, SSTV_ROWS, SSTV_PART = 2, 320, 240, 160
AUDIO_HZ = 1500                  # FT8, FT4 and JS8: the lowest tone

# Bands a send may go out on. 160 m, 60 m (channels), 12 m and everything over 30 MHz are left out.
BANDS = {"80m": (3500000, 4000000), "40m": (7000000, 7300000), "30m": (10100000, 10150000), "20m": (14000000, 14350000),
         "17m": (18068000, 18168000), "15m": (21000000, 21450000), "10m": (28000000, 29700000)}
BENCH_BANDS = {"10m"}            # the station antenna doesn't match it (docs/reports/tx-modes.md): --bench only
_HF = ("80m", "40m", "30m", "20m", "17m", "15m", "10m")


class Mode:
    def __init__(self, row, kind, longest, margin, wide, bands=_HF, ups=1, wait=4.0, quiet=0.4, call=False, slot=0.0, target=0, cap="text"):
        self.row = row           # the Mode row's number
        self.kind = kind         # text, ft8, js8, sstv, packet
        self.longest, self.margin = longest, margin   # s of one key-up (cw: of the whole send), and the margin on it
        self.wide = wide         # Hz each side of the dial that must be in the band
        self.bands, self.ups, self.wait, self.quiet = bands, ups, wait, quiet
        self.call, self.slot, self.target, self.cap = call, slot, target, cap

    @property
    def max_s(self):
        return self.longest + self.margin


# longest: FT8 79 x 160 ms, FT4 105 x 48 ms, JS8 79 x 320 ms (Slow; the radio's own speed is kept), Robot 36 the VIS's
# 910 ms and 240 rows of 150 ms (firmware/sstv/sstv.h), a packet of 60 characters at 1200 baud with its preamble. The text
# modes: chosen here, and a text that would run longer is refused. wide: the sound's 3 kHz on either side, as RTTY and
# PSK31 go out on the side set; narrow FM's 8 kHz.
MODES = {
    "cw": Mode(2, "text", 30.0, 2.0, 1000, ups=12, quiet=1.5, target=1),
    "rtty": Mode(5, "text", 30.0, 2.0, 3000, target=2),
    "psk31": Mode(6, "text", 30.0, 2.0, 3000, target=3),
    "olivia": Mode(13, "text", 45.0, 2.0, 3000, target=4),
    "ft8": Mode(7, "ft8", 12.64, 1.5, 3000, wait=18.0, call=True, slot=15.0, cap="ft8"),
    "ft4": Mode(12, "ft8", 5.04, 1.5, 3000, wait=12.0, call=True, slot=7.5, cap="ft8"),
    "js8": Mode(8, "js8", 25.28, 1.5, 3000, ups=3, wait=35.0, call=True, slot=15.0, cap="js8"),
    "sstv": Mode(18, "sstv", 36.91, 2.5, 3000, cap="sstv"),
    "packet": Mode(17, "packet", 3.0, 1.5, 8000, bands=("10m",), call=True, cap="packet"),
}
# Which program reads which mode, from a --record file; "" where the program has no command for a file. None was run here.
READERS = {
    "cw": ("fldigi, CW", "File, Audio, Playback"), "rtty": ("fldigi, RTTY-45", "File, Audio, Playback"),
    "psk31": ("fldigi, BPSK31", "File, Audio, Playback"), "olivia": ("fldigi, Olivia at the radio's pair", "File, Audio, Playback"),
    "ft8": ("WSJT-X's jt9", "jt9 -8 FILE.wav"), "ft4": ("WSJT-X's jt9", "jt9 -5 FILE.wav"),
    "js8": ("JS8Call", "live only: JS8Call listening to the same sound device"),
    "sstv": ("QSSTV", "Receive, from a sound file"), "packet": ("Dire Wolf's atest", "atest FILE.wav"),
}
MORSE = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/", (
    ".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. --.- .-. ... - ..- ...- .-- -..- -.-- --.. "
    "----- .---- ..--- ...-- ....- ..... -.... --... ---.. ----. -..-.").split()))
# The only frames whose bytes go to the record: none of these can hold a call sign.
LOG_HEX = {T.STATE, T.STATE_GET, T.STATE_SET, T.METERS, T.PTT, T.PTT_STATE, T.SET_GET, T.SET_VALUE, T.SETTING, T.ERROR,
           T.ACCESS, T.CONTROL, T.SUBSCRIBE, uc.TX_STATE, uc.DIAG_GET, uc.DIAG, SSTV_SEND, SSTV_TX}
STOP_FILE = "mode-send.stop"

Refused = uc.Refused


class Stop(Exception):
    """Unkey, stop for good. touched: somebody is at the radio or the USB went: nothing is put back but the TX lock."""

    def __init__(self, why, touched=False, control=True):
        super().__init__(why)
        self.touched, self.control = touched, control


def band_of(hz, wide=0):
    return next((n for n, (lo, hi) in BANDS.items() if lo <= hz - wide and hz + wide <= hi), None)


def read_station(path):
    """(call, grid) from the file named; an error never repeats what the file holds."""
    got = {}
    try:
        with open(path) as f:
            for line in f:
                m = re.match(r"\s*(?:export\s+)?(\w+)\s*=\s*[\"']?([A-Za-z0-9/]*)[\"']?\s*$", line)
                if m:
                    got[m.group(1).upper()] = m.group(2).upper()
    except (OSError, UnicodeDecodeError):
        raise Refused("the station file can't be read") from None
    call = next((got[k] for k in ("CALL", "CALLSIGN", "CALL_SIGN", "MYCALL") if k in got), "")
    grid = next((got[k] for k in ("GRID", "LOCATOR", "MYGRID") if k in got), "")[:4]
    if not re.fullmatch(r"(?=.*[0-9])[A-Z0-9/]{3,11}", call) or not re.fullmatch(r"[A-R]{2}[0-9]{2}", grid):
        raise Refused("the station file has no CALL= and GRID= lines the radio could send")
    return call, grid


def ax25(call, info):
    """A UI frame to the address TEST with no digipeater, without its FCS (PACKET)."""
    if not re.fullmatch(r"[A-Z0-9]{3,6}", call):
        raise Refused("packet needs a call sign of 3 to 6 letters and digits, with no /")
    def addr(c, last):
        return bytes(ord(x) << 1 for x in c.ljust(6)) + bytes([0x60 | last])
    return addr("TEST", 0x80) + addr(call, 1) + b"\x03\xf0" + info


def cw_secs(text, wpm):
    units = 0
    for w in text.split():
        units += 7 - 3 + sum(3 + sum(1 + (3 if c == "-" else 1) for c in MORSE[ch]) - 1 for ch in w)
    return units * 1.2 / wpm


def text_secs(mode, text, wpm=None):
    """How long the text keys at most; None where the radio's own setting decides (Olivia's pair)."""
    return {"cw": lambda: cw_secs(text, wpm), "rtty": lambda: 1.0 + len(text) * 0.33,   # each with a shift
            "psk31": lambda: 2.0 + len(text) * 0.384}.get(mode, lambda: None)()         # 12 bits each at most


def sstv_part(row, x0):
    """160 pixels of the test picture: eight colour bars, a grey ramp in the lowest fifth."""
    bars = (0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000)
    px = []
    for x in range(x0, x0 + SSTV_PART):
        g = x * 255 // (SSTV_W - 1)
        px.append(bars[x * 8 // SSTV_W] if row < SSTV_ROWS * 4 // 5 else (g >> 3) << 11 | (g >> 2) << 5 | g >> 3)
    return struct.pack("<BBHH", 0, SSTV_ROBOT36, row, x0) + struct.pack(f"<{SSTV_PART}H", *px)


STOPS = [(T.PTT, b"\x00"), *((uc.TEXT_SEND, bytes([t, uc.TS_CLEAR])) for t in (1, 2, 3, 4)),
         (FT8_SEND, struct.pack("<BBH", 0, 0, 0)), (JS8_SEND, struct.pack("<BH", 0, 0)), (SSTV_SEND, b"\x00\x00")]


def send_guard(data, granted):
    """The one gate every frame goes through. granted: the exact frames Sender.may_key() let out, (type, payload), each once
    (PTT on: until ungranted). Anything else must be one that can't key: a stop, or a set-up frame below; the rest is
    usbctl's own allowlist with its --tx off, so nothing it would key with passes either."""
    if len(data) < 8 or data[:2] != rx.SYNC or len(data) != (data[2] | data[3] << 8) + 8:
        raise Refused("not a link frame")
    mtype, p = data[4], bytes(data[6:-2])
    if (mtype, p) in granted:
        if mtype != T.PTT:
            granted.remove((mtype, p))
        return mtype
    if (mtype, p) in STOPS:
        return mtype
    if mtype == T.SET_VALUE and len(p) == 6 and struct.unpack("<Hi", p)[0] == MODE_ITEM and 0 <= struct.unpack("<Hi", p)[1] < MODE_NONE:
        return mtype
    if mtype == FT8_STATION and p or mtype == T.FT8_CLOCK and len(p) == 4 or mtype == SSTV_PUT and len(p) == 6 + 2 * SSTV_PART:
        return mtype
    if mtype == uc.TEXT_STATE_GET and p == b"\x01":
        return mtype
    return uc.link_guard(data, tx=False)


class Link(uc.Link):
    """usbctl's link with send_guard in place of its allowlist, and a record that holds no call sign."""

    def __init__(self, port, log, clock):
        super().__init__(port, log, False, clock)
        self.granted = set()

    def _note(self, way, mtype, seq, p):
        self.log.write(json.dumps({"t": round(self.clock() - self.t0, 3), "dir": way, "type": mtype, "seq": seq, "len": len(p),
                                   **({"hex": p.hex()} if mtype in LOG_HEX else {})}) + "\n")

    def send(self, mtype, payload=b""):
        self.seq = (self.seq + 1) & 0xFF
        data = uc.frame(mtype, self.seq, payload)
        send_guard(data, self.granted)
        self._note("out", mtype, self.seq, payload)
        self.port.write(data)
        self.last_out = self.clock()
        return self.seq

    def item(self, item, value=None):
        """A settings row by its own item id: (value, min, max, flags)."""
        p = self.request(T.SET_GET if value is None else T.SET_VALUE,
                         struct.pack("<H", item) if value is None else struct.pack("<Hi", item, value), {T.SETTING})
        got, flags, v, lo, hi = struct.unpack_from("<HBiii", p)
        if got != item or not flags & 1:
            raise Refused(f"settings row 0x{item:04X} gave no number")
        return v, lo, hi, flags


class Sender:
    """One send: set-up, limits, key-up, watch, unkey, put back."""

    def __init__(self, a, station, log, opener=None, clock=time.monotonic, sleep=time.sleep, wall=time.time, boot=None, popen=subprocess.Popen, out=None):
        self.a, self.m, self.station, self.log, self.live = a, MODES[a.mode], station, log, opener is None
        self.opener, self.clock, self.sleep, self.wall = opener or rx.Port, clock, sleep, wall
        self.boot = boot or (lambda: time.clock_gettime(time.CLOCK_BOOTTIME))
        self.popen, self.out, self.k, self.port = popen, out or sys.stdout, None, None
        self.fig = {"mode": a.mode, "hz": a.hz, "step": a.step, "watts": 0.0, "swr": None, "pa_c": None, "supply_v": None,
                    "keyups": 0, "keyed_s": 0.0, "ended": ""}
        self.found, self.own, self.base, self.n0 = {}, {}, None, None
        self.hot = self.keyed_any = False
        self.on_t = self.first_t = self.off_t = self.tstate = self.meters = self.asked = None
        self.w = self.st = None
        self.push = {}                           # the last FT8_TX, JS8_TX, SSTV_TX and first empty TEXT_STATE since the send
        self.rows_t, self.ptt_t, self.rec = {}, None, None
        self.ctx = types.SimpleNamespace(       # what usbctl's gap record reads
            a=argparse.Namespace(gap_file=os.path.join(uc.KEY_DIR, uc.KEY_RECORD), tot=float(TIMER_S), gap=GAP_S, dry=False, row="mode-send"),
            wall=wall, boot=self.boot, clock=clock, sleep=sleep, live=self.live, tx_timer=TIMER_S, x_keyups=0, t_look=None,
            rec=lambda *a, **k: None, out=self.out)

    def say(self, text):
        print(text, file=self.out, flush=True)

    # --- the session and one read ---------------------------------------------------------------------------
    def open(self, control=True):
        self.port = uc.QuickPort(self.opener(self.a.port))
        self.k = Link(self.port, self.log, self.clock)
        self.tstate = self.meters = self.asked = None
        ack = rx.hello(self.k, control=control)
        self.k.request(T.SUBSCRIBE, struct.pack("<BBH", uc.Stream.METERS, 10, 0), {T.SUBSCRIBED})
        return ack

    def close(self):
        if self.k is not None:
            with contextlib.suppress(Exception):
                self.k.send(T.BYE)
        if self.port is not None:
            with contextlib.suppress(Exception):
                self.port.close()
        self.k = self.port = None

    def read(self):
        """The key-up record and STATE asked for and read, the pushes taken; Stop when either doesn't come in time."""
        try:
            if self.asked is not None:
                while self.clock() - self.asked < POLL_S:
                    self.k.pump(max(0.001, POLL_S - (self.clock() - self.asked)))
            t0 = self.asked = self.clock()
            ids, got = (self.k.send(uc.DIAG_GET, b"\x01\x00"), self.k.send(T.STATE_GET)), {}
            end = t0 + (HOT_S if self.hot else COLD_S)
            while True:
                box, self.k.inbox = self.k.inbox, []
                for q in box:
                    self.take(q, ids, got)
                if len(got) == 2:
                    break
                if self.clock() >= end:
                    raise Stop(f"a missed read: nothing for {self.clock() - t0:.2f} s", touched=True)
                self.k.pump(min(0.02, max(0.001, end - self.clock())))
        except (rx.LinkLost, OSError) as e:
            raise Stop(f"the USB link was lost ({type(e).__name__})", touched=True) from e
        except uc.Stop as e:
            raise Stop(str(e)) from e
        except (struct.error, IndexError, rx.RadioRefused) as e:
            raise Stop(f"a failed read: {type(e).__name__}") from e
        self.w, self.st = got["w"], got["st"]

    def take(self, q, ids, got):
        m, seq, p = q
        if m == uc.DIAG and seq == ids[0]:
            got["w"] = uc.txl_words(p)
        elif m == T.STATE and seq == ids[1]:
            got["st"] = uc.parse_state(p)
        elif m == uc.TX_STATE and len(p) >= 24:
            self.tstate = (self.clock(), struct.unpack_from("<HHHhH", p, 8))
        elif m == T.METERS and len(p) >= 10:
            self.meters = (self.clock(), struct.unpack_from("<hHHHh", p))
        elif m == T.ACCESS and p[:1] != b"\x02" and self.base is not None:
            raise Stop("control was taken back at the radio", touched=True, control=False)
        elif not self.hot:
            return
        elif m == T.ERROR and len(p) >= 4 and p[1] in (uc.TEXT_SEND, FT8_SEND, JS8_SEND, PACKET, SSTV_SEND, T.PTT, SSTV_PUT):
            raise Stop(f"the radio refused the send: ERROR {p[0]}, detail {p[3]}")
        elif m == T.PTT_STATE and len(p) >= 3 and not p[0]:
            raise Stop(f"the radio ended or refused TX: {uc.ptt_why(p)}", touched=p[1] in (4, 6))
        elif m == T.SETTING and len(p) >= 7 and self.own.get(struct.unpack_from("<H", p)[0]) != struct.unpack_from("<i", p, 3)[0]:
            raise Stop("a setting was changed at the radio", touched=True)
        elif m in (FT8_TX, JS8_TX) and len(p) >= 4:
            stop = p[2] if m == FT8_TX else p[3]
            self.push[m] = (p[0], stop, p[2] if m == JS8_TX else 0)
            if p[0] == 0 and stop in (4, 5, 10):
                raise Stop("a key, a PTT or another's TX at the radio ended the send", touched=True)
            if p[0] == 0 and stop != 8:
                raise Stop(f"the radio ended the send, reason {stop}")
            if m == JS8_TX and p[2] > self.m.ups:
                raise Stop(f"the message takes {p[2]} frames, more than {self.m.ups}")
        elif m == SSTV_TX and len(p) >= 8:
            self.push[m] = struct.unpack_from("<BBHHH", p)
        elif m == uc.TEXT_STATE and len(p) >= 6 and p[0] == self.m.target:
            _, _, queued, room = struct.unpack_from("<BBHH", p)
            if not queued:
                self.push.setdefault(m, room)

    # --- the limits -------------------------------------------------------------------------------------------
    def check(self):
        """Every limit on the reads just taken. Not keyed: the same PA and supply limits from METERS."""
        t, w, st, m, f = self.clock(), self.w, self.st, self.m, self.fig
        keyed = bool(w[11] & 1 or st["flags"] & 1)
        ups = w[1] - self.n0
        if ups < 0:
            raise Stop("the radio restarted", touched=True)
        same = {k: st[k] for k in ("rx_hz", "tx_hz", "mode", "power_step", "xit_hz")} | {"flags": st["flags"] & ~1}
        if same != self.base:
            raise Stop("changed at the radio: " + ", ".join(k for k in same if same[k] != self.base[k]), touched=True)
        if (keyed or ups) and not self.hot:
            raise Stop("the radio is transmitting and this run did not key it", touched=True)
        if ups > m.ups:
            raise Stop(f"{ups} key-ups, more than this send's {m.ups}", touched=True)
        if keyed and self.on_t is None:
            self.on_t, self.off_t, self.keyed_any = t, None, True
            self.first_t = t if self.first_t is None else self.first_t
        elif not keyed:
            self.off_t = t if self.off_t is None or self.on_t is not None else self.off_t
            self.on_t = None
        pa = mv = None
        if keyed:
            new = self.tstate if self.tstate is not None and self.tstate[0] >= self.on_t - 0.05 else None
            if t - (new[0] if new else self.on_t) > HOT_S:
                raise Stop(f"a missed read: no TX_STATE for over {HOT_S} s while keyed")
            since = self.first_t if a_whole(m) else self.on_t
            f["keyed_s"] = max(f["keyed_s"], round(t - since, 2))
            if t - since > m.max_s or (w[11] & 1 and w[3] > m.max_s * 1000):
                raise Stop(f"keyed longer than this mode's longest send, {m.longest} s and {m.margin} s")
            if new:
                fwd, _, swr, pa10, mv = new[1]
                pa = None if pa10 == -32768 else pa10 / 10
                f["watts"] = max(f["watts"], fwd / 10)
                self.swr(swr / 100)
                over = uc.step_limit().over(self.a.hz, self.a.step, shown_w=fwd / 10)
                if over:
                    raise Stop(over)
                self.temps(pa, mv)
        else:
            seen = self.meters[0] if self.meters is not None else self.t_open
            if t - max(seen, self.off_t) > COLD_S:
                raise Stop(f"a missed read: no METERS for over {COLD_S} s")
            if self.meters is not None and t - seen <= COLD_S:
                _, _, _, mv, pa10 = self.meters[1]
                self.temps(pa10 / 10 if pa10 else None, mv)
        if ups:                                  # the radio's own record of this send
            f["keyups"], reason = ups, w[11] >> 8 & 0xFF
            if reason:
                raise Stop(f"the radio's TX protection tripped, reason {reason}")
            if w[11] & uc.TXL_SWR_BAD:
                raise Stop(uc.SWR_BAD)
            f["watts"] = max(f["watts"], w[4] / 1000)
            self.swr(w[6] / 100)
            over = uc.step_limit().over(self.a.hz, self.a.step, w[4], w[10] >> 16)
            if over:
                raise Stop(over)
            if abs(w[2] - self.a.hz) > m.wide or band_of(w[2], m.wide) is None:
                raise Stop(f"keyed on {w[2]} Hz, not {self.a.hz} Hz")
            low, peak = w[21] & 0xFFFF, w[12] >> 16
            if low and len(w) > 21:
                self.temps(0.0, low * 10)
            if peak != 0x8000:
                self.temps(peak - 0x10000 if peak & 0x8000 else peak, SUPPLY_MIN_MV, supply=False)
        return keyed

    def swr(self, v):
        if v:
            self.fig["swr"] = max(self.fig["swr"] or 0.0, v)
            if not v <= SWR_MAX:
                raise Stop(f"SWR {v:.2f}, over {SWR_MAX}")

    def temps(self, pa, mv, supply=True):
        f = self.fig
        if pa is None or not mv:
            raise Stop("the PA temperature or the supply is not known")
        f["pa_c"] = pa if f["pa_c"] is None else max(f["pa_c"], pa)
        if supply:
            f["supply_v"] = mv / 1000 if f["supply_v"] is None else min(f["supply_v"], mv / 1000)
        if not pa < PA_MAX_C:
            raise Stop(f"PA {pa:.1f} C, the limit is {PA_MAX_C:.0f} C")
        if mv < SUPPLY_MIN_MV:
            raise Stop(f"supply {mv / 1000:.2f} V, under {SUPPLY_MIN_MV / 1000} V")

    def look(self, secs=0.0, until=None):
        """Reads and checks for secs, or until until() is true; whether it was."""
        end = self.clock() + secs
        while True:
            self.read()
            self.check()
            if self.on_t is not None and self.m.kind == "sstv":
                self.feed()
            self.ptt()
            if until is not None and until():
                return True
            if self.clock() >= end:
                return False

    # --- the send ---------------------------------------------------------------------------------------------
    def text(self):
        call = " DE {0} {0}".format(self.station[0]) if self.station else ""
        return (self.a.text or "TEST TEST") .upper() + call

    def key_frames(self):
        """The frames that key this mode, and only this one."""
        m, text = self.m, self.text()
        if m.kind == "text":
            return [(uc.TEXT_SEND, bytes([m.target, uc.TS_NOW | uc.TS_CLEAR]) + text.encode("ascii"))]
        if m.kind == "ft8":                      # action 3: one message, once; a CQ by action 1 would answer callers
            return [(FT8_SEND, struct.pack("<BBH", 3, self.parity, AUDIO_HZ) + "CQ {} {}".format(*self.station).encode())]
        if m.kind == "js8":
            return [(JS8_SEND, struct.pack("<BH", 3, AUDIO_HZ))]
        if m.kind == "packet":
            return [(PACKET, b"\x00\x01" + ax25(self.station[0], (self.a.text or "TEST").encode("ascii")))]
        return [(SSTV_SEND, bytes([1, SSTV_ROBOT36])), (T.PTT, b"\x01")]

    def may_key(self):
        """The limits that hold before a key-up, each on what was just read; then, and only here, the frames are let out."""
        a, m = self.a, self.m
        plan(a, self.station)
        if self.base is None or self.st["tx_hz"] != a.hz or self.st["rx_hz"] != a.hz or self.st["power_step"] != a.step \
                or self.st["flags"] & 7 or self.st["xit_hz"]:
            raise Refused("the radio does not read back the frequency, the step, receive, or split and XIT off")
        if self.meters is None:
            raise Refused("no meter reading before the key-up")
        if uc.gap_left(self.ctx, GAP_S, self.clock() - self.t_gap)[0] > 0.001:
            raise Refused("another run keyed during the set-up: the 30 s gap starts again")
        self.k.granted = set(self.key_frames())

    def feed(self):
        """The rows the radio asks for and the next seven, each again after 0.3 s if it still asks."""
        want = self.push[SSTV_TX][2] if SSTV_TX in self.push else 0
        for row in range(want, min(want + 8, SSTV_ROWS)):
            if self.clock() - self.rows_t.get(row, -1.0) >= 0.3:
                self.rows_t[row] = self.clock()
                for x0 in (0, SSTV_PART):
                    self.k.send(SSTV_PUT, sstv_part(row, x0))

    def ptt(self):
        if self.ptt_t is not None and self.clock() - self.ptt_t >= PTT_EVERY_S:
            self.k.send(T.PTT, b"\x01")
            self.ptt_t = self.clock()

    def ended(self):
        """The send is over: the radio says so in the mode's own message, and has been receiving for the mode's quiet time."""
        if not self.keyed_any or self.on_t is not None or self.clock() - self.off_t < self.m.quiet:
            return False
        if self.m.kind == "ft8":
            return self.push.get(FT8_TX, (1,))[0] == 0
        if self.m.kind == "js8":
            return self.push.get(JS8_TX, (1,))[0] == 0
        return self.m.kind != "text" or uc.TEXT_STATE in self.push

    def slot_wait(self):
        """FT8, FT4 and JS8: to 2.5 s before the next slot, so TX lock is off no longer than it must be."""
        s = self.m.slot
        n = int((self.wall() + 3.5) // s) + 1
        self.parity, self.slot_at = n % 2, n * s
        self.look(max(0.0, n * s - 2.5 - self.wall()))

    def record(self):
        """--record: the sound card beside the send, from the slot's start where the mode has slots."""
        if self.a.record and self.rec is None and (not self.m.slot or self.wall() >= self.slot_at):
            secs = int(self.m.max_s * (self.m.ups if self.m.kind == "js8" else 1)) + 3
            self.fig["sound"] = self.stem + ".wav"
            with contextlib.suppress(OSError):   # no recorder: the send goes on without a sound file
                self.rec = self.popen(["arecord", "-q", "-D", self.a.record, "-f", "S16_LE", "-r", "12000" if self.m.kind in ("ft8", "js8") else "48000",
                                   "-c", "1", "-d", str(secs), self.fig["sound"]], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                      stderr=subprocess.DEVNULL)
            if self.rec is None:
                self.rec, self.fig["sound"] = False, "arecord did not start"
        return False

    def setup(self):
        k, a, m = self.k, self.a, self.m
        self.read()
        if self.w[11] & 1 or self.st["flags"] & 1:
            raise Stop("the radio is transmitting and this run did not key it", touched=True)
        if self.st["flags"] & 6 or self.st["xit_hz"]:
            raise Refused("split, VFO B or XIT is on: turn it off at the radio first")
        want = uc.prot_want()
        for n in uc.PROTECTIONS:                 # the radio's own protections, on and as found or by default
            v, lo, hi, flags = k.setting(uc.TX_ITEMS[n])
            if not uc.prot_on(n, v, lo, hi, flags) or v != want[n]:
                raise Refused(f"{uc.PROTECTIONS[n]} reads {v}, not {want[n]}")
        if k.power_watts() != 0:
            raise Refused("Power in watts is on: the step would not set the power")
        items = {"mode": MODE_ITEM, "tx_timer": uc.ITEM + uc.TX_ITEMS["tx_timer"], "low_power": uc.ITEM + uc.LOW_POWER,
                 "tx_lock": uc.ITEM + uc.TX_ITEMS["tx_lock"]}
        found = {n: k.item(i)[0] for n, i in items.items()}
        found |= {"hz": self.st["rx_hz"], "step": self.st["power_step"]}
        if found["mode"] >= MODE_NONE:
            raise Refused("the radio is in a mode the Mode setting can't put back")
        self.items, self.found = items, found
        self.fig["found"] = found
        self.set_item("tx_lock", 1)              # on for the whole set-up, whatever it was
        self.set_item("tx_timer", TIMER_S)
        self.set_item("low_power", 1)            # the step as set, not the tuner's floor
        self.set_item("mode", m.row)
        k.state_set(hz=a.hz, step=a.step)
        self.sleep(0.3)
        if m.call and m.kind != "packet":
            k.request(FT8_STATION, " ".join(self.station).encode(), {FT8_STATION})
        if m.slot:
            k.request(T.FT8_CLOCK, struct.pack("<I", int(self.wall() * 1000) % rx.DAY_MS), {T.FT8_STATE})
        if a.mode == "cw":
            wpm = k.request(uc.TEXT_STATE_GET, b"\x01", {uc.TEXT_STATE})[1]
            if not wpm or cw_secs(self.text(), wpm) > m.longest:
                raise Refused(f"the text is longer than {m.longest:.0f} s at the keyer's {wpm} words a minute")
        self.read()
        self.n0 = self.w[1]
        self.base = {x: self.st[x] for x in ("rx_hz", "tx_hz", "mode", "power_step", "xit_hz")} | {"flags": self.st["flags"] & ~1}
        self.look(3.0, lambda: self.meters is not None)

    def set_item(self, name, value):
        self.own[self.items[name]] = value
        self.k.item(self.items[name], value)
        got = self.k.item(self.items[name])[0]
        if got != value:
            raise Refused(f"{name} was set to {value} and reads {got}")

    def send(self):
        """TX lock off, the send, its end; the caller unkeys and locks whatever happens here."""
        m = self.m
        if m.slot:
            self.slot_wait()
        self.look(0.0)
        self.may_key()
        uc.gap_mark(self.ctx, True)
        self.hot = True
        self.set_item("tx_lock", 0)
        self.k.inbox.clear()
        self.fig["utc"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(self.wall()))
        if not m.slot:
            self.record()
        for mtype, p in self.key_frames():
            if mtype == T.PTT:
                self.feed()                      # the picture's first rows, before the PTT
                self.look(0.0)
                self.ptt_t = self.clock()
            self.k.send(mtype, p)
        if not self.look(m.wait, lambda: self.record() or self.keyed_any):
            raise Stop(f"the radio did not key in {m.wait:.0f} s")
        if m.kind == "sstv":
            self.look(m.max_s + 1, lambda: self.push.get(SSTV_TX, (2,))[0] >= 3 or self.on_t is None)
            done = self.push.get(SSTV_TX, (0,))[0] == 3
            self.fig["late_rows"] = self.push.get(SSTV_TX, (0,) * 5)[4]
            if not done:
                raise Stop("the picture ended before its last row")
        elif not self.look(m.max_s * m.ups + 35.0 * (m.ups - 1), lambda: self.record() or self.ended()):
            raise Stop("the radio never said the send was over")
        elif m.kind == "text" and self.a.mode != "cw" and self.push[uc.TEXT_STATE] != 0:
            raise Stop("the radio dropped the text")
        self.fig["ended"] = "by itself" if m.kind != "sstv" else "the picture's last row, then our PTT off"

    # --- the way out ------------------------------------------------------------------------------------------
    def unkey(self):
        """Every stop there is, again and again until the record and STATE both read receive twice running. A dead port is
        opened again, without asking for control: a stop needs none."""
        self.ptt_t = None
        if self.k is not None:
            self.k.granted = set()
        end, off = self.clock() + UNKEY_S, 0
        while self.clock() < end:
            try:
                if self.k is None:
                    self.open(control=False)
                for mtype, p in STOPS:
                    self.k.send(mtype, p)
                was, self.hot = self.hot, False          # its pushes and errors no longer matter; a slow answer may come
                base, self.base = self.base, None
                try:
                    self.read()
                finally:
                    self.hot, self.base = was, base
                off = 0 if self.w[11] & 1 or self.st["flags"] & 1 else off + 1
                if off >= 2:
                    return True
            except Exception:                            # noqa: BLE001  whatever fails here, the unkey goes on
                off = 0
                self.close()
                self.sleep(0.2)
        return False

    def lock_on(self, control=True):
        """TX lock on, read back; whether it is."""
        for _ in range(3):
            try:
                self.own[self.items["tx_lock"]] = 1
                if self.k is None:
                    self.open(control=control)
                self.k.item(self.items["tx_lock"], 1)
                if self.k.item(self.items["tx_lock"])[0] == 1:
                    return True
            except rx.RadioRefused as e:
                if e.code != 4 or not control:           # 4: listen-only, after the unkey opened the port again
                    continue
                self.close()
            except Exception:                            # noqa: BLE001
                self.close()
                self.sleep(0.2)
        return False

    def put_back(self):
        """What the set-up changed, as found and read back; TX lock stays on. What did not go back."""
        bad = []
        for n in ("mode", "low_power", "tx_timer"):
            try:
                self.set_item(n, self.found[n])
            except Exception:                            # noqa: BLE001
                bad.append(n)
        try:                                             # after the mode, which may move the dial
            st = self.k.state_set(hz=self.found["hz"], step=self.found["step"])
            self.sleep(0.3)
            st = self.k.state()
            bad += [n for n, v in (("hz", st["rx_hz"]), ("step", st["power_step"])) if v != self.found[n]]
        except Exception:                                # noqa: BLE001
            bad += ["hz", "step"]
        return bad

    def go(self):
        """The whole run: (exit code, the last line)."""
        why, touched, control, code = "", False, True, 0
        try:
            self.t_gap = self.clock()            # a record that can't be read counts from here
            uc.gap_wait(self.ctx, GAP_S)
            ack = self.open()
            self.t_open = self.clock()
            if not ack["caps"] & CAPS[self.m.cap]:
                raise Refused("this image's link has no message that sends this mode")
            self.setup()
            self.send()
        except Stop as e:
            why, touched, control, code = str(e), e.touched, e.control, 2
        except (Refused, rx.Refused, rx.RadioRefused, uc.Stop) as e:
            why, code = str(e), 2 if self.hot else 3
        except (rx.LinkLost, OSError) as e:
            why, touched, code = f"the USB link was lost ({type(e).__name__})", True, 2
        except BaseException as e:                       # noqa: BLE001  a signal or a fault in this script
            why, code = f"the run was ended ({type(e).__name__})", 2
        hold_signals()
        off = lock = True
        if self.hot:
            off = self.unkey()
            self.hot = False
            if off:
                with contextlib.suppress(Exception):
                    uc.gap_mark(self.ctx, False)
            lock = self.lock_on(control)
        elif self.found and not touched:
            lock = self.lock_on(control)
        if self.rec:
            with contextlib.suppress(Exception):
                self.rec.terminate()
                self.rec.wait(3)
        bad = []
        if self.found and not touched and self.k is not None:
            bad = self.put_back()
        elif self.found:
            bad = ["left as they are: frequency, mode, step, TX timer, Low power"]
        self.close()
        if code == 0 and self.w is not None and not self.fig["watts"]:
            bad.append("no forward power was read")
        if code == 0 and bad:
            code = 1
        if not off:
            code = 2
            why += f"; UNKEY NOT CONFIRMED in {UNKEY_S:.0f} s: turn the radio off"
        if not lock:
            code = max(code, 1) if code != 3 else 3
            bad.append("TX LOCK NOT CONFIRMED ON")
        self.fig["ended"] = why or self.fig["ended"]
        self.fig |= {"exit": code, "unkeyed": off, "tx_lock_on": lock, "not_put_back": bad}
        head = {0: "SENT", 1: "SENT, with something off", 2: "STOPPED", 3: "REFUSED"}[code]
        f = self.fig
        return code, (f"{head} {f['mode']} {f['hz']} Hz step {f['step']}: {f['ended']}; {f['keyed_s']} s, {f['watts']:.2f} W, "
                      f"SWR {'not measured' if not f['swr'] else format(f['swr'], '.2f')}, PA {f['pa_c']} C, {f['supply_v']} V"
                      + (f"; {', '.join(bad)}" if bad else ""))


def a_whole(m):
    """CW keys once a word or so with break-in: its longest is the whole send's, not one key-up's."""
    return m.ups > 1 and m.kind == "text"


def plan(a, station):
    """Everything that can be refused without the radio."""
    m = MODES.get(a.mode)
    if m is None:
        raise Refused(f"no mode {a.mode!r} in the table")
    band = band_of(a.hz, m.wide)
    if band is None or band not in m.bands:
        raise Refused(f"{a.hz} Hz with {m.wide} Hz each side is not in a band {a.mode} is sent on here: {', '.join(m.bands)}")
    if not 1 <= a.step <= STEP_MAX:
        raise Refused(f"the step is 1 to {STEP_MAX}")
    if m.max_s >= TIMER_S:
        raise Refused("this mode's longest send is over the TX timer")
    if a.text is not None and (len(a.text) > TEXT_MAX or not re.fullmatch(r"[A-Za-z0-9 /]+", a.text) or not a.text.strip()):
        raise Refused(f"--text takes up to {TEXT_MAX} letters, digits, spaces and /")
    if m.call and station is None:
        raise Refused(f"{a.mode} needs a call sign: --station FILE")
    if a.air and station is None:
        raise Refused("on an antenna every send carries the call sign: --station FILE")
    if a.air and m.kind == "sstv":
        raise Refused("the test picture carries no call sign: sstv is for --bench only")
    if not a.bench and band in BENCH_BANDS and a.key:
        raise Refused(f"{band} is for --bench only")
    text = (a.text or "TEST TEST") + (" DE {0} {0}".format(station[0]) if station else "")
    if m.kind == "text" and a.mode != "cw" and (text_secs(a.mode, text) or 0) > m.longest:
        raise Refused(f"the text may take longer than {m.longest:.0f} s")
    if m.kind == "packet":
        ax25(station[0], b"")
    return band


def on_signal(num, _frame):
    raise KeyboardInterrupt(signal.Signals(num).name)


def hold_signals():
    """From here to the end a second Ctrl-C can't cut the unkey short."""
    with contextlib.suppress(ValueError):                # not the main thread (a test's)
        for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
            signal.signal(s, signal.SIG_IGN)


def parser():
    p = argparse.ArgumentParser(prog="mode_send", description="One mode sent over the USB link. A dry run without --key.")
    p.add_argument("mode", choices=sorted(MODES))
    p.add_argument("--hz", type=int, required=True, help="the dial")
    p.add_argument("--step", type=int, required=True, help=f"the power step, 1 to {STEP_MAX}")
    p.add_argument("--text", help="cw, rtty, psk31, olivia, packet: the text, before the call sign")
    p.add_argument("--station", metavar="FILE", help="a file with CALL= and GRID= lines")
    p.add_argument("--port", default="/dev/ttyACM0")
    p.add_argument("--run", metavar="DIR", help="where the records go")
    p.add_argument("--record", metavar="DEVICE", help="also record this sound device (arecord -L lists them)")
    p.add_argument("--key", action="store_true", help="key the radio")
    w = p.add_mutually_exclusive_group()
    w.add_argument("--bench", action="store_true", help="a load is on the HF port")
    w.add_argument("--air", action="store_true", help="an antenna is on the HF port")
    return p


def main(argv=None, **kw):
    a = parser().parse_args(argv)
    out = kw.get("out") or sys.stdout
    try:
        station = read_station(a.station) if a.station else None
        band = plan(a, station)
        m = MODES[a.mode]
        if not a.key:
            who, how = READERS[a.mode]
            print(f"DRY {a.mode} on {band}, {a.hz} Hz, step {a.step}: Mode row {m.row}, at most {m.max_s:.1f} s keyed"
                  f"{' in each of up to ' + str(m.ups) + ' frames' if m.kind == 'js8' else ''}, call sign "
                  f"{'from the file' if station else 'none'}; read it with {who}: {how}. No port was opened.", file=out)
            return 0
        if not (a.bench or a.air) or not a.run:
            raise Refused("--key needs --run DIR, and --bench or --air: what is on the HF port")
        stop = os.path.join(uc.KEY_DIR, STOP_FILE)
        if os.path.exists(stop):
            raise Refused(f"the last run stopped: look at the radio and its record, then delete {stop}")
    except Refused as e:
        print(f"REFUSED {a.mode}: {e}", file=out)
        return 3
    os.makedirs(a.run, exist_ok=True)
    stem = os.path.join(a.run, f"{a.mode}-{time.strftime('%Y%m%dT%H%M%SZ', time.gmtime())}")
    for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        with contextlib.suppress(ValueError):
            signal.signal(s, on_signal)
    try:
        with rx.RL.hold(f"mode_send {a.mode}"), open(stem + ".frames.jsonl", "w") as log:
            s = Sender(a, station, log, **kw)
            s.stem = stem
            code, line = s.go()
    except rx.RL.Busy as e:
        print(f"REFUSED {a.mode}: {e}", file=out)
        return 3
    with open(stem + ".json", "w") as f:
        json.dump(s.fig, f, indent=1)
    if code == 2:
        uc.live_only(stop, s.ctx)
        os.makedirs(uc.KEY_DIR, exist_ok=True)
        with open(stop, "w") as f:
            f.write(line + "\n")
    print(line, file=out)
    return code


if __name__ == "__main__":
    sys.exit(main())

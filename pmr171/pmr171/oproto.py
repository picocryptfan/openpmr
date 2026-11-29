# SPDX-License-Identifier: GPL-3.0-or-later
"""The open protocol's client codec (docs/protocol.md).

Frames and their CRC, a byte-at-a-time decoder that finds frames again after
garbage, each message's payload both ways, the spectrum reducer, each link's
stream budget and the PTT keep-alive times. It mirrors firmware/oproto; both
test against firmware/oproto/vectors.json.
"""
from __future__ import annotations

import enum
import struct

from .protocol import crc16_ccitt

SYNC = b"\xC3\x5A"
MAJOR, MINOR = 1, 0
HEADER = 6
PAYLOAD_MAX = 1024
FRAME_MAX = PAYLOAD_MAX + HEADER + 2
CLIENT_MIN = 64
NAME_MAX = 32
MEM_NAME_MAX = 16
IDLE_MS = 500
PTT_REPEAT_MS = 250
PTT_TIMEOUT_MS = 1000
SRC_POINTS = 512
POINTS_MIN = 32
RATE_MAX = 30
BT_STREAM_BPS = 8000
SPECTRUM_HEAD = 15
MODE_MAX = 7


class T(enum.IntEnum):
    HELLO = 0x01
    HELLO_ACK = 0x02
    BYE = 0x03
    PING = 0x04
    PONG = 0x05
    ERROR = 0x06
    CONTROL = 0x10
    ACCESS = 0x11
    STATE_GET = 0x20
    STATE = 0x21
    STATE_SET = 0x22
    METERS = 0x23
    SUBSCRIBE = 0x24
    SUBSCRIBED = 0x25
    PTT = 0x30
    PTT_STATE = 0x31
    SPECTRUM = 0x40
    TEXT = 0x50
    TEXT_SEND = 0x51
    MEM_GET = 0x60
    MEM = 0x61
    MEM_SET = 0x62
    LOG_GET = 0x68
    LOG_REC = 0x69
    LOG_END = 0x6A
    LOG_ADD = 0x6B
    AUDIO = 0x70


class Err(enum.IntEnum):
    UNKNOWN_TYPE = 1
    BAD_LENGTH = 2
    BAD_VALUE = 3
    LISTEN_ONLY = 4
    HELLO_FIRST = 5
    VERSION = 6
    BUSY = 7
    WRONG_SIDE = 8
    TX_REFUSED = 9


class Link(enum.IntEnum):
    USB = 0
    BT = 1
    LAN = 2


class Stream(enum.IntEnum):
    STATE = 1
    METERS = 2
    SPECTRUM = 3
    TEXT = 4
    AUDIO = 5


class OprotoError(ValueError):
    def __init__(self, code: int, what: str):
        super().__init__(what)
        self.code = code


# fixed fields (struct format, names), then an optional tail: (name, kind, most, as text)
# kind "n8" / "n16": a count of that size, then that many bytes; "rest": the remainder
_LAYOUT = {
    T.HELLO: ("BBHB", ("major", "minor", "max_payload", "_n"), ("name", "n8", NAME_MAX, True)),
    T.HELLO_ACK: ("BBHBBIB", ("major", "minor", "max_payload", "model", "variant", "caps", "access"), None),
    T.BYE: ("", (), None),
    T.PING: ("I", ("token",), None),
    T.PONG: ("I", ("token",), None),
    T.ERROR: ("BBBB", ("code", "about_type", "about_seq", "detail"), None),
    T.CONTROL: ("B", ("want",), None),
    T.ACCESS: ("BB", ("access", "reason"), None),
    T.STATE_GET: ("", (), None),
    T.STATE: ("IIBBHH", ("rx_hz", "tx_hz", "mode", "flags", "filter_hz", "power_dw"), None),
    T.METERS: ("hHHHh", ("signal_dbm_x10", "fwd_dw", "swr_x100", "battery_mv", "pa_temp_x10"), None),
    T.SUBSCRIBE: ("BBH", ("stream", "rate", "points"), None),
    T.SUBSCRIBED: ("BBH", ("stream", "rate", "points"), None),
    T.PTT: ("B", ("on",), None),
    T.PTT_STATE: ("BBB", ("on", "reason", "txcheck"), None),
    T.SPECTRUM: ("HIIhBH", ("frame", "centre_hz", "span_hz", "floor_dbm_x10", "step_x10", "_n"),
                 ("points", "n16", SRC_POINTS, False)),
    T.TEXT: ("BB", ("source", "flags"), ("text", "rest", None, True)),
    T.TEXT_SEND: ("BB", ("target", "flags"), ("text", "rest", None, True)),
    T.MEM_GET: ("H", ("index",), None),
    T.MEM: ("HBIIBHB", ("index", "flags", "rx_hz", "tx_hz", "mode", "tone_dhz", "_n"),
            ("name", "n8", MEM_NAME_MAX, True)),
    T.MEM_SET: ("HBIIBHB", ("index", "flags", "rx_hz", "tx_hz", "mode", "tone_dhz", "_n"),
                ("name", "n8", MEM_NAME_MAX, True)),
    T.LOG_GET: ("IH", ("first", "count"), None),
    T.LOG_REC: ("I", ("number",), ("adif", "rest", None, True)),
    T.LOG_END: ("I", ("next",), None),
    T.LOG_ADD: ("", (), ("adif", "rest", None, True)),
    T.AUDIO: ("HB", ("counter", "format"), ("samples", "rest", None, False)),
}

# STATE_SET: mask bit, field, format
_SET_FIELDS = ((0x01, "rx_hz", "I"), (0x02, "tx_hz", "I"), (0x04, "mode", "B"),
               (0x08, "filter_hz", "H"), (0x10, "power_dw", "H"))

CONTROL_TYPES = {T.STATE_SET, T.TEXT_SEND, T.MEM_SET, T.LOG_ADD, T.AUDIO}   # and PTT on


def encode_payload(mtype: int, fields: dict) -> bytes:
    """The payload of one message from its fields (names as in docs/protocol.md)."""
    mtype = T(mtype)
    if mtype == T.STATE_SET:
        mask, out = 0, b""
        for bit, name, fmt in _SET_FIELDS:
            if name in fields:
                mask |= bit
                out += struct.pack("<" + fmt, fields[name])
        return bytes((mask,)) + out
    fmt, names, tail = _LAYOUT[mtype]
    data = b""
    if tail:
        tname, kind, most, as_text = tail
        data = fields.get(tname, "" if as_text else b"")
        data = data.encode("utf-8") if as_text else bytes(data)
        if most is not None and len(data) > most:
            raise OprotoError(Err.BAD_VALUE, f"{tname}: {len(data)} bytes, at most {most}")
    vals = [len(data) if n == "_n" else fields.get(n, 0) for n in names]
    out = struct.pack("<" + fmt, *vals) + data
    if len(out) > PAYLOAD_MAX:
        raise OprotoError(Err.BAD_LENGTH, f"payload of {len(out)} bytes")
    return out


def decode_payload(mtype: int, p: bytes) -> dict:
    """The fields of one message; OprotoError with the radio's error code when it can't be read."""
    try:
        mtype = T(mtype)
    except ValueError:
        raise OprotoError(Err.UNKNOWN_TYPE, f"type 0x{mtype:02x}") from None
    p = bytes(p)
    if mtype == T.STATE_SET:
        if not p:
            raise OprotoError(Err.BAD_LENGTH, "STATE_SET: empty")
        mask, i, out = p[0], 1, {"mask": p[0]}
        if mask & ~0x1F:
            raise OprotoError(Err.BAD_VALUE, f"STATE_SET mask 0x{mask:02x}")
        for bit, name, fmt in _SET_FIELDS:
            if mask & bit:
                size = struct.calcsize("<" + fmt)
                if i + size > len(p):
                    raise OprotoError(Err.BAD_LENGTH, f"STATE_SET: no {name}")
                out[name] = struct.unpack_from("<" + fmt, p, i)[0]
                i += size
        if out.get("mode", 0) > MODE_MAX:
            raise OprotoError(Err.BAD_VALUE, f"mode {out['mode']}")
        return out
    fmt, names, tail = _LAYOUT[mtype]
    size = struct.calcsize("<" + fmt)
    if len(p) < size:
        raise OprotoError(Err.BAD_LENGTH, f"{mtype.name}: {len(p)} bytes, needs {size}")
    vals = struct.unpack_from("<" + fmt, p, 0)
    out = {n: v for n, v in zip(names, vals) if n != "_n"}
    _check_values(mtype, out)
    if tail:
        tname, kind, most, as_text = tail
        if kind == "rest":
            data = p[size:]
        else:
            n = vals[names.index("_n")]
            if n > most:
                raise OprotoError(Err.BAD_VALUE, f"{tname}: {n}, at most {most}")
            if size + n > len(p):
                raise OprotoError(Err.BAD_LENGTH, f"{tname}: {n} bytes, {len(p) - size} there")
            data = p[size:size + n]
        out[tname] = data.decode("utf-8", "replace") if as_text else data
    return out


def _check_values(mtype: T, f: dict) -> None:
    """Value checks the radio makes on what a client sends (as firmware/oproto does)."""
    bad = ((mtype == T.HELLO and f["max_payload"] < CLIENT_MIN)
           or (mtype == T.CONTROL and f["want"] > 1)
           or (mtype == T.SUBSCRIBE and not Stream.STATE <= f["stream"] <= Stream.AUDIO)
           or (mtype == T.PTT and f["on"] > 1)
           or (mtype == T.TEXT_SEND and not 1 <= f["target"] <= 3)
           or (mtype == T.MEM_SET and f["mode"] > MODE_MAX)
           or (mtype == T.AUDIO and f["format"] != 1))
    if bad:
        raise OprotoError(Err.BAD_VALUE, f"{mtype.name}: {f}")


def frame(mtype: int, seq: int, payload: bytes = b"") -> bytes:
    if len(payload) > PAYLOAD_MAX:
        raise OprotoError(Err.BAD_LENGTH, f"payload of {len(payload)} bytes")
    body = struct.pack("<HBB", len(payload), mtype, seq & 0xFF) + payload
    return SYNC + body + struct.pack("<H", crc16_ccitt(body))


def encode(mtype: int, seq: int, fields: dict | None = None) -> bytes:
    """One whole frame."""
    return frame(mtype, seq, encode_payload(mtype, fields or {}))


def needs_control(mtype: int, fields: dict) -> bool:
    return mtype in CONTROL_TYPES or (mtype == T.PTT and fields.get("on", 0) != 0)


class Decoder:
    """Bytes in, (type, seq, payload) out, one byte at a time, as the radio's decoder."""

    def __init__(self):
        self.buf = bytearray()
        self.last_ms = 0
        self.frames = self.bad_crc = self.bad_len = self.skipped = self.idle_drops = 0

    def _check(self):
        b = self.buf
        if not b:
            return "need", 0
        if b[0] != SYNC[0] or (len(b) >= 2 and b[1] != SYNC[1]):
            return "sync", 0
        if len(b) < 4:
            return "need", 0
        n = b[2] | b[3] << 8
        if n > PAYLOAD_MAX:
            return "len", 0
        total = n + HEADER + 2
        if len(b) < total:
            return "need", 0
        if crc16_ccitt(bytes(b[2:HEADER + n])) != (b[HEADER + n] | b[HEADER + n + 1] << 8):
            return "crc", 0
        return "frame", total

    def feed(self, data: bytes, now_ms: int = 0) -> list:
        out = []
        for byte in data:
            if self.buf and now_ms - self.last_ms >= IDLE_MS:
                self.buf.clear()
                self.idle_drops += 1
            self.last_ms = now_ms
            if not self.buf and byte != SYNC[0]:
                self.skipped += 1
                continue
            self.buf.append(byte)
            while True:
                what, total = self._check()
                if what == "need":
                    break
                if what == "frame":
                    b = self.buf
                    out.append((b[4], b[5], bytes(b[HEADER:total - 2])))
                    self.frames += 1
                    del self.buf[:total]
                    continue
                self.bad_len += what == "len"
                self.bad_crc += what == "crc"
                i = 1
                while i < len(self.buf) and self.buf[i] != SYNC[0]:
                    i += 1
                self.skipped += i
                del self.buf[:i]
        return out

    def busy(self, now_ms: int) -> bool:
        return bool(self.buf) and now_ms - self.last_ms < IDLE_MS


def reduce_points(points: bytes, n_out: int) -> bytes:
    """The largest of each run of source points, as the radio reduces 512 to n_out."""
    n_in = len(points)
    if not POINTS_MIN <= n_out <= min(n_in, SRC_POINTS):
        raise OprotoError(Err.BAD_VALUE, f"{n_out} points from {n_in}")
    return bytes(max(points[i * n_in // n_out:(i + 1) * n_in // n_out]) for i in range(n_out))


def stream_clamp(link: int, stream: int, rate: int, points: int) -> tuple:
    """(rate, points) as the radio will serve a SUBSCRIBE on this link."""
    rate = min(rate, RATE_MAX)
    if stream != Stream.SPECTRUM:
        return rate, 0
    points = max(POINTS_MIN, min(points, SRC_POINTS))
    if link == Link.BT:
        rate = min(rate, BT_STREAM_BPS // (points + SPECTRUM_HEAD + HEADER + 2))
    return rate, points


def ptt_repeat_due(last_sent_ms: int, now_ms: int) -> bool:
    """While keyed, the client sends PTT on again when this is true."""
    return now_ms - last_sent_ms >= PTT_REPEAT_MS


def ptt_lapsed(last_ms: int, now_ms: int) -> bool:
    """The radio unkeys a link whose last PTT on is this old."""
    return now_ms - last_ms >= PTT_TIMEOUT_MS

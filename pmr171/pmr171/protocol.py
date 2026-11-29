# SPDX-License-Identifier: GPL-3.0-or-later
# PMR-171 open control library — CAT/BLE wire protocol.
# Copyright (C) 2026  PMR-171 open-firmware project
#
# This program is free software: you can redistribute it and/or modify it under
# the terms of the GNU General Public License as published by the Free Software
# Foundation, either version 3 of the License, or (at your option) any later
# version.  See <https://www.gnu.org/licenses/>.
"""The A5-framed control protocol shared by USB-serial, RS-232, Bluetooth SPP and BLE.

Frame:  A5 A5 A5 A5 | LEN | CMD | DATA... | CRC_hi CRC_lo
    LEN = len(DATA) + 3           (counts CMD + DATA + the 2 CRC bytes)
    total on-wire length = 8 + len(DATA)
    CRC = CRC-16/CCITT-FALSE over  frame[4 : 4 + LEN - 1]  == [LEN, CMD, DATA...]
          (header and CRC bytes excluded), transmitted big-endian.

Multi-byte numeric fields (frequencies) are big-endian u32, Hz.

Verified against: the GUOHETEC Hamlib backend (rig 40001, LGPL, written by Guohetec),
the QRadioBLE app (`Q900Protocol`), and the radio firmware itself (dispatcher at
`0x08058380`, CRC routine at `0x08095B9C`).  See the project's docs/03, docs/06,
docs/10, docs/13, docs/17.
"""
from __future__ import annotations

import enum
import struct
from dataclasses import dataclass

SYNC = b"\xA5\xA5\xA5\xA5"
SPECTRUM_SYNC = b"\x7E\x7E\x7E\x7E"
SPECTRUM_POINTS = 512          # 0x39's reply on USB and RS-232
SPECTRUM_USB_FRAME = 520       # A5x4, 00, 39, 512 points, CRC hi, lo
SPECTRUM_BT_POINTS = 80        # on Bluetooth: 7Ex4 + 80 picked points


# --------------------------------------------------------------------------- CRC
def crc16_ccitt(data: bytes) -> int:
    """CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final XOR."""
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if (crc & 0x8000) else (crc << 1)
            crc &= 0xFFFF
    return crc


# ---------------------------------------------------------------------- commands
class Cmd(enum.IntEnum):
    """CAT command IDs.  Names/values confirmed from the firmware dispatch table
    (docs/10) and the QRadioBLE builders (docs/12).  Handlers exist for 0x00-0x69;
    IDs above 0x67 (but 0x69) are echoed back by the radio."""
    # session / PTT
    CONNECT        = 0x00   # KEYS TX like PTT key down, replies 07 00 (stock 0x08057c1e)
    CONNECT_ALT    = 0x01   # data 1: echoed; else no reply; no TX change
    QUERY_STATUSW  = 0x03   # returns the [ts+0x64] status word; undoc
    ENABLE         = 0x04   # 0x80630E0(1); undoc
    DISABLE        = 0x05   # 0x80630E0(0); undoc
    PING           = 0x06   # minimal ACK; undoc
    PTT            = 0x07   # data: 0x00 = key down, 0x01 = key up
    # tuning
    SET_FREQ       = 0x09   # data: VFOA u32 BE ‖ VFOB u32 BE
    SET_MODE       = 0x0A   # data: VFOA mode ‖ VFOB mode
    STATUS         = 0x0B   # poll; reply is the big status struct
    POWER          = 0x0C   # data: 0 = off, 1 = on
    # AF menu
    SPK_VOL        = 0x0D   # 0..30
    HP_VOL         = 0x0E   # 0..80 (radio stores raw+0x32)
    MIC_GAIN       = 0x0F   # 0..100
    COMPRESSION    = 0x10   # 0..14
    BASS_EQ        = 0x11   # 0..40
    TREBLE_EQ      = 0x12   # 0..40
    # RF menu
    RF_GAIN        = 0x13   # 0..100
    IF_GAIN        = 0x14   # 0..80
    SQUELCH        = 0x15   # 0..20
    AGC            = 0x16   # 0..5
    PREAMP         = 0x17   # 0 = AMPA, 1 = AMPB
    FILTER         = 0x18   # 1..85 (mode-dependent BW table)
    NR             = 0x19   # 0/1
    NB             = 0x1A   # 0/1
    VFO_AB         = 0x1B   # 0 = A, 1 = B, 2 = A=B
    SPLIT          = 0x1C   # 0/1
    BAND           = 0x1D   # 1..13 band index
    NR_THRESHOLD   = 0x1E   # 1..200
    NB_THRESHOLD   = 0x1F   # 0..15
    PEAK_THRESHOLD = 0x20   # 0..20
    ATU            = 0x21   # 0 off, 1 on, 2 start
    SPAN           = 0x22   # 0..5  -> 48/24/12/6/3/1.5 kHz
    REF_LEVEL      = 0x23   # 1..20
    SPEC_RATE      = 0x24   # 1..30
    SPEC_MODE      = 0x25
    CTCSS          = 0x26   # data: tx tone idx, rx tone idx, leading tone
    DEVICE_TYPE    = 0x27   # query
    POWER_LEVEL    = 0x28   # 0..100
    RIT            = 0x29   # 0..120
    XIT            = 0x2A   # 0..120 (app builder name; undoc in manual)
    PRE            = 0x2B   # app sends it; the radio has NO handler (dropped)
    HPOWER         = 0x2C   # high/low power (app builder name; undoc)
    METER          = 0x2D   # meter poll -> 2 bytes (S/PO, SWR/AUD/ALC)
    PARAM_SYNC     = 0x2E   # 30-byte parameter block
    SIDETONE_HZ    = 0x31   # clamp(req*10, 400..2000); undoc
    LTIME          = 0x32   # 0..50; backlight/lock timeout; undoc
    SPECTRUM_REQ   = 0x39   # one spectrum frame per request (poll it)
    CHAN_WRITE     = 0x40
    CHAN_READ      = 0x41
    CHAN_WRITE_ACK = 0x43


class Mode(enum.IntEnum):
    """Modulation mode byte (protocol order).  CW=CWL; FM is 'NFM' in the protocol."""
    USB = 0
    LSB = 1
    CWR = 2
    CWL = 3
    AM  = 4
    WFM = 5
    NFM = 6
    DIGI = 7      # labelled "SDR" in fw >= 3.7.6
    PKT  = 8      # FT8
    DMR  = 9      # post-FCC addition


class Span(enum.IntEnum):
    K48 = 0
    K24 = 1
    K12 = 2
    K6  = 3
    K3  = 4
    K1_5 = 5


# ---------------------------------------------------------------- CTCSS (56-entry)
# index 0 = off; EIA standard sequence.  Matches the manual and Hamlib's
# common_ctcss_list (with 0 prepended).
CTCSS_HZ: tuple[float, ...] = (
    0.0,
    67.0, 69.3, 71.9, 74.4, 77.0, 79.7, 82.5, 85.4, 88.5, 91.5,
    94.8, 97.4, 100.0, 103.5, 107.2, 110.9, 114.8, 118.8, 123.0, 127.3,
    131.8, 136.5, 141.3, 146.2, 150.0, 151.4, 156.7, 159.8, 162.2, 165.5,
    167.9, 171.3, 173.8, 177.3, 179.9, 183.5, 186.2, 189.9, 192.8, 196.6,
    199.5, 203.5, 206.5, 210.7, 213.8, 218.1, 221.3, 225.7, 229.1, 233.6,
    237.1, 241.8, 245.5, 250.3, 254.1,
)


def ctcss_index(hz: float) -> int:
    """Nearest CTCSS table index for a tone in Hz (0.0 -> off)."""
    if not hz:
        return 0
    return min(range(1, len(CTCSS_HZ)), key=lambda i: abs(CTCSS_HZ[i] - hz))


# --------------------------------------------------- meter calibration (Hamlib)
# byte value -> unit.  From rigs/guohetec/pmr171.c (LGPL).
S_METER_DB = {0x00: -54, 0x01: -48, 0x02: -42, 0x03: -36, 0x04: -30, 0x05: -24,
              0x06: -18, 0x07: -12, 0x08: -6, 0x09: 0, 0x0A: 10, 0x0B: 20,
              0x0C: 30, 0x0D: 40, 0x0E: 50, 0x0F: 60}
PWR_W = {0x00: 0, 0x01: 10, 0x02: 14, 0x03: 20, 0x04: 34, 0x05: 50, 0x06: 66,
         0x07: 82, 0x08: 100}
ALC_PCT = {0x00: 0, 0x01: 20, 0x02: 40, 0x03: 60, 0x04: 80, 0x05: 100}


def s_meter_db(b: int) -> int:
    return S_METER_DB.get(b & 0x7F, -54 + 6 * min(b & 0x7F, 15))


# --------------------------------------------------------------------- framing
class ProtocolError(ValueError):
    pass


def build(cmd: int, data: bytes = b"") -> bytes:
    """Assemble one CAT frame."""
    if len(data) > 252:
        raise ProtocolError("payload too long (LEN is one byte)")
    body = bytes((len(data) + 3, int(cmd))) + data      # LEN, CMD, DATA
    crc = crc16_ccitt(body)
    return SYNC + body + bytes((crc >> 8, crc & 0xFF))


@dataclass
class Frame:
    cmd: int
    data: bytes
    crc_ok: bool
    raw: bytes

    @property
    def command(self) -> "Cmd | int":
        try:
            return Cmd(self.cmd)
        except ValueError:
            return self.cmd


def parse(buf: bytes) -> tuple[Frame | None, bytes]:
    """Pull the first complete A5 frame out of `buf`.

    Returns (frame_or_None, remaining_buf).  The radio answers each 0x39 with
    one spectrum frame (docs/reports/spectrum-trace.md § 3): on USB and RS-232
    A5x4, 00, 39, 512 points, 2 bytes (ours a CRC-16/CCITT-FALSE over the 514
    bytes from the 00, high first; the stock's are stale), surfaced as
    Frame(cmd=0x39, data=<512 points>, crc_ok=<the CRC matched>); on Bluetooth
    7Ex4 and 80 points, no CRC, surfaced as Frame(cmd=0x7E, data=<80 points>).
    """
    b = bytearray(buf)
    while True:
        ia = b.find(SYNC)
        ie = b.find(SPECTRUM_SYNC)
        if ia < 0 and ie < 0:
            return None, bytes(b[-3:])                    # keep a possible partial sync
        if ie >= 0 and (ia < 0 or ie < ia):
            # spectrum frame: 7E7E7E7E + N raw bytes, no length, no CRC
            payload = b[ie + 4:]
            n = SPECTRUM_BT_POINTS
            if len(payload) >= n:
                fr = Frame(0x7E, bytes(payload[:n]), True,
                           bytes(b[ie:ie + 4 + n]))
                del b[:ie + 4 + n]
                return fr, bytes(b)
            return None, bytes(b[ie:])
        del b[:ia]
        if len(b) < 6:
            return None, bytes(b)
        ln = b[4]
        if ln == 0 and b[5] == Cmd.SPECTRUM_REQ:          # the 520-byte spectrum
            if len(b) < SPECTRUM_USB_FRAME:
                return None, bytes(b)
            raw = bytes(b[:SPECTRUM_USB_FRAME])
            del b[:SPECTRUM_USB_FRAME]
            crc_rx = (raw[-2] << 8) | raw[-1]
            return Frame(0x39, raw[6:6 + SPECTRUM_POINTS],
                         crc16_ccitt(raw[4:-2]) == crc_rx, raw), bytes(b)
        total = 5 + ln
        if len(b) < total:
            return None, bytes(b)
        raw = bytes(b[:total])
        del b[:total]
        body = raw[4:4 + ln - 1]                          # [LEN, CMD, DATA...]
        crc_rx = (raw[-2] << 8) | raw[-1]
        return Frame(raw[5], raw[6:6 + ln - 3],
                     crc16_ccitt(body) == crc_rx, raw), bytes(b)


class Decoder:
    """Incremental frame decoder for a byte stream."""

    def __init__(self) -> None:
        self._buf = b""

    def feed(self, chunk: bytes):
        self._buf += chunk
        while True:
            fr, self._buf = parse(self._buf)
            if fr is None:
                return
            yield fr


# ------------------------------------------------------------- command builders
def _u32be(v: int) -> bytes:
    return struct.pack(">I", int(v) & 0xFFFFFFFF)


def set_frequency(vfo_a_hz: int, vfo_b_hz: int) -> bytes:
    return build(Cmd.SET_FREQ, _u32be(vfo_a_hz) + _u32be(vfo_b_hz))


def set_mode(vfo_a: int, vfo_b: int) -> bytes:
    return build(Cmd.SET_MODE, bytes((int(vfo_a), int(vfo_b))))


def ptt(on: bool) -> bytes:
    # confirmed via Hamlib pmr171_set_ptt: RIG_PTT_ON -> 0x00
    return build(Cmd.PTT, b"\x00" if on else b"\x01")


def status_poll() -> bytes:
    return build(Cmd.STATUS)


def param_poll() -> bytes:
    return build(Cmd.PARAM_SYNC)


def device_type_query() -> bytes:
    return build(Cmd.DEVICE_TYPE)


def power(on: bool) -> bytes:
    return build(Cmd.POWER, b"\x01" if on else b"\x00")


def select_vfo(vfo_b: bool) -> bytes:
    return build(Cmd.VFO_AB, b"\x01" if vfo_b else b"\x00")


def set_split(on: bool) -> bytes:
    return build(Cmd.SPLIT, b"\x01" if on else b"\x00")


def set_band(index: int) -> bytes:
    return build(Cmd.BAND, bytes((int(index),)))


def set_ctcss(tx_hz: float, rx_hz: float, leading: int = 0) -> bytes:
    return build(Cmd.CTCSS,
                 bytes((ctcss_index(tx_hz), ctcss_index(rx_hz), leading & 0xFF)))


def _u8_cmd(cmd: Cmd, value: int) -> bytes:
    return build(cmd, bytes((int(value) & 0xFF,)))


def rf_gain(v):        return _u8_cmd(Cmd.RF_GAIN, v)
def if_gain(v):        return _u8_cmd(Cmd.IF_GAIN, v)
def squelch(v):        return _u8_cmd(Cmd.SQUELCH, v)
def agc(v):            return _u8_cmd(Cmd.AGC, v)
def speaker_volume(v): return _u8_cmd(Cmd.SPK_VOL, v)
def mic_gain(v):       return _u8_cmd(Cmd.MIC_GAIN, v)
def filter_bw(v):      return _u8_cmd(Cmd.FILTER, v)
def nr(on):            return _u8_cmd(Cmd.NR, 1 if on else 0)
def nb(on):            return _u8_cmd(Cmd.NB, 1 if on else 0)
def preamp(amp_b):     return _u8_cmd(Cmd.PREAMP, 1 if amp_b else 0)
def rit(v):            return _u8_cmd(Cmd.RIT, v)
def power_level(pct):  return _u8_cmd(Cmd.POWER_LEVEL, pct)
def spectrum_span(s):  return _u8_cmd(Cmd.SPAN, int(s))
def spectrum_start():  return build(Cmd.SPECTRUM_REQ)

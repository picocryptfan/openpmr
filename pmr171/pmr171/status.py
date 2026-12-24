# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026  PMR-171 open-firmware project
"""Decoders for the 0x0B status reply and the 0x2E parameter block.

Byte offsets and field encodings verified against the firmware builder at
0x080637E0 (status) / 0x0805B0A4 (params) — see docs/13 — and cross-checked
against QRadioBLE's Q900ProtocolStatus / Q900Protocol_EXT (docs/12) and Hamlib's
guohetec_decode_status (docs/17).  In the tables below, `d[k]` is DATA byte k,
which is frame byte 6+k.
"""
from __future__ import annotations

import datetime as _dt
import struct
from dataclasses import dataclass

from .protocol import Mode, Span, s_meter_db, PWR_W, ALC_PCT


@dataclass
class Status:
    """Decoded 0x0B status-sync reply (>= 24 data bytes)."""
    tx: bool
    vfo_a_mode: int
    vfo_b_mode: int
    vfo_a_hz: int
    vfo_b_hz: int
    vfo_b_in_use: bool            # d[11]: 0 VFO A, 1 VFO B
    nr_nb: int                    # 0 off, 1 NR, 2 NB
    rit_raw: int                  # radio sends value+60 (signed)
    xit_raw: int
    filter_bw_index: int
    span: int
    voltage: float               # ~ raw / 10
    utc: _dt.time
    bt: bool
    gps: bool
    lora: bool
    ecompass: bool
    sidetone: bool
    high_power: bool
    meter_is_po: bool            # bit7 of the S/PO byte
    s_or_po_raw: int             # low 7 bits
    saa_type: int                # 0 SWR, 1 AUD?, 2 ALC (bits 6-7)
    saa_raw: int                 # low 6 bits
    raw: bytes

    # --- convenience ---
    @property
    def on_memory_channel(self) -> bool:
        """Same value as `vfo_b_in_use`.  The name was wrong: byte 11 is the
        VFO in use (0 A, 1 B), not a memory-channel flag.  Kept read-only for
        old programs; use `vfo_b_in_use`."""
        return self.vfo_b_in_use

    @property
    def vfo_a(self) -> "Mode | int":
        try:
            return Mode(self.vfo_a_mode)
        except ValueError:
            return self.vfo_a_mode

    @property
    def vfo_b(self) -> "Mode | int":
        try:
            return Mode(self.vfo_b_mode)
        except ValueError:
            return self.vfo_b_mode

    @property
    def rit_hz(self) -> int:
        return (self.rit_raw - 60) * 10          # docs/17: max_rit 9990 Hz

    @property
    def s_meter_db(self) -> int | None:
        return None if self.meter_is_po else s_meter_db(self.s_or_po_raw)

    @property
    def tx_power_w(self) -> int | None:
        return PWR_W.get(self.s_or_po_raw, None) if self.meter_is_po else None


def decode_status(data: bytes) -> Status:
    if len(data) < 24:
        raise ValueError(f"status payload too short: {len(data)} < 24")
    be = lambda o: struct.unpack_from(">I", data, o)[0]
    fl = data[21]
    spo = data[22]
    saa = data[23]
    try:
        utc = _dt.time(data[18] % 24, data[19] % 60, data[20] % 60)
    except ValueError:
        utc = _dt.time(0, 0, 0)
    return Status(
        tx=data[0] == 1,
        vfo_a_mode=data[1], vfo_b_mode=data[2],
        vfo_a_hz=be(3), vfo_b_hz=be(7),
        vfo_b_in_use=bool(data[11]),
        nr_nb=data[12],
        rit_raw=data[13], xit_raw=data[14],
        filter_bw_index=data[15],
        span=data[16],
        voltage=data[17] / 10.0,
        utc=utc,
        bt=bool(fl & 1), gps=bool(fl & 2), lora=bool(fl & 4),
        ecompass=bool(fl & 8), sidetone=bool(fl & 16), high_power=bool(fl & 32),
        meter_is_po=bool(spo & 0x80), s_or_po_raw=spo & 0x7F,
        saa_type=saa >> 6, saa_raw=saa & 0x3F,
        raw=bytes(data),
    )


# ------------------------------------------------------------------- 0x2E params
# Field order from the firmware builder 0x0805B0A4 (docs/13).  The radio applies
# per-field bias/inversion on the way out; `decoded_*` reverse it.
_PARAM_FIELDS = (
    "svol", "hvol", "mic", "cmp", "bas", "trb", "rfg", "ifg", "sql", "agc",
    "amp", "nr", "nb", "peak", "span", "ref", "speed", "tx_ctcss", "rx_ctcss",
    "l_voice", "l_time", "key_mode", "tx_rx", "training", "stf", "stg",
    "key_speed", "decode", "threshold", "data_format",
)


@dataclass
class Params:
    """Decoded 0x2E parameter block.  `.raw_fields` is the on-wire dict; the
    named attributes below are bias-corrected to menu values."""
    raw_fields: dict
    raw: bytes

    def __getattr__(self, name):
        if name in _PARAM_FIELDS:
            return self.raw_fields.get(name, 0)
        raise AttributeError(name)

    # bias / inversion corrections (docs/13)
    @property
    def headphone_volume(self) -> int:
        return self.raw_fields["hvol"] - 0x32

    @property
    def bass(self) -> int:
        return self.raw_fields["bas"] - 0x14

    @property
    def treble(self) -> int:
        return self.raw_fields["trb"] - 0x14

    @property
    def if_gain(self) -> int:
        return self.raw_fields["ifg"] - 0x14

    @property
    def ref_level(self) -> int:
        return 0x15 - self.raw_fields["ref"]

    @property
    def spec_speed(self) -> int:
        return 0x1F - self.raw_fields["speed"]

    @property
    def peak(self) -> int:
        return self.raw_fields["peak"] // 10


def decode_params(data: bytes) -> Params:
    fields = {name: data[i] for i, name in enumerate(_PARAM_FIELDS) if i < len(data)}
    return Params(raw_fields=fields, raw=bytes(data))

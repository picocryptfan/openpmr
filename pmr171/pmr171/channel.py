# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026  PMR-171 open-firmware project
"""1000-channel memory: CAT 0x40 (write) / 0x41 (read) / 0x43 (write-ACK).

Record and reply layout reverse-engineered from the firmware handlers
0x08066574 (write) and 0x0805E830 (read) — see docs/11.  The radio stores
116-byte records internally; on the wire the read reply packs a 24-byte record.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass, field

from .protocol import Cmd, Mode, CTCSS_HZ, ctcss_index, build


@dataclass
class Channel:
    index: int                       # 0..999
    rx_hz: int = 0
    tx_hz: int = 0
    rx_mode: int = int(Mode.NFM)
    tx_mode: int = int(Mode.NFM)
    rx_ctcss_index: int = 0           # into CTCSS_HZ
    tx_ctcss_index: int = 0
    name: str = ""

    # convenience
    @property
    def split(self) -> bool:
        return self.tx_hz != self.rx_hz and self.tx_hz != 0

    @property
    def rx_ctcss_hz(self) -> float:
        return CTCSS_HZ[self.rx_ctcss_index] if self.rx_ctcss_index < len(CTCSS_HZ) else 0.0

    @property
    def tx_ctcss_hz(self) -> float:
        return CTCSS_HZ[self.tx_ctcss_index] if self.tx_ctcss_index < len(CTCSS_HZ) else 0.0


def read_request(index: int) -> bytes:
    """CAT 0x41: request one channel by index."""
    return build(Cmd.CHAN_READ, struct.pack(">H", index & 0x3FF))


def parse_read_reply(data: bytes) -> Channel:
    """DATA of a 0x41 reply.  Layout (docs/11):
        [0..1] index BE
        [2]    rx mode      [3]    tx mode
        [4..7] rx freq BE   [8..11] tx freq BE
        [12]   tx CTCSS idx [13]   rx CTCSS idx
        [14..25] name (12 bytes, NUL-padded ASCII)
    """
    if len(data) < 14:
        raise ValueError(f"channel reply too short: {len(data)}")
    idx = struct.unpack_from(">H", data, 0)[0]
    rx_mode, tx_mode = data[2], data[3]
    rx_hz = struct.unpack_from(">I", data, 4)[0]
    tx_hz = struct.unpack_from(">I", data, 8)[0]
    tx_c, rx_c = data[12], data[13]
    name = data[14:26].split(b"\x00", 1)[0].decode("ascii", "replace")
    return Channel(idx, rx_hz, tx_hz, rx_mode, tx_mode, rx_c, tx_c, name)


def write_command(ch: Channel) -> bytes:
    """CAT 0x40: DATA = index BE, rxMode, txMode, rxFreq BE, txFreq BE,
    txCTCSS, rxCTCSS, name[12].  (Byte offsets from the firmware write handler; the
    tone order from a capture of the factory PC software, #126.)
    """
    name = ch.name.encode("ascii", "replace")[:12].ljust(12, b"\x00")
    data = (struct.pack(">H", ch.index & 0x3FF)
            + bytes((ch.rx_mode & 0xFF, ch.tx_mode & 0xFF))
            + struct.pack(">I", ch.rx_hz & 0xFFFFFFFF)
            + struct.pack(">I", ch.tx_hz & 0xFFFFFFFF)
            + bytes((ch.tx_ctcss_index & 0xFF, ch.rx_ctcss_index & 0xFF))
            + name)
    return build(Cmd.CHAN_WRITE, data)


def channel_from_simplex(index: int, freq_hz: int, mode=Mode.NFM,
                         ctcss_hz: float = 0.0, name: str = "") -> Channel:
    ci = ctcss_index(ctcss_hz)
    return Channel(index, freq_hz, freq_hz, int(mode), int(mode), ci, ci, name)

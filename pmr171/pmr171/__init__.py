# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026  PMR-171 open-firmware project
"""Open control library for the Guohetec PMR-171 family of SDR transceivers.

Also works with the Q900, TBR-119, PMR-119, SJR-188, QR20 (Radioddity),
HS2 (Ailunce/Retevis) and MX-1000 — they run the same firmware.

    from pmr171 import Radio, SerialTransport, Mode
    r = Radio(SerialTransport.autodetect())
    st = r.get_status()
    print(st.vfo_a_hz, st.vfo_a, f"{st.voltage:.1f}V")
"""
from .protocol import (Cmd, Mode, Span, Frame, Decoder, ProtocolError,
                       build, parse, crc16_ccitt, CTCSS_HZ, ctcss_index)
from .status import Status, Params, decode_status, decode_params
from .channel import Channel, channel_from_simplex
from .transport import Transport, SerialTransport, BleTransport
from .radio import Radio

__version__ = "0.1.0"
__all__ = [
    "Radio", "Transport", "SerialTransport", "BleTransport",
    "Cmd", "Mode", "Span", "Frame", "Decoder", "ProtocolError",
    "Status", "Params", "Channel", "channel_from_simplex",
    "build", "parse", "crc16_ccitt", "decode_status", "decode_params",
    "CTCSS_HZ", "ctcss_index",
]

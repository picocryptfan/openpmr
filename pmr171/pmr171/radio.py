# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026  PMR-171 open-firmware project
"""High-level radio API over any Transport."""
from __future__ import annotations

import time

from . import protocol as P
from .protocol import Cmd, Mode, Decoder
from .status import Status, Params, decode_status, decode_params
from .channel import Channel, read_request, parse_read_reply, write_command


class Radio:
    """Talks the CAT protocol to a PMR-171 / Q900 / TBR-119 / … over `transport`.

    Only READ operations (status/params/channels/device-type) and the standard
    tuning set-commands are exposed.  Nothing here writes flash, dumps config,
    or does anything the vendor's own Hamlib backend doesn't also do.
    """

    def __init__(self, transport):
        self.t = transport
        self._dec = Decoder()

    # ---------------------------------------------------------------- plumbing
    def close(self):
        self.t.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def _exchange(self, frame_bytes: bytes, want: int | None = None,
                  timeout: float = 0.8, tries: int = 3):
        """Send `frame_bytes`, return the first CRC-valid reply (optionally the
        one whose CMD == want).  None on no answer."""
        for _ in range(tries):
            self.t.flush_input()
            self.t.write(frame_bytes)
            deadline = time.time() + timeout
            while time.time() < deadline:
                for fr in self._dec.feed(self.t.read(0.25)):
                    if not fr.crc_ok and fr.cmd not in (0x7E, 0x39):  # stock: stale tail
                        continue
                    if want is None or fr.cmd == want:
                        return fr
            time.sleep(0.02)
        return None

    # ------------------------------------------------------------------- reads
    def get_status(self) -> Status | None:
        fr = self._exchange(P.status_poll(), want=Cmd.STATUS)
        return decode_status(fr.data) if fr else None

    def get_params(self) -> Params | None:
        fr = self._exchange(P.param_poll(), want=Cmd.PARAM_SYNC)
        return decode_params(fr.data) if fr else None

    def get_device_type(self) -> bytes | None:
        fr = self._exchange(P.device_type_query(), want=Cmd.DEVICE_TYPE)
        return fr.data if fr else None

    def get_frequency(self, vfo: str = "A") -> int | None:
        st = self.get_status()
        if not st:
            return None
        return st.vfo_a_hz if vfo.upper() == "A" else st.vfo_b_hz

    def get_channel(self, index: int) -> Channel | None:
        fr = self._exchange(read_request(index), want=Cmd.CHAN_READ)
        return parse_read_reply(fr.data) if fr else None

    def scan_channels(self, first: int = 0, last: int = 999):
        for i in range(first, last + 1):
            ch = self.get_channel(i)
            if ch and (ch.rx_hz or ch.name):
                yield ch

    # ------------------------------------------------------------------ writes
    # (standard tuning ops — same set the vendor Hamlib backend exposes)
    def set_frequency(self, hz: int, vfo: str = "A"):
        st = self.get_status()
        a = hz if vfo.upper() == "A" else (st.vfo_a_hz if st else hz)
        b = hz if vfo.upper() == "B" else (st.vfo_b_hz if st else hz)
        self.t.write(P.set_frequency(a, b))

    def set_mode(self, mode: Mode | int, vfo: str = "A"):
        st = self.get_status()
        a = int(mode) if vfo.upper() == "A" else (st.vfo_a_mode if st else int(mode))
        b = int(mode) if vfo.upper() == "B" else (st.vfo_b_mode if st else int(mode))
        self.t.write(P.set_mode(a, b))

    def set_ptt(self, on: bool):
        self.t.write(P.ptt(on))

    def set_vfo(self, vfo: str):
        self.t.write(P.select_vfo(vfo.upper() == "B"))

    def set_split(self, on: bool):
        self.t.write(P.set_split(on))

    def set_power_level(self, pct: int):
        self.t.write(P.power_level(pct))

    def write_channel(self, ch: Channel):
        """CAT 0x40.  Writes a memory channel (the radio persists it to flash)."""
        self.t.write(write_command(ch))

    # -------------------------------------------------------------- streaming
    def monitor(self, period: float = 0.25):
        """Yield Status objects at ~`period`; also yields ('spectrum', bytes)
        tuples if a spectrum stream is running.  Ctrl-C to stop."""
        while True:
            self.t.write(P.status_poll())
            t0 = time.time()
            got = None
            while time.time() - t0 < period:
                for fr in self._dec.feed(self.t.read(0.1)):
                    if fr.cmd in (0x7E, 0x39):
                        yield ("spectrum", fr.data)
                    elif fr.cmd == Cmd.STATUS and fr.crc_ok:
                        got = decode_status(fr.data)
            if got:
                yield got

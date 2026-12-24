# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026  PMR-171 open-firmware project
"""Byte-stream transports for the CAT protocol.

Serial  — USB-C CDC-ACM or RS-232, 8N1.  RTS is held low from the open on:
          a radio still on the stock firmware with PTT by RTS on keys while
          RTS is high (#161), and pyserial's defaults raise it.  DTR is high,
          as pyserial's default and the web app's link have it; dtr_rts=False
          lowers it too, and nothing here ever raises RTS.
          The CAT UART auto-bauds (Hamlib probes 9600..115200).

BLE     — Nordic-UART-style: write to one characteristic, notifications on
          another.  V1 hardware service 0xFFF0 (write FFF2 / notify FFF1),
          V2 hardware service 0xFFE0 (write+notify FFE1).  Requires `bleak`.
"""
from __future__ import annotations

import abc
import functools
import os
import sys
import time


class Refused(RuntimeError):
    """In a test, and the port could be a real radio's."""


@functools.lru_cache(maxsize=None)
def _testguard():
    """The repository's tools/testguard.py, or None when this package is on its own."""
    import importlib.util
    f = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "testguard.py")
    if not os.path.isfile(f):
        return None
    spec = importlib.util.spec_from_file_location("pmr171_testguard", f)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def _check_test(cls, package: str, port: str | None = None) -> str | None:
    """In a test a link is opened only through a test's own fake (a class with nothing of `package` in it)
    or on a pty: on 23 Dec 2026 a test reached a real radio. Gives back the port to open."""
    if isinstance(cls, type) and all(c.__module__.split(".")[0] != package for c in cls.__mro__):
        return port
    g = _testguard()
    if not (g.in_test() if g else "pytest" in sys.modules or os.environ.get("PYTEST_CURRENT_TEST")
            or os.environ.get("OPENPMR_TEST")):
        return port
    if g and port is not None:
        try:
            return g.port(port)
        except g.Refused as e:
            raise Refused(str(e)) from None
    raise Refused("in a test, and this would open a real %s link" % package)


class Transport(abc.ABC):
    @abc.abstractmethod
    def write(self, data: bytes) -> None: ...

    @abc.abstractmethod
    def read(self, timeout: float = 0.3) -> bytes:
        """Return whatever bytes are available within `timeout`; b'' on nothing."""

    def flush_input(self) -> None:
        while self.read(0.02):
            pass

    def close(self) -> None:  # pragma: no cover - trivial
        pass

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()


# --------------------------------------------------------------------- serial
def _open_lines_set(port: str, baud: int, *, dtr: bool):
    """Open `port` with RTS low and DTR as given. pyserial applies line states set before
    open() as it opens, where Serial(port) would open with both raised. Both are set once
    more after the open: on Windows an RTS change reached a stock radio only with the next
    DTR request (#161, watched over SWD)."""
    import serial  # pyserial; imported lazily so BLE-only users don't need it
    port = _check_test(serial.Serial, "serial", port)
    s = serial.Serial(None, baud, timeout=0, write_timeout=2)
    s.port = port
    s.rts = False
    s.dtr = dtr
    s.open()
    s.rts = False
    s.dtr = dtr
    return s


class SerialTransport(Transport):
    DEFAULT_BAUDS = (115200, 57600, 38400, 19200, 9600)

    def __init__(self, port: str, baud: int = 115200, *, dtr_rts: bool | None = None):
        self._s = _open_lines_set(port, baud, dtr=dtr_rts is not False)
        if dtr_rts is not None:
            time.sleep(0.2)
        self._s.reset_input_buffer()

    @classmethod
    def autodetect(cls, **kw) -> "SerialTransport":
        import glob
        cands = sorted(glob.glob("/dev/ttyACM*") + glob.glob("/dev/ttyUSB*")
                       + glob.glob("/dev/tty.usbmodem*") + glob.glob("/dev/tty.usbserial*")
                       + [f"COM{i}" for i in range(1, 33)])
        for p in cands:
            try:
                _open_lines_set(p, 115200, dtr=True).close()
                return cls(p, **kw)
            except Refused:
                raise
            except Exception:
                continue
        raise OSError("no serial port found — plug in the radio and power it on")

    def write(self, data: bytes) -> None:
        self._s.write(data)
        self._s.flush()

    def read(self, timeout: float = 0.3) -> bytes:
        end = time.time() + timeout
        out = b""
        while time.time() < end:
            n = self._s.in_waiting
            chunk = self._s.read(n or 1)
            if chunk:
                out += chunk
                end = time.time() + 0.06        # keep reading while data flows
            elif out:
                break
        return out

    def close(self) -> None:
        self._s.close()


# ------------------------------------------------------------------------ BLE
# UUIDs from the BT-module AT set (docs/15) and QRadioBLE (docs/06/12).
BLE_V1 = {"service": "0000fff0-0000-1000-8000-00805f9b34fb",
          "write":   "0000fff2-0000-1000-8000-00805f9b34fb",
          "notify":  "0000fff1-0000-1000-8000-00805f9b34fb"}
BLE_V2 = {"service": "0000ffe0-0000-1000-8000-00805f9b34fb",
          "write":   "0000ffe1-0000-1000-8000-00805f9b34fb",
          "notify":  "0000ffe1-0000-1000-8000-00805f9b34fb"}


def _os_error(wait):
    """wait()'s result; bleak's errors (no OSError of their own) as one, so a dropped link reads as a lost port."""
    try:
        return wait()
    except OSError:
        raise
    except Exception as e:
        raise OSError(str(e) or type(e).__name__) from e


class BleTransport(Transport):
    """Synchronous wrapper around `bleak` (runs its own asyncio loop in a thread).

    Usage:
        t = BleTransport.connect(name="PMR-171-BT")     # or address=...
    """

    def __init__(self, client, cfg, loop, thread):
        self._c = client
        self._cfg = cfg
        self._loop = loop
        self._thread = thread
        self._rx = bytearray()

    # -- construction --
    @classmethod
    def connect(cls, *, address: str | None = None, name: str | None = None,
                timeout: float = 20.0) -> "BleTransport":
        import asyncio
        import threading
        from bleak import BleakClient, BleakScanner
        _check_test(BleakClient, "bleak")

        loop = asyncio.new_event_loop()
        thread = threading.Thread(target=loop.run_forever, daemon=True)
        thread.start()

        def run(coro):
            return _os_error(lambda: asyncio.run_coroutine_threadsafe(coro, loop).result(timeout + 10))

        if address is None:
            async def _find():
                devs = await BleakScanner.discover(timeout=timeout)
                for d in devs:
                    if name is None or (d.name and name.lower() in d.name.lower()):
                        return d.address
                raise OSError(f"BLE device not found (name~={name!r})")
            address = run(_find())

        client = BleakClient(address)
        run(client.connect())
        svcs = client.services
        cfg = BLE_V2 if svcs.get_service(BLE_V2["service"]) else BLE_V1
        self = cls(client, cfg, loop, thread)
        run(client.start_notify(cfg["notify"],
                                lambda _h, data: self._rx.extend(data)))
        return self

    def _run(self, coro):
        import asyncio
        return _os_error(lambda: asyncio.run_coroutine_threadsafe(coro, self._loop).result(10))

    def write(self, data: bytes) -> None:
        # BLE MTU is small; chunk to 20 bytes to be safe on old stacks
        for i in range(0, len(data), 20):
            self._run(self._c.write_gatt_char(self._cfg["write"], data[i:i + 20],
                                              response=False))

    def read(self, timeout: float = 0.3) -> bytes:
        end = time.time() + timeout
        while not self._rx and time.time() < end:
            time.sleep(0.01)
        out, self._rx = bytes(self._rx), bytearray()
        return out

    def close(self) -> None:
        try:
            self._run(self._c.disconnect())
        finally:
            self._loop.call_soon_threadsafe(self._loop.stop)

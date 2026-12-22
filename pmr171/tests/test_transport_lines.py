# SPDX-License-Identifier: GPL-3.0-or-later
"""The serial transport opens with RTS low and never raises it (a stock radio with PTT by RTS keys
while RTS is high, #161). pyserial is replaced by a stand-in that logs line states at open."""
import sys
import types

import pytest

from pmr171 import transport


class FakeSerial:
    log = []

    def __init__(self, port=None, baudrate=9600, timeout=None, write_timeout=None):
        self.port, self.is_open, self._rts, self._dtr = port, False, True, True   # pyserial's defaults
        if port is not None:
            self.open()

    @property
    def rts(self):
        return self._rts

    @rts.setter
    def rts(self, v):
        self._rts = v
        self.log.append(("rts", v, self.is_open))

    @property
    def dtr(self):
        return self._dtr

    @dtr.setter
    def dtr(self, v):
        self._dtr = v
        self.log.append(("dtr", v, self.is_open))

    def open(self):
        self.is_open = True
        self.log.append(("open", self.port, "rts", self._rts, "dtr", self._dtr))

    def reset_input_buffer(self):
        pass

    def close(self):
        self.is_open = False
        self.log.append(("close", self.port))


@pytest.fixture
def fake_serial(monkeypatch):
    FakeSerial.log = []
    monkeypatch.setitem(sys.modules, "serial", types.SimpleNamespace(Serial=FakeSerial))
    monkeypatch.setattr(transport.time, "sleep", lambda s: None)
    return FakeSerial.log


def opens(log):
    return [e for e in log if e[0] == "open"]


@pytest.mark.parametrize("dtr_rts,dtr", [(None, True), (True, True), (False, False)])
def test_open_has_rts_low_and_never_raises_it(fake_serial, dtr_rts, dtr):
    transport.SerialTransport("/dev/ttyACM0", dtr_rts=dtr_rts)
    assert opens(fake_serial) == [("open", "/dev/ttyACM0", "rts", False, "dtr", dtr)]
    assert ("rts", True, True) not in fake_serial and ("rts", True, False) not in fake_serial
    after = fake_serial[fake_serial.index(opens(fake_serial)[0]) + 1:]
    assert after[:2] == [("rts", False, True), ("dtr", dtr, True)]   # set again once open (Windows, #161)


def test_autodetect_probe_also_opens_with_rts_low(fake_serial, monkeypatch):
    import glob
    monkeypatch.setattr(glob, "glob", lambda pat: ["/dev/ttyACM0"] if pat == "/dev/ttyACM*" else [])
    transport.SerialTransport.autodetect()
    assert opens(fake_serial) == [("open", "/dev/ttyACM0", "rts", False, "dtr", True)] * 2

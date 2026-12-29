# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/record-iq.py against a stand-in radio on the shared codec: the client's own bytes through the frame decoder, the
parser's value checks and the answer, to the first IQ message; and a radio that hasn't got the I/Q."""
import importlib.util
import struct
import sys
from pathlib import Path

import pytest

pytest.importorskip("termios")          # tools/rx-trial.py's port

from pmr171.oproto import CAP2_IQ, Decoder, Err, OprotoError, Stream, T, decode_payload, encode, frame

TOOLS = Path(__file__).resolve().parents[2] / "tools"


def load(name):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), TOOLS / f"{name}.py")
    m = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = m
    spec.loader.exec_module(m)
    return m


@pytest.fixture(scope="module")
def tools():
    return load("rx-trial"), load("record-iq")


class Radio:
    """The port's other end. It reads frames as the radio does; `caps2` is its second capability word."""

    def __init__(self, caps2=CAP2_IQ, rate=214):
        self.caps2, self.rate, self.dec, self.out, self.asked = caps2, rate, Decoder(), b"", []
        self.on, self.counter = False, 65535

    def write(self, data):
        for mtype, seq, p in self.dec.feed(bytes(data)):
            try:
                f = decode_payload(T(mtype), p)
            except OprotoError as e:
                self.out += encode(T.ERROR, seq, {"code": e.code, "about_type": mtype, "about_seq": seq, "detail": 0})
                continue
            if mtype == T.HELLO:
                self.out += encode(T.HELLO_ACK, seq, {"major": 1, "minor": 6, "max_payload": 1024, "model": 6, "variant": 0,
                                                      "caps": 0x1FF, "access": 0, "release": "dev", "caps2": self.caps2})
            elif mtype == T.SUBSCRIBE:
                self.asked.append(f)
                rate = self.rate if f["stream"] == Stream.IQ and f["rate"] else 0
                self.on = rate != 0
                self.out += encode(T.SUBSCRIBED, seq, {"stream": f["stream"], "rate": rate, "points": 0})

    def read(self, timeout):
        got, self.out = self.out, b""
        if not got and self.on:
            body = bytes([1] * 7 + [0]) + struct.pack("<hh", 16384, -16384) * 224
            got = frame(T.IQ, self.counter & 0xFF, struct.pack("<HBBI", self.counter, 1, 0, 14062000) + body)
            self.counter = (self.counter + 1) & 0xFFFF
        return got


def test_the_request_goes_the_whole_way(tools):
    rx, rec = tools
    radio = Radio()
    raw = rec.record(rx, radio, 0.05)
    assert [(f["stream"], f["rate"]) for f in radio.asked] == [(Stream.IQ, 1), (Stream.IQ, 0)] and not radio.on
    assert raw[:2] == b"\xc3\x5a" and raw[4] == T.IQ
    got, bad = rec.frames(raw)
    pcm, centre, lost = rec.samples(got)
    assert got[0][0] == 65535 and bad == 0 and lost == 0 and centre == 14062000
    assert (pcm[0], pcm[1]) == (0.25, -0.25)


@pytest.mark.parametrize("caps2", [None, 1])        # None: a radio from before the second word
def test_a_radio_without_the_bit_is_not_asked(tools, caps2):
    rx, rec = tools
    radio = Radio()
    radio.caps2 = caps2 or 0
    with pytest.raises(SystemExit) as e:
        rec.record(rx, radio, 0.05)
    assert "doesn't list the I/Q" in str(e.value) and radio.asked == []


def test_rate_0_is_a_no(tools):
    rx, rec = tools
    with pytest.raises(SystemExit) as e:
        rec.record(rx, Radio(rate=0), 0.05)
    assert "doesn't carry the I/Q" in str(e.value)


def test_a_stream_past_the_last_is_refused(tools):
    rx, _ = tools
    link = rx.Link(Radio(), open("/dev/null", "w"))
    rx.hello(link, control=False)
    with pytest.raises(rx.RadioRefused) as e:
        link.request(T.SUBSCRIBE, struct.pack("<BBH", max(Stream) + 1, 1, 0), {T.SUBSCRIBED})
    assert e.value.code == Err.BAD_VALUE

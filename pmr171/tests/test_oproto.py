# SPDX-License-Identifier: GPL-3.0-or-later
"""The open protocol's client codec, and the shared vectors firmware/oproto's tests read too.

Run this file as a script to write firmware/oproto/vectors.json again after a change to the protocol.
"""
import json
import struct
import sys
from pathlib import Path

import pytest

from pmr171 import build, Cmd
from pmr171.oproto import (SYNC, T, Err, Link, Stream, OprotoError, Decoder, decode_payload, encode,
                           encode_payload, frame, needs_control, ptt_lapsed, ptt_repeat_due, reduce_points,
                           stream_clamp, IDLE_MS, PAYLOAD_MAX)

VECTORS = Path(__file__).resolve().parents[2] / "firmware" / "oproto" / "vectors.json"
BYTE_FIELDS = ("points", "samples")

# made-up values only
SPECS = [
    ("hello", T.HELLO, 1, {"major": 1, "minor": 0, "max_payload": 1024, "name": "web app, Chrome"}),
    ("hello_ack", T.HELLO_ACK, 1, {"major": 1, "minor": 0, "max_payload": 1024, "model": 6, "variant": 0,
                                   "caps": 0x1FF, "access": 0}),
    ("bye", T.BYE, 2, {}),
    ("ping", T.PING, 255, {"token": 0xDEADBEEF}),
    ("pong", T.PONG, 255, {"token": 0xDEADBEEF}),
    ("error", T.ERROR, 9, {"code": 1, "about_type": 0x7F, "about_seq": 9, "detail": 0}),
    ("control", T.CONTROL, 4, {"want": 1}),
    ("access", T.ACCESS, 0, {"access": 2, "reason": 1}),
    ("state_get", T.STATE_GET, 5, {}),
    ("state", T.STATE, 5, {"rx_hz": 14074000, "tx_hz": 14074000, "mode": 7, "flags": 0x20, "filter_hz": 3000,
                           "power_dw": 50}),
    ("state_set_some", T.STATE_SET, 6, {"mask": 0x15, "rx_hz": 7074000, "mode": 6, "power_dw": 100}),
    ("state_set_all", T.STATE_SET, 6, {"mask": 0x1F, "rx_hz": 145500000, "tx_hz": 145500000, "mode": 5,
                                       "filter_hz": 12500, "power_dw": 50}),
    ("meters", T.METERS, 0, {"signal_dbm_x10": -1234, "fwd_dw": 0, "swr_x100": 150, "battery_mv": 12100,
                             "pa_temp_x10": -50}),
    ("subscribe", T.SUBSCRIBE, 7, {"stream": 3, "rate": 10, "points": 512}),
    ("subscribed", T.SUBSCRIBED, 7, {"stream": 3, "rate": 10, "points": 256}),
    ("ptt_on", T.PTT, 8, {"on": 1}),
    ("ptt_off", T.PTT, 9, {"on": 0}),
    ("ptt_state", T.PTT_STATE, 8, {"on": 0, "reason": 1, "txcheck": 4}),
    ("spectrum_512", T.SPECTRUM, 0, {"frame": 65535, "centre_hz": 145500000, "span_hz": 48000,
                                     "floor_dbm_x10": -1400, "step_x10": 5,
                                     "points": bytes((i * 7) & 0xFF for i in range(512))}),
    ("spectrum_32", T.SPECTRUM, 1, {"frame": 0, "centre_hz": 7074000, "span_hz": 24000, "floor_dbm_x10": -1300,
                                    "step_x10": 10, "points": bytes(range(0, 256, 8))}),
    ("text", T.TEXT, 0, {"source": 4, "flags": 1, "text": "CQ TEST ÉTÉ"}),
    ("text_send", T.TEXT_SEND, 10, {"target": 1, "flags": 1, "text": "CQ TEST"}),
    ("mem_get", T.MEM_GET, 11, {"index": 199}),
    ("mem", T.MEM, 11, {"index": 199, "flags": 1, "rx_hz": 146520000, "tx_hz": 146520000, "mode": 5,
                        "tone_dhz": 1000, "name": "Simplex"}),
    ("mem_set", T.MEM_SET, 12, {"index": 3, "flags": 1, "rx_hz": 7074000, "tx_hz": 7074000, "mode": 7,
                                "tone_dhz": 0, "name": ""}),
    ("log_get", T.LOG_GET, 13, {"first": 10, "count": 5}),
    ("log_rec", T.LOG_REC, 13, {"number": 10, "adif": "<CALL:6>X1TEST<BAND:3>40m<MODE:3>FT8<EOR>"}),
    ("log_end", T.LOG_END, 13, {"next": 15}),
    ("log_add", T.LOG_ADD, 14, {"adif": "<CALL:6>X1TEST<EOR>"}),
    ("audio", T.AUDIO, 0, {"counter": 9, "format": 1,
                           "samples": struct.pack("<8h", 0, 1000, -1000, 32767, -32768, 1, -1, 0)}),
]

_PING = encode(T.PING, 3, {"token": 1})
BAD = [
    ("bad_crc", _PING[:-1] + bytes((_PING[-1] ^ 1,))),
    ("too_long", SYNC + b"\x01\x04" + bytes(8)),
    ("truncated", _PING[:-1]),
    ("stock_cat", build(Cmd.STATUS)),
]


def _to_json(f):
    return {k: (v.hex() if isinstance(v, bytes) else v) for k, v in f.items()}


def _from_json(f):
    return {k: (bytes.fromhex(v) if k in BYTE_FIELDS and isinstance(v, str) else v) for k, v in f.items()}


def vectors_text():
    lines = [json.dumps({"name": n, "expect": "ok", "type": int(t), "seq": s, "frame": encode(t, s, f).hex(),
                         "fields": _to_json(f)}) for n, t, s, f in SPECS]
    lines += [json.dumps({"name": n, "expect": n, "frame": fr.hex()}) for n, fr in BAD]
    return ('{"protocol": "1.0", "spec": "docs/protocol.md", "vectors": [\n' + ",\n".join(lines) + "\n]}\n")


def _vectors():
    return json.loads(VECTORS.read_text())["vectors"]


def test_vectors_file_is_current():
    assert VECTORS.read_text() == vectors_text()


def test_vectors_both_ways():
    ok = [v for v in _vectors() if v["expect"] == "ok"]
    assert len(ok) == len(SPECS)
    for v in ok:
        fields, fr = _from_json(v["fields"]), bytes.fromhex(v["frame"])
        assert encode(v["type"], v["seq"], fields) == fr, v["name"]
        got = Decoder().feed(fr)
        assert len(got) == 1 and got[0][:2] == (v["type"], v["seq"]), v["name"]
        assert decode_payload(v["type"], got[0][2]) == fields, v["name"]
    assert {v["type"] for v in ok} == {int(t) for t in T}


def test_bad_vectors_make_no_frame():
    bad = [v for v in _vectors() if v["expect"] != "ok"]
    assert {v["expect"] for v in bad} == {"bad_crc", "too_long", "truncated", "stock_cat"}
    for v in bad:
        assert Decoder().feed(bytes.fromhex(v["frame"])) == [], v["name"]


def test_frame_layout():
    f = encode(T.PING, 1, {"token": 0x01020304})
    assert f[:6] == b"\xC3\x5A\x04\x00\x04\x01" and f[6:10] == b"\x04\x03\x02\x01" and len(f) == 12
    assert len(encode(T.BYE, 0)) == 8


def test_decoder_resyncs():
    a, b = encode(T.PING, 1, {"token": 5}), encode(T.PING, 2, {"token": 6})
    junk = bytes((i * 37 + 0xC3) & 0xFF for i in range(64))
    d = Decoder()
    got = d.feed(junk + SYNC + b"\x10\x00" + a + b + junk + a)
    assert [g[1] for g in got] == [1, 2, 1] and d.bad_crc == 1
    d = Decoder()
    assert d.feed(SYNC + b"\x01\x04") == [] and d.bad_len == 1 and not d.buf
    d = Decoder()
    assert d.feed(a[:-1], 100) == [] and d.busy(100 + IDLE_MS - 1) and not d.busy(100 + IDLE_MS)
    assert [g[1] for g in d.feed(b, 100 + IDLE_MS)] == [2] and d.idle_drops == 1
    d = Decoder()
    assert [g[1] for g in d.feed(a[:-3]) + d.feed(b)] == [2] and d.bad_crc == 1
    d = Decoder()
    assert sum((d.feed(bytes((x,))) for x in a + b), []) == [(T.PING, 1, a[6:10]), (T.PING, 2, b[6:10])]


def test_payload_errors():
    def code(t, p):
        with pytest.raises(OprotoError) as e:
            decode_payload(t, p)
        return e.value.code
    assert code(T.STATE, bytes(13)) == Err.BAD_LENGTH
    assert code(T.STATE_SET, b"\x05\x01\x02\x03\x04") == Err.BAD_LENGTH
    assert code(T.STATE_SET, b"\x20") == Err.BAD_VALUE
    assert code(T.PTT, b"\x02") == Err.BAD_VALUE
    assert code(T.HELLO, b"\x01\x00\x3f\x00\x00") == Err.BAD_VALUE
    assert code(T.HELLO, b"\x01\x00\x00\x04\x05ab") == Err.BAD_LENGTH
    assert code(T.SPECTRUM, bytes(13) + b"\x01\x02") == Err.BAD_VALUE
    assert code(0x7F, b"") == Err.UNKNOWN_TYPE
    assert decode_payload(T.PTT, b"\x01\x09\x09") == {"on": 1}          # a later minor's extra bytes
    with pytest.raises(OprotoError):
        encode_payload(T.HELLO, {"major": 1, "max_payload": 64, "name": "x" * 33})
    with pytest.raises(OprotoError):
        encode_payload(T.AUDIO, {"format": 1, "samples": bytes(PAYLOAD_MAX - 2)})
    with pytest.raises(OprotoError):
        frame(T.AUDIO, 0, bytes(PAYLOAD_MAX + 1))


def test_needs_control():
    assert needs_control(T.PTT, {"on": 1}) and not needs_control(T.PTT, {"on": 0})
    assert needs_control(T.STATE_SET, {}) and not needs_control(T.STATE_GET, {})


def test_reducer_both_ends():
    src = bytearray(i & 0x3F for i in range(512))
    src[300] = 200
    assert reduce_points(bytes(src), 512) == bytes(src)
    r32 = reduce_points(bytes(src), 32)
    assert list(r32) == [200 if i == 300 // 16 else (i * 16 + 15) & 0x3F for i in range(32)]
    r100 = reduce_points(bytes(src), 100)
    assert r100[300 * 100 // 512] == 200 and r100.count(200) == 1
    for n in (31, 513):
        with pytest.raises(OprotoError):
            reduce_points(bytes(src), n)


def test_stream_budget():
    assert stream_clamp(Link.BT, Stream.SPECTRUM, 25, 512) == (14, 512)
    assert stream_clamp(Link.BT, Stream.SPECTRUM, 25, 256) == (25, 256)
    assert stream_clamp(Link.USB, Stream.SPECTRUM, 30, 512) == (30, 512)
    assert stream_clamp(Link.LAN, Stream.SPECTRUM, 50, 10) == (30, 32)
    assert stream_clamp(Link.USB, Stream.METERS, 10, 600) == (10, 0)


def test_ptt_times():
    assert not ptt_repeat_due(1000, 1249) and ptt_repeat_due(1000, 1250)
    assert not ptt_lapsed(1000, 1999) and ptt_lapsed(1000, 2000)


if __name__ == "__main__":
    VECTORS.write_text(vectors_text())
    print(f"wrote {VECTORS}", file=sys.stderr)

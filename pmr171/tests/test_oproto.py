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
                           stream_clamp, IDLE_MS, PAYLOAD_MAX, TAG_OF, bitmap, chan_parse, chan_tags, FT8_DAY_MS, FT8_LAST)

VECTORS = Path(__file__).resolve().parents[2] / "firmware" / "oproto" / "vectors.json"
BYTE_FIELDS = ("points", "samples", "body", "raw", "extra", "tones", "dcs", "pixels", "master", "sha256", "first", "data")

# made-up values only
SPECS = [
    ("hello", T.HELLO, 1, {"major": 1, "minor": 0, "max_payload": 1024, "name": "web app, Chrome"}),
    ("hello_ack", T.HELLO_ACK, 1, {"major": 1, "minor": 0, "max_payload": 1024, "model": 6, "variant": 0,
                                   "caps": 0x1FF, "access": 0}),
    ("bye", T.BYE, 2, {}),
    ("ping", T.PING, 255, {"token": 0xDEADBEEF}),
    ("pong", T.PONG, 255, {"token": 0xDEADBEEF}),
    ("pong_counts", T.PONG, 9, {"token": 7, "too_big": 2, "bad_crc": 1, "bad_len": 0, "idle_drops": 300}),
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
    ("subscribe_iq", T.SUBSCRIBE, 7, {"stream": 7, "rate": 1, "points": 0}),     # test_streams_glue.c sends these bytes too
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
    ("chan_info_get", T.CHAN_INFO_GET, 20, {}),
    ("chan_info", T.CHAN_INFO, 20, {"count": 1000, "name_len": 12, "raw_len": 116,
                                    "fields": sum(1 << t for t in (1, 2, 3, 4, 5, 8, 12)) | 1 << 31,
                                    "tones": bitmap(range(55), 7), "dcs": bitmap((0, 1, 103), 13),
                                    "ranges": [[1800000, 54000000], [144000000, 148000000], [430000000, 450000000]],
                                    "power_dw": [10, 50, 200]}),
    ("chan_read", T.CHAN_READ, 21, {"first": 0, "count": 1000}),
    ("chan", T.CHAN, 21, {"index": 0, "rx_hz": 146520000, "tx_hz": 146520000, "mode": 5, "rx_tone": 0,
                          "tx_tone": 1000, "name": "Simplex", "flags": 1, "raw": bytes(8) + bytes((1, 2, 3))}),
    ("chan_dmr", T.CHAN, 21, {"index": 5, "rx_hz": 438500000, "tx_hz": 430900000, "mode": 9, "dmr_own": 1234567,
                              "dmr_call": 91, "dmr_type": 0, "dmr_cc": 1, "dmr_slot": 1,
                              "extra": bytes((0x40, 2, 9, 9))}),
    ("chan_end", T.CHAN_END, 21, {"next": 1000}),
    ("chan_set", T.CHAN_SET, 22, {"index": 7, "rx_hz": 147000000, "rx_dcs": 0o23, "tx_dcs": 0o23 | 0x8000,
                                  "power": 2, "step_hz": 12500, "offset_hz": 600000}),
    ("log_get", T.LOG_GET, 13, {"first": 10, "count": 5}),
    ("log_rec", T.LOG_REC, 13, {"number": 10, "adif": "<CALL:6>X1TEST<BAND:3>40m<MODE:3>FT8<EOR>"}),
    ("log_end", T.LOG_END, 13, {"next": 15}),
    ("log_add", T.LOG_ADD, 14, {"adif": "<CALL:6>X1TEST<EOR>"}),
    ("audio", T.AUDIO, 0, {"counter": 9, "format": 1,
                           "samples": struct.pack("<8h", 0, 1000, -1000, 32767, -32768, 1, -1, 0)}),
    # 1.1, settings-proto
    ("spectrum_dbm", T.SPECTRUM, 2, {"frame": 3, "centre_hz": 7074000, "span_hz": 24000, "floor_dbm_x10": -1300,
                                     "step_x10": 5, "points": bytes(range(0, 64, 2)), "scale": 1}),
    ("text_send_clear", T.TEXT_SEND, 15, {"target": 1, "flags": 2, "text": ""}),
    ("text_state_get", T.TEXT_STATE_GET, 16, {"target": 1}),
    ("text_state", T.TEXT_STATE, 16, {"target": 1, "wpm": 22, "queued": 12, "room": 244}),
    ("text_state_stops", T.TEXT_STATE, 16, {"target": 1, "wpm": 22, "queued": 0, "room": 256, "stops": 255}),
    ("text_send_olivia", T.TEXT_SEND, 19, {"target": 4, "flags": 1, "text": "CQ"}),
    ("text_state_get_olivia", T.TEXT_STATE_GET, 20, {"target": 4}),
    ("text_send_hell", T.TEXT_SEND, 21, {"target": 5, "flags": 1, "text": "CQ"}),
    ("text_state_get_hell", T.TEXT_STATE_GET, 22, {"target": 5}),
    ("key", T.KEY, 17, {"key": 0x10, "action": 0, "steps": 0}),
    ("key_turn", T.KEY, 18, {"key": 0x20, "action": 3, "steps": -5}),
    ("key_done", T.KEY_DONE, 17, {"key": 0x10, "action": 0}),
    ("menu_read", T.MENU_READ, 23, {"first": 0, "count": 500}),
    ("menu_item", T.MENU_ITEM, 23, {"item": 12, "parent": 3, "kind": 2, "flags": 3, "label": "TX audio gain"}),
    ("menu_end", T.MENU_END, 23, {"next": 120}),
    ("set_get", T.SET_GET, 24, {"item": 12}),
    ("setting", T.SETTING, 24, {"item": 12, "flags": 1, "value": -12, "min": -20, "max": 10, "text": "-12 dB"}),
    ("set_step", T.SET_STEP, 25, {"item": 12, "steps": -2}),
    ("set_value", T.SET_VALUE, 26, {"item": 12, "value": 5}),
    # 1.2, ft8-rx
    ("ft8_ctl", T.FT8_CTL, 27, {"mode": 1}),
    ("ft8_ctl_olivia", T.FT8_CTL, 27, {"mode": 8}),
    ("ft8_clock", T.FT8_CLOCK, 28, {"utc_ms": FT8_DAY_MS - 1}),
    ("ft8_state", T.FT8_STATE, 28, {"mode": 2, "clock": 2, "utc_ms": 45000, "slice_cycles": 9600000}),
    ("ft8_list", T.FT8_LIST, 0, {"slot": 5759, "mode": 1, "flags": FT8_LAST,
                                 "lines": [{"snr": -14, "dt_cs": -12, "hz": 1234, "kind": 1, "text": "CQ VE1ABC FN74"},
                                           {"snr": 5, "dt_cs": 30, "hz": 2900, "kind": 5, "text": "K1ABC W9XYZ R-09"}]}),
    # js8-link
    ("js8_ctl", T.JS8_CTL, 40, {"mode": 1, "offset_ms": -250}),
    ("js8_send_text", T.JS8_SEND, 42, {"action": 1, "value": 1500, "text": "K1ABC SNR?"}),
    ("js8_send_auto", T.JS8_SEND, 43, {"action": 4, "value": 3, "text": ""}),
    ("js8_tx", T.JS8_TX, 0, {"run": 3, "frame": 2, "frames": 3, "stop": 0, "flags": 0, "hz": 1500, "wd_s": 360,
                             "text": "@ALLCALL HELLO FROM THE RADIO"}),
    ("js8_list", T.JS8_LIST, 0, {"slot": 5759, "sub": 0, "flags": FT8_LAST,
                                 "lines": [{"snr": -12, "dt_cs": 5, "hz": 1500, "bits": 1, "text": "Q2Bm4Fw9xY+-"}]}),
    ("js8_msg", T.JS8_MSG, 0, {"sub": 0, "flags": 4, "snr": -8, "hz": 1500, "slot": 5759, "cmd": 255, "num": 0,
                               "from": "VE1ABC", "to": "W9XYZ", "grid": "FN74", "text": "HELLO THERE"}),
    ("js8_table_ask", T.JS8_TABLE, 41, {"table": 2, "ask": True}),
    ("js8_table", T.JS8_TABLE, 0, {"table": 0, "ask": False, "flags": 1,
                                   "rows": [{"cmd": 255, "flags": 0, "snr": -10, "hz": 1200, "age_s": 90, "call": "VE1ABC", "text": "FN74"}]}),
    # 1.3, ft8-tx
    ("ft8_station", T.FT8_STATION, 31, {"station": "VE1ABC FN74"}),
    ("ft8_station_clear", T.FT8_STATION, 31, {"station": ""}),
    ("ft8_send_cq", T.FT8_SEND, 32, {"action": 1, "parity": 0, "hz": 1500, "text": ""}),
    ("ft8_send_answer", T.FT8_SEND, 33, {"action": 2, "parity": 1, "hz": 1234, "text": "CQ W9XYZ EN37"}),
    ("ft8_tx", T.FT8_TX, 0, {"run": 3, "step": 2, "stop": 0, "parity": 1, "hz": 1234, "wd_s": 360, "text": "W9XYZ VE1ABC FN74"}),
    ("gps", T.GPS, 0, {"fix": 1, "flags": 0x3F, "sats": 9, "lat_e7": 446500000, "lon_e7": -636000000, "alt_dm": -125,
                       "speed_dkmh": 102, "course_dd": 547, "year": 2027, "month": 1, "day": 1, "utc_ms": 1000, "grid": "FN84ep86"}),
    ("gps_none", T.GPS, 1, {"fix": 0, "flags": 0, "sats": 0, "lat_e7": 0, "lon_e7": 0, "alt_dm": 0,
                            "speed_dkmh": 0, "course_dd": 0, "year": 0, "month": 0, "day": 0, "utc_ms": 0, "grid": ""}),
    ("ft8_list_empty", T.FT8_LIST, 0, {"slot": 0, "mode": 2, "flags": 0, "lines": []}),
    ("decode_navtex_text", T.DECODE, 0, {"decoder": 1, "kind": 0, "raw": b"GALE WARNING*\n"}),
    ("decode_navtex_start", T.DECODE, 0, {"decoder": 1, "kind": 1, "raw": bytes((ord("K"), ord("A"), 42))}),
    ("decode_navtex_end", T.DECODE, 0, {"decoder": 1, "kind": 2, "raw": struct.pack("<BHH", 1, 312, 2)}),
    ("decode_dsc_call", T.DECODE, 0, {"decoder": 2, "kind": 3, "raw": bytes.fromhex("18444953545245535320323332303030313233302046495245707000007f646d000000000000000000000032333230303031323330303531323334353637383132333400")}),
    ("decode_hell", T.DECODE, 0, {"decoder": 3, "kind": 4, "raw": struct.pack("<I", 70000) + bytes(range(0, 28 * 9, 9))}),
]



def _ax25(dest, src, digis, info, h=0):
    """A UI frame without its FCS; the first h digipeaters marked as used."""
    calls = [dest, src] + digis
    out = b""
    for i, c in enumerate(calls):
        call, _, ssid = c.partition("-")
        out += bytes(ord(x) << 1 for x in call.ljust(6))
        out += bytes((0x60 | int(ssid or 0) << 1 | (0x80 if i == 0 or (i >= 2 and i - 2 < h) else 0) | (i == len(calls) - 1),))
    return out + b"\x03\xf0" + info


_PKT = _ax25("APZ171", "N0CALL-9", ["WIDE1-1", "WIDE2-1"], b"!4903.50N/07201.75W-Test 001234")
SPECS += [
    ("packet_aprs", T.PACKET, 0, {"port": 0, "flags": 0, "raw": _PKT}),
    ("packet_compressed", T.PACKET, 0, {"port": 0, "flags": 0, "raw": _ax25("APZ171", "N0CALL-7", ["N0DIGI-1", "WIDE2-1"], b"=/5L!!<*e7>7P[made-up", h=1)}),
    ("packet_send", T.PACKET, 31, {"port": 0, "flags": 1, "raw": bytes.fromhex("82a0b4626e62e09c608682989872ae92888a624062ae92888a64406303f0") + b"!4530.00N/07315.00W>"}),
]

_PING = encode(T.PING, 3, {"token": 1})
BAD = [
    ("bad_crc", _PING[:-1] + bytes((_PING[-1] ^ 1,))),
    ("too_long", SYNC + b"\x01\x04" + bytes(8)),
    ("truncated", _PING[:-1]),
    ("stock_cat", build(Cmd.STATUS)),
]
_IX = b"\x07\x00"
# frames that decode but whose payload is refused: (name, error, type, payload)
BAD_PAYLOAD = [
    ("chan_set_tag_size", "bad_length", T.CHAN_SET, _IX + bytes((1, 3, 1, 2, 3))),
    ("chan_set_past_end", "bad_length", T.CHAN_SET, _IX + bytes((8, 10)) + b"abc"),
    ("chan_set_no_index", "bad_length", T.CHAN_SET, b"\x07"),
    ("chan_set_mode", "bad_value", T.CHAN_SET, _IX + bytes((3, 1, 11))),
    ("chan_set_twice", "bad_value", T.CHAN_SET, _IX + bytes((1, 4)) + bytes(4) + bytes((1, 4)) + bytes(4)),
    ("chan_set_name", "bad_value", T.CHAN_SET, _IX + bytes((8, 3)) + b"a\x07b"),
    ("chan_set_slot", "bad_value", T.CHAN_SET, _IX + bytes((0x14, 1, 3))),
    ("chan_read_none", "bad_value", T.CHAN_READ, bytes(4)),
    ("menu_read_none", "bad_value", T.MENU_READ, bytes(4)),
    ("menu_item_kind", "bad_value", T.MENU_ITEM, struct.pack("<HHBBB", 1, 0, 7, 0, 0)),
    ("menu_item_label", "bad_value", T.MENU_ITEM, struct.pack("<HHBBB", 1, 0, 1, 0, 33) + b"x" * 33),
    ("setting_short", "bad_length", T.SETTING, struct.pack("<HBiiiB", 1, 1, 0, 0, 0, 4) + b"ab"),
    ("set_step_zero", "bad_value", T.SET_STEP, struct.pack("<Hb", 1, 0)),
    ("set_value_short", "bad_length", T.SET_VALUE, b"\x01\x00\x05"),
    ("key_action", "bad_value", T.KEY, bytes((0x10, 4, 0))),
    ("key_turn_zero", "bad_value", T.KEY, bytes((0x20, 3, 0))),
    ("text_state_get_target", "bad_value", T.TEXT_STATE_GET, bytes((6,))),   # 4 is Olivia's, 5 Feld Hell's
    ("text_send_target", "bad_value", T.TEXT_SEND, b"\x06\x01CQ"),
    ("ft8_ctl_mode", "bad_value", T.FT8_CTL, bytes((3,))),
    ("ft8_ctl_mode_7", "bad_value", T.FT8_CTL, bytes((7,))),
    ("ft8_ctl_mode_9", "bad_value", T.FT8_CTL, bytes((9,))),
    ("ft8_clock_day", "bad_value", T.FT8_CLOCK, struct.pack("<I", FT8_DAY_MS)),
    ("ft8_state_half_count", "bad_length", T.FT8_STATE, struct.pack("<BBIH", 1, 0, 45000, 7)),
    ("pong_counts_short", "bad_length", T.PONG, struct.pack("<III", 7, 2, 1)),
    ("ft8_list_mode", "bad_value", T.FT8_LIST, struct.pack("<HBBB", 1, 0, 1, 0)),
    ("ft8_list_short", "bad_length", T.FT8_LIST, struct.pack("<HBB", 1, 1, 1)),
    ("ft8_list_line", "bad_length", T.FT8_LIST, struct.pack("<HBBB", 1, 1, 1, 1) + struct.pack("<bhHBB", 0, 0, 0, 0, 4) + b"abc"),
    ("ft8_list_text_max", "bad_length", T.FT8_LIST, struct.pack("<HBBB", 1, 1, 1, 1) + struct.pack("<bhHBB", 0, 0, 0, 0, 36) + b"x" * 36),
    ("ft8_list_past_lines", "bad_length", T.FT8_LIST, struct.pack("<HBBB", 1, 1, 1, 0) + b"\x00"),
    ("ft8_send_action", "bad_value", T.FT8_SEND, struct.pack("<BBH", 4, 0, 1500)),
    ("ft8_send_parity", "bad_value", T.FT8_SEND, struct.pack("<BBH", 1, 2, 1500)),
    ("ft8_send_short", "bad_length", T.FT8_SEND, struct.pack("<BB", 1, 0)),
    ("ft8_station_long", "bad_value", T.FT8_STATION, b"VE1ABC/QRP1 FN74XX"),
    ("ft8_tx_short", "bad_length", T.FT8_TX, struct.pack("<BBBBH", 0, 0, 0, 0, 1500)),
    ("gps_short", "bad_length", T.GPS, struct.pack("<BBBii", 1, 0, 5, 0, 0)),
    ("gps_grid_long", "bad_value", T.GPS, struct.pack("<BBBiiiHHHBBI", 1, 0, 5, 0, 0, 0, 0, 0, 2027, 1, 1, 0) + b"FN84ep86X"),
    ("decode_short", "bad_length", T.DECODE, b"\x01"),
    ("decode_decoder", "bad_value", T.DECODE, b"\x04\x00abc"),
    ("decode_kind", "bad_value", T.DECODE, b"\x03\x00abc"),
    ("decode_start_short", "bad_length", T.DECODE, b"\x01\x01KA"),
    ("decode_dsc_info", "bad_length", T.DECODE, b"\x02\x03" + bytes.fromhex("18444953545245535320323332303030313233302046495245707000007f646d000000000000000000000032333230303031323330303531323334353637383132333400")[:-1] + b"\x01"),
    ("decode_hell_part", "bad_length", T.DECODE, b"\x03\x04" + bytes(4 + 13)),
    ("packet_short", "bad_length", T.PACKET, b"\x00\x00" + _PKT[:14]),
    ("packet_long", "bad_length", T.PACKET, b"\x00\x00" + _PKT + bytes(329 - len(_PKT))),
    ("packet_port", "bad_value", T.PACKET, b"\x01\x00" + _PKT),
    ("packet_flags", "bad_value", T.PACKET, b"\x00\x02" + _PKT),
    ("js8_ctl_mode", "bad_value", T.JS8_CTL, struct.pack("<Bh", 5, 0)),
    ("js8_ctl_offset", "bad_value", T.JS8_CTL, struct.pack("<Bh", 1, 5001)),
    ("js8_ctl_short", "bad_length", T.JS8_CTL, b"\x01"),
    ("js8_send_action", "bad_value", T.JS8_SEND, struct.pack("<BH", 5, 1500)),
    ("js8_send_auto_bits", "bad_value", T.JS8_SEND, struct.pack("<BH", 4, 0x80)),
    ("js8_send_short", "bad_length", T.JS8_SEND, b"\x01\x00"),
    ("js8_tx_short", "bad_length", T.JS8_TX, struct.pack("<BBBBBH", 3, 1, 1, 0, 0, 1500)),
    ("js8_list_sub", "bad_value", T.JS8_LIST, struct.pack("<HBBB", 1, 4, 1, 0)),
    ("js8_list_text_max", "bad_length", T.JS8_LIST, struct.pack("<HBBB", 1, 0, 1, 1) + struct.pack("<bhHBB", 0, 0, 0, 0, 13) + b"x" * 13),
    ("js8_msg_short", "bad_length", T.JS8_MSG, struct.pack("<BBbHHB", 0, 0, 0, 0, 0, 255)),
    ("js8_msg_call", "bad_value", T.JS8_MSG, struct.pack("<BBbHHBh", 0, 0, 0, 0, 0, 255, 0) + b"\x0c" + b"A" * 12 + b"\x00\x00"),
    ("js8_msg_past", "bad_length", T.JS8_MSG, struct.pack("<BBbHHBh", 0, 0, 0, 0, 0, 255, 0) + b"\x05AB"),
    ("js8_table_kind", "bad_value", T.JS8_TABLE, b"\x03"),
    ("js8_table_two", "bad_length", T.JS8_TABLE, b"\x00\x01"),
    ("js8_table_row", "bad_length", T.JS8_TABLE, b"\x00\x01\x01" + struct.pack("<BBbHIB", 255, 0, 0, 0, 0, 3) + b"AB"),
]


def _to_json(f):
    return {k: (v.hex() if isinstance(v, bytes) else v) for k, v in f.items()}


def _from_json(f):
    return {k: (bytes.fromhex(v) if k in BYTE_FIELDS and isinstance(v, str) else v) for k, v in f.items()}


def vectors_text():
    lines = [json.dumps({"name": n, "expect": "ok", "type": int(t), "seq": s, "frame": encode(t, s, f).hex(),
                         "fields": _to_json(f)}) for n, t, s, f in SPECS]
    lines += [json.dumps({"name": n, "expect": n, "frame": fr.hex()}) for n, fr in BAD]
    lines += [json.dumps({"name": n, "expect": "ok", "type": int(t), "seq": s, "frame": encode(t, s, f).hex(),
                          "fields": _to_json(f)}) for n, t, s, _, f in SPECS_14 + SPECS_A]
    lines += [json.dumps({"name": n, "expect": "ok", "type": int(t), "seq": s, "frame": encode(t, s, f).hex(),
                          "fields": _to_json(f)}) for n, t, s, f in SPECS_15 + SPECS_SCAN]
    lines += [json.dumps({"name": n, "expect": "ok", "type": int(t), "seq": s, "frame": encode(t, s, f).hex(),
                          "fields": _to_json(f)}) for n, t, s, _, f in SPECS_16]
    lines += [json.dumps({"name": n, "expect": e, "type": int(t), "seq": 30, "frame": frame(t, 30, p).hex()})
              for n, e, t, p in BAD_PAYLOAD + BAD_PAYLOAD_14 + BAD_PAYLOAD_15 + BAD_PAYLOAD_16 + BAD_PAYLOAD_SCAN]
    return ('{"protocol": "1.5", "spec": "docs/protocol.md", "vectors": [\n' + ",\n".join(lines) + "\n]}\n")


def _vectors():
    return json.loads(VECTORS.read_text())["vectors"]


def test_vectors_file_is_current():
    assert VECTORS.read_text() == vectors_text()


def test_vectors_both_ways():
    ok = [v for v in _vectors() if v["expect"] == "ok"]
    assert len(ok) == len(SPECS) + len(SPECS_14) + len(SPECS_A) + len(SPECS_15) + len(SPECS_16) + len(SPECS_SCAN)
    for v in ok:
        fields, fr = _from_json(v["fields"]), bytes.fromhex(v["frame"])
        assert encode(v["type"], v["seq"], fields) == fr, v["name"]
        got = Decoder().feed(fr)
        assert len(got) == 1 and got[0][:2] == (v["type"], v["seq"]), v["name"]
        assert decode_payload(v["type"], got[0][2]) == fields, v["name"]
    assert {v["type"] for v in ok} == {int(t) for t in T}   # 1.4: every message has a good vector


def test_bad_vectors_make_no_frame():
    bad = [v for v in _vectors() if v["expect"] not in ("ok", "bad_length", "bad_value")]
    assert {v["expect"] for v in bad} == {"bad_crc", "too_long", "truncated", "stock_cat"}
    for v in bad:
        assert Decoder().feed(bytes.fromhex(v["frame"])) == [], v["name"]


def test_bad_payload_vectors_refused():
    bad = [v for v in _vectors() if v["expect"] in ("bad_length", "bad_value")]
    assert len(bad) == len(BAD_PAYLOAD) + len(BAD_PAYLOAD_14) + len(BAD_PAYLOAD_15) + len(BAD_PAYLOAD_16) + len(BAD_PAYLOAD_SCAN)
    for v in bad:
        got = Decoder().feed(bytes.fromhex(v["frame"]))
        assert len(got) == 1, v["name"]
        with pytest.raises(OprotoError) as e:
            decode_payload(v["type"], got[0][2])
        assert e.value.code == {"bad_length": Err.BAD_LENGTH, "bad_value": Err.BAD_VALUE}[v["expect"]], v["name"]


def test_tx_state_decodes():
    """link-keyed-2: TX_STATE (0x34) from the radio while keyed is read, not refused as an unknown type."""
    p = bytes((5, 0x81)) + struct.pack("<HHHHHHhHIBB", 1200, 0, 1000, 50, 2, 130, -32768, 13800, 14074000, 7, 0)
    assert len(p) == 24
    got = Decoder().feed(frame(T.TX_STATE, 0, p))
    assert len(got) == 1 and got[0][:2] == (T.TX_STATE, 0)
    f = decode_payload(got[0][0], got[0][2])
    assert (f["band"], f["pins"], f["tx_hz"], f["pa_temp_x10"], f["supply_mv"]) == (5, 0x81, 14074000, -32768, 13800)
    with pytest.raises(OprotoError):
        decode_payload(T.TX_STATE, p[:23])


def test_ft8_state_from_an_older_radio():
    assert decode_payload(T.FT8_STATE, struct.pack("<BBI", 1, 1, 45000)) == {"mode": 1, "clock": 1, "utc_ms": 45000}


def test_chan_tags_keep_unknown_and_order():
    f = {"name": "Rpt", "rx_hz": 1, "extra": bytes((0x55, 1, 7))}
    p = chan_tags(f)
    assert p[0] == TAG_OF["rx_hz"] and p.endswith(bytes((0x55, 1, 7)))
    assert chan_parse(p) == f
    assert chan_parse(bytes((3, 1, 99)), values=False) == {"mode": 99}   # what a radio sends may grow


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
    assert code(T.STATE_SET, b"\x80") == Err.BAD_VALUE   # 1.6: bits 0-5 known; app-hand: bit 6
    assert code(T.STATE_SET, b"\x20") == Err.BAD_LENGTH  # bit 5 with no step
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


# 1.4: name, type, seq, the frame (checked once against the C codec: the vectors file held these, 92 good), fields
SPECS_14 = [
    ("sat_list_ask", T.SAT_LIST, 50, "c35a0000aa326460", {"ask": True}),
    ("sat_list", T.SAT_LIST, 0, "c35a2000aa000201c8630000c086fd6a0b49535320285a415259412900000000000000000000c747", {"ask": False, "slots": [
        {"present": 1, "cat": 25544, "epoch_s": 1795000000, "name": "ISS (ZARYA)"},
        {"present": 0, "cat": 0, "epoch_s": 0, "name": ""}]}),
    ("sat_set", T.SAT_SET, 51, "c35a8f00ab33030349535331203235353434552039383036374120202032343030312e353030303030303020202e3030303136373137202030303030302d30202031303237302d33203020203930303632203235353434202035312e36343030203230382e393136332030303036333137202036392e39383632202032352e323930362031352e353030303030303020202020313995e7", {"slot": 3, "name": "ISS",
                                "line1": "1 25544U 98067A   24001.50000000  .00016717  00000-0  10270-3 0  9006",
                                "line2": "2 25544  51.6400 208.9163 0006317  69.9862  25.2906 15.50000000    19"}),
    ("sat_clear", T.SAT_CLEAR, 52, "c35a0100ac34ff01a4", {"slot": 255}),
    ("sat_ctl_track", T.SAT_CTL, 53, "c35a1700ad35010340bbb0088093a70801a00c9d1a006917dafa000000ca84", {"action": 1, "slot": 3, "down_hz": 145800000, "up_hz": 145200000, "pos": 1,
                                      "lat_e7": 446500000, "lon_e7": -636000000, "alt_dm": 250}),
    ("sat_ctl_stop", T.SAT_CTL, 54, "c35a1700ad360000000000000000000000000000000000000000000000d081", {"action": 0, "slot": 0, "down_hz": 0, "up_hz": 0, "pos": 0,
                                     "lat_e7": 0, "lon_e7": 0, "alt_dm": 0}),
    ("sat_state", T.SAT_STATE, 0, "c35a2900ae0001030102c30addffc0e9bfff1c0c0000acf4ffff40bbb0088093a7082487fd6a5088fd6a7c89fd6a3e05c8", {"state": 1, "slot": 3, "time_src": 1, "pos_src": 2, "az_x10": 2755, "el_x10": -35,
                                   "rate_mms": -4200000, "rx_hz": 3100, "tx_hz": -2900, "down_hz": 145800000,
                                   "up_hz": 145200000, "rise_s": 1795000100, "peak_s": 1795000400, "set_s": 1795000700,
                                   "peak_el": 62}),
    ("sstv_row", T.SSTV_ROW, 0, "c35a4601b0000703ef01e001000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3fe2d7", {"pic": 7, "mode": 3, "row": 495, "x0": 480, "pixels": bytes(i & 0xFF for i in range(320))}),
    ("sstv_send", T.SSTV_SEND, 55, "c35a0200b13701027351", {"action": 1, "mode": 2}),
    ("sstv_send_stop", T.SSTV_SEND, 56, "c35a0200b1380000316e", {"action": 0, "mode": 0}),
    ("sstv_put", T.SSTV_PUT, 57, "c35a0a00b23900000c00a0001ff8e00788d1", {"pic": 0, "mode": 0, "row": 12, "x0": 160, "pixels": bytes((0x1F, 0xF8, 0xE0, 0x07))}),
    ("sstv_tx", T.SSTV_TX, 0, "c35a0800b3000201280021000200244f", {"state": 2, "mode": 1, "want": 40, "row": 33, "late": 2}),
]


def test_sat_sstv_round_trip():
    for n, t, s, hexframe, f in SPECS_14:
        assert encode(t, s, f).hex() == hexframe, n
        got = Decoder().feed(bytes.fromhex(hexframe))
        assert len(got) == 1 and got[0][:2] == (int(t), s), n
        assert decode_payload(t, got[0][2]) == f, n
    assert {t for _, t, *_ in SPECS_14} == {T.SAT_LIST, T.SAT_SET, T.SAT_CLEAR, T.SAT_CTL, T.SAT_STATE,
                                            T.SSTV_ROW, T.SSTV_SEND, T.SSTV_PUT, T.SSTV_TX}


def test_sat_sstv_control_and_values():
    assert needs_control(T.SAT_SET, {}) and needs_control(T.SAT_CLEAR, {}) and needs_control(T.SSTV_PUT, {})
    assert needs_control(T.SAT_CTL, {"action": 1}) and not needs_control(T.SAT_CTL, {"action": 0})
    assert needs_control(T.TUNER_CTL, {"action": 1}) and not needs_control(T.TUNER_CTL, {"action": 0})
    assert needs_control(T.SSTV_SEND, {"action": 1}) and not needs_control(T.SSTV_SEND, {"action": 0})
    bad = [(T.SAT_CLEAR, b"\x10"), (T.SSTV_SEND, b"\x02\x00"), (T.SSTV_TX, bytes((5, 0)) + bytes(6)),
           (T.SSTV_PUT, bytes((0, 4, 0, 0, 0, 0, 0, 0))), (T.SSTV_ROW, bytes((0, 0, 0xF0, 1, 0, 0, 0, 0))),
           (T.SSTV_ROW, bytes((0, 0, 0, 0, 0xF0, 2, 0, 0))), (T.SAT_SET, bytes((16, 1, 65)) + bytes(138))]
    for t, p in bad:
        with pytest.raises(OprotoError) as e:
            decode_payload(t, p)
        assert e.value.code == Err.BAD_VALUE, t.name
    for t, p in ((T.SSTV_ROW, bytes(6)), (T.SSTV_PUT, bytes(7)), (T.SAT_SET, bytes((0, 1, 65))), (T.SAT_CTL, bytes(22))):
        with pytest.raises(OprotoError) as e:
            decode_payload(t, p)
        assert e.value.code == Err.BAD_LENGTH, t.name


# 1.4's catch-up: the key slots, the hop, crypt, tuner and noise states, TIME_SET, and WeFax. Frames checked by the C test through vectors.json.
SPECS_A = [
    ('key_list_ask', T.KEY_LIST, 60, 'c35a0000a03c616e', {'ask': True}),
    ('key_list', T.KEY_LIST, 0, 'c35a2600a00004012b1a094e45542d414c5048410000000001ffff0c313233343536373839303132000000004d5e', {'ask': False, 'slots': [{'present': 1, 'id': 6699, 'net': 'NET-ALPHA'}, {'present': 0, 'id': 0, 'net': ''}, {'present': 1, 'id': 65535, 'net': '123456789012'}, {'present': 0, 'id': 0, 'net': ''}]}),
    ('key_set', T.KEY_SET, 61, 'c35a2b00a13d02094e45542d414c504841000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1fd88e', {'slot': 2, 'net': 'NET-ALPHA', 'master': b'\x00\x01\x02\x03\x04\x05\x06\x07\x08\t\n\x0b\x0c\r\x0e\x0f\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\x1b\x1c\x1d\x1e\x1f'}),
    ('key_clear', T.KEY_CLEAR, 62, 'c35a0100a23e011a5e', {'slot': 1}),
    ('key_clear_all', T.KEY_CLEAR, 63, 'c35a0100a23ffffa63', {'slot': 255}),
    ('hop_state', T.HOP_STATE, 0, 'c35a1200a400010ae8030201bc8a67452301000007000000690d', {'on': 1, 'rate': 10, 'n': 1000, 'time': 2, 'synced': 1, 'slot': 1250999896764, 'refused': 7}),
    ('crypt_state', T.CRYPT_STATE, 0, 'c35a1000a5000103efbe02efbe090400000002000000cc0e', {'on': 1, 'slot': 3, 'id': 48879, 'last': 2, 'last_id': 48879, 'last_own': 9, 'bad_tags': 4, 'replays': 2}),
    ('time_set', T.TIME_SET, 64, 'c35a0a00a6407b5e56eea10100005000de05', {'utc_ms': 1795000000123, 'rtt_ms': 80}),
    ('tuner_state', T.TUNER_STATE, 0, 'c35a0700a80001047d00260001786a', {'state': 1, 'band': 4, 'swr_x100': 125, 'readings': 38, 'end': 1}),
    ('tuner_state_none', T.TUNER_STATE, 0, 'c35a0700a80000ff0000000000bc98', {'state': 0, 'band': 255, 'swr_x100': 0, 'readings': 0, 'end': 0}),
    ('tuner_state_end_top', T.TUNER_STATE, 0, 'c35a0700a800000600000000145713', {'state': 0, 'band': 6, 'swr_x100': 0, 'readings': 0, 'end': 20}),
    ('noise_state', T.NOISE_STATE, 0, 'c35a0a00a900150140e20100b0049600f681', {'flags': 21, 'nr_type': 1, 'nb_pulses': 123456, 'notch_hz': 1200, 'notch_bw_hz': 150}),
    ('wefax_line', T.WEFAX_LINE, 0, 'c35a4701b400052c011107000000070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5fc030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8bfc6cdd4dbe2e9f0f7fe050c131a21282f363d444b525960676e757c838a91989fa6adb4bbc2c9d0d7dee5ecf3fa01080f161d242b323940474e555c636a71787f868d949ba2a9b0b7bec5ccd3dae1e8eff6fd040b121920272e353c434a51585f666d747b828990979ea5acb3bac1c8cfd6dde4ebf2f900070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5fc030a11181f262d343b424950575e656c737a81888f969da4abb2b97855', {'pic': 5, 'line': 300, 'width': 1809, 'x0': 0, 'pixels': b'\x00\x07\x0e\x15\x1c#*18?FMT[bipw~\x85\x8c\x93\x9a\xa1\xa8\xaf\xb6\xbd\xc4\xcb\xd2\xd9\xe0\xe7\xee\xf5\xfc\x03\n\x11\x18\x1f&-4;BIPW^elsz\x81\x88\x8f\x96\x9d\xa4\xab\xb2\xb9\xc0\xc7\xce\xd5\xdc\xe3\xea\xf1\xf8\xff\x06\r\x14\x1b")07>ELSZahov}\x84\x8b\x92\x99\xa0\xa7\xae\xb5\xbc\xc3\xca\xd1\xd8\xdf\xe6\xed\xf4\xfb\x02\t\x10\x17\x1e%,3:AHOV]dkry\x80\x87\x8e\x95\x9c\xa3\xaa\xb1\xb8\xbf\xc6\xcd\xd4\xdb\xe2\xe9\xf0\xf7\xfe\x05\x0c\x13\x1a!(/6=DKRY`gnu|\x83\x8a\x91\x98\x9f\xa6\xad\xb4\xbb\xc2\xc9\xd0\xd7\xde\xe5\xec\xf3\xfa\x01\x08\x0f\x16\x1d$+29@GNU\\cjqx\x7f\x86\x8d\x94\x9b\xa2\xa9\xb0\xb7\xbe\xc5\xcc\xd3\xda\xe1\xe8\xef\xf6\xfd\x04\x0b\x12\x19 \'.5<CJQX_fmt{\x82\x89\x90\x97\x9e\xa5\xac\xb3\xba\xc1\xc8\xcf\xd6\xdd\xe4\xeb\xf2\xf9\x00\x07\x0e\x15\x1c#*18?FMT[bipw~\x85\x8c\x93\x9a\xa1\xa8\xaf\xb6\xbd\xc4\xcb\xd2\xd9\xe0\xe7\xee\xf5\xfc\x03\n\x11\x18\x1f&-4;BIPW^elsz\x81\x88\x8f\x96\x9d\xa4\xab\xb2\xb9'}),
    ('wefax_line_last', T.WEFAX_LINE, 0, 'c35a1001b400052c011107000501060b10151a1f24292e33383d42474c51565b60656a6f74797e83888d92979ca1a6abb0b5babfc4c9ced3d8dde2e7ecf1f6fb00050a0f14191e23282d32373c41464b50555a5f64696e73787d82878c91969ba0a5aaafb4b9bec3c8cdd2d7dce1e6ebf0f5faff04090e13181d22272c31363b40454a4f54595e63686d72777c81868b90959a9fa4a9aeb3b8bdc2c7ccd1d6dbe0e5eaeff4f9fe03080d12171c21262b30353a3f44494e53585d62676c71767b80858a8f94999ea3a8adb2b7bcc1c6cbd0d5dadfe4e9eef3f8fd02070c11161b20252a2f34393e43484d52575c61666b70757a7f84898e93989da2a7acb1b6bbc0c5cacfd4d9dee3e8edf2f7fc01060b10151a1f242984f3', {'pic': 5, 'line': 300, 'width': 1809, 'x0': 1280, 'pixels': b'\x01\x06\x0b\x10\x15\x1a\x1f$).38=BGLQV[`ejoty~\x83\x88\x8d\x92\x97\x9c\xa1\xa6\xab\xb0\xb5\xba\xbf\xc4\xc9\xce\xd3\xd8\xdd\xe2\xe7\xec\xf1\xf6\xfb\x00\x05\n\x0f\x14\x19\x1e#(-27<AFKPUZ_dinsx}\x82\x87\x8c\x91\x96\x9b\xa0\xa5\xaa\xaf\xb4\xb9\xbe\xc3\xc8\xcd\xd2\xd7\xdc\xe1\xe6\xeb\xf0\xf5\xfa\xff\x04\t\x0e\x13\x18\x1d"\',16;@EJOTY^chmrw|\x81\x86\x8b\x90\x95\x9a\x9f\xa4\xa9\xae\xb3\xb8\xbd\xc2\xc7\xcc\xd1\xd6\xdb\xe0\xe5\xea\xef\xf4\xf9\xfe\x03\x08\r\x12\x17\x1c!&+05:?DINSX]bglqv{\x80\x85\x8a\x8f\x94\x99\x9e\xa3\xa8\xad\xb2\xb7\xbc\xc1\xc6\xcb\xd0\xd5\xda\xdf\xe4\xe9\xee\xf3\xf8\xfd\x02\x07\x0c\x11\x16\x1b %*/49>CHMRW\\afkpuz\x7f\x84\x89\x8e\x93\x98\x9d\xa2\xa7\xac\xb1\xb6\xbb\xc0\xc5\xca\xcf\xd4\xd9\xde\xe3\xe8\xed\xf2\xf7\xfc\x01\x06\x0b\x10\x15\x1a\x1f$)'}),
    ('wefax_state', T.WEFAX_STATE, 0, 'c35a0900b5000278004002ddff30008784', {'state': 2, 'lpm': 120, 'ioc': 576, 'offset_dhz': -35, 'lines': 48}),
]


def test_keys_hop_noise_wefax_round_trip():
    for n, t, s, hexframe, f in SPECS_A:
        assert encode(t, s, f).hex() == hexframe, n
        got = Decoder().feed(bytes.fromhex(hexframe))
        assert len(got) == 1 and got[0][:2] == (int(t), s), n
        assert decode_payload(t, got[0][2]) == f, n
    assert {t for _, t, *_ in SPECS_A} == {T.KEY_LIST, T.KEY_SET, T.KEY_CLEAR, T.HOP_STATE, T.CRYPT_STATE, T.TIME_SET,
                                          T.TUNER_STATE, T.NOISE_STATE, T.WEFAX_LINE, T.WEFAX_STATE}


def test_keys_hop_noise_wefax_control_and_values():
    from pmr171.oproto import CAP_CRYPT, CAP_HOP, CAP_TUNER, CAP_NOISE, CAP_WEFAX
    assert (CAP_CRYPT, CAP_HOP, CAP_TUNER, CAP_NOISE, CAP_WEFAX) == (1 << 19, 1 << 20, 1 << 23, 1 << 24, 1 << 27)
    assert all(needs_control(t, {}) for t in (T.KEY_SET, T.KEY_CLEAR, T.TIME_SET))
    assert not any(needs_control(t, {}) for t in (T.KEY_LIST, T.HOP_STATE, T.CRYPT_STATE, T.TUNER_STATE, T.NOISE_STATE,
                                                   T.WEFAX_LINE, T.WEFAX_STATE))
    hop = lambda **k: struct.pack("<BBHBBQI", *({"on": 1, "rate": 10, "n": 5, "time": 1, "synced": 1, "slot": 0, "refused": 0} | k).values())
    bad = [(T.KEY_LIST, bytes((5,))), (T.KEY_LIST, bytes((1, 2, 0, 0, 0))), (T.KEY_LIST, bytes((1, 1, 0, 0, 13)) + bytes(13)),
           (T.KEY_SET, bytes((4, 0)) + bytes(32)), (T.KEY_SET, bytes((0, 13)) + bytes(45)), (T.KEY_CLEAR, b"\x04"),
           (T.HOP_STATE, hop(on=2)), (T.HOP_STATE, hop(synced=2)), (T.HOP_STATE, hop(time=5)), (T.HOP_STATE, hop(rate=51)),
           (T.HOP_STATE, hop(n=1001)), (T.CRYPT_STATE, struct.pack("<BBHBHBII", 2, 0, 0, 0, 0, 0, 0, 0)),
           (T.CRYPT_STATE, struct.pack("<BBHBHBII", 0, 4, 0, 0, 0, 0, 0, 0)), (T.CRYPT_STATE, struct.pack("<BBHBHBII", 0, 0, 0, 7, 0, 0, 0, 0)),
           (T.TUNER_STATE, struct.pack("<BBHHB", 3, 0, 0, 0, 0)), (T.TUNER_STATE, struct.pack("<BBHHB", 0, 12, 0, 0, 0)),
           (T.TUNER_STATE, struct.pack("<BBHHB", 0, 0, 0, 0, 21)), (T.NOISE_STATE, struct.pack("<BBIHH", 0x20, 0, 0, 0, 0)),
           (T.NOISE_STATE, struct.pack("<BBIHH", 0, 2, 0, 0, 0)), (T.WEFAX_STATE, struct.pack("<BHHhH", 4, 0, 0, 0, 0)),
           (T.WEFAX_LINE, struct.pack("<BHHH", 0, 0, 0, 0) + b"\x00"), (T.WEFAX_LINE, struct.pack("<BHHH", 0, 0, 1810, 0) + b"\x00"),
           (T.WEFAX_LINE, struct.pack("<BHHH", 0, 0, 100, 1) + b"\x00"), (T.WEFAX_LINE, struct.pack("<BHHH", 0, 0, 100, 100) + b"\x00")]
    for t, p in bad:
        with pytest.raises(OprotoError) as e:
            decode_payload(t, p)
        assert e.value.code == Err.BAD_VALUE, (t.name, p.hex())
    wl = struct.pack("<BHHH", 0, 0, 100, 0)
    for t, p in ((T.KEY_LIST, bytes((4, 1, 0))), (T.KEY_LIST, bytes((4,)) + bytes(17)), (T.KEY_SET, bytes((0, 1)) + bytes(32)),
                 (T.KEY_CLEAR, b""), (T.HOP_STATE, bytes(17)), (T.CRYPT_STATE, bytes(15)), (T.TIME_SET, bytes(9)),
                 (T.TUNER_STATE, bytes(6)), (T.NOISE_STATE, bytes(9)), (T.WEFAX_STATE, bytes(8)), (T.WEFAX_LINE, wl[:6]),
                 (T.WEFAX_LINE, wl), (T.WEFAX_LINE, wl + bytes(51)), (T.WEFAX_LINE, struct.pack("<BHHH", 0, 0, 1809, 0) + bytes(321))):
        with pytest.raises(OprotoError) as e:
            decode_payload(t, p)
        assert e.value.code == Err.BAD_LENGTH, (t.name, p.hex())


_HOP = lambda **k: struct.pack("<BBHBBQI", *({"on": 1, "rate": 10, "n": 5, "time": 1, "synced": 1, "slot": 0, "refused": 0} | k).values())
_CR = lambda *a: struct.pack("<BBHBHBII", *a)
_WL = lambda w, x0: struct.pack("<BHHH", 0, 0, w, x0)
# 1.4's bad payloads, the C decoder's refusals: (name, error, type, payload)
BAD_PAYLOAD_14 = [
    ("sat_clear_slot", "bad_value", T.SAT_CLEAR, b"\x10"),
    ("sat_set_slot", "bad_value", T.SAT_SET, bytes((16, 1, 65)) + bytes(138)),
    ("sat_set_short", "bad_length", T.SAT_SET, bytes((0, 1, 65))),
    ("sat_ctl_short", "bad_length", T.SAT_CTL, bytes(22)),
    ("sstv_send_mode", "bad_value", T.SSTV_SEND, b"\x02\x00"),
    ("sstv_tx_state", "bad_value", T.SSTV_TX, bytes((5, 0)) + bytes(6)),
    ("sstv_put_mode", "bad_value", T.SSTV_PUT, bytes((0, 4, 0, 0, 0, 0, 0, 0))),
    ("sstv_row_row", "bad_value", T.SSTV_ROW, bytes((0, 0, 0xF0, 1, 0, 0, 0, 0))),
    ("sstv_row_past_end", "bad_value", T.SSTV_ROW, bytes((0, 0, 0, 0, 0xF0, 2, 0, 0))),
    ("sstv_row_short", "bad_length", T.SSTV_ROW, bytes(6)),
    ("key_list_slots", "bad_value", T.KEY_LIST, bytes((5,))),
    ("key_list_present", "bad_value", T.KEY_LIST, bytes((4, 2, 0, 0, 0))),
    ("key_list_net", "bad_value", T.KEY_LIST, bytes((4, 1, 0, 0, 13)) + bytes(13)),
    ("key_list_cut", "bad_length", T.KEY_LIST, bytes((4, 1, 0))),
    ("key_list_three", "bad_value", T.KEY_LIST, bytes((3,)) + bytes(12)),        # the radio lists all four
    ("key_set_net_control", "bad_value", T.KEY_SET, bytes((0, 3)) + b"A\x01B" + bytes(32)),   # printable ASCII
    ("key_set_net_high", "bad_value", T.KEY_SET, bytes((0, 1)) + b"\xe9" + bytes(32)),
    ("hop_state_rate_3", "bad_value", T.HOP_STATE, bytes((1, 3)) + (1000).to_bytes(2, "little") + bytes((2, 1)) + bytes(12)),
    ("hop_state_rate_0", "bad_value", T.HOP_STATE, bytes((0, 0)) + bytes(16)),
    ("key_list_extra", "bad_length", T.KEY_LIST, bytes((4,)) + bytes(17)),   # four empty slots and a byte past them
    ("key_set_slot", "bad_value", T.KEY_SET, bytes((4, 0)) + bytes(32)),
    ("key_set_net", "bad_value", T.KEY_SET, bytes((0, 13)) + bytes(45)),
    ("key_set_short", "bad_length", T.KEY_SET, bytes((0, 1)) + bytes(32)),
    ("key_clear_slot", "bad_value", T.KEY_CLEAR, b"\x04"),
    ("key_clear_empty", "bad_length", T.KEY_CLEAR, b""),
    ("hop_state_on", "bad_value", T.HOP_STATE, _HOP(on=2)),
    ("hop_state_synced", "bad_value", T.HOP_STATE, _HOP(synced=2)),
    ("hop_state_time", "bad_value", T.HOP_STATE, _HOP(time=5)),
    ("hop_state_rate", "bad_value", T.HOP_STATE, _HOP(rate=51)),
    ("hop_state_channels", "bad_value", T.HOP_STATE, _HOP(n=1001)),
    ("hop_state_short", "bad_length", T.HOP_STATE, bytes(17)),
    ("crypt_state_on", "bad_value", T.CRYPT_STATE, _CR(2, 0, 0, 0, 0, 0, 0, 0)),
    ("crypt_state_slot", "bad_value", T.CRYPT_STATE, _CR(0, 4, 0, 0, 0, 0, 0, 0)),
    ("crypt_state_last", "bad_value", T.CRYPT_STATE, _CR(0, 0, 0, 7, 0, 0, 0, 0)),
    ("crypt_state_short", "bad_length", T.CRYPT_STATE, bytes(15)),
    ("time_set_short", "bad_length", T.TIME_SET, bytes(9)),
    ("tuner_state_state", "bad_value", T.TUNER_STATE, struct.pack("<BBHHB", 3, 0, 0, 0, 0)),
    ("tuner_state_band", "bad_value", T.TUNER_STATE, struct.pack("<BBHHB", 0, 12, 0, 0, 0)),
    ("tuner_state_end", "bad_value", T.TUNER_STATE, struct.pack("<BBHHB", 0, 0, 0, 0, 21)),
    ("tuner_state_short", "bad_length", T.TUNER_STATE, bytes(6)),
    ("noise_state_flags", "bad_value", T.NOISE_STATE, struct.pack("<BBIHH", 0x20, 0, 0, 0, 0)),
    ("noise_state_nr", "bad_value", T.NOISE_STATE, struct.pack("<BBIHH", 0, 2, 0, 0, 0)),
    ("noise_state_short", "bad_length", T.NOISE_STATE, bytes(9)),
    ("wefax_state_state", "bad_value", T.WEFAX_STATE, struct.pack("<BHHhH", 4, 0, 0, 0, 0)),
    ("wefax_state_short", "bad_length", T.WEFAX_STATE, bytes(8)),
    ("wefax_line_width_0", "bad_value", T.WEFAX_LINE, _WL(0, 0) + b"\x00"),
    ("wefax_line_width_big", "bad_value", T.WEFAX_LINE, _WL(1810, 0) + b"\x00"),
    ("wefax_line_x0_odd", "bad_value", T.WEFAX_LINE, _WL(100, 1) + b"\x00"),
    ("wefax_line_x0_end", "bad_value", T.WEFAX_LINE, _WL(100, 100) + b"\x00"),
    ("wefax_line_no_pixels", "bad_length", T.WEFAX_LINE, _WL(100, 0)),
    ("wefax_line_too_many", "bad_length", T.WEFAX_LINE, _WL(100, 0) + bytes(51)),
    ("wefax_line_past_640", "bad_length", T.WEFAX_LINE, _WL(1809, 0) + bytes(321)),
    ("wefax_line_short", "bad_length", T.WEFAX_LINE, bytes(6)),
]

# the serial update (1.5, docs/serial-update.md section 4): one of each message and the edges
from pmr171.oproto import CAP_UPDATE, UPD_END, UPD_STOCK_END, needs_control, encode_payload  # noqa: E402
import zlib  # noqa: E402

_IMG = 996352                                     # 973 KiB, the 3 Dec image
_SHA = bytes(range(0x20, 0x40))
_FIRST = struct.pack("<II", 0x24080000, 0x08020199) + bytes(range(24))
_C992 = bytes((i * 7 + 3) & 0xFF for i in range(992))
_LAST = bytes(range(40)) + b"\xff" * 24            # the last chunk, padded with 0xFF to 32
_FF32 = b"\xff" * 32
SPECS_15 = [
    ("tx_state", T.TX_STATE, 0, {"band": 5, "pins": 0x81, "dac1": 1200, "dac2": 0, "factor_x1000": 1000, "fwd_dw": 50,
                                 "rev_dw": 2, "swr_x100": 130, "pa_temp_x10": -32768, "supply_mv": 13800,
                                 "tx_hz": 14074000, "mode": 7, "watt_limit": 0}),
    ("vfo_ctl_rit", T.VFO_CTL, 42, {"action": 5, "value": -340}),   # ctl-vfo
    ("vfo_ctl_split", T.VFO_CTL, 43, {"action": 4, "value": 1}),
    ("update_begin", T.UPDATE_BEGIN, 40, {"size": _IMG, "sha256": _SHA, "model": 6, "variant": 0, "chunk": 992, "first": _FIRST}),
    ("update_begin_unstated", T.UPDATE_BEGIN, 41, {"size": 32, "sha256": _SHA, "model": 255, "variant": 255, "chunk": 32, "first": _FIRST}),
    ("update_state", T.UPDATE_STATE, 0, {"state": 4, "reason": 0, "next": 1984, "size": _IMG, "sha256": _SHA,
                                         "erased": 8, "to_erase": 8, "held": 0x3FE}),
    ("update_state_refused", T.UPDATE_STATE, 40, {"state": 2, "reason": 3, "next": 0, "size": 0, "sha256": bytes(32),
                                                  "erased": 0, "to_erase": 0, "held": 0x002}),
    ("update_chunk_992", T.UPDATE_CHUNK, 42, {"offset": 1984, "crc": zlib.crc32(_C992), "data": _C992}),
    ("update_chunk_last", T.UPDATE_CHUNK, 43, {"offset": _IMG - 64, "crc": zlib.crc32(_LAST), "data": _LAST}),
    ("update_chunk_end_of_11", T.UPDATE_CHUNK, 44, {"offset": UPD_END - 32, "crc": zlib.crc32(_FF32), "data": _FF32}),
    ("update_ack", T.UPDATE_ACK, 42, {"next": 2976, "status": 0}),
    ("update_ack_order", T.UPDATE_ACK, 44, {"next": 2976, "status": 2}),
    ("update_end", T.UPDATE_END, 45, {}),
    ("flash_read", T.FLASH_READ, 46, {"offset": 0, "length": 1020}),
    ("flash_read_end_of_11", T.FLASH_READ, 47, {"offset": UPD_END - 16, "length": 16}),
    ("flash_data", T.FLASH_DATA, 46, {"offset": 0, "data": bytes(i & 0xFF for i in range(1020))}),
    ("update_get", T.UPDATE_GET, 48, {}),
    ("update_get_size", T.UPDATE_GET, 49, {"size": _IMG}),
    # diag-link (1.6, the second capability word's bit 0): made-up words and hash
    ("hello_ack_caps2", T.HELLO_ACK, 1, {"major": 1, "minor": 6, "max_payload": 1024, "model": 6, "variant": 0,
                                         "caps": 0x1FF, "access": 0, "release": "dev-1234", "caps2": 1}),
    ("diag_get_0", T.DIAG_GET, 80, {"section": 0, "arg": 0}),
    ("diag_get_sector_15", T.DIAG_GET, 81, {"section": 3, "arg": 15}),
    ("diag_words", T.DIAG, 80, {"section": 2, "arg": 0, "data": bytes(range(40))}),
    ("diag_hash", T.DIAG, 81, {"section": 3, "arg": 15, "data": _SHA}),
    ("restart", T.RESTART, 82, {"how": 0}),
    ("restart_not_saved", T.RESTART, 83, {"how": 2}),
    ("update_state_stock", T.UPDATE_STATE, 40, {"state": 2, "reason": 10, "next": 0, "size": 0, "sha256": bytes(32),
                                               "erased": 0, "to_erase": 0, "held": 0}),
    ("update_begin_stock_erase", T.UPDATE_BEGIN, 51, {"size": 1369216, "sha256": _SHA, "model": 6, "variant": 255, "chunk": 992,
                                                     "first": _FIRST, "flags": 3}),
    ("update_begin_stock", T.UPDATE_BEGIN, 50, {"size": 1369216, "sha256": _SHA, "model": 6, "variant": 255, "chunk": 992,
                                               "first": _FIRST, "flags": 1}),
    ("update_chunk_end_of_11", T.UPDATE_CHUNK, 51, {"offset": UPD_STOCK_END - 32, "crc": zlib.crc32(_FF32), "data": _FF32}),
    # 1.6, app-rx-audio: the receive audio, format 2 (12 kHz), the counter at its wrap
    ("iq", T.IQ, 0, {"counter": 65535, "format": 1, "flags": 0, "centre_hz": 14062000, "body": bytes((8, 7, 0, 0, 0, 0, 0, 0)) + struct.pack("<4h", 1000, -1000, 32767, -32768)}),
    ("audio_12k", T.AUDIO, 0, {"counter": 65535, "format": 2,
                               "samples": struct.pack("<6h", 0, 1000, -1000, 32767, -32768, 1)}),
]


def _ub(size=_IMG, chunk=992):
    return struct.pack("<I32sBBH32s", size, _SHA, 6, 0, chunk, _FIRST)


BAD_PAYLOAD_15 = [
    ("vfo_ctl_action", "bad_value", T.VFO_CTL, b"\x07\x00\x00"),   # ctl-vfo
    ("vfo_ctl_split_2", "bad_value", T.VFO_CTL, b"\x04\x02\x00"),
    ("vfo_ctl_rit_past", "bad_value", T.VFO_CTL, struct.pack("<Bh", 5, 1220)),
    ("vfo_ctl_short", "bad_length", T.VFO_CTL, b"\x00\x00"),
    ("update_begin_short", "bad_length", T.UPDATE_BEGIN, _ub()[:-1]),
    ("update_begin_long", "bad_length", T.UPDATE_BEGIN, _ub() + b"\x00"),
    ("update_begin_chunk_0", "bad_value", T.UPDATE_BEGIN, _ub(chunk=0)),
    ("update_begin_chunk_48", "bad_value", T.UPDATE_BEGIN, _ub(chunk=48)),
    ("update_begin_chunk_1024", "bad_value", T.UPDATE_BEGIN, _ub(chunk=1024)),
    ("update_begin_size_0", "bad_value", T.UPDATE_BEGIN, _ub(size=0)),
    ("update_begin_past_11", "bad_value", T.UPDATE_BEGIN, _ub(size=UPD_END + 1)),
    ("update_state_short", "bad_length", T.UPDATE_STATE, bytes(45)),
    ("update_state_long", "bad_length", T.UPDATE_STATE, bytes(47)),
    ("update_state_state", "bad_value", T.UPDATE_STATE, b"\x0a" + bytes(45)),
    ("update_state_reason", "bad_value", T.UPDATE_STATE, b"\x08\x0b" + bytes(44)),
    ("update_chunk_no_data", "bad_length", T.UPDATE_CHUNK, bytes(8)),
    ("update_chunk_31", "bad_length", T.UPDATE_CHUNK, bytes(8 + 31)),
    ("update_chunk_48", "bad_length", T.UPDATE_CHUNK, bytes(8 + 48)),
    ("update_chunk_1000", "bad_length", T.UPDATE_CHUNK, bytes(8 + 1000)),
    ("update_chunk_offset_16", "bad_value", T.UPDATE_CHUNK, struct.pack("<II", 16, 0) + bytes(32)),
    ("update_chunk_past_11", "bad_value", T.UPDATE_CHUNK, struct.pack("<II", UPD_STOCK_END - 32, 0) + bytes(64)),
    ("update_begin_stock_past_11", "bad_value", T.UPDATE_BEGIN, _ub(size=UPD_STOCK_END + 1) + b"\x01"),
    ("update_begin_flags_2", "bad_value", T.UPDATE_BEGIN, _ub() + b"\x02"),
    ("update_begin_flag_byte_0", "bad_length", T.UPDATE_BEGIN, _ub() + b"\x00"),
    ("update_ack_short", "bad_length", T.UPDATE_ACK, bytes(4)),
    ("update_ack_long", "bad_length", T.UPDATE_ACK, bytes(6)),
    ("update_ack_status", "bad_value", T.UPDATE_ACK, bytes(4) + b"\x04"),
    ("update_end_long", "bad_length", T.UPDATE_END, b"\x00"),
    ("flash_read_short", "bad_length", T.FLASH_READ, bytes(5)),
    ("flash_read_long", "bad_length", T.FLASH_READ, bytes(7)),
    ("flash_read_zero", "bad_value", T.FLASH_READ, struct.pack("<IH", 0, 0)),
    ("flash_read_1021", "bad_value", T.FLASH_READ, struct.pack("<IH", 0, 1021)),
    ("flash_read_past_11", "bad_value", T.FLASH_READ, struct.pack("<IH", UPD_END - 16, 32)),
    ("flash_read_sector_12", "bad_value", T.FLASH_READ, struct.pack("<IH", UPD_END, 1)),
    ("flash_read_wraps", "bad_value", T.FLASH_READ, struct.pack("<IH", 0xFFFFFFF0, 32)),
    ("flash_data_short", "bad_length", T.FLASH_DATA, bytes(3)),
    ("flash_data_empty", "bad_length", T.FLASH_DATA, bytes(4)),
    ("flash_data_past_11", "bad_value", T.FLASH_DATA, struct.pack("<I", UPD_END - 1) + bytes(2)),
    ("update_get_2", "bad_length", T.UPDATE_GET, bytes(2)),
    ("update_get_5", "bad_length", T.UPDATE_GET, bytes(5)),
    ("update_get_zero", "bad_value", T.UPDATE_GET, bytes(4)),
    ("update_get_past_11", "bad_value", T.UPDATE_GET, struct.pack("<I", UPD_END + 1)),
    ("tuner_ctl_action", "bad_value", T.TUNER_CTL, bytes((2,))),
    ("tuner_ctl_short", "bad_length", T.TUNER_CTL, b""),
    ("diag_get_short", "bad_length", T.DIAG_GET, bytes(1)),
    ("diag_get_section_4", "bad_value", T.DIAG_GET, bytes((4, 0))),
    ("diag_get_sector_16", "bad_value", T.DIAG_GET, bytes((3, 16))),
    ("diag_get_arg", "bad_value", T.DIAG_GET, bytes((0, 1))),
    ("diag_part_word", "bad_length", T.DIAG, bytes(2 + 5)),
    ("diag_empty", "bad_length", T.DIAG, bytes(2)),
    ("diag_hash_long", "bad_length", T.DIAG, bytes((3, 14)) + bytes(36)),
    ("restart_empty", "bad_length", T.RESTART, b""),
    ("restart_3", "bad_value", T.RESTART, b"\x03"),
    ("subscribe_stream_0", "bad_value", T.SUBSCRIBE, bytes((0, 1, 0, 0))),
    ("subscribe_past_the_last", "bad_value", T.SUBSCRIBE, bytes((max(Stream) + 1, 1, 0, 0))),
    ("iq_format_2", "bad_value", T.IQ, struct.pack("<HBBI", 1, 2, 0, 14062000) + bytes(8)),
    ("iq_short", "bad_length", T.IQ, bytes(7)),
    ("audio_format_3", "bad_value", T.AUDIO, struct.pack("<HB", 1, 3) + bytes(4)),
]


def test_diag_messages():
    from pmr171.oproto import CAP2_DIAG
    assert (T.DIAG_GET, T.DIAG, T.RESTART, CAP2_DIAG) == (0xD0, 0xD1, 0xD2, 1)
    assert not needs_control(T.DIAG_GET, {}) and needs_control(T.RESTART, {"how": 0})
    ack = dict(SPECS[1][3], release="dev")
    assert "caps2" not in decode_payload(T.HELLO_ACK, encode_payload(T.HELLO_ACK, ack))
    assert "release" not in decode_payload(T.HELLO_ACK, encode_payload(T.HELLO_ACK, SPECS[1][3]))


def test_update_messages():
    assert T.UPDATE_BEGIN == 0xB8 and T.UPDATE_GET == 0xBF and CAP_UPDATE == 1 << 28
    assert [needs_control(t, {}) for t in (T.UPDATE_BEGIN, T.UPDATE_CHUNK, T.UPDATE_END, T.FLASH_READ, T.UPDATE_GET)] == [True] * 4 + [False]
    assert len(encode(T.UPDATE_CHUNK, 0, {"offset": 0, "crc": 0, "data": _C992})) == 1008      # a 992-byte chunk's frame
    assert encode_payload(T.UPDATE_CHUNK, {"offset": 0, "data": _FF32})[4:8] == struct.pack("<I", zlib.crc32(_FF32))
    for t, f in ((T.UPDATE_CHUNK, {"offset": 0, "data": bytes(48)}), (T.UPDATE_BEGIN, {"size": 32, "sha256": _SHA, "chunk": 64, "first": bytes(31)}),
                 (T.FLASH_READ, {"offset": UPD_END, "length": 1}), (T.UPDATE_GET, {"size": 0})):
        with pytest.raises(OprotoError):
            encode_payload(t, f)


# ctl-scan: SCAN_CTL (0xD8) and SCAN_STATE (0xD9), cap bit 22
SPECS_SCAN = [
    ("scan_ctl", T.SCAN_CTL, 66, {"action": 1, "kind": 0, "dir": 1}),
    ("scan_state", T.SCAN_STATE, 0, {"state": 2, "kind": 1, "stop": 0, "flags": 1, "mem": 12, "hz": 145500000}),
    ("tuner_ctl", T.TUNER_CTL, 68, {"action": 1}),   # ctl-tune, second word bit 3
    ("wspr_ctl", T.WSPR_CTL, 69, {"action": 1, "every": 10, "hours": 24, "dw": 50, "tone": 1500}),   # wspr-send-3, bit 6
    ("wspr_ctl_stop", T.WSPR_CTL, 70, {"action": 0, "every": 0, "hours": 0, "dw": 0, "tone": 0}),
    ("wspr_state", T.WSPR_STATE, 0, {"run": 0, "flags": 4, "every": 0, "hours": 2, "stop": 9, "dw": 10, "gives_dw": 7, "last_dw": 9,
                                     "last_swr": 125, "tone": 0, "air_hz": 1503, "sent": 12, "next_s": 65535, "end_s": 4294967295,
                                     "text": "Outside the WSPR windows"}),
    # sweep-app: SWEEP both ways, second word bit 10
    ("sweep_start", T.SWEEP, 71, {"op": 1}), ("sweep_stop", T.SWEEP, 72, {"op": 0}), ("sweep_ask", T.SWEEP, 73, {"op": 2}),
    ("sweep_state", T.SWEEP, 71, {"op": 3, "run": 1, "end": 0, "flags": 1, "id": 4, "done": 12, "total": 25, "lo_hz": 7001563,
                                  "hi_hz": 7298437, "watts": 5, "text": ""}),
    ("sweep_ended", T.SWEEP, 0, {"op": 3, "run": 2, "end": 3, "flags": 1, "id": 4, "done": 13, "total": 25, "lo_hz": 7001563,
                                 "hi_hz": 7298437, "watts": 5, "text": "Stopped by PTT: sweep ended"}),
    ("sweep_points", T.SWEEP, 0, {"op": 4, "id": 4, "first": 11, "points": [[7137645, 131], [7150000, 0], [7162000, 65535]]}),
]
BAD_PAYLOAD_SCAN = [
    ("scan_ctl_action", "bad_value", T.SCAN_CTL, bytes((3, 0, 0))),
    ("scan_ctl_dir", "bad_value", T.SCAN_CTL, bytes((1, 0, 2))),
    ("scan_ctl_short", "bad_length", T.SCAN_CTL, bytes(2)),
    ("scan_state_stop", "bad_value", T.SCAN_STATE, struct.pack("<BBBBHI", 0, 0, 5, 0, 0, 0)),
    ("wspr_ctl_action", "bad_value", T.WSPR_CTL, struct.pack("<BBBHH", 3, 2, 2, 10, 0)),
    ("wspr_ctl_every", "bad_value", T.WSPR_CTL, struct.pack("<BBBHH", 1, 1, 2, 10, 0)),
    ("wspr_ctl_hours", "bad_value", T.WSPR_CTL, struct.pack("<BBBHH", 2, 0, 3, 10, 0)),
    ("wspr_ctl_dw", "bad_value", T.WSPR_CTL, struct.pack("<BBBHH", 1, 2, 2, 100, 0)),
    ("wspr_ctl_tone", "bad_value", T.WSPR_CTL, struct.pack("<BBBHH", 1, 2, 2, 10, 1400)),
    ("wspr_ctl_short", "bad_length", T.WSPR_CTL, bytes(6)),
    ("wspr_state_run", "bad_value", T.WSPR_STATE, bytes((4,)) + bytes(24)),
    ("wspr_state_short", "bad_length", T.WSPR_STATE, bytes(24)),
    ("sweep_empty", "bad_length", T.SWEEP, b""),
    ("sweep_op_5", "bad_value", T.SWEEP, b"\x05"),
    ("sweep_state_short", "bad_length", T.SWEEP, bytes((3,)) + bytes(16)),
    ("sweep_state_run", "bad_value", T.SWEEP, bytes((3, 3)) + bytes(16)),
    ("sweep_points_none", "bad_length", T.SWEEP, bytes((4, 1, 0, 0))),
    ("sweep_points_cut", "bad_length", T.SWEEP, bytes((4, 1, 0, 0)) + bytes(8)),
    ("sweep_points_33", "bad_length", T.SWEEP, bytes((4, 1, 0, 0)) + bytes(33 * 6)),
]


def test_sweep():
    from pmr171.oproto import CAP2_SWEEP
    h = (Path(__file__).resolve().parents[2] / "firmware" / "oproto" / "oproto.h").read_text()
    assert (T.SWEEP, CAP2_SWEEP) == (0xDD, 1 << 10) and "#define OPROTO_CAP2_SWEEP       (1u << 10)" in h
    assert [needs_control(T.SWEEP, {"op": o}) for o in range(3)] == [False, True, False]


def test_wspr_ctl():
    from pmr171.oproto import CAP2_WSPR
    h = (Path(__file__).resolve().parents[2] / "firmware" / "oproto" / "oproto.h").read_text()
    assert (T.WSPR_CTL, T.WSPR_STATE, CAP2_WSPR) == (0xDA, 0xDB, 1 << 6) and "#define OPROTO_CAP2_WSPR        (1u << 6)" in h
    assert [needs_control(T.WSPR_CTL, {"action": a}) for a in (0, 1, 2)] == [False, True, True]
    assert not needs_control(T.WSPR_STATE, {})
    for dw in (2, 5, 10, 20, 50):
        for hours in (1, 2, 4, 8, 24):
            for every in (2, 3, 5, 10):
                f = {"action": 1, "every": every, "hours": hours, "dw": dw, "tone": 1410}
                assert decode_payload(T.WSPR_CTL, encode_payload(T.WSPR_CTL, f)) == f


def test_scan_ctl():
    from pmr171.oproto import CAP_SCAN
    assert (T.SCAN_CTL, T.SCAN_STATE, CAP_SCAN) == (0xD8, 0xD9, 1 << 22)
    assert encode_payload(T.SCAN_CTL, SPECS_SCAN[0][3]) == bytes((1, 0, 1))
    assert encode_payload(T.SCAN_STATE, SPECS_SCAN[1][3]) == struct.pack("<BBBBHI", 2, 1, 0, 1, 12, 145500000)
    for n, t, s, f in SPECS_SCAN:
        got = Decoder().feed(encode(t, s, f))
        assert len(got) == 1 and got[0][:2] == (int(t), s) and decode_payload(t, got[0][2]) == f, n
    assert needs_control(T.SCAN_CTL, {"action": 1}) and needs_control(T.SCAN_CTL, {"action": 2})
    assert not needs_control(T.SCAN_CTL, {"action": 0}) and not needs_control(T.SCAN_STATE, {})
    for n, e, t, p in BAD_PAYLOAD_SCAN:
        with pytest.raises(OprotoError):
            decode_payload(t, p)
    names = {v["name"] for v in _vectors()}
    assert {"scan_ctl", "scan_state", "scan_ctl_action", "scan_ctl_dir", "scan_ctl_short", "scan_state_stop"} <= names


def test_one_version():
    """docs/protocol.md's title, oproto.h, oproto.js and this codec name the same version."""
    import re
    root = Path(__file__).resolve().parents[2]
    from pmr171.oproto import MAJOR, MINOR
    doc = re.search(r"^# The open protocol, version (\d+)\.(\d+)$", (root / "docs" / "protocol.md").read_text(), re.M)
    h = (root / "firmware" / "oproto" / "oproto.h").read_text()
    c = [re.search(rf"#define OPROTO_{k}\s+(\d+)u", h) for k in ("MAJOR", "MINOR")]
    js = re.search(r"VERSION = \{ major: (\d+), minor: (\d+) \}", (root / "web" / "oproto.js").read_text())
    assert doc and all(c) and js
    want = (MAJOR, MINOR)
    assert tuple(map(int, doc.groups())) == want, "docs/protocol.md"
    assert (int(c[0].group(1)), int(c[1].group(1))) == want, "oproto.h"
    assert tuple(map(int, js.groups())) == want, "web/oproto.js"


# tuner-link-mem (1.6): TUNER_MEM 0xA7 (an ask, and the radio's 24 slots of 11 bytes) and TUNER_MEM_CLEAR 0xAF; a refused clear is ERROR 7 with the reason as detail.
# Frames checked by the C test and the web test through vectors.json (the web reads the list as raw bytes, tuner-mem-ui.js listParse).
_TM0 = {'flags': 0, 'band': 0, 'side': 0, 'l_mask': 0, 'c_mask': 0, 'hz': 0, 'swr_x100': 0}
_ST = {"rx_hz": 14200000, "tx_hz": 14200000, "mode": 1, "flags": 0, "filter_hz": 2400, "rit_hz": 0, "xit_hz": 0,
       "step_top": 30, "step_fm_top": 25}
SPECS_16 = [
    ('tuner_mem_ask', T.TUNER_MEM, 70, 'c35a0000a7462b28', {'ask': True}),
    # watts-app: 5 W set, 4.8 W given, 14.5 W the band's most; a step; and a channel in watts beside its step
    ('state_watts', T.STATE, 72, 'c35a19002148c0acd800c0acd8000100600932000a000000001e19300091002995', dict(_ST, power_dw=50, power_step=10, drive_dw=48, top_dw=145)),
    ('state_step_drive', T.STATE, 73, 'c35a19002149c0acd800c0acd80001006009000009000000001e19200091000feb', dict(_ST, power_dw=0, power_step=9, drive_dw=32, top_dw=145)),
    ('state_low_power', T.STATE, 77, 'c35a1d00214dc0acd800c0acd800010060090a0003000000001e190a0091000d0018008a10', dict(_ST, power_dw=10, power_step=3, drive_dw=10, top_dw=145, trip_dw=13, tune_dw=24)),
    # watts-join: flag bit 6, the watts are a guess on 14.351 MHz
    ('state_about', T.STATE, 80, 'c35a19002150404b4c0098fada000140600932000a000000001e19320091000af2', dict(_ST, rx_hz=5000000, tx_hz=14351000, flags=0x40, power_dw=50, power_step=10, drive_dw=50, top_dw=145)),
    ('state_set_watts', T.STATE_SET, 74, 'c35a0300224a103200d843', {'mask': 0x10, 'power_dw': 50}),
    ('state_set_by', T.STATE_SET, 78, 'c35a0700224e45f021d9000001af28', {'mask': 0x45, 'rx_hz': 14230000, 'mode': 0, 'by': 1}),   # app-hand
    ('chan_watts', T.CHAN, 75, 'c35a1800664b04000104c0acd8000204c0acd8000301010d010a0e0232009bc2', {'index': 4, 'rx_hz': 14200000, 'tx_hz': 14200000, 'mode': 1, 'power_step': 10, 'watts_dw': 50}),
    ('chan_set_watts', T.CHAN_SET, 76, 'c35a06006c4c04000e0232006228', {'index': 4, 'watts_dw': 50}),
    ('tuner_mem', T.TUNER_MEM, 0, 'c35a0901a70018010500152ac0acd80076000303010431000000008e000100007f01903a1c00af' + '00' * 232 + 'e5e7',
     {'ask': False, 'slots': [{'flags': 1, 'band': 5, 'side': 0, 'l_mask': 21, 'c_mask': 42, 'hz': 14200000, 'swr_x100': 118},
                              {'flags': 3, 'band': 3, 'side': 1, 'l_mask': 4, 'c_mask': 49, 'hz': 0, 'swr_x100': 142},
                              {'flags': 1, 'band': 0, 'side': 0, 'l_mask': 127, 'c_mask': 1, 'hz': 1850000, 'swr_x100': 175}] + [_TM0] * 21}),
    ('tuner_mem_clear', T.TUNER_MEM_CLEAR, 71, 'c35a0100af4702e99e', {'slot': 2}),
    ('tuner_mem_clear_all', T.TUNER_MEM_CLEAR, 72, 'c35a0100af48ff65b0', {'slot': 255}),
    ('error_tuner_clear_tuning', T.ERROR, 73, 'c35a0400064907af4902305d', {'code': 7, 'about_type': 175, 'about_seq': 73, 'detail': 2}),
]
_TMROW = lambda fl=0, band=0: struct.pack("<BBBBBIH", fl, band, 0, 0, 0, 0, 0)
BAD_PAYLOAD_16 = [
    ("tuner_mem_25_slots", "bad_value", T.TUNER_MEM, bytes((25,)) + _TMROW() * 25),
    ("tuner_mem_short", "bad_length", T.TUNER_MEM, bytes((2,)) + (_TMROW() * 2)[:-1]),
    ("tuner_mem_long", "bad_length", T.TUNER_MEM, bytes((1,)) + _TMROW() + b"\x00"),
    ("tuner_mem_flags", "bad_value", T.TUNER_MEM, bytes((1,)) + _TMROW(4)),
    ("tuner_mem_band", "bad_value", T.TUNER_MEM, bytes((1,)) + _TMROW(1, 12)),
    ("tuner_mem_clear_24", "bad_value", T.TUNER_MEM_CLEAR, b"\x18"),
    ("tuner_mem_clear_empty", "bad_length", T.TUNER_MEM_CLEAR, b""),
    ("chan_set_watts_short", "bad_length", T.CHAN_SET, bytes((4, 0, 0x0E, 1, 50))),
    ("state_set_by_3", "bad_value", T.STATE_SET, b'@\x03'),
    ("state_set_by_short", "bad_length", T.STATE_SET, b'@'),
    ("state_set_mask_80", "bad_value", T.STATE_SET, b'\x80'),
    ("chan_set_step_31", "bad_value", T.CHAN_SET, bytes((4, 0, 0x0D, 1, 31))),
]


def test_state_watts():
    """watts-app: bit 5 of the second word; the two figures follow the step tops, and an older, shorter STATE has none"""
    from pmr171.oproto import CAP2_WATTS
    h = (Path(__file__).resolve().parents[2] / "firmware/oproto/oproto.h").read_text()
    assert CAP2_WATTS == 1 << 5 and "#define OPROTO_CAP2_WATTS       (1u << 5)" in h
    p = encode_payload(T.STATE, dict(_ST, power_dw=50, power_step=10, drive_dw=48, top_dw=145))
    assert len(p) == 25 and p[21:] == struct.pack("<HH", 48, 145)
    assert "drive_dw" not in decode_payload(T.STATE, p[:21]) and decode_payload(T.STATE, p[:21])["step_top"] == 30
    assert "step_top" not in decode_payload(T.STATE, p[:19])
    assert "trip_dw" not in decode_payload(T.STATE, p)
    h = decode_payload(T.STATE, p + struct.pack("<HHBb", 13, 24, 1, 57))   # full-power: why the power is held, the PA's degrees
    assert (h["tune_dw"], h["held"], h["held_c"]) == (24, 1, 57) and "held" not in decode_payload(T.STATE, p + struct.pack("<HH", 13, 24))
    p = encode_payload(T.STATE, dict(_ST, power_step=10, tune_dw=24))   # one limit, no watts known
    assert p[21:] == struct.pack("<HHHH", 0, 0, 0, 24) and decode_payload(T.STATE, p)["tune_dw"] == 24
    with pytest.raises(OprotoError):
        decode_payload(T.CHAN_SET, bytes((4, 0, 0x0E, 2)) + struct.pack("<H", 201))


def test_tuner_mem():
    for n, t, s, hexframe, f in SPECS_16:
        assert encode(t, s, f).hex() == hexframe, n
        got = Decoder().feed(bytes.fromhex(hexframe))
        assert len(got) == 1 and got[0][:2] == (int(t), s), n
        assert decode_payload(t, got[0][2]) == f, n
    assert (T.TUNER_MEM, T.TUNER_MEM_CLEAR) == (0xA7, 0xAF)
    assert needs_control(T.TUNER_MEM_CLEAR, {}) and not needs_control(T.TUNER_MEM, {"ask": True})
    assert len(encode_payload(T.TUNER_MEM, {"ask": False, "slots": [_TM0] * 24})) == 1 + 24 * 11
    for t, f in ((T.TUNER_MEM, {"slots": [_TM0] * 25}), (T.TUNER_MEM, {"slots": [dict(_TM0, flags=4)]}),
                 (T.TUNER_MEM, {"slots": [dict(_TM0, flags=1, band=12)]})):
        with pytest.raises(OprotoError) as e:
            encode_payload(t, f)
        assert e.value.code == Err.BAD_VALUE
    # ERROR 7's reasons, the detail of a refused clear (docs/protocol.md 0xAF)
    from pmr171.oproto import tuner_clear_why
    assert [tuner_clear_why(d) for d in (1, 2, 3)] == ["the radio is transmitting", "a tune is running or starting", "no tuner"]
    assert tuner_clear_why(0) == "busy" == tuner_clear_why(9)
    for d in (1, 2, 3):
        e = decode_payload(T.ERROR, encode_payload(T.ERROR, {"code": Err.BUSY, "about_type": T.TUNER_MEM_CLEAR, "about_seq": 5, "detail": d}))
        assert (e["code"], e["about_type"], e["detail"]) == (7, 0xAF, d)


if __name__ == "__main__":
    VECTORS.write_text(vectors_text())
    print(f"wrote {VECTORS}", file=sys.stderr)


def test_ft8_clock_sources():
    """FT8_STATE's clock byte: 3 is the GPS (gps-clock), the C enum oproto_ft8_clock's order."""
    from pmr171 import oproto as O
    assert (O.FT8_CLOCK_LOCAL, O.FT8_CLOCK_RTC, O.FT8_CLOCK_LINK, O.FT8_CLOCK_GPS) == (0, 1, 2, 3)
    assert O.FT8_CLOCKS[O.FT8_CLOCK_GPS] == "gps" and len(O.FT8_CLOCKS) == 4
    h = (Path(__file__).resolve().parents[2] / "firmware/oproto/oproto.h").read_text()
    assert "OPROTO_FT8_CLOCK_GPS = 3" in h

def test_state_power_step():
    """1.6: STATE's u8 power step after the 14 bytes, and STATE_SET's bit 5."""
    f = {"rx_hz": 14200000, "tx_hz": 14200000, "mode": 1, "flags": 0, "filter_hz": 2400, "power_dw": 0, "power_step": 5}
    p = encode_payload(T.STATE, f)
    assert len(p) == 15 and p[14] == 5 and decode_payload(T.STATE, p) == f
    assert "power_step" not in decode_payload(T.STATE, p[:14])
    s = encode_payload(T.STATE_SET, {"power_step": 25})
    assert s == bytes((0x20, 25)) and decode_payload(T.STATE_SET, s) == {"mask": 0x20, "power_step": 25}


def test_state_rit_xit():
    """vfo-keep: RIT and XIT ride after the power step (0 when not in steps); an older reader stops at the step"""
    f = {"rx_hz": 14200000, "tx_hz": 14200000, "mode": 1, "flags": 0, "filter_hz": 2400, "power_dw": 0,
         "rit_hz": -340, "xit_hz": 1200}
    p = encode_payload(T.STATE, f)
    assert len(p) == 19 and p[14] == 0
    d = decode_payload(T.STATE, p)
    assert d["rit_hz"] == -340 and d["xit_hz"] == 1200 and d["power_step"] == 0
    assert "rit_hz" not in decode_payload(T.STATE, p[:15])
    assert len(encode_payload(T.STATE, dict(f, rit_hz=0, xit_hz=0))) == 14


def test_vfo_ctl():
    """ctl-vfo: VFO_CTL 0xA3, cap bit 21, control; u8 action, s16 value"""
    from pmr171.oproto import CAP_VFO, MINOR, VFO_XIT, vfo_ctl_bad
    assert T.VFO_CTL == 0xA3 and CAP_VFO == 1 << 21 and VFO_XIT == 6
    assert needs_control(T.VFO_CTL, {"action": 0, "value": 0})
    assert encode_payload(T.VFO_CTL, {"action": 6, "value": -1200}) == bytes((6, 0x50, 0xFB))
    assert decode_payload(T.VFO_CTL, bytes((3, 0xFF, 0x7F))) == {"action": 3, "value": 32767}   # A=B: value not read
    assert [vfo_ctl_bad(*a) for a in ((4, 1), (4, -1), (5, 1200), (5, -1201), (7, 0), (0, 999))] == [False, True, False, True, True, False]
    with pytest.raises(OprotoError):
        decode_payload(T.VFO_CTL, bytes((4, 2, 0)))

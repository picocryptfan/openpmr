# SPDX-License-Identifier: GPL-3.0-or-later
import struct

from pmr171 import build, Cmd, Mode
from pmr171.status import decode_status, decode_params
from pmr171.channel import Channel, write_command, parse_read_reply, read_request


def _status_payload(**over):
    d = bytearray(24)
    d[0] = over.get("tx", 0)
    d[1] = over.get("mode_a", Mode.USB)
    d[2] = over.get("mode_b", Mode.LSB)
    struct.pack_into(">I", d, 3, over.get("freq_a", 14_074_000))
    struct.pack_into(">I", d, 7, over.get("freq_b", 7_074_000))
    d[11] = over.get("chan", 0)
    d[12] = over.get("nrnb", 1)
    d[13] = over.get("rit", 60)          # +60 bias -> 0 Hz
    d[15] = over.get("filt", 12)
    d[16] = over.get("span", 3)
    d[17] = over.get("volt", 138)        # -> 13.8 V
    d[18], d[19], d[20] = 12, 34, 56
    d[21] = over.get("flags", 0b100011)  # BT + GPS + hi-power
    d[22] = over.get("spo", 0x09)        # S9
    d[23] = over.get("saa", 0x00)
    return bytes(d)


def test_decode_status_fields():
    st = decode_status(_status_payload())
    assert st.tx is False
    assert st.vfo_a_hz == 14_074_000 and st.vfo_b_hz == 7_074_000
    assert st.vfo_a == Mode.USB and st.vfo_b == Mode.LSB
    assert st.voltage == 13.8
    assert st.rit_hz == 0
    assert (st.utc.hour, st.utc.minute, st.utc.second) == (12, 34, 56)
    assert st.bt and st.gps and st.high_power and not st.lora
    assert st.s_meter_db == 0        # S9 -> 0 dB


def test_decode_status_vfo_b_in_use():
    assert decode_status(_status_payload()).vfo_b_in_use is False
    st = decode_status(_status_payload(chan=1))
    assert st.vfo_b_in_use is True
    assert st.on_memory_channel is True      # old name, same value


def test_decode_status_rit_bias():
    st = decode_status(_status_payload(rit=60 + 5))
    assert st.rit_hz == 50


def test_decode_status_po_meter():
    st = decode_status(_status_payload(spo=0x80 | 0x08))  # PO, index 8
    assert st.meter_is_po and st.tx_power_w == 100 and st.s_meter_db is None


def test_decode_params_bias_correction():
    d = bytes(range(30))
    p = decode_params(d)
    assert p.raw_fields["svol"] == 0            # d[0]
    assert p.headphone_volume == d[1] - 0x32
    assert p.bass == d[4] - 0x14
    assert p.ref_level == 0x15 - d[15]
    assert p.spec_speed == 0x1F - d[16]
    assert p.peak == d[13] // 10


def test_channel_write_layout():
    ch = Channel(index=42, rx_hz=145_500_000, tx_hz=145_500_000,
                 rx_mode=int(Mode.NFM), tx_mode=int(Mode.NFM),
                 rx_ctcss_index=21, tx_ctcss_index=13, name="RPT-1")
    f = write_command(ch)
    assert f[5] == Cmd.CHAN_WRITE
    data = f[6:-2]
    assert struct.unpack(">H", data[0:2])[0] == 42
    assert data[2] == Mode.NFM and data[3] == Mode.NFM
    assert struct.unpack(">I", data[4:8])[0] == 145_500_000
    assert struct.unpack(">I", data[8:12])[0] == 145_500_000
    assert data[12] == 13 and data[13] == 21          # TX tone first
    assert data[14:26].rstrip(b"\x00") == b"RPT-1"


def test_channel_read_roundtrip():
    ch = Channel(7, 439_000_000, 431_400_000, int(Mode.NFM), int(Mode.NFM), 21, 13, "DB0XYZ")
    # emulate the radio's 0x41 reply DATA from our own record
    data = (struct.pack(">H", 7) + bytes((ch.rx_mode, ch.tx_mode))
            + struct.pack(">I", ch.rx_hz) + struct.pack(">I", ch.tx_hz)
            + bytes((13, 21))                                  # TX tone first
            + ch.name.encode().ljust(12, b"\x00"))
    got = parse_read_reply(data)
    assert got.index == 7 and got.rx_hz == 439_000_000 and got.tx_hz == 431_400_000
    assert got.name == "DB0XYZ" and got.split is True
    assert got.tx_ctcss_hz == 100.0 and got.rx_ctcss_hz == 131.8


def test_read_request_frame():
    f = read_request(999)
    assert f[5] == Cmd.CHAN_READ
    assert struct.unpack(">H", f[6:8])[0] == 999

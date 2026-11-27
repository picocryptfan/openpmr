# SPDX-License-Identifier: GPL-3.0-or-later
import struct

import pmr171
from pmr171 import build, parse, crc16_ccitt, Cmd, Mode
from pmr171 import protocol as P


def test_crc_known_answer():
    # CRC-16/CCITT-FALSE of "123456789" is 0x29B1
    assert crc16_ccitt(b"123456789") == 0x29B1


def test_crc_matches_hamlib_get_status_frame():
    # guohetec_get_status(): {A5 A5 A5 A5, 0x03, 0x0B, crc_hi, crc_lo},
    # crc over &command[4] for 2 bytes == [LEN, CMD].
    frame = build(Cmd.STATUS)
    assert frame[:4] == b"\xA5\xA5\xA5\xA5"
    assert frame[4] == 0x03 and frame[5] == 0x0B
    assert len(frame) == 8
    assert crc16_ccitt(frame[4:6]) == (frame[6] << 8 | frame[7])


def test_frame_lengths():
    assert len(build(0x07, b"\x00")) == 9          # PTT
    assert len(build(0x0B)) == 8                   # status poll
    assert len(build(0x09, b"\x00" * 8)) == 16     # set-freq
    for n in (0, 1, 8, 30, 252):
        f = build(0x2E, b"\x11" * n)
        assert f[4] == n + 3 and len(f) == 8 + n


def test_ptt_polarity():
    # Hamlib pmr171_set_ptt: RIG_PTT_ON -> data 0x00
    assert P.ptt(True)[6] == 0x00
    assert P.ptt(False)[6] == 0x01


def test_set_frequency_big_endian_both_vfos():
    f = P.set_frequency(14_074_000, 7_074_000)
    assert f[5] == Cmd.SET_FREQ and f[4] == 11
    assert struct.unpack(">I", f[6:10])[0] == 14_074_000
    assert struct.unpack(">I", f[10:14])[0] == 7_074_000
    body = f[4:4 + f[4] - 1]
    assert crc16_ccitt(body) == (f[-2] << 8 | f[-1])


def test_roundtrip_parse():
    for maker in (P.status_poll(), P.set_frequency(1, 2), P.ptt(True),
                  build(0x2E, bytes(range(30)))):
        fr, rest = parse(maker)
        assert rest == b""
        assert fr is not None and fr.crc_ok
        assert build(fr.cmd, fr.data) == maker


def test_parse_stream_with_garbage_and_split():
    a = P.status_poll()
    b = P.ptt(True)
    stream = b"\x00\x11" + a[:5] + a[5:] + b"junk" + b
    fr1, rest = parse(stream)
    assert fr1.cmd == Cmd.STATUS and fr1.crc_ok
    fr2, rest = parse(rest)
    assert fr2.cmd == Cmd.PTT and fr2.crc_ok
    fr3, rest = parse(rest)
    assert fr3 is None


def test_parse_detects_bad_crc():
    f = bytearray(P.status_poll())
    f[-1] ^= 0xFF
    fr, _ = parse(bytes(f))
    assert fr is not None and not fr.crc_ok


def test_decoder_incremental():
    d = pmr171.Decoder()
    whole = P.status_poll() + P.ptt(False)
    got = []
    for i in range(0, len(whole), 3):
        got += list(d.feed(whole[i:i + 3]))
    assert [g.cmd for g in got] == [Cmd.STATUS, Cmd.PTT]
    assert all(g.crc_ok for g in got)


def test_spectrum_frame_v2():
    payload = bytes(range(80))
    fr, rest = parse(b"\x7e\x7e\x7e\x7e" + payload + b"\xa5")
    assert fr is not None and fr.cmd == 0x7E and fr.data == payload


def test_mode_and_ctcss_tables():
    assert Mode.USB == 0 and Mode.NFM == 6 and Mode.DMR == 9
    assert P.ctcss_index(0.0) == 0
    assert P.ctcss_index(88.5) == 9
    assert abs(P.CTCSS_HZ[P.ctcss_index(146.0)] - 146.2) < 0.3

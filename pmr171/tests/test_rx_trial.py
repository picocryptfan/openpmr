"""tools/rx-trial.py: the allowlist refuses every sending frame, and the summary holds no decoded text."""
import importlib.util
import io
import os
import struct

import pytest

from pmr171.oproto import Stream, T, frame

_PATH = os.path.join(os.path.dirname(__file__), "..", "..", "tools", "rx-trial.py")
_spec = importlib.util.spec_from_file_location("rx_trial", _PATH)
rx = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(rx)

DEC_ITEM = 600


def stock_cat(cmd: int, data: bytes = b"") -> bytes:
    """A stock CAT frame (A5 A5 A5 A5, length, command, data, CRC), as the radio's own parser takes it."""
    return b"\xA5\xA5\xA5\xA5" + bytes([len(data) + 3, cmd]) + data + b"\x00\x00"


REFUSED = [
    ("PTT on", frame(T.PTT, 1, b"\x01")),
    ("PTT off too", frame(T.PTT, 1, b"\x00")),
    ("FT8_SEND", frame(T.FT8_SEND, 1, struct.pack("<BBH", 1, 0, 1500))),
    ("FT8_SEND stop", frame(T.FT8_SEND, 1, struct.pack("<BBH", 0, 0, 1500))),
    ("JS8_SEND", frame(T.JS8_SEND, 1, struct.pack("<BH", 3, 1500))),
    ("TEXT_SEND", frame(T.TEXT_SEND, 1, b"\x01\x01CQ")),
    ("PACKET from the client", frame(T.PACKET, 1, bytes(17))),
    ("KEY press", frame(T.KEY, 1, b"\x10\x00\x00")),
    ("SET_STEP", frame(T.SET_STEP, 1, struct.pack("<Hb", DEC_ITEM, 1))),
    ("AUDIO", frame(T.AUDIO, 1, bytes(4))),
    ("FT8_STATION", frame(T.FT8_STATION, 1, b"")),
    ("SSTV_SEND", frame(T.SSTV_SEND, 1, b"\x01\x00")),
    ("SAT_CTL", frame(T.SAT_CTL, 1, bytes(24))),
    ("TIME_SET", frame(T.TIME_SET, 1, bytes(10))),
    ("UPDATE_BEGIN", frame(T.UPDATE_BEGIN, 1, bytes(8))),
    ("STATE_SET TX Hz", frame(T.STATE_SET, 1, b"\x02" + struct.pack("<I", 7074000))),
    ("STATE_SET power", frame(T.STATE_SET, 1, b"\x10" + struct.pack("<H", 1))),
    ("STATE_SET power step", frame(T.STATE_SET, 1, b"\x20\x01")),
    ("SET_VALUE another item", frame(T.SET_VALUE, 1, struct.pack("<Hi", 1, 1))),
    ("FT8_CTL Olivia", frame(T.FT8_CTL, 1, b"\x08")),
    ("JS8_CTL out of range", frame(T.JS8_CTL, 1, struct.pack("<Bh", 9, 0))),
    ("audio stream", frame(T.SUBSCRIBE, 1, struct.pack("<BBH", Stream.AUDIO, 1, 0))),
    ("stock CAT PTT (0x07)", stock_cat(0x07, b"\x01")),
    ("stock CAT tune", stock_cat(0x0B, b"\x01")),
    ("raw bytes", b"TX;"),
    ("a frame with a wrong length", frame(T.STATE_GET, 1, b"")[:-1]),
]

ALLOWED = [
    frame(T.HELLO, 1, b"\x01\x06\x00\x04\x00"),
    frame(T.CONTROL, 1, b"\x01"),
    frame(T.STATE_GET, 1),
    frame(T.STATE_SET, 1, b"\x05" + struct.pack("<IB", 7074000, 1)),
    frame(T.SUBSCRIBE, 1, struct.pack("<BBH", Stream.SPECTRUM, 2, 512)),
    frame(T.FT8_CTL, 1, b"\x01"),
    frame(T.FT8_CTL, 1, b"\x00"),
    frame(T.FT8_CLOCK, 1, struct.pack("<I", 1000)),
    frame(T.JS8_CTL, 1, struct.pack("<Bh", 1, 0)),
    frame(T.JS8_TABLE, 1, b"\x00"),
    frame(T.SET_VALUE, 1, struct.pack("<Hi", DEC_ITEM, 3)),
    frame(T.PING, 1, bytes(4)),
    frame(T.BYE, 1),
]


@pytest.mark.parametrize("name,data", REFUSED, ids=[n for n, _ in REFUSED])
def test_refused(name, data):
    with pytest.raises(rx.Refused):
        rx.check_out(data, DEC_ITEM)


@pytest.mark.parametrize("data", ALLOWED)
def test_allowed(data):
    assert rx.check_out(data, DEC_ITEM) == data[4]


def test_set_value_refused_before_the_decoder_is_known():
    with pytest.raises(rx.Refused):
        rx.check_out(frame(T.SET_VALUE, 1, struct.pack("<Hi", DEC_ITEM, 3)), None)


class FakePort:
    def __init__(self):
        self.out, self.to_read = [], b""

    def write(self, data):
        self.out.append(bytes(data))

    def read(self, timeout):
        data, self.to_read = self.to_read, b""
        return data


def test_link_never_writes_a_refused_frame():
    port = FakePort()
    link = rx.Link(port, io.StringIO())
    for mtype, p in ((T.PTT, b"\x01"), (T.FT8_SEND, bytes(4)), (T.TEXT_SEND, b"\x01\x01X"), (T.PACKET, bytes(17))):
        with pytest.raises(rx.Refused):
            link.send(mtype, p)
    assert port.out == []
    link.send(T.STATE_GET)
    assert len(port.out) == 1


def ft8_list(slot, lines):
    body = b"".join(struct.pack("<bhHBB", snr, 0, hz, 0, len(t)) + t for snr, hz, t in lines)
    return struct.pack("<HBBB", slot, 1, 1, len(lines)) + body


def test_summary_counts_and_no_text():
    port = FakePort()
    link = rx.Link(port, io.StringIO())
    port.to_read = (frame(T.FT8_LIST, 1, ft8_list(10, [(-12, 800, b"CQ ZZ9ZZZ AA00"), (3, 1500, b"QQ1QQ QQ2QQ RR73")]))
                    + frame(T.FT8_LIST, 2, ft8_list(11, [(-20, 900, b"CQ ZZ9ZZZ AA00")]))
                    + frame(T.METERS, 3, struct.pack("<hHHHh", -1105, 0, 0, 7400, 250))
                    + frame(T.TEXT, 4, b"\x01\x01CQ CQ DE ZZ9ZZZ"))
    link.pump(0)
    line = link.stats.line()
    assert "ft8 slots 2 decodes 3 per-slot [2, 1]" in line
    assert "snr -20..3 dB" in line
    assert "signal -110.5..-110.5 dBm" in line
    for secret in ("ZZ9ZZZ", "AA00", "QQ1QQ", "RR73"):
        assert secret not in line


def test_garbage_and_errors_counted():
    port = FakePort()
    link = rx.Link(port, io.StringIO())
    bad = struct.pack("<HBBB", 1, 1, 1, 2) + struct.pack("<bhHBB", 0, 0, 0, 0, 40)
    port.to_read = frame(T.FT8_LIST, 1, bad) + frame(T.ERROR, 2, bytes([4, T.FT8_CTL, 9, 0]))
    link.pump(0)
    assert link.stats.garbage == 1
    assert link.stats.errors == [(4, T.FT8_CTL, 9, 0)]


def test_find_peak():
    lv = [-120.0] * 64
    lv[40] = -90.0
    pk = rx.find_peak([(7030000, 64000, lv)], 7000000, 7060000)
    assert pk[1] == 30.0 and abs(pk[0] - (7030000 - 32000 + 40.5 * 1000)) < 1
    assert rx.find_peak([(7030000, 64000, lv)], 7100000, 7200000) is None


def test_request_raises_on_the_radios_error():
    port = FakePort()
    link = rx.Link(port, io.StringIO())
    port.to_read = frame(T.ERROR, 1, bytes([4, T.FT8_CTL, 1, 0]))
    with pytest.raises(rx.RadioRefused):
        link.request(T.FT8_CTL, b"\x01", {T.FT8_STATE}, timeout=0.5)


MENU = {"choices": {"600": {"label": "CW decoder", "names": ["Off", "On"]},
                    "601": {"label": "TX lock", "names": ["Off", "On"]}}}


def test_decoder_choice_only_decoder_settings():
    assert rx.decoder_choice(MENU, "CW decoder=On") == (600, 1)
    with pytest.raises(rx.Refused):
        rx.decoder_choice(MENU, "TX lock=Off")
    with pytest.raises(rx.Refused):
        rx.decoder_choice(MENU, "CW decoder=Loud")


def test_batch_refuses_more_than_an_hour(tmp_path):
    rows = tmp_path / "rows.txt"
    rows.write_text("a --secs 900\nb --secs 900\nc --secs 900\nd --secs 900\ne --secs 60\n")
    with pytest.raises(SystemExit):
        rx.batch("/nonexistent", str(tmp_path), str(rows))


def test_rows_parse_with_quoted_labels():
    a = rx.parser().parse_args(rx.shlex.split("cw-40m --hz 7030000 --mode 2 --decoder 'set:CW decoder=On'"))
    assert a.decoder == "set:CW decoder=On" and a.hz == 7030000


class _Port:
    def __init__(self):
        self.out = b""

    def write(self, data):
        self.out += data


def test_cat_frames_refused_without_cat():
    for cmd, d in ((0x09, struct.pack(">II", 7074000, 0)), (0x0A, bytes([0, 0xFF]))):
        with pytest.raises(rx.Refused):
            rx.check_out(rx.cat_frame(cmd, d))


def test_cat_allowlist_only_freq_and_mode():
    ok = rx.cat_frame(0x09, struct.pack(">II", 7074000, 0))
    assert rx.check_out(ok, cat=True) == 0x109
    assert rx.check_out(rx.cat_frame(0x0A, bytes([0, 0xFF])), cat=True) == 0x10A
    refused = [rx.cat_frame(0x07, b"\x00"), rx.cat_frame(0x07, b"\x01"), rx.cat_frame(0x00, b"\x00"),
               rx.cat_frame(0x09, struct.pack(">II", 7074000, 7074000)),      # VFO B: TX in split
               rx.cat_frame(0x09, struct.pack(">II", 6000000, 0)),            # outside the ham bands
               rx.cat_frame(0x0A, bytes([0, 0])), rx.cat_frame(0x0A, bytes([9, 0xFF])),
               ok[:-1] + bytes([ok[-1] ^ 1]), stock_cat(0x07, b"\x01")]
    refused += [rx.cat_frame(c, b"\x01") for c in range(0x70) if c not in (0x09, 0x0A)]
    for data in refused:
        with pytest.raises(rx.Refused):
            rx.check_out(data, cat=True)


def test_send_cat_writes_nothing_refused():
    port = _Port()
    link = rx.Link(port, io.StringIO())
    with pytest.raises(rx.Refused):
        link.send_cat(0x09, struct.pack(">II", 7074000, 0))     # a link opened without --cat
    link.cat = True
    with pytest.raises(rx.Refused):
        link.send_cat(0x07, b"\x01")
    assert port.out == b""
    link.send_cat(0x0A, bytes([0, 0xFF]))
    assert port.out == rx.cat_frame(0x0A, bytes([0, 0xFF]))


def test_cat_needs_elf_for_ft8():
    a = rx.parser().parse_args(["r", "--cat", "--hz", "7074000", "--decoder", "ft8"])
    with pytest.raises(rx.Refused):
        rx.run_row_cat(None, a, {"choices": {}}, io.StringIO())
    a = rx.parser().parse_args(["r", "--cat", "--hz", "7085000", "--decoder", "set:DECODER=RTTY"])
    with pytest.raises(rx.Refused):                         # not opened: a setting is read first, so the port
        rx.run_row(None, a, {"choices": {}}, session=False)  # path refuses in run_row
    a = rx.parser().parse_args(["r", "--cat", "--decoder", "aprs"])
    with pytest.raises(rx.Refused):
        rx.run_row_cat(None, a, {"choices": {}}, io.StringIO())

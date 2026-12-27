"""A firmware file cut short: `pmr171 fw update`'s check refuses it. A made-up image, no radio."""
import struct

import pytest

from pmr171 import fwupdate as F

LEN = 0xE0000 + 0x49000


def image(record=True):
    b = bytearray(b"\x5a" * LEN)
    struct.pack_into("<II", b, 0, 0x24080000, F.APP_BASE + 0x301)
    if record:
        struct.pack_into("<8s4I", b, 0x298, b"OPMIMSUM", F.APP_BASE, F.APP_BASE + 0x80000, 0x08100000, F.APP_BASE + LEN)
    struct.pack_into("<I", b, LEN - 4, 0xDEADBEEF)
    return bytes(b)


def test_whole_file_passes():
    ok, padded, errs, _ = F.check_image(image())
    assert ok and not errs and not F.cut_short(padded)


@pytest.mark.parametrize("short", [1, 32, F.SECTOR, LEN // 2])
def test_cut_file_refused(short):
    ok, _, errs, _ = F.check_image(image()[:LEN - short])
    assert not ok
    assert any(e.startswith("the download is incomplete") for e in errs), errs


@pytest.mark.parametrize("short", [0, 1, 32, F.SECTOR, LEN // 2])
def test_no_record_judged_as_before(short):
    assert F.check_image(image(False)[:LEN - short])[0]

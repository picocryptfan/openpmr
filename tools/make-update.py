#!/usr/bin/env python3
"""make-update.py [--past-9] [IN.bin [OUT.bin]]: makes the USB stick update file for the stock bootloader.

Default IN is build/uhsdr/fw-i40h7-pmr171.bin, default OUT build/uhsdr/FW-NEW.bin (the name the bootloader
opens; never commit it). What the stock bootloader does with the file (docs/reports/usb-update.md):
- it erases sector 1 (0x08020000) up to the sector holding the file's last byte, one sector at a time, then
  writes the file from 0x08020000 in 32-byte flash words;
- the last flash word is written whole: past the file's end it takes stale bytes from its read buffer, so
  this tool pads the image with 0xFF to a multiple of 32 bytes;
- before it jumps to the app it checks only the initial stack pointer (word 0), against 0x24000000-0x24100000.
Refused (exit 1): a test image (tools/test-images.txt), an image whose sum (tools/image_sum.py) is wrong or was
never put in, or whose end is missing, an empty image, a stack pointer not strictly inside that range, a reset vector (word 1)
that is not a Thumb address inside the image, and an image that would reach past our app's sectors 1-11
(0x08180000, layout-11: sectors 12-13 hold our store, 14-15 the unit's own store). An image past sector 9 (over 1,179,648
bytes) is taken when this tree's images may go there (PAST_9=1 in tools/check-pmr171-layout.sh beside this file) and it has
the OpenPMR model mark; any other is refused, the stock V3.7.7 file too, unless --past-9 says it is meant. Plain Python, no packages.
"""
import importlib.util
import os
import re
import struct
import sys

APP_BASE = 0x08020000
APP_END = 0x08180000          # end of sector 11 (layout-11); sectors 12-15 are never ours to erase by stick
TEST_IMAGES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "test-images.txt")   # the one list of their texts
OLD_SETTINGS = 0x08140000     # sector 10: releases to 1.0-beta1-test.13 kept settings and keys in 10-11
LAYOUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check-pmr171-layout.sh")
MODEL_MARK = 0x4D504F         # "OPM", vector word 7's top three bytes (firmware/fwwriter/fw_mark.h); the lowest is the models
NOTE = ("note: this file reaches sector %d, where releases up to 1.0-beta1-test.13 keep the settings and keys, and a stick\n"
        "writes without looking. Over one of those they are lost. The release notes must say: on 1.0-beta1-test.13 or older\n"
        "install 1.0-beta1-test.14 or test.15 first, which moves the settings, and start it once; over the cable the radio must\n"
        "run 1.0-beta1-test.15 or later, the first that can write this size (docs/install.md).")
SECTOR = 0x20000              # 128 KB sectors, sector 0 at 0x08000000
FLASH_WORD = 32
SP_LOW, SP_HIGH = 0x24000000, 0x24100000   # the bootloader's range; we require strictly inside it
BOOT_MAX = 0x1E0000           # the bootloader refuses a file above this (error 3)


def image_sum():
    """tools/image_sum.py, beside this file; without it, no update file."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "image_sum.py")
    if not os.path.exists(path):
        sys.exit("no %s" % path)
    spec = importlib.util.spec_from_file_location("image_sum", path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def past_9_open(path=LAYOUT):
    """True when this tree's images may go past sector 9: PAST_9=1 in the layout check. Not readable: False."""
    try:
        with open(path, encoding="utf-8") as f:
            return re.findall(r"^PAST_9=(.*)$", f.read(), re.M) == ["1"]
    except OSError:
        return False


def ours(img):
    return len(img) >= 32 and struct.unpack_from("<I", img, 28)[0] >> 8 == MODEL_MARK


def test_images():
    """[(text, what)] of tools/test-images.txt; no list, no update file."""
    with open(TEST_IMAGES, encoding="ascii") as f:
        rows = [ln.rstrip("\n").split("\t") for ln in f if ln.strip() and not ln.startswith("#")]
    if not rows:
        sys.exit("no test image in %s" % TEST_IMAGES)
    return [(text.encode(), what) for text, what in rows]


def check(img, past_9=False, opened=False):
    """Returns (padded image, list of problems). past_9: --past-9; opened: past_9_open()."""
    errs = []
    errs += ["this is " + what for text, what in test_images() if text in img]
    sums = image_sum()
    state, why = sums.look(img)
    if state not in (sums.OK, sums.NO_RECORD):
        errs.append(why)
    if len(img) < 8:
        return img, ["image too short for a vector table (%d bytes)" % len(img)]
    sp, reset = struct.unpack_from("<II", img, 0)
    if not SP_LOW < sp < SP_HIGH:
        errs.append("stack pointer 0x%08x outside 0x%08x-0x%08x" % (sp, SP_LOW, SP_HIGH))
    if not reset & 1:
        errs.append("reset vector 0x%08x is not a Thumb address" % reset)
    elif not APP_BASE <= (reset & ~1) < APP_BASE + len(img):
        errs.append("reset vector 0x%08x outside the image (0x%08x-0x%08x)"
                    % (reset, APP_BASE, APP_BASE + len(img)))
    padded = img + b"\xff" * (-len(img) % FLASH_WORD)
    if APP_BASE + len(padded) > APP_END or len(padded) > BOOT_MAX:
        errs.append("image of %d bytes ends at 0x%08x, past sector 11 (0x%08x)"
                    % (len(padded), APP_BASE + len(padded), APP_END))
    elif APP_BASE + len(padded) > OLD_SETTINGS and not past_9 and not (opened and ours(img)):
        errs.append("image of %d bytes ends at 0x%08x, past sector 9 (0x%08x), %s; --past-9 allows it"
                    % (len(padded), APP_BASE + len(padded), OLD_SETTINGS,
                       "and has no OpenPMR model mark, as a stock firmware file" if opened else
                       "where no image of this tree may go (PAST_9 is not 1 in tools/check-pmr171-layout.sh)"))
    return padded, errs


def main(argv):
    past_9 = "--past-9" in argv[1:]
    argv = [a for a in argv if a != "--past-9"]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    src = argv[1] if len(argv) > 1 else os.path.join(root, "build/uhsdr/fw-i40h7-pmr171.bin")
    dst = argv[2] if len(argv) > 2 else os.path.join(os.path.dirname(src), "FW-NEW.bin")
    with open(src, "rb") as f:
        img = f.read()
    padded, errs = check(img, past_9, past_9_open())
    if errs:
        for e in errs:
            print("refused: " + e, file=sys.stderr)
        return 1
    with open(dst, "wb") as f:
        f.write(padded)
    last = (APP_BASE + len(padded) - 1 - 0x08000000) // SECTOR
    sp, reset = struct.unpack_from("<II", padded, 0)
    print("%s: %d bytes (%d padding), sp=0x%08x reset=0x%08x, erases sectors 1-%d"
          % (dst, len(padded), len(padded) - len(img), sp, reset, last))
    if APP_BASE + len(padded) > OLD_SETTINGS:
        print(NOTE % last)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

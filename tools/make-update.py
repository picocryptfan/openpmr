#!/usr/bin/env python3
"""make-update.py [--past-9] [IN.bin [OUT.bin]]: makes the USB stick update file for the stock bootloader.

Default IN is build/uhsdr/fw-i40h7-pmr171.bin, default OUT build/uhsdr/FW-NEW.bin (the name the bootloader
opens; never commit it). What the stock bootloader does with the file (docs/reports/usb-update.md):
- it erases sector 1 (0x08020000) up to the sector holding the file's last byte, one sector at a time, then
  writes the file from 0x08020000 in 32-byte flash words;
- the last flash word is written whole: past the file's end it takes stale bytes from its read buffer, so
  this tool pads the image with 0xFF to a multiple of 32 bytes;
- before it jumps to the app it checks only the initial stack pointer (word 0), against 0x24000000-0x24100000.
Refused (exit 1): an empty image, a stack pointer not strictly inside that range, a reset vector (word 1)
that is not a Thumb address inside the image, and an image that would reach past our app's sectors 1-11
(0x08180000, layout-11: sectors 12-13 hold our store, 14-15 the unit's own store). Refused too without --past-9: an image
past sector 9 (over 1,179,648 bytes), which no release may be before the owner opens it (PAST_9 in
tools/check-pmr171-layout.sh). Plain Python, no packages.
"""
import os
import struct
import sys

APP_BASE = 0x08020000
APP_END = 0x08180000          # end of sector 11 (layout-11); sectors 12-15 are never ours to erase by stick
CRASH_MARK = b"PMR171 CRASH TEST IMAGE"   # firmware-pmr171-crash only (pmr171_fault.c)
UNKNOWN_MARK = b"PMR171 UNKNOWN BOARD TEST IMAGE"   # firmware-pmr171-unknown only (firmware/rfpath/rfp_board.c)
VUB_MARK = b"PMR171 VUHF BENCH TEST IMAGE"   # firmware-pmr171-vubench only (firmware/vubench/vubench.c)
OLD_SETTINGS = 0x08140000     # sector 10: releases to 1.0-beta1-test.13 kept settings and keys in 10-11
NOTE = ("note: this file reaches sector %d, where releases up to 1.0-beta1-test.13 keep the settings and keys, and a stick\n"
        "writes without looking. Over one of those they are lost. The release notes must say: install the release that moves the\n"
        "settings first, and start it once (docs/install.md).")
SECTOR = 0x20000              # 128 KB sectors, sector 0 at 0x08000000
FLASH_WORD = 32
SP_LOW, SP_HIGH = 0x24000000, 0x24100000   # the bootloader's range; we require strictly inside it
BOOT_MAX = 0x1E0000           # the bootloader refuses a file above this (error 3)


def check(img, past_9=False):
    """Returns (padded image, list of problems)."""
    errs = []
    if CRASH_MARK in img:
        errs.append("this is the crash test image: it stops at start-up on purpose")
    if UNKNOWN_MARK in img:
        errs.append("this is the unknown-board test image: receive only on every radio, never a release")
    if VUB_MARK in img:
        errs.append("this is the V/UHF bench image: it keys 2 m and 70 cm on one bench only, never a release")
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
    elif APP_BASE + len(padded) > OLD_SETTINGS and not past_9:
        errs.append("image of %d bytes ends at 0x%08x, past sector 9 (0x%08x): no release goes there yet; --past-9 allows it"
                    % (len(padded), APP_BASE + len(padded), OLD_SETTINGS))
    return padded, errs


def main(argv):
    past_9 = "--past-9" in argv[1:]
    argv = [a for a in argv if a != "--past-9"]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    src = argv[1] if len(argv) > 1 else os.path.join(root, "build/uhsdr/fw-i40h7-pmr171.bin")
    dst = argv[2] if len(argv) > 2 else os.path.join(os.path.dirname(src), "FW-NEW.bin")
    with open(src, "rb") as f:
        img = f.read()
    padded, errs = check(img, past_9)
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

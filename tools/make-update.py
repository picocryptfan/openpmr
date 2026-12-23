#!/usr/bin/env python3
"""make-update.py [IN.bin [OUT.bin]]: makes the USB stick update file for the stock bootloader.

Default IN is build/uhsdr/fw-i40h7-pmr171.bin, default OUT build/uhsdr/FW-NEW.bin (the name the bootloader
opens; never commit it). What the stock bootloader does with the file (docs/reports/usb-update.md):
- it erases sector 1 (0x08020000) up to the sector holding the file's last byte, one sector at a time, then
  writes the file from 0x08020000 in 32-byte flash words;
- the last flash word is written whole: past the file's end it takes stale bytes from its read buffer, so
  this tool pads the image with 0xFF to a multiple of 32 bytes;
- before it jumps to the app it checks only the initial stack pointer (word 0), against 0x24000000-0x24100000.
Refused (exit 1): an empty image, a stack pointer not strictly inside that range, a reset vector (word 1)
that is not a Thumb address inside the image, and an image that would reach past our app's sectors 1-9
(0x08140000: sectors 10-11 hold our config store, 14-15 the unit's own store). Plain Python, no packages.
"""
import os
import struct
import sys

APP_BASE = 0x08020000
APP_END = 0x08140000          # end of sector 9; sectors 10-15 are never ours to erase by stick
CRASH_MARK = b"PMR171 CRASH TEST IMAGE"   # firmware-pmr171-crash only (pmr171_fault.c)
SECTOR = 0x20000              # 128 KB sectors, sector 0 at 0x08000000
FLASH_WORD = 32
SP_LOW, SP_HIGH = 0x24000000, 0x24100000   # the bootloader's range; we require strictly inside it
BOOT_MAX = 0x1E0000           # the bootloader refuses a file above this (error 3)


def check(img):
    """Returns (padded image, list of problems)."""
    errs = []
    if CRASH_MARK in img:
        errs.append("this is the crash test image: it stops at start-up on purpose")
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
        errs.append("image of %d bytes ends at 0x%08x, past sector 9 (0x%08x)"
                    % (len(padded), APP_BASE + len(padded), APP_END))
    return padded, errs


def main(argv):
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    src = argv[1] if len(argv) > 1 else os.path.join(root, "build/uhsdr/fw-i40h7-pmr171.bin")
    dst = argv[2] if len(argv) > 2 else os.path.join(os.path.dirname(src), "FW-NEW.bin")
    with open(src, "rb") as f:
        img = f.read()
    padded, errs = check(img)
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
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

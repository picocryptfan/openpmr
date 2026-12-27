#!/usr/bin/env python3
"""image_sum.py --put ELF | --check FILE...: the CRC-32 over a whole firmware image (firmware/imgsum/imgsum.h).

--put, which the firmware's Makefile runs after the link, writes the sum into the ELF's record, so the .bin, the .dfu and
FW-NEW.bin made from it carry it too. The same ELF always gets the same sum. It refuses an ELF whose loaded bytes aren't
exactly the two pieces the record names: the radio would then add up other bytes than were programmed.
--check says of each ELF or plain image: "sum ok" (exit 0), or exit 1 for a wrong sum, a file that ends before the image
does, or a record the sum was never put in. An image with no record at all (releases up to 1.0-beta1-test.15, the stock's)
is told apart: exit 3. Plain Python, no packages."""
import struct
import sys
import zlib

BASE = 0x08020000
MAGIC = b"OPMIMSUM"
NOT_PUT, PUT = b"NONE", b"SUM1"
REC = struct.Struct("<8s4I4sI")         # imgsum_rec_t: magic, lo1, end1, lo2, end2, state, sum
LEFT_OUT = 8                            # state and sum: the record's last two words
OK, NO_RECORD, NOT_SUMMED, WRONG, CUT = "ok", "no record", "not summed", "wrong", "cut short"


def record(img):
    """The record's offset, None when there is none. ValueError: more than one, or one that makes no sense."""
    at, i = [], img.find(MAGIC)
    while i >= 0:
        at.append(i)
        i = img.find(MAGIC, i + 1)
    if not at:
        return None
    if len(at) > 1:
        raise ValueError("%d sum records" % len(at))
    if at[0] & 3 or at[0] + REC.size > len(img):
        raise ValueError("a sum record at 0x%x of %d bytes" % (at[0], len(img)))
    _, lo1, end1, lo2, end2, _, _ = REC.unpack_from(img, at[0])
    if not (lo1 == BASE and BASE + at[0] + REC.size <= end1 <= lo2 < end2) or (end1 | lo2 | end2) & 3:
        raise ValueError("a sum record with the pieces 0x%08x-0x%08x and 0x%08x-0x%08x" % (lo1, end1, lo2, end2))
    return at[0]


def total(img, at):
    """The CRC-32 of both pieces without the record's last two words."""
    _, lo1, end1, lo2, end2, _, _ = REC.unpack_from(img, at)
    hole = at + REC.size - LEFT_OUT
    crc = zlib.crc32(img[:hole])
    crc = zlib.crc32(img[hole + LEFT_OUT:end1 - BASE], crc)
    return zlib.crc32(img[lo2 - BASE:end2 - BASE], crc)


def look(img):
    """(one of OK, NO_RECORD, NOT_SUMMED, WRONG, CUT; words for it) of a plain image that starts at 0x08020000."""
    try:
        at = record(img)
    except ValueError as e:
        return WRONG, str(e)
    if at is None:
        return NO_RECORD, "it carries no sum: an older image, or not ours"
    end2, state, want = REC.unpack_from(img, at)[4:]
    if len(img) < end2 - BASE:
        return CUT, "the file is cut short: %d bytes, and its image has %d" % (len(img), end2 - BASE)
    if state == NOT_PUT:
        return NOT_SUMMED, "the sum was never put in (tools/image_sum.py --put)"
    got = total(img, at)
    if state != PUT or got != want:
        return WRONG, "the image's bytes don't match its sum (0x%08x, and it says 0x%08x)" % (got, want)
    return OK, "sum 0x%08x" % want


def pieces(elf):
    """[(address, offset in the file, size)] of what an ELF32 loads into flash, joined where one ends at the next."""
    if elf[:6] != b"\x7fELF\x01\x01":
        raise ValueError("not a little-endian ELF32")
    phoff, = struct.unpack_from("<I", elf, 28)
    phsize, phnum = struct.unpack_from("<HH", elf, 42)
    out = []
    for i in range(phnum):
        kind, off, _, paddr, size = struct.unpack_from("<5I", elf, phoff + i * phsize)
        if kind == 1 and size:
            out.append((paddr, off, size))
    return sorted(out)


def elf_image(elf):
    """The plain image an ELF programs, gaps as 0 (objcopy's fill), and its joined pieces [(lo, end)]."""
    img, runs = bytearray(), []
    for addr, off, size in pieces(elf):
        if addr < BASE + len(img):
            raise ValueError("loads 0x%08x, before 0x%08x" % (addr, BASE + len(img)))
        if off + size > len(elf):
            raise ValueError("the ELF is cut short")
        if runs and runs[-1][1] == addr:
            runs[-1] = (runs[-1][0], addr + size)
        else:
            runs.append((addr, addr + size))
        if addr + size > 0x08200000:
            raise ValueError("loads 0x%08x, past the flash" % addr)
        img += bytes(addr - BASE - len(img)) + elf[off:off + size]
    return bytes(img), runs


def put(path):
    with open(path, "rb") as f:
        elf = bytearray(f.read())
    img, runs = elf_image(elf)
    at = record(img)
    if at is None:
        raise ValueError("no sum record in it")
    _, lo1, end1, lo2, end2, state, _ = REC.unpack_from(img, at)
    if runs != [(lo1, end1), (lo2, end2)]:
        raise ValueError("it loads %s, and its record names 0x%08x-0x%08x 0x%08x-0x%08x"
                         % (" ".join("0x%08x-0x%08x" % r for r in runs), lo1, end1, lo2, end2))
    if state not in (NOT_PUT, PUT):
        raise ValueError("an unknown state in its sum record")
    crc, where = total(img, at), BASE + at + REC.size - LEFT_OUT
    off = [o + where - a for a, o, n in pieces(elf) if a <= where and where + LEFT_OUT <= a + n]
    if len(off) != 1:
        raise ValueError("the sum record isn't in one loaded piece")
    struct.pack_into("<4sI", elf, off[0], PUT, crc)
    with open(path, "r+b") as f:
        f.seek(off[0])
        f.write(elf[off[0]:off[0] + LEFT_OUT])
    return crc


def main(argv):
    if len(argv) == 3 and argv[1] == "--put":
        try:
            print("image sum 0x%08x put in %s" % (put(argv[2]), argv[2]))
        except (OSError, ValueError, struct.error) as e:
            print("image sum: %s: %s" % (argv[2], e), file=sys.stderr)
            return 1
        return 0
    if len(argv) < 3 or argv[1] != "--check":
        print("usage: image_sum.py --put ELF | --check FILE...", file=sys.stderr)
        return 2
    worst = 0
    for path in argv[2:]:
        try:
            with open(path, "rb") as f:
                img = f.read()
            state, why = look(elf_image(img)[0] if img[:4] == b"\x7fELF" else img)
        except (OSError, ValueError, struct.error) as e:
            state, why = WRONG, str(e)
        print("image sum %s: %s: %s" % ("ok" if state == OK else "none" if state == NO_RECORD else "FAIL", path, why))
        worst = max(worst, {OK: 0, NO_RECORD: 3}.get(state, 4))
    return {4: 1}.get(worst, worst)


if __name__ == "__main__":
    sys.exit(main(sys.argv))

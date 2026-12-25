#!/usr/bin/env python3
"""Host test for tools/make-update.py on made-up images (no stock bytes). Run:
~/Work/.venv/bin/python -I tools/test-make-update.py   (prints one line per case and a total)."""
import os
import struct
import subprocess
import sys
import tempfile

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "make-update.py")


def image(size, sp=0x2407FFF8, reset=0x080202E9):
    body = bytes((i * 7) & 0xFF for i in range(size - 8)) if size > 8 else b""
    return (struct.pack("<II", sp, reset) + body)[:size]


def run(tmp, name, img, flag):
    src, dst = os.path.join(tmp, name + ".bin"), os.path.join(tmp, name + "-FW-NEW.bin")
    with open(src, "wb") as f:
        f.write(img)
    r = subprocess.run([sys.executable, "-I", TOOL] + flag + [src, dst], capture_output=True, text=True,
                       stdin=subprocess.DEVNULL)
    out = open(dst, "rb").read() if os.path.exists(dst) else None
    noted = "note: this file reaches sector" in r.stdout
    if r.returncode == 0 and noted != (len(img) > 0x120000):   # layout-11: past sector 9
        return 99, out, "the note about the old settings: %s" % noted
    return r.returncode, out, r.stderr


def main():
    fails = 0
    with tempfile.TemporaryDirectory() as tmp:
        good = image(0x1000)
        odd = image(1001)
        cases = [
            # name, image, expect exit code, check on output
            ("good", good, 0, lambda o: o == good),
            ("odd length", odd, 0, lambda o: len(o) == 1024 and o[:1001] == odd and o[1001:] == b"\xff" * 23),
            ("largest", image(0x160000), 0, lambda o: len(o) == 0x160000, 1),
            ("largest without --past-9", image(0x160000), 1, lambda o: o is None),
            ("one byte past sector 9 without --past-9", image(0x120001), 1, lambda o: o is None),
            ("to the end of sector 9: no note", image(0x120000), 0, lambda o: len(o) == 0x120000),
            ("one byte past sector 9: the note", image(0x120001), 0, lambda o: len(o) == 0x120020, 1),
            ("one word past sector 11", image(0x160000 + 32), 1, lambda o: o is None, 1),
            ("bad sp low", image(0x1000, sp=0x20020000), 1, lambda o: o is None),
            ("bad sp high", image(0x1000, sp=0x24100000), 1, lambda o: o is None),
            ("bad sp blank", image(0x1000, sp=0xFFFFFFFF), 1, lambda o: o is None),
            ("reset not thumb", image(0x1000, reset=0x080202E8), 1, lambda o: o is None),
            ("reset outside", image(0x1000, reset=0x08030001), 1, lambda o: o is None),
            ("too big", image(0x160001), 1, lambda o: o is None, 1),
            ("stock size, inside 1-11 since layout-11", image(1370000), 0, lambda o: len(o) == 1370016, 1),
            ("empty", b"", 1, lambda o: o is None),
            ("unknown-board test image", good + b"PMR171 UNKNOWN BOARD TEST IMAGE\0", 1, lambda o: o is None),
            ("VUHF bench image", good + b"PMR171 VUHF BENCH TEST IMAGE\0", 1, lambda o: o is None),
        ]
        for name, img, want, ok, *past in cases:
            code, out, err = run(tmp, name.replace(" ", "-"), img, ["--past-9"] if past else [])
            good_case = code == want and ok(out)
            fails += not good_case
            print("%s %s%s" % ("pass" if good_case else "FAIL", name,
                               "" if good_case else " (exit %d, %s)" % (code, err.strip())))
    print("make-update: %d/%d passed" % (len(cases) - fails, len(cases)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())

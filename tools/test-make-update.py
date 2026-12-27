#!/usr/bin/env python3
"""Host test for tools/make-update.py on made-up images (no stock bytes). Run:
~/Work/.venv/bin/python -I tools/test-make-update.py   (prints one line per case and a total)."""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "make-update.py")


def image(size, sp=0x2407FFF8, reset=0x080202E9):
    body = bytes((i * 7) & 0xFF for i in range(size - 8)) if size > 8 else b""
    return (struct.pack("<II", sp, reset) + body)[:size]


def marked(size):
    """An image with OpenPMR's model mark in vector word 7 (the PMR-171)."""
    img = image(size)
    return img[:28] + b"\x40OPM" + img[32:]


def closed_tool(tmp, name, value):
    """The tool beside a layout check with PAST_9 set to value; None: with no layout check at all."""
    d = os.path.join(tmp, name)
    os.mkdir(d)
    shutil.copy(TOOL, d)
    shutil.copy(os.path.join(HERE, "test-images.txt"), d)
    shutil.copy(os.path.join(HERE, "image_sum.py"), d)
    if value is not None:
        with open(os.path.join(HERE, "check-pmr171-layout.sh"), encoding="utf-8") as f:
            text, n = re.subn(r"(?m)^PAST_9=[01]$", "PAST_9=" + value, f.read())
        assert n == 1, "one PAST_9 line in the layout check, found %d" % n
        with open(os.path.join(d, "check-pmr171-layout.sh"), "w", encoding="utf-8") as f:
            f.write(text)
    return os.path.join(d, "make-update.py")


def run(tmp, name, img, flag, tool=TOOL):
    src, dst = os.path.join(tmp, name + ".bin"), os.path.join(tmp, name + "-FW-NEW.bin")
    with open(src, "wb") as f:
        f.write(img)
    r = subprocess.run([sys.executable, "-I", tool] + flag + [src, dst], capture_output=True, text=True,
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
            ("largest, no mark, without --past-9", image(0x160000), 1, lambda o: o is None),
            ("one byte past sector 9, no mark, without --past-9", image(0x120001), 1, lambda o: o is None),
            ("largest of ours without --past-9", marked(0x160000), 0, lambda o: o == marked(0x160000)),
            ("one byte past sector 9, ours, without --past-9", marked(0x120001), 0, lambda o: len(o) == 0x120020),
            ("ours, one word past sector 11", marked(0x160000 + 32), 1, lambda o: o is None),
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
        ]
        with open(os.path.join(os.path.dirname(TOOL), "test-images.txt")) as f:
            texts = [ln.split("\t")[0] for ln in f if ln.strip() and not ln.startswith("#")]
        cases += [(t, good + t.encode() + b"\0", 1, lambda o: o is None) for t in texts]
        cases += [(t + " broken", good + t.replace("TEST", "TOST").encode() + b"\0", 0, lambda o: o is not None) for t in texts]
        for name, img, want, ok, *past in cases:
            code, out, err = run(tmp, name.replace(" ", "-"), img, ["--past-9"] if past else [])
            good_case = code == want and ok(out)
            fails += not good_case
            print("%s %s%s" % ("pass" if good_case else "FAIL", name,
                               "" if good_case else " (exit %d, %s)" % (code, err.strip())))
        # a tree whose images may not go there: ours is refused with that reason, --past-9 takes it, sector 9 goes as ever
        old, none = closed_tool(tmp, "closed", "0"), closed_tool(tmp, "none", None)
        why = "no image of this tree may go"
        more = [("PAST_9=0: ours refused", old, marked(0x120001), [], 1, why), ("PAST_9=0: --past-9", old, marked(0x120001), ["--past-9"], 0, ""),
                ("PAST_9=0: to the end of sector 9", old, marked(0x120000), [], 0, ""),
                ("no layout check: ours refused", none, marked(0x120001), [], 1, why),
                ("PAST_9=1: no mark, the reason", TOOL, image(0x120001), [], 1, "no OpenPMR model mark")]
        for name, tool, img, flag, want, text in more:
            code, out, err = run(tmp, re.sub(r"\W+", "-", name), img, flag, tool)
            good_case = code == want and text in err and (out is None) == (want != 0)
            fails += not good_case
            print("%s %s%s" % ("pass" if good_case else "FAIL", name, "" if good_case else " (exit %d, %s)" % (code, err.strip())))
    total = len(cases) + len(more)
    print("make-update: %d/%d passed" % (total - fails, total))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())

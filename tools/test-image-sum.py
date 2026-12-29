#!/usr/bin/env python3
"""Host test for tools/image_sum.py, for make-update.py's use of it, and for the lines that tie the sum into the build and
the firmware, on made-up images (no stock bytes). Run: python3 -I tools/test-image-sum.py   (its failures and a total)."""
import importlib.util
import os
import random
import re
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TOOL = os.path.join(HERE, "image_sum.py")
spec = importlib.util.spec_from_file_location("image_sum", TOOL)
S = importlib.util.module_from_spec(spec)
spec.loader.exec_module(S)
SECTOR, LO2 = 0x20000, 0x08100000
REC_AT = 0x298
fails = total = 0


def check(name, ok, why=""):
    global fails, total
    total += 1
    if not ok:
        fails += 1
        print("FAIL %s %s" % (name, why))


def parts(seed, end1=0x080ED63C, end2=0x0815C694, rec=True):
    """The two pieces a link leaves: vectors, the record with no sum in it, made-up bytes, the last word."""
    rnd = random.Random(seed)
    a, b = bytearray(rnd.randbytes(end1 - S.BASE)), bytearray(rnd.randbytes(end2 - LO2))
    struct.pack_into("<II", a, 0, 0x2407FFF0, 0x080202E9)
    a[28:32] = b"\x40OPM"
    if rec:
        S.REC.pack_into(a, REC_AT, S.MAGIC, S.BASE, end1, LO2, end2, S.NOT_PUT, 0xFFFFFFFF)
    struct.pack_into("<I", b, len(b) - 4, 0xDEADBEEF)
    return bytes(a), bytes(b)


def make_elf(segs):
    """An ELF32 with one PT_LOAD per (address, bytes), and one that loads nothing, as .bss."""
    head = 52 + 32 * (len(segs) + 1)
    out, phs = b"", [struct.pack("<8I", 1, head, 0x24001180, 0x080ED63C, 0, 0x100, 6, 4)]
    for addr, data in segs:
        phs.append(struct.pack("<8I", 1, head + len(out), addr, addr, len(data), len(data), 5, 4))
        out += data
    eh = b"\x7fELF\x01\x01\x01" + bytes(9) + struct.pack("<HHIIIIIHHHHHH", 2, 40, 1, 0x08020000, 52, 0, 0, 52, 32, len(phs), 40, 0, 0)
    return eh + b"".join(phs) + out


def write(d, name, data):
    p = os.path.join(d, name)
    with open(p, "wb") as f:
        f.write(data)
    return p


def read(p):
    with open(p, "rb") as f:
        return f.read()


def run(*args):
    r = subprocess.run([sys.executable, "-I", *args], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    return r.returncode, r.stdout + r.stderr


def summed(d, name, seed, **kw):
    """(the ELF's path, its plain image) after --put; .data loads right behind .text, as a second segment."""
    a, b = parts(seed, **kw)
    p = write(d, name, make_elf([(S.BASE, a[:-0x1170]), (S.BASE + len(a) - 0x1170, a[-0x1170:]), (LO2, b)]))
    code, out = run(TOOL, "--put", p)
    check("--put " + name, code == 0, out)
    return p, S.elf_image(read(p))[0]


def flash(new, old):
    """The flash after a stick wrote new over old: each sector new reaches is erased first, the others keep old."""
    end = -(-len(new) // SECTOR) * SECTOR
    return new + b"\xff" * (end - len(new)) + old[end:]


def text(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return re.sub(r"/\*.*?\*/|//[^\n]*", "", f.read(), flags=re.S) if path.endswith((".c", ".h")) else f.read()


# every image the Makefile makes: does it carry the sum? A new one in tools/build-uhsdr.sh fails here until it is listed
CARRY = {"firmware-pmr171": True, "firmware-pmr171-rx": True, "firmware-pmr171-negtest": True, "firmware-pmr171-protect": True,
         "firmware-pmr171-crash": True, "firmware-pmr171-unknown": True, "firmware-pmr171-devbias": True,
         "firmware-pmr171-boot": False, "firmware": False, "bootloader": False}


def every_target(mk):
    """The Makefile, read by make with each target's own flags: is the sum put in, and is its record linked?"""
    sh = text("tools/build-uhsdr.sh")
    boot = re.search(r'^BOOTFLAGS="([^"]*)"', sh, re.M)[1]
    jobs = {}
    for target, flags, label in re.findall(r'\bone (bootloader|firmware) +"([^"]*)"(?: +"?(firmware-[\w-]+)(?:\$peek")?)?', sh):   # $peek: the development image's own name
        flags = re.sub(r"\$\{\w+:-([^}]*)\}", r"\1", flags.replace("$BOOTFLAGS", boot))
        jobs[label or target] = ("H7", target, re.sub(r"\$\{\w+:\+[^}]*\}", "", flags))
    usage = set(re.search(r"^case \$what in\n  ([\w|-]+)\) ;;", sh, re.M)[1].split("|")) - {"both"}
    check("every target of build-uhsdr.sh is read here", set(jobs) == usage == set(CARRY), sorted(set(jobs) ^ usage | usage ^ set(CARRY)))
    for chip in ("F4", "F7"):
        for target in ("firmware", "bootloader"):
            jobs["%s %s" % (chip, target)] = (chip, target, jobs[target][2])
    check("one link puts the sum in, the firmware's", mk.count("$(IMAGE_SUM) $@") == 1)
    env = {k: v for k, v in os.environ.items() if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL")}
    show = "show-image-sum: ; @echo 'put=[$(IMAGE_SUM)] record=[$(notdir $(filter %pmr171_imgsum_glue.c,$(SRC)))]'"
    with_it, without = [], []
    for name, (chip, target, flags) in jobs.items():
        r = subprocess.run(["make", "-s", "-C", os.path.join(ROOT, "uhsdr/mchf-eclipse"), "--eval", show, "BUILDFOR=" + chip, "TRX_ID=i40h7",
                            "TRX_NAME=OVI40H7", "CONFIGFLAGS=" + flags, "show-image-sum"], capture_output=True, text=True, stdin=subprocess.DEVNULL, env=env)
        m = re.search(r"^put=\[(.*)\] record=\[(.*)\]$", r.stdout, re.M)
        want = CARRY.get(name, False)
        check("make reads the Makefile for " + name, r.returncode == 0 and m, r.stderr[-300:])
        if m and target == "firmware":
            check("%s: the sum is%s put in" % (name, "" if want else " not"), bool(m[1]) == want, m[0])
            check("%s: its record is%s linked" % (name, "" if want else " not"), bool(m[2]) == want, m[0])
        (with_it if want else without).append(name)
    print("the sum is in: %s\nnot in: %s" % (", ".join(with_it), ", ".join(without)))


def main():
    with tempfile.TemporaryDirectory() as d:
        p, img = summed(d, "new.elf", 1)
        first = read(p)
        check("the sum is zlib's over all but the two words", struct.unpack_from("<I", img, REC_AT + 28)[0]
              == S.zlib.crc32(img[REC_AT + 32:0x080ED63C - S.BASE] + img[LO2 - S.BASE:], S.zlib.crc32(img[:REC_AT + 24])))
        a, b = parts(1)
        bare = make_elf([(S.BASE, a[:-0x1170]), (S.BASE + len(a) - 0x1170, a[-0x1170:]), (LO2, b)])
        at = len(bare) - len(a) - len(b) + REC_AT + 24
        check("only the two words changed", first[:at] == bare[:at] and first[at + 8:] == bare[at + 8:] and first[at:at + 4] == S.PUT)
        run(TOOL, "--put", p)
        check("putting it again changes nothing", read(p) == first)
        check("the same link gives the same file", read(summed(d, "again.elf", 1)[0]) == first)
        plain = write(d, "new.bin", img)
        code, out = run(TOOL, "--check", p, plain)
        check("right: the ELF and the .bin", code == 0 and out.count("image sum ok") == 2, out)
        check("right: padded to 32 bytes", S.look(img + b"\xff" * (-len(img) % 32))[0] == S.OK)

        # one byte in each sector the image has, the record's own words, and the last byte
        gap = range(0x080ED63C - S.BASE, LO2 - S.BASE)
        ats = [s * SECTOR + 0x1234 for s in range(10)] + [REC_AT + 24, REC_AT + 28, REC_AT + 23, REC_AT + 32, len(img) - 1]
        for at in ats:
            bad = bytearray(img)
            bad[at] ^= 1
            check("a byte changed at 0x%x" % at, at not in gap and S.look(bytes(bad))[0] == (S.CUT if at == REC_AT + 23 else S.WRONG))   # that one is the end address: past the file

        # cut short: at each sector's end, by one byte, in the vectors' sector
        cuts = [s * SECTOR for s in range(1, 10)] + [0x400, 7 * SECTOR + 4321, len(img) - 1]
        for n in cuts:
            check("cut short at 0x%x" % n, S.look(img[:n])[0] == S.CUT)
            code, out = run(TOOL, "--check", write(d, "cut.bin", img[:n]))
            check("cut short at 0x%x: exit 1" % n, code == 1 and "cut short" in out, out)

        # what such a file leaves in the flash: an older image's tail under the newer head, its last word standing
        olds = [("with a sum", summed(d, "old.elf", 2)[1])]
        a, b = parts(3, rec=False)
        olds.append(("from before the sum", a + bytes(LO2 - S.BASE - len(a)) + b))
        for what, old in olds:
            for n in cuts:
                mixed = flash(img[:n], old)
                if n <= 9 * SECTOR:   # past it, the erase takes the old last word too
                    check("an older image %s from 0x%x on: the last word stands" % (what, n), mixed[len(img) - 4:len(img)] == img[-4:])
                check("an older image %s from 0x%x on" % (what, n), S.look(mixed)[0] == S.WRONG, S.look(mixed))
            check("the older image %s alone" % what, S.look(old)[0] == (S.OK if what == "with a sum" else S.NO_RECORD))
        check("no record: exit 3", run(TOOL, "--check", write(d, "old.bin", olds[1][1]))[0] == 3)

        # what the linker leaves, and links the radio would add up otherwise
        a, b = parts(4)
        bare = write(d, "bare.elf", make_elf([(S.BASE, a), (LO2, b)]))
        code, out = run(TOOL, "--check", bare)
        check("never put in: exit 1", code == 1 and "never put in" in out, out)
        for what, segs in [("a third piece", [(S.BASE, a), (LO2, b), (0x08170000, b"abcd")]), ("a gap in bank 1", [(S.BASE, a[:4096]), (S.BASE + 4100, a[4100:]), (LO2, b)]),
                           ("bank 2 longer", [(S.BASE, a), (LO2, b + b"abcd")]), ("bank 1 longer", [(S.BASE, a + b"abcd"), (LO2, b)]),
                           ("no record", [(S.BASE, a[:REC_AT] + bytes(8) + a[REC_AT + 8:]), (LO2, b)]),
                           ("two records", [(S.BASE, a), (LO2, a[REC_AT:REC_AT + 32] + b[32:])])]:
            p2 = write(d, "bad.elf", make_elf(segs))
            was = read(p2)
            code, out = run(TOOL, "--put", p2)
            check("--put refuses " + what, code == 1 and read(p2) == was, out)

        # the update file
        mu = os.path.join(HERE, "make-update.py")
        for what, data, want, word in [("right", img, 0, ""), ("a byte changed", img[:-9] + b"\0" + img[-8:], 1, "don't match its sum"), ("cut short", img[:9 * SECTOR], 1, "cut short"),
                                       ("never put in", S.elf_image(read(bare))[0], 1, "never put in"), ("from before the sum", olds[1][1], 0, "")]:
            src, dst = write(d, "in.bin", data), os.path.join(d, "out.bin")
            code, out = run(mu, src, dst)
            check("make-update.py: " + what, code == want and word in out and os.path.exists(dst) == (want == 0), out)
            if os.path.exists(dst):
                check("make-update.py's file: " + what, S.look(read(dst))[0] == S.look(data)[0])
                os.remove(dst)

    # the lines that tie it in: a build without one of these still links
    mk = text("uhsdr/mchf-eclipse/Makefile")
    link = re.search(r"^\$\(FIRMWARE\)\.elf:  \$\(HAL_OBJS\).*\n((?:\t.*\n)+)", mk, re.M)
    check("the Makefile puts the sum in after the link", link and re.search(r"-o\$@.*\n\t\$\(if \$\(IMAGE_SUM\),\$\(VPRE\)\$\(IMAGE_SUM\) \$@ \|\| \{ rm -f \$@; exit 1; \}\)", link[1]))
    check("for the radio's own linker script", re.search(r"arm-gcc-link_h7_pmr171\.ld\n(#.*\n)*IMAGE_SUM := python3 -I \$\(ROOTLOC\)/\.\./\.\./tools/image_sum\.py --put\nendif", mk))
    check("build-uhsdr.sh checks both files", re.search(r'firmware-pmr171\*\) "\$PY" -I "\$ROOT/tools/image_sum\.py" --check "\$OUT/\$dest\.elf" "\$OUT/\$dest\.bin" \|\| return 1', text("tools/build-uhsdr.sh")))
    ld = text("uhsdr/mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld")
    check("the record is right after the vectors", re.search(r"KEEP\(\*\(\.isr_vector\)\)\s*KEEP\(\*\(\.pmr171_imgsum\)\)", ld))

    # the firmware: a wrong sum holds transmit alone. The update, the rescue and the store never ask for it
    drv = "uhsdr/mchf-eclipse/drivers/pmr171/"
    asks = r"\bPmr171ImgSum_\w+|\bPmr171Fault_TxHeld\w*|\bPMR171_HELD_IMAGE"
    for path in [drv + f for f in ("pmr171_fwupdate_glue.c", "pmr171_fwprog.c", "fwprog/fwprog_main.c", "fwprog/fwprog_rescue.c", "pmr171_oproto_glue.c")] + [
            "firmware/fwupdate/fwupdate.c", "firmware/fwupdate/serupd.c", "firmware/fwwriter/fwwriter.c", "firmware/fwwriter/fwrescue.c",
            "uhsdr/mchf-eclipse/misc/v_eprom/uhsdr_flash.c", "uhsdr/mchf-eclipse/basesw/ovi40-h7/Src/main.c", "uhsdr/mchf-eclipse/src/uhsdr_main.c"]:
        check("%s doesn't ask for the sum" % path, not re.search(asks, text(path)))
    names = set(re.findall(r"\bPmr171Fault_TxHeld\w*", text(drv + "pmr171_mainview_glue.c")))
    check("the screen never reads the sum's rest", names == {"Pmr171Fault_TxHeldShown"}, names)
    rm = text("uhsdr/mchf-eclipse/drivers/ui/radio_management.c")
    check("the key-up check does", len(re.findall(r"else if \(\(fault_held = Pmr171Fault_TxHeld\(\)\) != 0\)", rm)) == 1 and rm.count("Pmr171Fault_TxHeld") == 1)
    writes = r"HAL_FLASH|FLASH_Erase|FLASH_Program|Flash_Erase|Flash_Program|FLASH->(?!SR2\b)|KEYR|OPTCR"
    check("the sum's code never writes flash", not re.search(writes, text(drv + "pmr171_imgsum_glue.c") + text("firmware/imgsum/imgsum.c")))

    check("the pieces' ends are held as addresses", re.search(r"typedef struct \{ uintptr_t lo, end; \} imgsum_run_t;", text("firmware/imgsum/imgsum.h")))
    every_target(mk)

    print("image-sum: %d/%d passed" % (total - fails, total))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())

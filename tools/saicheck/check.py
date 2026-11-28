"""saicheck: the fork's PMR-171 SAI start-up against the stock firmware's.

Builds harness.c with the host's cc, together with the fork's
drivers/pmr171/pmr171_sai.c and its own STM32H7 HAL (stm32h7xx_hal_sai.c), runs the
fork's start-up and the stock's (as traced, docs/hardware-reference.md, Audio and IQ
stream), and compares the SAI2 registers, DMA set-up and pins they leave.  Also checks
the stock side against the traced facts, and that a start-up left at 16 bits fails.
Prints two summary lines (--table: the whole comparison first); exits 0 only when all of it holds.

  ~/Work/.venv/bin/python -I tools/saicheck/check.py [--table]
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FORK = os.environ.get("UHSDR", os.path.join(ROOT, "uhsdr")) + "/mchf-eclipse"
HAL = FORK + "/basesw/ovi40-h7/Drivers"
OUT = os.path.join(ROOT, "build", "saicheck")


def build(name, extra=()):
    exe = os.path.join(OUT, name)
    cmd = ["cc", "-std=gnu11", "-O1", "-w", "-DSTM32H743xx", "-DUSE_HAL_DRIVER", "-DPMR171_BOARD", *extra,
           "-I" + HERE + "/stub", "-I" + FORK + "/drivers/pmr171", "-I" + FORK + "/basesw/ovi40-h7/Inc",
           "-I" + HAL + "/STM32H7xx_HAL_Driver/Inc", "-I" + HAL + "/CMSIS/Device/ST/STM32H7xx/Include",
           "-I" + HAL + "/CMSIS/Include", HERE + "/harness.c", FORK + "/drivers/pmr171/pmr171_sai.c",
           HAL + "/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_sai.c", "-o", exe]
    r = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode:
        sys.exit("saicheck: build failed: " + (r.stderr.strip().splitlines() or ["?"])[-1])
    return exe


def run(exe, which):
    r = subprocess.run([exe, which], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode:
        sys.exit("saicheck: %s %s exited %d: %s" % (os.path.basename(exe), which, r.returncode, r.stdout.strip()))
    out = {}
    for line in r.stdout.splitlines():
        block, key, val = line.split(" ", 2)
        out[block + " " + key] = val
    return out


def field(v, shift, width):
    return (int(v, 16) >> shift) & ((1 << width) - 1)


def decode(regs, b):
    cr1, frcr, slotr = regs[b + " CR1"], regs[b + " FRCR"], regs[b + " SLOTR"]
    return {"mode": field(cr1, 0, 2), "protocol": field(cr1, 2, 2), "ds": field(cr1, 5, 3),
            "ckstr": field(cr1, 9, 1), "syncen": field(cr1, 10, 2), "nomck": field(cr1, 19, 1),
            "mckdiv": field(cr1, 20, 6), "frl": field(frcr, 0, 8) + 1, "fsall": field(frcr, 8, 7) + 1,
            "fsdef": field(frcr, 16, 1), "fspol": field(frcr, 17, 1), "fsoff": field(frcr, 18, 1),
            "slotsz": field(slotr, 6, 2), "nbslot": field(slotr, 8, 4) + 1, "sloten": field(slotr, 16, 16)}


# The stock's SAI2 as traced (docs/hardware-reference.md): block A master transmitter,
# block B slave receiver synchronous to A, I2S (free protocol, FS = channel, active low,
# one bit early), 32-bit data in 32-bit slots, two slots in a 64-bit frame, MCLK on with
# MCKDIV 1: 12.288 MHz / 256 = 48 kHz, SCK 64 x 48 kHz = 3.072 MHz.
FACTS = {"SAI2A": {"mode": 0, "protocol": 0, "ds": 7, "ckstr": 1, "syncen": 0, "nomck": 0, "mckdiv": 1,
                   "frl": 64, "fsall": 32, "fsdef": 1, "fspol": 0, "fsoff": 1, "slotsz": 2, "nbslot": 2,
                   "sloten": 0xFFFF},
         "SAI2B": {"mode": 3, "protocol": 0, "ds": 7, "ckstr": 1, "syncen": 1, "frl": 64, "fsall": 32,
                   "fsdef": 1, "fspol": 0, "fsoff": 1, "slotsz": 2, "nbslot": 2, "sloten": 0xFFFF}}


def main():
    os.makedirs(OUT, exist_ok=True)
    exe = build("harness")
    ours, stock = run(exe, "ours"), run(exe, "stock")
    bad = []
    for k in sorted(set(ours) | set(stock)):
        o, s = ours.get(k), stock.get(k)
        if "--table" in sys.argv:
            print("%-12s %-46s %s" % (k, o, "same" if o == s else "STOCK " + str(s)))
        if o != s:
            bad.append(k)
    for b, want in FACTS.items():
        got = decode(stock, b)
        for f, v in want.items():
            if got[f] != v:
                bad.append("stock %s %s %d, traced %d" % (b, f, got[f], v))
    if stock.get("SAI1 used") != "0":
        bad.append("stock side sets up SAI1")
    neg = run(build("harness-neg", ["-DSAICHECK_NEGTEST"]), "ours")
    diff = [k for k in stock if neg.get(k) != stock[k]]
    if not diff:
        bad.append("negative test: a 16-bit start-up matched the stock")
    a = decode(ours, "SAI2A")
    print("SAI2A: %d-bit, %d slots, frame %d, MCKDIV %d; SAI2B mode %d, SYNCEN %d; negative test: %d fields differ"
          % ({2: 8, 3: 10, 4: 16, 5: 20, 6: 24, 7: 32}.get(a["ds"], 0), a["nbslot"], a["frl"], a["mckdiv"],
             decode(ours, "SAI2B")["mode"], decode(ours, "SAI2B")["syncen"], len(diff)))
    print("saicheck: %s, %d of %d fields match the stock" % ("FAIL: " + "; ".join(bad[:4]) if bad else "pass",
                                                             len(ours) - len([k for k in bad if k in ours]),
                                                             len(ours)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

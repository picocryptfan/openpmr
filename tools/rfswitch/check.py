#!/usr/bin/env python3
"""Check rfswitch against a build whose band filter switching is known: the UHSDR OVI40 H7 ELF.

  check.py [--elf build/uhsdr/fw-i40h7.elf]

Known from the source (uhsdr/mchf-eclipse): drivers/ui/radio_management.c has the band
filter table mchf_rf_bandFilters with upper edges 4, 8, 16 and 32 MHz, applied by
RadioManagement_SetHWFiltersForFrequency through Board_SelectLpfBpf (hardware/uhsdr_board.c),
which drives BAND0 (PG0), BAND1 (PA8) and BAND2 (PA10, the relay pulse line) as set in
basesw/ovi40-h7/Inc/main.h.  The compiler folds the table into a compare chain, so the
check needs a chain with exactly those four edges in a function that sets and clears all
three band pins.  Exit 0 only when all match.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rfswitch  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
EDGES = [4000000, 8000000, 16000000, 32000000]
BAND_PINS = {("G", 0): "BAND0", ("A", 8): "BAND1", ("A", 10): "BAND2"}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--elf", default=os.path.join(ROOT, "build", "uhsdr", "fw-i40h7.elf"))
    a = ap.parse_args()
    if not os.path.exists(a.elf):
        sys.exit("check: needs the reference ELF (see --help)")
    b = rfswitch.load(a.elf)
    hits = [c for c in b.chains() if c["edges"] == EDGES]
    ok = False
    for c in hits:
        seen = {}
        for s, port, ps, lv in b.gpio_writes(c["func"]):
            for p in ps:
                if (port, p) in BAND_PINS and lv in (0, 1):
                    seen.setdefault(BAND_PINS[(port, p)], set()).add(lv)
        full = sorted(n for n, lv in seen.items() if lv == {0, 1})
        print("band filter chain at 0x%08x: edges %s MHz; band pins set and cleared: %s" % (
            c["func"], " ".join(rfswitch.mhz(e) for e in c["edges"]), " ".join(full) or "none"))
        ok = ok or len(full) == len(BAND_PINS)
    if not hits:
        print("band filter chain with edges 4 8 16 32 MHz: not found")
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()

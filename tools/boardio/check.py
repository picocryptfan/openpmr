#!/usr/bin/env python3
"""Check boardio against a build whose display and front panel are known: the UHSDR OVI40 H7 ELF.

  check.py [--elf build/uhsdr/fw-i40h7.elf] [--config UHSDR_UI_ovi40_config.h]

Known from the source (uhsdr/mchf-eclipse): the display table (drivers/ui/lcd/ui_lcd_hy28.c,
display_infos) has the SPI entries "HY28B SPI" and "RPi 3.5 SPI", with chip select LCD_CSA
and, for the RPi panel, data/command on LCD_RS (UHSDR_UI_ovi40_config.h); the display SPI
is SPI2 (LCD_SCK PB13, LCD_MISO PC2, LCD_MOSI PC3); the HY28B ID read selects the ILI932x
register tables, which open with (0x01, 0x0000), (0x02, 0x0700), (0x03, 0x1038).  Every
encoder and button pin of the config must be found with a fitting setup.  Exit 0 only when
all match.
"""
import argparse
import importlib.util
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import boardio  # noqa: E402

spec = importlib.util.spec_from_file_location("pinmap_check", os.path.join(HERE, "..", "pinmap", "check.py"))
pc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pc)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--elf", default=os.path.join(pc.ROOT, "build", "uhsdr", "fw-i40h7.elf"))
    ap.add_argument("--config", default=pc.find_config())
    a = ap.parse_args()
    if not a.config or not os.path.exists(a.elf):
        sys.exit("check: needs the OVI40 config and the reference ELF (see --help)")
    exp = pc.expected(a.config)
    r = boardio.analyse(a.elf)
    bad = []
    disp = {e["name"]: e for e in r["display"]}
    spi = [e for e in r["display"] if e["is_spi"]]
    for n in ("HY28B SPI", "RPi 3.5 SPI"):
        if n not in disp:
            bad.append("display entry %r not found (have %s)" % (n, sorted(disp)))
    for e in spi:
        if e["cs"] != exp["LCD_CSA"]:
            bad.append("%s: chip select %s, want %s" % (e["name"], e["cs"], exp["LCD_CSA"]))
        if not e["spi"] or e["spi"]["periph"] != "SPI2":
            bad.append("%s: bus %s, want SPI2" % (e["name"], e["spi"]))
    if disp.get("RPi 3.5 SPI", {}).get("dc") != exp["LCD_RS"]:
        bad.append("RPi 3.5 SPI: data/command %s, want %s" % (disp.get("RPi 3.5 SPI", {}).get("dc"), exp["LCD_RS"]))
    tabs = [t for e in r["display"] for t in e["tables"]]
    ili = [t for t in tabs if t["pairs"][:3] == [(1, 0), (2, 0x700), (3, 0x1038)]]
    if not ili:
        bad.append("ILI932x register tables: none of %d tables" % len(tabs))
    pins = r["pins"]
    want = {n: p for n, p in exp.items() if re.search(r"ENC_|^BUTTON_", n)}
    miss = []
    for n, p in sorted(want.items()):
        modes = {c["mode"] for c in pins.get(p, {}).get("cfg", [])}
        if not any(pc.fits(pc.klass(n), m) for m in modes):
            miss.append("%s %s %s" % (n, p, sorted(modes)))
    if miss:
        bad.append("encoder/button pins not found: " + "; ".join(miss))
    print("boardio check: %d display entries (%d SPI, bus %s), %d ILI932x tables, %d/%d encoder and button pins: %s"
          % (len(disp), len(spi), sorted({e["spi"]["periph"] for e in spi if e["spi"]}), len(ili),
             len(want) - len(miss), len(want), "PASS" if not bad else "FAIL"))
    for m in bad:
        print("  " + m)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

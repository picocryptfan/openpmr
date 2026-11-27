#!/usr/bin/env python3
"""check-pmr171-pins: fail a PMR-171 boot test image that touches a pin it may not.

  check-pmr171-pins.py ELF [--allow HEADER]

Runs tools/pinmap on ELF and fails (exit 1) if:
  - any pin outside the allow-list is set up (HAL_GPIO_Init, a MODER write or a
    key-scan table) or written (BSRR, ODR);
  - PH7 or PH8 (the expander bus) appears at all, even read;
  - a GPIO setup, write or MODER/ODR/BSRR store has a port or pin that cannot be
    resolved, or a full MODER store sets any pin outside the allow-list;
  - an allow-listed select (a PMR171_BOOT_*_SEL pin) is ever written low;
  - a peripheral clock other than GPIOB, GPIOC, GPIOD, GPIOG, GPIOI and SPI2 is enabled;
  - the image holds mchfMain or RadioManagement_SwitchTxRx.
The allow-list is the PMR171_BOOT_*_PORT / _PIN pairs in HEADER (default: the
fork's drivers/pmr171/pmr171_boot_pins.h).  Run with ~/Work/.venv/bin/python -I.
"""
import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools", "pinmap"))
import pinmap  # noqa: E402

HEADER = os.path.join(ROOT, "uhsdr", "mchf-eclipse", "drivers", "pmr171", "pmr171_boot_pins.h")
NEVER = {"PH7", "PH8"}
CLOCKS = {"GPIOB", "GPIOC", "GPIOD", "GPIOG", "GPIOI", "SPI2"}
SYMBOLS = {"mchfMain", "RadioManagement_SwitchTxRx"}
GPIO_REGS = {0x00: "MODER", 0x14: "ODR", 0x18: "BSRR"}


def allow_list(path):
    text = open(path).read()
    ports = dict(re.findall(r"#define\s+PMR171_BOOT_(\w+)_PORT\s+GPIO([A-K])\b", text))
    pins = dict(re.findall(r"#define\s+PMR171_BOOT_(\w+)_PIN\s+GPIO_PIN_(\d+)\b", text))
    if not ports or set(ports) != set(pins):
        sys.exit("pins: %s: PORT/PIN pairs missing or unmatched" % path)
    return {"P%s%s" % (ports[k], pins[k]): k for k in ports}


def check(elf, allow):
    img = pinmap.load_image(elf)
    r = img.run()
    bad = []
    for name, p in r["pins"].items():
        used = [k for k in ("cfg", "set", "reset", "read") if p[k]]
        if name in NEVER and used:
            bad.append("%s (expander bus) appears: %s" % (name, ", ".join(used)))
        elif name in allow and allow[name].endswith("_SEL") and p["reset"]:
            bad.append("%s (%s, held high) written low at %s" % (name, allow[name], " ".join(p["reset"][:4])))
        elif name not in allow:
            touched = [k for k in ("cfg", "set", "reset") if p[k]]
            if touched:
                sites = [c["site"] for c in p["cfg"]] + p["set"] + p["reset"]
                bad.append("%s outside the allow-list: %s at %s" % (name, ", ".join(touched), " ".join(sites[:4])))
    for u in r["unresolved"]:
        bad.append("unresolved %s at %s: port %s pin %s" % (u.get("kind", "init"), u["site"], u["port"], u["pin"]))
    for ev in img.events:
        if ev["kind"] != "reg" or ev["reg"] not in GPIO_REGS:
            continue
        reg = GPIO_REGS[ev["reg"]]
        if not isinstance(ev["set"], int):
            bad.append("P%s %s store of an unknown value at 0x%08x" % (ev["port"], reg, ev["site"]))
        elif ev["reg"] == 0x00 and ev["full"]:
            for b in range(16):
                name = "P%s%d" % (ev["port"], b)
                if ev["set"] >> (2 * b) & 3 != 3 and name not in allow:
                    bad.append("%s set up by a full MODER store at 0x%08x" % (name, ev["site"]))
        elif ev["reg"] == 0x14 and ev["full"]:
            bad.append("P%s full ODR store at 0x%08x" % (ev["port"], ev["site"]))
    for f, recs in img.rcc.items():
        for site, names in recs:
            for n in names:
                if n not in CLOCKS:
                    bad.append("clock %s enabled at 0x%08x" % (n, site))
    held = sorted(SYMBOLS & {s[2] for s in img.syms})
    if held:
        bad.append("image holds %s" % ", ".join(held))
    return r, bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("elf")
    ap.add_argument("--allow", default=HEADER)
    a = ap.parse_args()
    allow = allow_list(a.allow)
    r, bad = check(a.elf, allow)
    seen = sorted(n for n, p in r["pins"].items() if any(p[k] for k in ("cfg", "set", "reset", "read")))
    for b in bad[:20]:
        print("pins FAIL: " + b)
    if len(bad) > 20:
        print("pins FAIL: ... %d more" % (len(bad) - 20))
    if bad:
        print("pins FAIL: %d problems in %s" % (len(bad), os.path.basename(a.elf)))
        return 1
    missing = sorted(set(allow) - set(seen))
    print("pins ok: %d pins touched (%s), all on the allow-list of %d%s" % (
        len(seen), " ".join(seen), len(allow), "; never touched: " + " ".join(missing) if missing else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())

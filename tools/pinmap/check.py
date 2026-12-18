#!/usr/bin/env python3
"""Check pinmap against a build whose pins are known: the UHSDR OVI40 H7 reference ELF.

  check.py [--elf build/uhsdr/fw-i40h7.elf] [--config UHSDR_UI_ovi40_config.h] [--min-rate 0.98]

Every pin the OVI40 config names (NAME = GPIO_PIN_n, NAME_PIO = GPIOx; names starting
with X are the config's disabled alternates) must be found by pinmap with a setup of
the kind its name implies (buttons in, LEDs and switches out, buses on an alternate
function, ADC and DAC analog).  Exit 0 only when the match rate reaches --min-rate.
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pinmap  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
CFG_REL = "uhsdr/mchf-eclipse/hardware/board_configs/UHSDR_UI_ovi40_config.h"
CLASSES = [
    (r"^(BUTTON_|PADDLE_|TP_IRQ$)", "in"),
    (r"(_LED$|^BAND\d$|^TXRX_CNTR$|^AUDIO_PA_EN$|^AUDIO_MIC_BIAS$|^POWER_DOWN$|^LCD_RESET$|"
     r"^LCD_BACKLIGHT$|^TP_CS$)", "out"),
    (r"(^I2C\d_|^CODEC_I2S_|^LCD_(SCK|MISO|MOSI|RD|WR|D\d+)$|ENC_)", "af"),
    (r"^(X?ADC|DAC)", "analog"),
]


def expected(path):
    txt = open(path).read()
    d = dict(re.findall(r"#define\s+(\w+)\s+(GPIO_PIN_\d+|GPIO[A-K])\b", txt))
    out = {}
    for name, v in d.items():
        if not v.startswith("GPIO_PIN_") or name.startswith("X"):
            continue
        for pn in (name + "_PIO", re.sub(r"_PIN$", "_GPIO", name), name.replace("_RTC", "_PIO_RTC")):
            if pn != name and pn in d and not d[pn].startswith("GPIO_PIN_"):
                out[name] = "P%s%s" % (d[pn][-1], v.split("_")[-1])
                break
    return out


def klass(name):
    for rx, k in CLASSES:
        if re.search(rx, name):
            return k
    return None


def fits(k, mode):
    return k is None or mode.startswith(k) if mode != "?" else False


def _main_checkout():
    """The clone's main checkout (the parent of the common git dir), where the reference builds live."""
    import subprocess
    r = subprocess.run(["git", "-C", ROOT, "rev-parse", "--path-format=absolute", "--git-common-dir"],
                       capture_output=True, text=True)
    return os.path.dirname(r.stdout.strip()) if r.returncode == 0 and r.stdout.strip() else ROOT


def find_config():
    for base in (ROOT, _main_checkout()):
        p = os.path.join(base, CFG_REL)
        if os.path.exists(p):
            return p
    return None


# Direct IDR reads in the full PMR-171 firmware that must resolve to these pins:
# the LCD chip select in Pmr171Bk_BusFree (inlined into Pmr171Bk_Send), and both
# encoder lines in Pmr171Keys_EncoderEdge (one IDR load, a UBFX for each pin),
# and km_read's case 5 (PE4), whose code starts right after its TBB table's even
# byte count. Names are compared without an LTO suffix (".lto_priv.0").
IDR_CASES = [("Pmr171Bk_Send", "PD7"), ("Pmr171Keys_EncoderEdge", "PD4"),
             ("Pmr171Keys_EncoderEdge", "PD5"), ("km_read", "PE4")]


def check_reads(path):
    im = pinmap.load_image(path)
    r = im.run()
    bad = []
    for sym, pn in IDR_CASES:
        got = sorted(p for p, v in r["pins"].items() for s in v["read"]
                     if (im.symname(int(s, 16)) or "").split(".")[0] == sym)
        if pn not in got:
            bad.append("%s: %s not read (reads %s)" % (sym, pn, " ".join(got) or "none"))
    for b in bad:
        print("miss:", b)
    print("pinmap IDR reads: %d/%d cases in %s: %s" % (len(IDR_CASES) - len(bad), len(IDR_CASES),
          os.path.basename(path), "pass" if not bad else "FAIL"))
    return not bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--elf", default=os.path.join(ROOT, "build", "uhsdr", "fw-i40h7.elf"))
    ap.add_argument("--config", default=find_config())
    ap.add_argument("--min-rate", type=float, default=0.98)
    ap.add_argument("--pmr171", default=os.path.join(ROOT, "build", "uhsdr", "fw-i40h7-pmr171.elf"),
                    help="the full PMR-171 firmware, for the direct IDR read cases (skipped if absent)")
    a = ap.parse_args()
    if not a.config or not os.path.exists(a.elf):
        sys.exit("check: needs the OVI40 config and the reference ELF (see --help)")
    exp = expected(a.config)
    pins = pinmap.analyse(a.elf)["pins"]
    hit, miss = [], []
    for name, pn in sorted(exp.items(), key=lambda kv: kv[1]):
        k = klass(name)
        cfg = pins.get(pn, {}).get("cfg", [])
        modes = sorted({c["mode"] for c in cfg})
        if cfg and any(fits(k, m) for m in modes):
            hit.append(name)
        else:
            why = "not found" if not cfg else "setup %s, expected %s" % ("/".join(modes), k)
            if not cfg and pn in pins:
                why = "only written, no setup found"
            miss.append("%-18s %-5s %s" % (name, pn, why))
    rate = len(hit) / len(exp)
    for m in miss:
        print("miss:", m)
    ok = rate >= a.min_rate
    print("pinmap check: %d/%d OVI40 pins matched (%.1f%%), needed %.1f%%: %s"
          % (len(hit), len(exp), 100 * rate, 100 * a.min_rate, "pass" if ok else "FAIL"))
    if os.path.exists(a.pmr171):
        ok = check_reads(a.pmr171) and ok
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

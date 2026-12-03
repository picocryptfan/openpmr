#!/usr/bin/env python3
"""Check boardchips against a build whose clocks and buses are known: the UHSDR OVI40 H7 ELF.

  check.py [--elf build/uhsdr/fw-i40h7.elf]

The clock values are those of SystemClock_Config in
uhsdr/mchf-eclipse/basesw/ovi40-h7/Src/main.c (HSE_VALUE 16 MHz from
basesw/ovi40-h7/Inc/stm32h7xx_hal_conf.h).  The bus values are the OVI40 build's codec
(WM8731, I2C address 0x34 on I2C2, 9-bit registers sent as reg << 1) and its local
oscillator (Si570 at 0xAA or Si5351a at 0xC0, on I2C1).  Exit 0 only when all match.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boardchips  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OSC = {"HSEState": 0x50000, "PLLState": 2, "PLLSource": 2, "PLLM": 8, "PLLN": 400, "PLLP": 2,
       "PLLQ": 2, "PLLR": 2, "PLLFRACN": 0}
PER = {"PLL2M": 10, "PLL2N": 192, "PLL2P": 25, "PLL2Q": 100, "PLL2R": 2, "PLL2VCOSEL": 0x20, "PLL3M": 16, "PLL3N": 192,
       "PLL3P": 3, "PLL3Q": 4, "PLL3R": 2, "PLL3VCOSEL": 0x200, "FMC": "D1HCLK", "SAI1": "PLL2P", "SAI23": "PLL2P",
       "SPI123": "PLL3P", "I2C4": "HSI", "ADC": "PLL3R", "SPI6": "APB4", "RTC": "LSE"}
DIV = {"SW": 3, "D1CPRE": 0, "HPRE": 8, "D1PPRE": 4, "D2PPRE1": 4, "D2PPRE2": 4, "D3PPRE": 4,
       "LATENCY": 3}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--elf", default=os.path.join(ROOT, "build", "uhsdr", "fw-i40h7.elf"))
    a = ap.parse_args()
    b = boardchips.load(a.elf)
    clk, bus = b.clocks(), b.buses()
    bad = []

    def want(what, got, exp):
        if got != exp:
            bad.append("%s: got %r, want %r" % (what, got, exp))

    want("oscillator structs", len(clk["osc"]), 1)
    want("peripheral clock structs", len(clk["periph"]), 1)
    for k, v in OSC.items():
        want("osc " + k, (clk["osc"] or [{}])[0].get(k), v)
    for k, v in PER.items():
        want("periph " + k, (clk["periph"] or [{}])[0].get(k), v)
    for k, v in DIV.items():
        want("divider " + k, clk["dividers"].get(k), v)
    want("HSE_VALUE", clk["hse_value"], 16000000)
    want("SYSCLK", clk.get("sysclk"), 400000000)
    codec = {c["reg"] for c in bus["i2c"] if c["periph"] == "I2C2" and c["dev"] == 0x34}
    if len({r for r in codec if isinstance(r, int) and r <= 0x1E}) < 4:
        bad.append("codec writes on I2C2 at 0x34: %r" % sorted(codec, key=str))
    lo = {c["dev"] for c in bus["i2c"] if c["periph"] == "I2C1"}
    if not lo & {0xAA, 0xC0}:
        bad.append("oscillator on I2C1: devices %r" % sorted(lo))
    spi = [d for d in bus["handles"].values() if d["periph"] in ("SPI2", "SPI6") and d.get("spi")]
    if len(spi) < 2:
        bad.append("SPI2 and SPI6 handle setups: %d" % len(spi))
    print("boardchips check: %d clock fields, codec registers %d, oscillator %s, %d SPI setups: %s"
          % (len(OSC) + len(PER) + len(DIV) + 2, len(codec), sorted(hex(x) for x in lo & {0xAA, 0xC0}),
             len(spi), "PASS" if not bad else "FAIL"))
    for m in bad:
        print("  " + m)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

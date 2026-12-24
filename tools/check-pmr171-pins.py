#!/usr/bin/env python3
"""check-pmr171-pins: fail a PMR-171 boot test image that touches a pin it may not.

  check-pmr171-pins.py ELF [--allow HEADER]          the boot test image
  check-pmr171-pins.py --full ELF [--allow HEADER]   the full firmware
  check-pmr171-pins.py --full --rx ELF               the receive-only image: no TX-side pin
                                                     set up or written anywhere, not even the TX switch

Runs tools/pinmap on ELF and fails (exit 1), in both modes, if:
  - any pin outside the allow-list is set up (HAL_GPIO_Init, a MODER write or a
    key-scan table) or written (BSRR, ODR);
  - PH7 or PH8 (the expander bus) appears at all, even read (the boot test), or
    outside the bus hook functions BUS_FUNCS (the full firmware);
  - a GPIO setup, write or MODER/ODR/BSRR store has a port or pin that cannot be
    resolved, or a full MODER store sets any pin outside the allow-list;
  - an allow-listed select (a *_SEL pin) is ever written low (but by its own driver);
  - a rule's exception is never seen: the select written low by its driver, and with
    --full also the encoder set-up and read, the SAI2 and UART7 set-ups, each bus hook and the TX
    switch (when the allow-list has PMR171_FULL_TX_ entries), each found at least once, so every rule is shown to reach its code.
The boot test also fails if:
  - a peripheral clock other than GPIOB, GPIOC, GPIOD, GPIOE, GPIOG, GPIOI and SPI2 is enabled;
  - the image holds mchfMain or RadioManagement_SwitchTxRx.
The full firmware also fails if:
  - a pin on docs/pin-map.md's TX-side list is set up or written outside the TX
    switching function (RadioManagement_SwitchTxRx), or there by a pin not on the
    allow-list as a PMR171_FULL_TX_* entry;
  - the DAC clock is enabled anywhere but the DAC set-up (HAL_DAC_MspInit, inlined
    into MX_DAC1_Init), or at all with --rx (its
    outputs, PA4/PA5, are TX-side: the PA bias and drive), or PA4/PA5 are set up
    anywhere but there, as anything but analog with no pull, or written;
  - the I2C1 clock is enabled (its pins, PB6/PB7, are the Bluetooth module's USART1);
  - PD4 (TX-side, the encoder's A line, a PMR171_FULL_ENC_A entry) is set up anywhere
    but ENC_SETUP or as anything but an input with pull-up on its EXTI line (both
    edges), read anywhere but ENC_READ, or written at all.
The allow-list is the PMR171_BOOT_*_PORT / _PIN pairs (PMR171_FULL_* with --full) in
HEADER (default: the fork's drivers/pmr171/pmr171_boot_pins.h, pmr171_full_pins.h with
--full).  Run with ~/Work/.venv/bin/python -I.
"""
import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools", "pinmap"))
import pinmap  # noqa: E402

HEADER = os.path.join(ROOT, "uhsdr", "mchf-eclipse", "drivers", "pmr171", "pmr171_boot_pins.h")
FULL_HEADER = os.path.join(os.path.dirname(HEADER), "pmr171_full_pins.h")
BUS = {"PH7", "PH8"}  # the expander bus: only its hooks may touch it (full), nothing may (boot)
# the fork's drivers/pmr171/pmr171_expander_glue.c: one constant store or read each
BUS_FUNCS = {"Pmr171I2c_PinsInit", "Pmr171I2c_SclHigh", "Pmr171I2c_SclLow",
             "Pmr171I2c_SdaHigh", "Pmr171I2c_SdaLow", "Pmr171I2c_SdaRead"}
# docs/pin-map.md, TX-side pins, less PD7, PG7 and PI8 (the display trace, board-io,
# accounts for them); the SPI2/SPI4 bus pins of that list are not TX lines
TX_SIDE = set(("PB1 PA9 PA5 PA4 PF0 PF1 PF2 PC2 PB8 PA10 PG10 PD4 PB5 PI9 PA8 PA15 PC7 "
               "PF10 PG6 PG11 PH1 PH4 PH15 PI0 PI10 PI11").split())
# Pmr171TxSwitch_PinsInit (pmr171_txswitch_glue.c): PB1 and PA9 set up as outputs, low,
# called only from RadioManagement_SwitchTxRx at the first RF key-up (tx-path, 8 Dec 2026)
TX_FUNCS = {"RadioManagement_SwitchTxRx", "Pmr171TxSwitch_PinsInit"}
# Pmr171TxSwitch_PinsLow (the same glue): the trip's and the fault's PB1 and PA9 low, as the
# stock's trip; it may only write those two low, never set one up or high (tx-fix, 8 Dec 2026)
TX_LOW_FUNCS = {"Pmr171TxSwitch_PinsLow"}
TX_LOW_PINS = {"PB1", "PA9"}
# the fork's drivers/pmr171/pmr171_sai.c: the SAI2 pins (PMR171_FULL_SAI2_*) are set up
# there and nowhere else, and never written as outputs
SAI_FUNCS = {"Pmr171Sai_MspInit", "HAL_SAI_MspInit"}
# the fork's drivers/pmr171/pmr171_uart_glue.c: the UART7 pins (PMR171_FULL_UART7_*, PF6
# and PF7, which the OVI40 base also sets up as SAI1) are set up there and nowhere else,
# and never written as outputs
UART7_FUNCS = {"Pmr171Uart_PinsInit"}
# the fork's drivers/pmr171/pmr171_keys_glue.c: PD4, the encoder's A line, stays on the
# TX-side list but may be set up there as an input as the stock does, since an input can
# neither key nor switch anything (the coordinator, 29 Nov 2026)
ENC_A = "PD4"
ENC_SETUP = {"Pmr171Keys_EncoderInit"}
# the fork's drivers/pmr171/pmr171_pttpin_glue.c: the wired PTT and key lines (PG10, PC2,
# PB8: PMR171_FULL_PTT, _KEY_DAH, _KEY_DIT entries) stay on the TX-side list but may be set
# up there as inputs with pull-up on their EXTI line (falling edge), as the stock does, and
# are never written: an input switches nothing, and the TX switch still runs only in
# TX_FUNCS after every TX check (tx-path, 8 Dec 2026, as the encoder's rule above)
KEY_LINES = {"PTT", "KEY_DAH", "KEY_DIT"}
KEY_SETUP = {"Pmr171PttPin_Init"}
KEY_CFG = "in-irq-fall up"
# A *_SEL pin its own driver lowers around each transfer: written low only there.
SEL_LOW_FUNCS = {"BK4819_SEL": {"Pmr171Bk_Send"}, "FLASH_SEL": {"Pmr171Nor_Xfer"}}
ENC_READ = ENC_SETUP | {"Pmr171Keys_EncoderEdge"}
ENC_CFG = "in-irq-both up"
FULL_NO_CLOCKS = {"DAC12", "I2C1"}
# DAC1 set up as the stock's 0x0802f404/0x0802f46c (tx-drive, 8 Dec 2026): its clock and PA4/PA5
# (analog, no pull) only in the HAL's DAC set-up; nothing in the receive-only image
DAC_PINS = {"PA4", "PA5"}
# (the LTO build inlines the MSP set-up into MX_DAC1_Init; pinmap can't read the pull there and
# shows "?": the source sets GPIO_NOPULL, dac.c)
DAC_SETUP = {"HAL_DAC_MspInit", "MX_DAC1_Init"}
DAC_CFG = {"analog none", "analog ?"}
CLOCKS = {"GPIOB", "GPIOC", "GPIOD", "GPIOE", "GPIOG", "GPIOI", "SPI2"}  # GPIOE: the receive chip's clock and data
SYMBOLS = {"mchfMain", "RadioManagement_SwitchTxRx"}
GPIO_REGS = {0x00: "MODER", 0x14: "ODR", 0x18: "BSRR"}


def allow_list(path, prefix="PMR171_BOOT_"):
    text = open(path).read()
    ports = dict(re.findall(r"#define\s+%s(\w+)_PORT\s+GPIO([A-K])\b" % prefix, text))
    pins = dict(re.findall(r"#define\s+%s(\w+)_PIN\s+GPIO_PIN_(\d+)\b" % prefix, text))
    if not ports or set(ports) != set(pins):
        sys.exit("pins: %s: PORT/PIN pairs missing or unmatched" % path)
    return {"P%s%s" % (ports[k], pins[k]): k for k in ports}


def check(elf, allow, full=False, rx=False):
    tx_funcs = set() if rx else TX_FUNCS  # --rx: no TX switch may drive a TX-side pin either
    img = pinmap.load_image(elf)
    r = img.run()
    bad = []

    def fn(site):
        return (img.symname(int(site, 16)) or site).split("+")[0].split(".")[0]

    for name, p in r["pins"].items():
        if full and name == ENC_A and allow.get(name) == "ENC_A":
            out = sorted({fn(c["site"]) for c in p["cfg"]} - ENC_SETUP)
            if out:
                bad.append("%s (TX-side, encoder A) set up outside the encoder set-up: %s" % (name, ", ".join(out[:4])))
            modes = sorted({"%s %s" % (c.get("mode", "?"), c.get("pull", "?")) for c in p["cfg"]} - {ENC_CFG})
            if modes:
                bad.append("%s (TX-side, encoder A) set up as %s; only %s may" % (name, ", ".join(modes[:4]), ENC_CFG))
            out = sorted({fn(s) for s in p["read"]} - ENC_READ)
            if out:
                bad.append("%s (TX-side, encoder A) read outside the encoder: %s" % (name, ", ".join(out[:4])))
            if p["set"] or p["reset"]:
                bad.append("%s (TX-side, encoder A) written as an output at %s" % (name, " ".join((p["set"] + p["reset"])[:4])))
            continue
        if full and not rx and name in DAC_PINS:
            out = sorted({fn(c["site"]) for c in p["cfg"]} - DAC_SETUP)
            if out:
                bad.append("%s (TX-side, DAC1) set up outside the DAC set-up: %s" % (name, ", ".join(out[:4])))
            modes = sorted({"%s %s" % (c.get("mode", "?"), c.get("pull", "?")) for c in p["cfg"]} - DAC_CFG)
            if modes:
                bad.append("%s (TX-side, DAC1) set up as %s; only %s may" % (name, ", ".join(modes[:4]), "analog, no pull"))
            if p["set"] or p["reset"]:
                bad.append("%s (TX-side, DAC1) written as an output at %s" % (name, " ".join((p["set"] + p["reset"])[:4])))
            continue
        if full and name in TX_SIDE and allow.get(name) in KEY_LINES:
            out = sorted({fn(c["site"]) for c in p["cfg"]} - KEY_SETUP)
            if out:
                bad.append("%s (TX-side, key line) set up outside the key set-up: %s" % (name, ", ".join(out[:4])))
            modes = sorted({"%s %s" % (c.get("mode", "?"), c.get("pull", "?")) for c in p["cfg"]} - {KEY_CFG})
            if modes:
                bad.append("%s (TX-side, key line) set up as %s; only %s may" % (name, ", ".join(modes[:4]), KEY_CFG))
            if p["set"] or p["reset"]:
                bad.append("%s (TX-side, key line) written as an output at %s" % (name, " ".join((p["set"] + p["reset"])[:4])))
            continue
        if full and name in TX_SIDE:
            low = [s for s in p["reset"] if not rx and name in TX_LOW_PINS and fn(s) in TX_LOW_FUNCS]
            sites = [c["site"] for c in p["cfg"]] + p["set"] + [s for s in p["reset"] if s not in low]
            out = sorted({fn(s) for s in sites} - tx_funcs)
            if out:
                bad.append("%s (TX-side) set up or written outside the TX switch: %s" % (name, ", ".join(out[:4])))
            elif (sites or low) and not allow.get(name, "").startswith("TX_"):
                bad.append("%s (TX-side) driven by the TX switch without a PMR171_FULL_TX_ entry" % name)
            continue
        used = [k for k in ("cfg", "set", "reset", "read") if p[k]]
        if name in BUS:
            sites = [c["site"] for c in p["cfg"]] + p["set"] + p["reset"] + p["read"]
            out = sorted({fn(s) for s in sites} - BUS_FUNCS)
            if used and not full:
                bad.append("%s (expander bus) appears: %s" % (name, ", ".join(used)))
            elif out:
                bad.append("%s (expander bus) used outside the bus hooks: %s" % (name, ", ".join(out[:4])))
        elif full and allow.get(name, "").startswith("SAI2_"):
            out = sorted({fn(c["site"]) for c in p["cfg"]} - SAI_FUNCS)
            if out:
                bad.append("%s (SAI2) set up outside the SAI set-up: %s" % (name, ", ".join(out[:4])))
            if p["set"] or p["reset"]:
                bad.append("%s (SAI2) written as an output at %s" % (name, " ".join((p["set"] + p["reset"])[:4])))
        elif full and allow.get(name, "").startswith("UART7_"):
            out = sorted({fn(c["site"]) for c in p["cfg"]} - UART7_FUNCS)
            if out:
                bad.append("%s (UART7) set up outside the UART7 set-up: %s" % (name, ", ".join(out[:4])))
            if p["set"] or p["reset"]:
                bad.append("%s (UART7) written as an output at %s" % (name, " ".join((p["set"] + p["reset"])[:4])))
        elif name in allow and allow[name].endswith("_SEL") and p["reset"]:
            own = SEL_LOW_FUNCS.get(allow[name], set())
            for s in [s for s in p["reset"] if fn(s) not in own][:4]:
                bad.append("%s (%s, held high) written low at %s in %s%s" % (name, allow[name], s, fn(s),
                           ", outside %s" % ", ".join(sorted(own)) if own else ""))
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
                if ev["set"] >> (2 * b) & 3 != 3 and (name not in allow or name == ENC_A):
                    bad.append("%s set up by a full MODER store at 0x%08x" % (name, ev["site"]))
        elif ev["reg"] == 0x14 and ev["full"]:
            bad.append("P%s full ODR store at 0x%08x" % (ev["port"], ev["site"]))
    for f, recs in img.rcc.items():
        for site, names in recs:
            for n in names:
                if n == "DAC12" and full and not rx and fn(site if isinstance(site, str) else "0x%x" % site) in DAC_SETUP:
                    continue
                if (n in FULL_NO_CLOCKS) if full else (n not in CLOCKS):
                    bad.append("clock %s enabled at 0x%08x" % (n, site))
    bad += unseen(r, allow, full, fn, {s[2].split(".")[0] for s in img.syms})
    held = sorted(SYMBOLS & {s[2] for s in img.syms})
    if held and not full:
        bad.append("image holds %s" % ", ".join(held))
    return r, bad


def unseen(r, allow, full, fn, names):
    """The exceptions never seen: a rule whose exception the analyzer never reaches
    passes whatever its code does, so each must be seen at least once."""
    P = r["pins"]

    def sites(pins, kinds, funcs):
        return {fn(s if isinstance(s, str) else s["site"]) for n in pins if n in P
                for k in kinds for s in P[n][k]} & set(funcs)

    rules = []
    for name, k in allow.items():
        own = SEL_LOW_FUNCS.get(k)
        if own and (full or own & names):
            rules.append(("%s (%s) written low in %s" % (name, k, ", ".join(sorted(own))),
                          sites([name], ["reset"], own)))
    if full:
        enc = [n for n, k in allow.items() if n == ENC_A and k == "ENC_A"]
        edge = ENC_READ - ENC_SETUP
        rules += [("%s (encoder A) set up in %s" % (ENC_A, ", ".join(sorted(ENC_SETUP))),
                   sites(enc, ["cfg"], ENC_SETUP)),
                  ("%s (encoder A) read in %s" % (ENC_A, ", ".join(sorted(edge))), sites(enc, ["read"], edge)),
                  ("the SAI2 pins set up in %s" % ", ".join(sorted(SAI_FUNCS)),
                   sites([n for n, k in allow.items() if k.startswith("SAI2_")], ["cfg"], SAI_FUNCS)),
                  ]
        uart7 = [n for n, k in allow.items() if k.startswith("UART7_")]
        if uart7:
            rules.append(("the UART7 pins set up in %s" % ", ".join(sorted(UART7_FUNCS)),
                          sites(uart7, ["cfg"], UART7_FUNCS)))
        if any(k.startswith("TX_") for k in allow.values()):  # none yet: the TX switch drives no pin
            rules.append(("a TX-side pin driven in %s" % ", ".join(sorted(TX_FUNCS)),
                          sites(TX_SIDE, ["cfg", "set", "reset"], TX_FUNCS)))
            rules += [("%s written low in %s" % (n, ", ".join(sorted(TX_LOW_FUNCS))),
                       sites([n], ["reset"], TX_LOW_FUNCS)) for n in sorted(TX_LOW_PINS)]
        rules += [("the expander bus used in %s" % f, sites(BUS, ["cfg", "set", "reset", "read"], {f}))
                  for f in sorted(BUS_FUNCS)]
    return ["rule never exercised: %s not seen" % what for what, hit in rules if not hit]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("elf")
    ap.add_argument("--full", action="store_true", help="the full firmware (pmr171_full_pins.h)")
    ap.add_argument("--rx", action="store_true", help="with --full: the receive-only image; no TX-side pin anywhere")
    ap.add_argument("--allow")
    a = ap.parse_args()
    allow = allow_list(a.allow or (FULL_HEADER if a.full else HEADER), "PMR171_FULL_" if a.full else "PMR171_BOOT_")
    if a.rx and not a.full:
        ap.error("--rx needs --full")
    if a.rx:  # no TX_ entries: the TX switch's exception is not wanted, and not looked for
        allow = {k: v for k, v in allow.items() if not v.startswith("TX_")}
    r, bad = check(a.elf, allow, a.full, a.rx)
    seen = sorted(n for n, p in r["pins"].items() if any(p[k] for k in ("cfg", "set", "reset", "read")))
    for b in bad[:20]:
        print("pins FAIL: " + b)
    if len(bad) > 20:
        print("pins FAIL: ... %d more" % (len(bad) - 20))
    if bad:
        print("pins FAIL: %d problems in %s" % (len(bad), os.path.basename(a.elf)))
        return 1
    missing = sorted(set(allow) - set(seen))
    print("pins ok: %d pins touched (%s), all on the allow-list of %d, every exception seen%s" % (
        len(seen), " ".join(seen), len(allow), "; never touched: " + " ".join(missing) if missing else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())

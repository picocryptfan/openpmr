#!/usr/bin/env python3
"""Markdown pin table for docs/pin-map.md, from pinmap JSON of the stock image and of
the OVI40 reference build.

  table.py STOCK.json REF.json [--config UHSDR_UI_ovi40_config.h]

Anchors per pin: the __FILE__ string of the function that sets it up; a peripheral
clock enabled beside the setup that fits its alternate function (or the ADC/DAC
clock for an analog pin); the same pin with the same setup in the OVI40 build; and
the hand-checked anchors in USE below.  Two or more anchors: "two"; one: "one";
none: "guess".  The use column is our reading; the setup columns are what the code does.
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check  # noqa: E402

TXRX = "written by the function that also drives PB9 and PB12, as RadioManagement_SwitchTxRx does"
KEY = "its EXTI callback branch tests the demodulator mode, as UHSDR's paddle/PTT handler does"
RMII = "AF11 with the other RMII pins, one setup function"
USE = {
    "PA0": ("SAI2_SD_B (AF10) or a plain output: both set up", None),
    "PA1": ("Ethernet RMII REF_CLK", RMII), "PA2": ("Ethernet MDIO", RMII),
    "PA7": ("Ethernet RMII CRS_DV", RMII), "PB11": ("Ethernet RMII TX_EN", RMII),
    "PC1": ("Ethernet MDC", RMII), "PC4": ("Ethernet RMII RXD0", RMII), "PC5": ("Ethernet RMII RXD1", RMII),
    "PG13": ("Ethernet RMII TXD0; SPI6_SCK also set up", RMII),
    "PG14": ("Ethernet RMII TXD1; SPI6_MOSI also set up", RMII),
    "PE3": ("output, set up again by the Ethernet setup: likely the PHY reset", "same function as the RMII pins"),
    "PA3": ("USART2_RX", None), "PB6": ("USART1_TX", None), "PB7": ("USART1_RX", None),
    "PD8": ("USART3_TX", None), "PD9": ("USART3_RX", None), "PH13": ("UART4_TX", None),
    "PF6": ("UART7_RX or SAI1_SD_B: both set up", None), "PF7": ("UART7_TX or SAI1_MCLK_B: both set up", None),
    "PF8": ("ADC input, SAI1_SCK_B or input: three setups", None), "PF9": ("ADC input or SAI1_FS_B", None),
    "PA4": ("DAC1 out 1; OVI40 DAC_CH1", None), "PA5": ("DAC1 out 2; OVI40 DAC_CH2, the PA bias in UHSDR", None),
    "PA6": ("ADC input; OVI40 ADC1_PWR (power sense)", None), "PB0": ("ADC input", None), "PC0": ("ADC input", None),
    "PA11": ("USB OTG_FS D-", None), "PA12": ("USB OTG_FS D+", None),
    "PB14": ("USB OTG_HS D- (internal FS PHY)", None), "PB15": ("USB OTG_HS D+ (internal FS PHY)", None),
    "PC9": ("MCO2 clock out (AF0), or a scan line: several setups", None),
    "PC10": ("SPI3_SCK, or a scan line", None), "PC11": ("SPI3_MISO, or a scan line", None),
    "PC12": ("SPI3_MOSI, or a scan line", None),
    "PH9": ("scan line, set and read in turn: guess, key matrix", None), "PH10": ("as PH9", None),
    "PH11": ("as PH9", None), "PH12": ("as PH9", None),
    "PE2": ("SPI4_SCK", None), "PE6": ("SPI4_MOSI", None),
    "PI1": ("SPI2_SCK", None), "PI2": ("SPI2_MISO", None), "PI3": ("SPI2_MOSI (tool: SPI2 or SPI3)", None),
    "PG12": ("SPI6_MISO, or an output: both set up", None),
    "PD6": ("SAI1_SD_A (codec), or an output: both set up", None),
    "PI4": ("SAI2_MCLK_A", None), "PI5": ("SAI2_SCK_A", None), "PI6": ("SAI2_SD_A", None), "PI7": ("SAI2_FS_A", None),
    "PB1": ("TX/RX switch; OVI40 TXRX_CNTR", TXRX),
    "PB9": ("green LED; OVI40 GREEN_LED", TXRX), "PB12": ("red LED, lit on TX; OVI40 RED_LED", TXRX),
    "PA9": ("TX-path output: cleared and set by helpers the TX/RX function calls, set by the key interrupt",
            "called from the PB1 writer; written in the key interrupt"),
    "PC2": ("key input (PTT, dit or dah candidate)", KEY), "PB8": ("key input (PTT, dit or dah candidate)", KEY),
    "PA10": ("key input on EXTI line 10 (PTT, dit or dah candidate); shares the line with PG10", KEY),
    "PG10": ("key input on EXTI line 10 (PTT, dit or dah candidate); shares the line with PA10", KEY),
    "PD2": ("display backlight; OVI40 LCD_BACKLIGHT", "written from the display start-up path"),
    "PD3": ("display reset; OVI40 LCD_RESET", None), "PG3": ("display RS; OVI40 LCD_RS", None),
    "PF0": ("output, pulled down, no traced write: guess, band or filter select", None),
    "PF1": ("as PF0", None), "PF2": ("as PF0", None),
}
KEYTAB = "in the (port, pin) key table at 0x080eb1cc, as UHSDR's key map"
for _p in ("PD13", "PH6", "PB4", "PB3", "PE5", "PE4"):
    USE[_p] = ("front-panel key", KEYTAB)


def same_setup(a, b):
    return a["mode"] == b["mode"] and (a.get("af") == b.get("af"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("stock")
    ap.add_argument("ref")
    ap.add_argument("--config", default=check.find_config())
    a = ap.parse_args()
    st, ref = json.load(open(a.stock))["pins"], json.load(open(a.ref))["pins"]
    names = {}
    for n, p in check.expected(a.config).items():
        names.setdefault(p, []).append(n)
    print("| pin | setup (mode, pull, AF) | set up at | written at | use (our reading) | anchors | conf. | OVI40 |")
    print("|---|---|---|---|---|---|---|---|")
    counts = {"two": 0, "one": 0, "guess": 0}
    for pn, p in st.items():
        cfg = p["cfg"]
        if not cfg:
            continue
        setups = []
        for c in cfg:
            s = c["mode"] + ("" if c["pull"] in ("none", "?") else " " + c["pull"])
            if c.get("af") is not None:
                s += " AF%d" % c["af"]
            if s not in setups:
                setups.append(s)
        sites = sorted({c["site"] for c in cfg})
        writes = sorted(set(p["set"] + p["reset"]))
        anchors = []
        files = sorted({f for c in cfg for f in c["files"]})
        if files:
            anchors.append("`__FILE__` " + ",".join(files))
        per = sorted({x for c in cfg for x in (c.get("af_periph") or [])})
        if per:
            anchors.append("clock " + "/".join(per))
        elif any(c["mode"] == "analog" and any(r.startswith(("ADC", "DAC")) for r in (c.get("rcc") or [])) for c in cfg):
            anchors.append("ADC/DAC clock")
        rc = ref.get(pn, {}).get("cfg", [])
        same = [r for r in rc for c in cfg if same_setup(c, r)]
        if same:
            nm = names.get(pn) or [same[0]["sym"] or "?"]
            anchors.append("OVI40 " + "/".join(nm))
        use, man = USE.get(pn, ("output, use not traced" if any(c["mode"].startswith("out") for c in cfg)
                                else "input, use not traced" if any(c["mode"].startswith("in") for c in cfg)
                                else "not traced", None))
        if man:
            anchors.append(man)
        conf = "two" if len(anchors) >= 2 else "one" if anchors else "guess"
        counts[conf] += 1
        diff = "same" if same else ("differs (OVI40: %s)" % "/".join(names[pn]) if pn in names
                                    else "differs" if rc else "differs (unused)")
        print("| %s | %s | %s | %s | %s | %s | %s | %s |" % (
            pn, "; ".join(setups), " ".join(s[2:] for s in sites[:3]) + (" +%d" % (len(sites) - 3) if len(sites) > 3 else ""),
            " ".join(s[2:] for s in writes[:3]) + (" +%d" % (len(writes) - 3) if len(writes) > 3 else "") or "-",
            use, "; ".join(anchors) or "-", conf, diff))
    print("\nPins with a setup: %d (two anchors %d, one %d, guess %d)." % (
        sum(counts.values()), counts["two"], counts["one"], counts["guess"]), file=sys.stderr)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""boardchips: the clock tree and the bus traffic an STM32H7 firmware image sets up.

  boardchips.py IMAGE [--base ADDR] [--offset N] [--json OUT]

Static only, built on tools/pinmap (same disassembly and constant propagation).  It
records every call site (r0-r3, and the stack words r0 points at when r0 is on the
stack) and every store to a fixed address, then decodes:

- clocks: the RCC_OscInitTypeDef and RCC_PeriphCLKInitTypeDef structs passed on the
  stack (found by their shape, not by name; field order of the STM32H7 HAL in the
  UHSDR tree), and the RCC divider and clock-switch registers written directly (an
  inlined HAL_RCC_ClockConfig).
- buses: handles in RAM whose Instance field is set to an SPI, I2C or SAI base, their
  Init fields, and the calls that pass a handle (or an I2C device address with a
  register and a value) as constants.
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pinmap"))
import pinmap  # noqa: E402
from pinmap import I, is_sp, vadd  # noqa: E402

RCC = pinmap.RCC
BUS = {0x40013000: "SPI1", 0x40003800: "SPI2", 0x40003C00: "SPI3", 0x40013400: "SPI4",
       0x40015000: "SPI5", 0x58001400: "SPI6", 0x40005400: "I2C1", 0x40005800: "I2C2",
       0x40005C00: "I2C3", 0x58001C00: "I2C4", 0x40015800: "SAI1", 0x40015C00: "SAI2",
       0x40016000: "SAI3", 0x58005400: "SAI4"}
SUB = {"SAI": (0x04, 0x24)}          # SAI blocks A and B sit at base+4 and base+0x24
RAM = ((0x20000000, 0x20020000), (0x24000000, 0x24080000), (0x30000000, 0x30048000),
       (0x38000000, 0x38010000))
OSC = ("OscillatorType HSEState LSEState HSIState HSICalibrationValue LSIState HSI48State "
       "CSIState CSICalibrationValue PLLState PLLSource PLLM PLLN PLLP PLLQ PLLR PLLRGE "
       "PLLVCOSEL PLLFRACN").split()
PLLX = "M N P Q R RGE VCOSEL FRACN".split()
PER_SEL = {17: "FMC", 18: "QSPI", 19: "SDMMC", 20: "CKPER", 21: "SAI1", 22: "SAI23",
           23: "SPI123", 24: "SPI45", 25: "SPDIFRX", 26: "DFSDM1", 27: "FDCAN", 28: "SWPMI1",
           29: "USART234578", 30: "USART16", 31: "RNG", 32: "I2C123", 33: "USB", 34: "CEC",
           35: "LPTIM1", 36: "LPUART1", 37: "I2C4", 38: "LPTIM2", 39: "LPTIM345", 40: "ADC",
           41: "SAI4A", 42: "SAI4B", 43: "SPI6", 44: "RTC"}
# kernel clock field: (register field shift, names by field value), RM0433 8.7.
SRC = {
    "FMC": (0, ["D1HCLK", "PLL1Q", "PLL2R", "PER"]),
    "QSPI": (4, ["D1HCLK", "PLL1Q", "PLL2R", "PER"]),
    "SAI1": (0, ["PLL1Q", "PLL2P", "PLL3P", "I2S_CKIN", "PER"]),
    "SAI23": (6, ["PLL1Q", "PLL2P", "PLL3P", "I2S_CKIN", "PER"]),
    "SPI123": (12, ["PLL1Q", "PLL2P", "PLL3P", "I2S_CKIN", "PER"]),
    "SPI45": (16, ["APB2", "PLL2Q", "PLL3Q", "HSI", "CSI", "HSE"]),
    "USART234578": (0, ["APB1", "PLL2Q", "PLL3Q", "HSI", "CSI", "LSE"]),
    "USART16": (3, ["APB2", "PLL2Q", "PLL3Q", "HSI", "CSI", "LSE"]),
    "I2C123": (12, ["APB1", "PLL3R", "HSI", "CSI"]),
    "USB": (20, ["off", "PLL1Q", "PLL3Q", "HSI48"]),
    "I2C4": (8, ["APB4", "PLL3R", "HSI", "CSI"]),
    "ADC": (16, ["PLL2P", "PLL3R", "PER"]),
    "SPI6": (28, ["APB4", "PLL2Q", "PLL3Q", "HSI", "CSI", "HSE"]),
    "RTC": (8, ["none", "LSE", "LSI", "HSE/RTCPRE"]),
}
HSE_STATE = {0: "off", 0x10000: "on (crystal)", 0x50000: "bypass (oscillator)"}
PLL_SRC = {0: "HSI", 1: "CSI", 2: "HSE"}
DIV = {0: 1, 8: 2, 9: 4, 10: 8, 11: 16, 12: 64, 13: 128, 14: 256, 15: 512}
APB = {0: 1, 4: 2, 5: 4, 6: 8, 7: 16}


def in_ram(a):
    return isinstance(a, int) and any(lo <= a < hi for lo, hi in RAM)


def val(v):
    return v if isinstance(v, int) else None


class Board(pinmap.Image):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.callrec, self.stores = [], []

    def on_call(self, st, a, f, t):
        super().on_call(st, a, f, t)
        R = st.regs
        rec = {"site": a, "func": f, "to": t, "r": [val(R.get("r%d" % k)) for k in range(4)]}
        for k in range(2):
            p = R.get("r%d" % k)
            if is_sp(p):
                rec["s%d" % k] = [val(self.load(st, vadd(p, 4 * j), 4)) for j in range(48)]
        sp = R.get("sp")
        if sp is not None:
            rec["stk"] = [val(self.load(st, vadd(sp, 4 * j), 4)) for j in range(4)]
        self.callrec.append(rec)

    def on_store(self, a, f, ad, v, n):
        super().on_store(a, f, ad, v, n)
        if isinstance(v, tuple) and v[0] == "io" and v[1] == ad:
            rec = {"set": v[2], "clr": v[3]}
        else:
            rec = {"v": val(v)}
        rec.update(site=a, func=f, ad=ad, n=n)
        self.stores.append(rec)

    def scan(self):
        self.disassemble()
        self.find_gpio_funcs()
        self.propagate()
        return self

    # ---- clocks
    def clocks(self):
        out = {"osc": [], "periph": [], "regs": {}}
        for c in self.callrec:
            s = c.get("s0")
            if not s:
                continue
            o = dict(zip(OSC, s))
            if (isinstance(o["OscillatorType"], int) and 0 < o["OscillatorType"] < 0x40 and
                    o["PLLState"] in (0, 1, 2) and o["PLLSource"] in PLL_SRC and
                    isinstance(o["PLLM"], int) and 1 <= o["PLLM"] <= 63 and
                    isinstance(o["PLLN"], int) and 4 <= o["PLLN"] <= 512 and
                    all(isinstance(o[k], int) and 1 <= o[k] <= 128 for k in ("PLLP", "PLLQ", "PLLR"))):
                o["site"] = "0x%08x" % c["site"]
                out["osc"].append(o)
                continue
            if isinstance(s[0], int) and s[0] and all(isinstance(s[k], int) for k in range(1, 17)) and \
                    1 <= s[1] <= 63 and 4 <= s[2] <= 512 and 1 <= s[9] <= 63 and 4 <= s[10] <= 512:
                p = {"site": "0x%08x" % c["site"], "select": s[0]}
                for j, n in enumerate(PLLX):
                    p["PLL2" + n] = s[1 + j]
                    p["PLL3" + n] = s[9 + j]
                for j, n in PER_SEL.items():
                    if isinstance(s[j], int) and n in SRC:
                        sh, names = SRC[n]
                        k = s[j] >> sh
                        p[n] = names[k] if k < len(names) else "sel%d" % k
                out["periph"].append(p)
        regs = {0x00: "CR", 0x10: "CFGR", 0x18: "D1CFGR", 0x1C: "D2CFGR", 0x20: "D3CFGR",
                0x28: "PLLCKSELR", 0x2C: "PLLCFGR", 0x30: "PLL1DIVR", 0x4C: "D1CCIPR",
                0x50: "D2CCIP1R", 0x54: "D2CCIP2R", 0x58: "D3CCIPR"}
        for s in self.stores:
            if s["ad"] - RCC in regs or s["ad"] == 0x52002000:
                nm = regs.get(s["ad"] - RCC, "FLASH_ACR")
                out["regs"].setdefault(nm, []).append({k: s.get(k) for k in ("site", "v", "set", "clr")})
        d, fs = {}, {int(o["site"], 16) for o in out["osc"]}
        fs = {c["func"] for c in self.callrec if c["site"] in fs}
        for c in self.callrec:
            s = c.get("s0")
            if s and all(isinstance(x, int) for x in s[:8]) and 0 < s[0] < 0x40 and s[1] <= 3 and \
                    (s[2] == 0 or 0x800 <= s[2] <= 0xF00) and (s[3] == 0 or 8 <= s[3] <= 15) and \
                    all(x == 0 or 0x40 <= x <= 0x70 for x in (s[4], s[5], s[7])) and \
                    (s[6] == 0 or 0x400 <= s[6] <= 0x700) and c["r"][1] is not None and c["r"][1] <= 7:
                d = {"via": "ClkInit struct at 0x%08x" % c["site"], "SW": s[1], "D1CPRE": s[2] >> 8,
                     "HPRE": s[3], "D1PPRE": s[4] >> 4, "D2PPRE1": s[5] >> 4, "D2PPRE2": s[6] >> 8,
                     "D3PPRE": s[7] >> 4, "LATENCY": c["r"][1]}
        if not d:
            d["via"] = "register writes in the oscillator caller"
            for nm, sh, mask, key in (("D1CFGR", 8, 0xF, "D1CPRE"), ("D1CFGR", 0, 0xF, "HPRE"),
                                      ("D1CFGR", 4, 7, "D1PPRE"), ("D2CFGR", 4, 7, "D2PPRE1"),
                                      ("D2CFGR", 8, 7, "D2PPRE2"), ("D3CFGR", 4, 7, "D3PPRE"),
                                      ("CFGR", 0, 7, "SW"), ("FLASH_ACR", 0, 0xF, "LATENCY")):
                for w in out["regs"].get(nm, []):
                    if w["site"] is None or not any(self.func_of(w["site"]) == f for f in fs):
                        continue
                    v = w["v"] if w["v"] is not None else w["set"]
                    if v is not None and (w["v"] is not None or (w["set"] | w["clr"]) >> sh & mask):
                        d[key] = (v >> sh) & mask
        out["dividers"] = d
        out["hse_value"] = self.hse_value()
        for o in out["osc"][:1]:
            if out["hse_value"] and o["PLLSource"] == 2:
                vco = out["hse_value"] // o["PLLM"] * o["PLLN"]
                out["sysclk"] = vco // o["PLLP"]
        return out

    def func_of(self, a):
        if not hasattr(self, "_fs"):
            self._fs = sorted(self.fstarts)
        import bisect
        k = bisect.bisect_right(self._fs, a) - 1
        return self._fs[k] if k >= 0 else None

    def hse_value(self):
        """HSE_VALUE: the word that sits beside HSI_VALUE (64 MHz) and CSI_VALUE (4 MHz) in the
        literal pools of the HAL RCC frequency functions; the most common one wins."""
        seen = {}
        for o in range(0, len(self.img) - 3, 4):
            if self.word(self.base + o) != 64000000:
                continue
            win = [self.word(self.base + o + k) for k in range(-12, 16, 4)]
            if 4000000 in win:
                for w in win:
                    if isinstance(w, int) and 4000000 < w <= 50000000 and w != 64000000:
                        seen[w] = seen.get(w, 0) + 1
        return max(seen, key=seen.get) if seen else None

    # ---- buses
    def buses(self):
        bases = dict(BUS)
        for b, n in BUS.items():
            for off in SUB.get(n[:3], ()):
                bases[b + off] = n + "AB"[off > 0x10]
        handles = {}
        for s in self.stores:
            if s.get("v") in bases and in_ram(s["ad"]) and s["n"] == 4:
                handles.setdefault(s["ad"], {"periph": bases[s["v"]], "func": s["func"], "init": {}})
        for s in self.stores:
            for h, d in handles.items():
                if s["func"] == d["func"] and 0 < s["ad"] - h <= 0x60 and s["n"] == 4:
                    d["init"]["%#x" % (s["ad"] - h)] = s.get("v")
        calls = []
        for c in self.callrec:
            r0 = c["r"][0]
            if r0 in handles:
                calls.append({"periph": handles[r0]["periph"], "site": c["site"], "to": c["to"],
                              "args": c["r"][1:] + c.get("stk", [])[:3]})
        i2c = [{"periph": c["periph"], "site": c["site"], "to": c["to"], "dev": c["args"][0],
                "reg": c["args"][1]} for c in calls if c["periph"].startswith("I2C") and
               isinstance(c["args"][0], int) and c["args"][0] < 0x100 and not c["args"][0] & 1]
        for d in handles.values():
            if d["periph"].startswith("SPI"):
                g = lambda o: d["init"].get("%#x" % o)
                if g(4) is not None:
                    d["spi"] = {"master": bool(g(4) & 1 << 22), "comm": {0: "full-duplex", 1: "tx-only",
                                2: "rx-only", 3: "half-duplex"}.get((g(8) or 0) >> 17),
                                "bits": (g(0xC) or 0) + 1, "cpol": int(bool((g(0x10) or 0) & 1 << 25)),
                                "cpha": int(bool((g(0x14) or 0) & 1 << 24)),
                                "nss": "soft" if (g(0x18) or 0) & 1 << 26 else "hard",
                                "div": 2 << ((g(0x1C) or 0) >> 28),
                                "lsb_first": bool((g(0x20) or 0) & 1 << 23)}
        adc_b = {0x40022000: "ADC1", 0x40022100: "ADC2", 0x58026000: "ADC3"}
        ah = {s["ad"]: adc_b[s["v"]] for s in self.stores if s.get("v") in adc_b and in_ram(s["ad"])}
        adc = [{"adc": ah[c["r"][0]], "site": c["site"], "channel": c["s1"][0], "rank": c["s1"][1]}
               for c in self.callrec if c["r"][0] in ah and c.get("s1") and isinstance(c["s1"][0], int)]
        direct = [s for s in self.stores if any(b <= s["ad"] < b + 0x400 for b in BUS)]
        return {"handles": handles, "calls": calls, "i2c": i2c, "adc": adc, "direct": direct}


def load(path, base=None, offset=0):
    d = open(path, "rb").read()
    if d[:4] == b"\x7fELF":
        img, b, ce, syms = pinmap.parse_elf(d)
        return Board(img, b, ce, syms).scan()
    if base is None:
        sys.exit("a raw image needs --base")
    return Board(d[offset:].rstrip(b"\xff"), base).scan()


def summary(clk):
    """One line per clock fact, from clocks()."""
    lines = []
    for o in clk["osc"]:
        hse = HSE_STATE.get(o["HSEState"], o["HSEState"])
        lines.append("osc %s: HSE %s, PLL1 from %s M%d N%d P%d Q%d R%d FRACN %s" % (
            o["site"], hse, PLL_SRC[o["PLLSource"]], o["PLLM"], o["PLLN"], o["PLLP"], o["PLLQ"],
            o["PLLR"], o["PLLFRACN"]))
    for p in clk["periph"]:
        lines.append("periph %s: PLL2 M%s N%s P%s Q%s R%s, PLL3 M%s N%s P%s Q%s R%s" % tuple(
            [p["site"]] + [p["PLL2" + k] for k in "MNPQR"] + [p["PLL3" + k] for k in "MNPQR"]))
        lines.append("  kernel: " + " ".join("%s=%s" % (k, p[k]) for k in SRC if k in p))
    lines.append("HSE_VALUE %s, SYSCLK %s" % (clk["hse_value"], clk.get("sysclk")))
    dv = clk["dividers"]
    lines.append("dividers (%s): " % dv.get("via") + " ".join("%s=%s" % (k, v) for k, v in dv.items() if k != "via"))
    return lines


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("image")
    ap.add_argument("--base", type=lambda s: int(s, 0))
    ap.add_argument("--offset", type=lambda s: int(s, 0), default=0)
    ap.add_argument("--json")
    a = ap.parse_args()
    b = load(a.image, a.base, a.offset)
    clk, bus = b.clocks(), b.buses()
    print("\n".join(summary(clk)))
    for h, d in sorted(bus["handles"].items()):
        print("handle %#x %s init %s" % (h, d["periph"], d["init"]))
        if d.get("spi"):
            print("  " + " ".join("%s=%s" % kv for kv in d["spi"].items()))
    dev = {}
    for c in bus["i2c"]:
        dev.setdefault((c["periph"], c["dev"]), set()).add(c["reg"])
    for (p, ad), regs in sorted(dev.items()):
        print("i2c %s device %#04x: registers %s" % (p, ad, " ".join(
            "%#x" % r for r in sorted(r for r in regs if r is not None))))
    for c in bus["adc"]:
        print("adc %s channel %s rank %s at 0x%08x" % (c["adc"], c["channel"], c["rank"], c["site"]))
    print("%d handle calls, %d direct bus register stores" % (len(bus["calls"]), len(bus["direct"])))
    if a.json:
        with open(a.json, "w") as fh:
            json.dump({"clocks": clk, "buses": bus, "calls": b.callrec}, fh, indent=0, default=str)


if __name__ == "__main__":
    main()

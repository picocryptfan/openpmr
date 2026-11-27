#!/usr/bin/env python3
"""boardio: the display bus, panel start-up and front-panel inputs of an STM32H7 UHSDR-style image.

  boardio.py IMAGE [--base ADDR] [--offset N]

Built on tools/boardchips (and through it tools/pinmap): same loading, disassembly and
constant propagation.  Static only.  It finds:
- the display table by its shape (UHSDR's uhsdr_display_info_t: type, name string, eleven
  function pointers, chip-select port, pin, flag bits; 60 bytes an entry), and per entry
  its chip select, its data/command pin (the GPIO BSRR store in WriteDataSpiStart_Prepare),
  the SPI handle its register write reaches, and the register tables its ID read selects
  (RegisterValueSetInfo_t: pointer and count of (reg, value) pairs; reg 0 is a delay in ms,
  0xFFFF a data write);
- panel start-up routines coded as calls: a function that calls one target with 0x11
  (sleep out) followed by at least 15 calls with a constant first argument;
- the input pins (plain inputs and EXTI) with their pull and trigger, from pinmap.
"""
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "boardchips"))
sys.path.insert(0, os.path.join(HERE, "..", "pinmap"))
import boardchips  # noqa: E402
import pinmap  # noqa: E402

ENTRY = 60
FIELDS = ("ReadId SetWindow SetCursor WriteRAMPrepare WriteDataPrepare WriteIndexPrepare "
          "WriteReg ReadReg Line Rect Point").split()
GPIO = {0x58020000 + 0x400 * i: "ABCDEFGHIJK"[i] for i in range(11)}
SPI_BASE = {k: v for k, v in boardchips.BUS.items() if v.startswith("SPI")}


class IO:
    def __init__(self, b):
        self.b = b
        self.handles = {h: d for h, d in b.buses()["handles"].items() if d["periph"].startswith("SPI")}

    # ---- raw access
    def w(self, a, n=4):
        b = self.b
        if not (b.base <= a and a + n <= b.end):
            return None
        return int.from_bytes(b.img[a - b.base:a - b.base + n], "little")

    def code(self, a):
        return a is not None and a & 1 and self.b.base <= a < self.b.code_end

    def cstr(self, a):
        if a is None or not (self.b.base <= a < self.b.end):
            return None
        o = a - self.b.base
        e = self.b.img.find(b"\0", o, o + 48)
        s = self.b.img[o:e] if e > o else b""
        return s.decode() if len(s) >= 3 and all(32 <= c < 127 for c in s) else None

    def insns(self, f, n=48, whole=False):
        """A function's first n instructions, to its first return, or with whole=True to the
        next push (code after an early return still belongs to the function)."""
        a = f & ~1
        o = a - self.b.base
        out = []
        for i in self.b.md.disasm(self.b.img[o:o + 4 * n], a, n):
            if whole and out and i.mnemonic in ("push", "push.w", "stmdb"):
                break
            out.append(i)
            if not whole and (i.mnemonic == "bx" and i.op_str == "lr" or
                              i.mnemonic == "pop" and "pc" in i.op_str):
                break
        return out

    def lit(self, i):
        if i.mnemonic.startswith("ldr") and "[pc, #" in i.op_str:
            return self.w(((i.address + 4) & ~3) + int(i.op_str.split("#")[1].rstrip("]"), 0))
        return None

    # ---- display table
    def entry(self, a):
        v = [self.w(a + 4 * k) for k in range(14)]
        if None in v or v[0] > 32:
            return None
        name = self.cstr(v[1])
        fn = v[2:13]
        if name is None or not all(x == 0 or self.code(x) for x in fn):
            return None
        if v[13] not in GPIO and v[13] != 0:
            return None
        e = {"at": a, "type": v[0], "name": name, "cs_port": GPIO.get(v[13]),
             "cs_pin": self.w(a + 56, 2), "flags": self.w(a + 58, 2)}
        e.update(zip(FIELDS, fn))
        return e

    def display_table(self):
        b, best = self.b, []
        for a in range(b.base, b.end - ENTRY * 3, 4):
            run, x = [], a
            while True:
                e = self.entry(x)
                if not e or (run and e["type"] == 0):
                    break
                run.append(e)
                x += ENTRY
            if len(run) >= 3 and sum(1 for e in run if e["WriteReg"]) >= 2 and len(run) > len(best):
                best = run
        for e in best:
            e["is_spi"] = bool(e["flags"] & 1)
            e["fast"] = bool(e["flags"] & 2)
            e["cs"] = "P%s%d" % (e["cs_port"], e["cs_pin"].bit_length() - 1) if e["cs_port"] else None
            e["dc"] = self.bsrr_pin(e["WriteDataPrepare"])
            e["spi"] = self.reach_handle(e["WriteReg"]) if e["is_spi"] else None
            e["id"], e["tables"] = self.id_read(e["ReadId"])
        return best

    def bsrr_pin(self, f):
        """GPIO pin set (BSRR low half) by a small function: 'ldr base; mov pin; str[h] [base, #0x18]'."""
        if not self.code(f):
            return None
        port = pin = None
        for i in self.insns(f, 12):
            v = self.lit(i)
            if v in GPIO:
                port = GPIO[v]
            if i.mnemonic.startswith("mov") and "#" in i.op_str:
                pin = int(i.op_str.split("#")[1], 0)
            if i.mnemonic in ("str", "strh") and "#0x18]" in i.op_str and port and pin:
                return "P%s%d" % (port, (pin & 0xFFFF).bit_length() - 1)
        return None

    def reach_handle(self, f, depth=4, seen=None):
        """First SPI handle (or SPI base) whose address a function, or one it calls, loads."""
        seen = seen if seen is not None else set()
        if not self.code(f) or f in seen or depth < 0:
            return None
        seen.add(f)
        calls = []
        for i in self.insns(f, 48, whole=True):
            v = self.lit(i)
            if v in self.handles:
                return {"handle": v, "periph": self.handles[v]["periph"],
                        "spi": self.handles[v].get("spi")}
            if v in SPI_BASE:
                return {"handle": None, "periph": SPI_BASE[v], "spi": None}
            if i.mnemonic in ("bl", "b", "b.w") and i.op_str.startswith("#"):
                calls.append(int(i.op_str.lstrip("#"), 0) | 1)
        for t in calls:
            r = self.reach_handle(t, depth - 1, seen)
            if r:
                return r
        return None

    def id_read(self, f):
        """Device code an ID read returns (movw r0) and the register tables it selects."""
        ids, tabs = [], []
        if not self.code(f):
            return ids, tabs
        for i in self.insns(f, 64, whole=True):
            if i.mnemonic in ("movw", "mov.w", "movs") and i.op_str.startswith("r0, #"):
                v = int(i.op_str.split("#")[1], 0)
                if v > 0xFF:
                    ids.append(v)
            v = self.lit(i)
            t = self.regtable(v)
            if t and t not in tabs:
                tabs.append(t)
        return ids, tabs

    def regtable(self, ri):
        p, n = self.w(ri) if ri else None, self.w(ri + 4) if ri else None
        if p is None or n is None or not (3 <= n <= 400) or self.w(p + 4 * n - 4) is None:
            return None
        if p & 1 or not self.b.base <= p < self.b.end:
            return None
        pairs = [struct.unpack_from("<HH", self.b.img, p - self.b.base + 4 * k) for k in range(n)]
        if not any(r == 0x11 or r == 0x29 or r == 0x07 for r, _ in pairs):
            return None
        return {"info": ri, "at": p, "pairs": pairs}

    # ---- start-up routines coded as calls
    def init_routines(self):
        byf = {}
        for c in self.b.callrec:
            byf.setdefault(c["func"], []).append(c)
        out = []
        for f, cs in byf.items():
            cs.sort(key=lambda c: c["site"])
            seq = [(c["to"], c["r"][0]) for c in cs]
            k = next((j for j, (t, r) in enumerate(seq) if r == 0x11), None)
            if k is None:
                continue
            tail = [(t, r) for t, r in seq[k:] if isinstance(r, int) and r < 0x10000]
            if len(tail) < 16 or len({t for t, _ in tail}) > 4 or len(tail) < len(seq[k:]) // 2:
                continue
            cmd = seq[k][0]
            delay = seq[k + 1][0] if k + 1 < len(seq) and seq[k + 1][0] != cmd else None
            steps = []
            for t, r in tail:
                role = "cmd" if t == cmd else "delay" if t == delay else "data"
                if role == "data" and steps and steps[-1][0] == "data":
                    steps[-1][1].append(r)
                elif role == "data":
                    steps.append(("data", [r]))
                else:
                    steps.append((role, r))
            out.append({"func": f, "cmd_fn": cmd, "delay_fn": delay, "steps": steps})
        return out


def analyse(path, base=None, offset=0):
    b = boardchips.load(path, base, offset)
    b.tables = b.find_tables()
    pins = b.report()["pins"]
    io = IO(b)
    return {"display": io.display_table(), "init": io.init_routines(), "pins": pins}


def inputs(pins):
    out = []
    for pn, d in sorted(pins.items()):
        modes = sorted({c["mode"] + ("" if c["pull"] in ("none", "?") else " " + c["pull"])
                        for c in d["cfg"] if c["mode"].startswith("in")})
        if modes:
            out.append((pn, modes))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("image")
    ap.add_argument("--base", type=lambda s: int(s, 0))
    ap.add_argument("--offset", type=lambda s: int(s, 0), default=0)
    a = ap.parse_args()
    r = analyse(a.image, a.base, a.offset)
    for e in r["display"]:
        print("display 0x%08x type %d %-20s spi=%s fast=%s cs=%s dc=%s bus=%s id=%s" % (
            e["at"], e["type"], repr(e["name"]), e["is_spi"], e["fast"], e["cs"], e["dc"],
            e["spi"] and e["spi"]["periph"], [hex(x) for x in e["id"]]))
        for t in e["tables"]:
            print("  table 0x%08x, %d pairs: %s" % (t["at"], len(t["pairs"]), " ".join(
                "%x:%x" % p for p in t["pairs"][:12])))
    for s in r["init"]:
        print("start-up routine 0x%08x (command fn 0x%08x, delay fn %s):" % (
            s["func"], s["cmd_fn"], s["delay_fn"] and "0x%08x" % s["delay_fn"]))
        print("  " + " | ".join("%s %s" % (k, " ".join("%#x" % x for x in v) if isinstance(v, list)
                                           else "%#x" % v) for k, v in s["steps"]))
    for pn, modes in inputs(r["pins"]):
        print("input %-5s %s" % (pn, "; ".join(modes)))


if __name__ == "__main__":
    main()

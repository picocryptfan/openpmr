#!/usr/bin/env python3
"""rfswitch: the band and filter switching an STM32H7 firmware image does, read statically.

  rfswitch.py IMAGE [--base ADDR] [--offset N] [--objects ADDR:COUNT] [--func ADDR ...]
              [--callers ADDR ...] [--json OUT]

Built on tools/boardchips (and through it tools/pinmap): same loading, disassembly and
constant propagation.  It adds a record of every compare against a constant, then reports:

- tables: frequency tables, entries of 8 bytes (a 32-bit frequency in whole kHz rising
  from entry to entry, a 16-bit field under 256, a 16-bit field), that a literal pool points at, with the functions
  holding those pools;
- chains: functions that compare one register against three or more rising frequency
  constants in whole kHz (or one below) (a filter table the compiler folded into code), each edge given as the
  first frequency above the bank (a compare followed by an unsigned "lower or same"
  branch counts as constant + 1);
- expander writes: calls whose first argument is one of the cached expander objects
  (--objects ADDR:COUNT, or by the stock version: --stock V3.7.2|V3.7.7, or the version string found in
  the image; the eight objects 4 bytes apart, tools/stockaddrs.py; none of these given stops), by
  callee, expander, second and third argument;
- per function (--func): its GPIO writes (HAL calls and BSRR or ODR stores), its expander
  writes and the functions it calls; --callers lists the call sites of a function.
"""
import argparse
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "boardchips"))
sys.path.insert(0, os.path.join(HERE, ".."))
import boardchips  # noqa: E402
import pinmap  # noqa: E402
import stockaddrs  # noqa: E402

CMP = pinmap.A.ARM_INS_CMP
FMIN, FMAX = 1000000, 3000000000
LE = {"ls", "hi"}               # unsigned compares that mean "<= constant"
LT = {"lo", "hs", "cc", "cs"}


def num(s):
    return int(s, 0)


class RF(boardchips.Board):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.cmps = []

    def step(self, st, ins, f):
        if ins.id == CMP and len(ins.operands) == 2 and ins.operands[0].type == pinmap.A.ARM_OP_REG:
            x = self.opval(st, ins, ins.operands[1])
            if isinstance(x, int) and FMIN <= x < FMAX and (x % 1000 in (0, 999)):
                self.cmps.append((ins.address, f, self.rn(ins, ins.operands[0].reg), x,
                                  self.branch_after(ins)))
        return super().step(st, ins, f)

    def branch_after(self, ins):
        a = ins.address + ins.size
        for _ in range(3):
            n = self.ins.get(a)
            if n is None:
                return None
            m = n.mnemonic
            if m.startswith("b") and len(m) in (3, 5) and m[1:3] in LE | LT:
                return m[1:3]
            if m.startswith("it"):
                return n.op_str.strip()[:2]
            a += n.size
        return None

    # ---- frequency tables in data
    def tables(self, min_len=4):
        out, a = [], self.base
        img = self.img
        while a + 8 <= self.end:
            o = a - self.base
            ent = []
            while o + 8 <= len(img):
                fq, h0, h1 = struct.unpack_from("<IHH", img, o)
                if not (FMIN <= fq < FMAX) or fq % 1000 or h0 > 0xFF or (ent and fq <= ent[-1][0]):
                    break
                ent.append((fq, h0, h1))
                o += 8
            refs = self.refs(a) if len(ent) >= min_len and len({e[1] for e in ent}) > 1 else []
            if refs:
                out.append({"addr": a, "entries": ent, "refs": refs})
                a += 8 * len(ent)
            else:
                a += 4
        return out

    def refs(self, t):
        pat, res, i = struct.pack("<I", t), [], self.img.find(struct.pack("<I", t))
        while i >= 0:
            s = self.base + i
            if s < self.code_end and i % 4 == 0:
                res.append({"pool": s, "func": self.func_of(s)})
            i = self.img.find(pat, i + 1)
        return res

    # ---- compare chains folded into code
    def chains(self, min_len=3):
        by = {}
        for a, f, r, x, br in sorted(self.cmps):
            edge = x + 1 if br in LE else x
            by.setdefault(f, []).append((a, r, edge, x, br))
        out = []
        for f, cs in by.items():
            run = [cs[0]]
            for c in cs[1:] + [None]:
                if c is not None and c[1] == run[-1][1] and c[2] > run[-1][2] and c[0] - run[-1][0] < 24:
                    run.append(c)
                    continue
                if len(run) >= min_len:
                    out.append({"func": f, "reg": run[0][1], "sites": [r[0] for r in run],
                                "edges": [r[2] for r in run]})
                if c is not None:
                    run = [c]
        return sorted(out, key=lambda c: c["sites"][0])

    # ---- expander writes
    def expander_calls(self, obj, count):
        out = []
        for c in self.callrec:
            r0 = c["r"][0]
            if isinstance(r0, int) and obj <= r0 < obj + 4 * count and (r0 - obj) % 4 == 0:
                out.append({"to": c["to"], "exp": (r0 - obj) // 4, "a1": c["r"][1], "a2": c["r"][2],
                            "func": c["func"], "site": c["site"]})
        return out

    # ---- per function
    def gpio_writes(self, f):
        out = []
        for e in self.events:
            if e["func"] != f:
                continue
            if e["kind"] == "write" and e.get("pin") is not None:
                out.append((e["site"], e["port"], pins(e["pin"]), e.get("level")))
            elif e["kind"] == "reg" and e["reg"] == 0x18 and e["set"] is not None:
                if e["set"] & 0xFFFF:
                    out.append((e["site"], e["port"], pins(e["set"] & 0xFFFF), 1))
                if e["set"] >> 16:
                    out.append((e["site"], e["port"], pins(e["set"] >> 16), 0))
            elif e["kind"] == "reg" and e["reg"] == 0x14:
                out.append((e["site"], e["port"], "ODR set %s clr %s" % (e["set"], e["clr"]), None))
        return sorted(out)

    def callees(self, f):
        return sorted({(c["site"], c["to"]) for c in self.callrec if c["func"] == f})

    def callers(self, t):
        return sorted((s, self.func_of(s)) for s in self.calls.get(t, []))


def pins(m):
    return [k for k in range(16) if m >> k & 1]


def load(path, base=None, offset=0):
    d = open(path, "rb").read()
    if d[:4] == b"\x7fELF":
        img, b, ce, syms = pinmap.parse_elf(d)
        return RF(img, b, ce, syms).scan()
    if base is None:
        sys.exit("a raw image needs --base")
    return RF(d[offset:].rstrip(b"\xff"), base).scan()


def mhz(f):
    return ("%.3f" % (f / 1e6)).rstrip("0").rstrip(".")


def objects(a, data):
    """The expander objects (address, count): --objects, else the stock version's from the table."""
    if a.objects:
        return tuple(num(x) for x in a.objects.split(":"))
    ver = a.stock or stockaddrs.find_version(data)
    if ver is None:
        sys.exit("no stock version string found in the image: name one with --stock (%s) or give "
                 "--objects ADDR:COUNT" % stockaddrs.versions())
    try:
        return stockaddrs.pick(ver, "exp")["exp"], 8
    except ValueError as e:
        sys.exit(str(e))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("image")
    ap.add_argument("--base", type=num)
    ap.add_argument("--offset", type=num, default=0)
    ap.add_argument("--objects", help="ADDR:COUNT, the expander objects")
    ap.add_argument("--stock", help="the stock version whose expander objects to read (%s); "
                    "default: the version string found in the image" % stockaddrs.versions())
    ap.add_argument("--func", type=num, nargs="*", default=[])
    ap.add_argument("--callers", type=num, nargs="*", default=[])
    ap.add_argument("--json")
    a = ap.parse_args()
    b = load(a.image, a.base, a.offset)
    obj, cnt = objects(a, open(a.image, "rb").read())
    tabs, chs, ex = b.tables(), b.chains(), b.expander_calls(obj, cnt)
    for t in tabs:
        print("table 0x%08x, %d entries, used by %s" % (t["addr"], len(t["entries"]), " ".join(
            "0x%08x" % r["func"] for r in t["refs"] if r["func"]) or "-"))
        print("  " + "  ".join("<%s:%d,%#x" % (mhz(f), h0, h1) for f, h0, h1 in t["entries"]))
    for c in chs:
        print("chain in 0x%08x on %s: edges %s MHz" % (c["func"], c["reg"], " ".join(mhz(e) for e in c["edges"])))
    agg = {}
    for e in ex:
        agg.setdefault((e["to"], e["exp"], e["a1"], e["a2"]), set()).add(e["func"])
    print("%d expander calls, %d distinct" % (len(ex), len(agg)))
    for (to, k, a1, a2), fs in sorted(agg.items(), key=lambda kv: (kv[0][1], kv[0][0], str(kv[0][2]))):
        print("  exp %d via 0x%08x (%s, %s) from %s" % (k, to, a1, a2, " ".join("0x%08x" % f for f in sorted(fs))))
    for f in a.func:
        f = b.func_of(f)
        print("func 0x%08x" % f)
        for s, p, ps, lv in b.gpio_writes(f):
            print("  0x%08x gpio %s %s -> %s" % (s, p, ps, lv))
        for e in ex:
            if e["func"] == f:
                print("  0x%08x exp %d via 0x%08x (%s, %s)" % (e["site"], e["exp"], e["to"], e["a1"], e["a2"]))
        print("  calls " + " ".join("0x%08x" % t for s, t in b.callees(f) if t is not None))
    for t in a.callers:
        print("callers of 0x%08x: %s" % (t, " ".join("0x%08x" % f for s, f in b.callers(t) if f)))
    if a.json:
        with open(a.json, "w") as fh:
            json.dump({"tables": tabs, "chains": chs, "expander": ex}, fh, indent=0, default=str)


if __name__ == "__main__":
    main()

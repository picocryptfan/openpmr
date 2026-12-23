#!/usr/bin/env python3
"""PEEK's refusal lists, checked in the built image: tools/check-pmr171-layout.sh runs this on a development image.

The image's own list (dpk_no_all: address and length, up to the entry of length 0, as PEEK walks it) is read from the
ELF, and its statics with their types from the debug information, so a renamed or moved static (LTO) is followed. tools/devpeek-secrets.txt says what must be refused:
the types, the statics that are plain bytes, and the files where every buffer is refused or named with a reason.

Usage: devpeek-secrets.py ELF [--names FILE] [--list]     (--list: every static in RAM with its file and type)
Exit 0: all refused. 1: something isn't, each on a line. 2: the image or the names can't be read.
"""
import argparse
import os
import re
import struct
import subprocess
import sys

RAM = ((0x20000000, 0x20020000), (0x24000000, 0x24080000), (0x30000000, 0x30048000), (0x38000000, 0x38010000))
BUF_MIN = 16   # bytes: a static of bytes or characters this long, in a "file" of the names, is refused or open


def in_ram(a):
    return any(lo <= a < hi for lo, hi in RAM)


class Elf:
    """A 32-bit little-endian ELF: its sections' bytes and its data symbols."""

    def __init__(self, path):
        self.b = b = open(path, "rb").read()
        if b[:6] != b"\x7fELF\x01\x01":
            raise ValueError("not a 32-bit little-endian ELF")
        shoff, = struct.unpack_from("<I", b, 32)
        size, n, _ = struct.unpack_from("<HHH", b, 46)
        self.sec = [struct.unpack_from("<10I", b, shoff + i * size) for i in range(n)]
        self.syms = []   # address, size, name
        self.no = None   # dpk_no_all's address: the linker script's, without a type
        for s in self.sec:
            if s[1] != 2:   # SYMTAB
                continue
            names = self.sec[s[6]][4]
            for o in range(s[4], s[4] + s[5], 16):
                nm, at, sz, info, _, _ = struct.unpack_from("<IIIBBH", b, o)
                name = b[names + nm:b.index(b"\0", names + nm)].decode("latin-1")
                if name == "dpk_no_all":
                    self.no = at
                elif info & 15 == 1:   # OBJECT
                    self.syms.append((at, sz, name))

    def at(self, a, n):
        for s in self.sec:
            if s[1] == 1 and s[2] & 2 and s[3] <= a and a + n <= s[3] + s[5]:   # PROGBITS, ALLOC
                return self.b[s[4] + a - s[3]:s[4] + a - s[3] + n]
        raise ValueError("no bytes in the image at 0x%08x" % a)

    def refused(self):
        """(address, length) of every entry of the list, as many as the image has DPK_NOs"""
        if self.no is None:
            raise ValueError("no dpk_no_all in the image")
        r, a = [], self.no
        while True:
            p, m = struct.unpack("<II", self.at(a, 8))
            if not m:
                break
            r.append((p, m))
            a += 8
        n = sum(name.startswith("dpk_no_") and not name.startswith("dpk_no_end") for _, _, name in self.syms)
        if n != len(r):
            raise ValueError("%d DPK_NO in the image, %d in the list PEEK walks" % (n, len(r)))
        return r


DIE = re.compile(r"\s*<([0-9a-f]+)><([0-9a-f]+)>: Abbrev Number: \d+ \(DW_TAG_(\w+)\)")
ATT = re.compile(r"\s*<[0-9a-f]+>\s+DW_AT_(name|type|abstract_origin|specification|location|byte_size|upper_bound|count)\s*: (.*)")
REF = re.compile(r"<0x([0-9a-f]+)>")
KEEP = {"compile_unit", "variable", "member", "typedef", "const_type", "volatile_type", "array_type", "subrange_type",
        "structure_type", "union_type", "base_type", "enumeration_type", "pointer_type", "restrict_type", "atomic_type"}


class Types:
    """The statics of the debug information: address, name, file, type."""

    def __init__(self, path):
        self.die = {}      # offset: [tag, attributes, children, file]
        stack, cur, unit = [], None, None
        p = subprocess.Popen(["arm-none-eabi-readelf", "--debug-dump=info", path], stdout=subprocess.PIPE,
                             stderr=subprocess.DEVNULL, text=True, errors="replace")
        for line in p.stdout:
            m = DIE.match(line)
            if m:
                depth, off, tag = int(m[1], 16), int(m[2], 16), m[3]
                cur = [tag, {}, [], unit]
                if tag == "compile_unit":
                    unit = cur
                    cur[3] = cur
                del stack[depth:]
                if tag in KEEP:
                    self.die[off] = cur
                    if stack and stack[-1]:
                        stack[-1][2].append(cur)
                stack += [None] * (depth - len(stack)) + [cur]
                continue
            m = ATT.match(line)
            if m and cur is not None:
                cur[1].setdefault(m[1], m[2].strip())
        if p.wait():
            raise ValueError("arm-none-eabi-readelf failed")

    def text(self, d, k="name"):
        v = d[1].get(k, "")
        return v.rsplit("): ", 1)[1] if v.startswith("(indirect") and "): " in v else v

    def ref(self, d, k):
        m = REF.match(d[1].get(k, ""))
        return self.die.get(int(m[1], 16)) if m else None

    def first(self, d):
        """The declaration a late (LTO) entry points back to"""
        for _ in range(8):
            o = self.ref(d, "abstract_origin") or self.ref(d, "specification")
            if not o:
                break
            d = o
        return d

    def statics(self):
        """address: (name, file, type)"""
        r = {}
        for d in self.die.values():
            if d[0] != "variable":
                continue
            m = re.search(r"\(DW_OP_addr: ([0-9a-f]+)\)$", d[1].get("location", ""))
            if m:
                o = self.first(d)
                t = self.ref(d, "type") or self.ref(o, "type")
                r[int(m[1], 16)] = (self.text(o), os.path.basename(self.text(o[3])), t)
        return r

    def holds(self, t, seen=None):
        """Every type name inside a type, itself first; not through a pointer"""
        seen = set() if seen is None else seen
        if t is None or id(t) in seen or t[0] == "pointer_type":
            return []
        seen.add(id(t))
        r = [self.text(t)] if t[0] in ("typedef", "structure_type", "union_type") and self.text(t) else []
        r += self.holds(self.ref(t, "type"), seen)
        for c in t[2]:
            if c[0] == "member":
                r += self.holds(self.ref(c, "type"), seen)
        return r

    def name(self, t):
        """The type as C writes it, near enough to read"""
        if t is None:
            return "void"
        if t[0] == "pointer_type":
            return self.name(self.ref(t, "type")) + "*"
        if t[0] == "array_type":
            n = "".join("[%s]" % self.count(c) for c in t[2] if c[0] == "subrange_type")
            return self.name(self.ref(t, "type")) + n
        if t[0] in ("const_type", "volatile_type", "atomic_type", "restrict_type"):
            return self.name(self.ref(t, "type"))
        kind = {"structure_type": "struct ", "union_type": "union ", "enumeration_type": "enum "}.get(t[0], "")
        return kind + (self.text(t) or "{}")

    def count(self, c):
        v = c[1].get("count") or c[1].get("upper_bound", "")
        return "?" if not v.isdigit() else v if "count" in c[1] else str(int(v) + 1)

    def is_bytes(self, t):
        """An array (or arrays of arrays) of 1-byte numbers or characters"""
        arr = False
        while t is not None and t[0] in ("array_type", "typedef", "const_type", "volatile_type"):
            arr = arr or t[0] == "array_type"
            t = self.ref(t, "type")
        return arr and t is not None and t[0] == "base_type" and t[1].get("byte_size", "") == "1"


def names(path):
    """The names file: {"type": [name], "static": [(file, name)], "file": [name], "open": {(file, name): reason}}"""
    r = {"type": [], "static": [], "file": [], "open": {}}
    for i, line in enumerate(open(path), 1):
        w = line.split("#")[0].split(None, 3)
        if not w:
            continue
        if w[0] in ("type", "file") and len(w) == 2:
            r[w[0]].append(w[1])
        elif w[0] == "static" and len(w) == 3:
            r["static"].append((w[1], w[2]))
        elif w[0] == "open" and len(w) == 4:
            r["open"][w[1], w[2]] = w[3].strip()
        else:
            raise ValueError("%s line %d: %s" % (os.path.basename(path), i, line.strip()))
    return r


def check(elf, types, want):
    """(what is wrong, the refused statics' count)"""
    no, bad = elf.refused(), []
    st = types.statics()
    size = {a: n for a, n, _ in elf.syms}

    def whole(a, n):
        return any(p <= a and a + n <= p + m for p, m in no)

    for p, m in no:
        if size.get(p) != m:
            bad.append("the list's 0x%08x, %d bytes is no whole static" % (p, m))
    found, by_type, ok = {}, set(), 0
    for a, (name, unit, t) in sorted(st.items()):
        if not in_ram(a):
            continue
        n = size.get(a)
        if n is None:
            bad.append("%s in %s: no size in the symbol table" % (name, unit))
            continue
        found.setdefault((unit, name), []).append((a, n))
        inside = [x for x in types.holds(t) if x in want["type"]]
        by_type.update(inside)
        if whole(a, n):
            ok += 1
        elif (unit, name) in want["open"]:
            pass
        elif inside:
            bad.append("%s in %s (%s, %d bytes) holds %s and can be read" % (name, unit, types.name(t), n, inside[0]))
        elif unit in want["file"] and n >= BUF_MIN and types.is_bytes(t) and (unit, name) not in want["static"]:
            bad.append("%s in %s (%s) can be read: refuse it, or name it open with the reason" % (name, unit, types.name(t)))
    for k in want["static"]:
        if k not in found:
            bad.append("%s in %s: not in the image" % (k[1], k[0]))
        for a, n in found.get(k, []):
            if not whole(a, n):
                bad.append("%s in %s (%d bytes) can be read" % (k[1], k[0], n))
    for k in want["open"]:
        if k not in found:
            bad.append("open %s in %s: not in the image" % (k[1], k[0]))
    for x in want["type"]:
        if x not in by_type:
            bad.append("type %s: no static of it in the image" % x)
    units = {os.path.basename(types.text(d)) for d in types.die.values() if d[0] == "compile_unit"}
    bad += ["file %s: not in the image" % u for u in want["file"] if u not in units]
    return bad, ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("--names", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "devpeek-secrets.txt"))
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    try:
        elf, types = Elf(a.elf), Types(a.elf)
        if a.list:
            st = types.statics()
            for at, n, sym in sorted(elf.syms):
                if in_ram(at):
                    name, unit, t = st.get(at, (sym, "?", None))
                    print("%08x %6d %-28s %-28s %s" % (at, n, unit, name, types.name(t) if t else "?"))
            return 0
        bad, ok = check(elf, types, names(a.names))
    except (OSError, ValueError, struct.error) as e:
        print("devpeek-secrets: %s" % e)
        return 2
    for x in bad:
        print("devpeek-secrets: %s" % x)
    if not bad:
        print("devpeek-secrets: ok, %d statics refused" % ok)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

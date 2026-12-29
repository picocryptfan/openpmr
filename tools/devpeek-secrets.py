#!/usr/bin/env python3
"""PEEK's refusal lists, checked in the built image: tools/check-pmr171-layout.sh runs this on a development image.

The image's own list (dpk_no_all: address and length, up to the entry of length 0, as PEEK walks it) is read from the
ELF, and its statics with their types from the debug information, so a renamed or moved static (LTO) is followed.
tools/devpeek-secrets.txt says what must be refused: the types; and, in each file that handles secrets, every static but
those it names as open, with a reason, so a new or renamed one fails whatever its type or size. A source file that
includes a key or cipher header, itself or through another header, must be in that list too: the sources are found by the
debug information and read, so the tree the image was built from must still be there. A source file of ours with any
variable in RAM must be in the list, as one that handles secrets or one that was read and doesn't.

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
INCLUDE = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*[<"]([^>"\n]+)[>"]', re.M)
SUFFIX = re.compile(r"(\.lto_priv|\.\d+)+$")   # what the compiler and LTO add to a name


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
ATT = re.compile(r"\s*<[0-9a-f]+>\s+DW_AT_(name|type|abstract_origin|specification|location|comp_dir|upper_bound|count)\s*: (.*)")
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

    def units(self):
        """(directory, source) of every compiled file"""
        return [(self.text(d, "comp_dir"), self.text(d)) for d in self.die.values() if d[0] == "compile_unit"]


def included(path):
    with open(path, "rb") as f:
        return {os.path.basename(x.decode("latin-1")) for x in INCLUDE.findall(f.read())}


def key_users(units, headers):
    """({source: a header by which it includes one of the headers}, what is wrong), by the headers' file names. The
    toolchain's own units, whose directory isn't on this computer, are left out."""
    src = sorted({os.path.normpath(os.path.join(d, n)) for d, n in units if os.path.isdir(d) and not n.startswith("<")})
    if not src:
        return {}, ["no source of the image is on this computer: who includes the key headers can't be checked"]
    if os.path.commonpath([os.path.dirname(p) for p in src]).count(os.sep) < 2:
        return {}, ["the image's sources aren't in one tree: who includes the key headers can't be checked"]
    bad = ["%s: its source isn't there, so what it includes can't be checked" % p for p in src if not os.path.isfile(p)]
    base = os.path.commonpath([os.path.dirname(p) for p in src])
    inc = {}   # header's file name: what it includes, over every header of that name
    for top in {os.path.relpath(p, base).split(os.sep)[0] if os.path.dirname(p) != base else "." for p in src}:
        for at, dirs, files in os.walk(os.path.join(base, top)):
            dirs[:] = [d for d in dirs if d not in ("test", "build", ".git")]
            for f in files:
                if f.endswith(".h") and os.path.isfile(os.path.join(at, f)):
                    inc.setdefault(f, set()).update(included(os.path.join(at, f)))
    bad += ["header %s: not in the sources" % h for h in headers if h not in inc]
    reach, more = set(headers), True
    while more:
        new = {h for h, i in inc.items() if h not in reach and i & reach}
        reach |= new
        more = bool(new)
    r = {}
    for p in src:
        if os.path.isfile(p):
            by = included(p) & reach
            if by:
                r[os.path.basename(p)] = min(by)
    return r, bad


def names(path):
    """The names file, its lines as it says at its top"""
    r = {"type": [], "static": [], "header": [], "file": {}, "uses": {}, "plain": {}, "open": {}, "nodebug": {}}

    def count(w):
        """NAME[*N],NAME[*N]...: (name, how many)"""
        for x in w.split(","):
            name, _, n = x.partition("*")
            if not name or (_ and not (n.isdigit() and int(n) > 1)):
                raise ValueError(x)
            yield name, int(n or 1)

    def put(d, k, v):
        if k in d:
            raise ValueError("twice")
        d[k] = v

    for i, line in enumerate(open(path), 1):
        w = line.split("#")[0].split()
        if not w:
            continue
        try:
            if w[0] in ("type", "header") and len(w) == 2:
                r[w[0]].append(w[1])
            elif w[0] in ("file", "uses") and len(w) > 2:
                if w[1] in r["file"] or w[1] in r["uses"]:
                    raise ValueError("twice")
                r[w[0]][w[1]] = " ".join(w[2:])
            elif w[0] == "plain" and len(w) > 2:
                for name in w[1].split(","):
                    put(r["plain"], name, " ".join(w[2:]))
            elif w[0] == "static" and len(w) == 3:
                r["static"].append((w[1], w[2]))
            elif w[0] == "open" and len(w) > 3:
                for name, n in count(w[2]):
                    put(r["open"], (w[1], name), n)
            elif w[0] == "nodebug" and len(w) > 2:
                for name, n in count(w[1]):
                    put(r["nodebug"], name, n)
            else:
                raise ValueError("?")
        except ValueError:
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
    found, by_type, ok, seen = {}, set(), 0, {}   # seen: how many of an open name can be read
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
            continue
        is_open = (unit, name) in want["open"]
        if is_open:
            seen[unit, name] = seen.get((unit, name), 0) + 1
        if inside:   # an open name's too: the reason was for what it held before
            bad.append("%s in %s (%s, %d bytes) holds %s and can be read" % (name, unit, types.name(t), n, inside[0]))
        elif not is_open and unit in want["file"] and (unit, name) not in want["static"]:
            bad.append("%s in %s (%s, %d bytes) can be read: refuse it, or name it open with the reason"
                       % (name, unit, types.name(t), n))
    for k in want["static"]:
        if k not in found:
            bad.append("%s in %s: not in the image" % (k[1], k[0]))
        for a, n in found.get(k, []):
            if not whole(a, n):
                bad.append("%s in %s (%d bytes) can be read" % (k[1], k[0], n))
    for k, n in want["open"].items():
        if k not in found:
            bad.append("open %s in %s: not in the image" % (k[1], k[0]))
        elif seen.get(k, 0) != n:
            bad.append("open %s in %s: %d can be read, the names file says %d" % (k[1], k[0], seen.get(k, 0), n))
    plain = {}   # a static the debug information doesn't know: its file and type can't be looked up
    for a, n, name in elf.syms:
        if n and in_ram(a) and a not in st and not whole(a, n):
            name = SUFFIX.sub("", name)
            plain[name] = plain.get(name, 0) + 1
    for name in sorted(plain.keys() | want["nodebug"].keys()):
        n, m = plain.get(name, 0), want["nodebug"].get(name, 0)
        if n != m:
            bad.append("%s: %d with no debug information can be read, the names file says %d" % (name, n, m))
    for x in want["type"]:
        if x not in by_type:
            bad.append("type %s: no static of it in the image" % x)
    units = types.units()
    have = {os.path.basename(n) for _, n in units}
    bad += ["file %s: not in the image" % u for u in list(want["file"]) + list(want["uses"]) if u not in have]
    ours = {os.path.basename(n) for d, n in units if os.path.isfile(os.path.join(d, n))}   # not the toolchain's
    for u in sorted({unit for unit, _ in found} & ours):
        if all(u not in want[k] for k in ("file", "uses", "plain")):
            bad.append("%s has variables in RAM and isn't in the names file: read it, then a file or a plain line" % u)
    bad += ["plain %s: not in the image" % u for u in want["plain"] if u not in have]
    bad += ["plain %s: it has a file or uses line too" % u for u in want["plain"] if u in want["file"] or u in want["uses"]]
    users, wrong = key_users(units, want["header"]) if want["header"] else ({}, [])
    bad += wrong
    for u, h in sorted(users.items()):
        if u not in want["file"] and u not in want["uses"]:
            bad.append("%s includes %s, a key or cipher header or one that leads to it, and isn't in the names file" % (u, h))
    bad += ["uses %s: it includes no key or cipher header" % u for u in want["uses"] if u in have and u not in users]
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

"""Packs the two big fonts (28 and 53 px) of pmr171_font_tables.c without loss, for the radio's flash.

Reads their plain tables (two pixels a byte, built only with P171_FONT_RAW) from
uhsdr/mchf-eclipse/drivers/pmr171/pmr171_font_tables.c, the source, and writes pmr171_font_big.c beside it:
each glyph as a bit string, and the code tables both fonts share. pmr171_font.c unpacks a glyph a row at a time.

A glyph's bits, first bit highest in its byte, each glyph from a byte of its own:
  each row but the first: 1 bit, 1 = the row above again
  else pixels from the left until the row is full: the alpha (0-15) in the code for what is left of it (the row's
  start, a run of 0, a run of 15, another alpha) and what is above it (0, 1-14, 15; the first row: 0);
  after a 0 or a 15 its run in that alpha's own code: pixels less 1, or END, to the row's end
Each font's data ends in 2 spare bytes, for the reader looks 12 bits ahead.
Codes are canonical Huffman: p171_pack_count[code][n] symbols of n + 1 bits, in the order of p171_pack_sym;
p171_pack_fast[code][the next 4 bits] is the same for codes of up to 4 bits: (bits - 1) << 6 | symbol, 0xFF for a longer one.

Run: python3 -I tools/fonts/pack_big_fonts.py [--check]   (--check: writes nothing, fails if the file is out of date)
"""
import collections
import heapq
import pathlib
import re
import sys

DIR = pathlib.Path(__file__).resolve().parents[2] / "uhsdr" / "mchf-eclipse" / "drivers" / "pmr171"
FONTS = ("p171_font_28b", "p171_font_53b")
START, ZERO, FULL, MID = 0, 1, 2, 3        # what is left of a pixel; the code is 3 * left + above
RUN0, RUN15, CODES = 12, 13, 14
END, MAX_LEN, MAX_W = 63, 12, 32


def numbers(text):
    return [int(v, 0) for v in re.findall(r"0x[0-9A-Fa-f]+|-?\d+", re.sub(r"/\*.*?\*/", "", text))]


def read_font(src, name):
    """(the struct's fields before the pointers, its symbols, [(x, y, w, h, label, rows)])"""
    def body(what):
        m = re.search(r"\b%s_%s\[\d+\][^={]*=\s*\{(.*?)\n?\};" % (name, what), src, re.S)
        if not m:
            sys.exit(f"{name}_{what} not found")
        return m[1]
    data, glyphs = numbers(body("data")), []
    for line in body("glyph").strip().split("\n"):
        x, y, w, h, off = numbers(line)
        px = [(data[off + (k >> 1)] >> (0 if k & 1 else 4)) & 15 for k in range(w * h)]
        glyphs.append((x, y, w, h, line[line.index("/*"):], [px[r * w:r * w + w] for r in range(h)]))
    head = re.search(r"const p171_font_t %s_raw = \{ ([\d, ]+), %s_extra" % (name, name), src)
    if not head:
        sys.exit(f"{name}_raw not found")
    return numbers(head[1]), numbers(body("extra")), glyphs


def tokens(rows, w):
    """[(code or None for a plain bit, symbol)]"""
    out, prev = [], [0] * w
    for i, row in enumerate(rows):
        if i:
            out.append((None, int(row == prev)))
            if row == prev:
                continue
        c, left = 0, START
        while c < w:
            v, above = row[c], 0 if prev[c] == 0 else 2 if prev[c] == 15 else 1
            out.append((3 * left + above, v))
            n = 1
            if v in (0, 15):
                while c + n < w and row[c + n] == v:
                    n += 1
                out.append((RUN15 if v else RUN0, n - 1 if c + n < w else END))
            left = ZERO if v == 0 else FULL if v == 15 else MID
            c += n
        prev = row
    return out


def lengths(count):
    """Huffman code lengths; ties by symbol, so the output never depends on the order of a dict"""
    if len(count) < 2:
        return {s: 1 for s in count}
    heap = [(n, s, (s,)) for s, n in sorted(count.items())]
    heapq.heapify(heap)
    length = collections.Counter()
    while len(heap) > 1:
        a, b = heapq.heappop(heap), heapq.heappop(heap)
        for s in a[2] + b[2]:
            length[s] += 1
        heapq.heappush(heap, (a[0] + b[0], min(a[1], b[1]), a[2] + b[2]))
    return length


def make_codes(streams):
    """(count[code][n], first symbol's place in sym[code], sym, {(code, symbol): bits})"""
    count = [collections.Counter() for _ in range(CODES)]
    for code, s in (t for st in streams for t in st):
        if code is not None:
            count[code][s] += 1
    table, at, syms, bits = [], [], [], {}
    for k in range(CODES):
        length = lengths(count[k])
        if length and max(length.values()) > MAX_LEN:
            sys.exit(f"code {k}: longer than {MAX_LEN} bits")
        order = sorted(length, key=lambda s: (length[s], s))
        table.append([sum(1 for s in order if length[s] == n) for n in range(1, MAX_LEN + 1)])
        at.append(len(syms))
        syms += order
        value, last = 0, 0
        for s in order:
            value <<= length[s] - last
            last = length[s]
            bits[k, s] = format(value, f"0{last}b")
            value += 1
    if max(at) > 255:
        sys.exit("the codes' places are 8-bit")
    return table, at, syms, bits


def fast_table(bits):
    out = []
    for k in range(CODES):
        row = [0xFF] * 16
        for (code, s), b in bits.items():
            if code == k and len(b) <= 4:
                for v in range(int(b, 2) << (4 - len(b)), (int(b, 2) + 1) << (4 - len(b))):
                    row[v] = (len(b) - 1) << 6 | s   # END in 4 bits makes 0xFF too: read the longer way
        out += row
    return out


def c_bytes(values, per=16):
    return ["    " + ",".join(f"0x{v:02X}" for v in values[i:i + per]) + "," for i in range(0, len(values), per)]


def generate(src):
    fonts = [(n,) + read_font(src, n) for n in FONTS]
    if max(g[2] for f in fonts for g in f[3]) > MAX_W:
        sys.exit(f"a glyph is wider than {MAX_W}")
    streams = {n: [tokens(g[5], g[2]) for g in glyphs] for n, _, _, glyphs in fonts}
    table, at, syms, bits = make_codes([s for n in FONTS for s in streams[n]])
    c = ["/* Generated by tools/fonts/pack_big_fonts.py from pmr171_font_tables.c: do not edit. */"]
    c += src.split("\n")[1:3]
    c += ["", '#include "pmr171_font_tables.h"', "",
          "/* the 28 and 53 px glyphs packed without loss; the format: tools/fonts/pack_big_fonts.py */",
          "const uint8_t p171_pack_count[P171_PACK_CODES][P171_PACK_BITS] P171_FONT_BANK2 =", "{"]
    c += ["    { " + ", ".join(map(str, r)) + " }," for r in table]
    c += ["};", f"const uint8_t p171_pack_at[P171_PACK_CODES] P171_FONT_BANK2 = {{ {', '.join(map(str, at))} }};",
          "const uint8_t p171_pack_fast[P171_PACK_CODES][16] P171_FONT_BANK2 =", "{"]
    c += ["    { " + r.strip().rstrip(",") + " }," for r in c_bytes(fast_table(bits))]
    c += ["};", f"const uint8_t p171_pack_sym[{len(syms)}] P171_FONT_BANK2 =", "{"] + c_bytes(syms) + ["};", ""]
    for n, head, extra, glyphs in fonts:
        data, off = bytearray(), []
        for s in streams[n]:
            b = "".join(str(v) if k is None else bits[k, v] for k, v in s)
            off.append(len(data))
            data += bytes(int(b[i:i + 8].ljust(8, "0"), 2) for i in range(0, len(b), 8))
        data += bytes(2)   # the reader looks 12 bits ahead
        if len(data) > 0xFFFF:
            sys.exit(f"{n}: past 64 KB, the offsets are 16-bit")
        c += [f"static const uint8_t {n}_data[{len(data)}] P171_FONT_BANK2 =", "{"] + c_bytes(data) + ["};"]
        c += [f"static const p171_glyph_t {n}_glyph[{len(glyphs)}] P171_FONT_BANK2 =", "{"]
        c += [f"    {{ {x}, {y}, {w}, {h}, {o} }},   {label}" for (x, y, w, h, label, _), o in zip(glyphs, off)]
        c += ["};", f"static const uint16_t {n}_extra[{len(extra)}] = {{ {', '.join('0x%04X' % v if v else '0' for v in extra)} }};",
              f"const p171_font_t {n} = {{ {', '.join(map(str, head[:-1]))}, 1, {n}_extra, {n}_glyph, {n}_data }};", ""]
    return "\n".join(c)


def main(argv):
    out = DIR / "pmr171_font_big.c"
    text = generate((DIR / "pmr171_font_tables.c").read_text())
    if argv == ["--check"]:
        ok = out.exists() and out.read_text() == text
        print("pmr171_font_big.c " + ("matches pmr171_font_tables.c" if ok else "is out of date: run tools/fonts/pack_big_fonts.py"))
        return 0 if ok else 1
    if argv:
        sys.exit("usage: pack_big_fonts.py [--check]")
    out.write_text(text)
    sizes = re.findall(r"(\w+)_data\[(\d+)\]", text)
    print("; ".join(f"{n} {v} bytes" for n, v in sizes))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

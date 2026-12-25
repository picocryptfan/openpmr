"""Packs FreeDV 700D's two codebooks (codes0, codes1 of codebooknewamp1.c) without loss, for the radio's flash.

The plain tables, 2 x 512 rows of 20 values with at most 4 decimals, stay in
uhsdr/mchf-eclipse/drivers/freedv/codebooknewamp1.c, the source; the PMR-171 image doesn't build that file. This writes
drivers/pmr171/pmr171_fdv_cb_data.h: each value times 10,000, less what its column's a, b and mid make of the two values
before it in its row (a / 32 of the last, b / 32 of the one before that, plus mid), in Rice code: the difference made
unsigned (0, -1, 1, -2, ...), its part over k bits as so many zero bits and a one, then its low k bits. Row by row, both
books in one run, the first bit the lowest of the first word. pmr171_fdv_cb.c unpacks them when 700D opens.

FDV_CB_SUM is the sum pmr171_fdv_cb.c makes over the unpacked floats' bits: a table that differs is never used.

Run: python3 -I tools/freedv/pack_newamp1.py [--check]   (--check: writes nothing, fails if the file is out of date)
"""
import fractions
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2] / "uhsdr" / "mchf-eclipse" / "drivers"
SRC = ROOT / "freedv" / "codebooknewamp1.c"
OUT = ROOT / "pmr171" / "pmr171_fdv_cb_data.h"
K, M, SCALE = 20, 512, 10000
SHIFT = 5
LONGEST = 32          # bits of one value at most: the radio keeps that many ready


def bits_of(x):
    """The bits of the float a C compiler makes of the double x."""
    return struct.unpack("<I", struct.pack("<f", x))[0]


def read_table(text, name):
    """The table's values as whole ten-thousandths; stops on any value they don't hold exactly."""
    body = re.search(r"static const float %s\[\] = \{(.*?)\};" % name, text, re.S)
    if not body:
        sys.exit("%s: not found" % name)
    words = [w for w in body.group(1).replace("\n", " ").split(",") if w.strip()]
    if len(words) != K * M:
        sys.exit("%s: %d values, not %d" % (name, len(words), K * M))
    out = []
    for w in words:
        w = w.strip()
        if not re.fullmatch(r"-?\d+(\.\d{1,4})?", w):
            sys.exit("%s: %r has more than 4 decimals" % (name, w))
        whole, _, dec = w.lstrip("-").partition(".")
        n = int(whole) * SCALE + int(dec.ljust(4, "0") or 0)
        if w[0] == "-":
            if n == 0:
                sys.exit("%s: a minus zero" % name)
            n = -n
        if abs(n) >= 1 << 24 or bits_of(n / SCALE) != bits_of(float(w)):
            sys.exit("%s: %r doesn't come back" % (name, w))
        out.append(n)
    return out


def solve(x, y):
    """The least-squares weights of x's columns for y, exactly (fractions), so every computer makes the same file."""
    n = len(x[0])
    a = [[fractions.Fraction(sum(r[i] * r[j] for r in x)) for j in range(n)] +
         [fractions.Fraction(sum(r[i] * v for r, v in zip(x, y)))] for i in range(n)]
    for i in range(n):
        a[i] = [v / a[i][i] for v in a[i]]
        for k in range(n):
            if k != i:
                a[k] = [u - a[k][i] * w for u, w in zip(a[k], a[i])]
    return [r[n] for r in a]


def unsigned(d):
    return 2 * d if d >= 0 else -2 * d - 1


def guess(col, row, c):
    mid, a, b, _ = col
    return mid + ((a * (row[c - 1] if c > 0 else 0) + b * (row[c - 2] if c > 1 else 0)) >> SHIFT)


def column(book, c):
    """(mid, a, b, k) for column c: the ones that take the fewest bits."""
    n = min(c, 2)
    w = solve([[r[c - 1 - i] for i in range(n)] + [1] for r in book], [r[c] for r in book])[:n]
    a, b = ([round(v * (1 << SHIFT)) for v in w] + [0, 0])[:2]
    if not all(-128 <= v < 128 for v in (a, b)):
        sys.exit("column %d: a weight over 8 bits" % c)
    left = sorted(r[c] - guess((0, a, b, 0), r, c) for r in book)
    best = None
    for mid in sorted({left[M // 2], sum(left) // M}):
        u = [unsigned(d - mid) for d in left]
        for k in range(1, 24):
            if (max(u) >> k) + 1 + k <= LONGEST:
                bits = sum(v >> k for v in u) + M * (k + 1)
                if best is None or bits < best[0]:
                    best = (bits, (mid, a, b, k))
    if best is None:
        sys.exit("column %d: no code under %d bits" % (c, LONGEST))
    return best[1]


def pack(books):
    """(columns, words): each book's (mid, a, b, k) by column, and the coded words."""
    cols = [[column(b, c) for c in range(K)] for b in books]
    acc = at = have = got = 0
    for book, cs in zip(books, cols):
        for row in book:
            for c, col in enumerate(cs):
                u, k = unsigned(row[c] - guess(col, row, c)), col[3]
                acc |= (1 | (u & (1 << k) - 1) << 1) << at + (u >> k)
                at += (u >> k) + 1 + k
                if have < 32:                            # as the radio reads: 32 bits ready before each value
                    have += 32
                    got += 1
                have -= (u >> k) + 1 + k
    return cols, list(struct.unpack("<%dI" % got, acc.to_bytes(4 * got, "little")))


def unpack(cols, words):
    acc = int.from_bytes(struct.pack("<%dI" % len(words), *words), "little")
    books = []
    for cs in cols:
        book = []
        for _ in range(M):
            row = []
            for c, col in enumerate(cs):
                q = (acc & -acc).bit_length() - 1
                u = q << col[3] | acc >> q + 1 & (1 << col[3]) - 1
                acc >>= q + 1 + col[3]
                row.append(guess(col, row, c) + (-(u + 1) // 2 if u & 1 else u // 2))
            book.append(row)
        books.append(book)
    return books


def rows(values, fmt, per):
    return "".join("    " + " ".join(fmt % v + "," for v in values[i:i + per]) + "\n" for i in range(0, len(values), per))


def make(text):
    tables = [read_table(text, "codes0"), read_table(text, "codes1")]
    total = 0
    for v in tables[0] + tables[1]:
        total = ((total << 1 | total >> 31) & 0xFFFFFFFF) ^ bits_of(v / SCALE)
    out = ["/* Generated by tools/freedv/pack_newamp1.py from drivers/freedv/codebooknewamp1.c (codec2, LGPL 2.1): do not edit.\n"
           " * FreeDV 700D's two codebooks, packed without loss; the generator says how. */\n",
           "#define FDV_CB_SUM 0x%08Xu\n" % total]
    books = [[v[i:i + K] for i in range(0, K * M, K)] for v in tables]
    cols, words = pack(books)
    if unpack(cols, words) != books:
        sys.exit("the books don't come back")
    out.append("static const struct { int32_t mid; int8_t a, b; uint8_t k; } fdv_cb_col[2][%d] = {\n" % K +
               "".join("  {\n%s  },\n" % rows(x, "{ %d, %d, %d, %d }", 5) for x in cols) + "};\n")
    out.append("static const uint32_t fdv_cb_words[%d] FDV_CB_BANK2 = {\n%s};\n" % (len(words), rows(words, "0x%08X", 12)))
    size = 4 * len(words) + 8 * 2 * K
    return "".join(out), size


def main():
    text, size = make(SRC.read_text())
    if "--check" in sys.argv[1:]:
        if not OUT.exists() or OUT.read_text() != text:
            sys.exit("%s is out of date: run tools/freedv/pack_newamp1.py" % OUT.name)
        print("pack_newamp1: up to date, %d B packed of %d" % (size, 8 * K * M))
        return
    OUT.write_text(text)
    print("%s: %d B packed of %d" % (OUT.name, size, 8 * K * M))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""B8: the filter relays, stock against ours, at one frequency, from two run.py records.

    relay-compare.py STOCK_RECORD OURS_RECORD

STOCK_RECORD is a `run.py tune --label F` record taken on the stock firmware, OURS_RECORD a
`run.py diag ELF` record taken on our image at the same frequency (an image with the
pmr171_expanders and pmr171_rfpath_diag symbols, so the record has the "expanders:" and
"band path:" lines). Expanders 3 and 4 are compared field by field: expander 3's bits 2, 3
and 10, its strobe (bit 11) and relay number (bits 12-15); expander 4's pins 15, 7, 8 and
9-12 (docs/test-record.md row B8). Ours are the 16-bit outputs our firmware shadows, pin n
at bit n; the stock's are the half of its cache word that isn't the address byte, which
run.py's tune row decodes (its layout is a guess, flagged when the address byte isn't found).

Exit 0: every field the same. 3: a field differs. 2: a record lacks a line this needs, or
the two frequencies are not the same (the stock's label against our band path's last apply).
Prints field names and bit values only, never whole words.
"""
import re
import sys

FREQ_TOL = 0.01      # the label is the frequency in MHz, "7-1" for 7.1: within 1 % counts as same

STOCK_TUNE = re.compile(r"^tune (\S+): expanders 0-7:")
STOCK_E3 = re.compile(r"^exp 3 \((hi|lo\??)\): bit 2 ([01]), bit 3 ([01]), bit 10 ([01]), "
                      r"strobe 11 ([01]), relay ([0-9]+)$")
STOCK_E4 = re.compile(r"^exp 4 \((hi|lo\??)\): pins 15 7 8 = ([01]) ([01]) ([01]), "
                      r"pins 9-12 = 0x([0-9a-f]+)$")
OURS_EXP = re.compile(r"^expanders: started .*; outputs ((?:[0-7]:0x[0-9a-f]{4} ?){8})$")
OURS_FREQ = re.compile(r"^band path: .* at (-?[0-9]+) Hz$")

FIELDS = ("exp 3 bit 2", "exp 3 bit 3", "exp 3 bit 10", "exp 3 strobe (bit 11)",
          "exp 3 relay (bits 12-15)", "exp 4 pin 15", "exp 4 pin 7", "exp 4 pin 8",
          "exp 4 pins 9-12")


class Missing(Exception):
    pass


def first(lines, rx):
    for line in lines:
        m = rx.match(line.strip())
        if m:
            return m
    return None


def label_mhz(label):
    """'7-1' -> 7.1, '145-fm' -> 145.0, '1296-b' -> 1296.0; None when it isn't a frequency."""
    m = re.match(r"^([0-9]+)(?:-([0-9]+))?(?:-|$)", label)
    if not m:
        return None
    return float(m.group(1) + ("." + m.group(2) if m.group(2) else ""))


def stock_fields(lines):
    t, e3, e4 = first(lines, STOCK_TUNE), first(lines, STOCK_E3), first(lines, STOCK_E4)
    gone = [n for n, m in (("tune F: expanders 0-7", t), ("exp 3", e3), ("exp 4", e4)) if not m]
    if gone:
        raise Missing("stock record: no %s line (a tune --label F record from run.py)"
                      % ", ".join(gone))
    vals = [int(e3.group(i)) for i in (2, 3, 4, 5, 6)]
    vals += [int(e4.group(i)) for i in (2, 3, 4)] + [int(e4.group(5), 16)]
    return t.group(1), vals, sorted({e3.group(1), e4.group(1)} - {"hi", "lo"})


def ours_fields(lines):
    e, f = first(lines, OURS_EXP), first(lines, OURS_FREQ)
    gone = [n for n, m in (("expanders: ... outputs", e), ("band path: ... Hz", f)) if not m]
    if gone:
        raise Missing("our record: no %s line (a diag record from an image with the "
                      "pmr171_expanders and pmr171_rfpath_diag symbols)" % ", ".join(gone))
    out = {int(k): int(v, 16) for k, v in re.findall(r"([0-7]):0x([0-9a-f]{4})", e.group(1))}
    o3, o4 = out[3], out[4]
    bit = lambda v, n: v >> n & 1
    vals = [bit(o3, 2), bit(o3, 3), bit(o3, 10), bit(o3, 11), o3 >> 12 & 0xF,
            bit(o4, 15), bit(o4, 7), bit(o4, 8), o4 >> 9 & 0xF]
    return int(f.group(1)), vals


def compare(stock_lines, ours_lines):
    """(exit code, summary lines)."""
    try:
        label, sv, guess = stock_fields(stock_lines)
        hz, ov = ours_fields(ours_lines)
    except Missing as e:
        return 2, ["refused: %s" % e]
    mhz = label_mhz(label)
    s = []
    if mhz is None:
        return 2, ["refused: the stock record's label %r doesn't name a frequency in MHz" % label]
    same_f = abs(hz / 1e6 - mhz) <= FREQ_TOL * mhz
    s.append("frequency: stock %s (%g MHz), ours %d Hz: %s"
             % (label, mhz, hz, "same" if same_f else "not the same"))
    if not same_f:
        return 2, s + ["refused: the two records are not at the same frequency"]
    if guess:
        s.append("note: the stock's cache layout is a guess here (address byte not found)")
    bad = []
    for name, a, b in zip(FIELDS, sv, ov):
        fmt = "0x%x" if "-" in name else "%d"
        s.append("%-24s stock %s  ours %s  %s" % (name, fmt % a, fmt % b,
                                                   "same" if a == b else "DIFFERS"))
        if a != b:
            bad.append(name)
    if bad:
        return 3, s + ["relays at %s: differ (%s)" % (label, ", ".join(bad))]
    return 0, s + ["relays at %s: same" % label]


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[2].strip())
        return 2
    try:
        with open(argv[0]) as f:
            stock = f.read().splitlines()
        with open(argv[1]) as f:
            ours = f.read().splitlines()
    except OSError as e:
        print("refused: can't read %s: %s" % (e.filename, e.strerror))
        return 2
    code, s = compare(stock, ours)
    print("\n".join(s))
    return code


if __name__ == "__main__":
    sys.exit(main())

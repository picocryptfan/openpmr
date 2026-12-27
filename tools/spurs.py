#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Which lines a key-up can make, from the radio's own frequency plan, as a list a bench can sweep.

  tools/spurs.py DIAL [DIAL...] [--mode cw|usb|lsb|fm5|fm2.5] [--csv]
  tools/spurs.py DIAL --match FREQ[,FREQ...]
  tools/spurs.py [DIAL...] --sweeps [--max-span MHZ]
  tools/spurs.py DIAL --plan

Frequencies are in MHz, --rbw and --tone in Hz. docs/reports/spurs.md says how to read the output.

On the IF path a product is m x LO +/- n x IF +/- k x CLK2/d (d 1, 2 or 4) +/- r x 26 MHz, and its
order is m + n + k + r. On the BK4819's direct path only the dial, 26 MHz and CLK1's 22 MHz run.
The list says where a product would be, never whether it is there or how strong it is.

The plan is read from the firmware's sources beside this file. A value that can't be read there is
the copy in COPIED, and --plan says which was used. The IF is the public nominal 49.95 MHz, never a
unit's calibrated value, so every line with the IF in it is off by that unit's difference.
"""
import argparse
import csv
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir)
FORK = "uhsdr/mchf-eclipse/drivers/"

# Not in the code: the IF is the unit's own setting there, and the divider is a chip on the board.
IF_HZ = 49950000        # docs/hardware-reference.md:740, the nominal TX IF
CLK2_DIV = 4            # docs/hardware-reference.md:741, the 74LCX74 after CLK2
DIVIDERS = (4, 2, 1)    # CLK2/4 at the mixer switch, CLK2/2 between the two flip-flops, CLK2 itself

# The rest: (file, line at 996497c34, value), used when the file can't be read.
COPIED = {
    "xtal": (FORK + "pmr171/pmr171_osc_glue.c", 17, 26000000),
    "clk0": ("firmware/si5351/si5351_plan.h", 19, 26000000),
    "clk1": ("firmware/si5351/si5351_plan.h", 20, 22000000),
    "clk2_mult": ("firmware/si5351/si5351_plan.c", 112, 4),
    "pllb_mult": ("firmware/si5351/si5351_plan.c", 79, 32),
    "fm_direct_from": ("firmware/txcarrier/txcarrier.h", 31, 28000000),
    "clk2_offset": ("firmware/txcarrier/txcarrier.c", 361, -12000),
    "lowpass": ("firmware/rfpath/rfpath.c", 13,
                (2700000, 4600000, 8000000, 15000000, 22000000, 30000000, 70000000, 108000000)),
    "bands": ("firmware/uikeys/uikeys.c", 263, (
        ("160m", 1840000, 1800000, 2000000), ("80m", 3573000, 3500000, 4000000),
        ("60m", 5357000, 5330000, 5410000), ("40m", 7074000, 7000000, 7300000),
        ("30m", 10136000, 10100000, 10150000), ("20m", 14074000, 14000000, 14350000),
        ("17m", 18100000, 18068000, 18168000), ("15m", 21074000, 21000000, 21450000),
        ("12m", 24915000, 24890000, 24990000), ("10m", 28074000, 28000000, 29700000),
        ("6m", 50313000, 50000000, 54000000), ("4m", 70154000, 70000000, 70500000),
        ("2m", 145000000, 144000000, 148000000),
        ("70cm", 433000000, 420000000, 450000000))),
}

MODES = ("cw", "usb", "lsb", "fm5", "fm2.5")
CHANCE_HALF_HZ = 5000000    # --match: chance is worked out over this much either side of the line


def _number(pattern):
    def find(text):
        m = re.search(pattern, text, re.M)
        return int(m.group(1)) if m else None
    return find


def _clk2_offset(text, root):
    """The CLK2 offset of the default IQ translation on a plain exciter path (txc_si_offset)."""
    table = re.search(r"static const int32_t hz\[5\] = \{([^}]*)\}", text)
    with open(os.path.join(root, FORK, "audio/audio_driver.h"), encoding="utf-8", errors="replace") as f:
        header = f.read()
    name = re.search(r"#define\s+FREQ_IQ_CONV_MODE_DEFAULT\s+(\w+)", header)
    index = name and re.search(r"#define\s+%s\s+(\d+)" % name.group(1), header)
    if not table or not index:
        return None
    return [int(x) for x in table.group(1).split(",")][int(index.group(1))]


def _lowpass(text):
    m = re.search(r"lpf_a_hi\[\] = \{(.*?)\};", text, re.S)
    return tuple(int(k) * 1000 for k in re.findall(r"KHZ\((\d+)\)", m.group(1))) if m else None


def _bands(text):
    m = re.search(r"uk_bands\[\] = \{(.*?)\n\};", text, re.S)
    rows = re.findall(r'\{"(\w+)",\s*(\d+),\s*(\d+),\s*(\d+)\}', m.group(1)) if m else []
    return tuple((n, int(d), int(lo), int(hi)) for n, d, lo, hi in rows) or None


READERS = {
    "xtal": _number(r"#define PMR171_SI5351_XTAL_HZ (\d+)u"),
    "clk0": _number(r"#define SI5351_CLK0_HZ\s+(\d+)u"),
    "clk1": _number(r"#define SI5351_CLK1_HZ\s+(\d+)u"),
    "clk2_mult": _number(r"int64_t f = (\d+) \* \(\(int64_t\)tx_if_hz \+ offset_hz\)"),
    "pllb_mult": _number(r"uint64_t vco = \(uint64_t\)(\d+) \* xtal_hz;"),
    "fm_direct_from": _number(r"#define TXC_FM_HI_HZ\s+(\d+)u"),
    "lowpass": _lowpass,
    "bands": _bands,
}


def load_plan(root=ROOT):
    """The plan's values and, under "source", where each came from."""
    plan, source = {}, {}
    for key, (path, line, copy) in COPIED.items():
        value = None
        try:
            with open(os.path.join(root, path), encoding="utf-8", errors="replace") as f:
                text = f.read()
            value = _clk2_offset(text, root) if key == "clk2_offset" else READERS[key](text)
        except OSError:
            pass
        plan[key] = copy if value is None else value
        source[key] = ("copied, from %s:%d" % (path, line)) if value is None else "read from " + path
    plan["if"], source["if"] = IF_HZ, "copied, docs/hardware-reference.md:740 (nominal)"
    plan["source"] = source
    return plan


def path_for(plan, dial, mode):
    """txc_fm_hi: FM at 2.5 kHz from 28 MHz is the BK4819's own, everything else uses the IF."""
    return "direct" if mode == "fm2.5" and dial >= plan["fm_direct_from"] else "if"


def band_of(plan, hz):
    for name, _, low, high in plan["bands"]:
        if low <= hz <= high:
            return name
    return "%.3f MHz" % (hz / 1e6)


def lowpass_edge(plan, dial):
    """The upper edge of the low-pass picked for a dial (lpf_for), or None from 108 MHz up."""
    return next((edge for edge in plan["lowpass"] if edge > dial), None)


class Line:
    """One predicted line. factor: how many Hz it moves per Hz of dial. mixed: it is a product."""

    def __init__(self, hz, name, order, factor, kind, mixed=True):
        self.hz, self.name, self.order, self.factor = hz, name, order, factor
        self.kind, self.mixed = kind, mixed

    @property
    def moves(self):
        if self.factor == 0:
            return "stays"
        size = "" if abs(self.factor) == 1 else " x%g" % abs(self.factor)
        return ("with" if self.factor > 0 else "against") + size


def _name(terms):
    out = ""
    for count, what in terms:
        if count:
            sign = ("-" if count < 0 else "") if not out else (" - " if count < 0 else " + ")
            out += sign + ("" if abs(count) == 1 else "%d x " % abs(count)) + what
    return out


def signals(plan, dial, mode, path, tone):
    """What runs during the key-up, in Hz."""
    side = {"usb": tone, "lsb": -tone}.get(mode, 0)
    s = {"carrier": dial + side, "side": side, "ref": plan["clk0"]}
    if path == "if":
        s["lo"] = dial + plan["if"]
        s["if"] = plan["if"] - side
        s["clk2"] = plan["clk2_mult"] * (plan["if"] + plan["clk2_offset"])
    else:
        s["clk1"] = plan["clk1"]
    return s


def products(plan, dial, mode="cw", order=5, path=None, tone=1000):
    """Every line up to the order, each once, lowest frequency first."""
    path = path or path_for(plan, dial, mode)
    s = signals(plan, dial, mode, path, tone)
    found = {}

    def add(vector, terms, hz, factor):
        size = sum(abs(count) for count, _ in terms)
        if not 1 <= size <= order or hz == 0:
            return
        if hz < 0:
            vector, hz, factor = tuple(-v for v in vector), -hz, -factor
            terms = [(-count, what) for count, what in terms]
        if vector not in found or size < found[vector].order:
            terms = sorted(terms, key=lambda t: t[0] < 0)      # a positive term first
            clock = all(count == 0 for count, what in terms if what in ("LO", "IF", "dial"))
            found[vector] = Line(hz, _name(terms), size, factor, "clock" if clock else "mix")

    span = range(-order, order + 1)
    if path == "if":
        for m in range(order + 1):
            for n in span:
                for r in span:
                    left = order - m - abs(n) - abs(r)
                    for k in range(-left, left + 1):
                        for d in DIVIDERS if k else DIVIDERS[:1]:
                            clock = "CLK2" if d == 1 else "CLK2/%d" % d
                            add((m, n, k * CLK2_DIV // d, r),
                                [(m, "LO"), (n, "IF"), (k, clock), (r, "26 MHz")],
                                m * s["lo"] + n * s["if"] + k * s["clk2"] // d + r * s["ref"], m)
        marks = {(1, -1, 0, 0): "carrier", (2, -2, 0, 0): "harmonic 2", (1, 1, 0, 0): "image",
                 (1, 0, -1, 0): "carrier leak", (1, 0, 0, 0): "LO leak", (0, 1, 0, 0): "IF leak",
                 (1, 1, -2, 0): "I/Q mirror"}
    else:
        for m in range(order + 1):
            for r in span:
                for q in span:
                    add((m, r, q), [(m, "dial"), (r, "26 MHz"), (q, "22 MHz")],
                        m * s["carrier"] + r * s["ref"] + q * s["clk1"], m)
        marks = {(1, 0, 0): "carrier"}
        marks.update({(n, 0, 0): "harmonic %d" % n for n in range(2, 8)})
    for vector, kind in marks.items():
        if vector in found:
            found[vector].kind = kind

    lines = list(found.values())
    have = {line.kind for line in lines}
    carrier = s["carrier"]
    for n in range(1, 8):
        kind = "carrier" if n == 1 else "harmonic %d" % n
        if kind not in have:
            lines.append(Line(n * carrier, _name([(n, "carrier")]), n, n, kind, False))
    lines.append(Line(carrier / 2, "carrier / 2", 2, 0.5, "half", False))
    lines.append(Line(carrier * 3 / 2, "3 x carrier / 2", 3, 1.5, "one and a half", False))
    if s["side"]:
        lines.append(Line(dial - s["side"], "dial %s tone" % ("-" if s["side"] > 0 else "+"), 1, 1,
                          "other sideband", False))
    lines.append(Line(plan["pllb_mult"] * plan["xtal"], "Si5351 PLL B", 1, 0, "clock", False))
    return sorted(lines, key=lambda line: (line.hz, line.order))


def importance(line):
    """The line that names a joined row: the carrier, then a marked one, then the lowest order."""
    return (line.kind != "carrier", line.kind in ("mix", "clock"), line.order, line.hz)


def join(lines, rbw):
    """Lines less than one RBW from the next share a row. Each row: [lead, others...]."""
    rows = []
    for line in sorted(lines, key=lambda x: x.hz):
        if rows and line.hz - rows[-1][-1].hz < rbw:
            rows[-1].append(line)
        else:
            rows.append([line])
    return [sorted(row, key=importance) for row in rows]


def in_span(lines, low, high):
    return [line for line in lines if low <= line.hz <= high]


def windows(freqs, max_span, margin):
    """The fewest windows no wider than max_span that hold every frequency with the margin each side:
    from the lowest up, each window starts at the first frequency not yet held."""
    room, out = max_span - 2 * margin, []
    for hz in sorted(freqs):
        if out and hz - out[-1][0] <= room:
            out[-1][1] = hz
        else:
            out.append([hz, hz])
    return [((low + high) / 2, high - low + 2 * margin) for low, high in out]


def chance(lines, hz, rbw):
    """(products expected within the RBW of a line put anywhere near hz, share of places with one)."""
    low, high = max(0, hz - CHANCE_HALF_HZ), hz + CHANCE_HALF_HZ
    near = sorted(line.hz for line in lines if line.mixed and low <= line.hz <= high)
    covered, end = 0, low
    for f in near:
        covered += max(0, min(f + rbw, high) - max(f - rbw, end))
        end = max(end, min(f + rbw, high))
    return len(near) * 2 * rbw / (high - low), covered / (high - low)


def match(lines, hz, rbw):
    """(products, marked lines that aren't products, nearest product) for one measured line."""
    close = sorted((x for x in lines if abs(x.hz - hz) <= rbw), key=lambda x: (abs(x.hz - hz), x.order))
    nearest = min((x for x in lines if x.mixed), key=lambda x: abs(x.hz - hz))
    return [x for x in close if x.mixed], [x for x in close if not x.mixed], nearest


def passes(edge, hz):
    return "not known" if edge is None else "yes" if hz <= edge else "no"


def mhz(hz):
    return "%.4f" % (hz / 1e6)


def describe(line):
    return line.name if line.kind == "mix" else "%s (%s)" % (line.kind, line.name)


def header(plan, dial, mode, path, order, edge):
    lpf = "low-pass set for up to %g MHz" % (edge / 1e6) if edge else "no low-pass chosen from 108 MHz up"
    if path == "direct":
        clocks = "BK4819 on the dial, 26 and 22 MHz"
    else:
        s = signals(plan, dial, mode, path, 0)
        clocks = "LO %s, IF %s, CLK2 %s" % (mhz(s["lo"]), mhz(s["if"]), mhz(s["clk2"]))
    return "%s MHz %s, %s path: %s; %s; order %d" % (mhz(dial), mode, path, clocks, lpf, order)


def print_plan(plan, out):
    for key, value in plan.items():
        if key != "source":
            text = value if isinstance(value, int) else ", ".join(
                "%g" % (v / 1e6) if isinstance(v, int) else "%s %g-%g" % (v[0], v[2] / 1e6, v[3] / 1e6)
                for v in value)
            print("%-15s %s  (%s)" % (key, text, plan["source"][key]), file=out)


def frequency(text):
    try:
        hz = round(float(text) * 1e6)
    except (ValueError, OverflowError):
        raise argparse.ArgumentTypeError("not a frequency in MHz: %r" % text)
    if not 0 < hz <= 10**10:
        raise argparse.ArgumentTypeError("a frequency in MHz between 0 and 10000, not %r" % text)
    return hz


def positive(text):
    try:
        value = float(text)
    except ValueError:
        value = 0
    if not 0 < value <= 1e9:
        raise argparse.ArgumentTypeError("a number above 0, not %r" % text)
    return value


def main(argv=None, out=None):
    out = out or sys.stdout
    p = argparse.ArgumentParser(description="Lines a key-up can make, from the radio's frequency plan.")
    p.add_argument("dial", nargs="*", type=frequency, help="dial frequency in MHz")
    p.add_argument("--mode", choices=MODES, default="cw")
    p.add_argument("--path", choices=("auto", "if", "direct"), default="auto",
                   help="auto: as the firmware picks it (default)")
    p.add_argument("--order", type=int, default=5, choices=range(1, 10), metavar="1-9")
    p.add_argument("--span", nargs=2, type=frequency, metavar=("LOW", "HIGH"), default=(10**6, 10**9),
                   help="MHz, default 1 1000")
    p.add_argument("--rbw", type=positive, default=10000, help="Hz, default 10000")
    p.add_argument("--tone", type=positive, default=1000, help="the USB or LSB test tone, Hz (default 1000)")
    p.add_argument("--csv", action="store_true")
    p.add_argument("--sweeps", action="store_true",
                   help="the sweep windows by band; with no dial, each ham band's usual dial")
    p.add_argument("--max-span", type=positive, default=24, help="widest sweep, MHz (default 24)")
    p.add_argument("--match", metavar="FREQ[,FREQ...]", help="name the products at measured lines, MHz")
    p.add_argument("--plan", action="store_true", help="print the plan and where each value came from")
    a = p.parse_args(argv)
    low, high = a.span
    if low >= high:
        p.error("--span needs LOW under HIGH")
    if a.sweeps and a.match:
        p.error("--sweeps and --match don't go together")
    if a.max_span * 1e6 <= 4 * a.rbw:
        p.error("--max-span must be over 4 x the RBW")
    try:
        measured = [frequency(x) for x in a.match.split(",")] if a.match else []
    except argparse.ArgumentTypeError as e:
        p.error("--match: %s" % e)
    plan = load_plan()
    if a.plan:
        print_plan(plan, out)
        if not a.dial and not a.sweeps:
            return 0
    if not a.dial and not a.sweeps:
        p.error("give a dial frequency in MHz")
    dials = a.dial or [row[1] for row in plan["bands"]]

    runs = []
    for dial in dials:
        path = path_for(plan, dial, a.mode) if a.path == "auto" else a.path
        runs.append((dial, path, products(plan, dial, a.mode, a.order, path, a.tone)))
    table = csv.writer(out, lineterminator="\n") if a.csv else None

    if a.sweeps:
        bands = {}
        for dial, path, lines in runs:
            bands.setdefault(band_of(plan, dial), []).append((dial, path, lines))
        if table:
            table.writerow(["band", "dials_mhz", "centre_mhz", "span_mhz", "lines"])
        for band, members in bands.items():
            freqs = sorted({x.hz for _, _, lines in members for x in in_span(lines, low, high)})
            found = windows(freqs, a.max_span * 1e6, 2 * a.rbw)
            dial_text = " ".join(mhz(d) for d, _, _ in members)
            if not table:
                print("%s (%s %s): %d windows, %.1f MHz in all" % (
                    band, a.mode, dial_text, len(found), sum(w for _, w in found) / 1e6), file=out)
            for centre, width in found:
                count = sum(1 for f in freqs if abs(f - centre) <= width / 2)
                if table:
                    table.writerow([band, dial_text, mhz(centre), mhz(width), count])
                else:
                    print("  centre %9s  span %8s  %4d lines" % (mhz(centre), mhz(width), count), file=out)
        return 0

    if table:
        table.writerow(["dial_mhz", "mode", "path", "measured_mhz", "products", "marked", "nearest",
                        "nearest_off_khz", "chance_count", "chance_share"] if measured else
                       ["dial_mhz", "mode", "path", "freq_mhz", "offset_mhz", "kind", "product", "order",
                        "moves", "lowpass", "also"])
    for dial, path, lines in runs:
        edge = lowpass_edge(plan, dial)
        if not table:
            print(header(plan, dial, a.mode, path, a.order, edge), file=out)
        if measured:
            hits, share_sum = 0, 0.0
            for hz in measured:
                mixed, marked, nearest = match(lines, hz, a.rbw)
                count, share = chance(lines, hz, a.rbw)
                hits, share_sum = hits + bool(mixed), share_sum + share
                off = (nearest.hz - hz) / 1e3
                if table:
                    table.writerow([mhz(dial), a.mode, path, mhz(hz), "; ".join(map(describe, mixed)),
                                    "; ".join(map(describe, marked)), describe(nearest), "%.1f" % off,
                                    "%.3f" % count, "%.3f" % share])
                    continue
                text = "; ".join("%s, order %d, %+.1f kHz, %s" % (
                    describe(x), x.order, (x.hz - hz) / 1e3, x.moves) for x in mixed)
                if not mixed:
                    text = "no product up to order %d (nearest %s, %+.0f kHz)" % (a.order, describe(nearest), off)
                if marked:
                    text = "; ".join(map(describe, marked)) + "; " + text
                print("  %9s  %s; by chance %.2f products, %.0f %% of places" % (
                    mhz(hz), text, count, 100 * share), file=out)
            if not table:
                print("  %d of %d lines have a product; lines put there at random would give about %.1f"
                      % (hits, len(measured), share_sum), file=out)
            continue
        rows = join(in_span(lines, low, high), a.rbw)
        if not table:
            print("%10s %10s  %-14s %5s  %-11s %-9s  %s" % (
                "MHz", "offset", "kind", "order", "moves", "low-pass", "product"), file=out)
        for lead, *others in rows:
            offset = lead.hz - signals(plan, dial, a.mode, path, a.tone)["carrier"]
            also = "; ".join("%s %s" % (describe(x), x.moves) for x in others)
            cells = [mhz(lead.hz), "%+.4f" % (offset / 1e6), lead.kind, lead.order, lead.moves,
                     passes(edge, lead.hz)]
            if table:
                table.writerow([mhz(dial), a.mode, path] + cells[:3] + [lead.name] + cells[3:] + [also])
            else:
                print("%10s %10s  %-14s %5d  %-11s %-9s  %s%s" % (
                    *cells, lead.name, " (+%d joined)" % len(others) if others else ""), file=out)
        if not table:
            print("%d lines in %d rows" % (sum(map(len, rows)), len(rows)), file=out)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except BrokenPipeError:
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())
        sys.exit(0)

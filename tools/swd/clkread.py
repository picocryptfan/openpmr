# SPDX-License-Identifier: GPL-3.0-or-later
"""clk-read: the clock chip's and the expanders' registers as the test image read them
(firmware/si5351/clkread.h, the symbol pmr171_clkread), for run.py's rows clk-read and clk-write.
Prints those registers, what differs from the power-on value and from our own table, nothing else."""
import struct

SYM, WORDS, HEAD_WORDS = "pmr171_clkread", 366, 6
MAGIC, REQ = 0x434C4B52, 0x434C4B57                 # "CLKR", "CLKW"
REQ_OFF, WAIT_MS = 8, 3000                          # the word's place in the record; the wait after writing it
SI_N, COPY_BYTES = 188, 480
COPIES = ("before our start", "after our start", "after every register was written")
RESULTS = {0: "no request yet", 1: "written, every one read back", 2: "written, some failed", 3: "refused: keyed",
           4: "refused: TX lock is off", 5: "refused: a tune or sweep runs", 6: "not the word", 7: "no receive plan"}
STATUS = {1: "not acknowledged", 2: "bus held low", 3: "refused", 4: "bad argument"}

# AN619 Rev. 0.8's reset values, {register: (mask, value)}; the registers it prints x for are left out.
POWER_ON = {r: (0xFF, 0) for r in (3, 9, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 165, 166, 167, 168, 169, 170)}
POWER_ON.update({2: (0xF8, 0), 15: (0xCC, 0), 183: (0xC0, 0xC0)})
# firmware/si5351/si5351_regs.c's table (test_clkread_tables holds the two together): register, mask, value, at every start
REST = ((2, 0xF8, 0x00, 1), (9, 0xFF, 0x00, 1), (15, 0xCC, 0x00, 1), (22, 0x40, 0x00, 1), (23, 0x40, 0x00, 1),
        (24, 0x3F, 0x00, 1), (149, 0x80, 0x00, 0), (165, 0xFF, 0x00, 1), (166, 0xFF, 0x00, 1), (167, 0xFF, 0x00, 1),
        (183, 0xC0, 0xC0, 1), (187, 0xD0, 0xD0, 0))
# the receive plan (si5351_rx_plan at 26 MHz): what our start writes
PLAN = {3: 0xFC, 16: 0x6E, 17: 0x2F, 18: 0x80}
PLAN.update(zip(range(34, 42), (0, 1, 0, 0x0E, 0, 0, 0, 0)))
PLAN.update(zip(range(42, 50), (0, 1, 0, 0x0E, 0, 0, 0, 0)))
PLAN.update(zip(range(50, 58), (0, 0x0B, 0, 0x10, 0xE8, 0, 0, 8)))
PLAN_MASK = {3: 0x07, 36: 0x03, 44: 0x7F, 52: 0x7F}
OURS = {**{r: (PLAN_MASK.get(r, 0xFF), v & PLAN_MASK.get(r, 0xFF)) for r, v in PLAN.items()},
        **{r: (m, v) for r, m, v, _ in REST}}
# expander_startup (firmware/expander/expander.c): address, output, polarity, configuration
EXPANDERS = ((0x26, 0x4000, 0, 0x00C0), (0x25, 0x408E, 0, 0), (0x22, 0x1840, 0, 0), (0x23, 0x0C00, 0, 0x0003),
             (0x24, 0x1080, 0, 0), (0x20, 0x4400, 0, 0), (0x21, 0x5AB4, 0, 0), (0x27, 0x0803, 0, 0))
STATUS_BITS = ((7, "still loading"), (6, "PLL B not locked"), (5, "PLL A not locked"), (4, "no CLKIN"),
               (3, "no crystal"))


def parse(words):
    """The record's 366 words as a dict; each register None when its read failed."""
    b = struct.pack("<%dI" % WORDS, *words)
    magic, size, req, res, runs = struct.unpack_from("<5I", b)
    out = {"magic": magic, "size": size, "req": req, "res": res, "runs": runs, "wr": tuple(b[20:24]), "copies": []}
    for i in range(3):
        o = 24 + i * COPY_BYTES
        t, took, ready, done = struct.unpack_from("<IHBB", b, o)
        si, st = b[o + 8:o + 8 + SI_N], b[o + 8 + SI_N:o + 8 + 2 * SI_N]
        e = struct.unpack_from("<32H", b, o + 8 + 2 * SI_N)
        es = b[o + 448:o + 480]
        ok = [0 < s <= 3 for s in st]
        out["copies"].append({"t": t, "took": took, "ready": ready, "done": done, "st": st, "est": es,
                              "si": [v if k else None for v, k in zip(si, ok)],
                              "exp": [[e[4 * n + k] if 0 < es[4 * n + k] <= 3 else None for k in range(4)]
                                      for n in range(8)]})
    return out


def off(reg, val, table):
    """True when val differs from table's value of reg, under its mask; None: neither is known."""
    if val is None or reg not in table:
        return None
    m, v = table[reg]
    return val & m != v


def h(v, n=2):
    return "-" * n if v is None else "%0*X" % (n, v)


def marks(reg, val, i):
    """P: not the power-on value; O: not our table's (copy 0 is not ours yet; copy 1 has the plan only)."""
    ours = () if i == 0 else PLAN if i == 1 else OURS
    return ("P" if off(reg, val, POWER_ON) and reg not in PLAN else "") + ("O" if reg in ours and off(reg, val, OURS) else "")


def bad_regs(d):
    """The registers worth a line: one that differs where it shouldn't, or that changed though nothing of ours writes it."""
    got, out = [(i, c) for i, c in enumerate(d["copies"]) if c["done"]], []
    for r in range(2, SI_N):
        vals = [c["si"][r] for _, c in got]
        if any(marks(r, v, i) for (i, _), v in zip(got, vals)):
            out.append(r)
        elif r not in OURS and r != 177 and len({v for v in vals if v is not None}) > 1:
            out.append(r)
    return out


def reg_line(d, r):
    cells = []
    for i, c in enumerate(d["copies"]):
        if c["done"]:
            m = marks(r, c["si"][r], i)
            cells.append(h(c["si"][r]) + (" " + m if m else ""))
    pair = lambda t: "%02X under %02X" % (t[r][1], t[r][0]) if r in t else "not known" if t is POWER_ON else "not written"
    return "reg %d: %s | power-on %s | ours %s" % (r, ", ".join(cells), pair(POWER_ON), pair(OURS))


def exp_bad(c):
    """The expanders whose polarity or configuration isn't the start-up table's, or whose output pins don't
    read as driven. The outputs themselves move with the band and the relays: shown, not judged."""
    out = []
    for n, (a, _, pol, cfg) in enumerate(EXPANDERS):
        pins, o, p, g = c["exp"][n]
        why = []
        if None in (pins, o, p, g):
            why.append("not read")
        else:
            if p != pol:
                why.append("polarity %04X, not %04X" % (p, pol))
            if g != cfg:
                why.append("configuration %04X, not %04X" % (g, cfg))
            d = (pins ^ p ^ o) & ~g & 0xFFFF
            if d:
                why.append("output pins not as driven: %04X" % d)
        if why:
            out.append("expander %d (0x%02X): %s" % (n, a, "; ".join(why)))
    return out


def summary(d):
    """(exit code, the lines): 0 when nothing differs, 3 when something does or the record isn't there."""
    if d["magic"] != MAGIC or d["size"] != 4 * WORDS:
        return 3, ["clk-read: no record (magic 0x%08x, size %d): not the test image, or its start has not got there"
                   % (d["magic"], d["size"])]
    lines, code = [], 0
    for i, c in enumerate(d["copies"]):
        if not c["done"]:
            lines.append("copy %d, %s: not taken" % (i, COPIES[i]))
            continue
        gone = [r for r in range(SI_N) if c["si"][r] is None]
        late = sum(1 for s in c["st"] if s in (2, 3))
        s0 = c["si"][0]
        names = [n for b, n in STATUS_BITS if s0 is not None and s0 >> b & 1]
        lines.append("copy %d, %s: %d ms at %d ms; clock chip %s%s; %d of %d registers read%s%s"
                     % (i, COPIES[i], c["took"], c["t"], "ready" if c["done"] == 1 else "NOT ready",
                        " after %d ms" % c["ready"] if c["ready"] else "", SI_N - len(gone), SI_N,
                        " (%s)" % STATUS.get(c["st"][gone[0]] & 0x7F, "state %02X" % c["st"][gone[0]]) if gone else "",
                        ", %d on a later try" % late if late else ""))
        lines.append("  status %s%s" % (h(s0), ": " + ", ".join(names) if names else ""))
        if gone or c["done"] != 1:
            code = 3
    lines.append("the word: %s; %d taken; last writes %d, tried again %d, failed %d%s"
                 % (RESULTS.get(d["res"], "result %d" % d["res"]), d["runs"], *d["wr"][:3],
                    ", the first at register %d" % d["wr"][3] if d["wr"][2] else ""))
    regs = bad_regs(d)
    lines.append("registers that differ: %s (P: from the power-on value, O: from our table)" % (len(regs) or "none"))
    lines += [reg_line(d, r) for r in regs]
    for i, c in enumerate(d["copies"]):
        if c["done"] and i > 0:                       # before our start they hold what was there
            lines += ["copy %d, %s" % (i, x) for x in exp_bad(c)]
            code = 3 if exp_bad(c) else code
    return (3 if regs else code), lines


def tables(d):
    """Every register of every copy taken, for the record."""
    out = []
    for i, c in enumerate(d["copies"]):
        if not c["done"]:
            continue
        out.append("copy %d, %s, clock chip registers (-- not read):" % (i, COPIES[i]))
        out += ["  %3d: %s" % (r, " ".join(h(v) for v in c["si"][r:r + 16])) for r in range(0, SI_N, 16)]
        out.append("copy %d, expanders: input output polarity configuration | the start-up table's output" % i)
        out += ["  %d (0x%02X): %s | %04X" % (n, EXPANDERS[n][0], " ".join(h(v, 4) for v in c["exp"][n]), EXPANDERS[n][1])
                for n in range(8)]
    return out

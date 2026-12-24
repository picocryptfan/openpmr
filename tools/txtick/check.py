#!/usr/bin/env python3
"""txtick: fails when the main loop no longer calls the running TX protection.

Pmr171TxProtect_Tick (drivers/pmr171/pmr171_txprotect_glue.c) is the running SWR trip, watt limit, PA
temperature, battery and TX timer check: while keyed it unkeys whatever keyed, tune included
(docs/reports/tx-paths.md). UiDriver_TaskHandler_MainTasks (drivers/ui/ui_driver.c) calls it, mchfMain()
(src/uhsdr_main.c) calls that on each pass of its endless loop, and the H7 main() (basesw/ovi40-h7/Src/main.c)
calls mchfMain(). Those two files are too busy for CODEOWNERS,
so this check, which is on a CODEOWNERS path, guards the chain instead. For the full image's flags
(PMR171_BOARD and PMR171_CAT defined, PMR171_RX_ONLY and BOOTLOADER_BUILD not), after comments and strings are blanked, it wants:
  - the H7 main() to call mchfMain(); as a statement of its own at its top level;
  - mchfMain() to hold a for(;;) or while (1) loop at its top level whose body calls
    UiDriver_TaskHandler_MainTasks(); as a statement of its own at the loop's top level (not under an if,
    an else, a label or a nested block);
  - UiDriver_TaskHandler_MainTasks defined once in ui_driver.c, with no return anywhere before its call of
    Pmr171TxProtect_Tick(, at any depth: a return nested in a block before the call, the 10 ms block included,
    skips the protection on that pass as surely as one at the top level;
  - Pmr171TxProtect_Tick defined in pmr171_txprotect_glue.c;
  - every line of that chain under preprocessor conditions the check can settle: it knows only
    PMR171_BOARD, PMR171_CAT, PMR171_RX_ONLY, BOOTLOADER_BUILD and numbers, so a line under any other macro fails.
  - the header of every block that encloses the Pmr171TxProtect_Tick call inside UiDriver_TaskHandler_MainTasks
    (an else header with the if chain before it), and the call's own statement, to read as PINNED below: an if, a
    loop or an else put around the call, or a changed enclosing condition, fails (comments and spacing don't count).
  - Pmr171TxProtect_Tick defined once, and in it each statement of TRIP_PINNED once (the trip count and last
    reason A-CALL's run reads, pmr171_acall_glue.c), inside the blocks that list names, under settled conditions,
    with no return at the function's top level before them. No host test builds this glue, so this pins them.
It still can't see a break, continue or goto before the call, or a change to what an enclosing condition reads:
review reads those.
Run: "$OPENPMR_VENV"/bin/python -I tools/txtick/check.py [ROOT]   exit 0 pass, 1 fail
"""
import os
import re
import sys

KNOWN = {"PMR171_BOARD": 1, "PMR171_CAT": 1, "PMR171_RX_ONLY": 0, "BOOTLOADER_BUILD": 0}   # the firmware, not the bootloader (Makefile: -DBOOTLOADER_BUILD only for $(BOOTLOADER).elf)
ENTRY = "uhsdr/mchf-eclipse/basesw/ovi40-h7/Src/main.c"
MAIN = "uhsdr/mchf-eclipse/src/uhsdr_main.c"
UI = "uhsdr/mchf-eclipse/drivers/ui/ui_driver.c"
GLUE = "uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txprotect_glue.c"
# The headers of the blocks around the Pmr171TxProtect_Tick call in UiDriver_TaskHandler_MainTasks, outermost
# first, then the call's statement, as _fold leaves them. Change them only together with that code, in a pull
# request a code owner approves (this file is on a CODEOWNERS path; ui_driver.c is not).
PINNED = ('', 'if(ms-prot_ms>=10u)', 'const char*txt=Pmr171TxProtect_Tick(ms);')
# acall-trip: the stores in Pmr171TxProtect_Tick that count each trip and keep its reason, as _fold leaves them
# with the headers of their blocks, outermost first (the same rule as PINNED for changing them).
TRIP_PINNED = (
    (r"\bpmr171_txpr_trip_last\s*=", ('if(out.tripped!=TXPR_OK)', 'pmr171_txpr_trip_last=(uint8_t)out.tripped;')),
    (r"\bpmr171_txpr_trip_count\s*\+\+", ('if(out.tripped!=TXPR_OK)', 'pmr171_txpr_trip_count++;')),
)


def _spaces(s):
    return re.sub(r"[^\n]", " ", s)


def blank(text):
    """Comments and string or character literals to spaces; newlines stay, so offsets and lines hold."""
    out, i, n = [], 0, len(text)
    while i < n:
        if text.startswith("//", i):
            j = text.find("\n", i)
            while j > 0 and text[j - 1] == "\\":          # a line comment goes on past an escaped newline
                j = text.find("\n", j + 1)
            j = n if j < 0 else j
            out.append(_spaces(text[i:j])); i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(_spaces(text[i:j])); i = j
        elif text[i] in "\"'":
            q, j = text[i], i + 1
            while j < n and text[j] != q and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(_spaces(text[i:j])); i = j
        else:
            out.append(text[i]); i += 1
    return "".join(out)


_TOK = re.compile(r"\s*(defined|\d+[uUlL]*|[A-Za-z_]\w*|&&|\|\||[!()])")


def evaluate(expr):
    """A #if expression: True, False, or None when KNOWN can't settle it."""
    toks, pos, expr = [], 0, expr.strip()
    while pos < len(expr):
        m = _TOK.match(expr, pos)
        if not m:
            return None                              # an operator this check doesn't read
        toks.append(m.group(1)); pos = m.end()
        while pos < len(expr) and expr[pos].isspace():
            pos += 1
    if not toks:
        return None
    k = [0]

    def peek():
        return toks[k[0]] if k[0] < len(toks) else None

    def take():
        k[0] += 1
        return toks[k[0] - 1]

    def both(a, b, op):
        if op == "&&":
            return False if False in (a, b) else (True if a is True and b is True else None)
        return True if True in (a, b) else (False if a is False and b is False else None)

    def prim():
        t = take() if peek() is not None else None
        if t == "(":
            v = orx()
            if take() != ")":
                raise ValueError
            return v
        if t == "!":
            v = prim()
            return None if v is None else not v
        if t == "defined":
            paren = peek() == "("
            if paren:
                take()
            name = take()
            if paren and take() != ")":
                raise ValueError
            return bool(KNOWN[name]) if name in KNOWN else None
        if t and t[0].isdigit():
            return int(re.match(r"\d+", t).group()) != 0
        if t and (t[0].isalpha() or t[0] == "_"):
            return bool(KNOWN[t]) if t in KNOWN else None
        raise ValueError

    def andx():
        v = prim()
        while peek() == "&&":
            take(); v = both(v, prim(), "&&")
        return v

    def orx():
        v = andx()
        while peek() == "||":
            take(); v = both(v, andx(), "||")
        return v

    try:
        v = orx()
        return v if k[0] == len(toks) else None
    except (ValueError, IndexError, TypeError):
        return None


def preprocess(text):
    """Blanked text with the lines the full image leaves out also blanked, and per line whether every
    condition above it was settled. A branch under an unsettled condition counts as taken (the first one)."""
    lines = blank(text).split("\n")
    stack, live, settled, out, flags = [], True, True, [], []
    for line in lines:
        m = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
        flags.append(settled)
        if not m:
            out.append(line if live else _spaces(line))
            continue
        out.append(_spaces(line))
        d, arg = m.group(1), m.group(2)
        if d in ("if", "ifdef", "ifndef"):
            v = evaluate(arg if d == "if" else ("!" if d == "ifndef" else "") + "defined(" + arg.strip() + ")")
            stack.append([live, settled, v])
            live, settled = live and v is not False, settled and v is not None
        elif not stack:
            continue                                  # an #else or #endif with no #if: left as it is
        elif d == "endif":
            live, settled, _ = stack.pop()
        else:
            pl, ps, taken = stack[-1]
            v = True if d == "else" else evaluate(arg)
            if taken is True:
                live, settled = False, ps
            elif taken is None:
                live, settled = False, False
            else:
                live, settled = pl and v is not False, ps and v is not None
                stack[-1][2] = v
    return "\n".join(out), flags


def _close(p, i):
    depth = 0
    for j in range(i, len(p)):
        if p[j] == "{":
            depth += 1
        elif p[j] == "}":
            depth -= 1
            if depth == 0:
                return j
    return -1


def _depth(p, a, b):
    return p.count("{", a, b) - p.count("}", a, b)


def _stmt_start(p, i):
    j = i - 1
    while j >= 0 and p[j].isspace():
        j -= 1
    return j < 0 or p[j] in ";{}"


def _line(p, i):
    return p.count("\n", 0, i) + 1


def _fold(s):
    """Whitespace out, except one space between two word characters."""
    s = " ".join(s.split())
    return re.sub(r" (?=\W)|(?<=\W) ", "", s)


def _open(p, j):
    """The { that matches the } at j."""
    depth = 0
    for k in range(j, -1, -1):
        if p[k] == "}":
            depth += 1
        elif p[k] == "{":
            depth -= 1
            if depth == 0:
                return k
    return -1


def _head(p, end):
    """The text before p[end] back to the previous ; { or }, folded. An else takes in what it follows (the if's
    header and a placeholder for its body), so a changed if condition above an else shows too."""
    b = end - 1
    while b >= 0 and p[b] not in ";{}":
        b -= 1
    h = _fold(p[b + 1:end])
    if re.match(r"else\b", h) and b >= 0:
        if p[b] == "}":
            k = _open(p, b)
            if k >= 0:
                return _head(p, k) + "{...}" + h
        elif p[b] == ";":
            return _head(p, b) + ";" + h
    return h


def around(p, f0, t):
    """The headers of the blocks that enclose t inside the function whose body opens at f0, outermost first,
    then the statement at t up to its ;."""
    stack = []
    for j in range(f0 + 1, t):
        if p[j] == "{":
            stack.append(j)
        elif p[j] == "}" and stack:
            stack.pop()
    e = p.find(";", t)
    return tuple(_head(p, k) for k in stack) + (_head(p, e) + ";",)


def _read(root, rel):
    with open(os.path.join(root, rel), encoding="latin-1") as f:
        return f.read()


def check(root):
    """(True, chain) or (False, why)."""
    try:
        e_txt, m_txt, u_txt, g_txt = (_read(root, f) for f in (ENTRY, MAIN, UI, GLUE))
    except OSError as e:
        return False, "can't read %s" % e.filename
    mp, mf = preprocess(m_txt)
    up, uf = preprocess(u_txt)
    gp, gf = preprocess(g_txt)
    ep, ef = preprocess(e_txt)
    ent = list(re.finditer(r"\bint\s+main\s*\(\s*(?:void)?\s*\)\s*\{", ep))
    if len(ent) != 1:
        return False, "%d definitions of main() in the full image's %s, want 1" % (len(ent), ENTRY)
    e0 = ent[0].end() - 1
    e1 = _close(ep, e0)
    ecall = [e0 + c.start() for c in re.finditer(r"\bmchfMain\s*\(\s*\)\s*;", ep[e0:e1])
             if _depth(ep, e0, e0 + c.start()) == 1 and _stmt_start(ep, e0 + c.start())]
    if not ecall or not ef[_line(ep, ecall[0]) - 1]:
        return False, "the H7 main() no longer calls mchfMain(); at its top level, under settled conditions (%s)" % ENTRY
    if not re.search(r"\bPmr171TxProtect_Tick\s*\([^;{}()]*\)\s*\{", gp):
        return False, "Pmr171TxProtect_Tick is not defined in the full image's %s" % GLUE
    gdefs = list(re.finditer(r"\bPmr171TxProtect_Tick\s*\([^;{}()]*\)\s*\{", gp))
    if len(gdefs) != 1:
        return False, "%d definitions of Pmr171TxProtect_Tick in the full image's %s, want 1" % (len(gdefs), GLUE)
    g0 = gdefs[0].end() - 1
    g1 = _close(gp, g0)
    for pat, want in TRIP_PINNED:
        hits = [g0 + m.start() for m in re.finditer(pat, gp[g0:g1])]
        if len(hits) != 1:
            return False, "%d stores %r in Pmr171TxProtect_Tick (%s), want 1: A-CALL's run ends on a trip by them" % (len(hits), want[-1], GLUE)
        s = hits[0]
        got = around(gp, g0, s)
        if got != want:
            return False, "%s:%d: the trip store changed or moved: %r, want %r" % (GLUE, _line(gp, s), got, want)
        if not gf[_line(gp, s) - 1]:
            return False, "%s:%d: the trip store sits under a condition this check can't settle" % (GLUE, _line(gp, s))
        for r in re.finditer(r"\breturn\b", gp[g0:s]):
            if _depth(gp, g0, g0 + r.start()) == 1:
                return False, "%s:%d: a return at Pmr171TxProtect_Tick's top level comes before the trip store" % (GLUE, _line(gp, g0 + r.start()))
    mains = list(re.finditer(r"\bint\s+mchfMain\s*\(\s*(?:void)?\s*\)\s*\{", mp))
    if len(mains) != 1:
        return False, "%d definitions of mchfMain() in the full image's %s, want 1" % (len(mains), MAIN)
    b0 = mains[0].end() - 1
    b1 = _close(mp, b0)
    call = None
    for lp in re.finditer(r"\b(?:for\s*\(\s*;\s*;\s*\)|while\s*\(\s*(?:1|true|TRUE)\s*\))\s*\{", mp[b0:b1]):
        l0 = b0 + lp.end() - 1
        if _depth(mp, b0, b0 + lp.start()) != 1 or not _stmt_start(mp, b0 + lp.start()):
            continue
        l1 = _close(mp, l0)
        for c in re.finditer(r"\bUiDriver_TaskHandler_MainTasks\s*\(\s*\)\s*;", mp[l0:l1]):
            at = l0 + c.start()
            if _depth(mp, l0, at) == 1 and _stmt_start(mp, at):
                call = at
                break
        if call is not None:
            break
    if call is None:
        return False, ("mchfMain()'s endless loop no longer calls UiDriver_TaskHandler_MainTasks(); as a statement "
                       "of its own at its top level, in the full image (%s)" % MAIN)
    if not mf[_line(mp, call) - 1]:
        return False, "%s:%d: the call of UiDriver_TaskHandler_MainTasks sits under a condition this check can't settle" % (MAIN, _line(mp, call))
    defs = list(re.finditer(r"\bvoid\s+UiDriver_TaskHandler_MainTasks\s*\(\s*(?:void)?\s*\)\s*\{", up))
    if len(defs) != 1:
        return False, "%d definitions of UiDriver_TaskHandler_MainTasks in the full image's %s, want 1" % (len(defs), UI)
    f0 = defs[0].end() - 1
    f1 = _close(up, f0)
    tick = re.search(r"\bPmr171TxProtect_Tick\s*\(", up[f0:f1])
    if not tick:
        return False, "UiDriver_TaskHandler_MainTasks no longer calls Pmr171TxProtect_Tick in the full image (%s)" % UI
    t = f0 + tick.start()
    r = re.search(r"\breturn\b", up[f0:t])
    if r:
        return False, "%s:%d: a return in UiDriver_TaskHandler_MainTasks comes before the protection's call" % (UI, _line(up, f0 + r.start()))
    got = around(up, f0, t)
    if got != PINNED:
        return False, "%s:%d: the blocks around the Pmr171TxProtect_Tick call changed: %r, want %r" % (UI, _line(up, t), got, PINNED)
    for what, i in (("the call of Pmr171TxProtect_Tick", t), ("UiDriver_TaskHandler_MainTasks", f0)):
        if not uf[_line(up, i) - 1]:
            return False, "%s:%d: %s sits under a condition this check can't settle" % (UI, _line(up, i), what)
    return True, "main() -> mchfMain() %s:%d -> UiDriver_TaskHandler_MainTasks %s:%d -> Pmr171TxProtect_Tick %s:%d" % (
        os.path.basename(MAIN), _line(mp, call), os.path.basename(UI), _line(up, f0), os.path.basename(UI), _line(up, t))


def main(argv):
    root = argv[1] if len(argv) > 1 else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ok, msg = check(root)
    print("txtick: %s: %s" % ("ok" if ok else "FAIL", msg))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))

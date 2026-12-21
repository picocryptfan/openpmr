"""tx-row: one call per TX radio row of the tx-plan's testing list (docs/device-runs.md, TX rows).

Reached as `run.py tx-row N ELF`. The runner never keys and never writes: it reads the state, checks the
guards, then waits for the owner's key-up (or prints the coordinator's key-up step, step 1 only), reads
keyed, waits for the unkey and reads again. Every line goes to one file per row under build/tx-rows/.
"""

import struct
import argparse
import calendar
import contextlib
import hashlib
import importlib.util
import io
import json
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("pmr171_swd_run", os.path.join(HERE, "run.py"))
run = sys.modules.get("pmr171_swd_run")
if run is None:
    run = importlib.util.module_from_spec(_spec)
    sys.modules["pmr171_swd_run"] = run
    _spec.loader.exec_module(run)

DEFAULT_ROWS_DIR = os.path.join(run.REPO_ROOT, "build", "tx-rows")
FM, USB, CW = 5, 0, 2
HZ_40M = 7165000
STEPS = None    # PMR171_POWER_STEPS, the image's top step: the step is STEPS - ts.power_level. Read from the ELF by
                # set_steps_top() (25 on master, 30 from steps-30, #214) or named by --steps-top; never assumed (runner-30)
STEPS_SYM, STEPS_LEVELS_SYM, STEPS_DESC_BYTES = "pmr171_step_levelsInfo", "pmr171_step_levels", 8
# The bands the rows use, as allocated in all three IARU regions; a dial outside them is refused.
TX_BANDS = ((7000000, 7200000, "40 m"), (14000000, 14350000, "20 m"), (144000000, 146000000, "2 m"))
FIELDS = {"step": "ts.power_level", "dial": "df.tune_new", "mode": "ts.dmod_mode",
          "txrx": "ts.txrx_mode", "pitch": "ts.cw_sidetone_freq", "split": "ts.vfo_mem_mode",
          "tune": "ts.tune_power_level", "xit": "'pmr171_uikeys_glue.c'::st.rx.sel",
          # meter-fit-4: the live counts curve (meters.h), absent on images before it, and the meter scale
          "curve_rest": "pmr171_meter_curve_live[0]", "curve_a": "pmr171_meter_curve_live[1]",
          "curve_b": "pmr171_meter_curve_live[2]", "meter_scale": "pmr171_meter_scale"}
CURVE_FIELDS = ("curve_rest", "curve_a", "curve_b")
# meter-fit-4: the curve is an HF fit (aramder's 78 key-ups, 1.8 to 28.5 MHz); the firmware leaves it off at V/UHF
HF_TOP_HZ = 30000000
# runner-21dec (aramder's review of #198): the curve's fields are not required (images before it lack them, and the
# HF rows copy need_fields); a watts row refuses only on an image with the curve (setting 988) but not its marker
OPTIONAL = CURVE_FIELDS + ("meter_scale",)
CURVE_SETTING = 988
# runner-21dec (aramder on #199): the SWR trip counts only results with 0.25 W or more forward in the stock's watts
# (txprotect's swr_time_fwd_mw, 250); step 14 is the lowest 40 m step that reads that, by aramder's tune table
SWR_TIME_FWD_MW, SWR_TRIP_STEP = 250, 14
SPLIT_BIT = 0x80                             # VFO_MEM_MODE_SPLIT in ts.vfo_mem_mode
# R/X's pick (uikeys.h uk_rx_t.sel): XIT adds its offset to the TX frequency at the key-up, so a row refuses
# while it is picked, as for split. RIT moves receive only (UHSDR's ts.rit_value), so it is no guard.
UK_RX_XIT = 2
# The row's key time is its hold, or the end of its trip window (row 18's TX timer may unkey up to 42 s);
# "unkey now" prints this long after it, for the person's release and one poll.
KEY_GRACE_S = 2
TUNE_KEEP = None   # PA_LEVEL_TUNE_KEEP_CURRENT: TUNE keeps ts.power_level; "past the PMR-171's N steps" (radio_management.h), so STEPS, set with it
# Before a key-up above step 1: a step-1 key-up (rows 2-4) into the same antenna on the same band, with
# a valid SWR at most this (the review of PR #34: antenna and SWR confirmed before the higher steps).
CONFIRM_ROWS, SWR_CONFIRM_MAX = (2, 3, 4), 2.0
# Our SWR is no reading under the meter's forward floor (0.08 W, the stock's floor: PR #67), or with more
# reflected than forward (16 Dec 2026: step 1 read 0.01 W forward, 0.02 W reflected, and the firmware's
# flag called its SWR 1.00 valid). Then row 23 confirms; a typed --owner-swr never stands in for ours (Aram's
# review of PR #70, round 4: on 40 m the outside meter read 0 W at step 1 too). Where the owner's SWR is
# added to a row that read, the worse of the two is used, as in row 23.
# The floor is the firmware's, on its unscaled watts (meters.c: the floors first, the meter scale last), and
# the row file's peak forward has the meter scale (setting 876) in it: the check divides it by the row's
# "meter scale %" line, and refuses a row without one (Aram's review of PR #70, 16 Dec 2026: at 1500 % a
# step-1 row of 0.85 W forward confirmed an SWR the firmware never measured).
FWD_FLOOR_MW = 80
# Where step 1 reads under the floor, a key-up at the lowest step that reads confirms instead: row 23, at
# the lowest 40 m step whose own forward reached the floor in docs/reports/power-steps-16dec.md (step 10
# read 0.07 W, step 11 0.10 W; the owner's meter 1.2 W). That report calls our SWR unreliable at these
# levels, so row 23 counts only with the owner's outside SWR beside ours, and the worse of the two is used.
# Row 22 is PR #73's ("no key-up possible") in docs/reports/tx-plan.md; the runner's row N is the plan's.
CONFIRM_ROW = 23
# The step-1 row counts only if it is this recent, by the start time written inside it, made with the same
# ELF (its SHA-256 in the file), and the radio's key-up count read before the key-up is not under the one
# the step-1 row ended with (the count is since the radio's start: a restart or another radio reads lower).
# Aram's review of PR #70 (16 Dec 2026): nothing tied the step-1 result to now or to this radio.
CONFIRM_MAX_AGE_S, CONFIRM_FUTURE_S = 30 * 60, 60
METER_SCALE_RANGE = (50, 5000)               # setting 876, the meter scale in %: ui_configuration.c's bounds
POLL_S = float(os.environ.get("PMR171_TXROW_POLL_S", "0.5"))
WAIT_MAX_S = 600


def R(n, what, mode=FM, step=1, hz=HZ_40M, key="PTT on the mic, 3 s", settles="", **kw):
    d = dict(n=n, what=what, mode=mode, step=step, hz=hz, key=key, settles=settles, keyup=True, hold=3)
    d.update(kw)
    return d


ROWS = {r["n"]: r for r in (
    R(1, "receive, no key-up: the trims import's result and settings ids 440-455", keyup=False,
      settles="whether the calibration trims were imported or left at x1"),
    R(2, "step 1, a keyed read at 1000 kHz", khz=1000,
      settles="whether a keyed SWD read at 1000 kHz holds; the link reads need job E's symbols (--extra)"),
    R(3, "step 1, USB by CAT: one keyed read", mode=USB, key="PTT by CAT from the laptop, 3 s",
      settles="the tuner latch timing and the PTT source bits under CAT"),
    R(4, "step 1, CW by the mic: one keyed read", mode=CW, settles="the PTT source bits for the mic in CW"),
    R(5, "step 5: exp 2 after the unkey, the owner's watts", step=5, watts=True, exp2_after=0x1848,
      settles="exp 2 back to 0x1848 after the unkey; the scale ratio at step 5"),
    R(6, "step 10: the owner's watts and peak forward", step=10, watts=True, settles="the scale ratio at step 10"),
    R(7, "step 15: the owner's watts and peak forward", step=15, watts=True, settles="the scale ratio at step 15"),
    R(8, "step 25: the owner's watts; then the four ratios", step=25, watts=True, ratios=True,
      settles="the scale ratio at step 25, and whether rows 5-8 agree within 10 %"),
    R(9, "step 25 again: ours within 10 % of the owner's meter", step=25, watts=True, within=0.10,
      settles="whether the meter scale shows the owner's watts"),
    R(10, "the watt limit at 10 W (setting 673), at the step the owner names (--step): it unkeys", step=None,
      owner_step=True, flag_after=(2, "the watt limit acted"), need={673: 10}, settles="that the watt limit acts"),
    R(11, "CW 7.030 MHz, straight key-down, step 5, exp 0 bit 3 as the stock leaves it", mode=CW, step=5,
      hz=7030000, key="straight key down, 3 s", exp0_bit3=None, settles="exp 0 bit 3 keyed in CW"),
    R(12, "CW step 25: watts, and where a second receiver hears the carrier", mode=CW, step=25, hz=7030000,
      key="straight key down, 3 s", watts=True, settles="the CW watts and the carrier's place"),
    R(13, "CW step 25, exp 0 bit 3 cleared", mode=CW, step=25, hz=7030000, key="straight key down, 3 s",
      exp0_bit3=0, watts=True, settles="the CW watts with exp 0 bit 3 cleared"),
    R(14, "CW step 25, pitch 400 Hz", mode=CW, step=25, hz=7030000, key="straight key down, 3 s", pitch=400,
      watts=True, settles="the CW watts at pitch 400 Hz"),
    R(15, "CW step 25, pitch 1500 Hz", mode=CW, step=25, hz=7030000, key="straight key down, 3 s", pitch=1500,
      watts=True, settles="the CW watts at pitch 1500 Hz"),
    R(16, "TUNE at step 25: watts against row 12", mode=None, step=25, tune=True, key="press TUNE, 3 s", watts=True,
      against=12, settles="TUNE's watts against CW's"),
    R(17, "USB by the mic at step 25, a whistle", mode=USB, step=25, key="PTT on the mic, whistle, 3 s",
      watts=True, settles="USB's watts from the mic"),
    R(18, "TX timer at 40 s, step 1, PTT held", hold=40, key="PTT held past 40 s, then released",
      trip=(2, 38000, 42000), no_rekey_s=10, set="TX timer 40 s", settles="that the TX timer unkeys and holds off"),
    R(19, "SWR trip on a known mismatch at step %d (only if the owner allows it)" % SWR_TRIP_STEP, step=SWR_TRIP_STEP,
      trip=(1, 0, 10 ** 9), fwd_floor_mw=SWR_TIME_FWD_MW,
      set="the mismatch the owner chose", settles="that the SWR trip acts"),
    R(20, "the stock backup: FM and CW at full power", serve="the stock firmware runs: our ELF's symbols do "
      "not apply and the stock's power setting address is not known (job G); use stock-ram and the owner's meter"),
    R(21, "the stock on 2 m FM", serve="the stock firmware runs: the V/UHF drive reads need job G's addresses"),
    R(23, "step 11: the SWR where step 1 reads under the meter's floor, with the owner's SWR", step=11,
      confirm=True, settles="the antenna's SWR before the higher steps when step 1 reads no forward"),
)}


class Refused(Exception):
    pass


def gdb_exe():
    for n in ("arm-none-eabi-gdb", "gdb-multiarch", "gdb"):
        p = shutil.which(n)
        if p:
            return p
    return None


NOT_IN_MEMORY = "not located in memory"


def resolve(elf, rows_dir):
    """FIELDS' (address, size) from the ELF's debug info by gdb, cached by the ELF's hash (gdb takes
    about 100 s on the full image). A field gdb can't find is None and is looked up again next time: only found
    fields are cached. A field gdb answers "not located in memory" for is asked again in a gdb of its own: in the
    LTO image a file-static's lookup depends on the files gdb read before it (hf-rows-3: the meters glue's
    'pmr171_meters_glue.c'::meters fields fail after the ts and df fields, and are found when asked first)."""
    # hf-rows-8: the cache is keyed by the whole SHA-256 and keeps every field found; only the fields not in it
    # are asked, so a dry run after the first complete lookup runs no gdb. A required field's miss is never cached.
    # runner-21dec: an OPTIONAL field gdb answers "No symbol" for is cached as absent (null): this image (by its
    # hash) has no such symbol, and asking again would run gdb on every dry run of an image before the curve.
    cache = os.path.join(rows_dir, "fields-%s.json" % elf_sha(elf))
    known, absent = {}, set()
    if os.path.exists(cache):
        with open(cache) as f:
            c = json.load(f)
        known = {k: tuple(v) for k, v in c.items() if k in FIELDS and v}
        absent = {k for k, v in c.items() if k in OPTIONAL and v is None}
    ask = [(k, e) for k, e in FIELDS.items() if k not in known and k not in absent]
    MISSED.clear()
    if ask:
        exe = gdb_exe()
        if not exe:
            raise Refused("no gdb on PATH to find the fields %s" % ", ".join(e for _, e in ask))
        out, again = gdb_fields(exe, elf, ask)
        if again:
            out.update(gdb_fields(exe, elf, [(k, FIELDS[k]) for k in again])[0])
        found = {k: v for k, v in out.items() if v}
        gone = {k for k, v in out.items() if not v and k in OPTIONAL
                and MISSED.get(k, "").startswith("gdb: No symbol ")}
        if found or gone:
            known.update(found)
            absent |= gone
            os.makedirs(rows_dir, exist_ok=True)
            with open(cache + ".tmp", "w") as f:
                json.dump(dict(known, **{k: None for k in absent}), f)
            os.replace(cache + ".tmp", cache)
        for k in found:
            MISSED.pop(k, None)
    return {k: known.get(k) for k in FIELDS}


MISSED = {}     # the last resolve()'s misses: {key: gdb's own answer}, for need_fields' one line


def need_fields(f, elf):
    """Refuse, in one line naming each, when any field was not found: a row never runs on a guessed address."""
    miss = [k for k in f if not f[k] and k not in OPTIONAL]
    if miss:
        raise Refused("fields not found in %s: %s; nothing runs without every field" % (elf, "; ".join(
            "%s (%s)%s" % (k, FIELDS.get(k, "?"), ": " + MISSED[k] if MISSED.get(k) else "") for k in miss)))


def gdb_timeout_s():
    return float(os.environ.get("PMR171_GDB_TIMEOUT_S", "900"))


def nm_sized(elf):
    """{name: [(address, size)]} from the symbol table, or {} with no nm on PATH."""
    nm = shutil.which("arm-none-eabi-nm")
    if not nm:
        return {}
    p = subprocess.run([nm, "-S", elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, text=True, timeout=120)
    out = {}
    for ln in p.stdout.splitlines():
        w = ln.split()
        if len(w) == 4 and re.fullmatch(r"[0-9a-fA-F]+", w[0] + w[1]):
            out.setdefault(w[3], []).append((int(w[0], 16), int(w[1], 16)))
    return out


def elf_bytes_at(elf, addr, n):
    """The n bytes an ELF32 (little-endian) loads at addr, from a PT_LOAD's file bytes; None when none holds them."""
    with open(elf, "rb") as fh:
        d = fh.read()
    if len(d) < 52 or d[:4] != b"\x7fELF" or d[4] != 1 or d[5] != 1:
        return None
    phoff, = struct.unpack_from("<I", d, 28)
    phentsize, phnum = struct.unpack_from("<HH", d, 42)
    for i in range(phnum):
        if phoff + (i + 1) * phentsize > len(d):
            return None
        t, off, va, _, fsz = struct.unpack_from("<5I", d, phoff + i * phentsize)
        if t == 1 and va <= addr and addr + n <= va + fsz and off + fsz <= len(d):
            return d[off + addr - va:off + addr - va + n]
    return None


def one_sym(syms, base):
    """(address, size) of base, or of its one LTO copy base.lto_priv.N; None when there is none or more than one."""
    hits = [v for k, vs in syms.items() if k == base or re.fullmatch(re.escape(base) + r"\.lto_priv\.\d+", k)
            for v in vs]
    return hits[0] if len(hits) == 1 else None


def read_steps_top(elf):
    """(top, how) from the image: pmr171_step_levelsInfo's count (radio_management.c: .count = PMR171_POWER_STEPS),
    checked against pmr171_step_levels' address and size; (None, why) when it can't be read (runner-30)."""
    syms = nm_sized(elf)
    if not syms:
        return None, "no symbol table read from it (arm-none-eabi-nm)"
    info, lev = one_sym(syms, STEPS_SYM), one_sym(syms, STEPS_LEVELS_SYM)
    if info is None or lev is None:
        return None, "no single %s and %s in its symbol table" % (STEPS_SYM, STEPS_LEVELS_SYM)
    b = elf_bytes_at(elf, info[0], 8) if info[1] == 8 else None
    if b is None:
        return None, "%s at 0x%08x, %d bytes: not 8 bytes the image loads" % (STEPS_SYM, info[0], info[1])
    ptr, n = struct.unpack("<II", b)
    if ptr != lev[0] or lev[1] != n * STEPS_DESC_BYTES or not 2 <= n <= 255:
        return None, "%s gives %d steps at 0x%08x, but %s is %d bytes at 0x%08x" % (
            STEPS_SYM, n, ptr, STEPS_LEVELS_SYM, lev[1], lev[0])
    return n, "%s.count in the ELF, %s %d bytes" % (STEPS_SYM, STEPS_LEVELS_SYM, lev[1])


def set_steps_top(elf, flag=None):
    """Sets STEPS and TUNE_KEEP to the image's top step, or to --steps-top N (flag) when the image's can't be read;
    refused when neither gives it, or when the two differ. Its line for the row file (runner-30)."""
    global STEPS, TUNE_KEEP
    n, how = read_steps_top(elf)
    if flag is not None:
        if not 2 <= flag <= 255:
            raise Refused("--steps-top %d: 2-255" % flag)
        if n is not None and n != flag:
            raise Refused("--steps-top %d, but the image gives %d (%s)" % (flag, n, how))
        n, how = flag, ("--steps-top, and the image agrees (%s)" % how if n is not None else
                        "--steps-top; the image's could not be read (%s)" % how)
    if n is None:
        raise Refused("the image's top power step could not be read (%s): name it with --steps-top N; it is never "
                      "assumed" % how)
    STEPS = TUNE_KEEP = n
    return "power steps 1-%d, level %d - step: %s" % (n, n, how)


def split_expr(e):
    """'file.c'::var.a.b -> ("'file.c'::var", "var", ["a", "b"])."""
    m = re.fullmatch(r"((?:'[^']+'::)?)(\w+)((?:\.\w+)*)", e)
    if not m:
        return e, None, []
    return m.group(1) + m.group(2), m.group(2), [x for x in m.group(3).split(".") if x]


def ptype_offset(text, member):
    """The offset of a top-level member in gdb's `ptype /o` print, or None."""
    for ln in text.splitlines():
        m = re.match(r"/\*\s*(\d+)\s*\|\s*\d+\s*\*/ {4}\S.*?\b(\w+)(?:\[[^\]]*\])*;\s*$", ln)
        if m and m.group(2) == member:
            return int(m.group(1))
    return None


def gdb_fields(exe, elf, items):
    """One gdb run for every field asked: ({key: (address, size) or None}, [the keys gdb answered "not located
    in memory" for]). Each field is asked as gdb's address of the expression, and, for an LTO file-static gdb
    can't place (hf-rows-3), as the symbol table's address of the one variable of that name whose size is
    gdb's sizeof (never the first `.lto_priv` that matches) plus the members' offsets by `ptype /o`. When
    both answer they must agree. Answers are on stdout in the order asked; a slow gdb is waited for up to
    gdb_timeout_s() and then refused, never read as a miss."""
    argv = [exe, "-batch", "-nx", "-iex", "set debuginfod enabled off"]
    for i, (k, e) in enumerate(items):
        var, _, mem = split_expr(e)
        cmds = [("a", "print/x &(%s)" % e), ("s", "print sizeof(%s)" % e)]
        if mem:
            cmds.append(("v", "print sizeof(%s)" % var))
            if e.startswith("'"):     # fix-runner-2: the static's declared type in each file, for lto_fields
                cmds.append(("i", "info variables -q ^%s$" % split_expr(e)[1]))
            cmds += [("p%d" % j, "ptype /o %s" % ".".join([var] + mem[:j])) for j in range(len(mem))]
        for tag, c in cmds:
            argv += ["-ex", "echo @@%d:%s\\n" % (i, tag), "-ex", c]
    t = gdb_timeout_s()
    try:
        p = subprocess.run(argv + [elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=t,
                           env=dict(os.environ, DEBUGINFOD_URLS=""))
    except subprocess.TimeoutExpired:
        raise Refused("gdb took longer than %g s on %s: no field is read as missing for that; run it again "
                      "when the machine is less busy" % (t, elf))
    parts = re.split(r"^@@(\d+):(\w+)$", p.stdout, flags=re.M)
    got = {(int(parts[i]), parts[i + 1]): parts[i + 2] for i in range(1, len(parts) - 2, 3)}
    syms = None
    out, again = {}, []
    for i, (k, e) in enumerate(items):
        seg = got.get((i, "a"), "")
        a = re.search(r"= (?:\([^)]*\) )?0x([0-9a-f]+)", seg)
        s = re.search(r"= ([0-9]+)\s*$", got.get((i, "s"), ""), flags=re.M)
        direct = int(a.group(1), 16) if a else None
        size = int(s.group(1)) if s else None
        var, base, mem = split_expr(e)
        v = re.search(r"= ([0-9]+)\s*$", got.get((i, "v"), ""), flags=re.M) if mem else s
        offs = [ptype_offset(got.get((i, "p%d" % j), ""), m) for j, m in enumerate(mem)]
        by_nm = None
        if base and v and None not in offs:
            syms = nm_sized(elf) if syms is None else syms
            c = [x for n, xs in syms.items() if n == base or re.fullmatch(re.escape(base) + r"\.lto_priv\.\d+", n)
                 for x in xs if x[1] == int(v.group(1))]
            if len(c) == 1:
                by_nm = c[0][0] + sum(offs)
        why = ""
        if direct is not None and by_nm is not None and direct != by_nm:
            addr, why = None, "gdb gives 0x%08x and the symbol table 0x%08x" % (direct, by_nm)
        else:
            addr = direct if direct is not None else by_nm
        ok = addr is not None and size and 1 <= size <= 4 and any(lo <= addr < hi for lo, hi in run.RAM_SPANS)
        out[k] = (addr, size) if ok else None
        if not ok:
            MISSED[k] = why or ("gdb: %s" % (seg.strip().splitlines() or ["no answer"])[0][:120])
            if NOT_IN_MEMORY in seg:
                again.append(k)
    late = [(i, k, e) for i, (k, e) in enumerate(items) if out[k] is None and e.startswith("'")]
    if late:
        for k, v in lto_fields(exe, elf, late, got, nm_sized(elf) if syms is None else syms).items():
            out[k] = v
            MISSED.pop(k, None)
            if k in again:
                again.remove(k)
    return out, again


def gdb_batch(argv, elf):
    """gdb's answers to argv's `echo @@n:tag` commands: {(n, tag): text}; a slow gdb is refused, never a miss."""
    t = gdb_timeout_s()
    try:
        p = subprocess.run(argv + [elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=t,
                           env=dict(os.environ, DEBUGINFOD_URLS=""))
    except subprocess.TimeoutExpired:
        raise Refused("gdb took longer than %g s on %s: no field is read as missing for that; run it again "
                      "when the machine is less busy" % (t, elf))
    parts = re.split(r"^@@(\d+):(\w+)$", p.stdout, flags=re.M)
    return {(int(parts[i]), parts[i + 1]): parts[i + 2] for i in range(1, len(parts) - 2, 3)}


def static_type(text, path, base):
    """The type the file `path` declares its static `base` with, from gdb's `info variables -q ^base$`, or None."""
    cur, out = None, []
    for ln in text.splitlines():
        m = re.fullmatch(r"File (.+):", ln.strip())
        if m:
            cur = os.path.basename(m.group(1))
            continue
        m = re.fullmatch(r"\d+:\s+(?:static\s+)?(.+?)\s*\b%s;" % re.escape(base), ln.strip())
        if m and cur == os.path.basename(path):
            out.append(m.group(1))
    return out[0] if len(out) == 1 else None


def lto_fields(exe, elf, late, got, syms):
    """fix-runner-2: a file-static's field gdb can't read by its file-scoped name. With LTO each file's static NAME
    is a NAME.lto_priv.N in the symbol table, which gdb gives no type, and gdb may read 'file.c'::NAME as another
    file's (the sitting image: 'pmr171_uikeys_glue.c'::st as the APRS glue's 1-byte st). The file's declared type
    comes from `info variables`; the field is the member path, read by a cast, on the one NAME or NAME.lto_priv.N
    whose symbol-table size is that type's. None or more than one such static: the field is not found."""
    plan = []
    for i, k, e in late:
        _, base, mem = split_expr(e)
        path = e[1:e.index("'", 1)]
        ty = static_type(got.get((i, "i"), ""), path, base) if base and mem else None
        names = sorted(n for n in syms if n == base or re.fullmatch(re.escape(base) + r"\.lto_priv\.\d+", n))
        if ty and names:
            plan.append((k, ty, base, mem, names))
        elif mem:
            MISSED[k] = MISSED.get(k, "") + ("; no %s in the symbol table" % base if ty else
                                             "; no one declared type for %s in %s" % (base, path))
    if not plan:
        return {}
    argv = [exe, "-batch", "-nx", "-iex", "set debuginfod enabled off"]
    for j, (k, ty, base, mem, names) in enumerate(plan):
        argv += ["-ex", "echo @@%d:t\\n" % j, "-ex", "print sizeof(%s)" % ty]
        for c, n in enumerate(names):
            x = "(*(%s *)&'%s').%s" % (ty, n, ".".join(mem))
            argv += ["-ex", "echo @@%d:a%d\\n" % (j, c), "-ex", "print/x &(%s)" % x,
                     "-ex", "echo @@%d:s%d\\n" % (j, c), "-ex", "print sizeof(%s)" % x]
    got2 = gdb_batch(argv, elf)
    out = {}
    for j, (k, ty, base, mem, names) in enumerate(plan):
        t = re.search(r"= ([0-9]+)\s*$", got2.get((j, "t"), ""), flags=re.M)
        hits = []
        for c, n in enumerate(names):
            a = re.search(r"= (?:\([^)]*\) )?0x([0-9a-f]+)", got2.get((j, "a%d" % c), ""))
            s = re.search(r"= ([0-9]+)\s*$", got2.get((j, "s%d" % c), ""), flags=re.M)
            if t and a and s and any(sz == int(t.group(1)) and at <= int(a.group(1), 16) < at + sz
                                     for at, sz in syms[n]):
                hits.append((int(a.group(1), 16), int(s.group(1))))
        if len(hits) == 1 and 1 <= hits[0][1] <= 4 and any(lo <= hits[0][0] < hi for lo, hi in run.RAM_SPANS):
            out[k] = hits[0]
        elif not t:
            MISSED[k] = MISSED.get(k, "") + "; gdb gives no size for %s" % ty
        elif len(hits) > 1:
            MISSED[k] = MISSED.get(k, "") + "; %d statics named %s have %s's size, %s bytes: not told apart" % (
                len(hits), base, ty, t.group(1))
        else:
            MISSED[k] = MISSED.get(k, "") + "; none of the %d statics named %s has %s's size, %s bytes%s" % (
                len(names), base, ty, t.group(1), ", or its member is no 1 to 4 bytes in RAM" if hits else "")
    return out


def key_deadline(sp):
    """Seconds from the key-up to the row's "still keyed: unkey now": its key time, plus KEY_GRACE_S."""
    t = sp["hold"]
    if sp.get("trip") and sp["trip"][2] < 10 ** 9:
        t = max(t, sp["trip"][2] / 1000.0)
    return t + KEY_GRACE_S


def settings_by_id(elf, rows_dir, ids):
    """{id: (address, label, lo, hi)} for settings ids in this ELF, by gdb, cached by the ELF's hash: the
    address from the store's descriptor (ConfigEntryInfo: the RAM value the store loads), the label and
    range from the settings table (st_table), as the firmware names it. An id in either table only is left out."""
    h = hashlib.sha256(open(elf, "rb").read()).hexdigest()[:16]
    cache = os.path.join(rows_dir, "settings-%s.json" % h)
    if os.path.exists(cache):
        with open(cache) as f:
            c = json.load(f)
        if {str(i) for i in ids} <= set(c):
            return {int(k): tuple(v) for k, v in c.items() if v}
    exe = gdb_exe()
    if not exe:
        raise Refused("no gdb on PATH to find settings %s" % ", ".join(str(i) for i in ids))
    argv = [exe, "-batch", "-nx", "-iex", "set debuginfod enabled off", "-ex", "set print elements unlimited",
            "-ex", "set print repeats unlimited", "-ex", "set print pretty off",
            "-ex", "echo @@0\\n", "-ex", "print ConfigEntryInfo", "-ex", "echo @@1\\n", "-ex", "print st_table"]
    try:
        p = subprocess.run(argv + [elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=300,
                           env=dict(os.environ, DEBUGINFOD_URLS=""))
    except subprocess.TimeoutExpired:
        raise Refused("gdb took longer than 300 s on %s" % elf)
    parts = re.split(r"^@@(\d+)$", p.stdout, flags=re.M)
    got = {int(parts[i]): parts[i + 1] for i in range(1, len(parts) - 1, 2)}
    out = {}
    for i in ids:
        a = re.search(r"\bid = %d, val_ptr = (?:\([^)]*\) )?0x([0-9a-f]+)" % i, got.get(0, ""))
        t = re.search(r"\{key = %d, [^{}]*?\blo = (-?\d+), hi = (-?\d+), [^{}]*?\blabel = 0x[0-9a-f]+ \"([^\"]*)\""
                      % i, got.get(1, ""))
        ok = a and t and any(lo <= int(a.group(1), 16) < hi for lo, hi in run.RAM_SPANS)
        out[str(i)] = [int(a.group(1), 16), t.group(3), int(t.group(1)), int(t.group(2))] if ok else None
    os.makedirs(rows_dir, exist_ok=True)
    with open(cache, "w") as f:
        json.dump(out, f)
    return {int(k): tuple(v) for k, v in out.items() if v}


def setting_text(s, v):
    return ("on" if v else "off") if (s[2], s[3]) == (0, 1) else "%d W" % v


def field(reads, f):
    if f is None:
        return None
    for a, w, v in reads:
        if a == f[0] and w == 1 and len(v) >= f[1]:
            return sum(b << 8 * i for i, b in enumerate(v[:f[1]]))
    return None


def adb(serial, *cmd):
    exe = shutil.which("adb")
    if not exe:
        raise Refused("adb not found on PATH, and --phone asks for the phone guard")
    try:
        p = subprocess.run([exe, "-s", serial, "shell"] + list(cmd), stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        raise Refused("adb took longer than 30 s")
    return p.returncode, p.stdout


def phone_guard(args):
    """The app under test has the window focus and no call is active; refused otherwise."""
    if not args.phone:
        return "phone: none in this row"
    rc, out = adb(args.phone, "dumpsys", "window")
    focus = [l.strip() for l in out.splitlines() if "mCurrentFocus" in l]
    if rc != 0 or not focus or args.app not in focus[0]:
        raise Refused("phone guard: %s does not have the focus" % args.app)
    rc, out = adb(args.phone, "dumpsys", "telephony.registry")
    states = re.findall(r"mCallState=(\d+)", out)
    if rc != 0 or not states or any(s != "0" for s in states):
        raise Refused("phone guard: a call is active, or the call state could not be read")
    return "phone: %s has the focus, no call active" % args.app


class Row:
    def __init__(self, args):
        self.args, self.spec = args, ROWS[args.n]
        os.makedirs(args.rows_dir, exist_ok=True)
        stamp = run.utc("%Y%m%dT%H%M%SZ")
        self.path = os.path.join(args.rows_dir, "row-%02d-%s.txt" % (args.n, stamp))
        k = 2
        while os.path.exists(self.path):
            self.path = os.path.join(args.rows_dir, "row-%02d-%s.%d.txt" % (args.n, stamp, k))
            k += 1
        self.lines, self.summary, self.fails = [], [], []
        self.rec = run.Record(args.runs_dir, "tx-row-%02d" % args.n)

    def add(self, *lines, show=False):
        """show: printed at once, so a warning reaches the person while keyed, and kept for the record."""
        self.lines.extend(lines)
        if show:
            self.summary.extend(lines)
            print("\n".join(lines), flush=True)
        self.flush()

    def fail(self, line):
        """A check that failed: printed at once; the row exits 3."""
        self.fails.append(line)
        self.add(line, show=True)

    def check(self, line, ok):
        self.add(line, show=True) if ok else self.fail(line)

    def flush(self):
        with open(self.path, "w") as f:
            f.write("\n".join(self.lines) + "\n")

    def sub(self, title, argv):
        """One of run.py's own rows in this process; its printed lines and its record go in the file."""
        if self.args.swd_khz:
            argv = argv + ["--swd-khz", str(self.args.swd_khz)]
        argv = argv + ["--probe-type", self.args.probe_type] + (
            ["--probe-serial", self.args.probe_serial] if self.args.probe_serial else [])
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = run.main(argv + ["--runs-dir", self.args.runs_dir])
        out = buf.getvalue().rstrip().splitlines()
        self.add("== %s (run.py %s): exit %d" % (title, " ".join(argv), code), *out)
        rp = [l.split("record: ", 1)[1] for l in out if l.startswith("record: ")]
        if rp and os.path.exists(rp[-1]):
            with open(rp[-1]) as f:
                self.add("-- its record:", f.read().rstrip())
        return code, out

    def session(self, title, cmds):
        for c in cmds:
            if not run.READ_FORMS.fullmatch(c):
                raise Refused("internal: %r is not a read" % c)
        pids = run.other_openocd()
        if pids:
            raise Refused("another openocd started (pid %s)" % ", ".join(pids))
        rc, out = run.openocd(cmds, 60, self.rec, title)
        if rc != 0:
            raise run.RunError("openocd failed: %s" % run.first_error(out))
        return run.parse_reads(out)


def txl_state(reads, txl, n=run.TXL_WORDS):
    w = run.words_at(reads, txl, n, 0)
    if w is None or w[0] not in (run.TXL_MAGIC, run.TXL_MAGIC_15):   # txlast-raw: TXL3 keeps TXL2's 15 words
        raise run.RunError("the read of %s missing or without its magic" % run.TXL_SYM)
    return w


def as_float(v):
    return None if v is None else struct.unpack("<f", struct.pack("<I", v))[0]


def curve_of(row, reads, f):
    """meter-fit-4: the image's live counts curve ((rest, a, b), meter scale), or None with a line saying why."""
    c = [as_float(field(reads, f.get(k))) for k in CURVE_FIELDS]
    if None in c:
        row.add("curve: no pmr171_meter_curve_live in this image (one before meter-fit-4): the scale advice is "
                "against the stock's watts (TXL fwd_mw), as before", show=True)
        return None
    if not c[1] > 0:
        row.add("curve: the meter row has none: the scale advice is against the stock's watts", show=True)
        return None
    if row.spec["hz"] >= HF_TOP_HZ:
        row.add("curve: not used at V/UHF: the scale advice is against the stock's watts", show=True)
        return None
    s = field(reads, f.get("meter_scale"))
    row.add("curve: rest %d, a %.4g, b %.4g; meter scale %s" % (c[0], c[1], c[2], "not read" if s is None else s),
            show=True)
    return c, s


def exp_rows(reads, exps):
    w = run.words_at(reads, exps, run.EXPS_WORDS, 0) if exps is not None else None
    return None if w is None else [w[1 + i // 2] >> 16 * (i % 2) & 0xFFFF for i in range(8)]


def owner_notes(args):
    """No radio: the owner's meter reading or a note added to a row file, and the row's check."""
    path = args.row_file
    if not path or not os.path.exists(path):
        raise Refused("--owner-watts, --owner-swr and --note need --row-file, an existing row file")
    m = re.search(r"row-(\d\d)-", os.path.basename(path))
    if not m or int(m.group(1)) != args.n:
        raise Refused("%s is not a file of row %d" % (path, args.n))
    text = open(path).read()
    out = []
    sc = re.findall(r"^meter scale %: (\d+)$", text, flags=re.M)
    if args.note:
        out.append("note: %s" % args.note)
    if args.owner_swr is not None:
        if not 1.0 <= args.owner_swr <= 99:
            raise Refused("--owner-swr %s: an SWR is 1.0 or more" % args.owner_swr)
        out.append("owner SWR: %.2f" % args.owner_swr)
    if args.owner_watts is not None:
        out.append("owner watts: %.2f" % args.owner_watts)
        pf = re.findall(r"^peak forward W: ([0-9.]+)$", text, flags=re.M)
        cf = re.findall(r"^curve forward W: ([0-9.]+)$", text, flags=re.M)   # meter-fit-4
        sf = re.findall(r"^shown forward W: ([0-9.]+)$", text, flags=re.M)
        if cf or pf:
            if cf:
                c = float(cf[-1])
                out.append("ratio owner / curve forward: %s" % ("%.3f" % (args.owner_watts / c) if c else "no forward"))
                ours = float(sf[-1]) if sf else c
                if sf:
                    out.append("ratio owner / shown forward: %s" % ("%.3f" % (args.owner_watts / ours) if ours else "no forward"))
            else:
                ours = float(pf[-1])
                out.append("no curve figure in the row: the ratio is against the stock's watts (TXL fwd_mw)")
                out.append("ratio owner / peak forward: %s" % ("%.3f" % (args.owner_watts / ours) if ours else "no forward"))
                # the peak forward is the meter's, times the scale saved then: the ratio at x1 is what a scale needs
                out.append("ratio owner / forward at x1 (meter scale %s %%): %s" % (
                    sc[-1], "%.3f" % (args.owner_watts / ours * int(sc[-1]) / 100.0) if ours else "no forward")
                    if sc else "ratio at x1: the meter scale at the key-up is not in the file")
            if ROWS[args.n].get("within") and args.owner_watts:
                d = abs(ours - args.owner_watts) / args.owner_watts
                out.append("check: ours %.2f W within %d %% of the owner's: %s (%.1f %%)"
                           % (ours, ROWS[args.n]["within"] * 100, "yes" if d <= ROWS[args.n]["within"] else "no", d * 100))
        else:
            out.append("no peak forward in the file: the row did not reach its unkey")
    with open(path, "a") as f:
        f.write("\n".join(out) + "\n")
    if ROWS[args.n].get("ratios"):
        out += ratio_lines(args.rows_dir)
        with open(path, "a") as f:
            f.write("\n".join(out[-2:]) + "\n")
    if ROWS[args.n].get("against"):
        out += against_lines(args.rows_dir, ROWS[args.n]["against"], args.owner_watts)
    return 0, out


def newest(rows_dir, n, pattern):
    for p in sorted((f for f in os.listdir(rows_dir) if f.startswith("row-%02d-" % n)), reverse=True):
        v = re.findall(pattern, open(os.path.join(rows_dir, p)).read(), flags=re.M)
        if v:
            return float(v[-1])
    return None


def newest_ratio(rows_dir, n):
    """meter-fit-4: row n's newest ratio and what it is against: (\"curve\" or \"peak\", ratio), or None."""
    for p in sorted((f for f in os.listdir(rows_dir) if f.startswith("row-%02d-" % n)), reverse=True):
        v = re.findall(r"^ratio owner / (peak|curve) forward: ([0-9.]+)$", open(os.path.join(rows_dir, p)).read(),
                       flags=re.M)
        if v:
            return v[-1][0], float(v[-1][1])
    return None


def ratio_lines(rows_dir):
    got = [newest_ratio(rows_dir, n) for n in (5, 6, 7, 8)]
    if None in got:
        return ["ratios: rows %s have no owner's reading yet" % ", ".join(str(n) for n, r in zip((5, 6, 7, 8), got) if r is None),
                "scale: not worked out"]
    kinds = {k for k, _ in got}
    if len(kinds) > 1:
        return ["ratios: rows 5-8 mix the curve's watts and the stock's: run them again on one image",
                "scale: not worked out"]
    rs = [r for _, r in got]
    if kinds == {"curve"}:        # runner-21dec (aramder on #199): with the curve no scale is advised or saved
        sh = [newest(rows_dir, n, r"^ratio owner / shown forward: ([0-9.]+)$") for n in (5, 6, 7, 8)]
        ms = [newest(rows_dir, n, r"^curve: rest .*; meter scale (\d+)$") for n in (5, 6, 7, 8)]
        good = None not in sh and ms == [100.0] * 4 and all(abs(r - 1) <= 0.10 for r in sh)
        return ["ratios owner / shown rows 5-8: %s, at meter scale %s: the shown watts within 10 %% of the owner's "
                "meter at 100 %%: %s" % (", ".join("-" if r is None else "%.3f" % r for r in sh),
                                         ", ".join("-" if s is None else "%d" % s for s in ms), "yes" if good else "no"),
                "scale: none to save on an image with the curve: a good result is the shown watts agreeing with the "
                "owner's meter at 100 %"]
    # hf-rows-hz: the stock's watts carry the meter scale saved at the key-up: the ratio at x1 is what a scale needs
    rs = [newest(rows_dir, n, r"^ratio owner / forward at x1 \(meter scale \d+ %\): ([0-9.]+)$") for n in (5, 6, 7, 8)]
    if None in rs:
        return ["ratios: rows %s have no owner's reading with the meter scale yet" % ", ".join(str(n) for n, r in zip((5, 6, 7, 8), rs) if r is None),
                "scale: not worked out"]
    mean = sum(rs) / 4
    agree = all(abs(r - mean) <= 0.10 * mean for r in rs)
    scale = int(round(mean * 10)) * 10
    lo, hi = METER_SCALE_RANGE
    return ["ratios rows 5-8: %s, mean %.3f, %s within 10 %%" % (", ".join("%.3f" % r for r in rs), mean,
                                                                 "all" if agree else "not all"),
            "scale (the plan's mean x 100, to the nearest 10): %s"
            % ("none, the ratios disagree" if not agree else
               "%d, at x1: outside the meter scale's %d-%d %%, not saved" % (scale, lo, hi) if not lo <= scale <= hi else
               "%d, at x1: save it as the meter scale (setting 876)" % scale)]


def against_lines(rows_dir, n, watts):
    other = newest(rows_dir, n, r"^owner watts: ([0-9.]+)$")
    if other is None or watts is None:
        return ["against row %d: no owner's reading in one of the two rows" % n]
    return ["against row %d: %.2f W here, %.2f W there (%+.1f %%)" % (n, watts, other, (watts - other) / other * 100 if other else 0)]


def elf_sha(path):
    try:
        with open(path, "rb") as f:
            return hashlib.sha256(f.read()).hexdigest()
    except OSError as e:
        raise Refused("the ELF could not be read for its SHA-256 (%s)" % e)


def started_at(t):
    """The row's start time written inside it (do_row's "started" line), as seconds since the epoch; or None."""
    m = re.findall(r"^started (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) UTC$", t, flags=re.M)
    if not m:
        return None
    return calendar.timegm(time.strptime(m[0], "%Y-%m-%d %H:%M:%S"))


def unscaled_w(w, scale):
    """The row file's peak forward (watts with the meter scale in it) in the firmware's own watts."""
    return w * 100.0 / scale


def base_reason(t, antenna, sha, now):
    """Why a row file can't stand behind a later key-up, apart from its SWR (None: it can), and its key-up
    count when it can: the antenna, a passed result, its start time and age, the ELF, the key-up count."""
    ant = re.findall(r"^antenna: (.*)$", t, flags=re.M)
    if not ant or ant[-1] != antenna:
        return "its antenna is %r" % (ant[-1] if ant else None), None
    if not re.search(r"^result: passed$", t, flags=re.M):
        return "no passed result line (the row stopped before its end, or a check failed)", None
    at = started_at(t)
    if at is None:
        return "no start time inside it", None
    if at > now + CONFIRM_FUTURE_S:
        return "its start time is in the future", None
    if now - at > CONFIRM_MAX_AGE_S:
        return "%d min old, over the %d min limit" % ((now - at) // 60, CONFIRM_MAX_AGE_S // 60), None
    es = re.findall(r"^ELF SHA-256: ([0-9a-f]{64})$", t, flags=re.M)
    if not es:
        return "no ELF SHA-256 inside it", None
    if es[-1] != sha:
        return "made with another image (ELF SHA-256 %s, this one %s)" % (es[-1][:16], sha[:16]), None
    ku = re.findall(r"^key-ups since start: (\d+)$", t, flags=re.M)
    if not ku:
        return "no key-up count inside it", None
    return None, int(ku[-1])


def confirm_reason(t, antenna, sha, now, confirming=False):
    """Why a step-1 row file (confirming: a row-23 file) can't confirm the SWR (None: it can), and its
    (SWR, key-up count) when it can; (None, key-up count) when it read under the meter's floor."""
    why, ku = base_reason(t, antenna, sha, now)
    if why is not None:
        return why, None
    own = re.findall(r"^owner SWR: ([0-9.]+)$", t, flags=re.M)
    swr = re.findall(r"^SWR: ([0-9.]+)$", t, flags=re.M)
    fw = re.findall(r"^peak forward W: ([0-9.]+)$", t, flags=re.M)
    rf = re.findall(r"^reflected W: ([0-9.]+)$", t, flags=re.M)
    sc = re.findall(r"^meter scale %: (\d+)$", t, flags=re.M)
    if not swr or not fw or not rf:
        return "no SWR read inside it", None
    if not sc:
        return "no meter scale inside it: its peak forward can't be set against the floor", None
    scale, lo, hi = int(sc[-1]), METER_SCALE_RANGE[0], METER_SCALE_RANGE[1]
    if not lo <= scale <= hi:
        return "its meter scale %d %% is outside %d-%d %%" % (scale, lo, hi), None
    x1 = unscaled_w(float(fw[-1]), scale)
    if x1 * 1000 < FWD_FLOOR_MW:
        return ("forward too low to measure SWR (peak forward %.2f W%s, under %.2f W); %s"
                % (float(fw[-1]), "" if scale == 100 else ", %.3f W at x1 by the meter scale %d %%" % (x1, scale),
                   FWD_FLOOR_MW / 1000.0,
                   "row %d at step %d must confirm instead (a typed --owner-swr can't stand in for a reading "
                   "this key-up didn't make)" % (CONFIRM_ROW, ROWS[CONFIRM_ROW]["step"])
                   if not confirming else "no SWR at this step either")), \
            (None, ku)
    if float(rf[-1]) > float(fw[-1]):
        return ("more reflected than forward: no SWR; check the antenna and the tuner (a typed --owner-swr can't "
                "stand in for ours)"), None
    if not re.search(r"^SWR valid: yes$", t, flags=re.M):
        return "its SWR is not valid", None
    if confirming:
        if not own:
            return ("no owner's SWR inside it: at step %d our SWR counts only beside the owner's outside meter "
                    "(run.py tx-row %d --owner-swr S --row-file FILE)" % (ROWS[CONFIRM_ROW]["step"], CONFIRM_ROW)), None
    # the worse of ours and the owner's wherever both are in the file (Aram's review of PR #70, round 4: a typed
    # 1.3 had replaced the radio's own valid 14.0)
    return None, (max(float(swr[-1]), float(own[-1])) if own else float(swr[-1]), ku)


def swr_skip(row):
    """--swr-skip-owner (the owner, at the radio, said to go on with no SWR reading at step 1): skips only the
    gate of the first row above step 1 keyed after the newest step-1 row (row 2, 3 or 4) into this antenna on
    this band, and only when that step-1 row read no SWR. The step-1 row must count in every other way, and its
    key-up count is still checked against the radio's. True: skipped; False: the step-1 row has an SWR reading,
    so the gate runs. Reads the row files only; nothing is sent."""
    sp, a = row.spec, row.args
    if not a.owner_watching:
        raise Refused("--swr-skip-owner needs --owner-watching: only the owner at the radio says to go on")
    band = [b for b in TX_BANDS if b[0] <= sp["hz"] <= b[1]][0]
    sha, now = elf_sha(a.elf), time.time()
    head = "--swr-skip-owner at row %d (step %d)" % (sp["n"], sp["step"])
    top = ROWS[CONFIRM_ROW]["step"]
    if sp["step"] > top:
        # review of #70 (17 Dec 2026), M3: row 23 at step 11 exists to confirm the SWR when step 1 reads no forward;
        # the skip never takes a row past it
        raise Refused("%s: the skip reaches only step %d (row %d confirms the SWR there); this row keeps its SWR gate"
                      % (head, top, CONFIRM_ROW))
    s1, above = [], []
    for p in os.listdir(a.rows_dir):
        m = re.match(r"row-(\d\d)-(\d{8}T\d{6}Z)", p)
        if not m or int(m.group(1)) not in ROWS or not band[0] <= ROWS[int(m.group(1))]["hz"] <= band[1]:
            continue
        n, t = int(m.group(1)), open(os.path.join(a.rows_dir, p)).read()
        at = started_at(t)
        if n in CONFIRM_ROWS:
            ant = re.findall(r"^antenna: (.*)$", t, flags=re.M)
            if ant and ant[-1] == a.antenna:
                s1.append(((at or 0, p), p, n, t))
        elif ROWS[n]["step"] > 1 and re.search(r"^keyed: key-up", t, flags=re.M):
            above.append((at, p))
    if not s1:
        raise Refused("%s: the skip is for a step-1 key-up (row 2, 3 or 4) into %r on %s that read no SWR; none in %s"
                      % (head, a.antenna, band[2], a.rows_dir))
    key, p, n, t = max(s1)
    why, ku = base_reason(t, a.antenna, sha, now)
    if why is not None:
        raise Refused("%s: the newest step-1 row on %s, %s, does not count: %s" % (head, band[2], p, why))
    used = sorted(q for at, q in above if at is None or at >= key[0])
    if used:
        raise Refused("%s: the skip covers only the first row above step 1 after the step-1 row %s, and %s keyed "
                      "above step 1 since: this row keeps its SWR gate" % (head, p, used[-1]))
    swr_why, _ = confirm_reason(t, a.antenna, sha, now)
    if swr_why is not None and swr_why.startswith("more reflected than forward"):
        # review-70 L3: a fault to check, not a reading too small to make; the skip doesn't cover it. Under the
        # forward floor more reflected than forward is expected: test.11's reflected reads a fixed 22-25 mW into a
        # good load (#15, 18 Dec 2026) while forward sits at its 10 mW floor, so the floor's reason comes first
        raise Refused("%s: the step-1 row %s read more reflected than forward: check the antenna and the tuner; "
                      "the skip doesn't cover that, and this row keeps its SWR gate" % (head, p))
    if swr_why is None:
        row.add("%s not used: the step-1 row %s has an SWR reading, so the gate runs" % (head, p), show=True)
        return False
    if not swr_why.startswith("forward too low"):
        # review of #70 (17 Dec 2026), M2: the skip is for a reading too small to make, nothing else: an SWR that
        # isn't valid, or no meter scale to set the forward against, keeps the gate
        raise Refused("%s: the step-1 row %s doesn't count for the skip: %s; this row keeps its SWR gate"
                      % (head, p, swr_why))
    row.add("antenna and SWR before step %d: not confirmed; skipped on the owner's word (--swr-skip-owner), the "
            "first row above step 1 after the step-1 row %s (row %d), which read no SWR: %s" % (sp["step"], p, n, swr_why),
            show=True)
    row.add("step-1 row: %d min old (limit %d), passed, same ELF (SHA-256 %s); its key-up count %d, checked against "
            "the radio's before the key-up" % ((now - key[0]) // 60, CONFIRM_MAX_AGE_S // 60, sha[:16], ku), show=True)
    row.swr_keyups, row.swr_skipped = ku, True
    return True


def swr_confirm(row):
    """A key-up above step 1 needs a step-1 key-up (rows 2-4) into the same antenna on the same band, finished
    with a passed result, under CONFIRM_MAX_AGE_S old, made with this ELF, with an SWR (ours over the forward
    floor, or the owner's) at most SWR_CONFIRM_MAX; the newest such counts. Sets row.swr_keyups, which the
    state read checks later. Reads the row files only; nothing is sent."""
    sp, a = row.spec, row.args
    if a.swr_skip_owner and swr_skip(row):
        return
    band = [b for b in TX_BANDS if b[0] <= sp["hz"] <= b[1]][0]
    sha, now = elf_sha(a.elf), time.time()
    # the step-1 rows, and row 23's for the rows above it, on this band; the newest into this antenna, by
    # the start time inside it, decides, counted or not (Aram's review of PR #70: a newer failed row into
    # the same antenna was passed over for an older good one)
    use = CONFIRM_ROWS if sp.get("confirm") else CONFIRM_ROWS + (CONFIRM_ROW,)
    seen = []
    for p in os.listdir(a.rows_dir):
        m = re.match(r"row-(\d\d)-(\d{8}T\d{6}Z)", p)
        if not m or int(m.group(1)) not in use or not band[0] <= ROWS[int(m.group(1))]["hz"] <= band[1]:
            continue
        t = open(os.path.join(a.rows_dir, p)).read()
        n = int(m.group(1))
        why, got = confirm_reason(t, a.antenna, sha, now, n == CONFIRM_ROW)
        seen.append((why is None or not why.startswith("its antenna is"), (started_at(t) or 0, p), p, n, why, got))
    head = ("row %d keys at step %d: first a step-1 key-up (row 2, 3 or 4) into %r on %s with a valid SWR read"
            % (sp["n"], sp["step"], a.antenna, band[2]))
    if not seen:
        raise Refused("%s; none in %s" % (head, a.rows_dir))
    _, key, p, n, why, got = max(seen)
    under = why is not None and why.startswith("forward too low") and n in CONFIRM_ROWS
    if sp.get("confirm") and under:
        # row 23 itself: the step-1 row read under the floor; this key-up is the confirmation
        swr, ku = None, got[1]
    elif why is not None:
        raise Refused("%s; the newest %s on %s, %s, does not count: %s"
                      % (head, "step-1 row" if n in CONFIRM_ROWS else "row %d" % n, band[2], p, why))
    else:
        swr, ku = got
    if swr is None:
        row.add("antenna and SWR before step %d: step 1 into %r read under the meter's floor (row %d, %s); this "
                "row's SWR, with the owner's, is the confirmation" % (sp["step"], a.antenna, n, p), show=True)
        row.add("step-1 row: %d min old (limit %d), passed, same ELF (SHA-256 %s); its key-up count %d, checked "
                "against the radio's before the key-up" % ((now - key[0]) // 60, CONFIRM_MAX_AGE_S // 60, sha[:16], ku),
                show=True)
        row.swr_keyups = ku
        return
    if swr > SWR_CONFIRM_MAX:
        raise Refused("the SWR at step %d into %r was %.2f (row %d, %s): over %.1f; check the antenna and the "
                      "tuner first" % (ROWS[n]["step"], a.antenna, swr, n, p, SWR_CONFIRM_MAX))
    row.add("antenna and SWR before step %d: SWR %.2f at step %d into %r (row %d, %s)"
            % (sp["step"], swr, ROWS[n]["step"], a.antenna, n, p), show=True)
    row.add("%s: %d min old (limit %d), passed, same ELF (SHA-256 %s); its key-up count %d, checked "
            "against the radio's before the key-up" % ("step-1 row" if n in CONFIRM_ROWS else "row %d" % n,
                                                       (now - key[0]) // 60, CONFIRM_MAX_AGE_S // 60, sha[:16], ku),
            show=True)
    row.swr_keyups = ku


def row_step(sp, reads, f):
    """The step the row keys at: ts.power_level; TUNE's (row 16) ts.tune_power_level unless that keeps the
    current level. (step or None, the field read, its value); a field not read refuses."""
    if STEPS is None:
        raise Refused("the image's top power step is not set: set_steps_top() first (runner-30)")
    v, src = field(reads, f["step"]), FIELDS["step"]
    if v is None:
        raise Refused("the power step could not be read (%s)" % src)
    if sp.get("tune"):
        t = field(reads, f["tune"])
        if t is None:
            raise Refused("TUNE's power level could not be read (%s)" % FIELDS["tune"])
        if t != TUNE_KEEP:
            v, src = t, FIELDS["tune"]
    return (STEPS - v if v < STEPS else None), src, v


def guards(row, st, f):
    """The state read before any key-up; a refusal names the first guard that fails."""
    sp, a = row.spec, row.args
    step, src, step_v = row_step(sp, st, f)
    row.add("power step read back: %s (%s = %d)" % (step, src, step_v), show=True)
    if step is None or step != sp["step"]:
        raise Refused("power step %s, the row needs step %d: set it first" % (step, sp["step"]))
    txrx = field(st, f["txrx"])
    if txrx is None or txrx != 0:
        raise Refused("the radio is not in receive (%s = %s)" % (FIELDS["txrx"], txrx))
    split = field(st, f["split"])
    if split is None:
        raise Refused("split could not be read (%s)" % FIELDS["split"])
    if split & SPLIT_BIT:
        raise Refused("split is on (%s = 0x%02x): the row keys on the dial; turn split off" % (FIELDS["split"], split))
    xit = field(st, f.get("xit"))
    if xit is None:
        raise Refused("XIT could not be read (%s)" % FIELDS["xit"])
    if xit == UK_RX_XIT:
        raise Refused("XIT is on (%s = %d): the key-up would move off the dial; press R/X until RIT and XIT are off"
                      % (FIELDS["xit"], xit))
    for i, s in sorted(getattr(row, "settings", {}).items(), reverse=True):
        v = field(st, (s[0], 1))
        row.add("%s (setting %d): %s" % (s[1], i, "not read" if v is None else setting_text(s, v)), show=True)
        if v != sp["need"][i]:
            raise Refused("%s (setting %d) is %s, the row needs %s: set it first"
                          % (s[1], i, "not read" if v is None else setting_text(s, v), setting_text(s, sp["need"][i])))
    dial = field(st, f["dial"])
    band = [b for b in TX_BANDS if dial is not None and b[0] <= dial <= b[1]]
    if not band:
        raise Refused("dial %s Hz is outside the bands these rows use (%s)"
                      % (dial, ", ".join(b[2] for b in TX_BANDS)))
    row.add("dial %d Hz (%s)%s" % (dial, band[0][2], "" if dial == sp["hz"] else
                                   "; the row's frequency is %d Hz" % sp["hz"]), show=True)
    if dial != sp["hz"]:
        raise Refused("dial %d Hz, the row needs %d Hz" % (dial, sp["hz"]))
    if sp["mode"] is not None:
        mode = field(st, f["mode"])
        if mode != sp["mode"]:
            raise Refused("mode %s, the row needs %s" % (run.DEMOD_NAMES.get(mode, mode), run.DEMOD_NAMES[sp["mode"]]))
    if sp.get("pitch"):
        p = field(st, f["pitch"])
        if p != sp["pitch"]:
            raise Refused("CW pitch %s Hz, the row needs %d Hz" % (p, sp["pitch"]))
    # Above step 1 the coordinator keys only with the owner watching (the owner, 16 Dec 2026:
    # "on your own" in the higher-power rule means "without me watching").
    if a.key_by == "coordinator" and (not a.owner_ok or (sp["step"] != 1 and not a.owner_watching)):
        raise Refused("the coordinator keys only at step 1 and with the owner's OK (--owner-ok)"
                      if sp["step"] == 1 or not a.owner_ok else
                      "step %d: only the owner keys this row, unless the owner is watching (--owner-watching)" % sp["step"])


def keyup(row, f, txl, exps, c0, extra):
    """Wait for the key-up, read keyed, wait for the unkey; never keys. Returns the last txlast words.
    Every warning prints at once; a check that fails goes in row.fails."""
    sp, a = row.spec, row.args
    pf = [f[k] for k in (("step", "tune") if sp.get("tune") else ("step",)) + ("dial",)
          + (("mode",) if sp["mode"] is not None else ()) if f.get(k)]
    poll = (["init"] + ["mdb 0x%08x %d" % v for v in pf] + ["mdw 0x%08x %d" % (txl, row.txl_n)]
            + (["mdw 0x%08x %d" % (exps, run.EXPS_WORDS)] if exps is not None else []) + ["shutdown"])
    what = "%d Hz %s, step %d%s, keyed %d s at most, antenna: %s" % (
        sp["hz"], "TUNE, any mode" if sp["mode"] is None else run.DEMOD_NAMES[sp["mode"]], sp["step"],
        " (TUNE's power level)" if sp.get("tune") else "", sp["hold"], a.antenna)
    if sp.get("set"):
        what += ", set first: %s" % sp["set"]
    if a.key_by == "coordinator":
        line = "key-up step for the coordinator, with the owner's OK only: %s; %s; this call waits %d s" % (
            sp["key"], what, a.wait)
    else:
        line = "the owner keys now: %s; %s; this call waits %d s" % (sp["key"], what, a.wait)
    row.add(line, show=True)

    def off_row(rd, w, keyed, dial=True):
        """The dial (review of PR #141: read once before the key-up, it could move unseen), the power step and,
        keyed, the keyed frequency, in every poll (review-70 M2, L1). One off the row fails the row and stops
        it. True: stopped."""
        when, act = ("while keyed", "unkey now") if keyed else ("before the key-up", "do not key up; if keyed, unkey now")
        d = field(rd, f["dial"]) if dial and f.get("dial") else sp["hz"]
        if d is None or d != sp["hz"] or not any(b[0] <= d <= b[1] for b in TX_BANDS):
            row.fail("the dial %s: %s: %s; the row stops here" % (when, (
                "not read (%s)" % FIELDS["dial"] if d is None else
                "%d Hz, outside the bands these rows use (%s)" % (d, ", ".join(b[2] for b in TX_BANDS))
                if not any(b[0] <= d <= b[1] for b in TX_BANDS) else "%d Hz, the row's is %d Hz" % (d, sp["hz"])), act))
            return True
        if sp["mode"] is not None and f.get("mode"):    # review of #196, point 6: the mode in every poll
            m = field(rd, f["mode"])
            if m != sp["mode"]:
                row.fail("the mode %s: %s, the row's is %s: %s; the row stops here" % (
                    when, "not read (%s)" % FIELDS["mode"] if m is None else run.DEMOD_NAMES.get(m, m),
                    run.DEMOD_NAMES[sp["mode"]], act))
                return True
        if keyed and w[2] != sp["hz"]:
            row.fail("the keyed frequency %d Hz is not the row's %d Hz: unkey now; the row stops here" % (w[2], sp["hz"]))
            return True
        ks, src, v = row_step(sp, rd, f)
        if ks != sp["step"]:
            row.fail("%s (%s = %d), the row's is %d: %s; the row stops here"
                     % ("keyed at step %s" % ks if keyed else "step %s before the key-up" % ks, src, v, sp["step"], act))
            return True
        return False

    t0, keyed_at, w = time.monotonic(), None, None
    try:
        while time.monotonic() - t0 < a.wait:
            rd = row.session("poll", poll)
            w = txl_state(rd, txl, row.txl_n)
            if w[1] > c0 or w[11] & 1:
                keyed_at = time.monotonic()
                break
            if off_row(rd, w, False):
                return None
            time.sleep(POLL_S)
        if keyed_at is None:
            row.add("no key-up within %d s: nothing keyed, the row is not settled" % a.wait, show=True)
            return None
        row.add("keyed: key-up %d since start, at %d Hz" % (w[1], w[2]), show=True)
        # the dial only while still keyed: after a short key-up it may have moved since, and the keyed
        # frequency is checked either way
        if off_row(rd, w, True, dial=bool(w[11] & 1)):
            return None
        c, _ = row.sub("diag keyed", ["diag", a.elf])
        if c != 0:
            row.fail("check: the keyed diag read: no (exit %d)" % c)
        for s in extra:
            row.sub("keyed %s" % s, ["symbol", a.elf, "--sym", s])
        e = exp_rows(rd, exps)
        if sp.get("exp0_bit3", "x") != "x" and e is not None:
            b = e[0] >> 3 & 1
            want = sp["exp0_bit3"]
            row.check("keyed exp 0 0x%04x: bit 3 %d%s" % (e[0], b, "" if want is None else
                      " (the row needs %d: %s)" % (want, "yes" if b == want else "no")), want is None or b == want)
        cap, warn_at, warned = sp["hold"] + 60, key_deadline(sp), False
        while time.monotonic() - keyed_at < cap:
            rd = row.session("poll", poll)
            w = txl_state(rd, txl, row.txl_n)
            if not w[11] & 1:
                break
            if off_row(rd, w, True):
                return None
            if not warned and time.monotonic() - keyed_at >= warn_at:
                warned = True
                row.add("still keyed %d s after the key-up, past the row's key time: unkey now"
                        % (time.monotonic() - keyed_at), show=True)
            time.sleep(POLL_S)
        else:
            row.fail("still keyed %d s after the key-up: unkey now; the row is not settled" % cap)
            return None
    except (run.RunError, Refused, run.Refused) as x:
        row.fail("the SWD read failed while keyed: unkey now (%s)" % x if keyed_at is not None else
                 "the SWD read failed before the key-up: do not key up; if keyed, unkey now (%s)" % x)
        raise
    row.add("unkeyed: %d ms keyed" % w[3], show=True)
    e = exp_rows(rd, exps)
    if sp.get("exp2_after") is not None:
        ok = e is not None and e[2] == sp["exp2_after"]
        row.check("exp 2 after the unkey: %s, the row needs 0x%04x: %s"
                  % ("0x%04x" % e[2] if e else "not read", sp["exp2_after"], "yes" if ok else "no"), ok)
    return w


def checks(row, w, txl, exps):
    sp = row.spec
    # the floor on the firmware's unscaled watts; a scale outside its bounds is one the firmware ignores (x1)
    scale = w[10] >> 16 if METER_SCALE_RANGE[0] <= w[10] >> 16 <= METER_SCALE_RANGE[1] else 100
    row.add("key-ups since start: %d" % w[1], "peak forward W: %.2f" % (w[4] / 1000.0), "reflected W: %.2f" % (w[5] / 1000.0),
            "SWR: %.2f" % (w[6] / 100.0), "SWR valid: %s" % ("no" if w[11] & 8 or not w[6] or unscaled_w(w[4], scale) < FWD_FLOOR_MW
                                                              or w[5] > w[4] else "yes"),
            "step at the peak: %d" % w[7], "meter scale %%: %d" % (w[10] >> 16))
    row.add("peak forward %.2f W, reflected %.2f W, SWR %.2f, step %d at the peak"
            % (w[4] / 1000.0, w[5] / 1000.0, w[6] / 100.0, w[7]), show=True)
    cv = getattr(row, "curve", None)
    if cv:                 # meter-fit-4: the curve's watts from the steady count, as the firmware shows them
        (rest, ca, cb), s = cv
        n = w[17] & 0xFFFF if len(w) >= run.TXL_WORDS_RAW and w[0] == run.TXL_MAGIC else 0
        if n:
            cw = (ca + cb * max(n - rest, 0.0)) ** 2
            row.add("steady forward count: %d" % n, "curve forward W: %.3f" % cw)
            if s is not None:
                row.add("shown forward W: %.3f" % (cw * s / 100.0))
            row.add("curve forward %.2f W from the steady count %d%s" % (
                cw, n, "" if s is None else ", shown %.2f W at meter scale %d" % (cw * s / 100.0, s)), show=True)
        else:
            row.add("curve: no steady count in the record: the scale advice is against the stock's watts", show=True)
    if w[7] != sp["step"]:
        row.fail("check: step at the peak %d, the row's %d: no" % (w[7], sp["step"]))
    fl, reason = w[11], w[11] >> 8 & 0xFF
    if sp.get("flag_after"):
        b, name = sp["flag_after"]
        row.check("check: %s: %s" % (name, "yes" if fl & b else "no"), fl & b)
    fm = sp.get("fwd_floor_mw")
    if sp.get("trip") and fm and unscaled_w(w[4], scale) < fm:     # checked before the result counts
        row.fail("check: forward %.3f W in the stock's watts, under the SWR trip's %.2f W floor (swr_time_fwd_mw): "
                 "the trip can't count this result, not counted" % (unscaled_w(w[4], scale) / 1000.0, fm / 1000.0))
    elif sp.get("trip"):
        if fm:
            row.add("forward %.3f W in the stock's watts, at or over the SWR trip's %.2f W floor: counted"
                    % (unscaled_w(w[4], scale) / 1000.0, fm / 1000.0), show=True)
        r, lo, hi = sp["trip"]
        ok = reason == r and lo <= w[3] <= hi
        row.check("check: %s after %d ms: %s (reason %d)" % (run.TXL_TRIPS[r], w[3], "yes" if ok else "no", reason), ok)
    if sp.get("no_rekey_s"):
        c, t0 = w[1], time.monotonic()
        again = False
        while time.monotonic() - t0 < sp["no_rekey_s"]:
            x = txl_state(row.session("poll", ["init", "mdw 0x%08x %d" % (txl, row.txl_n), "shutdown"]), txl, row.txl_n)
            if x[1] != c or x[11] & 1:
                again = True
                break
            time.sleep(POLL_S)
        row.check("check: no key-up again for %d s with PTT held: %s" % (sp["no_rekey_s"], "no" if again else "yes"),
                  not again)
    if sp.get("watts"):
        row.add("then, no radio: run.py tx-row %d --owner-watts W --row-file %s" % (sp["n"], row.path), show=True)


def do_row(row):
    sp, a = row.spec, row.args
    row.add("tx-row %s: %s" % (sp["n"], sp["what"]), "settles: %s" % sp["settles"],
            "args: %r" % (a.argv,), "started %s" % run.utc("%Y-%m-%d %H:%M:%S UTC"))
    if a.elf:
        row.add("ELF SHA-256: %s" % elf_sha(a.elf))
        row.add(set_steps_top(a.elf, a.steps_top), show=True)
    if sp.get("serve"):
        raise Refused("row %s is not served over SWD: %s" % (sp["n"], sp["serve"]))
    if sp.get("owner_step"):   # runner-21dec (aramder on #199): 672 is gone; a step the 40 m ladder put at 12-18 W
        # loaded by path, as main() loads it for "hf": run.py runs under python3 -I, which leaves tools/swd off sys.path
        spec = importlib.util.spec_from_file_location("pmr171_hfrows", os.path.join(HERE, "hfrows.py"))
        hfrows = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(hfrows)
        top = hfrows.max_step("40m")
        if a.step is None:
            raise Refused("row %d keys at a step the 40 m ladder measured at 12-18 W on the owner's meter: the owner "
                          "names it with --step" % sp["n"])
        if not 1 <= a.step <= top:
            raise Refused("--step %d: row %d keys at steps 1-%d, under the 40 m ladder's 21 W stop"
                          % (a.step, sp["n"], top))
        sp["step"] = a.step
        row.add("step %d, named by the owner (the 40 m table: %s W at it)" % (a.step, hfrows.P16["40m"][a.step - 1]),
                show=True)
    if sp.get("khz") and a.swd_khz != sp["khz"]:
        raise Refused("row %s reads at --swd-khz %d" % (sp["n"], sp["khz"]))
    if sp["keyup"] and not a.antenna:
        raise Refused("row %s keys up: name what it keys into with --antenna" % sp["n"])
    if sp["keyup"]:
        row.add("antenna: %s" % a.antenna)
        if sp["step"] > 1 and not sp.get("hf"):     # the HF rows (hfrows.py) gate on the owner's SWR meter
            swr_confirm(row)
    if sp.get("set"):
        row.add("set: %s" % sp["set"], show=True)
    row.add(phone_guard(a), show=True)
    if a.swd_khz:
        run.set_swd_khz(a.swd_khz)
    f = resolve(a.elf, a.rows_dir)
    if (sp.get("watts") and not sp.get("hf") and sp["hz"] < HF_TOP_HZ and not all(f.get(k) for k in CURVE_FIELDS)
            and CURVE_SETTING in settings_by_id(a.elf, a.rows_dir, [CURVE_SETTING])):
        raise Refused("this image has the meter curve (setting %d) but no pmr171_meter_curve_live marker: the curve's "
                      "advice needs it, and the stock's would be wrong here; rebuild with the marker kept" % CURVE_SETTING)
    if sp.get("need"):   # read by id, named as this image's settings table names them (before and after #61)
        row.settings = settings_by_id(a.elf, a.rows_dir, sorted(sp["need"]))
        if max(sp["need"]) not in row.settings:
            raise Refused("this image has no setting %d (in ConfigEntryInfo and st_table)" % max(sp["need"]))
        if any(s[3] > 255 for s in row.settings.values()):
            raise Refused("internal: a setting wider than one byte")
        sp["set"] = ", ".join("%s %s" % (s[1], setting_text(s, sp["need"][i]))
                              for i, s in sorted(row.settings.items(), reverse=True))
        row.add("set: %s" % sp["set"], show=True)
    row.add("fields: " + ", ".join("%s %s" % (k, "0x%08x/%d" % v if v else "not found") for k, v in f.items()))
    txl, row.txl_n = None, run.TXL_WORDS
    for n in (run.TXL_WORDS_RAW, run.TXL_WORDS):     # meter-fit-4: TXL3's 20 words (the steady count), else 15
        try:
            txl, row.txl_n = run.diag_symbol(a.elf, run.TXL_SYM, n, need=False), n
            break
        except run.Refused as ex:
            if " bytes in " not in str(ex):
                raise
    if txl is None and sp["keyup"]:
        raise Refused("%s has no %s: an image before tx-meter" % (a.elf, run.TXL_SYM))
    exps = run.diag_symbol(a.elf, run.EXPS_SYM, run.EXPS_WORDS, need=False)
    code, _ = row.sub("diag before", ["diag", a.elf])
    if code != 0:
        raise Refused("diag before ended %d: nothing more" % code)
    if not sp["keyup"]:
        cal, _, _ = run.nm_symbol(a.elf, "pmr171_eepromcal_result")
        if cal is not None:
            rd = row.session("eepromcal", ["init", "mdb 0x%08x 1" % cal, "shutdown"])
            row.add("pmr171_eepromcal_result: %s" % run.byte_at(rd, cal), show=True)
        else:
            row.add("pmr171_eepromcal_result: not in this image", show=True)
        c, out = row.sub("settings ids 440-455", ["settings-read"] + sum((["--id", str(i)] for i in range(440, 456)), []))
        row.add("settings-read: exit %d, %d lines in the file" % (c, len(out)), show=True)
        return 0
    g, gl = run.run_guards(row.rec)
    row.add(gl, show=True)
    cmds = ["init"] + ["mdb 0x%08x %d" % v for v in f.values() if v] + [
        "mdb 0x%08x 1" % s[0] for s in getattr(row, "settings", {}).values()] + ["mdw 0x%08x %d" % (txl, row.txl_n), "shutdown"]
    st = row.session("state", cmds)
    w0 = txl_state(st, txl, row.txl_n)
    if w0[11] & 1:
        raise Refused("the radio reads keyed before the row: unkey first")
    ku = getattr(row, "swr_keyups", None)
    if ku is not None:
        if w0[1] < ku:
            raise Refused("the radio's key-up count is %d, under the %d the step-1 row ended with: the radio restarted "
                          "or is another radio since; key up at step 1 again first" % (w0[1], ku))
        row.add("key-up count %d, not under the step-1 row's %d" % (w0[1], ku), show=True)
        # review-70 M1: the skip is one-shot whatever the row files say: any key-up since the step-1 row, with
        # a row file or none (a failed read, a stopped run, another --rows-dir, by hand), raises the count
        if getattr(row, "swr_skipped", False):
            if w0[1] != ku:
                raise Refused("--swr-skip-owner: the radio's key-up count is %d, the step-1 row ended with %d: it "
                              "keyed since, so the skip is used; this row keeps its SWR gate" % (w0[1], ku))
            row.add("key-up count %d, equal to the step-1 row's: no key-up since it, so the skip is unused"
                    % w0[1], show=True)
    guards(row, st, f)
    row.curve = curve_of(row, st, f)
    row.add(phone_guard(a))
    w = keyup(row, f, txl, exps, w0[1], a.extra or [])
    row.sub("diag after", ["diag", a.elf])
    if w is not None:
        checks(row, w, txl, exps)
    if row.fails:
        row.add("result: %d check%s failed: exit 3" % (len(row.fails), "" if len(row.fails) == 1 else "s"), show=True)
        return 3
    if w is None:
        row.add("result: no key-up: exit 4", show=True)
        return 4
    row.add("result: passed", show=True)
    return 0


def main(argv):
    if argv[:1] == ["hf"]:          # the HF rows, every ham band 160-10 m: tools/swd/hfrows.py (job H)
        spec = importlib.util.spec_from_file_location("pmr171_hfrows", os.path.join(HERE, "hfrows.py"))
        hf = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(hf)
        return hf.main(argv[1:], globals())
    ap = argparse.ArgumentParser(prog="run.py tx-row", description="One TX row of docs/device-runs.md per call; "
                                 "never keys, never writes")
    ap.add_argument("n", type=int, choices=sorted(ROWS))
    ap.add_argument("elf", nargs="?", help="the running image's ELF")
    ap.add_argument("--key-by", choices=("owner", "coordinator"), default="owner")
    ap.add_argument("--owner-ok", action="store_true", help="the owner said OK to the coordinator's key-up")
    ap.add_argument("--swr-skip-owner", action="store_true",
                    help="the owner at the radio said to go on with no SWR reading at step 1; needs --owner-watching. "
                    "It skips only the SWR gate of the first row above step 1 keyed after the newest step-1 row into "
                    "this antenna on this band, when that row read no SWR; every later row keeps its gate, and the "
                    "key-up count check runs either way (recorded in the row file)")
    ap.add_argument("--owner-watching", action="store_true",
                    help="the owner is at the radio watching: the coordinator may key above step 1 (with --owner-ok)")
    ap.add_argument("--wait", type=int, default=120, help="seconds to wait for the key-up (at most %d)" % WAIT_MAX_S)
    ap.add_argument("--antenna", help="what a key-up row keys into, shown in the key-up line; needed by every key-up row")
    ap.add_argument("--phone", help="adb serial of the phone, when the row uses the phone app")
    ap.add_argument("--app", help="the app under test's package, with --phone")
    ap.add_argument("--extra", action="append", help="a symbol read keyed (the link's, job E)")
    ap.add_argument("--swd-khz", type=int)
    ap.add_argument("--probe-type", choices=tuple(run.PROBE_CFG), default="stlink",
                    help="the SWD probe, as run.py's; passed to the nested rows too")
    ap.add_argument("--probe-serial", help="the probe's serial, as run.py's; passed to the nested rows too")
    ap.add_argument("--owner-watts", type=float, help="no radio: the owner's meter, added to --row-file")
    ap.add_argument("--note", help="no radio: a note added to --row-file")
    ap.add_argument("--owner-swr", type=float, help="no radio: the owner's own SWR reading, added to --row-file; it never stands in "
                    "for ours: the worse of the two is used, and under the meter's floor only row 23's file confirms")
    ap.add_argument("--row-file")
    ap.add_argument("--rows-dir", default=DEFAULT_ROWS_DIR)
    ap.add_argument("--runs-dir", default=os.path.expanduser(run.DEFAULT_RUNS))
    ap.add_argument("--backup", help=argparse.SUPPRESS)
    ap.add_argument("--step", type=int, help="row 10 only: the step the owner names, one the 40 m ladder measured "
                    "at 12-18 W on the owner's meter")
    ap.add_argument("--dry-run", action="store_true", help="resolve and cache the ELF's fields, nothing sent")
    ap.add_argument("--steps-top", type=int, help="the image's top power step, only when the runner can't read it "
                    "from the ELF (pmr171_step_levelsInfo); one that differs from the image's is refused")
    a = ap.parse_args(argv)
    a.argv, a.runs_dir = argv, os.path.expanduser(a.runs_dir)
    if not 1 <= a.wait <= WAIT_MAX_S:
        ap.error("--wait: 1-%d" % WAIT_MAX_S)
    if a.phone and not a.app:
        ap.error("--phone needs --app")
    if a.swr_skip_owner and not a.owner_watching:
        ap.error("--swr-skip-owner needs --owner-watching: only the owner at the radio says to go on")
    if a.probe_serial is not None and not run.SERIAL_FORM.fullmatch(a.probe_serial):
        ap.error("--probe-serial: 1-40 letters and digits")
    run.set_probe(a.probe_type, a.probe_serial)
    try:
        if a.owner_watts is not None or a.note or a.owner_swr is not None:
            code, out = owner_notes(a)
            print("\n".join(out))
            return code
        if not a.elf:
            raise Refused("tx-row %d needs the running image's ELF" % a.n)
        if a.dry_run:
            print("dry run, nothing sent; " + set_steps_top(a.elf, a.steps_top))
            f = resolve(a.elf, a.rows_dir)
            print("dry run, nothing sent; fields: " + ", ".join("%s %s" % (k, "0x%08x/%d" % v if v else "not found")
                                                                for k, v in f.items()))
            need_fields(f, a.elf)
            return 0
    except (Refused, run.Refused) as e:
        print("refused: %s" % e)
        return 2
    row = Row(a)
    try:
        code = do_row(row)
    except (Refused, run.Refused) as e:
        row.add("refused: %s" % e, show=True)
        code = 2
    except run.RunError as e:
        row.add("error: %s" % e, show=True)
        code = 1
    row.rec.write(row.summary)
    print("row file: %s" % row.path)
    return code

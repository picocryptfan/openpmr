"""tx-row: one call per TX radio row of the tx-plan's testing list (docs/device-runs.md, TX rows).

Reached as `run.py tx-row N ELF`. The runner never keys and never writes over SWD: it reads the state, checks the
guards, then waits for the owner's key-up (or prints the coordinator's key-up step, step 1 only), reads
keyed, waits for the unkey and reads again. Every line goes to one file per row under build/tx-rows/.
An image with the tuner floor needs its Low power row on, or a low step drives at the floor: with LINK_PORT set to
the radio's USB serial port the runner turns it on over the link and puts it back at the end (lowpower.py), without
it the row must be on already. The step in use is read on every pass up to the key-up, and the forward watts are
held to what the step may show (steplimit.py); the runner can't unkey another source, so it says "unkey now".
"""

import struct
import argparse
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
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import lowpower  # noqa: E402
import steplimit  # noqa: E402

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
          "tune": "ts.tune_power_level",
          # meter-fit-4: the live counts curve (meters.h), absent on images before it, and the meter scale
          "curve_rest": "pmr171_meter_curve_live[0]", "curve_a": "pmr171_meter_curve_live[1]",
          "curve_b": "pmr171_meter_curve_live[2]", "meter_scale": "pmr171_meter_scale"}
CURVE_FIELDS = ("curve_rest", "curve_a", "curve_b")
# meter-fit-4: the curve is an HF fit (aramder's 78 key-ups, 1.8 to 28.5 MHz); the firmware leaves it off at V/UHF
HF_TOP_HZ = 30000000
POWER_SYMS = {"low": ("pmr171_low_power", 1), "watts": ("pmr171_pwr_w", 2)}
SPLIT_BIT = 0x80                             # VFO_MEM_MODE_SPLIT in ts.vfo_mem_mode
TUNE_KEEP = None   # PA_LEVEL_TUNE_KEEP_CURRENT: TUNE keeps ts.power_level; "past the PMR-171's N steps" (radio_management.h), so STEPS, set with it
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
    R(10, "watt limit on, HF 10 W, step 25: it unkeys", step=25, flag_after=(2, "the watt limit acted"),
      set="Watt limit on, HF 10 W", settles="that the watt limit acts"),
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
    R(19, "SWR trip on a known mismatch (only if the owner allows it)", trip=(1, 0, 10 ** 9),
      set="the mismatch the owner chose", settles="that the SWR trip acts"),
    R(20, "the stock backup: FM and CW at full power", serve="the stock firmware runs: our ELF's symbols do "
      "not apply and the stock's power setting address is not known (job G); use stock-ram and the owner's meter"),
    R(21, "the stock on 2 m FM", serve="the stock firmware runs: the V/UHF drive reads need job G's addresses"),
)}


class Refused(Exception):
    pass


def gdb_exe():
    for n in ("arm-none-eabi-gdb", "gdb-multiarch", "gdb"):
        p = shutil.which(n)
        if p:
            return p
    return None


def resolve(elf, rows_dir):
    """FIELDS' (address, size) from the ELF's debug info by gdb, cached by the ELF's hash (gdb takes
    about 100 s on the full image). A field gdb can't find is None."""
    h = hashlib.sha256(open(elf, "rb").read()).hexdigest()[:16]
    cache = os.path.join(rows_dir, "fields-%s.json" % h)
    if os.path.exists(cache):
        with open(cache) as f:
            c = json.load(f)
        if set(FIELDS) <= set(c):                # a cache from before a field was added is made again
            return {k: tuple(v) if v else None for k, v in c.items()}
    exe = gdb_exe()
    if not exe:
        raise Refused("no gdb on PATH to find the fields %s" % ", ".join(FIELDS.values()))
    argv = [exe, "-batch", "-nx", "-iex", "set debuginfod enabled off"]
    for i, (k, e) in enumerate(FIELDS.items()):
        argv += ["-ex", "echo @@%d\\n" % i, "-ex", "print/x &(%s)" % e, "-ex", "print sizeof(%s)" % e]
    try:
        p = subprocess.run(argv + [elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=300,
                           env=dict(os.environ, DEBUGINFOD_URLS=""))
    except subprocess.TimeoutExpired:
        raise Refused("gdb took longer than 300 s on %s" % elf)
    parts = re.split(r"^@@(\d+)$", p.stdout, flags=re.M)
    got = {int(parts[i]): parts[i + 1] for i in range(1, len(parts) - 1, 2)}
    out = {}
    for i, k in enumerate(FIELDS):
        a = re.search(r"= (?:\([^)]*\) )?0x([0-9a-f]+)", got.get(i, ""))
        s = re.search(r"= ([0-9]+)\s*$", got.get(i, ""), flags=re.M)
        ok = a and s and 1 <= int(s.group(1)) <= 4 and any(lo <= int(a.group(1), 16) < hi
                                                           for lo, hi in run.RAM_SPANS)
        out[k] = (int(a.group(1), 16), int(s.group(1))) if ok else None
    os.makedirs(rows_dir, exist_ok=True)
    with open(cache, "w") as f:
        json.dump(out, f)
    return out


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


def power_fields(elf):
    """{"low": pmr171_low_power, "watts": pmr171_pwr_w}, each (address, size), those the image has: what makes the
    radio drive at another power than ts.power_level's step. A name that is there but not once is refused."""
    syms, out = nm_sized(elf), {}
    for k, (name, size) in POWER_SYMS.items():
        if any(s == name or s.startswith(name + ".lto_priv.") for s in syms):
            hit = one_sym(syms, name)
            if hit is None or hit[1] != size:
                raise Refused("%s is not one %d-byte symbol in the ELF: the step in use can't be known" % (name, size))
            out[k] = hit
    return out


def field(reads, f):
    if f is None:
        return None
    for a, w, v in reads:
        if a == f[0] and w == 1 and len(v) >= f[1]:
            return sum(b << 8 * i for i, b in enumerate(v[:f[1]]))
    return None


def adb(serial, *cmd):
    exe = run.probe_exe("adb")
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
    if w is None or w[0] not in (run.TXL_MAGIC, run.TXL_MAGIC_20, run.TXL_MAGIC_15):   # TXL4 and TXL3 keep TXL2's 15 words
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
        raise Refused("--owner-watts and --note need --row-file, an existing row file")
    m = re.search(r"row-(\d\d)-", os.path.basename(path))
    if not m or int(m.group(1)) != args.n:
        raise Refused("%s is not a file of row %d" % (path, args.n))
    text = open(path).read()
    out = []
    if args.note:
        out.append("note: %s" % args.note)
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
            else:
                ours = float(pf[-1])
                out.append("no curve figure in the row: the ratio is against the stock's watts (TXL fwd_mw)")
                out.append("ratio owner / peak forward: %s" % ("%.3f" % (args.owner_watts / ours) if ours else "no forward"))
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
    if kinds == {"curve"}:        # meter-fit-4: the scale trims the curve's watts (meters.c, shown_w)
        mean = sum(rs) / 4
        agree = all(abs(r - mean) <= 0.10 * mean for r in rs)
        return ["ratios owner / curve rows 5-8: %s, mean %.3f, %s within 10 %%" % (", ".join("%.3f" % r for r in rs), mean,
                                                                            "all" if agree else "not all"),
                "scale (the curve's trim: the mean x 100, to the nearest 10): %s"
                % (int(round(mean * 10)) * 10 if agree else "none, the ratios disagree")]
    mean = sum(rs) / 4
    agree = all(abs(r - mean) <= 0.10 * mean for r in rs)
    return ["ratios rows 5-8: %s, mean %.3f, %s within 10 %%" % (", ".join("%.3f" % r for r in rs), mean,
                                                                 "all" if agree else "not all"),
            "scale (the plan's mean x 100, to the nearest 10): %s; saved only after job A (meter-users)"
            % (int(round(mean * 10)) * 10 if agree else "none, the ratios disagree")]


def against_lines(rows_dir, n, watts):
    other = newest(rows_dir, n, r"^owner watts: ([0-9.]+)$")
    if other is None or watts is None:
        return ["against row %d: no owner's reading in one of the two rows" % n]
    return ["against row %d: %.2f W here, %.2f W there (%+.1f %%)" % (n, watts, other, (watts - other) / other * 100 if other else 0)]


def settings_why(row, reads):
    """Why the radio may drive at another power than its kept step (Low power off, or power in watts), or None."""
    low, watts = (field(reads, row.pw.get(k)) for k in ("low", "watts"))
    if "low" in row.pw and low != 1:
        return ("the Low power row could not be read (pmr171_low_power)" if low is None else
                "the Low power row is off: a step under the tuner's lowest drives at the tuner's lowest")
    if "watts" in row.pw and watts != 0:
        return ("the power in watts could not be read (pmr171_pwr_w)" if watts is None else
                "the power is set to %.1f W, not as a step" % (watts / 10.0))
    return None


def step_why(row, reads, f):
    """Why the step in use is, or may be, above the row's, or None."""
    ks, src, v = row_step(row.spec, reads, f)
    if ks is None or ks > row.spec["step"]:
        return "the power step is %s (%s = %d), over the row's %d" % (ks, src, v, row.spec["step"])
    return settings_why(row, reads)


def watts_why(row, w):
    """Why the key-up shows more forward power than the row's step may, or None (pmr171_txlast's peak and scale).
    fix-364b: on a counts curve the record isn't scaled (meters.c), so no scale is taken out."""
    return steplimit.over(row.spec["hz"], row.spec["step"], w[4], 100 if getattr(row, "curve", None) else w[10] >> 16)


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
    if a.key_by == "coordinator" and (sp["step"] != 1 or not a.owner_ok):
        raise Refused("the coordinator keys only at step 1 and with the owner's OK (--owner-ok)"
                      if sp["step"] == 1 else "step %d: only the owner keys this row" % sp["step"])


def keyup(row, f, txl, exps, c0, extra):
    """Wait for the key-up, read keyed, wait for the unkey; never keys. Returns the last txlast words.
    Every warning prints at once; a check that fails goes in row.fails."""
    sp, a = row.spec, row.args
    pf = [f[k] for k in (("step", "tune") if sp.get("tune") else ("step",)) if f.get(k)] + list(row.pw.values())
    poll = (["init"] + ["mdb 0x%08x %d" % v for v in pf] + ["mdw 0x%08x %d" % (txl, row.txl_n)]
            + (["mdw 0x%08x %d" % (exps, run.EXPS_WORDS)] if exps is not None else []) + ["shutdown"])
    what = "%d Hz %s, step %d%s, keyed %d s at most, antenna: %s" % (
        sp["hz"], "TUNE, any mode" if sp["mode"] is None else run.DEMOD_NAMES[sp["mode"]], sp["step"],
        " (TUNE's power level)" if sp.get("tune") else "", sp["hold"], a.antenna)
    if sp.get("set"):
        what += ", set first: %s" % sp["set"]
    if a.key_by == "coordinator":
        line = "key-up step for the coordinator, with the owner's OK only: %s; %s; this call waits %d s; " \
               "link.py ptt SECONDS 1 ends by itself on too much power" % (
            sp["key"], what, a.wait)
    else:
        line = "the owner keys now: %s; %s; this call waits %d s" % (sp["key"], what, a.wait)
    row.add(line, show=True)
    t0, keyed_at, w = time.monotonic(), None, None
    try:
        while time.monotonic() - t0 < a.wait:
            rd = row.session("poll", poll)
            w = txl_state(rd, txl, row.txl_n)
            if w[1] > c0 or w[11] & 1:
                keyed_at = time.monotonic()
                break
            why = step_why(row, rd, f)
            if why:
                row.fail("do not key up: %s; the row is not settled" % why)
                return None
            time.sleep(POLL_S)
        if keyed_at is None:
            row.add("no key-up within %d s: nothing keyed, the row is not settled" % a.wait, show=True)
            return None
        row.add("keyed: key-up %d since start, at %d Hz" % (w[1], w[2]), show=True)
        if w[2] != sp["hz"]:
            row.fail("the keyed frequency %d Hz is not the row's %d Hz: unkey now" % (w[2], sp["hz"]))
        ks, src, v = row_step(sp, rd, f)
        if ks != sp["step"]:
            row.fail("keyed at step %s (%s = %d), the row's is %d: unkey now" % (ks, src, v, sp["step"]))
        over = settings_why(row, rd) or watts_why(row, w)
        if over:
            row.fail("%s: unkey now" % over)          # said before the slower reads, which are left out
        else:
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
        cap = sp["hold"] + 60
        while time.monotonic() - keyed_at < cap:
            rd = row.session("poll", poll)
            w = txl_state(rd, txl, row.txl_n)
            now = None if over else watts_why(row, w) or (settings_why(row, rd) if w[11] & 1 else None)
            if now:
                over = now
                row.fail("%s%s" % (now, ": unkey now" if w[11] & 1 else ", read after the unkey"))
            if not w[11] & 1:
                break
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
    row.add("peak forward W: %.2f" % (w[4] / 1000.0), "reflected W: %.2f" % (w[5] / 1000.0),
            "SWR: %.2f" % (w[6] / 100.0), "step at the peak: %d" % w[7])
    row.add("peak forward %.2f W, reflected %.2f W, SWR %.2f, step %d at the peak"
            % (w[4] / 1000.0, w[5] / 1000.0, w[6] / 100.0, w[7]), show=True)
    cv = getattr(row, "curve", None)
    if cv:                 # meter-fit-4: the curve's watts from the steady count, as the firmware shows them
        (rest, ca, cb), s = cv
        n = w[17] & 0xFFFF if len(w) >= run.TXL_WORDS_RAW and w[0] in (run.TXL_MAGIC, run.TXL_MAGIC_20) else 0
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
    if sp.get("trip"):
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


def after_guards(row, f, txl, exps, c0):
    """The key-up and the reads after it; the last txlast words, None with nothing settled."""
    w = keyup(row, f, txl, exps, c0, row.args.extra or [])
    row.sub("diag after", ["diag", row.args.elf])
    if w is not None:
        checks(row, w, txl, exps)
    return w


def do_row(row):
    sp, a = row.spec, row.args
    row.add("tx-row %d: %s" % (sp["n"], sp["what"]), "settles: %s" % sp["settles"],
            "args: %r" % (a.argv,), "started %s" % run.utc("%Y-%m-%d %H:%M:%S UTC"))
    if a.elf:
        row.add(set_steps_top(a.elf, a.steps_top), show=True)
        row.pw = power_fields(a.elf)
    if sp.get("serve"):
        raise Refused("row %d is not served over SWD: %s" % (sp["n"], sp["serve"]))
    if sp.get("khz") and a.swd_khz != sp["khz"]:
        raise Refused("row %d reads at --swd-khz %d" % (sp["n"], sp["khz"]))
    if sp["keyup"] and not a.antenna:
        raise Refused("row %d keys up: name what it keys into with --antenna" % sp["n"])
    if sp.get("set"):
        row.add("set: %s" % sp["set"], show=True)
    row.add(phone_guard(a), show=True)
    if a.swd_khz:
        run.set_swd_khz(a.swd_khz)
    f = resolve(a.elf, a.rows_dir)
    row.add("fields: " + ", ".join("%s %s" % (k, "0x%08x/%d" % v if v else "not found") for k, v in f.items()))
    txl, row.txl_n = None, run.TXL_WORDS
    for n in (run.TXL_WORDS_SUPPLY, run.TXL_WORDS_RAW, run.TXL_WORDS):   # TXL4's 22 words, TXL3's 20 (the steady count), else 15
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
    cmds = ["init"] + ["mdb 0x%08x %d" % v for v in [*f.values(), *row.pw.values()] if v] + ["mdw 0x%08x %d" % (txl, row.txl_n), "shutdown"]
    st = row.session("state", cmds)
    w0 = txl_state(st, txl, row.txl_n)
    if w0[11] & 1:
        raise Refused("the radio reads keyed before the row: unkey first")
    guards(row, st, f)
    row.curve = curve_of(row, st, f)
    row.add(phone_guard(a))
    say = lambda line: row.add(line, show=True)
    port, w, lost = os.environ.get("LINK_PORT"), None, ""
    if not port:
        if lowpower.left_on():
            say(lowpower.left_on())
        why = step_why(row, st, f)
        if why:
            raise Refused(why + ("; set LINK_PORT, the radio's USB serial port, and this runner turns it on"
                                 if field(st, row.pw.get("low")) == 0 else ""))
        w = after_guards(row, f, txl, exps, w0[1])
    else:
        with lowpower.LowPower(port, "tx-row %d" % sp["n"], say) as low:
            if low.has_row != ("low" in row.pw):
                raise Refused("the radio has %s Low power row, the ELF %s: not the running image's ELF" % (
                    ("a", "none") if low.has_row else ("no", "one")))
            used = low.state().get("power_step")
            if not used or not sp.get("tune") and used > sp["step"]:
                raise Refused("the step in use is %s (the link's STATE), over the row's %d" % (used, sp["step"]))
            st = row.session("state again", cmds)
            guards(row, st, f)
            why = step_why(row, st, f)
            if why:
                raise Refused(why)
            w = after_guards(row, f, txl, exps, txl_state(st, txl, row.txl_n)[1])
        lost = low.lost
    if lost:
        row.fails.append(lost)
    if row.fails:
        row.add("result: %d check%s failed: exit 3" % (len(row.fails), "" if len(row.fails) == 1 else "s"), show=True)
        return 3
    return 0 if w is not None else 4


def main(argv):
    ap = argparse.ArgumentParser(prog="run.py tx-row", description="One TX row of docs/device-runs.md per call; "
                                 "never keys, never writes")
    ap.add_argument("n", type=int, choices=sorted(ROWS))
    ap.add_argument("elf", nargs="?", help="the running image's ELF")
    ap.add_argument("--key-by", choices=("owner", "coordinator"), default="owner")
    ap.add_argument("--owner-ok", action="store_true", help="the owner said OK to the coordinator's key-up")
    ap.add_argument("--wait", type=int, default=120, help="seconds to wait for the key-up (at most %d)" % WAIT_MAX_S)
    ap.add_argument("--antenna", help="what a key-up row keys into, shown in the key-up line; needed by every key-up row")
    ap.add_argument("--phone", help="adb serial of the phone, when the row uses the phone app")
    ap.add_argument("--app", help="the app under test's package, with --phone")
    ap.add_argument("--extra", action="append", help="a symbol read keyed (the link's, job E)")
    ap.add_argument("--swd-khz", type=int)
    ap.add_argument("--owner-watts", type=float, help="no radio: the owner's meter, added to --row-file")
    ap.add_argument("--note", help="no radio: a note added to --row-file")
    ap.add_argument("--row-file")
    ap.add_argument("--rows-dir", default=DEFAULT_ROWS_DIR)
    ap.add_argument("--runs-dir", default=os.path.expanduser(run.DEFAULT_RUNS))
    ap.add_argument("--backup", help=argparse.SUPPRESS)
    ap.add_argument("--dry-run", action="store_true", help="resolve and cache the ELF's fields, nothing sent")
    ap.add_argument("--steps-top", type=int, help="the image's top power step, only when the runner can't read it "
                    "from the ELF (pmr171_step_levelsInfo); one that differs from the image's is refused")
    a = ap.parse_args(argv)
    a.argv, a.runs_dir = argv, os.path.expanduser(a.runs_dir)
    if not 1 <= a.wait <= WAIT_MAX_S:
        ap.error("--wait: 1-%d" % WAIT_MAX_S)
    if a.phone and not a.app:
        ap.error("--phone needs --app")
    try:
        if a.owner_watts is not None or a.note:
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
            return 0
    except (Refused, run.Refused) as e:
        print("refused: %s" % e)
        return 2
    row = Row(a)
    try:
        code = do_row(row)
    except (Refused, run.Refused, lowpower.Failed) as e:
        row.add("refused: %s" % e, show=True)
        code = 2
    except run.RunError as e:
        row.add("error: %s" % e, show=True)
        code = 1
    row.rec.write(row.summary)
    print("row file: %s" % row.path)
    return code

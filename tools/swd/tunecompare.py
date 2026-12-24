"""tune-compare: the stock's tuner search against ours, on one band and one load (tuner-gap job J2).

Reached as `run.py tune-compare ELF --owner-watching --write --antenna TEXT`. For each search in turn (the
stock's, then ours) it puts the glue's RAM byte `pmr171_tuner_search` to that search, waits for the owner's
long TUNE press (the row never keys), polls the tuner's state by SWD, and records the readings count, the
time, the match's and the bypass's SWR, the result and the relay bits. Then it puts the byte back as it was.
The row never writes the settings row (id 877), but the byte is in the settings table and the autosave may
store it while the row waits: the row reads the autosave's count and says what the store holds. The owner's meter SWR
goes in afterwards, no radio: `run.py tune-compare --owner-swr-stock X --owner-swr-long Y --row-file FILE`.
Refuses unless the image drives the tuner relays (#113: the static `grp` table exists only then) and
--owner-watching is given. Every line goes to one file under build/tx-rows/.
"""

import argparse
import hashlib
import importlib.util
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
SEARCH_SYM = "pmr171_tuner_search"
SEARCHES = (("stock", 0), ("long", 1))                  # TUN_SEARCH_STOCK, TUN_SEARCH_LONG
FIELDS = {"search": SEARCH_SYM, "state": "tn.state", "reads": "tn.reads", "result": "tn.result",
          "relays": "tn.relays", "swr": "last_swr", "txrx": "ts.txrx_mode", "dial": "df.tune_new",
          "best": "tn.best_swr", "byp": "tn.byp_swr", "cfg_search": "tn.cfg.search",
          "saves": "pmr171_autosave[0]",
          "step": "ts.power_level"}
TUN_MATCHED, TUN_TUNING = 1, 2                          # firmware/tuner/tuner.h: the state byte
TUN_RES_RECALLED = 2                                    # tuner.h tun_result_t: a stored match, no search, no carrier
SAVE_WAIT_S = 15        # the autosave: 10 s quiet (UITIME_SAVE_QUIET_MS, firmware/uitime/uitime.h), looked at every 500 ms
SWR_INF = 0xFFFF
RESULTS = ("running or never", "matched", "recalled", "no match, bypassed", "step limit, bypassed",
           "time limit, bypassed", "policy refused", "protect trip", "stop key", "PTT", "not the lowest step",
           "unkeyed", "no reading", "no tuner", "out of range", "busy", "bad config", "bypass within the limit")
# The tuner's range ends at 74 MHz (firmware/tuner/tuner.c, the PMR-171's layout row) and tun_start() refuses above it.
TX_BANDS = ((7000000, 7200000, "40 m"), (14000000, 14350000, "20 m"))
POLL_S = float(os.environ.get("PMR171_TXROW_POLL_S", "0.5"))
WRITE_RE = re.compile(r"mwb 0x[0-9a-f]{8} 0x0[01]")


class Refused(Exception):
    pass


def relays_on(elf):
    """True when the image holds #113's relay table: the glue's static `grp` (24 bytes), built only with
    -DPMR171_TUNER_RELAYS. Not checked against a relays-on ELF yet (none built when this was written)."""
    nm = shutil.which("arm-none-eabi-nm")
    if not nm:
        raise Refused("arm-none-eabi-nm not found on PATH")
    run.elf_symbols(elf)
    p = subprocess.run([nm, "-S", "--defined-only", elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, timeout=60)
    return any(len(f) == 4 and re.fullmatch(r"grp(\.lto_priv\.\d+)?", f[3]) and int(f[1], 16) == 24
               for f in (l.split() for l in p.stdout.splitlines()))


def resolve(elf, rows_dir):
    """FIELDS' (address, size) from the ELF's debug info by gdb, cached by the ELF's hash."""
    h = hashlib.sha256(open(elf, "rb").read()).hexdigest()[:16]
    cache = os.path.join(rows_dir, "tune-fields-%s.json" % h)
    if os.path.exists(cache):
        c = json.load(open(cache))
        if set(FIELDS) <= set(c):
            return {k: tuple(v) if v else None for k, v in c.items()}
    exe = next((shutil.which(n) for n in ("arm-none-eabi-gdb", "gdb-multiarch", "gdb") if shutil.which(n)), None)
    if not exe:
        raise Refused("no gdb on PATH to find the fields %s" % ", ".join(FIELDS.values()))
    argv = [exe, "-batch", "-nx", "-iex", "set debuginfod enabled off"]
    for i, (k, e) in enumerate(FIELDS.items()):
        argv += ["-ex", "echo @@%d\\n" % i, "-ex", "print/x &(%s)" % e, "-ex", "print sizeof(%s)" % e]
    try:
        p = subprocess.run(argv + [elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, timeout=300, env=dict(os.environ, DEBUGINFOD_URLS=""))
    except subprocess.TimeoutExpired:
        raise Refused("gdb took longer than 300 s on %s" % elf)
    parts = re.split(r"^@@(\d+)$", p.stdout, flags=re.M)
    got = {int(parts[i]): parts[i + 1] for i in range(1, len(parts) - 1, 2)}
    out = {}
    for i, k in enumerate(FIELDS):
        a = re.search(r"= (?:\([^)]*\) )?0x([0-9a-f]+)", got.get(i, ""))
        s = re.search(r"= ([0-9]+)\s*$", got.get(i, ""), flags=re.M)
        ok = a and s and 1 <= int(s.group(1)) <= 4 and any(lo <= int(a.group(1), 16) < hi for lo, hi in run.RAM_SPANS)
        out[k] = (int(a.group(1), 16), int(s.group(1))) if ok else None
    os.makedirs(rows_dir, exist_ok=True)
    json.dump(out, open(cache, "w"))
    return out


def val(reads, f):
    for a, w, v in reads:
        if a == f[0] and w == 1 and len(v) >= f[1]:
            return sum(b << 8 * i for i, b in enumerate(v[:f[1]]))
    return None


class Row:
    def __init__(self, a):
        self.a, self.lines, self.summary, self.fails = a, [], [], []
        os.makedirs(a.rows_dir, exist_ok=True)
        stamp = run.utc("%Y%m%dT%H%M%SZ")
        self.path, k = os.path.join(a.rows_dir, "tune-compare-%s.txt" % stamp), 2
        while os.path.exists(self.path):
            self.path = os.path.join(a.rows_dir, "tune-compare-%s.%d.txt" % (stamp, k))
            k += 1
        self.rec = run.Record(a.runs_dir, "tune-compare")

    def add(self, *lines, show=False):
        self.lines.extend(lines)
        if show:
            self.summary.extend(lines)
            print("\n".join(lines), flush=True)
        open(self.path, "w").write("\n".join(self.lines) + "\n")

    def fail(self, line):
        self.fails.append(line)
        self.add(line, show=True)

    def session(self, title, cmds):
        for c in cmds:
            if not (run.READ_FORMS.fullmatch(c) or WRITE_RE.fullmatch(c)):
                raise Refused("internal: %r is not a read or the search byte's write" % c)
        pids = run.other_openocd()
        if pids:
            raise Refused("another openocd started (pid %s)" % ", ".join(pids))
        rc, out = run.openocd(cmds, 60, self.rec, title)
        if rc != 0:
            raise run.RunError("openocd failed: %s" % run.first_error(out))
        return run.parse_reads(out)


def read_cmds(f, names):
    return ["init"] + ["mdb 0x%08x %d" % f[k] for k in names] + ["shutdown"]


def set_search(row, f, v):
    """Write the RAM byte, wait for the glue's idle tick to take it (cfg_now), read it back and read what the
    core took, tn.cfg.search: a debug read of the byte goes around the data cache (docs/device-runs.md), so the
    byte read back alone does not show the core saw it. Returns the byte before."""
    a, c = f["search"][0], f["cfg_search"][0]
    rd = row.session("set search %d" % v, ["init", "mdb 0x%08x 1" % a, "mwb 0x%08x 0x%02x" % (a, v),
                                           "sleep 500", "mdb 0x%08x 1" % a, "mdb 0x%08x 1" % c, "shutdown"])
    vals = [r[2][0] for r in rd if r[0] == a]
    if len(vals) != 2:
        raise run.RunError("%d reads of %s" % (len(vals), SEARCH_SYM))
    if vals[1] != v:
        raise run.RunError("%s reads %d after writing %d" % (SEARCH_SYM, vals[1], v))
    took = val(rd, f["cfg_search"])
    if took != v:
        raise run.RunError("tn.cfg.search reads %s 500 ms after writing %s = %d: the core has not taken it, "
                           "so this run would be the other search" % (took, SEARCH_SYM, v))
    return vals[0]


def swr_text(x):
    return "none" if x == SWR_INF else "%.2f" % (x / 100)


def recalled(pre, now):
    """A long TUNE on a band with a stored match switches it in with no carrier (tun_key: TUN_KEY_RECALL,
    tun_recall): result TUN_RES_RECALLED, state matched, tn.reads unchanged."""
    return now["result"] == TUN_RES_RECALLED and (pre["result"] != TUN_RES_RECALLED or pre["state"] != TUN_MATCHED
                                                  or pre["relays"] != now["relays"])


def one_tune(row, f, name):
    a = row.a
    base = ["state", "reads", "result", "relays", "swr", "best", "byp"]
    poll = read_cmds(f, base)

    def read():
        rd = row.session("poll", poll)
        got = {k: val(rd, f[k]) for k in base}
        if None in got.values():
            raise run.RunError("a tuner field read back empty: %s" % ", ".join(k for k, v in got.items() if v is None))
        return got

    pre = read()
    row.add("the owner long-presses TUNE now on %s (one key-up, the lowest step, antenna: %s); search: %s; this call "
            "waits %d s" % (row.band, a.antenna, name, a.wait), show=True)
    t0 = t_prev = time.monotonic()
    t_start = t_end = None
    polls, last, short, recall = 0, pre, None, False
    while time.monotonic() - t0 < a.wait:
        last = read()
        polls += 1
        now = time.monotonic()
        if t_start is None:
            # only the state byte starts the clock: a PTT keys without a tune (review of #116)
            if last["state"] == TUN_TUNING:
                t_start = now
            elif last["reads"] != pre["reads"]:     # a tune that started and ended between two polls
                t_start, t_end, short = t_prev, now, now - t_prev
                break
            elif recalled(pre, last):
                recall = True
                row.add("%s: a recall, not a tune: the band's stored match was switched in with no carrier "
                        "(result %d, no readings); long-press TUNE again to start the tune" % (name, last["result"]),
                        show=True)
                pre = last
        elif last["state"] != TUN_TUNING:
            t_end = now
            break
        t_prev = now
        time.sleep(POLL_S)
    if t_start is None:
        row.fail("%s: no tune started in %d s%s: did the long TUNE press register?" % (
            name, a.wait, " (only a recall)" if recall else ""))
        return
    if t_end is None:
        row.fail("%s: the tune did not end in %d s (state %s): press TUNE to stop it" % (name, a.wait, last["state"]))
        return
    res = last["result"]
    took = ("under one poll (it started and ended between two polls %.1f s apart)" % short if short is not None
            else "%.1f s (to the poll that saw it end; %d polls about %.1f s apart at most)" % (
                t_end - t_start, polls, (t_end - t0) / polls))
    row.add("%s: readings %d, time %s, match SWR %s (tn.best_swr), bypass SWR %s (tn.byp_swr), last reading %s "
            "(last_swr), result %s (%d), relay bits 0x%08x, state %d" % (
                name, last["reads"], took, swr_text(last["best"]), swr_text(last["byp"]), swr_text(last["swr"]),
                RESULTS[res] if res < len(RESULTS) else "?", res, last["relays"], last["state"]), show=True)
    row.add("%s: the owner's meter SWR: not given yet: run.py tune-compare --owner-swr-%s X --row-file %s" % (
        name, name, row.path), show=True)


def check_store(row, f, saves0, byte):
    """The search byte is in the settings table (ui_configuration.c) and the autosave writes the table once it has
    stood 10 s unchanged in receive (UiDriver_AutoSave): a save during the row may have stored the other search.
    After the put-back, a save that comes stores the byte put back; with none, the store is not known."""
    rd = row.session("autosave", read_cmds(f, ["saves"]))
    saves1 = val(rd, f["saves"])
    if saves1 == saves0:
        row.add("the autosave: no save during the row (pmr171_autosave[0] %d): the store kept its search byte" % saves0,
                show=True)
        return
    t0 = time.monotonic()
    while time.monotonic() - t0 < SAVE_WAIT_S:
        time.sleep(1)
        rd = row.session("autosave", read_cmds(f, ["saves"]))
        saves2 = val(rd, f["saves"])
        if saves2 is not None and saves2 != saves1:
            row.add("the autosave: %d save(s) during the row, then one after the put-back (pmr171_autosave[0] %d to "
                    "%d): the store holds search byte %d" % ((saves1 - saves0) % 2 ** 32, saves1, saves2, byte),
                    show=True)
            return
    row.fail("the autosave: %d save(s) during the row (pmr171_autosave[0] %d to %d) and none in %d s after the "
             "put-back: the store may hold the other search; set the tuner search in the menu and save" % (
                 (saves1 - saves0) % 2 ** 32, saves0, saves1, SAVE_WAIT_S))


def steps_top(elf):
    """(the image's top power step, how), or (None, why): txrows.py's read of the ELF."""
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import txrows
    return txrows.read_steps_top(elf)


def step_text(elf, level):
    """ts.power_level as a power step, counted from the image's own top step."""
    top, how = steps_top(elf)
    return "not known (level %d; %s)" % (level, how) if top is None else str(top - level)


def do_row(row):
    a = row.a
    if not relays_on(a.elf):
        raise Refused("%s does not drive the tuner relays (no `grp` table: built without -DPMR171_TUNER_RELAYS, "
                      "#113): no tune would start" % a.elf)
    f = resolve(a.elf, a.rows_dir)
    missing = [FIELDS[k] for k, v in f.items() if v is None]
    if missing:
        raise Refused("the ELF has no usable %s" % ", ".join(missing))
    st = row.session("state", read_cmds(f, ["search", "state", "txrx", "dial", "step", "saves"]))
    cur = {k: val(st, f[k]) for k in ("search", "state", "txrx", "dial", "step", "saves")}
    if None in cur.values():
        raise Refused("a field could not be read: %s" % ", ".join(k for k, v in cur.items() if v is None))
    if cur["txrx"] != 0:
        raise Refused("the radio is not in receive (ts.txrx_mode = %d)" % cur["txrx"])
    if cur["state"] == TUN_TUNING:
        raise Refused("a tune is running")
    if cur["search"] not in (0, 1):
        raise Refused("%s reads %d: is the running image the ELF's?" % (SEARCH_SYM, cur["search"]))
    band = [n for lo, hi, n in TX_BANDS if lo <= cur["dial"] <= hi]
    if not band:
        raise Refused("dial %d Hz is outside the bands these rows use" % cur["dial"])
    row.band = "%d Hz (%s)" % (cur["dial"], band[0])
    row.add("start: dial %s, power step %s, search byte %d (%s), the owner watching; the byte is in the settings "
            "table, so the autosave may store it while the row waits: put back at the end and the store checked" % (
                row.band, step_text(a.elf, cur["step"]), cur["search"], SEARCHES[cur["search"]][0]), show=True)
    try:
        for name, v in SEARCHES:
            set_search(row, f, v)
            one_tune(row, f, name)
            if row.fails:
                break
    finally:
        try:
            back = set_search(row, f, cur["search"])
        except (run.RunError, Refused) as e:
            row.fail("the put-back of the search byte to %d failed (%s): the byte may still be the other search, and "
                     "the autosave stores it after 10 s in receive: set the tuner search in the menu" % (cur["search"], e))
            raise
        row.add("the search byte put back to %d (it read %d before), and tn.cfg.search took it" % (cur["search"], back),
                show=True)
    check_store(row, f, cur["saves"], cur["search"])
    return 3 if row.fails else 0


def owner_swr(a):
    if not a.row_file or not os.path.exists(a.row_file):
        raise Refused("--row-file: the row file to add to")
    out = []
    with open(a.row_file, "a") as fh:
        for name, x in (("stock", a.owner_swr_stock), ("long", a.owner_swr_long)):
            if x is not None:
                if not 1.0 <= x <= 99:
                    raise Refused("the owner's SWR %s is not 1.0 or more" % x)
                line = "%s: the owner's meter SWR %.2f" % (name, x)
                fh.write(line + "\n")
                out.append(line)
    return 0, out + ["added to %s" % a.row_file]


def main(argv):
    ap = argparse.ArgumentParser(prog="run.py tune-compare", description="The stock's tuner search against ours on "
                                 "one band and load; never keys, writes only the RAM byte %s and puts it back" % SEARCH_SYM)
    ap.add_argument("elf", nargs="?", help="the running image's ELF (relays on, #113)")
    ap.add_argument("--owner-watching", action="store_true", help="the owner is at the radio and OK'd the two key-ups")
    ap.add_argument("--write", action="store_true", help="allow the RAM write of %s" % SEARCH_SYM)
    ap.add_argument("--antenna", help="what the tunes key into, shown with each key-up line")
    ap.add_argument("--wait", type=int, default=120, help="seconds to wait for each tune (at most 600)")
    ap.add_argument("--owner-swr-stock", type=float, help="no radio: the owner's meter SWR for the stock search")
    ap.add_argument("--owner-swr-long", type=float, help="no radio: the owner's meter SWR for our search")
    ap.add_argument("--row-file")
    ap.add_argument("--rows-dir", default=DEFAULT_ROWS_DIR)
    ap.add_argument("--runs-dir", default=os.path.expanduser(run.DEFAULT_RUNS))
    ap.add_argument("--backup", help=argparse.SUPPRESS)
    ap.add_argument("--swd-khz", type=int)
    ap.add_argument("--dry-run", action="store_true", help="check the image and cache its fields, nothing sent")
    a = ap.parse_args(argv)
    a.runs_dir = os.path.expanduser(a.runs_dir)
    if not 1 <= a.wait <= 600:
        ap.error("--wait: 1-600")
    try:
        if a.owner_swr_stock is not None or a.owner_swr_long is not None:
            code, out = owner_swr(a)
            print("\n".join(out))
            return code
        if not a.elf:
            raise Refused("tune-compare needs the running image's ELF")
        if not a.owner_watching:
            raise Refused("every key-up needs the owner there and their OK: give --owner-watching once they said so")
        if not relays_on(a.elf):
            raise Refused("%s does not drive the tuner relays (no `grp` table: built without "
                          "-DPMR171_TUNER_RELAYS, #113): no tune would start" % a.elf)
        if a.dry_run:
            f = resolve(a.elf, a.rows_dir)
            print("dry run, nothing sent; relays on; fields: " + ", ".join(
                "%s %s" % (k, "0x%08x/%d" % v if v else "not found") for k, v in f.items()))
            return 0
        if not a.write:
            raise Refused("tune-compare writes the RAM byte %s: it needs --write" % SEARCH_SYM)
        if not a.antenna:
            raise Refused("--antenna: what the tunes key into")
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

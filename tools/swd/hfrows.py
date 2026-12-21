"""tx-row hf: the HF rows, every ham band 160 m to 10 m, one key-up per call (job H, docs/reports/hf-rows.md).

`run.py tx-row hf BAND MODE ELF`: the band's next step in its sequence (docs/reports/hf-tx-plan.md §3: Bn.1 step 1,
Bn.3 the SWR gate at step 1 and the band's readable step, Bn.4 the ladder), through tx-row's own guards and key-up
wait. It never keys and never writes. Each key-up goes in one CSV per band under the runs folder; then
`run.py tx-row hf BAND MODE ELF --owner-watts W --owner-swr S --volts-before V --volts-keyed V` (no radio) adds the
owner's readings, and the stop rules decide whether the band goes on. A stop ends the band for this image: no step
of it is keyed again. `--owner-stop` (no radio) records that the owner said stop.
"""

import argparse
import csv
import math
import os
import re
import time

FM, CW = 5, 2
MODES = {"fm": FM, "cw": CW}
# Test frequencies (Hz): CW in the band's CW segment, the FM carrier in its phone segment (40 m: tx-row's own
# 7.030 and 7.165 MHz; 10 m FM: 29.600 MHz; 60 m: the 5358.5 kHz channel's centre, 30 m: one spot for both).
# The dial guard accepts exactly these.
HZ = {"160m": (1825000, 1910000), "80m": (3550000, 3750000), "60m": (5358500, 5358500),
      "40m": (7030000, 7165000), "30m": (10120000, 10120000), "20m": (14050000, 14250000),
      "17m": (18085000, 18140000), "15m": (21050000, 21350000), "12m": (24905000, 24960000),
      "10m": (28050000, 29600000)}
# The band edges (Hz) a row's --hz must fall inside, ends left out (60 m: its one listed channel): the firmware's
# Region 2 band table, uhsdr/mchf-eclipse/drivers/ui/radio_management.c lines 127-139 (tune to tune + size), as
# bandInfo_region2 (line 203) lists them. 60 m takes only the 5358.5 kHz channel for now (hf-rows-5).
EDGES = {"160m": (1810000, 2000000), "80m": (3500000, 4000000), "60m": (5358500, 5358500), "40m": (7000000, 7300000),
         "30m": (10100000, 10150000), "20m": (14000000, 14350000), "17m": (18068000, 18168000),
         "15m": (21000000, 21450000), "12m": (24890000, 24990000), "10m": (28000000, 29700000)}
CW_ONLY = ("60m", "30m")       # an FM carrier row there waits on the owner's word (hf-rows-5)
# The owner's watts per step, FM, 16 Dec 2026 (docs/reports/power-steps-16dec.md); None: not measured.
P16 = {"160m": [0, None, 0.4, None, 1.3, 2.1, 3.6, 5.2, 6.7, 8.3, 11, 12, 13, 14, 15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18],
       "80m": [0, None, 0.1, None, 0.5, 0.8, 1.7, 3.3, 5, 7.1, 9.2, 11, 13, 15, 17, 19, 20, 22, 23, 23, 24, 24, 25, 25, 25],
       "40m": [0, 0, 0, 0, 0, 0, 0.1, 0.3, 0.5, 0.7, 1.2, 1.8, 3.3, 4.3, 5.5, 6.8, 8.8, 11, 13, 16, 17, 20, 21, 22, 23],
       "20m": [0, None, 0, None, 0, 0, 0, 0, 0.2, 0.5, 1.1, 2, 3.6, 5.4, 9.1, 12, 14, 16, 18, 19, 20, 20, 21, 21, 22],
       "17m": [0, None, 0, None, 0, 0, 0, 0, 0.3, 0.7, 1.8, 3.6, 6.3, 9.4, 12, 15, 16, 18, 19, 20, 33, 22, 23, 23, 23]}
GATE = {"160m": 5, "80m": 6, "40m": 9, "20m": 10, "17m": 10}   # the readable step (plan §3 Bn.3, from P16)
GATE_RANGE = (2, 10)          # --gate-step on a band P16 did not measure
COORD_ALONE = ("40m", "160m", "80m", "20m", "17m")             # step 1 only, with --owner-ok
FIFTHS = (1, 5, 10, 15, 20, 25)          # P16's fifths (its 25 steps); a ladder's are fifths(), to the image's top
TOP = None    # the image's top step, from tx-row's set_steps_top() in main (runner-30); None refuses a ladder past P16
WATT_STOP, LIMIT_10W, BN1_MAX_W, ONE_W = 21.0, 10.0, 1.0, 1.0
SWR_MAX, SWR_RISE, V_MIN, V_DROP = 2.0, 0.3, 9.0, 1.0
PA_MAX_C, PA_REST_AT_C, TEMP_NONE = 60, 45, 0x8000   # the PA rest: 45 C or less, 15 C under the stop; # waits on the owner's word
KEY_S, REST_S = 8, 35           # 8 s (was 5): the owner's yes in the 20 Dec sitting, so their meter settles
FM10_KEY_S = 2                # 10 m FM: docs/reports/fm-10m.md row 1 (line 33): "This branch's build, step 1, PTT 2 s"
WATT_PEAK, GAIN_MIN = 25.0, 0.07  # plan §3 stop rules: "A peak past 25 W", "Under 7 % more watts on two steps in a row"
NOT_READ = "not read"          # --not-read: a cleared stop's key-up nobody read (the owner, 20 Dec sitting)
NOT_READABLE = "not readable"     # --owner-swr not-readable: step 1 only, where the owner's meter shows no SWR
OUR_SWR_RISE = False   # the SWR rise rule on the owner's meter only: the radio's SWR reads high at low power (#150); the owner, sitting of 20 Dec 2026
NR_W = 5.0   # not-readable also under 5 W on the owner's meter: their tuner's meter shows no SWR there (the owner, sitting of 20 Dec 2026)


def nr_ok(step, owner_w):
    """--owner-swr not-readable is allowed at step 1, or where the owner's meter read under NR_W."""
    return str(step) == "1" or (owner_w is not None and owner_w < NR_W)
PA_STOP = re.compile(r"\bPA (peak|at the key-up|rise|heat guard)")   # keyup_stops' PA stops: they hold every band (rest())
REST_MAX_S = float(os.environ.get("PMR171_HF_REST_MAX_S", "300"))
REST_POLL_S = float(os.environ.get("PMR171_HF_REST_POLL_S", "5"))
PA_FIELDS = {"pa_c": "'pmr171_meters_glue.c'::meters.temp_c", "pa_ok": "'pmr171_meters_glue.c'::meters.have_temp"}
TRIP_FLAGS = 0x16             # meters.h: the watt limit (2), the SWR trip (4), the heat guard (16); 8 (no SWR) is no trip
TXL_MAGIC = (0x54584C32, 0x54584C33)    # TXL2, TXL3 (meters.h)
# The PRs every HF row needs in the image, each by a name it adds, looked for in the symbols and the debug info (the
# LTO build inlines txc_fmpl_held and renames txc_tune_keyup to txc_tune_keyup.lto_priv.0)
IMAGE_NEEDS = (("#36", "txc_fmpl_held"), ("#191", "txc_tune_keyup"))
# The owner's readings the rows take; anything else, NaN and infinity included, is refused
RANGE = {"owner_w": (0.0, 100.0), "owner_swr": (1.0, 10.0), "volts_before": (0.0, 20.0), "volts_keyed": (0.0, 20.0)}
UNFINISHED = "keyed, no result read: a reset or a lost SWD link while keyed leaves this line, and it stops the band"
COLS = ("utc", "unkey_t", "band", "mode", "block", "step", "hz", "key_by", "owner_watching", "gate", "keyups",
        "keyed_ms", "fwd_w", "refl_w", "swr", "swr_valid", "flags", "reason", "pa_key_c", "pa_peak_c", "pa_unkey_c",
        "raw_peak", "raw_rest", "raw_first", "raw_steady", "raw_now", "owner_w", "owner_swr", "volts_before",
        "volts_keyed", "stop", "row_file", "rest_tick", "cleared", "corrected", "hold_end")
PROMPT = re.compile(r"^(the owner keys now|key-up step for the coordinator)", re.M)   # keyup()'s key prompt
TICK_FIELD = {"tick": "uwTick"}    # the HAL's millisecond uptime: a reset sets it back (review of #196 at 18735df9, 1)
TICK_TOL = 0.02                    # the radio's clock and the host's, at most 2 % apart
RESET_WHY = {True: "and the radio's uptime went back, so it reset: a reset at the key-up leaves the same count",
             None: "and its uptime can't rule out a reset at the key-up, which leaves the same count"}
READINGS = {"owner-watts": "owner_w", "owner-swr": "owner_swr", "volts-before": "volts_before",
            "volts-keyed": "volts_keyed"}
RESET_ROW = "the radio's uptime went back during the row, so it reset"     # review of #196 at fc2f43f4, point 1
GAIN_STOP = "under 7 % more watts"   # ends that mode's ladder only (review of #196 at 18735df9, point 4)
NO_TICK_ROW = ("the radio's uptime was not read after the row: a reset and new key-ups after it can give the "
               "count the row expects")     # review of #196 at 8e157f2d, follow-up 1
NEW_LADDER = "a new ladder at"   # --clear-stop --hz: the mode's lines at other frequencies end (#197, Aram at 0be719b2)
NEW_LADDER_RE = re.compile(r"(?:^|; )\d{4}-\d\d-\d\d \d\d:\d\d:\d\d UTC by the \w+, the owner watching: "
                           + NEW_LADDER + r" \d+ Hz")
def line_hz(r):
    """A line's frequency. A line from before --hz has none, and no column records its dial: it was keyed at the
    runner's default for its band and mode (HZ)."""
    return r.get("hz") or str(HZ[r["band"]][1 if r["mode"] == "fm" else 0])


CLEAR = "the owner clears it: run.py tx-row hf %s %s ELF --clear-stop --key-by owner --owner-watching --reason TEXT"
ANSWERS = ("owner_w", "owner_swr", "volts_before", "volts_keyed")


class Refused(Exception):
    pass


def top_step():
    """The image's top power step (TOP), set by main from the ELF or --steps-top; refused when not set (runner-30)."""
    if TOP is None:
        raise Refused("the image's top power step is not set: name it with --steps-top N; it is never assumed")
    return TOP


def fifths():
    """1 and every fifth step to the image's top: 1, 5, ... 25 on master, to 30 from steps-30 (#214)."""
    return (1,) + tuple(range(5, top_step() + 1, 5))


def max_step(band):
    """The last step under the first one P16 puts at 21 W or more; the image's top on a band where none does."""
    w = P16.get(band)
    hot = [i + 1 for i, x in enumerate(w or []) if x is not None and x >= WATT_STOP]
    return hot[0] - 1 if hot else top_step()


def every_from(band):
    """The step from which the ladder keys every step: the plan's (the last fifth step whose next fifth P16 puts at
    10 W or more) and the brief's (the last step P16 puts under 10 W), whichever is lower; None: not measured."""
    w = P16.get(band)
    if not w:
        return None
    plan = next((k for k, k2 in zip(FIFTHS, FIFTHS[1:]) if w[k2 - 1] >= LIMIT_10W or k2 > max_step(band)), 25)
    brief = max(i + 1 for i, x in enumerate(w) if x is not None and x < LIMIT_10W)
    return min(plan, brief)


def ladder(band):
    """A measured band's ladder steps: fifths() and every step from every_from(), to max_step()."""
    top, k = max_step(band), every_from(band)
    return sorted(s for s in set(fifths()) | set(range(k, top_step() + 1)) if s <= top)


def gate_of(band, recs, arg):
    g = GATE.get(band) or (int(recs[0]["gate"]) if recs and recs[0]["gate"] else arg)
    if band not in GATE:
        if g is None:
            raise Refused("%s: P16 has no readable step here: name the SWR gate's second step with --gate-step %d-%d"
                          % (band, GATE_RANGE[0], GATE_RANGE[1]))
        if arg is not None and arg != g:
            raise Refused("--gate-step %d, the band's records use %d" % (arg, g))
        if not GATE_RANGE[0] <= g <= GATE_RANGE[1]:
            raise Refused("--gate-step %d: %d-%d" % (g, GATE_RANGE[0], GATE_RANGE[1]))
    return g


def next_step(band, mode, recs, gate):
    """(block, step) of the sequence's next key-up after recs (this band and mode's records, in order); None: done.
    10 m FM is its own row: step 1 only. A band P16 did not measure goes 5, 10, 15, 20, 25 after the gate, and every
    step once the owner's meter read 1 W at a step (the plan's choice)."""
    if band == "10m" and mode == "fm":
        seq = [("10 m FM row", 1)]
    else:
        seq = [("Bn.1", 1), ("Bn.3 gate", 1), ("Bn.3 gate", gate)]
    if len(recs) < len(seq):
        return seq[len(recs)]
    if len(seq) == 1:
        return None
    last = int(recs[-1]["step"])
    if band in P16:
        rest = [s for s in ladder(band) if s > last]
    else:
        one = any(r["owner_w"] and float(r["owner_w"]) >= ONE_W for r in recs)
        rest = [s for s in range(last + 1, top_step() + 1) if one or s in fifths()]
    return ("Bn.4 ladder", rest[0]) if rest else None


def who_keys(band, mode, step, a):
    """The coordinator alone keys only step 1 on 40, 160, 80, 20 and 17 m, with --owner-ok; every other row needs
    --owner-watching."""
    if a.key_by == "coordinator" and not a.owner_ok:
        raise Refused("the coordinator keys only with the owner's OK (--owner-ok)")
    alone = step == 1 and band in COORD_ALONE
    if not alone and not a.owner_watching:
        raise Refused("%s %s step %d needs the owner watching (--owner-watching): alone, the coordinator keys only "
                      "step 1 on 40, 160, 80, 20 and 17 m" % (band, mode.upper(), step))


def fnum(r, k):
    """r[k] as a number; None when empty, not a number, NaN or infinite: every stop rule takes None as a stop."""
    try:
        v = float(r.get(k))
    except (TypeError, ValueError):
        return None
    return v if math.isfinite(v) else None


def volts_arg(s):
    """--volts-before, --volts-keyed: a number, or not-read (the owner's yes, 20 Dec sitting: the CW screen shows no volts)."""
    return NOT_READ if s.strip().lower().replace("-", " ") == NOT_READ else float(s)


def swr_arg(s):
    """--owner-swr: a number, or not-readable (step 1 only; review of #196, point 9)."""
    return NOT_READABLE if s.strip().lower().replace("-", " ") == NOT_READABLE else float(s)


def t16(v):
    return None if v == TEMP_NONE else (v - 0x10000 if v & 0x8000 else v)


def keyup_stops(rec, prev, first_valid_swr):
    """The stop rules a key-up's own record breaks: any trip flag or reason, PA peak 60 C or not known, a PA rise
    more than twice the step before's (a rise under 1 C counts as 1 C: the reading is whole degrees), our valid SWR
    up 0.3 on the sequence's first valid one, a failed check."""
    out = []
    fl, reason = int(rec["flags"]), int(rec["reason"])
    if fl & TRIP_FLAGS or reason:
        out.append("trip (flags 0x%x, reason %d%s)" % (fl, reason, ", PA heat guard" if fl & 16 else ""))
    pk, k0 = fnum(rec, "pa_peak_c"), fnum(rec, "pa_key_c")
    if pk is None or pk >= PA_MAX_C:
        out.append("PA peak %s" % ("not known" if pk is None else "%d C, 60 C or more" % pk))
    elif k0 is None:
        out.append("PA at the key-up not known")
    elif prev is not None and fnum(prev, "pa_peak_c") is not None and fnum(prev, "pa_key_c") is not None:
        before = max(fnum(prev, "pa_peak_c") - fnum(prev, "pa_key_c"), 1)
        if pk - k0 > 2 * before:
            out.append("PA rise %d C, over twice the step before's %d C" % (pk - k0, before))
    if OUR_SWR_RISE and rec["swr_valid"] == "yes" and first_valid_swr is not None and float(rec["swr"]) >= first_valid_swr + SWR_RISE - 1e-9:
        out.append("our SWR %.2f, up 0.3 or more on %.2f" % (float(rec["swr"]), first_valid_swr))
    fwd = fnum(rec, "fwd_w")
    if fwd is not None and fwd > WATT_PEAK:       # the record's peak: the owner's meter averages (review point 7)
        out.append("our peak forward %.1f W, past 25 W" % fwd)
    if rec.get("result") == "failed":
        out.append("a check of the row failed")
    return out


def word_stops(w, c0, step, hz):
    """The stops the record's words break before they are judged: not read, not a TXL record, still keyed, another
    step or frequency, and a key-up count other than c0 + 1 (fell: a reset or a lost record; the same: no key-up
    counted; more: two key-ups in one row, of which only the last one's record can be read)."""
    if not w:
        return ["the record of a keyed row was not read"]
    out = []
    if w[0] not in TXL_MAGIC:
        out.append("the record's magic 0x%08x is not TXL2 or TXL3" % w[0])
    if w[1] < c0:
        out.append("the key-up count fell from %d to %d" % (c0, w[1]))
    elif w[1] == c0:
        out.append("no key-up counted (%d before and after)" % c0)
    elif w[1] > c0 + 1:
        out.append("%d key-ups in one row: only the last one's record can be read" % (w[1] - c0))
    if w[11] & 1:
        out.append("the record was read while still keyed")
    if w[7] != step:
        out.append("the record's step %d, not %d" % (w[7], step))
    if w[2] != hz:
        out.append("the record's frequency %d Hz, not %d Hz" % (w[2], hz))
    return out


def image_lacks(elf):
    """[(PR, name)] of IMAGE_NEEDS the image lacks."""
    with open(elf, "rb") as f:
        data = f.read()
    return [(pr, n) for pr, n in IMAGE_NEEDS if not re.search(re.escape(n.encode()) + rb"(\.lto_priv\.\d+)?\0", data)]


def answer_stops(rec, first, block, earlier=None):
    """The stop rules the owner's readings break; first: the sequence's first record (step 1); earlier: this mode's
    records before rec, in order (default [first]). The SWR base is the first readable owner's SWR: a step 1 marked
    not readable is never the base. The ladder's gain rule compares Bn.4 records only."""
    earlier = [x for x in ([first] if earlier is None else earlier) if x is not rec]
    out = []
    nr = rec.get("owner_swr") == NOT_READABLE and nr_ok(rec.get("step"), fnum(rec, "owner_w"))
    bad = [k for k in ANSWERS if fnum(rec, k) is None and not (k == "owner_swr" and nr)
           and not (k in ("volts_before", "volts_keyed") and rec.get(k) == NOT_READ)]
    if bad:
        return ["the owner's readings not numbers: %s" % ", ".join(bad)]
    w, s, vk = fnum(rec, "owner_w"), fnum(rec, "owner_swr"), fnum(rec, "volts_keyed")
    if w >= WATT_STOP:
        out.append("the owner's meter %.1f W, 21 W or more" % w)
    if w > WATT_PEAK:
        out.append("the owner's meter %.1f W, past 25 W" % w)
    if block in ("Bn.1", "10 m FM row") and w > BN1_MAX_W:        # 10 m FM's row is step 1 too
        out.append("step 1 gave %.1f W, over 1 W (plan Bn.1)" % w)
    if s is not None and s > SWR_MAX:
        out.append("the owner's SWR %.2f, over 2.0" % s)
    base = next((x for x in earlier if fnum(x, "owner_swr") is not None), None)
    if s is not None and base is not None and s >= fnum(base, "owner_swr") + SWR_RISE - 1e-9:
        out.append("the owner's SWR %.2f, up 0.3 or more on step %s's %.2f"
                   % (s, "1" if base is first else base["step"], fnum(base, "owner_swr")))
    if vk is not None and vk < V_MIN:
        out.append("keyed volts %.1f, under 9 V" % vk)
    v1 = fnum(first, "volts_keyed")
    if v1 is not None and vk is not None and rec is not first and vk <= v1 - V_DROP + 1e-9:
        out.append("keyed volts %.1f, 1 V or more under step 1's %.1f" % (vk, v1))
    if block == "Bn.4 ladder":
        lad = [fnum(x, "owner_w") for x in earlier if x.get("block") == "Bn.4 ladder"][-2:] + [w]
        if len(lad) == 3 and None not in lad and all(b < a * (1 + GAIN_MIN) - 1e-9 for a, b in zip(lad, lad[1:])):
            out.append(GAIN_STOP + " on two steps in a row (%s W)" % ", ".join("%g" % x for x in lad))
    return out


def csv_path(runs_dir, sha, band):
    return os.path.join(runs_dir, "hf-rows", sha[:16], "hf-%s.csv" % band)


def band_files(runs_dir, band="*"):
    """Every image's record file for the band (every band with "*"): a stop holds across rebuilt images."""
    import glob
    return sorted(glob.glob(os.path.join(runs_dir, "hf-rows", "*", "hf-%s.csv" % band)))


def load(path):
    if not os.path.exists(path):
        return []
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def save(path, recs):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".new"
    with open(tmp, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=COLS, extrasaction="ignore")
        w.writeheader()
        w.writerows(recs)
    os.replace(tmp, path)


def swap(path, row_file, new=None):
    """Read the file again and put new (None: nothing) where row_file's unfinished line is: a stop or a line another
    call wrote while this one waited stands (review of #196 at fc2f43f4, point 3)."""
    cur = load(path)
    i = next((i for i, r in enumerate(cur) if r["row_file"] == row_file and r["stop"] == UNFINISHED), None)
    if i is not None:
        del cur[i]
    if new is not None:
        cur.insert(len(cur) if i is None else i, new)
    if cur:
        save(path, cur)
    elif os.path.exists(path):
        os.remove(path)


CLEARED_WAS = re.compile(r"the owner watching: was: (.*?); why: ")     # owner_fix's cleared column


def pa_holds(r):
    """A PA stop holds every band until the PA reads 45 C or less live (hold_end), cleared or not: --clear-stop ends
    the band's stop, never its rest (review of #197 at ed5227ef, point 1)."""
    if r.get("hold_end"):
        return False
    return bool(PA_STOP.search(r["stop"] or "") or
                any(PA_STOP.search(x) for x in CLEARED_WAS.findall(r.get("cleared") or "")))


def holding(stops, mode):
    """The stops that hold this mode: all but another mode's 7 % rule (review of #196 at 18735df9, point 4)."""
    return [r for r in stops if r["mode"] == mode or not all(x.startswith(GAIN_STOP) for x in r["stop"].split("; "))]


def done(r):
    """A cleared line is a step done only with a key-up the record shows, and one that didn't trip: else the step is
    keyed again (review of #196 at fc2f43f4, point 2)."""
    try:
        return bool(r["fwd_w"]) and not (int(r["flags"] or 0) & TRIP_FLAGS or int(r["reason"] or 0))
    except ValueError:
        return False


def state(band, mode, recs):
    """This mode's records and the band's stop line (any mode's: a stop ends the band), or refuses."""
    mine = [r for r in recs if r["mode"] == mode and r["stop"] != UNFINISHED
            and not (r.get("cleared") and (not done(r) or r.get("owner_w") == NOT_READ))   # no key-up, a trip, or not read: not done
            and not NEW_LADDER_RE.search(r.get("cleared") or "")]     # a line of a ladder ended by a new one
    stops = [r for r in recs if r["stop"] and r["stop"] != UNFINISHED]     # an unfinished line: checked live, rest()
    return mine, stops


def answer(a, path, recs, band, mode):
    mine, stops = state(band, mode, recs)
    out = []
    if a.owner_stop:
        if recs and recs[-1]["stop"] != UNFINISHED:
            recs[-1]["stop"] = "; ".join(x for x in (recs[-1]["stop"], "the owner said stop") if x)
        else:
            recs.append(dict({k: "" for k in COLS}, utc=time.strftime("%Y-%m-%d %H:%M:%S"), band=band, mode=mode,
                             stop="the owner said stop"))
        save(path, recs)
        return 0, ["%s: stopped, the owner said stop; no step of it is keyed again (%s)" % (band, path)]
    if not mine:
        raise Refused("%s %s has no key-up to add readings to (%s)" % (band, mode.upper(), path))
    r = mine[-1]
    if getattr(a, "not_read", False):    # the owner, 20 Dec sitting: "Mark as not read"
        if not r.get("cleared"):         # a clear moves the stop into "cleared" ("was: ...")
            raise Refused("--not-read: only on a key-up whose stop the owner cleared (%s %s step %s)"
                          % (band, mode.upper(), r["step"]))
        for k in ANSWERS:
            r[k] = r[k] or NOT_READ
        save(path, recs)
        return 0, ["%s %s step %s: the owner's readings marked not read (a cleared stop's key-up)"
                   % (band, mode.upper(), r["step"])]
    if all(r[k] for k in ANSWERS):
        raise Refused("%s %s step %s already has the owner's readings" % (band, mode.upper(), r["step"]))
    vals = (a.owner_watts, a.owner_swr, a.volts_before, a.volts_keyed)
    if any(v is None for v in vals):
        raise Refused("the readings go in together: --owner-watts, --owner-swr, --volts-before and --volts-keyed")
    for k, v, opt in zip(ANSWERS, vals, ("owner-watts", "owner-swr", "volts-before", "volts-keyed")):
        lo, hi = RANGE[k]
        if v == NOT_READ and k in ("volts_before", "volts_keyed"):
            continue
        if v == NOT_READABLE:
            if not nr_ok(r["step"], a.owner_watts):
                raise Refused("--owner-swr not-readable: only at step 1 or under %g W on the owner's meter; step %s needs the owner's SWR" % (NR_W, r["step"]))
            continue
        if not (math.isfinite(v) and lo <= v <= hi):
            raise Refused("--%s %s: a number from %g to %g" % (opt, v, lo, hi))
    for k, v in zip(ANSWERS, vals):
        r[k] = v if isinstance(v, str) else "%g" % v
    st = answer_stops(r, mine[0], r["block"], mine[:-1])
    if st:
        r["stop"] = "; ".join(x for x in (r["stop"], *st) if x)
    save(path, recs)
    out.append("%s %s step %s: the owner's %.1f W, SWR %s, %s V before, %s V keyed"
               % (band, mode.upper(), r["step"], vals[0], vals[1] if vals[1] == NOT_READABLE else "%.2f" % vals[1],
                  *(v if isinstance(v, str) else "%.1f" % v for v in vals[2:])))
    if r["stop"]:
        out.append("%s: stopped: %s; no step of it is keyed again (step %s at %s Hz)"
                   % (band, r["stop"], r["step"], r["hz"]))
        return 3, out
    gate = int(r["gate"]) if r["gate"] else None
    n = next_step(band, mode, mine, gate) if gate else None
    out.append("next: %s" % ("%s step %d" % n if n else "none: the %s sequence is done" % mode.upper()))
    return 0, out


def reset_seen(rest_tick, now):
    """rest_tick: "uptime ms, host time at the read's end, its seconds" from rest(); now: (uptime ms, host time at the
    read's start, its seconds). True: the uptime went back, so the radio reset; False: it rose too far for a reset
    since; None: not known (an uptime not read, or too short to tell)."""
    try:
        t0, h0, d0 = (float(x) for x in rest_tick.split())
        t1, h1, d1 = float(now[0]), now[1], now[2]
    except (AttributeError, TypeError, ValueError, IndexError):
        return None
    gap = (h1 - h0) * 1000.0               # the least time between the two reads
    if t1 < t0 or (gap >= 0 and t1 - t0 < gap * (1 - TICK_TOL)):
        return True
    if gap >= 0 and t1 - t0 > gap + (d0 + d1) * 1000.0 - t0:     # a reset since leaves at most the whole span less t0
        return False
    return None


def unfinished(r, count, tick):
    """An unfinished line on disk (a killed wait, a lost SWD link or a reset): None when nothing keyed, so the line
    goes, or why the band stops (review of #196 at 18735df9, points 1 and 2)."""
    try:
        with open(r["row_file"], encoding="utf-8", errors="replace") as f:
            txt = f.read()
    except (OSError, TypeError, ValueError):
        return "its row file %s can't be read: whether it keyed is not known" % (r["row_file"] or "(none)")
    c0 = int(r["keyups"]) if (r["keyups"] or "").isdigit() else None
    if re.search(r"^keyed:", txt, re.M):
        return "the row file says keyed"
    if c0 is None or count != c0:
        return "the key-up count is %s, %s before the row" % (count, r["keyups"] or "not known")
    if not PROMPT.search(txt):
        return None
    rs = reset_seen(r.get("rest_tick", ""), tick)
    return None if rs is False else "the key prompt was shown and the count is still %d, %s" % (c0, RESET_WHY[rs])


def owner_fix(a, path, band, mode):
    """--clear-stop and --correct: the owner's, with the owner watching; each logs who, when and why in the record,
    and the old value stays (review of #196 at 18735df9, points 2 and 3)."""
    if getattr(a, "key_by", None) != "owner":  # waits on the owner's word
        raise Refused("--clear-stop and --correct: only with --key-by owner typed on the command (no default)")
    if not a.owner_watching:
        raise Refused("--clear-stop and --correct: only with the owner watching (--owner-watching)")
    if not (a.reason or "").strip():
        raise Refused("--clear-stop and --correct need --reason: why, in a few words")
    if a.clear_stop and a.correct:
        raise Refused("one at a time: --clear-stop or --correct")
    who = "%s by the %s, the owner watching" % (time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime()), a.key_by)
    out = []
    if a.clear_stop:
        for p in band_files(a.runs_dir, band):
            rs, n = load(p), len(out)
            for r in rs:
                if r["mode"] == mode and r["stop"]:
                    out.append("cleared: %s %s step %s in %s: %s" % (band, mode.upper(), r["step"] or "-", p, r["stop"]))
                    r["cleared"] = "; ".join(x for x in (r.get("cleared"), "%s: was: %s; why: %s"
                                                         % (who, r["stop"], a.reason)) if x)
                    r["stop"] = ""
                if a.hz is not None and r["mode"] == mode and line_hz(r) != str(a.hz) and \
                        not NEW_LADDER_RE.search(r.get("cleared") or ""):      # #197: a new frequency, a new ladder
                    out.append("new ladder: %s %s step %s in %s, at %s Hz, ends; %d Hz starts from step 1"
                               % (band, mode.upper(), r["step"] or "-", p, line_hz(r), a.hz))
                    r["cleared"] = "; ".join(x for x in (r.get("cleared"), "%s: %s %d Hz; why: %s"
                                                         % (who, NEW_LADDER, a.hz, a.reason)) if x)
            if len(out) > n and not getattr(a, "dry_run", False):
                save(p, rs)
        if not out:
            raise Refused("%s %s: no stop to clear" % (band, mode.upper()))
        if getattr(a, "dry_run", False):
            return 0, out + ["dry run: nothing written"]
        return 0, out + ["logged in each line's cleared column: %s; why: %s" % (who, a.reason)]
    name, v = a.correct
    k = READINGS.get(name)
    if k is None:
        raise Refused("--correct: one of %s" % ", ".join(READINGS))
    recs = load(path)
    mine = state(band, mode, recs)[0]
    blk = getattr(a, "block", None)
    done = [r for r in mine if r[k] and (a.step is None or r["step"] == str(a.step)) and blk in (None, r["block"])]
    if a.step is not None and blk is None and len({r["block"] for r in done}) > 1:     # review at fc2f43f4, point 4
        raise Refused("--correct --step %d: that step has the %s in %s: name one with --block"
                      % (a.step, name, " and ".join(sorted({r["block"] for r in done}))))
    if not done:
        raise Refused("%s %s%s: no %s recorded to correct (%s)" % (band, mode.upper(), "" if a.step is None else
                                                                  " step %d" % a.step, name, path))
    r = done[-1]
    try:
        v = swr_arg(v) if k == "owner_swr" else float(v)
    except ValueError:
        raise Refused("--correct %s %s: a number" % (name, v))
    if v == NOT_READABLE:
        if not nr_ok(r["step"], fnum(r, "owner_w")):
            raise Refused("--owner-swr not-readable: only at step 1 or under %g W on the owner's meter; step %s needs the owner's SWR" % (NR_W, r["step"]))
    elif not (math.isfinite(v) and RANGE[k][0] <= v <= RANGE[k][1]):
        raise Refused("--correct %s %s: a number from %g to %g" % (name, v, RANGE[k][0], RANGE[k][1]))
    old, r[k] = r[k], v if v == NOT_READABLE else "%g" % v
    r["corrected"] = "; ".join(x for x in (r.get("corrected"), "%s: %s %s -> %s; why: %s"
                                           % (who, name, old, r[k], a.reason)) if x)
    st = answer_stops(r, mine[0], r["block"], mine[:mine.index(r)]) if all(r[x] for x in ANSWERS) else []
    new = [x for x in st if x not in (r["stop"] or "")]
    if new:
        r["stop"] = "; ".join(x for x in (r["stop"], *new) if x)
    if getattr(a, "dry_run", False):
        out.append("dry run: nothing written")
    else:
        save(path, recs)
    out.append("corrected: %s %s step %s: %s %s -> %s; the old value stays in the record's corrected column"
               % (band, mode.upper(), r["step"], name, old, r[k]))
    if new:
        out.append("%s: stopped: %s; no step of it is keyed again" % (band, "; ".join(new)))
        return 3, out
    if r["stop"]:
        out.append("%s still stopped: %s; %s, if the correction settles it" % (band, r["stop"], CLEAR % (band, mode)))
    return 0, out


def plan_line(band, mode, gate):
    if band == "10m" and mode == "fm":
        return "10 m FM: its own row, step 1 only, after 10 m CW's step 1"
    lad = ("%s" % ", ".join(map(str, ladder(band))) if band in P16 else
           "%s, every step once one reads 1 W" % ", ".join(map(str, fifths()[1:])))
    return "sequence: Bn.1 step 1; Bn.3 gate steps 1 and %s; Bn.4 ladder %s (above the gate), to step %d" % (
        gate if gate else "--gate-step", lad, max_step(band))


def main(argv, T):
    """T: tx-row's module globals (txrows.py), whose Row, guards and key-up wait the HF rows use."""
    run = T["run"]
    ap = argparse.ArgumentParser(prog="run.py tx-row hf", description="the HF rows: one key-up per call, never keys")
    ap.add_argument("band", choices=sorted(HZ, key=lambda b: -int(b[:-1])))
    ap.add_argument("mode", choices=sorted(MODES))
    ap.add_argument("elf")
    ap.add_argument("--key-by", choices=("owner", "coordinator"))
    ap.add_argument("--owner-ok", action="store_true")
    ap.add_argument("--owner-watching", action="store_true")
    ap.add_argument("--hz", type=int, help="the clear frequency the person picked, inside the band's edges; "
                    "default the band's test frequency (HZ)")
    ap.add_argument("--gate-step", type=int, help="the SWR gate's second step, on a band P16 did not measure")
    ap.add_argument("--wait", type=int, default=120)
    ap.add_argument("--antenna")
    ap.add_argument("--phone")
    ap.add_argument("--app")
    ap.add_argument("--extra", action="append")
    ap.add_argument("--swd-khz", type=int)
    ap.add_argument("--probe-type", choices=tuple(run.PROBE_CFG), default="stlink")
    ap.add_argument("--probe-serial")
    ap.add_argument("--owner-watts", type=float)
    ap.add_argument("--owner-swr", type=swr_arg, help="the owner's SWR; at step 1, not-readable if none shows")
    ap.add_argument("--volts-before", type=volts_arg)
    ap.add_argument("--volts-keyed", type=volts_arg)
    ap.add_argument("--not-read", action="store_true", help="a cleared stop's key-up: its readings marked not read")
    ap.add_argument("--owner-stop", action="store_true", help="no radio: the owner said stop; the band ends")
    ap.add_argument("--clear-stop", action="store_true",
                    help="no radio: the owner clears the band's stops in this mode, any image (--owner-watching, --reason)")
    ap.add_argument("--correct", nargs=2, metavar=("READING", "VALUE"),
                    help="no radio: the owner corrects a reading (%s; --owner-watching, --reason); the old value stays"
                    % ", ".join(READINGS))
    ap.add_argument("--reason", help="--clear-stop, --correct: why, logged in the record")
    ap.add_argument("--step", type=int, help="--correct: the step (default: the last one with that reading)")
    ap.add_argument("--block", help="--correct: the block (Bn.1, Bn.3, Bn.4), when the step is in more than one")
    ap.add_argument("--rows-dir", default=T["DEFAULT_ROWS_DIR"])
    ap.add_argument("--runs-dir", default=os.path.expanduser(run.DEFAULT_RUNS))
    ap.add_argument("--backup", help=argparse.SUPPRESS)
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--steps-top", type=int, help="the image's top power step, only when it can't be read from the ELF")
    a = ap.parse_args(argv)
    a.argv, a.runs_dir, a.n = argv, os.path.expanduser(a.runs_dir), None
    if a.key_by is None and not (a.clear_stop or a.correct):
        a.key_by = "owner"     # a row's default; --clear-stop and --correct take it typed, no default # waits on the owner's word
    if not 1 <= a.wait <= T["WAIT_MAX_S"]:
        ap.error("--wait: 1-%d" % T["WAIT_MAX_S"])
    if a.phone and not a.app:
        ap.error("--phone needs --app")
    if a.probe_serial is not None and not run.SERIAL_FORM.fullmatch(a.probe_serial):
        ap.error("--probe-serial: 1-40 letters and digits")
    run.set_probe(a.probe_type, a.probe_serial)
    band, mode = a.band, a.mode
    hz = HZ[band][1 if mode == "fm" else 0] if a.hz is None else a.hz
    saved = {k: T[k] for k in ("FIELDS", "TX_BANDS")}
    T["FIELDS"] = dict(T["FIELDS"], **PA_FIELDS, **TICK_FIELD)
    T["TX_BANDS"] = tuple((h, h, b.replace("m", " m")) for b, hs in HZ.items()
                         for h in sorted(set(hs) | ({hz} if b == band else set())))
    try:
        return _main(a, T, run, band, mode, hz)
    finally:
        T.update(saved)


def _main(a, T, run, band, mode, hz):
    global TOP
    try:
        if band in CW_ONLY and mode == "fm":
            raise Refused("%s FM: CW rows only on 60 m and 30 m; an FM carrier row there waits on the owner's word"
                          % band)
        lo, hi = EDGES[band]
        if a.hz is not None and not (a.hz == lo == hi or lo < a.hz < hi):
            raise Refused("--hz %d: %s rows take %s" % (a.hz, band, "only %d Hz for now" % lo if lo == hi else
                                                         "above %d and below %d Hz (the band's edges)" % (lo, hi)))
        if not os.path.exists(a.elf):
            raise Refused("no ELF at %s" % a.elf)
        steps = T["set_steps_top"](a.elf, a.steps_top)     # runner-30: before any ladder or key-up
        TOP = T["STEPS"]
        sha = T["elf_sha"](a.elf)
        path = csv_path(a.runs_dir, sha, band)
        recs = load(path)
        if a.clear_stop or a.correct:
            code, out = owner_fix(a, path, band, mode)
            print("\n".join(out))
            return code
        if a.owner_stop or a.not_read or any(v is not None for v in (a.owner_watts, a.owner_swr, a.volts_before, a.volts_keyed)):
            code, out = answer(a, path, recs, band, mode)
            print("\n".join(out))
            return code
        missing = image_lacks(a.elf)
        if missing:
            raise Refused("%s lacks %s: every HF row needs them" % (a.elf, ", ".join("%s (%s)" % m for m in missing)))
        mine, stops = state(band, mode, recs)
        others = [(p, load(p)) for p in band_files(a.runs_dir, band) if os.path.abspath(p) != os.path.abspath(path)]
        stops += [r for p, rs in others for r in rs if r["stop"] and r["stop"] != UNFINISHED]  # another image's holds
        pend = [(path, recs, r) for r in recs if r["stop"] == UNFINISHED] + [
            (p, rs, r) for p, rs in others for r in rs if r["stop"] == UNFINISHED]     # checked live in rest()
        stops = holding(stops, mode)
        if stops:
            raise Refused("%s stopped at %s step %s: %s; no step of it is keyed again%s; %s"
                          % (band, stops[0]["mode"].upper(), stops[0]["step"] or "-", stops[0]["stop"],
                             " (that row at %s Hz)" % stops[0]["hz"] if stops[0].get("hz") else "",
                             CLEAR % (band, stops[0]["mode"])))
        off = sorted({line_hz(r) for r in mine if line_hz(r) != str(hz)})     # #197, Aram at 0be719b2: --hz is locked in a ladder
        if off:
            raise Refused("%s %s: the ladder's rows are at %s Hz, this row at %d Hz; the 7 %% and SWR rules compare one "
                          "frequency, so a new frequency is a new ladder from step 1, which the owner starts: run.py "
                          "tx-row hf %s %s ELF --hz %d --clear-stop --key-by owner --owner-watching --reason TEXT"
                          % (band, mode.upper(), ", ".join(off), hz, band, mode, hz))
        if mine and not all(mine[-1][k] for k in ANSWERS):
            raise Refused("%s %s step %s: the owner's readings first: run.py tx-row hf %s %s ELF --owner-watts W "
                          "--owner-swr S --volts-before V --volts-keyed V" % (band, mode.upper(), mine[-1]["step"], band, mode))
        if band == "10m" and mode == "fm":
            cw = [r for r in recs if r["mode"] == "cw" and all(r[k] for k in ANSWERS)]
            if not cw:
                raise Refused("10 m CW first: 10 m FM keys only after 10 m CW's step 1 has the owner's readings")
        gate = 1 if band == "10m" and mode == "fm" else gate_of(band, mine, a.gate_step)
        nx = next_step(band, mode, mine, gate)
        if a.dry_run:
            f = T["resolve"](a.elf, a.rows_dir)
            print("dry run, nothing sent; " + steps)
            print("dry run, nothing sent: %s %s at %d Hz; %s" % (band, mode.upper(), hz, plan_line(band, mode, gate)))
            print("next: %s; the coordinator alone: %s; records: %s" % (
                "%s step %d" % nx if nx else "none", "step 1 only, with --owner-ok" if band in COORD_ALONE and
                not (band == "10m") else "never: --owner-watching on every row", path))
            if pend:
                print("unfinished: %d line(s) of an earlier row, read against the radio before the next key-up" % len(pend))
            print("fields: " + ", ".join("%s %s" % (k, "0x%08x/%d" % v if v else "not found") for k, v in f.items()))
            if nx:
                who_keys(band, mode, nx[1], a)
                print("who keys: allowed for %s step %d" % nx)
            try:                                 # hf-rows-8: every line above printed, then the refusal
                T["need_fields"](f, a.elf)
            except T["Refused"] as e:
                raise Refused(str(e))
            return 0
        if nx is None:
            raise Refused("%s %s: the sequence is done" % (band, mode.upper()))
        block, step = nx
        who_keys(band, mode, step, a)
    except (Refused, T["Refused"], run.Refused) as e:
        print("refused: %s" % e)
        return 2
    key_s = FM10_KEY_S if band == "10m" and mode == "fm" else KEY_S
    spec = T["R"]("hf %s %s" % (band, mode), "HF %s %s, %s step %d" % (band.replace("m", " m"), mode.upper(), block, step),
                  mode=MODES[mode], step=step, hz=hz, hold=key_s, hf=True,
                  key=("straight key down, %d s" if mode == "cw" else "PTT on the mic, carrier, %d s") % key_s,
                  settles="docs/reports/hf-tx-plan.md §3 %s on %s" % (block, band))
    a.n = spec["n"]

    class HFRow(T["Row"]):
        def __init__(self, args):
            self.args, self.spec = args, spec
            os.makedirs(args.rows_dir, exist_ok=True)
            stamp = run.utc("%Y%m%dT%H%M%SZ")
            base = os.path.join(args.rows_dir, "hf-%s-%s-%02d-%s" % (band, mode, step, stamp))
            self.path, k = base + ".txt", 2
            while os.path.exists(self.path):
                self.path, k = "%s.%d.txt" % (base, k), k + 1
            self.lines, self.summary, self.fails = [], [], []
            self.rec = run.Record(args.runs_dir, "tx-row-hf-%s" % band)

    row = HFRow(a)
    txl = run.diag_symbol(a.elf, run.TXL_SYM, run.TXL_WORDS, need=False)
    words = run.TXL_WORDS_RAW
    c0 = tick1 = None
    try:
        if txl is None:
            raise Refused("%s has no %s" % (a.elf, run.TXL_SYM))
        f = T["resolve"](a.elf, a.rows_dir)
        c0, tick0 = rest(row, a, f, txl, words, recs, mine, T, run, pend)
        late = holding([r for p in band_files(a.runs_dir, band) for r in load(p) if r["stop"] and r["stop"] != UNFINISHED],
                       mode)             # a stop given while the row waited stands (review at fc2f43f4, point 3)
        if late:
            c0 = None
            raise Refused("%s stopped at %s step %s while the row waited: %s; nothing keyed; %s" % (
                band, late[0]["mode"].upper(), late[0]["step"] or "-", late[0]["stop"], CLEAR % (band, late[0]["mode"])))
        pending = record([], a, band, mode, block, step, hz, gate, 0, row.path)
        pending.update(keyups=c0, stop=UNFINISHED, rest_tick="" if tick0[0] is None else
                       "%d %.3f %.3f" % (tick0[0], tick0[1] + tick0[2], tick0[2]))       # on disk before the key-up: a reset leaves it, a stop
        save(path, load(path) + [pending])
        code = T["do_row"](row)
    except (Refused, T["Refused"], run.Refused) as e:
        row.add("refused: %s" % e, show=True)
        code = 2
    except run.RunError as e:
        row.add("error: %s" % e, show=True)
        code = 1
    if c0 is not None:
        try:
            h = time.time()
            rd = row.session("after", ["init"] + (["mdb 0x%08x %d" % f["tick"]] if f.get("tick") else [])
                             + ["mdw 0x%08x %d" % (txl, words), "shutdown"])
            tick1 = (T["field"](rd, f.get("tick")), h, time.time() - h)
            w = run.words_at(rd, txl, words, 0) or run.words_at(rd, txl, run.TXL_WORDS, 0)
        except (run.RunError, Refused, T["Refused"], run.Refused) as e:
            w = None
            row.add("error: the record's read after the row: %s" % e, show=True)
        keyed = any(l.startswith("keyed:") for l in row.lines)
        reset = reset_seen(pending["rest_tick"], tick1)     # after every row (review at fc2f43f4, point 1)
        why = None                 # None: the stop rules; "": nothing keyed, so the pending line goes (#196, points 1, 2)
        if not keyed and (w is None or w[1] == c0):
            if not PROMPT.search("\n".join(row.lines)):
                why = RESET_ROW if reset is True else ""     # never asked to key, the count the same or not read
            elif w is not None:    # asked, the count the same: only the uptime tells no key-up from a reset at it
                why = "" if reset is False else "the key prompt was shown and the count is still %d, %s" % (
                    c0, RESET_WHY[reset])
        if why == "":
            swap(path, row.path)
        else:
            rose = w if w and w[1] > c0 else None    # only a key-up the count shows fills the record (fc2f43f4, point 2)
            rec = record(rose or [], a, band, mode, block, step, hz, gate, code, row.path)
            if w:
                rec["keyups"] = w[1]
            prev = mine[-1] if mine else None
            fv = next((float(r["swr"]) for r in mine if r["swr_valid"] == "yes"), None)
            st = [why] if why else word_stops(w, c0, step, hz) + (keyup_stops(rec, prev, fv) if rose else [])
            if not why and reset is True:
                st.insert(0, RESET_ROW)
            elif not why and reset is None:     # review of #196 at 8e157f2d, follow-up 1; #197 at ed5227ef, 5
                st.insert(0, NO_TICK_ROW)
            if not why and rose and w[3] > (key_s + T["KEY_GRACE_S"]) * 1000:     # review of #196 at 18735df9, point 7
                st.append("keyed %.1f s, past the row's %d s and its %d s grace" % (w[3] / 1000.0, key_s, T["KEY_GRACE_S"]))
            rec["stop"] = "; ".join(st)
            swap(path, row.path, rec)
            row.add("record: %s step %d in %s%s" % (mode.upper(), step, path, "; band stopped: %s (at %d Hz)"
                                                    % (rec["stop"], hz) if st else ""), show=True)
            if not st:
                row.add("then, no radio: run.py tx-row hf %s %s ELF --owner-watts W --owner-swr S --volts-before V "
                        "--volts-keyed V" % (band, mode), show=True)
            code = 3 if st else code
    row.rec.write(row.summary)
    print("row file: %s" % row.path)
    return code


def rest(row, a, f, txl, words, recs, mine, T, run, pend=()):
    """The key-up count before the row, after the rest: 35 s from the band's last unkey, and the PA read live
    (polled, at most REST_MAX_S); before a band's first row and the first row after a PA stop, the PA at 45 C or less
    (PA_REST_AT_C; the owner's question Q116). Refuses a PA not read live. pend: (file, its lines, line)
    of each unfinished line, read against the first poll. Returns the count and the uptime read (reset_seen)."""
    last = max((float(r["unkey_t"]) for r in recs if r["unkey_t"]), default=None)
    start = not [r for r in recs if r["stop"] != UNFINISHED and r["fwd_w"]      # this image's first keyed row on the
                 and not NEW_LADDER_RE.search(r.get("cleared") or "")]  # band, a new ladder's too (Q116; #197 point 2)
    holds = []           # review point 8: a PA stop on any band, any image, holds every band until the PA reads
    for p in band_files(a.runs_dir):     # 45 C or less (PA_REST_AT_C, not the band's first reading + 2 C), read
        rs = load(p)                     # live once: then the hold ends (review of #196 at 18735df9, point 3)
        pa = [r for r in rs if pa_holds(r)]
        if pa:
            holds.append((rs[0]["band"], p))
    hold = holds[0][0] if holds else None
    cmds = ["init"] + ["mdb 0x%08x %d" % f[k] for k in PA_FIELDS if f.get(k)] + ["mdw 0x%08x %d" % (txl, words), "shutdown"]
    t0 = time.monotonic()
    if f.get("tick"):
        cmds.insert(1, "mdb 0x%08x %d" % f["tick"])
    while True:
        h = time.time()
        rd = row.session("rest", cmds)
        tick = (T["field"](rd, f.get("tick")), h, time.time() - h)
        w = run.words_at(rd, txl, words, 0) or run.words_at(rd, txl, run.TXL_WORDS, 0)
        if w is None:
            raise run.RunError("the read of %s missing" % run.TXL_SYM)
        stopped = []
        for p, rs, r in pend:            # review of #196 at 18735df9, points 1 and 2
            why = unfinished(r, w[1], tick)
            if why is None:
                swap(p, r["row_file"])
                row.add("an unfinished line goes (%s %s step %s, %s): nothing keyed" % (r["band"], r["mode"].upper(),
                                                                                       r["step"], p), show=True)
            else:
                r["stop"] = "%s (%s)" % (UNFINISHED, why)
                swap(p, r["row_file"], r)
                stopped.append(r)
        pend = ()
        if stopped:
            raise Refused("%s stopped at %s step %s: %s; no step of it is keyed again; %s" % (
                stopped[0]["band"], stopped[0]["mode"].upper(), stopped[0]["step"], stopped[0]["stop"],
                CLEAR % (stopped[0]["band"], stopped[0]["mode"])))
        ok, c = T["field"](rd, f.get("pa_ok")), T["field"](rd, f.get("pa_c"))
        if not ok or c is None:
            raise Refused("the PA temperature is not read live (%s): the rest rule can't be checked"
                          % PA_FIELDS["pa_c"])
        c = c - 0x10000 if c & 0x8000 else c
        gap = time.time() - last if last is not None else REST_S
        if gap >= REST_S and (c <= PA_REST_AT_C or not (start or holds)):  # waits on the owner's word (Q116)
            for hb, p in holds:      # at the rest, read live: each hold ends, and the record says when
                rs = load(p)
                for r in rs:
                    if pa_holds(r):
                        r["hold_end"] = "%s: PA %d C, at or under the %d C rest" % (
                            time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime()), c, PA_REST_AT_C)
                save(p, rs)
                row.add("rest: %s's PA stop no longer holds every band: PA %d C" % (hb, c), show=True)
            row.add("rest: %d s since the last unkey, PA %d C, %s" % (gap, c, "at or under %d C" % PA_REST_AT_C
                                                                       if start or holds else "mid-ladder, no PA stop"),
                    show=True)
            return w[1], tick
        if time.monotonic() - t0 >= REST_MAX_S:
            raise Refused("rest: PA %d C, the rest is %d C or less, %d s since the unkey: still resting after %d s;"
                          " call again%s" % (c, PA_REST_AT_C, gap, REST_MAX_S, "" if hold is None else
                                             "; %s's PA stop holds every band until the PA reads %d C or less"
                                             % (hold, PA_REST_AT_C)))
        time.sleep(REST_POLL_S)


def record(w, a, band, mode, block, step, hz, gate, code, row_file):
    r = {k: "" for k in COLS}
    r.update(utc=time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime()), unkey_t="%.0f" % time.time(), band=band,
             mode=mode, block=block, step=step, hz=hz, key_by=a.key_by, owner_watching="yes" if a.owner_watching
             else "no", gate=gate, row_file=row_file, result="failed" if code == 3 else "")
    if not w:
        return r
    scale = w[10] >> 16 if 50 <= w[10] >> 16 <= 5000 else 100
    valid = not (w[11] & 8) and w[6] and w[4] * 100.0 / scale >= 80 and w[5] <= w[4]
    pk, pu = t16(w[12] >> 16), t16(w[13] & 0xFFFF)
    k0 = t16(w[12] & 0xFFFF)
    r.update(keyups=w[1], keyed_ms=w[3], fwd_w="%.3f" % (w[4] / 1000.0), refl_w="%.3f" % (w[5] / 1000.0),
             swr="%.2f" % (w[6] / 100.0), swr_valid="yes" if valid else "no", flags=w[11] & 0xFF,
             reason=w[11] >> 8 & 0xFF, pa_key_c="" if k0 is None else k0, pa_peak_c="" if pk is None else pk,
             pa_unkey_c="" if pu is None else pu, raw_peak="%d/%d" % (w[14] & 0xFFFF, w[14] >> 16))
    if len(w) >= 20 and w[0] == 0x54584C33:      # TXL3 (txlast-raw): at rest, first, steady, now
        for k, i in (("raw_rest", 15), ("raw_first", 16), ("raw_steady", 17), ("raw_now", 19)):
            r[k] = "%d/%d" % (w[i] & 0xFFFF, w[i] >> 16)
    return r

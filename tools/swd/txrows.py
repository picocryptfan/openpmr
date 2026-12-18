"""tx-row: one call per TX radio row of the tx-plan's testing list (docs/device-runs.md, TX rows).

Reached as `run.py tx-row N ELF`. The runner never keys and never writes: it reads the state, checks the
guards, then waits for the owner's key-up (or prints the coordinator's key-up step, step 1 only), reads
keyed, waits for the unkey and reads again. Every line goes to one file per row under build/tx-rows/.
"""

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
STEPS = 25                                   # PMR171_POWER_STEPS: the step is 25 - ts.power_level
# The bands the rows use, as allocated in all three IARU regions; a dial outside them is refused.
TX_BANDS = ((3500000, 3800000, "80 m"), (7000000, 7200000, "40 m"), (14000000, 14350000, "20 m"),
            (24890000, 24990000, "12 m"), (28000000, 29700000, "10 m"), (144000000, 146000000, "2 m"))
FIELDS = {"step": "ts.power_level", "dial": "df.tune_new", "mode": "ts.dmod_mode",
          "txrx": "ts.txrx_mode", "pitch": "ts.cw_sidetone_freq", "split": "ts.vfo_mem_mode",
          "tune": "ts.tune_power_level", "offset": "ts.cw_offset_mode", "xit": "'pmr171_uikeys_glue.c'::st.rx.sel"}
SPLIT_BIT = 0x80                             # VFO_MEM_MODE_SPLIT in ts.vfo_mem_mode
# R/X's pick (uikeys.h uk_rx_t.sel): XIT adds its offset to the TX frequency at the key-up, so a row refuses
# while it is picked, as for split. RIT moves receive only (UHSDR's ts.rit_value), so it is no guard.
UK_RX_XIT = 2
# ts.cw_offset_mode: the index into radio_management.c's CW mode table (0-2 offset in TX, 3-5 in RX, 6-8 shift;
# USB, LSB and auto in each), as the menu shows it.
CW_OFFSET_MODES = 9
HZ_CW = 7030000                              # #130's radio rows: 40 m, 7.030 MHz, CW
# The row's key time is its hold, or the end of its trip window (row 18's TX timer may unkey up to 42 s);
# "unkey now" prints this long after it, for the person's release and one poll.
KEY_GRACE_S = 2
TUNE_KEEP = 25                               # PA_LEVEL_TUNE_KEEP_CURRENT: TUNE keeps ts.power_level
# Before a key-up above step 1: a step-1 key-up (rows 2-4) into the same antenna on the same band, with
# a valid SWR at most this (the review of PR #34: antenna and SWR confirmed before the higher steps).
# fix-sitting-5: row 62 on the owner's 40 m dial (review-sitting-3 M-a), row 63 at 7.030 MHz for the CW rows (L-a).
CONFIRM_ROWS, SWR_CONFIRM_MAX = (2, 3, 4, 52, 53, 62, 63), 2.0
# fix-sitting-2 (review-sitting-2, M1): on the owner's dial, the step-1 row's SWR counts only within this share of
# the dial of the row it gates (0.5 %: 17.5 kHz on 80 m, 35 kHz on 40 m, 125 kHz on 12 m). An antenna's SWR moves
# with the distance from its match in proportion to the frequency, so one share holds on every band; a step-1
# key-up on the new dial costs 3 s at step 1, so the window is kept tight.
SWR_DIAL_SHARE = 0.005
# M3: tuner-plan rows 5, 7 and 8 need the relay image (built with -DPMR171_TUNER_RELAYS, after tuner-plan row 2,
# the relay test, passed); without it long TUNE is held off (pmr171_tuner_glue.c, TUN_RELAYS_ON). No symbol, setting
# or table entry the runner can read tells that image apart (its relay code is static), so the rows refuse.
RELAY_BLOCK = ("needs the tuner relay image (built with -DPMR171_TUNER_RELAYS), and tuner-plan row 2, the relay "
               "test, passed first; no read tells that image from one with long TUNE held off, so this row refuses "
               "until the image carries a marker the runner can check")
# M2: rows 54-55 expect #50's 80 m cap; its drive_caps table (firmware/eepromcal/eepromcal.c on cap-80m) is in
# no image before it. LTO folds the table, so nm has no symbol for it in cap-80m's image: the check reads the
# debug info through gdb instead (has_symbol; fix-sitting-3)
CAP_80M_SYM = "drive_caps"
# Our SWR is no reading under the meter's forward floor (0.08 W, the stock's floor: PR #67), or with more
# reflected than forward (16 Dec 2026: step 1 read 0.01 W forward, 0.02 W reflected, and the firmware's
# flag called its SWR 1.00 valid). Then row 23 confirms; a typed --owner-swr never stands in for ours (Aram's
# review of PR #70, round 4: on 40 m the outside meter read 0 W at step 1 too). Where the owner's SWR is
# added to a row that read, the worse of the two is used, as in row 23.
# The floor is the firmware's, on its unscaled watts (meters.c: the floors first, the meter scale last), and
# the row file's peak forward has the meter scale (setting 988) in it: the check divides it by the row's
# "meter scale %" line, and refuses a row without one (Aram's review of PR #70, 16 Dec 2026: at 1500 % a
# step-1 row of 0.85 W forward confirmed an SWR the firmware never measured). With #107's curve, where the
# record carries the raw forward (F, before the curve and the scale), the floor holds on it too (sitting-1).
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
METER_SCALE_RANGE = (50, 5000)               # setting 988, the meter scale in %: ui_configuration.c's bounds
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
    R(10, "the watt limit at 10 W (setting 673), step 25: it unkeys", step=25, flag_after=(2, "the watt limit acted"),
      need={673: 10, 672: 1}, settles="that the watt limit acts"),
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
    R(23, "step 11: the SWR where step 1 reads under the meter's floor, with the owner's SWR", step=11,
      confirm=True, settles="the antenna's SWR before the higher steps when step 1 reads no forward"),
) + tuple(
    # #130's radio row 1 (docs/reports/cw-fix.md on cw-fix): offset mode 0, steps 5 and 25, pitch 400, 750 and
    # 1500 Hz; its row 2 (the speaker during each key-down) is asked at each of these key-ups
    R(30 + i, "#130 row 1: CW 7.030 MHz, offset mode 0, step %d, pitch %d Hz" % (st, pi), mode=CW, step=st,
      hz=HZ_CW, key="straight key down, 3 s", pitch=pi, offset=0, set="CW, offset mode 0, pitch %d Hz" % pi,
      asks=("watts", "rx", "tone"), settles="the watts and the carrier's place at this pitch and step (#130 row 1); "
      "the speaker during the key-down (#130 row 2)")
    for i, (st, pi) in enumerate((s, p) for s in (5, 25) for p in (400, 750, 1500))
) + (
    R(36, "#130 row 1: FM 7.030 MHz at step 5, beside the CW rows", step=5, hz=HZ_CW, asks=("watts", "rx"),
      settles="FM's watts beside CW's at step 5 (#130 row 1)"),
    R(37, "#130 row 1: FM 7.030 MHz at step 25, beside the CW rows", step=25, hz=HZ_CW, asks=("watts", "rx"),
      settles="FM's watts beside CW's at step 25 (#130 row 1)"),
) + tuple(
    R(38 + i, "#130 row 3: CW 7.030 MHz, step 25, pitch 750 Hz, offset mode %d" % o, mode=CW, step=25, hz=HZ_CW,
      key="straight key down, 3 s", pitch=750, offset=o, set="CW, offset mode %d, pitch 750 Hz" % o,
      asks=("watts", "rx"), settles="where a second receiver hears the carrier in offset mode %d (#130 row 3)" % o)
    for i, o in enumerate((6, 7, 8))
) + (
    R(41, "#130 row 4: TUNE in CW at step 5, 7.030 MHz", mode=CW, step=5, hz=HZ_CW, tune=True,
      key="press TUNE, 3 s", set="CW", asks=("watts", "rx"),
      settles="where a second receiver hears TUNE's carrier in CW (#130 row 4)"),
    R(42, "#130 row 5: CW, offset mode 0, zero-beat a known carrier, step 5", mode=CW, step=5, hz=None,
      band="40 m", key="straight key down, 3 s", offset=0,
      set="CW, offset mode 0, the dial zero-beat on a known 40 m carrier (heard at the pitch)",
      asks=("rx", "note"), note="the known carrier's frequency and the frequency the screen shows",
      settles="that our carrier lands on the known carrier and the screen shows it, offset mode 0 (#130 row 5)"),
    R(43, "#130 row 5: CW, offset mode 3, zero-beat a known carrier, step 5", mode=CW, step=5, hz=None,
      band="40 m", key="straight key down, 3 s", offset=3,
      set="CW, offset mode 3, the dial zero-beat on a known 40 m carrier (heard at the pitch)",
      asks=("rx", "note"), note="the known carrier's frequency and the frequency the screen shows",
      settles="that our carrier lands on the known carrier and the screen shows it, offset mode 3 (#130 row 5)"),
) + sum(((
    # CW against FM on the same frequency at step 5 (sitting-prep; docs/briefs/cw-band.md row 3): the dial is
    # the owner's, in the band; the FM row keys on the dial its CW row passed on
    R(n, "CW against FM on %s: CW at step 5, the owner's dial" % b, mode=CW, step=5, hz=None, band=b,
      key="straight key down, 3 s", set="CW, a dial in %s" % b, asks=("watts",),
      settles="CW's watts at step 5 on %s, against FM's on the same dial (row %d)" % (b, n + 1)),
    R(n + 1, "CW against FM on %s: FM at step 5 on row %d's dial" % (b, n), step=5, hz=None, band=b,
      same_as=n, set="FM, the dial row %d passed on" % n, asks=("watts",), against=n,
      settles="FM's watts at step 5 on %s, against CW's on the same dial (row %d)" % (b, n)),
) for n, b in ((44, "40 m"), (46, "12 m"), (48, "80 m"))), ()) + tuple(
    # fm-10m (issue #15): FM at 29.600 MHz, step 1, two key-ups
    R(50 + i, "fm-10m: FM 29.600 MHz at step 1, key-up %d of 2" % (i + 1), hz=29600000, asks=("watts",),
      settles="FM's watts on 10 m at step 1 (issue #15), key-up %d of 2" % (i + 1))
    for i in range(2)
) + tuple(
    # the step-1 key-up the step-5 rows on 12 m and 80 m need first (as rows 2-4 on 40 m)
    R(n, "step 1, FM on the owner's dial in %s: the antenna and SWR before rows %d-%d" % (b, r, r + 1), hz=None,
      band=b, set="FM, a dial in %s" % b, settles="the antenna's SWR on %s before rows %d-%d" % (b, r, r + 1))
    for n, b, r in ((52, "12 m", 46), (53, "80 m", 48))
) + (
    # cap-80m (#50; docs/reports/cap-80m.md on cap-80m, radio rows 3-5): the 80 m drive cap at step 25 on the
    # owner's 80 m dial (rows 48-49's way, row 53 first); CW keys on the FM row's dial; 40 m as before the cap
    R(54, "cap-80m: FM at step 25 on the owner's 80 m dial: about 14 W expected (27 W before the cap)", step=25,
      hz=None, band="80 m", set="FM, a dial in 80 m", asks=("watts",), need_sym=CAP_80M_SYM,
      settles="the 80 m cap in FM at step 25 (cap-80m row 3)"),
    R(55, "cap-80m: CW at step 25 on row 54's dial: about 12 W expected (22 W before the cap)", mode=CW, step=25,
      hz=None, band="80 m", key="straight key down, 3 s", same_as=54, set="CW, the dial row 54 passed on",
      asks=("watts",), against=54, need_sym=CAP_80M_SYM, settles="the 80 m cap in CW at step 25 (cap-80m row 4)"),
    R(56, "cap-80m: FM on 40 m at step 25: as before the cap", step=25, asks=("watts",),
      settles="that the cap leaves 40 m as it was (cap-80m row 5; power-run-16dec)"),
    # pa-temp-limit (its report, Next): the owner sets the PA temp limit (setting 878, 40-70 C) under the PA's
    # temperature and presses PTT; the firmware must refuse (HIGH_TEMP). A key-up that goes through fails the row.
    R(57, "pa-temp-limit: PTT with the PA temp limit under the PA's temperature: the key-up refused",
      need_in={878: (40, 70)}, refuse="HIGH_TEMP, the PA too hot", set="the PA temp limit under the PA's temperature now",
      asks=("note",), note="the PA temperature the screen showed, the limit set, and the screen's refusal text",
      settles="that a key-up at or over the PA temp limit is refused (pa-temp-limit)"),
    # tuner-plan's radio rows 5, 7 and 8 (docs/reports/tuner-plan.md): ours, at the lowest step. Its row 3 is
    # tx-row 3. Its row 6 (band change away and back, the match back with no carrier) has no runner row: nothing
    # this branch reads shows the band change or the tuner's match (#117's reads are not on master).
    R(58, "tuner-plan 5: a long TUNE at the lowest step on the owner's 40 m dial", mode=None, hz=None, band="40 m",
      tune=True, hold=25, blocked=RELAY_BLOCK, need_in={569: (2, 25)}, key="hold TUNE (a long press); the tune ends by itself",
      set="a dial in 40 m, the power step (or TUNE's power) at the lowest", asks=("watts", "note"),
      note="our SWR on the screen, the clicks, how long the tune ran, the T, the end text",
      settles="our long TUNE at the lowest step on 40 m (tuner-plan row 5)"),
    R(59, "tuner-plan 7: after a power off and on, a 3 s key-up at step 1 on row 58's dial", hz=None, band="40 m",
      same_as=58, fresh=True, blocked=RELAY_BLOCK, set="power off and on, FM, the dial row 58 passed on", asks=("note",),
      note="the SWR on the screen, any clicks at the power-on or the key-up, the T",
      settles="whether row 58's match is back after a power cycle (tuner-plan row 7)"),
) + tuple(
    R(n, "tuner-plan 8: row 58's long TUNE at the lowest step on the owner's %s dial" % b, mode=None, hz=None,
      band=b, tune=True, hold=25, blocked=RELAY_BLOCK, need_in={569: (2, 25)}, key="hold TUNE (a long press); the tune ends by itself",
      set="a dial in %s, the power step (or TUNE's power) at the lowest" % b, asks=("watts", "note"),
      note="our SWR on the screen, the clicks, how long the tune ran, the T, the end text",
      settles="our long TUNE at the lowest step on %s (tuner-plan row 8)" % b)
    for n, b in ((60, "20 m"), (61, "80 m"))
) + (
    # fix-sitting-5 (review-sitting-3 M-a): rows 2-4 key at 7.165 MHz only, so the rows on the owner's 40 m dial
    # (42-45) need a step-1 key-up on that dial first, as rows 52-53 on 12 and 80 m
    R(62, "step 1, FM on the owner's dial in 40 m: the antenna and SWR before rows 42-45", hz=None, band="40 m",
      set="FM, a dial in 40 m", settles="the antenna's SWR on the owner's 40 m dial before rows 42-45"),
    # L-a: the rows at 7.030 MHz (11-15, 30-41) need a step-1 reading within SWR_DIAL_SHARE of it, not 7.165 MHz's
    R(63, "step 1, FM at 7.030 MHz: the antenna and SWR before the CW rows there", hz=HZ_CW,
      settles="the antenna's SWR at 7.030 MHz before rows 11-15 and 30-41"),
)}
# What a row asks the owner after its key-up, as the options that add it to the row file.
ASKS = {"watts": "--owner-watts W", "rx": "--rx-hz HZ", "tone": "--tone none|HZ", "note": '--note "..."'}
ASK_TEXT = {"watts": "the watts on the owner's meter", "rx": "a second receiver's reading of the carrier, in Hz",
            "tone": "whether the speaker played a tone during the key-down, and at what pitch (none, or its Hz)"}


def band_of(sp):
    """The band a row keys in: its own band (a row on the owner's dial), or its frequency's."""
    if sp.get("band"):
        return [b for b in TX_BANDS if b[2] == sp["band"]][0]
    return [b for b in TX_BANDS if b[0] <= sp["hz"] <= b[1]][0]


def confirm_names(band):
    n = [str(r) for r in CONFIRM_ROWS if band_of(ROWS[r]) == band]
    return "row " + (", ".join(n[:-1]) + " or " + n[-1] if len(n) > 1 else n[0] if n else "none on this band")


class Refused(Exception):
    pass


def gdb_exe():
    for n in ("arm-none-eabi-gdb", "gdb-multiarch", "gdb"):
        p = shutil.which(n)
        if p:
            return p
    return None


def has_symbol(elf, sym, rows_dir=None):
    """True when the ELF's debug info names sym, False when gdb says it has no such symbol; any other answer
    refuses. gdb, not nm: with LTO the cap-80m image keeps no nm symbol for drive_caps, and gdb answers
    "is optimized out" there, "No symbol" on an image without the table (fix-sitting-3). With rows_dir, the
    answer is cached there by the ELF's hash, as resolve's (review-sitting-3 L-d); a refusal is never cached."""
    cache = None
    if rows_dir:
        h = hashlib.sha256(open(elf, "rb").read()).hexdigest()[:16]
        cache = os.path.join(rows_dir, "sym-%s-%s.json" % (h, sym))
        if os.path.exists(cache):
            with open(cache) as f:
                c = json.load(f)
            if c.get(sym) in (True, False):
                return c[sym]
    exe = gdb_exe()
    if not exe:
        raise Refused("no gdb on PATH to look for %s" % sym)
    argv = [exe, "-batch", "-nx", "-iex", "set debuginfod enabled off", "-ex", "echo @@0\\n",
            "-ex", "info address %s" % sym, elf]
    try:
        p = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, timeout=300, env=dict(os.environ, DEBUGINFOD_URLS=""))
    except subprocess.TimeoutExpired:
        raise Refused("gdb took longer than 300 s on %s" % elf)
    parts = re.split(r"^@@0$", p.stdout, flags=re.M)
    out = parts[-1] if len(parts) > 1 else ""
    has = True if re.search(r'^Symbol "%s" is ' % re.escape(sym), out, flags=re.M) else \
        False if re.search(r'^No symbol "%s" in current context\.' % re.escape(sym), out, flags=re.M) else None
    if has is not None:
        if cache:
            os.makedirs(rows_dir, exist_ok=True)
            with open(cache, "w") as f:
                json.dump({sym: has}, f)
        return has
    raise Refused("gdb gave no answer on %s in %s: %s" % (sym, elf, out.strip()[-200:] or "no output"))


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


def key_deadline(sp):
    """Seconds from the key-up to the row's "still keyed: unkey now": its key time, plus KEY_GRACE_S."""
    t = sp["hold"]
    if sp.get("trip") and sp["trip"][2] < 10 ** 9:
        t = max(t, sp["trip"][2] / 1000.0)
    return t + KEY_GRACE_S


# sitting-fix-1 (review-sitting-1, L5): a needed setting an image may lack because it was retired, and why;
# the row says so instead of skipping it, and any other needed id the image lacks refuses the row
RETIRED_SETTINGS = {672: "the watt limit on/off, retired: the watt protection is always on (development/hidden-settings.md)"}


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


SETTING_UNITS = {878: "\u00b0C", 569: "s"}   # the PA temperature limit, the tuner time limit; other numeric settings here are watts


def setting_text(s, v, i=None):
    return ("on" if v else "off") if (s[2], s[3]) == (0, 1) else "%d %s" % (v, SETTING_UNITS.get(i, "W"))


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
        self.args, self.spec = args, dict(ROWS[args.n])    # a row on the owner's dial sets its hz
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


def txl_state(reads, txl):
    w = run.words_at(reads, txl, run.TXL_WORDS, 0)
    if w is None or w[0] != run.TXL_MAGIC:
        raise run.RunError("the read of %s missing or without its magic" % run.TXL_SYM)
    return w


def exp_rows(reads, exps):
    w = run.words_at(reads, exps, run.EXPS_WORDS, 0) if exps is not None else None
    return None if w is None else [w[1 + i // 2] >> 16 * (i % 2) & 0xFFFF for i in range(8)]


def owner_notes(args):
    """No radio: the owner's meter reading or a note added to a row file, and the row's check."""
    path = args.row_file
    if not path or not os.path.exists(path):
        raise Refused("--owner-watts, --owner-swr, --rx-hz, --tone and --note need --row-file, an existing row file")
    m = re.search(r"row-(\d\d)-", os.path.basename(path))
    if not m or int(m.group(1)) != args.n:
        raise Refused("%s is not a file of row %d" % (path, args.n))
    text = open(path).read()
    out = []
    sc = re.findall(r"^meter scale %: (\d+)$", text, flags=re.M)
    if args.note:
        out.append("note: %s" % args.note)
    dial = re.findall(r"^dial (\d+) Hz", text, flags=re.M)
    if args.rx_hz is not None:
        if not 100000 <= args.rx_hz <= 500000000:
            raise Refused("--rx-hz %s: the second receiver's reading in Hz" % args.rx_hz)
        out.append("second receiver Hz: %d" % args.rx_hz)
        out.append("second receiver from the dial Hz: %+d" % (args.rx_hz - int(dial[-1])) if dial
                   else "second receiver from the dial: no dial in the file")
    if args.tone is not None:
        t = args.tone.strip().lower()
        if t != "none" and not (t.isdigit() and 1 <= int(t) <= 30000):
            raise Refused("--tone %s: none, or the tone's pitch in Hz" % args.tone)
        out.append("speaker tone: %s" % ("none" if t == "none" else "%d Hz" % int(t)))
        pr = re.findall(r"^CW pitch read back: (\d+) Hz", text, flags=re.M)
        if t != "none":
            out.append("speaker tone from the pitch Hz: %+d" % (int(t) - int(pr[-1])) if pr
                       else "speaker tone from the pitch: no pitch in the file")
    if args.owner_swr is not None:
        if not 1.0 <= args.owner_swr <= 99:
            raise Refused("--owner-swr %s: an SWR is 1.0 or more" % args.owner_swr)
        out.append("owner SWR: %.2f" % args.owner_swr)
    if args.owner_watts is not None:
        out.append("owner watts: %.2f" % args.owner_watts)
        pf = re.findall(r"^peak forward W: ([0-9.]+)$", text, flags=re.M)
        if pf:
            ours = float(pf[-1])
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
        rf = [float(v) for v in re.findall(r"^raw forward W: ([0-9.]+)$", text, flags=re.M)]
        out.append("ratio owner / raw forward: %.3f" % (args.owner_watts / rf[-1]) if rf and rf[-1]
                   else "ratio owner / raw forward: none, the row's record has no raw forward")
    with open(path, "a") as f:
        f.write("\n".join(out) + "\n")
    if ROWS[args.n].get("ratios"):
        rl = ratio_lines(args.rows_dir) + scale_lines(args.rows_dir)
        out += rl
        with open(path, "a") as f:
            f.write("\n".join(rl) + "\n")
    if ROWS[args.n].get("against"):
        out += against_lines(args.rows_dir, ROWS[args.n]["against"], args.owner_watts)
    return 0, out


def newest(rows_dir, n, pattern):
    for p in sorted((f for f in os.listdir(rows_dir) if f.startswith("row-%02d-" % n)), reverse=True):
        v = re.findall(pattern, open(os.path.join(rows_dir, p)).read(), flags=re.M)
        if v:
            return float(v[-1])
    return None


def ratio_lines(rows_dir):
    # fix-107-2 (review of #107, M2): the owner's watts over forward before the curve and the scale, the factor
    # limit_x100 is set from (meters.h); over the peak forward they would measure the curve's error
    rs = [newest(rows_dir, n, r"^ratio owner / raw forward: ([0-9.]+)$") for n in (5, 6, 7, 8)]
    if None in rs:
        return ["ratios: rows %s have no owner's reading over a raw forward yet"
                % ", ".join(str(n) for n, r in zip((5, 6, 7, 8), rs) if r is None), "limit_x100: not worked out"]
    mean = sum(rs) / 4
    agree = all(abs(r - mean) <= 0.10 * mean for r in rs)
    return ["ratios rows 5-8 (owner / raw forward): %s, mean %.3f, %s within 10 %%" % (", ".join("%.3f" % r for r in rs), mean,
                                                                 "all" if agree else "not all"),
            "limit_x100 (the mean x 100, to the nearest 10): %s; set in the model's meters row, with limit_measured 1"
            % (int(round(mean * 10)) * 10 if agree else "none, the ratios disagree")]


def scale_lines(rows_dir):
    # PR #70: the meter scale (setting 988; sitting-fix-1, L2: 876 is retired and never read) from the owner's watts over the meter's forward at x1; kept beside
    # #107's limit_x100 above (sitting-1): the two work out different settings from the same rows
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
               "%d, at x1: save it as the meter scale (setting 988)" % scale)]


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


def base_reason(t, antenna, sha, now, passed=True):
    """Why a row file can't stand behind a later key-up, apart from its SWR (None: it can), and its key-up
    count when it can: the antenna, a passed result, its start time and age, the ELF, the key-up count."""
    ant = re.findall(r"^antenna: (.*)$", t, flags=re.M)
    if not ant or ant[-1] != antenna:
        return "its antenna is %r" % (ant[-1] if ant else None), None
    if passed and not re.search(r"^result: passed$", t, flags=re.M):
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
    # sitting-1 (review of #107, M2): with #107's curve the peak forward is the curve's watts, not the
    # firmware's F; where the record carries the raw forward (F), the floor holds on it as well as on x1
    raw = re.findall(r"^raw forward W: ([0-9.]+)$", t, flags=re.M)
    raw = float(raw[-1]) if raw else None
    if x1 * 1000 < FWD_FLOOR_MW or (raw is not None and raw * 1000 < FWD_FLOOR_MW):
        return ("forward too low to measure SWR (peak forward %.2f W%s%s, under %.2f W); %s"
                % (float(fw[-1]), "" if scale == 100 else ", %.3f W at x1 by the meter scale %d %%" % (x1, scale),
                   "" if raw is None else ", raw forward %.3f W" % raw, FWD_FLOOR_MW / 1000.0,
                   "row %d at step %d must confirm instead (a typed --owner-swr can't stand in for a reading "
                   "this key-up didn't make)" % (CONFIRM_ROW, ROWS[CONFIRM_ROW]["step"])
                   if not confirming else "no SWR at this step either")), \
            (None, ku)
    # sitting-fix-1 (review-sitting-1, L1): the reflected has the meter scale in it but no curve, the peak
    # forward has both; with the raw forward in the record, the reflected at x1 is set against it as well
    if float(rf[-1]) > float(fw[-1]) or (raw is not None and float(rf[-1]) * 100.0 / scale > raw):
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


def above_swr(rows_dir, band, antenna, sha, now):
    """sitting-fix-1 (review-sitting-1, M1): a step-1 SWR says nothing of a higher step's, so the newest row above
    step 1 on this band into this antenna, made with this ELF and under CONFIRM_MAX_AGE_S old, that holds an SWR
    reading (ours if valid, the owner's if typed; the worse of the two), passed or not (checks() fails a row over
    SWR_CONFIRM_MAX), is (SWR, row, file); None when there is none. Reads the row files only."""
    best = None
    for p in os.listdir(rows_dir):
        m = re.match(r"row-(\d\d)-(\d{8}T\d{6}Z)", p)
        if not m or int(m.group(1)) not in ROWS:
            continue
        n = int(m.group(1))
        if ROWS[n]["step"] <= 1 or band_of(ROWS[n]) != band:
            continue
        t = open(os.path.join(rows_dir, p)).read()
        why, _ = base_reason(t, antenna, sha, now, passed=False)
        if why is not None:
            continue
        swr = re.findall(r"^SWR: ([0-9.]+)$", t, flags=re.M)
        own = re.findall(r"^owner SWR: ([0-9.]+)$", t, flags=re.M)
        vals = ([float(swr[-1])] if swr and re.search(r"^SWR valid: yes$", t, flags=re.M) else []) + \
               ([float(own[-1])] if own else [])
        if vals and (best is None or (started_at(t), p) > best[0]):
            best = ((started_at(t), p), max(vals), n, p)
    return best[1:] if best else None


def swr_skip(row):
    """--swr-skip-owner (the owner, at the radio, said to go on with no SWR reading at step 1): skips only the
    gate of the first row above step 1 keyed after the newest step-1 row (row 2, 3 or 4) into this antenna on
    this band, and only when that step-1 row read no SWR. The step-1 row must count in every other way, and its
    key-up count is still checked against the radio's. True: skipped; False: the step-1 row has an SWR reading,
    so the gate runs. Reads the row files only; nothing is sent."""
    sp, a = row.spec, row.args
    if not a.owner_watching:
        raise Refused("--swr-skip-owner needs --owner-watching: only the owner at the radio says to go on")
    band = band_of(sp)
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
        if not m or int(m.group(1)) not in ROWS or band_of(ROWS[int(m.group(1))]) != band:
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
        raise Refused("%s: the skip is for a step-1 key-up (%s) into %r on %s that read no SWR; none in %s"
                      % (head, confirm_names(band), a.antenna, band[2], a.rows_dir))
    key, p, n, t = max(s1)
    row.swr_file = os.path.join(a.rows_dir, p)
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
    band = band_of(sp)
    sha, now = elf_sha(a.elf), time.time()
    hi = above_swr(a.rows_dir, band, a.antenna, sha, now)
    if hi is not None:
        # before the skip as well: the owner's word covers a step-1 reading too small to make, not a high one above
        if hi[0] > SWR_CONFIRM_MAX:
            raise Refused("row %d keys at step %d: the newest row above step 1 into %r on %s, row %d (%s, step %d), "
                          "read SWR %.2f: over %.1f; check the antenna and the tuner first (that row counts for %d "
                          "min)" % (sp["n"], sp["step"], a.antenna, band[2], hi[1], hi[2], ROWS[hi[1]]["step"], hi[0],
                                    SWR_CONFIRM_MAX, CONFIRM_MAX_AGE_S // 60))
        row.add("SWR above step 1: %.2f at step %d into %r (row %d, %s), at most %.1f"
                % (hi[0], ROWS[hi[1]]["step"], a.antenna, hi[1], hi[2], SWR_CONFIRM_MAX), show=True)
    if a.swr_skip_owner and swr_skip(row):
        return
    # the step-1 rows, and row 23's for the rows above it, on this band; the newest into this antenna, by
    # the start time inside it, decides, counted or not (Aram's review of PR #70: a newer failed row into
    # the same antenna was passed over for an older good one)
    use = CONFIRM_ROWS if sp.get("confirm") else CONFIRM_ROWS + (CONFIRM_ROW,)
    seen = []
    for p in os.listdir(a.rows_dir):
        m = re.match(r"row-(\d\d)-(\d{8}T\d{6}Z)", p)
        if not m or int(m.group(1)) not in use or band_of(ROWS[int(m.group(1))]) != band:
            continue
        t = open(os.path.join(a.rows_dir, p)).read()
        n = int(m.group(1))
        why, got = confirm_reason(t, a.antenna, sha, now, n == CONFIRM_ROW)
        seen.append((why is None or not why.startswith("its antenna is"), (started_at(t) or 0, p), p, n, why, got))
    head = ("row %d keys at step %d: first a step-1 key-up (%s) into %r on %s with a valid SWR read"
            % (sp["n"], sp["step"], confirm_names(band), a.antenna, band[2]))
    if not seen:
        raise Refused("%s; none in %s" % (head, a.rows_dir))
    _, key, p, n, why, got = max(seen)
    row.swr_file = os.path.join(a.rows_dir, p)
    under = why is not None and why.startswith("forward too low") and n in CONFIRM_ROWS
    if sp.get("confirm") and under:
        # row 23 itself: the step-1 row read under the floor; this key-up is the confirmation
        swr, ku = None, got[1]
    elif why is not None:
        if why.startswith("forward too low") and band_of(ROWS[CONFIRM_ROW]) != band:
            # review-sitting-2 L4: row 23 confirms on 40 m only
            why = why.split("; ")[0] + "; no row confirms at a higher step on %s (row %d is %s only): the rows above " \
                "step 1 here wait for a step-1 key-up that reads over the floor" % (band[2], CONFIRM_ROW, band_of(ROWS[CONFIRM_ROW])[2])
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
        row.add("%s (setting %d): %s" % (s[1], i, "not read" if v is None else setting_text(s, v, i)), show=True)
        want, rng = (sp.get("need") or {}).get(i), (sp.get("need_in") or {}).get(i)
        if (v != want) if rng is None else (v is None or not rng[0] <= v <= rng[1]):
            raise Refused("%s (setting %d) is %s, the row needs %s: set it first"
                          % (s[1], i, "not read" if v is None else setting_text(s, v, i), setting_text(s, want, i)
                             if rng is None else "%s to %s" % (setting_text(s, rng[0], i), setting_text(s, rng[1], i))))
    dial = field(st, f["dial"])
    band = [b for b in TX_BANDS if dial is not None and b[0] <= dial <= b[1]]
    row.own_dial = sp["hz"] is None
    if sp["hz"] is None and band:     # the owner's dial, in the row's band (and its CW row's, for an FM row)
        if band[0] != band_of(sp):
            raise Refused("dial %d Hz (%s), the row needs a dial in %s" % (dial, band[0][2], sp["band"]))
        if sp.get("same_as"):
            n = sp["same_as"]
            # review-sitting-2 L5: the newest passed row n that counts as a gate row would (antenna, ELF, age)
            sha, now, got = elf_sha(a.elf), time.time(), []
            for p in os.listdir(a.rows_dir):
                t = open(os.path.join(a.rows_dir, p)).read() if p.startswith("row-%02d-" % n) else ""
                if t and base_reason(t, a.antenna, sha, now)[0] is None:
                    got.append(((started_at(t) or 0, p), p, t))
            got = [max(got)[1:]] if got else []
            d = re.findall(r"^dial (\d+) Hz", got[0][1], flags=re.M) if got else []
            if not d:
                raise Refused("row %d keys on the dial row %d passed on; no passed row %d into %r, made with this ELF, "
                              "under %d min old, with a dial in %s" % (sp["n"], n, n, a.antenna, CONFIRM_MAX_AGE_S // 60,
                                                                     a.rows_dir))
            if dial != int(d[-1]):
                raise Refused("dial %d Hz, row %d passed on %s Hz (%s): set the same dial" % (dial, n, d[-1], got[0][0]))
        sp["hz"] = dial
    if not band:
        raise Refused("dial %s Hz is outside the bands these rows use (%s)"
                      % (dial, ", ".join(b[2] for b in TX_BANDS)))
    row.add("dial %d Hz (%s)%s" % (dial, band[0][2], "" if dial == sp["hz"] else
                                   "; the row's frequency is %d Hz" % sp["hz"]), show=True)
    if dial != sp["hz"]:
        raise Refused("dial %d Hz, the row needs %d Hz" % (dial, sp["hz"]))
    if getattr(row, "swr_file", None):
        # review-sitting-2 M1, and fix-sitting-5 (review-sitting-3 L-a): the gate's SWR counts near its own dial,
        # for a row at a fixed frequency as for one on the owner's dial
        gd = re.findall(r"^dial (\d+) Hz", open(row.swr_file).read(), flags=re.M)
        win = int(dial * SWR_DIAL_SHARE)
        if not gd or abs(dial - int(gd[-1])) > win:
            here = [r for r in CONFIRM_ROWS if band_of(ROWS[r]) == band[0] and (ROWS[r]["hz"] is None if row.own_dial
                                                                                 else ROWS[r]["hz"] == dial)]
            raise Refused("dial %d Hz: the SWR gate's row %s %s; its SWR counts within %d Hz of its dial (%.1f %%): %s"
                          % (dial, os.path.basename(row.swr_file), "has no dial" if not gd else "keyed on %s Hz" % gd[-1],
                             win, SWR_DIAL_SHARE * 100, "key up at step 1 on this dial first (row %s)"
                             % " or ".join(map(str, here)) if here else "no step-1 row keys on %d Hz" % dial))
        row.add("SWR gate's dial %s Hz, within %d Hz of this dial" % (gd[-1], win), show=True)
    if sp["mode"] is not None:
        mode = field(st, f["mode"])
        if mode != sp["mode"]:
            raise Refused("mode %s, the row needs %s" % (run.DEMOD_NAMES.get(mode, mode), run.DEMOD_NAMES[sp["mode"]]))
    if sp["mode"] == CW:              # read back and kept in the row file, checked where the row names them
        for k, name, unit in (("pitch", "CW pitch", " Hz"), ("offset", "CW offset mode", "")):
            v = field(st, f.get(k))
            row.add("%s read back: %s%s" % (name, "not read (%s)" % FIELDS[k] if v is None else v,
                                             "" if v is None else unit), show=True)
    if sp.get("offset") is not None:
        o = field(st, f.get("offset"))
        if o is None:
            raise Refused("the CW offset mode could not be read (%s)" % FIELDS["offset"])
        if o != sp["offset"]:
            raise Refused("CW offset mode %d, the row needs %d: set it first" % (o, sp["offset"]))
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


def off_row(row, f, rd, w, keyed, dial=True, seen=None):
    """The dial (review of PR #141: read once before the key-up, it could move unseen), the power step and,
    keyed, the keyed frequency, in every poll (review-70 M2, L1). One off the row fails the row and stops
    it. True: stopped. seen: the causes already failed, each failed once (review-sitting-3 L-c)."""
    sp = row.spec

    def bad(cause, text):
        if seen is None or cause not in seen:
            row.fail(text)
        if seen is not None:
            seen.add(cause)
        return True
    when, act = ("while keyed", "unkey now") if keyed else ("before the key-up", "do not key up; if keyed, unkey now")
    d = field(rd, f["dial"]) if dial and f.get("dial") else sp["hz"]
    if d is None or d != sp["hz"] or not any(b[0] <= d <= b[1] for b in TX_BANDS):
        return bad("dial", "the dial %s: %s: %s; the row stops here" % (when, (
            "not read (%s)" % FIELDS["dial"] if d is None else
            "%d Hz, outside the bands these rows use (%s)" % (d, ", ".join(b[2] for b in TX_BANDS))
            if not any(b[0] <= d <= b[1] for b in TX_BANDS) else "%d Hz, the row's is %d Hz" % (d, sp["hz"])), act))
    if keyed and w[2] != sp["hz"]:
        return bad("keyed", "the keyed frequency %d Hz is not the row's %d Hz: unkey now; the row stops here"
                   % (w[2], sp["hz"]))
    ks, src, v = row_step(sp, rd, f)
    if ks != sp["step"]:
        return bad("step", "%s (%s = %d), the row's is %d: %s; the row stops here"
                   % ("keyed at step %s" % ks if keyed else "step %s before the key-up" % ks, src, v, sp["step"], act))
    return False



def keyup(row, f, txl, exps, c0, extra):
    """Wait for the key-up, read keyed, wait for the unkey; never keys. Returns the last txlast words.
    Every warning prints at once; a check that fails goes in row.fails."""
    sp, a = row.spec, row.args
    pf = [f[k] for k in (("step", "tune") if sp.get("tune") else ("step",)) + ("dial",) if f.get(k)]
    poll = (["init"] + ["mdb 0x%08x %d" % v for v in pf] + ["mdw 0x%08x %d" % (txl, run.TXL_WORDS)]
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

    t0, keyed_at, w = time.monotonic(), None, None
    try:
        while time.monotonic() - t0 < a.wait:
            rd = row.session("poll", poll)
            w = txl_state(rd, txl)
            if w[1] > c0 or w[11] & 1:
                keyed_at = time.monotonic()
                break
            if off_row(row, f, rd, w, False):
                return None
            time.sleep(POLL_S)
        if keyed_at is None:
            row.add("no key-up within %d s: nothing keyed, the row is not settled" % a.wait, show=True)
            return None
        row.add("keyed: key-up %d since start, at %d Hz" % (w[1], w[2]), show=True)
        # the dial only while still keyed: after a short key-up it may have moved since, and the keyed
        # frequency is checked either way
        if off_row(row, f, rd, w, True, dial=bool(w[11] & 1)):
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
            w = txl_state(rd, txl)
            if not w[11] & 1:
                break
            if off_row(row, f, rd, w, True):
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


def refuse_watch(row, f, st, txl, c0):
    """A row that expects the firmware to refuse the key-up (pa-temp-limit): the owner presses PTT within the
    wait; a key-up seen in it (the count up or the keyed bit) fails the row. Never keys. The runner cannot see
    the press itself or the refusal's reason: the owner's note records the screen's text."""
    sp, a = row.spec, row.args
    # review-sitting-2 L2: the firmware refuses only at or over the limit; the PA temperature the record keeps is
    # the last key-up's at its unkey (pmr171_txlast word 13, low half): refuse unless it is known and at or over
    # the limit read back. The PA cools after an unkey, so the screen's reading in the note settles it.
    lim = field(st, (row.settings[878][0], 1)) if 878 in getattr(row, "settings", {}) else None
    w0 = txl_state(st, txl)
    tv = w0[13] & 0xFFFF
    temp = None if tv == 0x8000 else (tv - 0x10000 if tv & 0x8000 else tv)
    row.add("PA temperature at the last key-up's unkey: %s; PA temp limit read back: %s"
            % ("not known" if temp is None else "%d degC" % temp, lim), show=True)
    if lim is None or temp is None or temp < lim:
        raise Refused("the PA temperature the radio last read (%s) is not at or over the limit read back (%s): the "
                      "firmware would not refuse, and the PTT would key; set the limit under the PA's temperature"
                      % ("not known" if temp is None else "%d degC" % temp, lim))
    row.add("the owner presses now: %s; %d Hz %s, step %d, antenna: %s; the firmware should refuse it (%s); "
            "this call watches %d s" % (sp["key"], sp["hz"], run.DEMOD_NAMES[sp["mode"]], sp["step"], a.antenna,
                                         sp["refuse"], a.wait), show=True)
    # review-sitting-2 L1: the dial and the step in every poll (off_row), and a key-up followed to its unkey
    pf = [f[k] for k in ("step", "dial") if f.get(k)]
    poll = ["init"] + ["mdb 0x%08x %d" % v for v in pf] + ["mdw 0x%08x %d" % (txl, run.TXL_WORDS), "shutdown"]
    t0, keyed_at, seen = time.monotonic(), None, set()
    try:
        while time.monotonic() - t0 < a.wait:
            rd = row.session("poll", poll)
            w = txl_state(rd, txl)
            if w[1] > c0 or w[11] & 1:
                row.fail("keyed: key-up %d since start at %d Hz: the refusal did not act; unkey now" % (w[1], w[2]))
                keyed_at = time.monotonic()
                break
            if off_row(row, f, rd, w, False):
                break
            time.sleep(POLL_S)
        cap = sp["hold"] + 60
        while keyed_at is not None and w[11] & 1:
            if time.monotonic() - keyed_at >= cap:
                row.fail("still keyed %d s after the key-up: unkey now" % cap)
                break
            time.sleep(POLL_S)
            rd = row.session("poll", poll)
            w = txl_state(rd, txl)
            off_row(row, f, rd, w, True, dial=bool(w[11] & 1), seen=seen)
        if keyed_at is not None and not w[11] & 1:
            row.add("unkeyed: %d ms keyed" % w[3], show=True)
    except (run.RunError, Refused, run.Refused) as x:
        row.fail("the SWD read failed while watching: if keyed, unkey now (%s)" % x)
        raise
    row.sub("diag after", ["diag", a.elf])
    if row.fails:
        row.add("result: %d check%s failed: exit 3" % (len(row.fails), "" if len(row.fails) == 1 else "s"), show=True)
        return 3
    row.add("no key-up in %d s: refused, as the row expects" % a.wait, show=True)
    row.add("then, no radio: run.py tx-row %d %s --row-file %s" % (sp["n"], " ".join(ASKS[k] for k in sp["asks"]),
                                                                   row.path), show=True)
    row.add("ask the owner: whether PTT was pressed in the watch; " + sp["note"], show=True)
    row.add("then the owner sets the PA temp limit (setting 878) back over the PA's temperature, as before the row: "
            "until then HIGH_TEMP refuses every key-up", show=True)    # review-sitting-2 L3
    row.add("result: passed", show=True)
    return 0


def checks(row, w, txl, exps):
    sp = row.spec
    # the floor on the firmware's unscaled watts; a scale outside its bounds is one the firmware ignores (x1)
    scale = w[10] >> 16 if METER_SCALE_RANGE[0] <= w[10] >> 16 <= METER_SCALE_RANGE[1] else 100
    raw = w[9] >> 16    # fix-107-2: forward before the curve and the scale (fwd_x1_w), mW; 0 in an image before it
    # sitting-fix-1 (review-sitting-1, L1): the reflected has the scale in it but no curve; at x1 it is set against
    # the raw forward too, where the record has one
    over_r = w[5] > w[4] or (raw and w[5] * 100.0 / scale > raw)
    valid = not (w[11] & 8 or not w[6] or unscaled_w(w[4], scale) < FWD_FLOOR_MW or 0 < raw < FWD_FLOOR_MW or over_r)
    row.add("key-ups since start: %d" % w[1], "peak forward W: %.2f" % (w[4] / 1000.0), "reflected W: %.2f" % (w[5] / 1000.0),
            "SWR: %.2f" % (w[6] / 100.0), "SWR valid: %s" % ("yes" if valid else "no"),
            "step at the peak: %d" % w[7], "meter scale %%: %d" % (w[10] >> 16))
    row.add("peak forward %.2f W, reflected %.2f W, SWR %.2f, step %d at the peak"
            % (w[4] / 1000.0, w[5] / 1000.0, w[6] / 100.0, w[7]), show=True)
    row.add("raw forward W: %.3f" % (raw / 1000.0) if raw else "raw forward W: not in this image's record")
    if w[7] != sp["step"]:
        row.fail("check: step at the peak %d, the row's %d: no" % (w[7], sp["step"]))
    # sitting-fix-1 (review-sitting-1, M1): the gate's limit, SWR_CONFIRM_MAX, on every valid reading; row 19
    # keys into a known mismatch for the SWR trip, and its own check is that trip
    if valid and w[6] / 100.0 > SWR_CONFIRM_MAX and not (sp.get("trip") and sp["trip"][0] == 1):
        row.fail("check: SWR %.2f, at most %.1f: no; check the antenna and the tuner before a higher step"
                 % (w[6] / 100.0, SWR_CONFIRM_MAX))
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
            x = txl_state(row.session("poll", ["init", "mdw 0x%08x %d" % (txl, run.TXL_WORDS), "shutdown"]), txl)
            if x[1] != c or x[11] & 1:
                again = True
                break
            time.sleep(POLL_S)
        row.check("check: no key-up again for %d s with PTT held: %s" % (sp["no_rekey_s"], "no" if again else "yes"),
                  not again)
    asks = sp.get("asks") or (("watts",) if sp.get("watts") else ())
    if asks:
        row.add("then, no radio: run.py tx-row %d %s --row-file %s" % (sp["n"], " ".join(ASKS[k] for k in asks), row.path),
                show=True)
        if sp.get("asks"):
            row.add("ask the owner: " + "; ".join(sp["note"] if k == "note" else ASK_TEXT[k] for k in asks), show=True)


def do_row(row):
    sp, a = row.spec, row.args
    row.add("tx-row %d: %s" % (sp["n"], sp["what"]), "settles: %s" % sp["settles"],
            "args: %r" % (a.argv,), "started %s" % run.utc("%Y-%m-%d %H:%M:%S UTC"))
    if a.elf:
        row.add("ELF SHA-256: %s" % elf_sha(a.elf))
    if sp.get("serve"):
        raise Refused("row %d is not served over SWD: %s" % (sp["n"], sp["serve"]))
    if sp.get("blocked"):
        raise Refused("row %d %s" % (sp["n"], sp["blocked"]))
    if sp.get("need_sym"):
        if not a.elf or not has_symbol(a.elf, sp["need_sym"], a.rows_dir):
            raise Refused("row %d needs an image with %s (the 80 m cap, #50): %s has none" % (sp["n"], sp["need_sym"], a.elf))
        row.add("%s: in this image (its debug info)" % sp["need_sym"])     # the record only: row 55 fills 20 lines
    if sp.get("khz") and a.swd_khz != sp["khz"]:
        raise Refused("row %d reads at --swd-khz %d" % (sp["n"], sp["khz"]))
    if sp["keyup"] and not a.antenna:
        raise Refused("row %d keys up: name what it keys into with --antenna" % sp["n"])
    if sp["keyup"]:
        row.add("antenna: %s" % a.antenna)
        if sp["step"] > 1:
            swr_confirm(row)
    if sp.get("set"):
        row.add("set: %s" % sp["set"], show=True)
    row.add(phone_guard(a), show=True)
    if a.swd_khz:
        run.set_swd_khz(a.swd_khz)
    f = resolve(a.elf, a.rows_dir)
    need = dict(sp.get("need") or {})
    need.update(sp.get("need_in") or {})     # need_in: a range the owner's own value must fall in
    if need:   # read by id, named as this image's settings table names them (before and after #61)
        row.settings = settings_by_id(a.elf, a.rows_dir, sorted(need))
        for i in sorted(need):
            if i in row.settings:
                continue
            if i not in RETIRED_SETTINGS:
                raise Refused("this image has no setting %d (in ConfigEntryInfo and st_table)" % i)
            row.add("setting %d is not in this image, not checked: %s" % (i, RETIRED_SETTINGS[i]), show=True)
        if any(s[3] > 255 for s in row.settings.values()):
            raise Refused("internal: a setting wider than one byte")
        sp["set"] = ", ".join("%s %s" % (s[1], setting_text(s, sp["need"][i], i) if i in (sp.get("need") or {}) else
                                         "%s to %s" % tuple(setting_text(s, x, i) for x in sp["need_in"][i]))
                              for i, s in sorted(row.settings.items(), reverse=True)) + (
                                  "; %s" % sp["set"] if sp.get("need_in") and sp.get("set") else "")
        row.add("set: %s" % sp["set"], show=True)
    row.add("fields: " + ", ".join("%s %s" % (k, "0x%08x/%d" % v if v else "not found") for k, v in f.items()))
    txl = run.diag_symbol(a.elf, run.TXL_SYM, run.TXL_WORDS, need=False)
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
        "mdb 0x%08x 1" % s[0] for s in getattr(row, "settings", {}).values()] + ["mdw 0x%08x %d" % (txl, run.TXL_WORDS), "shutdown"]
    st = row.session("state", cmds)
    w0 = txl_state(st, txl)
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
    if sp.get("fresh"):
        if w0[1] != 0:
            raise Refused("the radio's key-up count is %d: the row needs the radio powered off and on first, with no "
                          "key-up since" % w0[1])
        row.add("key-up count 0: no key-up since the radio started", show=True)
    guards(row, st, f)
    row.add(phone_guard(a))
    if sp.get("refuse"):
        return refuse_watch(row, f, st, txl, w0[1])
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
    ap.add_argument("--rx-hz", type=int, help="no radio: a second receiver's reading of the carrier in Hz, added to --row-file")
    ap.add_argument("--tone", help="no radio: the speaker during the key-down, none or its pitch in Hz, added to --row-file")
    ap.add_argument("--row-file")
    ap.add_argument("--rows-dir", default=DEFAULT_ROWS_DIR)
    ap.add_argument("--runs-dir", default=os.path.expanduser(run.DEFAULT_RUNS))
    ap.add_argument("--backup", help=argparse.SUPPRESS)
    ap.add_argument("--dry-run", action="store_true", help="resolve and cache the ELF's fields, nothing sent")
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
        if a.owner_watts is not None or a.note or a.owner_swr is not None or a.rx_hz is not None or a.tone is not None:
            code, out = owner_notes(a)
            print("\n".join(out))
            return code
        if not a.elf:
            raise Refused("tx-row %d needs the running image's ELF" % a.n)
        if a.dry_run:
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
    except (Refused, run.Refused) as e:
        row.add("refused: %s" % e, show=True)
        code = 2
    except run.RunError as e:
        row.add("error: %s" % e, show=True)
        code = 1
    row.rec.write(row.summary)
    print("row file: %s" % row.path)
    return code

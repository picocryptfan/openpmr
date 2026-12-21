"""tx-row hf (tools/swd/hfrows.py): the HF rows' sequence, dial guard, who keys and stop rules; the keyed path and the
dry run through run.py with the stand-in openocd and gdb of test_run.py. Never a radio."""

import argparse
import csv
import hashlib
import importlib.util
import json
import os
import re

import pytest

from test_run import TXF, rig, tx_file, tx_rig  # noqa: F401 (rig: the fixture)

_spec = importlib.util.spec_from_file_location("pmr171_hfrows_test", os.path.join(os.path.dirname(__file__), "hfrows.py"))
hf = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(hf)

# Region 2's ham bands (tools/rx-trial.py, steptable.py's HAM_HZ), the HF part
HAM = {"160m": (1800000, 2000000), "80m": (3500000, 4000000), "60m": (5330500, 5406500), "40m": (7000000, 7300000),
       "30m": (10100000, 10150000), "20m": (14000000, 14350000), "17m": (18068000, 18168000),
       "15m": (21000000, 21450000), "12m": (24890000, 24990000), "10m": (28000000, 29700000)}


@pytest.fixture(autouse=True)
def top_25(monkeypatch):
    """runner-30: the unit tests' image has 25 steps, as master's; main sets TOP from the ELF."""
    monkeypatch.setattr(hf, "TOP", 25)


def test_ladders_reach_the_image_top(monkeypatch):
    """runner-30: on a 30-step image (steps-30, #214) a band P16 never put at 21 W, and a band it did not measure,
    go on to 30; a band P16 put at 21 W keeps its stop; no top set refuses."""
    monkeypatch.setattr(hf, "TOP", 30)
    assert hf.max_step("160m") == 30 and hf.ladder("160m")[-6:] == [25, 26, 27, 28, 29, 30]
    assert hf.max_step("40m") == 22 and hf.ladder("40m")[-1] == 22
    assert hf.next_step("15m", "fm", recs(1, 1, 8, 25), 8) == ("Bn.4 ladder", 30)
    assert "5, 10, 15, 20, 25, 30, every step" in hf.plan_line("15m", "cw", 8)
    monkeypatch.setattr(hf, "TOP", None)
    with pytest.raises(hf.Refused, match="--steps-top N"):
        hf.ladder("160m")


def test_every_frequency_is_inside_its_ham_band():
    assert set(hf.HZ) == set(HAM)
    for b, hs in hf.HZ.items():
        for h in hs:
            assert HAM[b][0] <= h <= HAM[b][1], (b, h)


@pytest.mark.parametrize("band,top,ladder", [
    ("160m", 25, [1, 5] + list(range(10, 26))),
    ("80m", 17, [1, 5] + list(range(10, 18))),
    ("40m", 22, [1, 5, 10] + list(range(15, 23))),
    ("20m", 22, [1, 5, 10] + list(range(15, 23))),
    ("17m", 20, [1, 5] + list(range(10, 21))),
])
def test_ladder_steps_and_the_21_w_ceiling(band, top, ladder):
    assert hf.max_step(band) == top
    assert hf.ladder(band) == ladder
    w = hf.P16[band]
    assert all(w[s - 1] is None or w[s - 1] < 21 for s in ladder)
    under = max(i + 1 for i, x in enumerate(w) if x is not None and x < 10)    # the brief's rule is covered
    assert set(range(under, top + 1)) <= set(ladder)


def recs(*steps, w="0"):
    return [dict({k: "" for k in hf.COLS}, step=str(s), owner_w=w) for s in steps]


def test_sequence_measured_band():
    seq, done = [], []
    while True:
        n = hf.next_step("40m", "cw", recs(*done), 9)
        if n is None:
            break
        seq.append(n)
        done.append(n[1])
    assert seq[:3] == [("Bn.1", 1), ("Bn.3 gate", 1), ("Bn.3 gate", 9)]
    assert [s for _, s in seq[3:]] == [10] + list(range(15, 23))


def test_sequence_unmeasured_band_goes_every_step_from_1_w():
    assert hf.next_step("15m", "fm", recs(1, 1, 8), 8) == ("Bn.4 ladder", 10)
    assert hf.next_step("15m", "fm", recs(1, 1, 8, 10), 8) == ("Bn.4 ladder", 15)
    assert hf.next_step("15m", "fm", recs(1, 1, 8, 10, w="1.2"), 8) == ("Bn.4 ladder", 11)
    assert hf.next_step("15m", "fm", recs(1, 1, 8, 25), 8) is None


def test_10m_fm_is_one_row():
    assert hf.next_step("10m", "fm", [], 1) == ("10 m FM row", 1)
    assert hf.next_step("10m", "fm", recs(1), 1) is None


def test_gate_step_needed_where_p16_has_none():
    with pytest.raises(hf.Refused, match="--gate-step 2-10"):
        hf.gate_of("30m", [], None)
    with pytest.raises(hf.Refused, match="--gate-step 12: 2-10"):
        hf.gate_of("30m", [], 12)
    assert hf.gate_of("30m", [], 7) == 7 and hf.gate_of("40m", [], None) == 9


def ns(**kw):
    d = dict(key_by="owner", owner_ok=False, owner_watching=False)
    d.update(kw)
    return argparse.Namespace(**d)


@pytest.mark.parametrize("band", hf.COORD_ALONE)
def test_coordinator_alone_only_step_1_on_five_bands(band):
    hf.who_keys(band, "cw", 1, ns(key_by="coordinator", owner_ok=True))
    with pytest.raises(hf.Refused, match="needs the owner watching"):
        hf.who_keys(band, "cw", 5, ns(key_by="coordinator", owner_ok=True))
    hf.who_keys(band, "cw", 5, ns(key_by="coordinator", owner_ok=True, owner_watching=True))


@pytest.mark.parametrize("band", ["60m", "30m", "15m", "12m", "10m"])
def test_every_other_band_needs_the_owner_watching_at_step_1(band):
    with pytest.raises(hf.Refused, match="alone, the coordinator keys only step 1 on 40, 160, 80, 20 and 17 m"):
        hf.who_keys(band, "fm", 1, ns(key_by="coordinator", owner_ok=True))
    with pytest.raises(hf.Refused, match="needs the owner watching"):
        hf.who_keys(band, "fm", 1, ns())


def test_coordinator_needs_the_owners_ok():
    with pytest.raises(hf.Refused, match="--owner-ok"):
        hf.who_keys("40m", "fm", 1, ns(key_by="coordinator", owner_watching=True))


def rec(**kw):
    r = dict({k: "" for k in hf.COLS}, flags="0", reason="0", pa_key_c="30", pa_peak_c="31", swr="1.20", swr_valid="no")
    r.update(kw)
    return r


@pytest.mark.parametrize("kw,prev,why", [
    (dict(flags="4"), None, "trip"), (dict(flags="2"), None, "trip"), (dict(flags="16"), None, "trip"),
    (dict(reason="12"), None, "trip"), (dict(pa_peak_c="60"), None, "60 C or more"),
    (dict(pa_peak_c=""), None, "PA peak not known"),
    (dict(pa_key_c="30", pa_peak_c="35"), rec(pa_key_c="30", pa_peak_c="32"), "over twice the step before's 2 C"),
    (dict(pa_key_c="30", pa_peak_c="33"), rec(pa_key_c="30", pa_peak_c="30"), "over twice the step before's 1 C"),
    (dict(result="failed"), None, "a check of the row failed"),
])
def test_keyup_stop_rules(kw, prev, why):
    assert any(why in s for s in hf.keyup_stops(rec(**kw), prev, 1.20)), hf.keyup_stops(rec(**kw), prev, 1.20)


def test_keyup_without_a_stop():
    assert hf.keyup_stops(rec(flags="9", pa_peak_c="34"), rec(pa_key_c="30", pa_peak_c="32"), 1.20) == []
    assert hf.keyup_stops(rec(swr="1.49", swr_valid="yes"), None, 1.20) == []
    assert hf.keyup_stops(rec(swr="2.02", swr_valid="yes"), None, 1.71) == []   # the radio's SWR rise: not a stop (OUR_SWR_RISE off, 20 Dec sitting)


@pytest.mark.parametrize("kw,block,why", [
    (dict(owner_w="21"), "Bn.4 ladder", "21 W or more"), (dict(owner_swr="2.1"), "Bn.4 ladder", "over 2.0"),
    (dict(owner_swr="1.5"), "Bn.4 ladder", "up 0.3 or more on step 1's 1.20"),
    (dict(volts_keyed="8.9"), "Bn.4 ladder", "under 9 V"),
    (dict(volts_keyed="12.0"), "Bn.4 ladder", "1 V or more under step 1's 13.0"),
    (dict(owner_w="1.5"), "Bn.1", "over 1 W"), (dict(owner_w="15"), "10 m FM row", "over 1 W"),
])
def test_answer_stop_rules(kw, block, why):
    first = rec(owner_w="0", owner_swr="1.2", volts_before="13.2", volts_keyed="13.0")
    r = rec(owner_w="5", owner_swr="1.3", volts_before="13.2", volts_keyed="12.5")
    r.update(kw)
    assert any(why in s for s in hf.answer_stops(r, first, block)), hf.answer_stops(r, first, block)
    ok = rec(owner_w="20.9", owner_swr="1.49", volts_before="13.2", volts_keyed="12.01")
    assert hf.answer_stops(ok, first, "Bn.4 ladder") == []


def test_nan_or_missing_readings_always_stop():
    first = rec(owner_w="0", owner_swr="1.2", volts_before="13.2", volts_keyed="13.0")
    for k in hf.ANSWERS:
        for v in ("nan", "", "inf", "x"):
            r = dict(first, **{k: v})
            assert any("not numbers: " + k in x for x in hf.answer_stops(r, first, "Bn.4 ladder")), (k, v)
    assert hf.keyup_stops(rec(pa_peak_c="nan"), None, None) == ["PA peak not known"]


W = [0x54584C32, 6, 7030000, 3010, 5000, 100, 110, 1, 1000, 1000, 100, 0, 31, 0, 0]


@pytest.mark.parametrize("ch,why", [
    ({1: 4}, "fell from 5 to 4"), ({1: 5}, "no key-up counted"), ({1: 7}, "2 key-ups in one row"),
    ({11: 1}, "read while still keyed"), ({0: 0x1234}, "not TXL2 or TXL3"), ({7: 2}, "step 2, not 1"),
    ({2: 7031000}, "7031000 Hz, not 7030000 Hz"),
])
def test_record_word_stops(ch, why):
    w = list(W)
    for i, v in ch.items():
        w[i] = v
    assert any(why in x for x in hf.word_stops(w, 5, 1, 7030000)), hf.word_stops(w, 5, 1, 7030000)
    assert hf.word_stops(W, 5, 1, 7030000) == []
    assert hf.word_stops(None, 5, 1, 7030000) == ["the record of a keyed row was not read"]


def hf_rig(rig, **kw):
    """tx_rig's image with the names #36 and #191 add (hfrows.IMAGE_NEEDS); by default every field a row reads (FULL),
    the uptime rising an hour per read, as on the radio, and the PA at 30 C, read."""
    kw.setdefault("fields", FULL)
    elf = tx_rig(rig, **kw)
    with open(elf, "ab") as f:
        f.write(b"\0txc_fmpl_held\0txc_tune_keyup.lto_priv.0\0")
    fl = kw["fields"]
    if "uwTick" in fl:
        t = fl["uwTick"][0]
        for i in range(4):
            rig.mem["persist"]["0x%08x" % (t + i)] = [(600000 + 3600000 * k) >> 8 * i & 0xFF for k in range(40)]
    if hf.PA_FIELDS["pa_c"] in fl:
        rig.mem["bytes"].update({"0x240246b8": 30, "0x240246b9": 0, "0x240246ad": 1})
    return elf


PA = {hf.PA_FIELDS["pa_c"]: (0x240246B8, 2), hf.PA_FIELDS["pa_ok"]: (0x240246AD, 1)}
FULL = dict(TXF, uwTick=(0x24012178, 4), **PA)       # every field an HF dry run needs (hf-rows-8)


# the rest rule reads the record once before tx-row's own reads: the stand-in's key-up comes one session later
SHIFT = dict(count=(0, 0, 0, 1, 1, 1, 1, 1, 1), flags=(0, 0, 0, 1, 1, 0, 0, 0, 0))


def hf_run(rig, *a):
    return rig.run("tx-row", "hf", *a, "--rows-dir", str(rig.tmp / "rows"), "--antenna", "the owner's antenna")


def test_dry_run_one_band_end_to_end(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, fields=FULL)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert p.returncode == 0, p.stdout
    for part in ("dry run, nothing sent: 160m CW at 1825000 Hz; sequence: Bn.1 step 1; Bn.3 gate steps 1 and 5; "
                 "Bn.4 ladder 1, 5, 10, 11", "next: Bn.1 step 1; the coordinator alone: step 1 only",
                 "fields: step 0x2400940c/1", "pa_c 0x240246b8/2, pa_ok 0x240246ad/1, tick 0x24012178/4", "who keys: allowed for Bn.1 step 1"):
        assert part in p.stdout, (part, p.stdout)
    assert rig.calls() == []


def test_keyed_step_1_record_answers_and_stops(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 0, p.stdout
    assert "the owner keys now" not in p.stdout and "key-up step for the coordinator" in p.stdout, p.stdout
    assert "dial 1825000 Hz (160 m)" in p.stdout and "record: CW step 1 in " in p.stdout, p.stdout
    path, _ = tx_file(p)
    assert os.path.basename(path).startswith("hf-160m-cw-01-")
    csvs = [os.path.join(d, f) for d, _, fs in os.walk(rig.runs) for f in fs if f == "hf-160m.csv"]
    assert len(csvs) == 1
    r = list(csv.DictReader(open(csvs[0])))
    assert [(x["block"], x["step"], x["hz"], x["stop"], x["raw_peak"]) for x in r] == [("Bn.1", "1", "1825000", "", "0/0")]
    q = hf_run(rig, "160m", "cw", elf)
    assert q.returncode == 2 and "the owner's readings first" in q.stdout, q.stdout
    for bad in (("nan", "1.2"), ("0", "0")):
        q = hf_run(rig, "160m", "cw", elf, "--owner-watts", bad[0], "--owner-swr", bad[1], "--volts-before", "13.2",
                   "--volts-keyed", "13.0")
        assert q.returncode == 2 and "a number from" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "cw", elf, "--owner-watts", "0", "--owner-swr", "1.2", "--volts-before", "13.2",
               "--volts-keyed", "13.0")
    assert q.returncode == 0 and "next: Bn.3 gate step 1" in q.stdout, q.stdout
    rig.mem["bytes"]["0x240246ad"] = 0     # the PA's read flag off: the PA is not read live
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")      # the rest rule's live PA read
    assert q.returncode == 2 and "the PA temperature is not read live" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "fm", elf, "--owner-stop")
    assert q.returncode == 0 and "160m: stopped, the owner said stop" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "160m stopped at CW step 1: the owner said stop" in q.stdout, q.stdout


def test_dial_guard_takes_only_the_test_frequencies(rig):
    elf = hf_rig(rig, step=1, hz=1830000, mode=2, count=(0,) * 9, flags=(0,) * 9)   # refused: the radio never keys
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 2 and "dial 1830000 Hz is outside the bands these rows use" in p.stdout, p.stdout
    assert "csv" not in " ".join(f for _, _, fs in os.walk(rig.runs) for f in fs)


def test_image_without_36_and_191_is_refused(rig):
    elf = tx_rig(rig, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert p.returncode == 2 and "lacks #36 (txc_fmpl_held), #191 (txc_tune_keyup): every HF row needs them" in p.stdout, p.stdout


def test_pa_fields_not_in_memory_are_asked_again_and_a_miss_is_not_cached(rig):
    pa = {hf.PA_FIELDS["pa_c"]: [0x240246B8, 2], hf.PA_FIELDS["pa_ok"]: [0x240246AD, 1]}
    elf = hf_rig(rig, step=1, hz=7030000, mode=2, fields=dict(TXF, uwTick=FULL["uwTick"]))
    p = hf_run(rig, "40m", "cw", elf, "--dry-run")
    assert p.returncode == 2 and "pa_c not found, pa_ok not found" in p.stdout, p.stdout
    rig.env.update(STANDIN_GDB=json.dumps(dict({k: list(v) for k, v in TXF.items()}, uwTick=[0x24012178, 4], **pa)),
                   STANDIN_GDB_NOTMEM=json.dumps(list(pa)))
    p = hf_run(rig, "40m", "cw", elf, "--dry-run")
    assert p.returncode == 0 and "pa_c 0x240246b8/2, pa_ok 0x240246ad/1" in p.stdout, p.stdout


def test_an_unfinished_record_stops_the_band(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    hf.save(path, [dict(rec(), band="160m", mode="cw", block="Bn.1", step="1", stop=hf.UNFINISHED)])
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "160m stopped at CW step 1: keyed, no result read" in q.stdout, q.stdout


def test_two_keyups_in_one_row_stop_the_band(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, count=(0, 0, 0, 2, 2, 2, 2, 2, 2), flags=SHIFT["flags"])
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 3 and "band stopped: 2 key-ups in one row" in p.stdout, p.stdout
    csvs = [os.path.join(d, f) for d, _, fs in os.walk(rig.runs) for f in fs if f == "hf-160m.csv"]
    r = list(csv.DictReader(open(csvs[0])))
    assert len(r) == 1 and r[0]["stop"].startswith("2 key-ups in one row") and hf.UNFINISHED not in r[0]["stop"], r


def test_10m_fm_keys_2_s_as_the_fm_10m_report_says(rig):
    elf = hf_rig(rig, step=1, hz=29600000, mode=hf.MODES["fm"], **SHIFT)
    p = hf_run(rig, "10m", "cw", elf, "--dry-run", "--gate-step", "5")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    hf.save(path, [rec(band="10m", mode="cw", block="Bn.1", step="1", pa_key_c="", owner_w="0", owner_swr="1.2",
                       volts_before="13.2", volts_keyed="13.0")])
    q = hf_run(rig, "10m", "fm", elf, "--owner-watching")
    assert "PTT on the mic, carrier, 2 s" in q.stdout and "keyed 2 s at most" in q.stdout, q.stdout


def test_a_mode_change_while_keyed_stops_the_band(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    # the mode's reads: the state read (CW), then the poll that sees the key-up (FM)
    rig.mem["persist"]["0x%08x" % TXF["ts.dmod_mode"][0]] = [2] + [hf.MODES["fm"]] * 10
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 3 and "the mode while keyed: FM, the row's is CW" in p.stdout, p.stdout
    assert "band stopped: " in p.stdout, p.stdout


def test_a_peak_past_25_w_and_two_steps_under_7_percent_stop():
    assert any("past 25 W" in s for s in hf.keyup_stops(rec(fwd_w="25.100"), None, None))
    assert hf.keyup_stops(rec(fwd_w="25.000"), None, None) == []
    first = rec(owner_w="0", owner_swr="1.2", volts_before="13.2", volts_keyed="13.0")

    def lad(w):
        return rec(block="Bn.4 ladder", owner_w=str(w), owner_swr="1.2", volts_before="13.2", volts_keyed="12.8")
    assert any("past 25 W" in s for s in hf.answer_stops(lad(25.5), first, "Bn.4 ladder", [first]))
    st = hf.answer_stops(lad(11), first, "Bn.4 ladder", [first, lad(10), lad(10.6)])
    assert any("under 7 % more watts on two steps in a row (10, 10.6, 11 W)" in s for s in st), st
    assert hf.answer_stops(lad(11.4), first, "Bn.4 ladder", [first, lad(10), lad(10.6)]) == []
    assert hf.answer_stops(lad(11), first, "Bn.4 ladder", [first, lad(10), lad(10.7)]) == []   # 7 % exactly
    assert hf.answer_stops(lad(0), first, "Bn.4 ladder", [first, lad(0), lad(0)]) == []        # 0 to 0 is not under


def test_stops_hold_across_images_and_a_pa_stop_holds_every_band(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    other = os.path.join(os.path.dirname(os.path.dirname(path)), "0" * 16)
    hf.save(os.path.join(other, "hf-160m.csv"), [rec(band="160m", mode="fm", block="Bn.1", step="1", stop="trip (x)")])
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "160m stopped at FM step 1: trip (x)" in q.stdout, q.stdout
    os.remove(os.path.join(other, "hf-160m.csv"))
    hf.save(os.path.join(other, "hf-40m.csv"), [rec(band="40m", mode="cw", block="Bn.4 ladder", step="15",
                                                    pa_key_c="30", pa_peak_c="62", stop="PA peak 62 C, 60 C or more")])
    pa = {hf.PA_FIELDS["pa_c"]: [0x240246B8, 2], hf.PA_FIELDS["pa_ok"]: [0x240246AD, 1]}
    rig.env.update(STANDIN_GDB=json.dumps(dict({k: list(v) for k, v in TXF.items()}, **pa)), PMR171_HF_REST_MAX_S="0")
    rig.mem["bytes"].update({"0x240246b8": 59, "0x240246b9": 0, "0x240246ad": 1})
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "PA 59 C" in q.stdout and "40m's PA stop holds every band" in q.stdout, q.stdout
    rig.mem["bytes"]["0x240246b8"] = 32
    rig.memf.with_name(rig.memf.name + ".persist").unlink(missing_ok=True)
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 0 and "rest: " in q.stdout and "record: CW step 1" in q.stdout, q.stdout


def test_swr_not_readable_at_step_1_and_never_the_base(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    hf.save(path, [rec(band="160m", mode="cw", block="Bn.1", step="1", gate="5")])
    ans = ("--owner-watts", "0", "--volts-before", "13.2", "--volts-keyed", "13.0")
    q = hf_run(rig, "160m", "cw", elf, "--owner-swr", "not-readable", *ans)
    assert q.returncode == 0 and "SWR not readable" in q.stdout and "next: Bn.3 gate step 1" in q.stdout, q.stdout
    assert hf.load(path)[0]["owner_swr"] == "not readable"
    hf.save(path, hf.load(path) + [rec(band="160m", mode="cw", block="Bn.3 gate", step="5", gate="5")])
    q = hf_run(rig, "160m", "cw", elf, "--owner-swr", "not-readable", "--owner-watts", "6", *ans[2:])
    assert q.returncode == 2 and "only at step 1 or under 5 W" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "cw", elf, "--owner-swr", "not-readable", *ans)   # under 5 W on the owner's meter: allowed (20 Dec sitting)
    assert q.returncode == 0 and "SWR not readable" in q.stdout, q.stdout
    first = hf.load(path)[0]
    g = rec(owner_w="0", owner_swr="1.2", volts_before="13.2", volts_keyed="13.0", step="1")
    r = rec(owner_w="5", owner_swr="1.5", volts_before="13.2", volts_keyed="12.9", step="10")
    assert hf.answer_stops(first, first, "Bn.1") == []
    assert not any("up 0.3" in s for s in hf.answer_stops(r, first, "Bn.4 ladder", [first]))
    st = hf.answer_stops(r, first, "Bn.4 ladder", [first, g])
    assert any("up 0.3 or more on step 1's 1.20" in s for s in st), st


# hf-rows-5: --hz, the band edges from the firmware, and 60 m and 30 m CW only
FW_BANDS = os.path.join(os.path.dirname(__file__), "..", "..", "uhsdr", "mchf-eclipse", "drivers", "ui",
                        "radio_management.c")
DEFAULT_HZ = {"160m": (1825000, 1910000), "80m": (3550000, 3750000), "60m": (5358500, 5358500),
              "40m": (7030000, 7165000), "30m": (10120000, 10120000), "20m": (14050000, 14250000),
              "17m": (18085000, 18140000), "15m": (21050000, 21350000), "12m": (24905000, 24960000),
              "10m": (28050000, 29600000)}


def lines(p):
    return [x for x in p.stdout.splitlines() if x.strip()]


def test_edges_are_the_firmwares_region_2_table_and_the_defaults_stay():
    src = open(FW_BANDS).read()
    bi = {m[0]: (int(m[1]), int(m[1]) + int(m[2]), m[3]) for m in re.findall(
        r"BandInfo (bi_\w+) *= *\{ *\.tune *= *(\d+), *\.size *= *(\d+), *\.name *= *\"(\w+)\"", src)}
    r2 = re.search(r"bandInfo_region2\[MAX_BAND_NUM\] *=\s*\{(.*?)\};", src, re.S).group(1)
    table = {bi[n][2]: bi[n][:2] for n in re.findall(r"&(bi_\w+)", r2)}
    assert set(hf.EDGES) == set(HAM)
    for b, e in hf.EDGES.items():
        if b == "60m":           # only the listed channel for now
            assert e == (5358500, 5358500) and table[b][0] < e[0] < table[b][1]
        else:
            assert e == table[b], (b, e, table[b])
    assert hf.HZ == DEFAULT_HZ
    for b, hs in hf.HZ.items():
        lo, hi = hf.EDGES[b]
        assert all(h == lo == hi or lo < h < hi for h in hs), b


def test_hz_inside_the_edges_keys_there_and_the_record_carries_it(rig):
    elf = hf_rig(rig, fields=FULL, step=1, hz=7012345, mode=2, **SHIFT)
    d = hf_run(rig, "40m", "cw", elf, "--hz", "7012345", "--dry-run")
    assert d.returncode == 0 and "dry run, nothing sent: 40m CW at 7012345 Hz" in d.stdout, d.stdout
    p = hf_run(rig, "40m", "cw", elf, "--hz", "7012345", "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 0, p.stdout
    assert "dial 7012345 Hz (40 m)" in p.stdout and "record: CW step 1 in " in p.stdout, p.stdout
    csvs = [os.path.join(dp, f) for dp, _, fs in os.walk(rig.runs) for f in fs if f == "hf-40m.csv"]
    assert len(csvs) == 1
    assert [(x["step"], x["hz"], x["stop"]) for x in csv.DictReader(open(csvs[0]))] == [("1", "7012345", "")]


def test_the_dial_guard_and_the_stops_take_the_hz_used(rig):
    elf = hf_rig(rig, step=1, hz=7030000, mode=2, count=(0,) * 9, flags=(0,) * 9)   # the radio at the default
    p = hf_run(rig, "40m", "cw", elf, "--hz", "7012345", "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 2 and "refused: dial 7030000 Hz, the row needs 7012345 Hz" in p.stdout, p.stdout
    elf = hf_rig(rig, step=1, hz=7012345, mode=2, **SHIFT)
    p = hf_run(rig, "40m", "cw", elf, "--hz", "7012345", "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 0, p.stdout
    q = hf_run(rig, "40m", "cw", elf, "--owner-stop")
    assert q.returncode == 0, q.stdout
    q = hf_run(rig, "40m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "40m stopped at CW step 1: the owner said stop; no step of it is keyed again " \
        "(that row at 7012345 Hz)" in q.stdout, q.stdout


@pytest.mark.parametrize("band,mode,hz,why", [
    ("40m", "cw", 7000000, "40m rows take above 7000000 and below 7300000 Hz (the band's edges)"),
    ("40m", "fm", 7300000, "40m rows take above 7000000 and below 7300000 Hz (the band's edges)"),
    ("40m", "cw", 6995000, "40m rows take above 7000000 and below 7300000 Hz (the band's edges)"),
    ("60m", "cw", 5357000, "60m rows take only 5358500 Hz for now"),
    ("30m", "cw", 10150000, "30m rows take above 10100000 and below 10150000 Hz (the band's edges)"),
    ("10m", "fm", 29700000, "10m rows take above 28000000 and below 29700000 Hz (the band's edges)")])
def test_hz_only_inside_the_band_edges(rig, band, mode, hz, why):
    elf = hf_rig(rig, step=1, hz=hz, mode=2)
    for extra in (["--dry-run"], ["--key-by", "coordinator", "--owner-ok"]):
        p = hf_run(rig, band, mode, elf, "--hz", str(hz), *extra)
        assert p.returncode == 2 and lines(p) == ["refused: --hz %d: %s" % (hz, why)], p.stdout
    assert rig.calls() == []


@pytest.mark.parametrize("band", ["60m", "30m"])
def test_60m_and_30m_take_cw_rows_only(rig, band):
    elf = hf_rig(rig, fields=FULL, step=1, hz=hf.HZ[band][0], mode=5)
    why = "refused: %s FM: CW rows only on 60 m and 30 m; an FM carrier row there waits on the owner's word" % band
    for extra in (["--dry-run"], ["--key-by", "owner", "--owner-watching"]):
        p = hf_run(rig, band, "fm", elf, *extra)
        assert p.returncode == 2 and lines(p) == [why], p.stdout
    assert rig.calls() == []
    c = hf_run(rig, band, "cw", elf, "--gate-step", "5", "--owner-watching", "--dry-run")
    assert c.returncode == 0 and "dry run, nothing sent: %s CW at %d Hz" % (band, hf.HZ[band][0]) in c.stdout, c.stdout

# Aram's review of #196 at 18735df9


def test_reset_seen_by_the_uptime():
    assert hf.reset_seen("600000 1000.0 0.5", (731000, 1130.0, 0.5)) is False      # up 131 s more in 130 s: no reset
    assert hf.reset_seen("600000 1000.0 0.5", (60000, 1130.0, 0.5)) is True         # went back: a reset
    assert hf.reset_seen("3000 1000.0 0.5", (125000, 1130.0, 0.5)) is True          # rose less than the time since
    assert hf.reset_seen("1000 1000.0 0.5", (129500, 1130.0, 0.5)) is None          # up too short to tell
    assert hf.reset_seen("", (731000, 1130.0, 0.5)) is None
    assert hf.reset_seen("600000 1000.0 0.5", (None, 1130.0, 0.5)) is None


def test_a_key_prompt_with_the_count_still_0_stops_the_band(rig):
    """Point 1: a reset at the key-up leaves the count 0 before and after; with no uptime to rule it out, a stop."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, count=(0,) * 9, flags=(0,) * 9, fields=dict(TXF, **PA))
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok", "--wait", "1")
    assert p.returncode == 3 and "band stopped: the key prompt was shown and the count is still 0" in p.stdout, p.stdout
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok", "--wait", "1")
    assert q.returncode == 2 and "160m stopped at CW step 1: the key prompt was shown" in q.stdout, q.stdout
    assert "--clear-stop --key-by owner --owner-watching --reason" in q.stdout, q.stdout


def test_an_unfinished_line_from_before_the_key_prompt_goes(rig):
    """Point 2: a wait killed, or SWD lost, before the key prompt keyed nothing; after the prompt it can't be told."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    rf = rig.tmp / "killed-row.txt"
    line = rec(band="160m", mode="cw", block="Bn.1", step="1", keyups="0", pa_key_c="", row_file=str(rf),
               stop=hf.UNFINISHED)
    rf.write_text("tx-row hf 160m cw: HF 160 m CW, Bn.1 step 1\nantenna: the owner's antenna \u00a7\n", encoding="utf-8")
    hf.save(path, [dict(line)])
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 0 and "an unfinished line goes" in q.stdout and "record: CW step 1" in q.stdout, q.stdout
    assert [x["stop"] for x in csv.DictReader(open(path))] == [""]
    rf.write_text("the owner keys now: straight key down, 8 s\n", encoding="utf-8")
    hf.save(path, [dict(line)])
    rig.memf.with_name(rig.memf.name + ".persist").unlink(missing_ok=True)
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "160m stopped at CW step 1: keyed, no result read" in q.stdout, q.stdout
    assert "can't rule out a reset at the key-up" in q.stdout, q.stdout


def test_the_owner_clears_a_stop_and_corrects_a_reading(rig):
    """Point 2: both only with the owner watching and a reason; each logged, the old value kept."""
    elf = hf_rig(rig, fields=FULL, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    hf.save(path, [rec(band="160m", mode="cw", block="Bn.1", step="1", keyups="1", fwd_w="0.100", owner_w="21",
                       owner_swr="1.2", volts_before="13.2", volts_keyed="13", stop="the owner's 21 W at step 1")])
    for extra in ((), ("--owner-watching",), ("--reason", "typed 21")):
        q = hf_run(rig, "160m", "cw", elf, "--key-by", "owner", "--correct", "owner-watts", "0", *extra)
        assert q.returncode == 2 and "refused: --clear-stop and --correct" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "owner", "--correct", "owner-watts", "0", "--owner-watching", "--reason", "typed 21 for 0")
    assert q.returncode == 0 and "owner-watts 21 -> 0" in q.stdout and "160m still stopped" in q.stdout, q.stdout
    r = list(csv.DictReader(open(path)))[0]
    assert r["owner_w"] == "0" and "owner-watts 21 -> 0; why: typed 21 for 0" in r["corrected"], r
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "owner", "--clear-stop", "--owner-watching")
    assert q.returncode == 2 and "--reason" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "owner", "--clear-stop", "--owner-watching", "--reason", "the slip is corrected")
    assert q.returncode == 0 and "cleared: 160m CW step 1 in " in q.stdout, q.stdout
    r = list(csv.DictReader(open(path)))[0]
    assert r["stop"] == "" and "by the owner, the owner watching: was: the owner's 21 W at step 1" in r["cleared"], r
    q = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert q.returncode == 0 and "next: Bn.3 gate step 1" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "owner", "--clear-stop", "--owner-watching", "--reason", "again")
    assert q.returncode == 2 and "no stop to clear" in q.stdout, q.stdout


def test_a_pa_stop_holds_every_band_until_the_pa_is_back_once(rig):
    """Point 3: the hold ends once the PA reads within 2 C of the stopped band's first reading, live."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    held = os.path.join(os.path.dirname(os.path.dirname(path)), "0" * 16, "hf-40m.csv")
    hf.save(held, [rec(band="40m", mode="cw", block="Bn.4 ladder", step="15", pa_key_c="30", pa_peak_c="62",
                       stop="PA peak 62 C, 60 C or more")])
    pa = {hf.PA_FIELDS["pa_c"]: [0x240246B8, 2], hf.PA_FIELDS["pa_ok"]: [0x240246AD, 1]}
    rig.env.update(STANDIN_GDB=json.dumps(dict({k: list(v) for k, v in TXF.items()}, **pa)), PMR171_HF_REST_MAX_S="0")
    rig.mem["bytes"].update({"0x240246b8": 59, "0x240246b9": 0, "0x240246ad": 1})
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "40m's PA stop holds every band" in q.stdout, q.stdout
    rig.mem["bytes"]["0x240246b8"] = 31
    rig.memf.with_name(rig.memf.name + ".persist").unlink(missing_ok=True)
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 0 and "40m's PA stop no longer holds every band: PA 31 C" in q.stdout, q.stdout
    r = list(csv.DictReader(open(held)))[0]
    assert r["stop"].startswith("PA peak") and "PA 31 C, at or under the 45 C rest" in r["hold_end"], r
    q = hf_run(rig, "160m", "cw", elf, "--owner-watts", "0", "--owner-swr", "1.2", "--volts-before", "13.2",
               "--volts-keyed", "13.0")
    assert q.returncode == 0, q.stdout
    rig.mem["bytes"]["0x240246b8"] = 59
    rig.memf.with_name(rig.memf.name + ".persist").unlink(missing_ok=True)
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert "40m's PA stop" not in q.stdout, q.stdout


def test_a_heat_guard_trip_is_a_pa_stop():
    """Point 5, its second half: a heat-guard trip set under 60 C holds every band as a PA stop does."""
    st = hf.keyup_stops(rec(flags="16", pa_peak_c="45"), None, None)
    assert any("PA heat guard" in x for x in st) and hf.PA_STOP.search("; ".join(st)), st
    assert not hf.PA_STOP.search("; ".join(hf.keyup_stops(rec(flags="4"), None, None)))


def test_the_7_percent_rule_ends_that_modes_ladder_only(rig):
    """Point 4, its second half: FM's ladder ending under 7 % leaves CW; any other stop still ends the band."""
    elf = hf_rig(rig, fields=FULL, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    gain = rec(band="160m", mode="fm", block="Bn.4 ladder", step="11",
               stop="under 7 % more watts on two steps in a row (9, 9.5, 10 W)")
    hf.save(path, [gain])
    q = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert q.returncode == 0 and "next: Bn.1 step 1" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "fm", elf, "--dry-run")
    assert q.returncode == 2 and "160m stopped at FM step 11: under 7 %" in q.stdout, q.stdout
    hf.save(path, [dict(gain, stop=gain["stop"] + "; trip (flags 0x4, reason 0)")])
    q = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert q.returncode == 2 and "160m stopped at FM step 11" in q.stdout, q.stdout


def test_a_60_s_key_up_stops_the_band(rig):
    """Point 7: a key-up past the row's key time and the 2 s grace stops the band."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, ms=60000, **SHIFT)
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 3 and "band stopped: keyed 60.0 s, past the row's 8 s and its 2 s grace" in p.stdout, p.stdout


def test_dry_run_refuses_a_missing_field_and_names_it(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, fields={k: v for k, v in FULL.items() if k != "uwTick"})
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert p.returncode == 2, p.stdout
    line = [x for x in p.stdout.splitlines() if "fields not found" in x]
    assert len(line) == 1 and "tick (uwTick)" in line[0] and "pa_c" not in line[0], p.stdout
    assert "who keys: allowed for Bn.1 step 1" in p.stdout, p.stdout


def test_second_dry_run_uses_the_cache(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, fields=FULL)
    for _ in range(2):
        p = hf_run(rig, "160m", "cw", elf, "--dry-run")
        assert p.returncode == 0, p.stdout
    assert (rig.tmp / "gdb.log").read_text() == "gdb\n"


def test_a_slow_gdb_is_waited_for_and_its_timeout_is_no_miss(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, fields=FULL)
    rig.env.update(STANDIN_GDB_SLEEP="1.5", PMR171_GDB_TIMEOUT_S="0.5")
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert p.returncode == 2 and "gdb took longer than 0.5 s" in p.stdout and "not found" not in p.stdout, p.stdout
    assert not list((rig.tmp / "rows").glob("fields-*.json"))
    rig.env.update(PMR171_GDB_TIMEOUT_S="30")
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert p.returncode == 0 and "tick 0x24012178/4" in p.stdout, p.stdout


def test_a_reset_with_a_new_keyup_after_it_stops_the_band(rig):
    """Review at fc2f43f4, point 1: a brown-out at the key-up with PTT held, the radio boots and keys again. The count
    rises by 1 as the row expects, but the uptime went from 600 s to 3 s: the band stops."""
    tick = 0x30000F00
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, fields=dict(TXF, uwTick=(tick, 4), **PA), **SHIFT)
    for i, (a, b) in enumerate(zip((600000).to_bytes(4, "little"), (3000).to_bytes(4, "little"))):
        rig.mem["persist"]["0x%08x" % (tick + i)] = [a, b]
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 3 and "band stopped: the radio's uptime went back during the row, so it reset" in p.stdout, \
        p.stdout
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "160m stopped at CW step 1: the radio's uptime went back" in q.stdout, q.stdout


def test_a_cleared_stop_with_nothing_keyed_is_not_a_step_done(rig):
    """Review at fc2f43f4, point 2: nobody keyed and the uptime can't be read, so the band stops; the record holds no
    readings of the key-up before, so once the stop is cleared the same step is keyed again."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, count=(0,) * 9, flags=(0,) * 9, fields=dict(TXF, **PA))
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok", "--wait", "1")
    assert p.returncode == 3 and "band stopped: the key prompt was shown and the count is still 0" in p.stdout, p.stdout
    csvs = [os.path.join(d, f) for d, _, fs in os.walk(rig.runs) for f in fs if f == "hf-160m.csv"]
    r = list(csv.DictReader(open(csvs[0])))
    assert len(r) == 1 and (r[0]["fwd_w"], r[0]["swr"], r[0]["keyups"]) == ("", "", "0"), r
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "owner", "--clear-stop", "--owner-watching", "--reason", "nothing was keyed")
    assert q.returncode == 0, q.stdout
    assert hf.state("160m", "cw", hf.load(csvs[0]))[0] == []      # no step done: Bn.1 step 1 is next (a dry run
    # refuses this image, which lacks the uptime, since hf-rows-8)


def test_a_cleared_trip_keys_its_step_again():
    """Review at fc2f43f4, point 2: a key-up that tripped is not a step done once its stop is cleared."""
    r = rec(band="160m", mode="cw", block="Bn.1", step="1", keyups="1", fwd_w="5.000", flags="4", cleared="x")
    assert hf.state("160m", "cw", [r])[0] == []
    assert hf.state("160m", "cw", [dict(r, flags="0", reason="3")])[0] == []
    assert hf.state("160m", "cw", [dict(r, flags="0")])[0] != []


def test_an_owner_stop_while_the_row_waits_stands(rig):
    """Review at fc2f43f4, point 3: --owner-stop given while a row waits (here: written during the row's field look-up,
    after the row read the record) is not overwritten; the row keys nothing."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    dst = hf.csv_path(str(rig.runs), hashlib.sha256(open(elf, "rb").read()).hexdigest(), "160m")
    src, mark = rig.tmp / "stop.csv", rig.tmp / "stop.done"
    hf.save(str(src), [rec(band="160m", mode="cw", pa_key_c="", pa_peak_c="", stop="the owner said stop")])
    g = rig.bindir / "arm-none-eabi-gdb"
    lines = g.read_text().split("\n", 1)
    g.write_text("%s\n[ -e '%s' ] || { touch '%s'; mkdir -p '%s'; cp '%s' '%s'; }\n%s" % (
        lines[0], mark, mark, os.path.dirname(dst), src, dst, lines[1]))
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert mark.exists()
    assert p.returncode == 2 and "160m stopped at CW step -" in p.stdout and "while the row waited" in p.stdout, p.stdout
    assert "key-up step for the coordinator" not in p.stdout, p.stdout
    assert [x["stop"] for x in csv.DictReader(open(dst))] == ["the owner said stop"]


def test_an_owner_stop_on_a_waiting_rows_line_is_a_line_of_its_own(tmp_path):
    """Review at fc2f43f4, point 3: a stop given while keyed is not put on the row's unfinished line, which the row
    replaces with its record."""
    path = str(tmp_path / "hf-160m.csv")
    hf.save(path, [rec(band="160m", mode="cw", step="1", row_file="r.txt", stop=hf.UNFINISHED)])
    a = argparse.Namespace(owner_stop=True)
    assert hf.answer(a, path, hf.load(path), "160m", "cw")[0] == 0
    hf.swap(path, "r.txt", rec(band="160m", mode="cw", step="1", row_file="r.txt", fwd_w="5.000"))
    assert [(x["row_file"], x["stop"]) for x in hf.load(path)] == [("r.txt", ""), ("", "the owner said stop")]


def test_correct_asks_which_block_when_the_step_is_in_two(rig):
    """Review at fc2f43f4, point 4: --correct --step 1 with Bn.1 and Bn.3's step 1 both read names the block."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    ans = dict(owner_w="0", owner_swr="1.2", volts_before="13.2", volts_keyed="13", fwd_w="0.100", keyups="1")
    hf.save(path, [rec(band="160m", mode="cw", block="Bn.1", step="1", **ans),
                   rec(band="160m", mode="cw", block="Bn.3", step="1", gate="5", **ans)])
    fix = ("--key-by", "owner", "--correct", "owner-swr", "1.1", "--step", "1", "--owner-watching", "--reason", "typed 1.2")
    q = hf_run(rig, "160m", "cw", elf, *fix)
    assert q.returncode == 2 and "name one with --block" in q.stdout, q.stdout
    q = hf_run(rig, "160m", "cw", elf, *fix, "--block", "Bn.1")
    assert q.returncode == 0, q.stdout
    assert [x["owner_swr"] for x in csv.DictReader(open(path))] == ["1.1", "1.2"]


def test_a_new_hz_inside_a_ladder_is_refused_until_the_owner_starts_a_new_one(rig):
    """#197, Aram's comment at 0be719b2: the 7 % and SWR rules compare one frequency, so a row at another --hz (or the
    band's default, --hz left out) is refused; --clear-stop --hz ends the old ladder and the new one starts at step 1."""
    elf = hf_rig(rig, step=1, hz=7012345, mode=2)
    p = hf_run(rig, "40m", "cw", elf, "--dry-run", "--hz", "7012345", "--owner-watching")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    ans = dict(owner_w="5", owner_swr="1.2", volts_before="13.2", volts_keyed="13", fwd_w="5.000", keyups="1")
    hf.save(path, [rec(band="40m", mode="cw", block="Bn.1", step="1", hz="7012345", **ans)])
    q = hf_run(rig, "40m", "cw", elf, "--dry-run", "--hz", "7012345", "--owner-watching")
    assert q.returncode == 0 and "next: Bn.1 step 1" not in q.stdout, q.stdout
    for hz in (("--hz", "7030000"), ()):
        q = hf_run(rig, "40m", "cw", elf, "--dry-run", "--owner-watching", *hz)
        line = [x for x in q.stdout.splitlines() if "the ladder's rows are at" in x]
        assert q.returncode == 2 and len(line) == 1 and "rows are at 7012345 Hz, this row at 7030000 Hz" in line[0] \
            and "a new ladder from step 1" in line[0], q.stdout
    q = hf_run(rig, "40m", "cw", elf, "--hz", "7030000", "--key-by", "owner", "--clear-stop", "--owner-watching", "--reason", "a clear one")
    assert q.returncode == 0 and "new ladder: 40m CW step 1" in q.stdout, q.stdout
    r = hf.load(path)
    assert len(r) == 1 and r[0]["fwd_w"] == "5.000" and "a new ladder at 7030000 Hz; why: a clear one" in r[0]["cleared"]
    q = hf_run(rig, "40m", "cw", elf, "--dry-run", "--owner-watching")
    assert q.returncode == 0 and "next: Bn.1 step 1" in q.stdout, q.stdout
    q = hf_run(rig, "40m", "cw", elf, "--dry-run", "--hz", "7012345", "--owner-watching")
    assert q.returncode == 0 and "next: Bn.1 step 1" in q.stdout, q.stdout


def test_an_unread_uptime_after_a_row_from_count_0_stops_the_band(rig):
    """Review of #196 at 8e157f2d, follow-up 1: the count rose from 0 to 1 as the row expects, but with no uptime read a
    reset and a new key-up after it give the same count: the band stops."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, fields=dict(TXF, **PA), **SHIFT)
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 3 and "band stopped: " + hf.NO_TICK_ROW in p.stdout, p.stdout


def test_a_line_from_before_hz_counts_at_the_band_default():
    """A line with no hz (from before --hz; no column records its dial) is at the runner's default for its band and
    mode, never an unknown frequency."""
    r = rec(band="40m", mode="cw", hz="")
    assert hf.line_hz(r) == str(hf.HZ["40m"][0])
    assert hf.line_hz(dict(r, mode="fm")) == str(hf.HZ["40m"][1])
    assert hf.line_hz(dict(r, hz="7012345")) == "7012345"


def test_clear_stop_and_correct_need_key_by_owner_typed(rig):
    """Waits on the owner's word: --clear-stop and --correct refuse unless --key-by owner is on that command."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2)
    for fix in (("--clear-stop",), ("--correct", "owner-swr", "1.1")):
        for by in ((), ("--key-by", "coordinator")):
            q = hf_run(rig, "160m", "cw", elf, *fix, *by, "--owner-watching", "--reason", "x")
            assert q.returncode == 2 and "only with --key-by owner typed" in q.stdout, q.stdout


def test_no_band_starts_until_the_pa_reads_45_c_or_less(rig):
    """Waits on the owner's word: one fixed PA rest, 45 C or less (15 C under the 60 C stop), before a band's first row
    too: 46 C rests, 45 C keys."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    rig.env.update(PMR171_HF_REST_MAX_S="0")
    rig.mem["bytes"]["0x240246b8"] = 46
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "rest: PA 46 C, the rest is 45 C or less" in q.stdout, q.stdout
    rig.mem["bytes"]["0x240246b8"] = 45
    rig.memf.with_name(rig.memf.name + ".persist").unlink(missing_ok=True)
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 0 and "PA 45 C, at or under 45 C" in q.stdout, q.stdout


def test_a_mid_ladder_row_at_50_c_with_no_pa_stop_goes_on(rig):
    """Q116: the 45 C rest is for a band's first row and the first row after a PA stop; a later row at 50 C goes on."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    rig.env.update(PMR171_HF_REST_MAX_S="0")
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    ans = dict(owner_w="5", owner_swr="1.2", volts_before="13.2", volts_keyed="13", fwd_w="5.000", keyups="1",
               pa_key_c="30", unkey_t="1")
    hf.save(path, [rec(band="160m", mode="cw", block="Bn.1", step="1", hz="1825000", **ans)])
    rig.mem["bytes"]["0x240246b8"] = 50
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert "PA 50 C, mid-ladder, no PA stop" in q.stdout and "still resting" not in q.stdout, q.stdout
    assert "keyed: key-up 1" in q.stdout, q.stdout


def test_a_cleared_pa_stop_keeps_its_45_c_rest(rig):
    """Review of #197 at ed5227ef, point 1: --clear-stop ends a PA stop's band stop, never its rest: the next row waits
    until the PA reads 45 C or less, live, and that read ends the hold."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, **SHIFT)
    rig.env.update(PMR171_HF_REST_MAX_S="0")
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    ans = dict(owner_w="5", owner_swr="1.2", volts_before="13.2", volts_keyed="13", fwd_w="5.000", keyups="1",
               pa_key_c="30", unkey_t="1")
    hf.save(path, [rec(band="160m", mode="cw", block="Bn.1", step="1", hz="1825000", **ans)])
    held = os.path.join(os.path.dirname(os.path.dirname(path)), "0" * 16, "hf-40m.csv")
    hf.save(held, [rec(band="40m", mode="cw", block="Bn.4 ladder", step="16", pa_key_c="30", pa_peak_c="62",
                       stop="PA peak 62 C, 60 C or more")])
    q = hf_run(rig, "40m", "cw", elf, "--clear-stop", "--key-by", "owner", "--owner-watching", "--reason", "read")
    assert q.returncode == 0 and "cleared: 40m CW step 16" in q.stdout, q.stdout
    assert hf.load(held)[0]["stop"] == "" and hf.pa_holds(hf.load(held)[0])
    rig.mem["bytes"]["0x240246b8"] = 50
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 2 and "40m's PA stop holds every band until the PA reads 45 C or less" in q.stdout, q.stdout
    rig.mem["bytes"]["0x240246b8"] = 45
    rig.memf.with_name(rig.memf.name + ".persist").unlink(missing_ok=True)
    q = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert q.returncode == 0 and "40m's PA stop no longer holds every band: PA 45 C" in q.stdout, q.stdout
    assert "PA 45 C, at or under the 45 C rest" in hf.load(held)[0]["hold_end"]


def printed(rig, elf, q):
    """The one command a refusal prints, with ELF and TEXT filled in."""
    m = re.findall(r"run\.py tx-row hf (\S+ \S+ ELF [^;\n]*?--reason TEXT)", q.stdout)
    assert q.returncode == 2 and len(m) == 1, q.stdout
    return [elf if x == "ELF" else "x" if x == "TEXT" else x for x in m[0].split()]


def test_the_printed_clear_and_new_ladder_commands_run_as_printed(rig):
    """Review of #197 at ed5227ef, points 4 and 2: the new-ladder text and the CLEAR text carry --key-by owner, so they
    run as printed; a new ladder's first row takes the 45 C rest, as a band's first row does."""
    elf = hf_rig(rig, step=1, hz=7012345, mode=2)
    rig.env.update(PMR171_HF_REST_MAX_S="0")
    p = hf_run(rig, "40m", "cw", elf, "--dry-run", "--hz", "7012345", "--owner-watching")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    ans = dict(owner_w="5", owner_swr="1.2", volts_before="13.2", volts_keyed="13", fwd_w="5.000", keyups="1",
               unkey_t="1")
    hf.save(path, [rec(band="40m", mode="cw", block="Bn.1", step="1", hz="7012345", **ans)])
    cmd = printed(rig, elf, hf_run(rig, "40m", "cw", elf, "--dry-run", "--hz", "7030000", "--owner-watching"))
    q = hf_run(rig, *cmd)
    assert q.returncode == 0 and "new ladder: 40m CW step 1" in q.stdout, q.stdout
    rig.mem["bytes"]["0x240246b8"] = 50
    q = hf_run(rig, "40m", "cw", elf, "--hz", "7030000", "--owner-watching")
    assert q.returncode == 2 and "rest: PA 50 C, the rest is 45 C or less" in q.stdout, q.stdout
    hf.save(path, [rec(band="40m", mode="cw", block="Bn.1", step="1", hz="7030000", stop="the owner said stop", **ans)])
    cmd = printed(rig, elf, hf_run(rig, "40m", "cw", elf, "--dry-run", "--hz", "7030000", "--owner-watching"))
    q = hf_run(rig, *cmd)
    assert q.returncode == 0 and "cleared: 40m CW step 1" in q.stdout, q.stdout


def test_dry_run_clear_stop_and_correct_write_nothing(rig):
    """Review of #197 at ed5227ef, point 7: --dry-run with --clear-stop or --correct says what it would do, writes nothing."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    path = re.search(r"records: (\S+)", p.stdout).group(1)
    ans = dict(owner_w="1", owner_swr="1.2", volts_before="13.2", volts_keyed="13", fwd_w="1.000", keyups="1")
    hf.save(path, [rec(band="160m", mode="cw", block="Bn.1", step="1", hz="1825000", stop="the owner said stop", **ans)])
    before = open(path).read()
    for fix in (("--clear-stop",), ("--correct", "owner-swr", "1.1")):
        q = hf_run(rig, "160m", "cw", elf, *fix, "--dry-run", "--key-by", "owner", "--owner-watching", "--reason", "x")
        assert q.returncode == 0 and "dry run: nothing written" in q.stdout, q.stdout
        assert open(path).read() == before


def test_an_unread_uptime_after_a_row_from_count_1_stops_the_band(rig):
    """Review of #197 at ed5227ef, point 5: with no uptime read, a reset and new key-ups after it can give the count the
    row expects from any count before it, not only 0: the band stops."""
    elf = hf_rig(rig, step=1, hz=1825000, mode=2, fields=dict(TXF, **PA), count=(1, 1, 1, 2, 2, 2, 2, 2, 2),
                 flags=SHIFT["flags"])
    p = hf_run(rig, "160m", "cw", elf, "--key-by", "coordinator", "--owner-ok")
    assert p.returncode == 3 and "band stopped: " + hf.NO_TICK_ROW in p.stdout, p.stdout

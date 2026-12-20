"""tx-row hf (tools/swd/hfrows.py): the HF rows' sequence, dial guard, who keys and stop rules; the keyed path and the
dry run through run.py with the stand-in openocd and gdb of test_run.py. Never a radio."""

import argparse
import csv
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
    (dict(swr="1.50", swr_valid="yes"), None, "up 0.3 or more on 1.20"),
    (dict(result="failed"), None, "a check of the row failed"),
])
def test_keyup_stop_rules(kw, prev, why):
    assert any(why in s for s in hf.keyup_stops(rec(**kw), prev, 1.20)), hf.keyup_stops(rec(**kw), prev, 1.20)


def test_keyup_without_a_stop():
    assert hf.keyup_stops(rec(flags="9", pa_peak_c="34"), rec(pa_key_c="30", pa_peak_c="32"), 1.20) == []
    assert hf.keyup_stops(rec(swr="1.49", swr_valid="yes"), None, 1.20) == []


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
    """tx_rig's image with the names #36 and #191 add (hfrows.IMAGE_NEEDS)."""
    elf = tx_rig(rig, **kw)
    with open(elf, "ab") as f:
        f.write(b"\0txc_fmpl_held\0txc_tune_keyup.lto_priv.0\0")
    return elf


# the rest rule reads the record once before tx-row's own reads: the stand-in's key-up comes one session later
SHIFT = dict(count=(0, 0, 0, 1, 1, 1, 1, 1, 1), flags=(0, 0, 0, 1, 1, 0, 0, 0, 0))


def hf_run(rig, *a):
    return rig.run("tx-row", "hf", *a, "--rows-dir", str(rig.tmp / "rows"), "--antenna", "the owner's antenna")


def test_dry_run_one_band_end_to_end(rig):
    elf = hf_rig(rig, step=1, hz=1825000, mode=2)
    p = hf_run(rig, "160m", "cw", elf, "--dry-run")
    assert p.returncode == 0, p.stdout
    for part in ("dry run, nothing sent: 160m CW at 1825000 Hz; sequence: Bn.1 step 1; Bn.3 gate steps 1 and 5; "
                 "Bn.4 ladder 1, 5, 10, 11", "next: Bn.1 step 1; the coordinator alone: step 1 only",
                 "fields: step 0x2400940c/1", "pa_c not found", "who keys: allowed for Bn.1 step 1"):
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
    elf = hf_rig(rig, step=1, hz=7030000, mode=2)
    p = hf_run(rig, "40m", "cw", elf, "--dry-run")
    assert p.returncode == 0 and "pa_c not found, pa_ok not found" in p.stdout, p.stdout
    rig.env.update(STANDIN_GDB=json.dumps(dict({k: list(v) for k, v in TXF.items()}, **pa)),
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
    q = hf_run(rig, "160m", "cw", elf, "--owner-swr", "not-readable", *ans)
    assert q.returncode == 2 and "only at step 1" in q.stdout, q.stdout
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
    elf = hf_rig(rig, step=1, hz=7012345, mode=2, **SHIFT)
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
    elf = hf_rig(rig, step=1, hz=hf.HZ[band][0], mode=5)
    why = "refused: %s FM: CW rows only on 60 m and 30 m; an FM carrier row there waits on the owner's word" % band
    for extra in (["--dry-run"], ["--key-by", "owner", "--owner-watching"]):
        p = hf_run(rig, band, "fm", elf, *extra)
        assert p.returncode == 2 and lines(p) == [why], p.stdout
    assert rig.calls() == []
    c = hf_run(rig, band, "cw", elf, "--gate-step", "5", "--owner-watching", "--dry-run")
    assert c.returncode == 0 and "dry run, nothing sent: %s CW at %d Hz" % (band, hf.HZ[band][0]) in c.stdout, c.stdout

"""Host tests for tools/spurs.py: python3 -I tools/test-spurs.py (the merge check runs every tools/test-*.py)"""
import csv
import importlib.util
import io
import itertools
import os
import random
import sys

import pytest

_spec = importlib.util.spec_from_file_location("spurs", os.path.join(os.path.dirname(__file__), "spurs.py"))
S = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(S)

PLAN = S.load_plan()
MHZ = 1000000


def run(*args):
    out = io.StringIO()
    assert S.main([str(a) for a in args], out) == 0
    return out.getvalue()


def rows(*args):
    return list(csv.DictReader(io.StringIO(run(*args, "--csv"))))


def kinds(lines):
    return {x.kind: x.hz for x in lines if x.kind not in ("mix", "clock")}


@pytest.mark.parametrize("key", sorted(S.COPIED))
def test_every_value_is_read_from_the_code_and_the_copy_agrees(key):
    assert PLAN["source"][key].startswith("read from "), key
    assert PLAN[key] == S.COPIED[key][2]


def test_without_the_sources_the_copies_are_used(tmp_path):
    plan = S.load_plan(str(tmp_path))
    assert all(plan[k] == v[2] and plan["source"][k].startswith("copied") for k, v in S.COPIED.items())


def test_a_changed_source_changes_the_plan(tmp_path):
    f = tmp_path / "firmware/txcarrier/txcarrier.h"
    f.parent.mkdir(parents=True)
    f.write_text("#define TXC_FM_HI_HZ       17000000u\n")
    plan = S.load_plan(str(tmp_path))
    assert plan["fm_direct_from"] == 17 * MHZ
    assert S.path_for(plan, 21 * MHZ, "fm2.5") == "direct"


def test_the_if_is_the_public_nominal():
    assert PLAN["if"] == 49950000 and "nominal" in PLAN["source"]["if"]


@pytest.mark.parametrize("dial,mode,path", [
    (28500000, "cw", "if"), (28500000, "usb", "if"), (28500000, "fm5", "if"), (28500000, "fm2.5", "direct"),
    (28000000, "fm2.5", "direct"), (27999999, "fm2.5", "if"), (50313000, "fm2.5", "direct"),
    (145000000, "fm2.5", "direct"), (433000000, "fm2.5", "direct"), (145000000, "fm5", "if")])
def test_the_path_is_the_firmwares(dial, mode, path):
    assert S.path_for(PLAN, dial, mode) == path


@pytest.mark.parametrize("dial,edge", [(1840000, 2700000), (7100000, 8000000), (14200000, 15000000),
                                       (28500000, 30000000), (30000000, 70000000), (50313000, 70000000),
                                       (107999999, 108000000), (108000000, None), (433000000, None)])
def test_the_low_pass_is_the_first_edge_above_the_dial(dial, edge):
    assert S.lowpass_edge(PLAN, dial) == edge


def test_low_pass_column():
    assert [S.passes(30 * MHZ, f * MHZ) for f in (14, 30, 31)] == ["yes", "yes", "no"]
    assert S.passes(None, 14 * MHZ) == "not known"


def test_marked_lines_in_cw():
    k = kinds(S.products(PLAN, 28500000, "cw"))
    assert k["carrier"] == 28500000 and k["half"] == 14250000 and k["one and a half"] == 42750000
    assert [k["harmonic %d" % n] for n in range(2, 8)] == [n * 28500000 for n in range(2, 8)]
    assert k["image"] == 28500000 + 2 * 49950000
    assert k["LO leak"] == 78450000 and k["IF leak"] == 49950000
    assert k["carrier leak"] == 28512000 and k["I/Q mirror"] == 28524000
    assert "other sideband" not in k


@pytest.mark.parametrize("mode,side", [("usb", 1), ("lsb", -1)])
def test_marked_lines_on_a_sideband(mode, side):
    k = kinds(S.products(PLAN, 14200000, mode, tone=1500))
    assert k["carrier"] == 14200000 + side * 1500 and k["other sideband"] == 14200000 - side * 1500
    assert k["carrier leak"] == 14212000 and k["I/Q mirror"] == 14224000 - side * 1500
    assert k["harmonic 2"] == 2 * k["carrier"]


def test_direct_path_has_no_if():
    lines = S.products(PLAN, 145000000, "fm2.5")
    assert not any(w in x.name for x in lines for w in ("LO", "IF", "CLK2"))
    k = kinds(lines)
    assert k["carrier"] == 145000000 and k["harmonic 3"] == 435000000 and k["half"] == 72500000
    assert "image" not in k and "carrier leak" not in k


@pytest.mark.parametrize("order", [1, 3, 5])
@pytest.mark.parametrize("dial", [7100000, 28500000])
def test_products_are_all_there_and_no_others(order, dial):
    lo, i, c = dial + 49950000, 49950000, 4 * 49938000
    best = {}
    r = range(-order, order + 1)
    for m, n, k, ref, d in itertools.product(r, r, r, r, (1, 2, 4)):
        size = abs(m) + abs(n) + abs(k) + abs(ref)
        hz = m * lo + n * i + k * c // d + ref * 26000000
        if 1 <= size <= order and hz > 0:
            best[hz] = min(size, best.get(hz, 99))
    got = {}
    for x in S.products(PLAN, dial, "cw", order):
        if x.mixed:
            got[x.hz] = min(x.order, got.get(x.hz, 99))
    assert got == best


@pytest.mark.parametrize("mode", ["cw", "usb", "lsb", "fm2.5"])
def test_the_name_adds_up_to_the_frequency(mode):
    s = S.signals(PLAN, 28500000, mode, S.path_for(PLAN, 28500000, mode), 1000)
    value = {"LO": s.get("lo"), "IF": s.get("if"), "26 MHz": 26000000, "22 MHz": 22000000, "dial": 28500000,
             "CLK2": s.get("clk2"), "CLK2/2": s.get("clk2", 0) / 2, "CLK2/4": s.get("clk2", 0) / 4}
    seen = 0
    for x in S.products(PLAN, 28500000, mode):
        if not x.mixed:
            continue
        total, sign, size = 0, 1, 0
        for word in x.name.replace(" + ", "|+|").replace(" - ", "|-|").split("|"):
            if word in "+-":
                sign = 1 if word == "+" else -1
                continue
            if word.startswith("-"):
                sign, word = -1, word[1:]
            count, _, what = word.rpartition(" x ")
            total += sign * int(count or 1) * value[what]
            size += int(count or 1)
        assert (total, size) == (x.hz, x.order), x.name
        seen += 1
    assert seen > 100


@pytest.mark.parametrize("mode", ["cw", "usb", "fm2.5"])
def test_moves_is_what_a_new_dial_does(mode):
    before = {x.name: x for x in S.products(PLAN, 28500000, mode)}
    after = {x.name: x for x in S.products(PLAN, 28500100, mode)}
    assert before.keys() == after.keys()
    for name, x in before.items():
        assert after[name].hz - x.hz == 100 * x.factor, name
        assert x.moves.split()[0] == ("stays" if x.factor == 0 else "with" if x.factor > 0 else "against")


def test_lines_closer_than_the_rbw_share_a_row():
    line = lambda hz, order=3, kind="mix": S.Line(hz, str(hz), order, 0, kind)
    got = S.join([line(20000), line(0), line(9999, 2), line(16000), line(40000), line(50000)], 10000)
    assert [sorted(x.hz for x in row) for row in got] == [[0, 9999, 16000, 20000], [40000], [50000]]
    assert got[0][0].hz == 9999
    got = S.join([line(0, 1), line(1, 2, "half"), line(2, 5, "carrier")], 10)
    assert [x.hz for x in got[0]] == [2, 1, 0]


def test_the_carrier_leads_its_row_on_a_sideband():
    row, = [r for r in rows(14.2, "--mode", "usb", "--rbw", 30000) if r["kind"] == "carrier"]
    assert row["freq_mhz"] == "14.2010" and "other sideband" in row["also"] and "I/Q mirror" in row["also"]


def test_windows_hold_every_line_with_the_fewest_sweeps():
    rng = random.Random(1)
    for _ in range(200):
        freqs = sorted(rng.sample(range(1, 100), rng.randint(1, 9)))
        got = S.windows(freqs, 20, 2)
        assert all(w <= 20 for _, w in got)
        assert all(any(abs(f - c) <= w / 2 - 2 for c, w in got) for f in freqs)
        best = next(n for n in range(1, 10) for starts in itertools.combinations(freqs, n)
                    if all(any(a <= f <= a + 16 for a in starts) for f in freqs))
        assert len(got) == best


def test_sweeps_cover_the_list():
    got = rows(28.5, 28.6, 7.1, "--sweeps")
    assert [k for k, _ in itertools.groupby(r["band"] for r in got)] == ["10m", "40m"]
    for band, dials in (("10m", (28500000, 28600000)), ("40m", (7100000,))):
        mine = [(float(r["centre_mhz"]), float(r["span_mhz"])) for r in got if r["band"] == band]
        assert all(span <= 24 for _, span in mine)
        for dial in dials:
            for x in S.in_span(S.products(PLAN, dial), MHZ, 1000 * MHZ):
                assert any(abs(x.hz / 1e6 - c) < w / 2 for c, w in mine), x.name


def test_sweeps_with_no_dial_name_every_band():
    assert {r["band"] for r in rows("--sweeps", "--max-span", 100)} == {b[0] for b in PLAN["bands"]}


@pytest.mark.parametrize("dial,lines", [
    (28.5, "14.250,13.990,14.490,14.860,17.090,17.140,19.000,19.010,21.300"),
    (28.6, "14.300,16.210,15.120,16.110"), (7.1, "1.0,1.1,1.2,1.3"), (14.2, "1.030")])
@pytest.mark.parametrize("mode", ["cw", "usb", "fm5", "fm2.5"])
def test_the_found_lines_have_no_product_up_to_order_5(dial, lines, mode):
    got = rows(dial, "--mode", mode, "--match", lines)
    assert len(got) == lines.count(",") + 1
    # one exception: 14.000 MHz on the direct path, at the very edge of the RBW from 13.990
    assert [r["measured_mhz"] for r in got if r["products"]] == \
        (["13.9900"] if (dial, mode) == (28.5, "fm2.5") else [])
    # USB's half is 500 Hz up, still inside the RBW
    assert [r["measured_mhz"] for r in got if "half" in r["marked"]] == \
        {28.5: ["14.2500"], 28.6: ["14.3000"]}.get(dial, [])


def test_match_names_a_product_that_is_there():
    text = run(28.5, "--match", "26.005,14.25")
    assert "clock (26 MHz), order 1, -5.0 kHz, stays" in text
    assert "half (carrier / 2); no product up to order 5" in text and "1 of 2 lines" in text


def test_chance_by_counting_places():
    lines = [S.Line(hz, "x", 3, 0, "mix") for hz in (7 * MHZ, 7 * MHZ + 5000, 9 * MHZ)]
    count, share = S.chance(lines, 8 * MHZ, 10000)
    assert count == pytest.approx(3 * 20000 / 1e7) and share == pytest.approx((25000 + 20000) / 1e7)
    assert S.chance(lines, MHZ, 10000)[0] == 0
    assert S.chance([S.Line(MHZ, "x", 1, 0, "half", False)], MHZ, 10000) == (0, 0)


def test_table_and_csv_hold_the_same_rows():
    table = run(28.5, "--span", 8, 32).splitlines()
    data = rows(28.5, "--span", 8, 32)
    assert table[0].startswith("28.5000 MHz cw, if path: LO 78.4500, IF 49.9500, CLK2 199.7520")
    assert [t.split()[0] for t in table[2:-1]] == [r["freq_mhz"] for r in data]
    leak, = [r for r in data if r["kind"] == "carrier leak"]
    assert leak["offset_mhz"] == "+0.0120" and leak["lowpass"] == "yes" and leak["moves"] == "with"


@pytest.mark.parametrize("args", [[], ["0"], ["nan"], ["28.5", "--span", "30", "8"], ["28.5", "--order", "0"],
                                  ["28.5", "--match", "x"], ["28.5", "--rbw", "0"], ["28.5", "--mode", "am"],
                                  ["28.5", "--sweeps", "--match", "14"], ["--sweeps", "--max-span", "0.01"]])
def test_bad_input_is_refused(args):
    with pytest.raises(SystemExit) as e:
        S.main(args)
    assert e.value.code == 2


if __name__ == "__main__":
    sys.exit(pytest.main(["-q", "-p", "no:cacheprovider", os.path.abspath(__file__)]))

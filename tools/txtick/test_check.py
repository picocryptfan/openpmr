"""Tests of tools/txtick/check.py on copies of the three real files, each edited one way.
Run: "$OPENPMR_VENV"/bin/python -I -m pytest -q tools/txtick"""
import importlib.util
import os
import re
import shutil

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
_spec = importlib.util.spec_from_file_location("txtick_check", os.path.join(HERE, "check.py"))
C = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(C)

TICK = "const char *txt = Pmr171TxProtect_Tick(ms);"
CALL = "UiDriver_TaskHandler_MainTasks();"
DEF = "void UiDriver_TaskHandler_MainTasks()"
GLUE_DEF = "const char *Pmr171TxProtect_Tick(uint32_t ms)"


def tree(tmp_path, *edits):
    for f in (C.ENTRY, C.MAIN, C.UI, C.GLUE):
        (tmp_path / os.path.dirname(f)).mkdir(parents=True, exist_ok=True)
        shutil.copy(os.path.join(ROOT, f), tmp_path / f)
    for f, old, new in edits:
        p = tmp_path / f
        s = p.read_text(encoding="latin-1")
        assert s.count(old) == 1, old
        p.write_text(s.replace(old, new), encoding="latin-1")
    return str(tmp_path)


def test_the_real_tree_passes():
    ok, msg = C.check(ROOT)
    assert ok, msg


def test_an_unchanged_copy_passes(tmp_path):
    assert C.check(tree(tmp_path))[0]


def test_a_known_true_condition_passes(tmp_path):
    t = tree(tmp_path, (C.UI, TICK, "\n#if defined(PMR171_CAT) && !defined(PMR171_RX_ONLY)\n" + TICK + "\n#endif\n"))
    assert C.check(t)[0]


@pytest.mark.parametrize("new", [
    "const char *txt = NULL;",                                   # the call removed
    "// " + TICK,                                                # commented out
    "/* " + TICK + " */",                                        # in a block comment
    'const char *txt = "Pmr171TxProtect_Tick(ms)";',            # only in a string
    "\n#if 0\n" + TICK + "\n#endif\n",                           # compiled out
    "\n#ifndef PMR171_BOARD\n" + TICK + "\n#endif\n",            # not in the PMR-171 image
    "\n#ifdef PMR171_RX_ONLY\n" + TICK + "\n#endif\n",           # only in the receive-only image
    "\n#ifdef USE_SOMETHING_ELSE\n" + TICK + "\n#endif\n",       # a condition the check can't settle
    "\n#if defined(PMR171_BOARD) && X > 2\n" + TICK + "\n#endif\n",
])
def test_the_tick_call_taken_out_fails(tmp_path, new):
    assert not C.check(tree(tmp_path, (C.UI, TICK, new)))[0]


def test_the_tick_moved_to_another_function_fails(tmp_path):
    t = tree(tmp_path, (C.UI, TICK, "const char *txt = NULL;"))
    with open(os.path.join(t, C.UI), "a", encoding="latin-1") as f:
        f.write("\nvoid Elsewhere(uint32_t ms)\n{\n    " + TICK + "\n}\n")
    assert not C.check(t)[0]


def test_an_early_return_fails(tmp_path):
    t = tree(tmp_path)
    p = os.path.join(t, C.UI)
    s = open(p, encoding="latin-1").read()
    s, n = re.subn(r"(void UiDriver_TaskHandler_MainTasks\(\)\s*\{)", r"\1 return;", s)
    assert n == 1
    open(p, "w", encoding="latin-1").write(s)
    assert not C.check(t)[0]
    t2 = tree(tmp_path / "b", (C.UI, TICK, "return;\n" + TICK))
    assert not C.check(t2)[0]      # a return nested in the 10 ms block, right before the call, skips it too


@pytest.mark.parametrize("old, new", [
    (TICK, "return;\n" + TICK),                                                    # in the 10 ms block
    (TICK, "if (ts.txrx_mode == TRX_MODE_TX) { return; }\n" + TICK),               # in an if inside it
    ("Pmr171TxPolicy_Tick();", "Pmr171TxPolicy_Tick(); if (ts.txrx_mode) { return; }"),   # in a closed block before it
])
def test_a_nested_return_before_the_tick_fails(tmp_path, old, new):
    ok, msg = C.check(tree(tmp_path, (C.UI, old, new)))
    assert not ok and "a return in UiDriver_TaskHandler_MainTasks" in msg, msg


def test_a_return_after_the_tick_passes(tmp_path):
    t = tree(tmp_path, (C.UI, "UiDriver_ShowTrip(why);", "UiDriver_ShowTrip(why); return;"))
    ok, msg = C.check(t)
    assert ok, msg


def test_a_second_definition_fails(tmp_path):
    t = tree(tmp_path)
    with open(os.path.join(t, C.UI), "a", encoding="latin-1") as f:
        f.write("\nvoid UiDriver_TaskHandler_MainTasks()\n{\n}\n")
    assert not C.check(t)[0]


@pytest.mark.parametrize("new", [
    ";",                                        # not called
    "if (ts.txrx_mode) " + CALL,                # under an if
    "{ if (ts.txrx_mode) { " + CALL + " } }",   # in a nested block
    "// " + CALL,
    "\n#ifdef USE_SOMETHING_ELSE\n" + CALL + "\n#endif\n",
])
def test_the_main_loop_call_taken_out_fails(tmp_path, new):
    assert not C.check(tree(tmp_path, (C.MAIN, CALL, new)))[0]


@pytest.mark.parametrize("new", ["", "if (0) mchfMain();", "// mchfMain();"])
def test_the_entry_call_taken_out_fails(tmp_path, new):
    assert not C.check(tree(tmp_path, (C.ENTRY, "mchfMain();", new)))[0]


def test_the_tick_definition_gone_fails(tmp_path):
    t = tree(tmp_path, (C.GLUE, GLUE_DEF, "const char *Pmr171TxProtect_TickOld(uint32_t ms)"))
    assert not C.check(t)[0]


def test_a_missing_file_fails(tmp_path):
    assert not C.check(str(tmp_path))[0]


@pytest.mark.parametrize("expr,want", [
    ("defined(PMR171_BOARD)", True), ("!defined(PMR171_BOARD)", False), ("defined PMR171_CAT", True),
    ("defined(PMR171_RX_ONLY)", False), ("0", False), ("1", True), ("defined(USE_X)", None),
    ("!defined(USE_X) || defined(PMR171_BOARD)", True), ("defined(USE_X) && defined(PMR171_RX_ONLY)", False),
    ("defined(USE_X) && defined(PMR171_BOARD)", None), ("X > 2", None), ("(defined(PMR171_CAT))", True),
])
def test_evaluate(expr, want):
    assert C.evaluate(expr) is want


@pytest.mark.parametrize("old, new", [
    (TICK, "if (0) { " + TICK + " }"),                                             # an if (0) block around the call
    (TICK, "const char *txt = NULL; if (0) txt = Pmr171TxProtect_Tick(ms);"),       # an if (0) with no braces
    (TICK, "while (0) { " + TICK + " }"),                                          # a loop that never runs
    (TICK, "if (ts.txrx_mode) { } else { " + TICK + " }"),                         # an else around the call
    ("if (ms - prot_ms >= 10u)", "if (ms - prot_ms >= 10u && 0)"),                 # a changed enclosing condition
    ("if (ms - prot_ms >= 10u)", "if (ms - prot_ms >= 1000000u)"),
])
def test_a_changed_block_around_the_tick_fails(tmp_path, old, new):
    ok, msg = C.check(tree(tmp_path, (C.UI, old, new)))
    assert not ok and "blocks around" in msg, msg


def test_a_comment_or_spacing_in_a_header_passes(tmp_path):
    t = tree(tmp_path, (C.UI, "if (ms - prot_ms >= 10u)", "if ( ms -  prot_ms >= 10u /* every 10 ms */ )"))
    ok, msg = C.check(t)
    assert ok, msg


def test_an_else_takes_in_its_if():
    p = "{ if (a) { x(); } else { t(); } }"
    assert C.around(p, 0, p.index("t()")) == ("if(a){...}else", "t();")
    p = "{ if (a) x(); else { t(); } }"
    assert C.around(p, 0, p.index("t()")) == ("if(a)x();else", "t();")


TRIP_LAST = "pmr171_txpr_trip_last = (uint8_t)out.tripped;"
TRIP_COUNT = "pmr171_txpr_trip_count++;"


@pytest.mark.parametrize("old", [TRIP_LAST, TRIP_COUNT])
def test_a_trip_store_taken_out_fails(tmp_path, old):
    ok, msg = C.check(tree(tmp_path, (C.GLUE, old, "")))
    assert not ok and "0 stores" in msg, msg


@pytest.mark.parametrize("old,new", [
    (TRIP_COUNT, "if (out.tripped == TXPR_WATT_HIGH) " + TRIP_COUNT),             # counted for one reason only
    (TRIP_LAST, "{ " + TRIP_LAST + " }"),                                          # a block of its own
    (TRIP_COUNT, TRIP_COUNT + " " + TRIP_COUNT),                                   # counted twice
    ("if (out.tripped != TXPR_OK)\n    {\n        Pmr171Meters_TxLastTrip",
     "if (out.tripped == TXPR_WATT_HIGH)\n    {\n        Pmr171Meters_TxLastTrip"),   # a changed enclosing condition
])
def test_a_changed_trip_store_fails(tmp_path, old, new):
    ok, msg = C.check(tree(tmp_path, (C.GLUE, old, new)))
    assert not ok and ("changed or moved" in msg or "2 stores" in msg), msg


def test_a_trip_store_under_an_unknown_condition_fails(tmp_path):
    ok, msg = C.check(tree(tmp_path, (C.GLUE, TRIP_COUNT, "\n#ifdef USE_SOMETHING_ELSE\n" + TRIP_COUNT + "\n#endif\n")))
    assert not ok, msg


def test_a_return_before_the_trip_stores_fails(tmp_path):
    ok, msg = C.check(tree(tmp_path, (C.GLUE, "    if (out.unkey)\n", "    return NULL;\n    if (out.unkey)\n")))
    assert not ok and "return" in msg, msg

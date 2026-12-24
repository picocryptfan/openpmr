"""Tests for tools/swd/tunecompare.py against a made-up radio: no values from any radio, no openocd."""
import importlib.util
import os
import re
from pathlib import Path
from types import SimpleNamespace

import pytest

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("tunecompare", os.environ.get("TUNECOMPARE", HERE / "tunecompare.py"))
tc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tc)

F = {k: (0x20001000 + 0x10 * i, 4 if k in ("relays", "dial", "saves") else 2 if k in ("reads", "swr", "best", "byp")
         else 1) for i, k in enumerate(tc.FIELDS)}
ADDR = {v[0]: k for k, v in F.items()}
IDLE = dict(search=0, cfg_search=0, state=0, reads=0, result=0, relays=0, swr=0xFFFF, best=0xFFFF, byp=0xFFFF,
            txrx=0, dial=7100000, step=24, saves=5)


class Clock:
    t = 0.0

    def monotonic(self):
        return self.t

    def sleep(self, d):
        self.t += d


class Radio:
    """Memory by field name; each "poll" session takes the next step of `polls`, each "autosave" one of `saves`."""

    def __init__(self, polls=(), saves=(), takes=True, fail_write=None):
        self.mem, self.polls, self.saves = dict(IDLE), list(polls), list(saves)
        self.takes, self.fail_write, self.writes = takes, fail_write, []

    def session(self, title, cmds):
        if title == "poll" and self.polls:
            self.mem.update(self.polls.pop(0))
        if title == "autosave" and self.saves:
            self.mem.update(self.saves.pop(0))
        out = []
        for c in cmds:
            m = re.fullmatch(r"mwb 0x([0-9a-f]{8}) 0x([0-9a-f]{2})", c)
            if m:
                v = int(m.group(2), 16)
                if self.fail_write is not None and v == self.fail_write and self.writes:
                    raise tc.run.RunError("openocd failed: made up")
                self.writes.append(v)
                self.mem["search"] = v
                if self.takes:
                    self.mem["cfg_search"] = v
                continue
            m = re.fullmatch(r"mdb 0x([0-9a-f]{8}) (\d+)", c)
            if m:
                a = int(m.group(1), 16)
                k = ADDR[a]
                v = self.mem.get(k)
                n = int(m.group(2))
                out.append((a, 1, [(v >> 8 * i) & 0xFF for i in range(n)]))
        return out


@pytest.fixture
def mk(tmp_path, monkeypatch):
    monkeypatch.setattr(tc, "time", Clock())
    monkeypatch.setattr(tc, "relays_on", lambda elf: True)
    monkeypatch.setattr(tc, "resolve", lambda elf, d: dict(F))

    def make(radio):
        row = tc.Row.__new__(tc.Row)
        row.a = SimpleNamespace(wait=120, antenna="made-up load", elf="x.elf", rows_dir=str(tmp_path))
        row.lines, row.summary, row.fails, row.band = [], [], [], "7100000 Hz (40 m)"
        row.path = str(tmp_path / "row.txt")
        row.session = radio.session
        return row
    return make


TUNE = [{}, dict(state=2, reads=3), dict(state=1, reads=12, result=1, swr=250, best=130, byp=300)]


@pytest.mark.parametrize("top,level,text", [(30, 24, "6"), (30, 29, "1"), (25, 24, "1"),
                                            (None, 24, "not known (level 24; why not)")])
def test_the_start_step_is_counted_from_the_images_top(monkeypatch, top, level, text):
    """review-364, low 11: 25 - level read step 6 as 1 and step 1 as -4 on a 30-step image."""
    monkeypatch.setattr(tc, "steps_top", lambda elf: (top, "why not"))
    assert tc.step_text("x.elf", level) == text


def test_2m_is_out_of_the_bands():
    assert all(hi <= 74000000 for lo, hi, n in tc.TX_BANDS)
    assert not [n for lo, hi, n in tc.TX_BANDS if lo <= 145000000 <= hi]


def test_core_not_taking_the_byte_stops_the_run(mk):
    with pytest.raises(tc.run.RunError, match="tn.cfg.search"):
        tc.set_search(mk(Radio(takes=False)), F, 1)


def test_a_ptt_is_not_a_tune(mk):
    r = Radio(polls=[{}, dict(txrx=1), dict(txrx=0)] + [{}] * 300)
    r.mem.update(reads=12, result=1, best=130)       # the previous tune's result
    row = mk(r)
    tc.one_tune(row, F, "stock")
    assert row.fails and "no tune started" in row.fails[0]
    assert not [l for l in row.lines if "readings" in l]


def test_a_tune_shorter_than_a_poll_is_caught_by_the_readings(mk):
    row = mk(Radio(polls=[{}, dict(state=1, reads=4, result=1, best=118)]))
    tc.one_tune(row, F, "stock")
    assert not row.fails
    assert [l for l in row.lines if "readings 4, time under one poll" in l]


def test_the_match_swr_is_shown_not_the_last_reading(mk):
    row = mk(Radio(polls=TUNE))
    tc.one_tune(row, F, "long")
    line = [l for l in row.lines if "readings 12" in l][0]
    assert "match SWR 1.30 (tn.best_swr)" in line and "bypass SWR 3.00 (tn.byp_swr)" in line
    assert "last reading 2.50" in line


def test_a_recall_is_reported_as_such(mk):
    row = mk(Radio(polls=[{}, dict(state=1, result=2, relays=0x30)] + TUNE[1:]))
    tc.one_tune(row, F, "stock")
    assert [l for l in row.lines if "a recall, not a tune" in l]
    assert not row.fails and [l for l in row.lines if "readings 12" in l]


def test_a_recall_alone_is_no_tune(mk):
    row = mk(Radio(polls=[{}, dict(state=1, result=2, relays=0x30)] + [{}] * 300))
    tc.one_tune(row, F, "stock")
    assert row.fails and "only a recall" in row.fails[0]


def row_polls(saves_in_row):
    first = TUNE[:2] + [dict(TUNE[2], saves=5 + saves_in_row)]
    return first + [{}, dict(state=2, reads=2), dict(state=1, reads=30, result=1, best=115)]


def test_no_save_during_the_row(mk):
    row = mk(Radio(polls=row_polls(0)))
    assert tc.do_row(row) == 0
    assert [l for l in row.lines if "no save during the row" in l]


def test_a_save_during_the_row_then_one_after_the_put_back(mk):
    r = Radio(polls=row_polls(1), saves=[{}, {}, dict(saves=7)])
    row = mk(r)
    assert tc.do_row(row) == 0
    assert r.writes == [0, 1, 0]
    assert [l for l in row.lines if "the store holds search byte 0" in l]


def test_a_save_during_the_row_and_none_after_fails(mk):
    row = mk(Radio(polls=row_polls(1)))
    assert tc.do_row(row) == 3
    assert "the store may hold the other search" in row.fails[-1]


def test_a_failed_put_back_is_said(mk):
    row = mk(Radio(polls=row_polls(0), fail_write=0))
    with pytest.raises(tc.run.RunError):
        tc.do_row(row)
    assert "put-back" in row.fails[-1]

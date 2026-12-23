"""run.py screen --usb, against a stand-in radio on a pseudo-terminal: the picture it writes, torn strips read again with a
cap, and what is refused. No USB device, serial port or probe is opened."""
import os
import re
import struct
import sys

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import screen_compare  # noqa: E402
from test_run import Rig, load_run  # noqa: E402
from test_usbpeek import Radio  # noqa: E402

RUN = load_run()
M, SC = RUN.load_usbscreen(), RUN.load_screen()
U = M.P.usbctl()
T = U.T
HERE = os.path.dirname(os.path.abspath(__file__))


def colour(x, y, n=0):
    return (x * 211 + y * 977 + n * 4099 + 1) & 0xFFFF


class Screen(Radio):
    """SCREEN_GET as the firmware answers it. errors: ERROR (code, detail) for the asks to come, None a real answer.
    cut: the ask at which the cable is pulled out, or, with silent, the radio stops answering. draws: {ask's number: row} a draw on that row's strip just before that ask, or a function of the number."""

    def __init__(self, rig, errors=(), draws=None, caps2=7, screen=True, twist=None, cut=None, silent=False, **kw):
        self.cut, self.silent = cut, silent
        self.errors, self.draws, self.screen, self.twist = list(errors), draws or {}, screen, twist
        self.asked, self.count = [], [0] * 30
        super().__init__(rig, b"", caps2=caps2, **kw)

    def answer(self, t, p):
        if t != M.SCREEN_GET or not self.screen:
            return super().answer(t, p)
        x, y, w, h = win = struct.unpack("<4H", p)
        k = len(self.asked)
        self.asked.append(win)
        if self.cut is not None and k >= self.cut:
            if not self.silent:
                os.close(self.master)
                self.master, self.stop = os.open(os.devnull, os.O_RDWR), True
            return None, b""
        row = self.draws(k) if callable(self.draws) else self.draws.get(k)
        if row is not None:
            self.count[row // 8] += 1
        e = self.errors.pop(0) if self.errors else None
        if e:
            return T.ERROR, bytes((e[0], t, 0, e[1]))
        assert w and h and x + w <= 320 and y + h <= 240 and h <= 8 and 10 + 2 * w * h <= self.most, win
        n = sum(self.count[s] for s in range(y // 8, (y + h - 1) // 8 + 1))
        px = [colour(i, j, self.count[j // 8]) for j in range(y, y + h) for i in range(x, x + w)]
        out = p + struct.pack("<H%dH" % len(px), n & 0xFFFF, *px)
        return M.SCREEN_DATA, self.twist(out) if self.twist else out


@pytest.fixture
def rig(tmp_path):
    return Rig(tmp_path)


@pytest.fixture
def radio(rig):
    made = []

    def make(**kw):
        made.append(Screen(rig, **kw))
        return made[-1]
    yield make
    for r in made:
        r.close()


def shot(rig, r, *args):
    """run.py's answer and the picture's rows, None when it wrote none"""
    out = rig.tmp / "u.png"
    p = rig.run("screen", "--usb", "--port", r.path, "--out", str(out), *args)
    assert not rig.calls(), "openocd was started"
    return p, screen_compare.read_png(str(out)) if out.exists() else None


def want(r, x=0, y=0, w=320, h=240):
    return w, h, [[M.rgb(colour(i, j, r.count[j // 8])) for i in range(x, x + w)] for j in range(y, y + h)]


def test_the_whole_screen(rig, radio):
    r = radio()
    p, png = shot(rig, r)
    assert p.returncode == 0 and png == want(r), p.stdout
    assert len(r.asked) == 180 and "NOT whole" not in p.stdout and "drawn on" not in p.stdout
    assert [t for t, _ in r.got][:1] + [t for t, _ in r.got][-1:] == [T.HELLO, T.BYE]
    assert {t for t, _ in r.got} <= {T.HELLO, M.SCREEN_GET, T.BYE, T.PONG}, "nothing but reads"
    assert any("wrote " in (rig.runs / n).read_text() for n in rig.records())


def test_it_compares_with_the_probes_file(rig, radio, capsys):
    p, png = shot(rig, radio(), "--region", "0,0,320,16")
    a = rig.tmp / "probe.png"                                # as the probe's read writes it, from the panel's 6 bits
    rows = []
    for j in range(16):
        bs = []
        for i in range(320):
            v = colour(i, j)
            r5, g6, b5 = v >> 11, v >> 5 & 63, v & 31
            for c in (r5 << 1 | r5 >> 4, g6, b5 << 1 | b5 >> 4):
                bs += [c >> k & 1 for k in range(5, -1, -1)] + [0, 0]
        rows += SC.pixels(bs, 0, 320, 1)
    a.write_bytes(SC.png_bytes(320, 16, rows))
    assert screen_compare.main([str(a), str(rig.tmp / "u.png"), "--tol", "0"]) == 0, capsys.readouterr().out


@pytest.mark.parametrize("x,y,w,h", [(0, 0, 1, 1), (319, 239, 1, 1), (7, 5, 300, 13), (0, 232, 320, 8), (100, 0, 1, 240),
                                     (3, 7, 317, 2)])
def test_regions(rig, radio, x, y, w, h):
    r = radio()
    p, png = shot(rig, r, "--region", "%d,%d,%d,%d" % (x, y, w, h))
    assert p.returncode == 0 and png == want(r, x, y, w, h), p.stdout


def test_a_smaller_answer(rig, radio):
    r = radio(most=256)
    p, png = shot(rig, r, "--region", "0,8,320,16")
    assert p.returncode == 0 and png == want(r, 0, 8, 320, 16) and all(w * h <= 123 for _, _, w, h in r.asked), p.stdout


def test_a_torn_strip_is_read_again(rig, radio):
    r = radio(draws={8: 9})                                  # the third ask of rows 8-15
    p, png = shot(rig, r, "--region", "0,0,320,24")
    assert p.returncode == 0 and png == want(r, 0, 0, 320, 24), p.stdout
    assert "drawn on while read, then read whole: rows 8-15" in p.stdout and "NOT whole" not in p.stdout
    assert len(r.asked) == 6 + 3 + 6 + 6


def test_a_draw_elsewhere_tears_nothing(rig, radio):
    r = radio(draws=lambda k: 100)
    p, png = shot(rig, r, "--region", "0,0,320,16")
    assert p.returncode == 0 and png == want(r, 0, 0, 320, 16) and len(r.asked) == 12, p.stdout


def test_a_strip_drawn_on_all_the_time_is_named(rig, radio):
    r = radio(draws=lambda k: 8)
    p, png = shot(rig, r, "--region", "0,0,320,24")
    assert p.returncode == 1 and "NOT whole: drawn on in each of 5 tries: rows 8-15" in p.stdout, p.stdout
    w = want(r, 0, 0, 320, 24)
    assert png[2][:8] == w[2][:8] and png[2][16:] == w[2][16:], "the others are whole, and the picture is kept"
    assert len(r.asked) == 6 + 4 * 2 + 6 + 6


def test_one_ask_is_never_torn(rig, radio):
    r = radio(draws=lambda k: 0)
    p, png = shot(rig, r, "--region", "0,0,60,8")
    assert p.returncode == 0 and len(r.asked) == 1, p.stdout


def test_the_count_may_go_round(rig, radio):
    r = radio(draws={3: 0})
    r.count[0] = 0xFFFF
    p, png = shot(rig, r, "--region", "0,0,320,8")
    assert p.returncode == 0 and png == want(r, 0, 0, 320, 8) and "rows 0-7" in p.stdout, p.stdout


@pytest.mark.parametrize("err,words", [
    ((7, 1), "transmitting"), ((7, 2), "tuning"), ((7, 3), "update"), ((7, 4), "a key page"), ((3, 1), "inside the screen"),
    ((3, 2), "no pixels"), ((3, 3), "more than one answer"), ((15, 2), "own USB cable"), ((1, 0), "not in this build"),
    ((9, 6), "ERROR 9, detail 6"), ((7, 0), "ERROR 7, detail 0")])
def test_refused_and_nothing_written(rig, radio, err, words):
    r = radio(errors=[None] * 7 + [err])                     # part-way: the picture so far is dropped
    p, png = shot(rig, r)
    assert p.returncode == 2 and words in p.stdout and png is None and len(r.asked) == 8, p.stdout


@pytest.mark.parametrize("detail", M.AGAIN)
def test_a_passing_refusal_is_asked_again_with_a_cap(rig, radio, detail):
    r = radio(errors=[(7, detail)] * 4)
    p, png = shot(rig, r, "--region", "0,0,320,8")
    assert p.returncode == 0 and png == want(r, 0, 0, 320, 8) and len(r.asked) == 4 + 6, p.stdout
    r = radio(errors=[(7, detail)] * 5)
    os.remove(rig.tmp / "u.png")
    p, png = shot(rig, r, "--region", "0,0,320,8")
    assert p.returncode == 1 and M.BUSY[detail] + ", 5 times" in p.stdout and png is None and len(r.asked) == 5, p.stdout


@pytest.mark.parametrize("silent", (False, True))
def test_the_link_cut_part_way(rig, radio, silent):
    r = radio(cut=7, silent=silent)
    p, png = shot(rig, r)
    assert p.returncode == 1 and r.path in p.stdout and png is None and len(r.asked) == 8, p.stdout + p.stderr


def test_an_image_without_it_says_so(rig, radio):
    for r in (radio(caps2=3), radio(caps2=0), radio(screen=False)):
        p, png = shot(rig, r)
        assert p.returncode == 2 and "not in this build: SCREEN_GET" in p.stdout and png is None, p.stdout


@pytest.mark.parametrize("twist", [lambda b: b[:-2], lambda b: b + b"\0\0", lambda b: b"\x01" + b[1:]])
def test_an_answer_for_another_window(rig, radio, twist):
    p, png = shot(rig, radio(twist=twist))
    assert p.returncode == 1 and "another window" in p.stdout and png is None, p.stdout


@pytest.mark.parametrize("args,words", [
    (("--region", "0,0,0,8"), "not inside"), (("--region", "1,0,320,8"), "not inside"), (("--region", "0,240,1,1"), "not inside"),
    (("--region", "1,2,3"), "wants x,y,w,h"), (("--probe",), "--probe is the probe's"), (("--band", "4"), "--band is"),
    (("--dummy", "0"), "--dummy is"), (("--out", "x.bmp"), "names a .png")])
def test_arguments(rig, radio, args, words):
    r = radio()
    p = rig.run("screen", "--usb", "--port", r.path, *args)
    assert p.returncode == 2 and words in p.stdout and not r.got and not rig.calls(), p.stdout


def test_dry_run_and_no_port(rig):
    p = rig.run("screen", "--usb", "--port", "/nowhere", "--dry-run")
    assert p.returncode == 0 and "30 strip(s) of at most 8 rows, 180 asks" in p.stdout, p.stdout
    p = rig.run("screen", "--usb", "--port", "/nowhere")
    assert p.returncode == 1 and "/nowhere" in p.stdout and not rig.calls(), p.stdout


def test_without_out_it_goes_beside_the_records(rig, radio):
    r = radio()
    p = rig.run("screen", "--usb", "--port", r.path, "--region", "0,0,9,9")
    pngs = list(rig.runs.glob("screen-*.png"))
    assert p.returncode == 0 and len(pngs) == 1 and screen_compare.read_png(str(pngs[0])) == want(r, 0, 0, 9, 9), p.stdout


def test_the_probe_stays_the_default(rig):
    p = rig.run("screen")
    assert p.returncode == 2 and "it needs --write" in p.stdout, p.stdout


def test_asks_cover_each_pixel_once():
    for limit in (1, 5, 123, 507):
        for s in ((0, 0, 320, 8), (0, 0, 320, 1), (3, 5, 317, 3), (319, 239, 1, 1), (10, 0, 63, 8), (10, 0, 64, 8)):
            seen = {}
            for x, y, w, h in M.asks(s, limit):
                assert 0 < w * h <= limit and h <= 8
                for j in range(y, y + h):
                    for i in range(x, x + w):
                        seen[i, j] = seen.get((i, j), 0) + 1
            assert set(seen.values()) == {1} and len(seen) == s[2] * s[3] and min(seen) == s[:2], (limit, s)
    assert len(M.asks((0, 0, 320, 8), 507)) == 6 and len(M.asks((0, 0, 63, 8), 507)) == 1


def test_rows_text():
    assert M.rows_text([(0, 0, 9, 8), (0, 8, 9, 8), (0, 40, 9, 3)]) == "0-15, 40-42"


def test_link_allows_the_ask_alone():
    ask = struct.pack("<4H", 0, 0, 160, 3)
    assert U.link_guard(U.frame(M.SCREEN_GET, 1, ask), tx=False) == M.SCREEN_GET
    for t, p in ((M.SCREEN_GET, b""), (M.SCREEN_GET, ask[:7]), (M.SCREEN_GET, ask + b"\0"), (M.SCREEN_DATA, ask)):
        with pytest.raises(U.Refused):
            U.link_guard(U.frame(t, 1, p), tx=True)


def test_ids_limits_and_reasons_are_the_firmwares():
    root = os.path.join(HERE, "..", "..", "firmware")
    h = open(os.path.join(root, "oproto", "oproto.h")).read()
    assert "OP_SCREEN_GET = 0x%02X, OP_SCREEN_DATA = 0x%02X" % (M.SCREEN_GET, M.SCREEN_DATA) in h
    assert re.search(r"OPROTO_CAP2_SCREEN\s+\(1u << 2\)", h) and M.CAP2_SCREEN == 4
    s = open(os.path.join(root, "devpeek", "scrread.h")).read()
    d = {k: int(v) for k, v in re.findall(r"DPK_SCR_(\w+)\s*=?\s+(\d+)u?\b", s)}
    assert (d["W"], d["H"], d["ROWS"], d["HEAD"]) == (SC.WIDTH, SC.HEIGHT, M.ROWS, M.HEAD)
    assert [d[k] for k in ("OUTSIDE", "EMPTY", "TOO_BIG")] == sorted(M.WRONG)
    assert [d[k] for k in ("TX", "TUNING", "UPDATE", "KEYS", "WAITING", "BUS", "STUCK")] == sorted(M.BUSY)

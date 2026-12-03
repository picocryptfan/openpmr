"""Tests for tools/swd/relay-compare.py with made-up records: no values from any radio."""
import importlib.util
import subprocess
import sys
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
SCRIPT = HERE / "relay-compare.py"


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


rc = load("relay_compare", SCRIPT)
run = load("swd_run", HERE / "run.py")      # our diag lines made by run.py itself

O3, O4 = 0x5804, 0x8700     # made up: relay 5, strobe, bit 2; pins 15 and 8, pins 9-12 = 3


def stock(label="145-fm", e3="bit 2 1, bit 3 0, bit 10 0, strobe 11 1, relay 5",
          e4="pins 15 7 8 = 1 0 1, pins 9-12 = 0x3", lay="hi"):
    lines = ["== tune", "tune %s: expanders 0-7: %s" % (label, " ".join(["00000000"] * 8))]
    if e3:
        lines.append("exp 3 (%s): %s" % (lay, e3))
    if e4:
        lines.append("exp 4 (%s): %s" % (lay, e4))
    return lines + ["SPI4 obj +04-+1c: 0", "== summary"]


def ours(o3=O3, o4=O4, hz=145000000, band=True):
    out = [0] * 8
    out[3], out[4] = o3, o4
    ew = [0] + [out[2 * i] | out[2 * i + 1] << 16 for i in range(4)] + [0x01, 0]
    rw = [12, 0, 0, hz] if band else None
    return ["diag: magic ok"] + run.band_lines(ew, rw)


def test_same():
    code, s = rc.compare(stock(), ours())
    assert code == 0, s
    assert s[0] == "frequency: stock 145-fm (145 MHz), ours 145000000 Hz: same"
    assert s[-1] == "relays at 145-fm: same" and sum("same" in x for x in s[1:-1]) == 9


def test_relay_number_differs():
    code, s = rc.compare(stock(), ours(o3=0x6804))
    assert code == 3 and "relays at 145-fm: differ (exp 3 relay (bits 12-15))" == s[-1]
    assert any(x.startswith("exp 3 relay") and "stock 0x5" in x and "ours 0x6" in x
               and x.endswith("DIFFERS") for x in s)


def test_exp4_pin_differs():
    code, s = rc.compare(stock(), ours(o4=O4 & ~0x100))
    assert code == 3 and s[-1].endswith("differ (exp 4 pin 8)")


def test_label_with_a_decimal_and_the_layout_guess_noted():
    code, s = rc.compare(stock(label="7-1", lay="lo?"), ours(hz=7100000))
    assert code == 0 and "(7.1 MHz)" in s[0]
    assert any("layout is a guess" in x for x in s)


@pytest.mark.parametrize("st,ou,why", [
    (stock(e4=None), ours(), "stock record: no exp 4 line"),
    (["tune nothing"], ours(), "stock record: no tune F: expanders 0-7, exp 3, exp 4 line"),
    (stock(), ours(band=False), "our record: no band path: ... Hz line"),
    (stock(), ["diag: an image without the symbols"], "our record: no expanders: ... outputs, band path"),
    (stock(), ours(hz=435000000), "not at the same frequency"),
    (stock(label="rx"), ours(), "doesn't name a frequency"),
])
def test_refused(st, ou, why):
    code, s = rc.compare(st, ou)
    assert code == 2 and why in "\n".join(s), s


def test_command_line(tmp_path):
    a, b = tmp_path / "stock.txt", tmp_path / "ours.txt"
    a.write_text("\n".join(stock()) + "\n")
    b.write_text("\n".join(ours(o3=O3 ^ 0x800)) + "\n")
    p = subprocess.run([sys.executable, "-I", str(SCRIPT), str(a), str(b)], capture_output=True,
                       text=True, stdin=subprocess.DEVNULL, timeout=30)
    assert p.returncode == 3 and "exp 3 strobe (bit 11)" in p.stdout.splitlines()[-1]
    p = subprocess.run([sys.executable, "-I", str(SCRIPT), str(a)], capture_output=True,
                       text=True, stdin=subprocess.DEVNULL, timeout=30)
    assert p.returncode == 2

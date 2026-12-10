"""Host tests for rfswitch's choice of the stock's expander objects (tools/stockaddrs.py)."""
import os
import subprocess
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
import rfswitch  # noqa: E402
import stockaddrs  # noqa: E402


class A:
    def __init__(self, objects=None, stock=None):
        self.objects, self.stock = objects, stock


def img(ver):
    return b"\xff" * 8 + b"\x00" + ver + b"\x00" + b"\xff" * 8


def test_each_build_picks_its_objects():
    assert rfswitch.objects(A(stock="V3.7.2"), b"") == (0x24000B20, 8)
    assert rfswitch.objects(A(stock="V3.7.7"), b"") == (0x24000B24, 8)


def test_the_version_string_in_the_image_picks_them():
    assert rfswitch.objects(A(), img(b"V3.7.2")) == (0x24000B20, 8)
    assert rfswitch.objects(A(), img(b"V3.7.7")) == (0x24000B24, 8)


def test_explicit_objects_win():
    assert rfswitch.objects(A(objects="0x24000b30:3", stock="V3.7.2"), b"") == (0x24000B30, 3)


@pytest.mark.parametrize("a,data", [(A(stock="V3.7.3"), b""), (A(), img(b"V3.7.6")),
                                    (A(), b"no version"), (A(), img(b"V3.7.2") + img(b"V3.7.7"))])
def test_unknown_or_missing_version_refuses(a, data):
    with pytest.raises(SystemExit) as e:
        rfswitch.objects(a, data)
    assert "V3.7.2, V3.7.7" in str(e.value) or "unknown stock version" in str(e.value)


def test_cli_refuses_without_version(tmp_path):
    f = tmp_path / "x.bin"
    f.write_bytes(b"\x00" * 64)
    p = subprocess.run([sys.executable, "-I", os.path.join(HERE, "rfswitch.py"), str(f), "--base", "0x08020000"],
                       capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
    assert p.returncode != 0 and "no stock version string" in p.stderr

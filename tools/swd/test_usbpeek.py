"""run.py symbol and diag with --usb, against a stand-in radio on a pseudo-terminal: what they print is what the probe's
read of the same memory prints; and what is refused. No USB device, serial port or probe is opened."""
import hashlib
import os
import pty
import re
import select
import struct
import sys
import threading
import tty

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_run import DIAG, Rig, app, diag_mem, diag_rig, load_run, symbol_rig  # noqa: E402

M = load_run().load_usbpeek()
rx = M.usbctl().rx
T = rx.T
HERE = os.path.dirname(os.path.abspath(__file__))


class Radio:
    """HELLO, DIAG_GET section 3 and PEEK as the firmware answers them, from a Rig's memory and a flash image."""
    name = b"dev"

    def __init__(self, rig, image, peek=True, caps2=3, refuse=None, most=1024, busy=()):
        self.master, self.slave = pty.openpty()
        tty.setraw(self.master)
        tty.setraw(self.slave)
        self.path = os.ttyname(self.slave)
        self.words, self.image, self.peek, self.caps2 = rig.mem["words"], image, peek, caps2
        self.refuse, self.most, self.busy, self.got, self.nth = refuse or {}, most, list(busy), [], {}
        self.stop, self.dec = False, rx.Decoder()
        self.th = threading.Thread(target=self.serve, daemon=True)
        self.th.start()

    def word(self, a):
        v = self.words.get("0x%08x" % a, 0)
        if isinstance(v, list):                    # a value for each read, as the stand-in openocd gives them
            i = self.nth[a] = self.nth.get(a, -1) + 1
            v = v[min(i, len(v) - 1)]
        return v

    def answer(self, t, p):
        if t == T.HELLO:
            return T.HELLO_ACK, struct.pack("<BBHBBIB", 1, 6, self.most, 6, 0, 0, 0) + bytes([len(self.name)]) + self.name + struct.pack("<I", self.caps2)
        if t == M.DIAG_GET:
            if self.busy:
                return T.ERROR, bytes((7, t, 0, self.busy.pop(0)))
            at = p[1] * 0x20000 - 0x20000           # from sector 1
            sec = self.image[at:at + 0x20000]
            return M.DIAG, p + hashlib.sha256(sec + b"\xff" * (0x20000 - len(sec))).digest()
        if t == M.PEEK and self.peek:
            out = b""
            for i in range(0, len(p), 6):
                a, n = struct.unpack_from("<IH", p, i)
                if a in self.refuse:
                    return T.ERROR, bytes((3, t, 0, self.refuse[a] | i // 6 << 3))
                assert a % 4 == 0 and n % 4 == 0
                out += p[i:i + 6] + b"".join(struct.pack("<I", self.word(a + k)) for k in range(0, n, 4))
            assert len(out) <= self.most, "an answer of %d bytes" % len(out)
            return M.PEEK_DATA, out
        return (None, b"") if t in (T.BYE, T.PONG) else (T.ERROR, bytes((1, t, 0, 0)))

    def serve(self):
        while not self.stop:
            if not select.select([self.master], [], [], 0.05)[0]:
                continue
            for t, seq, p in self.dec.feed(os.read(self.master, 4096), 0):
                self.got.append((t, bytes(p)))
                a, q = self.answer(t, bytes(p))
                if a == T.ERROR:
                    q = q[:2] + bytes((seq,)) + q[3:]
                if a is not None:
                    os.write(self.master, rx.frame(a, seq, q))

    def close(self):
        self.stop = True
        self.th.join(2)
        os.close(self.master)
        os.close(self.slave)


@pytest.fixture
def rig(tmp_path):
    return Rig(tmp_path)


@pytest.fixture
def radio(rig):
    made = []

    def make(image=app(100), **kw):
        made.append(Radio(rig, image, **kw))
        return made[-1]
    yield make
    for r in made:
        r.close()


def body(p):
    """What a run printed without its first line (the probe's guards or the USB line) and the record's name."""
    return [x for x in p.stdout.splitlines()[1:] if not x.startswith("record: ")]


def test_symbol_prints_what_the_probe_prints(rig, radio):
    elf = symbol_rig(rig)
    rig.mem["words"].update({"0x%08x" % (0x24001000 + 4 * i): i * 0x01010101 & 0xFFFFFFFF for i in range(256)})
    rig.mem["words"]["0x24001010"] = [5, 9]                 # it moved between the two reads
    args = ("symbol", elf, "--sym", "ts", "--words", "200")
    probe = rig.run(*args)
    r = radio()
    usb = rig.run(*args, "--usb", "--port", r.path)
    assert probe.returncode == usb.returncode == 0, probe.stdout + usb.stdout
    assert body(usb) == body(probe) and len(body(usb)) >= 2
    assert usb.stdout.startswith("usb: %s, the image is the ELF's (sectors 1-1 by SHA-256)" % r.path), usb.stdout
    assert len(rig.calls()) and [t for t, _ in r.got] == [T.HELLO, M.DIAG_GET, M.PEEK, M.PEEK, T.BYE]


def test_usb_never_starts_openocd(rig, radio):
    p = rig.run("symbol", symbol_rig(rig), "--sym", "ts", "--usb", "--port", radio().path)
    assert p.returncode == 0 and not rig.calls(), p.stdout


def test_symbol_of_4096_bytes_goes_in_whole_answers(rig, radio):
    elf = symbol_rig(rig, "24001000 00001000 B big")
    rig.mem["words"].update({"0x%08x" % (0x24001000 + 4 * i): i for i in range(1024)})
    probe = rig.run("symbol", elf, "--sym", "big", "--words", "1024")
    r = radio(most=256)
    usb = rig.run("symbol", elf, "--sym", "big", "--words", "1024", "--usb", "--port", r.path)
    assert usb.returncode == 0 and body(usb) == body(probe), usb.stdout
    assert all(sum(struct.unpack_from("<H", p, i + 4)[0] + 6 for i in range(0, len(p), 6)) <= 256
               for t, p in r.got if t == M.PEEK)


def test_a_byte_symbol(rig, radio):
    elf = symbol_rig(rig, "24001002 00000001 B flag")
    rig.mem["words"]["0x24001000"] = 0x44332211
    probe = rig.run("symbol", elf, "--sym", "flag")
    usb = rig.run("symbol", elf, "--sym", "flag", "--usb", "--port", radio().path)
    assert usb.returncode == probe.returncode == 0 and body(usb) == body(probe) and "33" in usb.stdout, usb.stdout


def test_diag_prints_what_the_probe_prints(rig, radio):
    elf = diag_rig(rig)
    diag_mem(rig)
    probe = rig.run("diag", elf)
    r = radio()
    usb = rig.run("diag", elf, "--usb", "--port", r.path)
    assert usb.returncode == probe.returncode and body(usb) == body(probe) and len(body(usb)) > 3, usb.stdout + probe.stdout
    assert (M.PEEK, struct.pack("<IH", DIAG, 64)) in r.got


@pytest.mark.parametrize("image", [b"\x02" * 100, app(101), app(99), b""])
def test_refused_when_the_image_is_not_the_elfs(rig, radio, image):
    r = radio(image)
    p = rig.run("symbol", symbol_rig(rig), "--sym", "ts", "--usb", "--port", r.path)
    assert p.returncode == 2 and "the image on the radio is not this ELF's: sector 1 differs" in p.stdout, p.stdout
    assert M.PEEK not in [t for t, _ in r.got]


def test_a_release_image_says_so(rig, radio):
    for r in (radio(caps2=1), radio(caps2=0), radio(peek=False)):
        p = rig.run("symbol", symbol_rig(rig), "--sym", "ts", "--usb", "--port", r.path)
        assert p.returncode == 2 and "refused: not in this build" in p.stdout, p.stdout


def test_a_refused_place_is_said(rig, radio):
    p = rig.run("symbol", symbol_rig(rig), "--sym", "ts", "--usb", "--port", radio(refuse={0x24001000: 2}).path)
    assert p.returncode == 2 and "0x24001000, 256 bytes: it holds keys" in p.stdout, p.stdout


def test_the_refused_span_is_the_one_named():
    e = rx.RadioRefused(3, M.PEEK, 4 | 2 << 3)
    assert M.refusal(e, [(1, 4), (2, 4), (0x24000010, 8)]) == "0x24000010, 8 bytes: a word there doesn't read"


def test_a_sector_written_during_its_hash_is_asked_again_and_a_keyed_radio_isnt(rig, radio):
    elf = symbol_rig(rig)
    assert rig.run("symbol", elf, "--sym", "ts", "--usb", "--port", radio(busy=[1, 1]).path).returncode == 0
    r = radio(busy=[0])
    p = rig.run("symbol", elf, "--sym", "ts", "--usb", "--port", r.path)
    assert p.returncode == 2 and "transmitting or busy" in p.stdout and M.PEEK not in [t for t, _ in r.got], p.stdout


def test_other_rows_refuse_usb(rig):
    for row in (["gpio", "--label", "rx"], ["heartbeat"], ["key", "--key", "1", "--write"]):
        p = rig.run(*row, "--usb")
        assert p.returncode == 2 and "only symbol, diag and screen take --usb" in p.stdout and not rig.calls(), p.stdout


def test_dry_run_opens_nothing(rig):
    p = rig.run("symbol", symbol_rig(rig), "--sym", "ts", "--usb", "--port", "/nowhere", "--dry-run")
    assert p.returncode == 0 and "mdw 0x24001000 64" in p.stdout and not rig.calls(), p.stdout


def test_no_port_is_an_error(rig):
    p = rig.run("symbol", symbol_rig(rig), "--sym", "ts", "--usb", "--port", "/nowhere")
    assert p.returncode == 1 and "/nowhere" in p.stdout, p.stdout


def test_a_gap_between_segments_may_hold_either_fill():
    a, b = 0x08020000, 0x08100000
    h = M.sector_hashes(a, [(a, b"\x01" * 40), (b, b"\x02" * 40)])
    assert sorted(h) == list(range(1, 9)) and len(h[1]) == len(h[4]) == 2 and len(h[8]) == 1
    assert hashlib.sha256(b"\x01" * 40 + b"\0" * (0x20000 - 40)).hexdigest() in h[1]
    assert hashlib.sha256(b"\x02" * 40 + b"\xff" * (0x20000 - 40)).hexdigest() in h[8]


def test_only_reads_have_a_form_over_usb():
    for c in ("mww 0x24000000 1", "halt", "reset run", "mdw 0x24000000", "program x"):
        with pytest.raises(M.Refused):
            M.read(["init", c, "shutdown"], "/nowhere", 0x08020000, [(0x08020000, b"\1" * 8)])


def test_link_allows_the_two_reads_alone():
    U = M.usbctl()
    for t, p in ((M.PEEK, struct.pack("<IH", 0x24000000, 4) * 32), (M.DIAG_GET, b"\x03\x01")):
        assert U.link_guard(U.frame(t, 1, p), tx=False) == t
    for t, p in ((M.PEEK, b""), (M.PEEK, b"\0" * 7), (M.PEEK, b"\0" * 198), (M.DIAG_GET, b"\x03"), (0xD2, b"\x00"), (0xD4, b"\0" * 8)):
        with pytest.raises(U.Refused):
            U.link_guard(U.frame(t, 1, p), tx=True)


def test_ids_and_ram_are_the_firmwares():
    root = os.path.join(HERE, "..", "..")
    h = open(os.path.join(root, "firmware", "oproto", "oproto.h")).read()
    assert "OP_PEEK = 0x%02X, OP_PEEK_DATA = 0x%02X" % (M.PEEK, M.PEEK_DATA) in h and "OPROTO_CAP2_PEEK        (1u << 1)" in h
    c = open(os.path.join(root, "firmware", "devpeek", "devpeek.c")).read()
    ram = re.search(r"dpk_ram\[\] = \{(.*?)\{ 0, 0 \}", c, re.S).group(1)
    assert [tuple(int(x, 16) for x in m) for m in re.findall(r"\{ (0x[0-9A-F]+)u, (0x[0-9A-F]+)u \}", ram)] == list(load_run().RAM_SPANS)


def test_what_run_py_asks_before_every_row_is_on_the_radios_list():
    """run.py asks which chip it talks to before each row; over the shared cable the radio itself must answer that."""
    c = open(os.path.join(HERE, "../../firmware/devpeek/devpeek.c")).read().split("dpk_regs[] = {")[1].split("{ 0, 0 }")[0]
    spans = [(int(a, 16), int(b, 16)) for a, b in re.findall(r"\{ 0x([0-9A-F]+)u, 0x([0-9A-F]+)u \}", c)]
    run = open(os.path.join(HERE, "run.py")).read()
    names = re.findall(r'"mdw 0x%08x" % (\w+)', run.split("GUARD_CMDS = [")[1].split("]")[0])
    assert names == ["CPUID", "IDCODE", "OPTSR_CUR"]
    for n in names:
        at = int(re.search(r"^%s = (0x[0-9A-Fa-f]+)" % n, run, re.M)[1], 16)
        assert any(lo <= at and at + 4 <= hi for lo, hi in spans), "%s, 0x%08x" % (n, at)

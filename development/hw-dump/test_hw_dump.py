"""Tests for hw_dump.py against tools/swd/standin_openocd.py: no probe, no radio.

Every run checks the stand-in's argv log: each command sent is on the allowlist, inside
the table, and the openocd arguments are run.py's."""

import base64
import hashlib
import hmac
import importlib.util
import json
import os
import random
import re
import shutil
import stat
import struct
import subprocess
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hw_dump as hd  # noqa: E402

STANDIN = os.path.join(HERE, "..", "..", "tools", "swd", "standin_openocd.py")
MiB = 1 << 20
NEVER = ("halt", "reset", "resume", "step", "bp", "mww", "mwh", "mwb", "flash", "program",
         "load_image", "reg", "mmw")
UID_WORDS = [0x00350041, 0x3532510B, 0x37383935]
FIELDS = ("format script utc seconds openocd probe voltage complete tester_model tester_board "
          "unit_tag cpuid dev_id rev_id flash_kib package rdp iwdg1_sw swap_bank demcr boot_add0 "
          "boot_add1 wrp_bank1 wrp_bank2 pcrop_bank1 pcrop_bank2 secure_bank1 secure_bank2 "
          "sysmem_sha256 " + " ".join("sector_%02d" % n for n in range(16)) + " app_vectors "
          "strings known_build flash_busy ecc_flags @STOCK vtor ccr cfsr hfsr bfar halted "
          "reset_during rcc_cr rcc_ahb3enr rcc_ahb1enr rcc_ahb2enr rcc_ahb4enr rcc_apb3enr "
          "rcc_apb1lenr rcc_apb1henr rcc_apb2enr rcc_apb4enr rcc_bdcr rcc_rsr "
          + " ".join("gpio_" + p for p in "abcdefghijk")
          + " ram_itcm ram_dtcm ram_axi ram_sram123 ram_sram4 ram_backup")
STOCK_KNOWN = "variant_a model_id region expanders eeprom_type eeprom_in_use eeprom_cache_tag"
GUARD_ONLY = ("format script utc seconds openocd probe voltage complete tester_model "
              "tester_board cpuid dev_id rev_id flash_kib rdp iwdg1_sw swap_bank demcr halted").split()
SIZES = {"flash.bin": 2 * MiB, "ram-itcm.bin": 0x10000, "ram-dtcm.bin": 0x20000,
         "ram-axi.bin": 0x80000, "ram-sram1.bin": 0x20000, "ram-sram2.bin": 0x20000,
         "ram-sram3.bin": 0x8000, "ram-sram4.bin": 0x10000, "ram-backup.bin": 0x1000}


def fields_list(stock):
    return FIELDS.replace("@STOCK", stock).split()


class Rig:
    def __init__(self, tmp, mp):
        self.tmp, self.mp = tmp, mp
        b = tmp / "bin"
        b.mkdir()
        oc = b / "openocd"
        oc.write_text('#!/bin/sh\nexec %s -I %s "$@"\n' % (sys.executable, STANDIN))
        oc.chmod(0o755)
        (tmp / "home").mkdir()
        (tmp / "proc").mkdir()
        self.log, self.memf, self.flashf = tmp / "log.jsonl", tmp / "mem.json", tmp / "flash.bin"
        self.zero = tmp / "zero.bin"
        self.zero.write_bytes(bytes(0x80000))
        self.out = str(tmp / "out")
        self.words = {hd.CPUID: 0x411FC271, hd.IDCODE: 0x20036450, hd.OPTSR_CUR: 0x0BC6AAF0,
                      hd.F_SIZE: 0x0800, hd.DHCSR: 0x01000000, hd.AHB2ENR: 0xE0000000,
                      hd.AHB4ENR: 0x100007FF, hd.APB4ENR: 0x2, hd.SYSCFG_PKGR: 0x5,
                      hd.UID: UID_WORDS[0], hd.UID + 4: UID_WORDS[1], hd.UID + 8: UID_WORDS[2]}
        self.files = {hd.SYSMEM: str(self.zero)}
        self.files.update({a: str(self.zero) for _, a, _, _ in hd.RAM})
        fl = bytearray(b"\xff" * (2 * MiB))
        r = random.Random(1)
        for n in range(10):
            fl[n * hd.SECTOR:n * hd.SECTOR + 4096] = bytes(r.getrandbits(8) for _ in range(4096))
        fl[14 * hd.SECTOR:14 * hd.SECTOR + 16] = b"settings\x00\x01\x02\x03\x04\x05\x06\x07"
        self.flash = fl
        self.oc, trip, self.tripped = oc, tmp / "trip", tmp / "tripped"
        trip.mkdir()                    # where the real openocd was, next on PATH: any call to it fails the test
        (trip / "openocd").write_text("#!/bin/sh\necho \"$*\" >>'%s'\nexit 1\n" % self.tripped)
        (trip / "openocd").chmod(0o755)
        for k, v in (("PATH", str(b) + os.pathsep + str(trip)), ("HOME", str(tmp / "home")),
                     ("OPENPMR_TEST_OPENOCD", str(oc)),
                     ("STANDIN_LOG", str(self.log)), ("STANDIN_MEM", str(self.memf)),
                     ("STANDIN_FLASH", str(self.flashf))):
            mp.setenv(k, v)
        for k in ("STANDIN_MODE", "STANDIN_VOLTAGE", "STANDIN_FAIL_AT", "STANDIN_HANG"):
            mp.delenv(k, raising=False)
        mp.setattr(hd, "PROC", str(tmp / "proc"))

    def save(self):
        self.memf.write_text(json.dumps({
            "words": {"0x%08x" % a: v for a, v in self.words.items()},
            "files": {"0x%08x" % a: p for a, p in self.files.items()}}))
        self.flashf.write_bytes(bytes(self.flash))

    def run(self, *extra, receive=True, out=True):
        self.save()
        argv = ["--model", "PMR-171", "--board", "V4.2"] + (["--radio-on-receive"] if receive else [])
        argv += (["--out", self.out] if out else []) + list(extra)
        rc = hd.main(argv)
        self.check_log()
        return rc

    def sessions(self):
        if not self.log.exists():
            return []
        out = []
        for line in self.log.read_text().splitlines():
            argv = json.loads(line)
            cfg = [c for c in map(hd.openocd_cfg, hd.PROBE_CFG) if argv[:len(c)] == c]
            assert len(cfg) == 1, argv
            rest = argv[len(cfg[0]):]
            assert all(rest[i] == "-c" for i in range(0, len(rest), 2))
            out.append(rest[1::2])
        return out

    def check_log(self):
        for cmds in self.sessions():
            for c in cmds:
                assert hd.allowed(c), c
                assert c.split()[0] not in NEVER, c

    def dumps(self):
        return [c for s in self.sessions() for c in s if c.startswith("dump_image")]

    def summary(self):
        text = open(os.path.join(self.out, "summary.md")).read()
        block = text.split("```")[1].strip().splitlines()
        return text, dict(l.split(": ", 1) for l in block), [l.split(": ", 1)[0] for l in block]

    def axi(self, data):
        p = self.tmp / "axi.bin"
        p.write_bytes(bytes(data))
        self.files[0x24000000] = str(p)


@pytest.fixture
def rig(tmp_path, monkeypatch):
    r = Rig(tmp_path, monkeypatch)
    yield r
    assert not r.tripped.exists(), "another openocd was run: " + r.tripped.read_text()


@pytest.mark.parametrize("how", ["gone", "folder gone", "not named", "not the stand-in", "gone after the guards"])
def test_no_standin_no_openocd(rig, how, capsys):
    """tools/testguard.py: in a test only the named stand-in is run, never the next openocd on PATH."""
    if how == "gone":
        rig.oc.unlink()
    elif how == "folder gone":
        shutil.rmtree(rig.oc.parent)
    elif how == "not named":
        rig.mp.delenv("OPENPMR_TEST_OPENOCD")
        rig.oc.unlink()
    elif how == "not the stand-in":
        rig.mp.setenv("OPENPMR_TEST_OPENOCD", str(rig.tmp / "trip" / "openocd"))
        rig.oc.unlink()
    else:
        text = rig.oc.read_text()
        rig.oc.write_text(text.replace("exec ", "/bin/rm -f '%s'\nexec " % rig.oc, 1))
    assert rig.run() == 2
    assert "refused: in a test, and " in capsys.readouterr().out
    assert len(rig.sessions()) == (how == "gone after the guards") and rig.dumps() == []


def test_the_script_on_its_own_runs_nothing_in_a_test(rig, tmp_path):
    """hw_dump.py copied out of the repository has no tools/testguard.py beside it."""
    alone = tmp_path / "a" / "b" / "hw_dump.py"
    alone.parent.mkdir(parents=True)
    shutil.copy(hd.__file__, alone)
    spec = importlib.util.spec_from_file_location("hw_dump_alone", alone)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    with pytest.raises(m.Refused, match="in a test"):
        m.openocd_exe()


ALONE = """import importlib.util, sys
s = importlib.util.spec_from_file_location("alone", sys.argv[1])
m = importlib.util.module_from_spec(s)
s.loader.exec_module(m)
try:
    print(m.openocd_exe())
except m.Refused as e:
    print("refused: %s" % e)
"""


@pytest.mark.parametrize("env,want", [
    ({}, "refused: tools/testguard.py is not there "), ({"OPENPMR_REAL": "0"}, "refused: tools/testguard.py is not there "),
    ({"OPENPMR_REAL": "1"}, "/openocd\n"), ({"OPENPMR_REAL": "1", "OPENPMR_TEST": "1"}, "refused: in a test, "),
    ({"OPENPMR_REAL": "1", "PYTEST_VERSION": "9"}, "refused: in a test, ")])
def test_the_script_on_its_own_wants_the_word_for_a_real_run(tmp_path, env, want):
    """A process with no mark of a test: `env -i` takes off the one conftest.py puts on every child."""
    alone = tmp_path / "a" / "b" / "hw_dump.py"
    alone.parent.mkdir(parents=True)
    shutil.copy(hd.__file__, alone)
    trip = tmp_path / "openocd"                      # only looked up, never run
    trip.write_text("#!/bin/sh\nexit 9\n")
    trip.chmod(0o755)
    p = subprocess.run(["/usr/bin/env", "-i", "PATH=%s" % tmp_path, *("%s=%s" % kv for kv in env.items()),
                        sys.executable, "-I", "-c", ALONE, str(alone)], capture_output=True, text=True, timeout=60)
    assert want in p.stdout, p.stdout + p.stderr


def known_build(rig):
    rig.mp.setattr(hd, "BUILDS", {hd.app_hash(bytes(rig.flash)): dict(hd.STOCK_A, name="test build")})


@pytest.mark.parametrize("case", ["noprobe", "notarget", "2.5", "3.6", "m4", "dev451", "rev",
                                  "fsize", "receive", "git", "exists"])
def test_refusals(rig, case, capsys):
    kw = {}
    if case in ("noprobe", "notarget"):
        rig.mp.setenv("STANDIN_MODE", case)
    elif case in ("2.5", "3.6"):
        rig.mp.setenv("STANDIN_VOLTAGE", case)
    elif case == "m4":
        rig.words[hd.CPUID] = 0x410FC241
    elif case == "dev451":
        rig.words[hd.IDCODE] = 0x20036451
    elif case == "rev":
        rig.words[hd.IDCODE] = 0x20026450
    elif case == "fsize":
        rig.words[hd.F_SIZE] = 0x0400
    elif case == "receive":
        kw["receive"] = False
    elif case == "git":
        (rig.tmp / "repo" / ".git").mkdir(parents=True)
        rig.out = str(rig.tmp / "repo" / "sub" / "dump")
    elif case == "exists":
        os.mkdir(rig.out)
    assert rig.run(**kw) == 2
    assert rig.dumps() == [] and len(rig.sessions()) <= 1
    assert os.path.isdir(rig.out) == (case == "exists")
    if case == "receive":
        assert "--radio-on-receive" in capsys.readouterr().out and rig.sessions() == []
    if case in ("git", "exists"):
        assert rig.sessions() == []


def test_rdp_level1(rig):
    rig.words[hd.OPTSR_CUR] = 0x0BC655F0
    assert rig.run() == 2
    assert len(rig.sessions()) == 1 and rig.dumps() == []
    _, f, names = rig.summary()
    assert names == GUARD_ONLY and f["rdp"] == "level 1 (0x55)" and f["complete"].startswith("no")


def test_full_run(rig, capsys):
    assert rig.run() == 0
    out = capsys.readouterr().out.splitlines()
    assert len(out) <= 20 and out[0].startswith("guards ok") and "Turn the radio off" in out[-1]
    assert [len(s) > 0 for s in rig.sessions()] == [True] * 4
    names = sorted(os.listdir(rig.out))
    assert names == sorted(list(SIZES) + ["regs.txt", "manifest.json", "summary.md", ".gitignore"])
    assert stat.S_IMODE(os.stat(rig.out).st_mode) == 0o700
    for n in names:
        assert stat.S_IMODE(os.stat(os.path.join(rig.out, n)).st_mode) == 0o600, n
    for n, size in SIZES.items():
        assert os.path.getsize(os.path.join(rig.out, n)) == size, n
    man = json.load(open(os.path.join(rig.out, "manifest.json")))
    assert set(man["files"]) == set(SIZES) | {"regs.txt"}
    for n, e in man["files"].items():
        d = open(os.path.join(rig.out, n), "rb").read()
        assert e == {"bytes": len(d), "sha256": hashlib.sha256(d).hexdigest()}
    assert open(os.path.join(rig.out, ".gitignore")).read() == "*\n"
    _, f, names = rig.summary()
    assert names == fields_list("stock")
    assert f["stock"] == "unknown build" and f["complete"] == "yes" and f["halted"] == "no"
    assert f["rev_id"] == "0x2003 (V)" and f["package"] == "5 (TQFP176/UFBGA176)"
    assert f["ram_sram123"] == str(0x48000) and f["ram_backup"] == "4096"
    assert f["sysmem_sha256"] == hashlib.sha256(bytes(0x20000)).hexdigest()


def test_privacy(rig):
    known_build(rig)
    call, pw = b"VE1ABC", b"s3cret-wifi-pw"
    rig.flash[14 * hd.SECTOR + 64:14 * hd.SECTOR + 64 + len(call)] = call
    rig.flash[15 * hd.SECTOR + 64:15 * hd.SECTOR + 64 + len(pw)] = pw
    known_build(rig)        # sectors 14-15 aren't in the app hash
    ee = bytes([15, 0]) + bytes(random.Random(2).getrandbits(8) for _ in range(hd.EEPROM_CACHE_SIZE - 2))
    axi = bytearray(0x80000)
    o = hd.EEPROM_CACHE - 0x24000000
    axi[o:o + len(ee)] = ee
    axi[0x100:0x100 + len(call)], axi[0x200:0x200 + len(pw)] = call, pw
    rig.axi(axi)
    assert rig.run() == 0
    text, f, names = rig.summary()
    assert names == fields_list(STOCK_KNOWN) and len(text.splitlines()) <= hd.SUMMARY_MAX
    low = text.lower()
    uid = struct.pack("<3I", *UID_WORDS)
    secrets = [call, pw, uid, ee[2:18], ee[600:616]]
    for s in secrets:
        assert s.hex() not in low and s.hex().upper() not in text
        assert base64.b64encode(s).decode() not in text and s.decode("latin-1") not in text
    for w in UID_WORDS:
        assert "%08x" % w not in low
    for n in range(10, 16):
        assert f["sector_%02d" % n] in ("used", "erased")
        sec = bytes(rig.flash[n * hd.SECTOR:(n + 1) * hd.SECTOR])
        assert hashlib.sha256(sec).hexdigest() not in low
    key = open(os.path.join(str(rig.tmp / "home"), "openpmr-hw-dump", "unit-key"), "rb").read()
    assert len(key) == 32
    assert f["unit_tag"] == hmac.new(key, uid, hashlib.sha256).hexdigest()[:12]
    assert f["eeprom_cache_tag"] == hmac.new(key, b"eeprom-cache\0" + ee, hashlib.sha256).hexdigest()[:12]
    assert hashlib.sha256(ee).hexdigest() not in low


def test_clocks(rig):
    rig.words.update({hd.AHB4ENR: 0x3, hd.AHB2ENR: 0x20000000, hd.APB4ENR: 0})
    assert rig.run() == 0
    cmds = [c for s in rig.sessions() for c in s]
    for i in range(2, 11):
        assert not any(c.startswith("mdw 0x%08x" % (hd.GPIO + 0x400 * i)) for c in cmds)
    addrs = {c.split()[2] for c in rig.dumps()}
    assert "0x30000000" in addrs and not addrs & {"0x30020000", "0x30040000", "0x38800000"}
    assert not any(c.startswith("mdw 0x%08x" % hd.SYSCFG_PKGR) for c in cmds)
    _, f, _ = rig.summary()
    assert f["gpio_c"] == f["gpio_k"] == "off" and len(f["gpio_a"].split()) == 9
    assert f["ram_sram123"] == "sram1 131072, sram2 skipped (not clocked), sram3 skipped (not clocked)"
    assert f["ram_backup"] == "skipped (not clocked)" and f["package"] == "skipped (not clocked)"


def test_known_and_unknown_build(rig):
    known_build(rig)
    axi = bytearray(0x80000)
    for a, v in ((hd.STOCK_A["variant_a"], 1), (hd.STOCK_A["model_id"], 6),
                 (hd.STOCK_A["region"], 2), (hd.STORE_BYTE, 0), (hd.EEPROM_CACHE, 15)):
        axi[a - 0x24000000] = v
    struct.pack_into("<8I", axi, hd.EXP_CACHE - 0x24000000, *range(0x40, 0x50, 2))
    rig.axi(axi)
    assert rig.run() == 0
    _, f, _ = rig.summary()
    assert (f["known_build"], f["variant_a"], f["model_id"], f["region"], f["eeprom_type"]) == \
        ("test build", "1", "6", "2", "15")
    assert f["eeprom_in_use"] == "0x00 (settings go to the chip)"
    assert f["expanders"].split()[1] == "1:00000042"
    rig.mp.setattr(hd, "BUILDS", {"0" * 64: dict(hd.STOCK_A, name="other")})
    rig.out = str(rig.tmp / "out2")
    assert rig.run() == 0
    _, f, _ = rig.summary()
    assert f["stock"] == "unknown build" and f["known_build"] == "unknown"


def test_strings(rig):
    base = 2 * hd.SECTOR
    for off, s in ((0x100, b"\x00V3.7.6\x00"), (0x200, b"\x00TBR-119\x00"), (0x300, b"xV3.7.6 "),
                   (0x400, b" PMR-1710 "), (0x500, b"Hello world, callsign VE1ABC\x00")):
        rig.flash[base + off:base + off + len(s)] = s
    rig.flash[14 * hd.SECTOR + 32:14 * hd.SECTOR + 40] = b"\x00Q900\x00\x00\x00"
    assert rig.run() == 0
    _, f, _ = rig.summary()
    assert f["strings"] == "V3.7.6@0x%06x TBR-119@0x%06x" % (base + 0x101, base + 0x201)
    for i in range(12):
        rig.flash[3 * hd.SECTOR + 16 * i:3 * hd.SECTOR + 16 * i + 6] = b"\x00Q900\x00"
    rig.out = str(rig.tmp / "out2")
    assert rig.run() == 0
    assert rig.summary()[1]["strings"].count("@") == 8


def test_probe_pulled(rig, capsys):
    rig.mp.setenv("STANDIN_FAIL_AT", "dump_image {%s/ram-dtcm.bin}" % rig.out)
    assert rig.run() == 1
    assert len(rig.sessions()) == 4
    names = os.listdir(rig.out)
    assert "flash.bin" in names and not [n for n in names if n.startswith("ram-")]
    assert not [n for n in names if n.endswith(".tmp")]
    man = json.load(open(os.path.join(rig.out, "manifest.json")))
    assert man["groups_done"] == ["guards", "registers", "flash"]
    _, f, _ = rig.summary()
    assert f["complete"] == "no: ram not read"


def test_hang(rig):
    rig.mp.setitem(hd.TIMEOUTS, "flash", 2)
    rig.mp.setenv("STANDIN_HANG", "dump_image {%s/flash.bin}" % rig.out)
    assert rig.run() == 1
    assert len(rig.sessions()) == 3 and not os.path.exists(os.path.join(rig.out, "flash.bin"))
    man = json.load(open(os.path.join(rig.out, "manifest.json")))
    assert man["sessions"]["flash"] == {"result": "stopped at its 2 s timeout"}
    assert rig.summary()[1]["complete"] == "no: flash, ram not read"


def test_halted(rig):
    rig.words[hd.DHCSR] = 0x01030000
    assert rig.run() == 3
    assert len(rig.sessions()) == 1 and rig.summary()[1]["halted"] == "yes (at the start)"


def test_halted_at_end(rig):
    real = hd.openocd

    def at_ram(cmds, title, st):
        if title == "ram":
            rig.words[hd.DHCSR] = 0x01030000
            rig.save()
        return real(cmds, title, st)
    rig.mp.setattr(hd, "openocd", at_ram)
    assert rig.run() == 3
    _, f, _ = rig.summary()
    assert f["halted"] == "yes (at the end)" and f["complete"] == "yes"


def test_flash_flags_and_swap(rig):
    rig.words.update({hd.FLASH_REGS + 0x10: 0x1, hd.FLASH_REGS + 0x110: 1 << 26,
                      hd.OPTSR_CUR: 0x8BC6AAF0})
    assert rig.run() == 0
    _, f, _ = rig.summary()
    assert "bank 1 before BSY" in f["flash_busy"] and f["flash_busy"].startswith("yes")
    assert "bank 2 before DBECCERR" in f["ecc_flags"] and f["swap_bank"] == "1"


def test_gate_refuses_a_write(rig, capsys):
    """The allowlist check just before sending: a group holding a write is refused whole."""
    rig.mp.setattr(hd, "GROUPS", (("registers", lambda st: hd.reg_cmds(st)[:-1]
                                   + ["mww 0x58024400 0x1", "shutdown"]),) + hd.GROUPS[1:])
    assert rig.run() == 2
    assert "not sent: 'mww 0x58024400 0x1'" in capsys.readouterr().out
    assert len(rig.sessions()) == 1 and rig.dumps() == []
    assert not any(c.startswith("mww") for s in rig.sessions() for c in s)
    assert os.listdir(rig.out) == [".gitignore"]

def test_paths_printed_with_tilde(rig, capsys):
    """Finding 1: what the script prints is pasted into a public issue."""
    home = str(rig.tmp / "home")
    assert rig.run(out=False) == 0
    out = capsys.readouterr().out
    assert home not in out and "private dump (your backup; never post it): ~/openpmr-hw-dump/" in out
    rig.out = os.path.join(home, "openpmr-hw-dump", "again")
    os.makedirs(rig.out)
    assert rig.run() == 2
    out = capsys.readouterr().out
    assert home not in out and "the output folder ~/openpmr-hw-dump/again already exists" in out
    rig.out = os.path.join(home, "openpmr-hw-dump", "fails")
    rig.mp.setenv("STANDIN_FAIL_AT", "dump_image")
    assert rig.run() == 1
    out = capsys.readouterr().out
    assert home not in out and "{~/openpmr-hw-dump/fails/sysmem.tmp}" in out
    rig.out = os.path.join(home, "openpmr-hw-dump", "plan")
    assert rig.run("--plan", receive=False) == 0
    out = capsys.readouterr().out
    assert home not in out and "~/openpmr-hw-dump/plan/flash.bin" in out


def test_damaged_key_no_path(rig):
    """Finding 2: a short key file names no path in the summary."""
    d = rig.tmp / "home" / "openpmr-hw-dump"
    d.mkdir()
    (d / "unit-key").write_bytes(b"short")
    known_build(rig)
    assert rig.run() == 0
    text, f, _ = rig.summary()
    assert f["unit_tag"] == hd.KEY_BAD == f["eeprom_cache_tag"] and str(rig.tmp) not in text


def test_key_written_whole_and_binary(rig):
    """Finding 2: the key is opened in binary mode and is whole or absent."""
    real_open, real_fdopen, seen = os.open, os.fdopen, []

    def op(path, flags, *a):
        seen.append((os.path.basename(path), flags))
        return real_open(path, flags & ~0x40000000, *a)

    class Short:
        def __init__(self, f):
            self.f = f

        def __enter__(self):
            return self

        def __exit__(self, *a):
            self.f.close()

        def write(self, d):
            self.f.write(d[:5])
            self.f.flush()
            raise OSError(28, "No space left on device")

    rig.mp.setattr(os, "O_BINARY", 0x40000000, raising=False)
    rig.mp.setattr(os, "open", op)
    rig.mp.setattr(os, "fdopen", lambda fd, mode="r", *a: Short(real_fdopen(fd, mode, *a)))
    with pytest.raises(OSError):
        hd.unit_tag(UID_WORDS)
    assert any(n.startswith("unit-key") and fl & 0x40000000 for n, fl in seen)
    assert os.listdir(str(rig.tmp / "home" / "openpmr-hw-dump")) == []


def test_clone_pins():
    """Finding 3: a clone's 3.3V and 5V pins stay off the radio, in the checklist and the guide."""
    guide = open(os.path.join(HERE, "README.md")).read()
    for text in (hd.CHECKLIST, guide):
        assert "3.3V and 5V pins" in text and "clone" in text


def test_connect_writes(rig, capsys):
    """Finding 4: openocd's own connect writes are named, and DEMCR is in the record."""
    rig.words[hd.DEMCR] = 0x01000000
    assert rig.run() == 0
    _, f, _ = rig.summary()
    assert f["demcr"] == "0x01000000"
    assert "breakpoint and watchpoint" in hd.CHECKLIST
    capsys.readouterr()
    rig.out = str(rig.tmp / "plan")
    assert rig.run("--plan", receive=False) == 0
    out = capsys.readouterr().out
    assert "DHCSR.C_DEBUGEN" in out and "DEMCR = TRCENA" in out and "FPB" in out


def test_reset_flags(rig, capsys):
    """Finding 6: a reset during the register or flash session, seen in RCC_RSR."""
    real = hd.openocd
    rig.words[hd.RCC_RSR] = 0x00FE0000

    def at_flash(cmds, title, st):
        if title == "flash":
            rig.words[hd.RCC_RSR] = 0x04FE0000
            rig.save()
        return real(cmds, title, st)
    rig.mp.setattr(hd, "openocd", at_flash)
    assert rig.run() == 0
    _, f, _ = rig.summary()
    assert f["reset_during"] == "yes (rcc_rsr 0x00fe0000 at the start, 0x04fe0000 at the end)"
    assert "The radio reset during the read" in capsys.readouterr().out


def test_interrupt_leaves_no_part_file(rig):
    """Finding 7a: Ctrl-C mid-group removes that group's files."""
    real, n = hd.parse_reads, []

    def stop(out):
        n.append(1)
        if len(n) == 3:          # guards, registers, then the flash group
            raise KeyboardInterrupt
        return real(out)
    rig.mp.setattr(hd, "parse_reads", stop)
    assert rig.run() == 130      # fix 2: Ctrl-C ends with a message, not a traceback
    assert not os.path.exists(os.path.join(rig.out, "flash.bin"))


def test_summary_whole_or_absent(rig):
    """Finding 7b: a write that fails leaves no summary.md and no .part file."""
    real_open, real_fdopen, last = os.open, os.fdopen, {}

    def op(path, flags, *a):
        fd = real_open(path, flags, *a)
        last[fd] = path
        return fd

    class Short:
        def __init__(self, f):
            self.f = f

        def __enter__(self):
            return self

        def __exit__(self, *a):
            self.f.close()

        def write(self, d):
            self.f.write(d[:40])
            self.f.flush()
            raise OSError(28, "No space left on device")

    def fdo(fd, mode="r", *a):
        f = real_fdopen(fd, mode, *a)
        return Short(f) if "summary.md" in last.get(fd, "") else f
    rig.mp.setattr(os, "open", op)
    rig.mp.setattr(os, "fdopen", fdo)
    assert rig.run() == 1
    names = os.listdir(rig.out)
    assert "summary.md" not in names and not [n for n in names if n.endswith(".part")]
    assert "manifest.json" in names and "regs.txt" in names


def test_script_field(rig):
    """Finding 8: the script is named by its file hash only, never a commit."""
    assert rig.run() == 0
    _, f, _ = rig.summary()
    h = hashlib.sha256(open(hd.__file__, "rb").read()).hexdigest()[:12]
    assert f["script"] == "file sha256 " + h


def test_plan_sends_nothing(rig, capsys):
    assert rig.run("--plan", receive=False) == 0
    assert not rig.log.exists()
    out = capsys.readouterr().out
    assert "dump_image" in out and "NOT ALLOWED" not in out and not os.path.exists(rig.out)


def test_allowlist():
    ok = ["init", "shutdown", "mdw 0xe000ed00", "mdw 0x58024400 256", "mdw 0x5802001c 3",
          "dump_image {/tmp/x/flash.bin} 0x08000000 0x200000"]
    bad = ["halt", "reset run", "resume", "mww 0x58024400 0x1", "mdw 0x58020018",
           "mdw 0x58020000 7", "mdw 0x58024400 257", "mdw 0x40003800", "mdh 0x1ff1e880",
           "dump_image {/tmp/x/a.bin} 0x08000000 0x100", "dump_image {/tmp/[x]} 0x08000000 0x200000",
           "flash write_image erase {/tmp/x} 0x08020000 bin", "reg pc", "echo [mww 0 0]"]
    assert all(hd.allowed(c) for c in ok) and not any(hd.allowed(c) for c in bad)


def test_shared_constants():
    spec = importlib.util.spec_from_file_location("swd_run", os.path.join(HERE, "..", "..", "tools", "swd", "run.py"))
    run = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(run)
    for n in ("FLASH_BASE", "SECTOR", "CPUID", "IDCODE", "OPTSR_CUR", "DEV_IDS", "V_MIN", "V_MAX",
              "IWDG1_SW_BIT", "SWAP_BANK_BIT", "DHCSR", "FLASH_REGS", "FLASH_REG_WORDS",
              "EXP_CACHE", "EXP_WORDS", "EEPROM_CACHE", "EEPROM_CACHE_SIZE", "STORE_BYTE",
              "BANK_CFG", "OPENOCD_CFG", "PROBE_CFG"):
        assert getattr(hd, n) == getattr(run, n), n


def test_ctrl_c_plain(rig, capsys):
    """Fix 2, item 1: Ctrl-C prints one plain line and the turn-off line, no traceback, and
    marks the private folder incomplete; before the folder is made, no folder is left."""
    real, n = hd.parse_reads, []

    def stop(out):
        n.append(1)
        if len(n) == 3:
            raise KeyboardInterrupt
        return real(out)
    rig.mp.setattr(hd, "parse_reads", stop)
    assert rig.run() == 130
    out = capsys.readouterr().out
    assert "stopped: nothing more was read" in out and "Turn the radio off and on now" in out
    assert "Traceback" not in out and "summary to post" not in out
    assert "isn't whole" in open(os.path.join(rig.out, "INCOMPLETE.txt")).read()

    def stop_now(out):
        raise KeyboardInterrupt
    rig.out = str(rig.tmp / "out2")
    rig.mp.setattr(hd, "parse_reads", stop_now)
    assert rig.run() == 130
    out = capsys.readouterr().out
    assert "stopped: nothing more was read" in out and not os.path.exists(rig.out)


def test_unexpected_error_plain(rig, capsys):
    """Fix 2, item 1: an unexpected exception prints one line with no full path, exits 1
    and marks the private folder incomplete."""
    far = str(rig.tmp / "deep" / "inside" / "thing.py")

    def boom(st):
        raise ZeroDivisionError("bad value in %s\nsecond line" % far)
    rig.mp.setattr(hd, "regs_text", boom)
    assert rig.run() == 1
    out = capsys.readouterr().out
    assert "Traceback" not in out and str(rig.tmp) not in out and "second line" not in out
    assert "error: ZeroDivisionError: bad value in thing.py" in out
    assert "Turn the radio off and on now" in out
    assert os.path.isfile(os.path.join(rig.out, "INCOMPLETE.txt"))


@pytest.mark.parametrize("v", ["3.2.1", "3.", ".5", "3,2", "x"])
def test_malformed_voltage(rig, capsys, v):
    """Fix 2, item 1: a malformed voltage line is refused with a plain line."""
    rig.mp.setenv("STANDIN_VOLTAGE", v)
    assert rig.run() == 2
    out = capsys.readouterr().out
    assert "refused: the probe gave a target voltage this script can't read" in out
    assert "Traceback" not in out and not os.path.exists(rig.out)


@pytest.mark.parametrize("form", [
    "[Errno 13] Permission denied: 'C:\\\\Users\\\\Name\\\\openpmr-hw-dump\\\\x'",
    "c:\\Users\\Name\\x", "C:/Users/Name/x", "c:/users/name\\x", "C:\\\\users/Name/x"])
def test_scrub_windows_forms(monkeypatch, form):
    """Fix 2, item 2: Windows paths as Python prints them in OSError messages."""
    real = os.path.expanduser
    monkeypatch.setattr(hd.os.path, "expanduser",
                        lambda p: "C:\\Users\\Name" if p == "~" else real(p))
    s = hd.scrub(form)
    assert "name" not in s.lower() and "~" in s and s.endswith("x'" if "'" in s else "x")


def test_flash_read_size_from_guards(rig):
    """Fix 2, item 3: the flash read is the size the guards read, from FLASH_SIZES; the
    1024 entry here is a test-only table entry."""
    rig.mp.setattr(hd, "FLASH_SIZES", {2048: 16 * hd.SECTOR, 1024: 8 * hd.SECTOR})
    rig.mp.setattr(hd, "DUMP_AREAS", hd.DUMP_AREAS | {(hd.FLASH_BASE, 8 * hd.SECTOR)})
    rig.words[hd.F_SIZE] = 0x0400
    rig.run()
    flash = [d for d in rig.dumps() if "flash.bin" in d]
    assert len(flash) == 1 and flash[0].endswith(" 0x08000000 0x100000")
    assert os.path.getsize(os.path.join(rig.out, "flash.bin")) == MiB


def test_jlink_full_run(rig, capsys):
    # --probe-type jlink: openocd's J-Link interface and SWD, the whole flash read and kept
    assert rig.run("--probe-type", "jlink") == 0
    out = capsys.readouterr().out.splitlines()
    assert out[0].startswith("guards ok: 3.21 V"), out
    argvs = [json.loads(line) for line in rig.log.read_text().splitlines()]
    assert len(argvs) == 4
    for argv in argvs:
        assert argv[:4] == ["-f", "interface/jlink.cfg", "-c", "transport select swd"], argv
        assert argv[4:len(hd.OPENOCD_CFG) + 2] == hd.OPENOCD_CFG[2:], argv
    with open(os.path.join(rig.out, "flash.bin"), "rb") as f:
        assert f.read() == bytes(rig.flash)
    _, f, names = rig.summary()
    assert names == fields_list("stock") and f["complete"] == "yes"
    assert f["probe"] == "J-Link EDU Mini V1" and f["voltage"] == "3.21 V"


@pytest.mark.parametrize("env,why", [
    (("STANDIN_MODE", "noprobe"), "the probe isn't answering (Error: No J-Link device found)"),
    (("STANDIN_VOLTAGE", "0.000"), "target voltage 0.00 V is outside 3.0-3.4 V"),
])
def test_jlink_refusals(rig, capsys, env, why):
    rig.mp.setenv(*env)
    assert rig.run("--probe-type", "jlink") == 2
    assert why in capsys.readouterr().out
    assert rig.dumps() == [] and len(rig.sessions()) == 1


def test_jlink_plan(rig, capsys):
    assert rig.run("--plan", "--probe-type", "jlink", receive=False) == 0
    assert not rig.log.exists()
    out = capsys.readouterr().out
    assert ("openocd arguments: -f interface/jlink.cfg -c transport select swd -c set DUAL_BANK 1 "
            "-f target/stm32h7x.cfg") in out
    assert rig.run("--plan", receive=False) == 0
    assert "openocd arguments: -f interface/stlink.cfg -c set DUAL_BANK 1" in capsys.readouterr().out

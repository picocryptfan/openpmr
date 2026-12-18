"""Tests for tools/swd/run.py against the stand-in openocd: no probe, no device."""

import glob
import hashlib
import importlib.util
import json
import os
import re
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import time
import types
import zlib
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
RUN = HERE / "run.py"
STANDIN = HERE / "standin_openocd.py"
FB, S = 0x08000000, 0x20000
STOCK_ROWS = ("stock-ram", "eeprom-cache", "tune", "keys", "save-poll")
FORBIDDEN = ("halt", "reset", "write", "erase", "mww", "mwb", "mwh", "load_image",
             "program", "resume", "step", "flash", "verify_image")


def pattern(seed):
    return b"".join(bytes([(17 * n + seed) & 0xFF]) * S for n in range(16))


def sector(data, n):
    return data[n * S:(n + 1) * S]


def make_elf(path, segs):
    """segs: (paddr, data or memsz int). An int makes a segment with no file bytes."""
    phoff, n = 52, len(segs)
    body, ph = b"", b""
    off = phoff + 32 * n
    for addr, d in segs:
        if isinstance(d, int):
            ph += struct.pack("<8I", 1, off, addr, addr, 0, d, 6, 4)
        else:
            ph += struct.pack("<8I", 1, off + len(body), addr, addr, len(d), len(d), 5, 4)
            body += d
    hdr = (b"\x7fELF\x01\x01\x01" + b"\0" * 9
           + struct.pack("<HHIIIIIHHHHHH", 2, 40, 1, 0x080202D9, phoff, 0, 0,
                         52, 32, n, 40, 0, 0))
    path.write_bytes(hdr + ph + body)
    return path


class Rig:
    def __init__(self, tmp):
        self.tmp = tmp
        bindir = tmp / "bin"
        bindir.mkdir()
        oc = bindir / "openocd"
        oc.write_text("#!/bin/sh\nexec %s -I %s \"$@\"\n"
                      % (shlex.quote(sys.executable), shlex.quote(str(STANDIN))))
        oc.chmod(0o755)
        self.bindir, self.proc = bindir, tmp / "proc"
        self.proc.mkdir()
        self.runs, self.log, self.memf = tmp / "runs", tmp / "openocd.log", tmp / "mem.json"
        self.mem = {"words": {}, "bytes": {}}
        self.backup = tmp / "flash_2M.bin"
        self.backup.write_bytes(pattern(0))
        self.flash = tmp / "device.bin"
        self.flash.write_bytes(pattern(0x5A))
        self.env = {}

    stock = "V3.7.2"      # the build the rows that read stock RAM are run for; None: no flag

    def run(self, *args):
        needs = args[0] in STOCK_ROWS or (args[0] == "watch" and "--set" in args
                                          and args[args.index("--set") + 1] in ("keys", "bt"))
        if needs and self.stock and "--stock" not in args:
            args = args + ("--stock", self.stock)
        p = subprocess.run(self.argv(*args), env=self.environ(), capture_output=True, text=True,
                           stdin=subprocess.DEVNULL, timeout=120)
        assert len(p.stdout.splitlines()) <= 20, p.stdout
        return p

    def argv(self, *args):
        return [sys.executable, "-I", str(getattr(self, "run_py", RUN)), *args, "--runs-dir", str(self.runs), "--backup", str(self.backup)]

    def environ(self):
        self.memf.write_text(json.dumps(self.mem))
        return dict(os.environ, PATH="%s:%s" % (self.bindir, os.environ["PATH"]),
                    PMR171_SWD_PROC=str(self.proc), STANDIN_LOG=str(self.log),
                    STANDIN_MEM=str(self.memf), STANDIN_FLASH=str(self.flash), **self.env)

    def calls(self):
        if not self.log.exists():
            return []
        out = []
        for line in self.log.read_text().splitlines():
            argv = json.loads(line)
            out.append([argv[i + 1] for i in range(len(argv) - 1)
                        if argv[i] == "-c" and not argv[i + 1].endswith("_port disabled")
                        and argv[i + 1] != "set DUAL_BANK 1"])
        return out

    def records(self):
        return sorted(p.name for p in self.runs.glob("*.txt")) if self.runs.exists() else []


@pytest.fixture
def rig(tmp_path):
    return Rig(tmp_path)


def dry(p, prefix):
    for line in p.stdout.splitlines():
        if line.startswith(prefix):
            return line[len(prefix):].split("; ")
    raise AssertionError(p.stdout)


GUARDS = ["init", "mdw 0xe000ed00", "mdw 0x5c001000", "mdw 0x5200201c", "shutdown"]
READ_ROWS = [("probe", []), ("gpio", ["--label", "rx"]), ("stock-ram", []), ("eeprom-cache", []),
             ("heartbeat", []), ("verify-app", []), ("tune", ["--label", "145"]),
             ("keys", ["--label", "band"]), ("encoder", ["--label", "cw"]),
             ("audio", ["--label", "rx"])]
PD_IDR = "mdw 0x58020c10"
KEY_READ = (["mdw 0x2405d988", "mdw 0x58000088"]
            + ["mdw 0x%08x" % (0x58020010 + 0x400 * i) for i in (1, 2, 3, 4, 6, 7, 8)]
            + ["mdw 0x24000b20 8"])
DMA_READ = ["mdw 0x40020440 4", "mdw 0x400204a0 4"]


# Command lists

def test_dry_run_read_rows(rig):
    want = {
        "probe": ["(guards only)"],
        "gpio": (["init", "mdw 0x580244e0", "mdw 0x58000088"]
                 + ["mdw 0x%08x 10" % (0x58020000 + 0x400 * i) for i in range(11)]
                 + ["mdw 0x40003800 4", "shutdown"]),
        "stock-ram": ["init", "mdw 0x24000b20 8", "mdw 0x24000ca4 48", "mdw 0x40003800 4",
                      "mdb 0x2405d96f 1", "mdb 0x2405d942 1", "mdb 0x2405d95d 1",
                      "mdb 0x2405e1ec 1", "mdb 0x24016f8c 1", "shutdown"],
        "eeprom-cache": ["init", "mdb 0x2405d5ee 1",
                         "dump_image {<tmp>/eeprom-cache-1.bin} 0x2405d994 0x49a",
                         "dump_image {<tmp>/eeprom-cache-2.bin} 0x2405d994 0x49a",
                         "mdb 0x2405d5ee 1", "shutdown"],
        "heartbeat": ["init", "mdw 0x20000000 11", "sleep 1000", "mdw 0x20000000 11",
                      "mdw 0xe000edf0", "mdw 0xe000101c", "mdw 0xe000101c", "mdw 0xe000101c",
                      "shutdown"],
        "verify-app": ["init", "dump_image {<tmp>/app-readback.bin} 0x08020000 0x120000",
                       "shutdown"],
        "tune": ["init", "mdw 0x24000b20 8", "mdw 0x2405d208 9", "mdw 0x40013400 4",
                 "mdw 0x2405d3ec", "mdw 0x2405d598", "mdb 0x2405d3bd 1", "mdb 0x2405d3bf 1",
                 "mdb 0x2405d453 1", "mdb 0x2405d586 1", "mdb 0x2405d96f 1",
                 "mdb 0x2405d942 1", "mdb 0x2405d95d 1", "mdb 0x2405e1ec 1",
                 "mdb 0x2405e1ed 1", "mdb 0x24016f8c 1", "mdb 0x2400dd04 1",
                 "mdb 0x2400dd0c 1", "mdb 0x2400dd18 1", "mdb 0x30000fdd 1", "shutdown"],
        "keys": ["init"] + KEY_READ + ["sleep 500"] + KEY_READ + ["shutdown"],
        "encoder": ["init"] + [PD_IDR] * 1500 + ["shutdown"],
        "audio": (["init", "mdw 0x40015c00", "mdw 0x40015c04 4", "mdw 0x40015c24 4",
                   "mdw 0x40020828", "mdw 0x40020838"] + DMA_READ + ["sleep 100"] + DMA_READ
                  + ["shutdown"]),
    }
    for row, extra in READ_ROWS:
        p = rig.run(row, *extra, "--dry-run")
        assert p.returncode == 0, p.stdout
        assert dry(p, "guards: ") == GUARDS
        assert dry(p, "row %s: " % row) == want[row]
    assert rig.calls() == [] and rig.records() == []


def test_dry_run_write_rows(rig):
    (rig.runs).mkdir()
    (rig.runs / "backup.sha256").write_text(hashlib.sha256(pattern(0)).hexdigest() + "\n")
    p = rig.run("restore-app", "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "row restore-app: ") == [
        "init", "reset halt",
        "mww 0x58004800 0x0000aaaa",
        "flash write_image erase {<tmp>/write-0.bin} 0x08020000 bin",
        "verify_image {<tmp>/write-0.bin} 0x08020000 bin",
        "mww 0x58004800 0x0000aaaa",
        "flash write_image erase {<tmp>/write-1.bin} 0x08100000 bin",
        "verify_image {<tmp>/write-1.bin} 0x08100000 bin",
        "dump_image {<tmp>/readback-0.bin} 0x08020000 0xe0000",
        "dump_image {<tmp>/readback-1.bin} 0x08100000 0x40000",
        "reset run", "shutdown"]
    assert dry(p, "reads before the write: ") == WRITE_READS
    elf = make_elf(rig.tmp / "boot.elf", [(0x08020000, b"\x01" * 10836), (0x20000000, 40)])
    p = rig.run("flash-boot-test", str(elf), "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "row flash-boot-test: ") == [
        "init", "reset halt",
        "mww 0x58004800 0x0000aaaa",
        "flash write_image erase {<tmp>/write-0.bin} 0x08020000 bin",
        "verify_image {<tmp>/write-0.bin} 0x08020000 bin",
        "dump_image {<tmp>/readback-0.bin} 0x08020000 0x2a54",
        "reset run", "shutdown"]
    assert rig.calls() == []


def test_read_rows_never_halt_or_write(rig):
    rig.flash.write_bytes(pattern(0))
    rig.mem["bytes"]["0x2405d5ee"] = 0xAA
    cache_bytes(rig, 0)                              # a header the stock's copy writes
    for row, extra in READ_ROWS:
        p = rig.run(row, *extra)
        assert p.returncode in (0, 3), p.stdout
    calls = rig.calls()
    assert len(calls) == 2 * len(READ_ROWS) - 1      # probe has no second session
    for cmds in calls:
        for c in cmds:
            assert not any(f in c.split(" {")[0] for f in FORBIDDEN), c
    assert rig.flash.read_bytes() == pattern(0)


# Guards

@pytest.mark.parametrize("setup,reason,sessions", [
    ({"proc": "openocd"}, "another openocd is running (pid 4242)", 0),
    ({"STANDIN_MODE": "noprobe"}, "probe not answering: Error: open failed", 1),
    ({"STANDIN_VOLTAGE": "0.021"}, "target voltage 0.02 V outside 3.0-3.4 V", 1),
    ({"STANDIN_VOLTAGE": "2.95"}, "target voltage 2.95 V outside", 1),
    ({"STANDIN_VOLTAGE": "3.61"}, "target voltage 3.61 V outside", 1),
    ({"STANDIN_MODE": "notarget"}, "target not answering: Error: init mode failed", 1),
    ({"0xe000ed00": 0x410FC241}, "core is not a Cortex-M7 (CPUID 0x410fc241)", 1),
    ({"0x5c001000": 0x10016480}, "device ID is not an STM32H74x/75x (DBGMCU_IDC 0x10016480)", 1),
])
def test_guard_refusals(rig, setup, reason, sessions):
    for k, v in setup.items():
        if k == "proc":
            (rig.proc / "4242").mkdir()
            (rig.proc / "4242" / "comm").write_text(v + "\n")
        elif k.startswith("0x"):
            rig.mem["words"][k] = v
        else:
            rig.env[k] = v
    for row, extra in READ_ROWS[:2]:
        rig.log.unlink(missing_ok=True)
        p = rig.run(row, *extra)
        assert p.returncode == 2, p.stdout
        assert "refused: " + reason in p.stdout
        assert len(rig.calls()) == sessions
    assert len(rig.records()) == 2


def test_other_process_names_pass(rig):
    (rig.proc / "77").mkdir()
    (rig.proc / "77" / "comm").write_text("openocd-wrapper\n")
    assert rig.run("probe").returncode == 0


def test_rdp_printed_and_flash_rows_need_level_0(rig):
    p = rig.run("probe")
    assert p.returncode == 0
    assert ("guards ok: 3.21 V, Cortex-M7 r1p1, dev 0x450 rev 0x2003 "
            "(STM32H742/743/753/750), RDP level 0 (0xaa)") in p.stdout
    rig.mem["words"]["0x5200201c"] = 0x0BC6BBF0
    p = rig.run("probe")
    assert p.returncode == 0 and "RDP level 1 (0xbb)" in p.stdout
    rig.log.unlink()
    p = rig.run("verify-app")
    assert p.returncode == 2 and "refused: readout protection level 1" in p.stdout
    assert len(rig.calls()) == 1
    rig.mem["words"]["0x5200201c"] = 0x0BC6CCF0
    assert "RDP level 2 (0xcc)" in rig.run("probe").stdout


# Write rows: --write, the sector bound, the backup hash

def record_hash(rig):
    rig.flash.write_bytes(pattern(0))
    assert rig.run("verify-app").returncode == 0
    rig.log.unlink()


def test_write_rows_need_write(rig):
    record_hash(rig)
    elf = make_elf(rig.tmp / "boot.elf", [(0x08020000, b"\x01" * 64)])
    for args in (["restore-app"], ["flash-boot-test", str(elf)]):
        p = rig.run(*args)
        assert p.returncode == 2 and "it needs --write" in p.stdout, p.stdout
    assert rig.calls() == []


@pytest.mark.parametrize("segs,reason", [
    ([(0x08000000, b"\x01" * 64)], "0x08000000-0x0800003f is outside sectors 1-13"),
    ([(0x08020000, b"\x01" * 64), (0x08000100, b"\x02" * 4)], "0x08000100"),
    ([(0x08020000, b"\x01" * 64), (0x081BFFF0, b"\x02" * 32)], "0x081bfff0-0x081c000f"),
    ([(0x08020000, b"\x01" * 64), (0x081E0000, b"\x02" * 4)], "0x081e0000"),
    ([(0x08020000, b"\x01" * 64), (0x24000000, b"\x02" * 4)], "0x24000000"),
    ([(0x08040000, b"\x01" * 64)], "image starts at 0x08040000, not 0x08020000"),
])
def test_sector_bound_refused_before_openocd(rig, segs, reason):
    record_hash(rig)
    before = rig.flash.read_bytes()
    elf = make_elf(rig.tmp / "bad.elf", segs)
    for extra in (["--write"], ["--write", "--dry-run"]):
        p = rig.run("flash-boot-test", str(elf), *extra)
        assert p.returncode == 2 and reason in p.stdout, p.stdout
    assert rig.calls() == [] and rig.flash.read_bytes() == before


def test_not_an_elf_refused(rig):
    record_hash(rig)
    bad = rig.tmp / "x.elf"
    bad.write_bytes(b"\x00" * 100)
    p = rig.run("flash-boot-test", str(bad), "--write")
    assert p.returncode == 2 and "not a 32-bit little-endian ELF" in p.stdout
    assert rig.calls() == []


def test_backup_hash_required_and_checked(rig):
    p = rig.run("restore-app", "--write")
    assert p.returncode == 2 and "run verify-app first" in p.stdout
    assert rig.calls() == []
    record_hash(rig)
    rig.backup.write_bytes(pattern(1))
    for args in (["restore-app", "--write"], ["verify-app"]):
        p = rig.run(*args)
        assert p.returncode == 2 and "recorded at its first read" in p.stdout, p.stdout
    assert rig.calls() == []


def test_backup_size_checked(rig):
    rig.backup.write_bytes(b"\xff" * 1000)
    p = rig.run("verify-app")
    assert p.returncode == 2 and "backup is 1000 bytes" in p.stdout


# Rows against the stand-in

def test_verify_app_match_and_mismatch(rig):
    p = rig.run("verify-app")
    assert p.returncode == 3 and "sectors 1, 2, 3, 4, 5, 6, 7, 8, 9 differ" in p.stdout
    assert (rig.runs / "backup.sha256").read_text().startswith(
        hashlib.sha256(pattern(0)).hexdigest())
    rig.flash.write_bytes(pattern(0))
    p = rig.run("verify-app")
    assert p.returncode == 0 and "sectors 1-9 match the backup" in p.stdout
    recs = rig.records()
    assert len(recs) == 2 and all(n.endswith("Z-verify-app.txt") or ".2-verify-app" in n for n in recs)


def test_restore_app(rig):
    record_hash(rig)
    dev = bytearray(pattern(0x5A))
    rig.flash.write_bytes(dev)
    p = rig.run("restore-app", "--write")
    assert p.returncode == 0, p.stdout
    assert "stock app restored and verified" in p.stdout
    got, bk = rig.flash.read_bytes(), pattern(0)
    for n in range(16):
        assert sector(got, n) == (sector(bk, n) if 1 <= n <= 9 else sector(bytes(dev), n)), n
    assert rig.calls()[1] == WRITE_READS
    cmds = rig.calls()[2]
    assert cmds[:2] == ["init", "reset halt"] and cmds[-2:] == ["reset run", "shutdown"]


def test_restore_verify_failure(rig):
    record_hash(rig)
    rig.flash.write_bytes(pattern(0x5A))
    rig.env["STANDIN_BAD_WRITE"] = "1"
    p = rig.run("restore-app", "--write")
    assert p.returncode == 3 and "openocd failed: Error: checksum mismatch" in p.stdout
    assert "run restore-app --write" in p.stdout


def test_flash_boot_test(rig):
    record_hash(rig)
    before = rig.flash.read_bytes()
    code = bytes(range(256)) * 42 + b"\xab" * 84
    elf = make_elf(rig.tmp / "boot.elf", [(0x08020000, code[:10824]),
                                          (0x08020000 + 10824, code[10824:]),
                                          (0x20000000, 40)])
    p = rig.run("flash-boot-test", str(elf), "--write")
    assert p.returncode == 0, p.stdout
    assert "0x08020000 +0x2a54 (sectors 1): read back ok" in p.stdout
    got = rig.flash.read_bytes()
    assert sector(got, 1) == code + b"\xff" * (S - len(code))
    for n in range(16):
        if n != 1:
            assert sector(got, n) == sector(before, n), n
    writes = [c for c in rig.calls()[2] if c.startswith("flash write_image")]
    assert len(writes) == 1


KICK = "mww 0x58004800 0x0000aaaa"
WRITE_READS = ["init", "mdw 0x20000000 11", "mdw 0x2001ff00 4", "mdw 0x580244d0", "shutdown"]


def write_args(rig, row):
    if row != "flash-boot-test":
        return [row, "--write"]
    return [row, str(make_elf(rig.tmp / "boot.elf", [(0x08020000, b"\x01" * 100)])), "--write"]


@pytest.mark.parametrize("row", ["restore-app", "restore-store", "flash-boot-test"])
def test_write_rows_read_refresh_then_program(rig, row):
    """Reads before anything runs the loader; a refresh just before each program step."""
    record_hash(rig)
    p = rig.run(*write_args(rig, row))
    assert p.returncode == 0, p.stdout
    assert rig.calls()[1] == WRITE_READS
    cmds = rig.calls()[2]
    writes = [i for i, c in enumerate(cmds) if c.startswith("flash write_image")]
    assert cmds[:3] == ["init", "reset halt", KICK] and not [c for c in cmds if c.startswith("md")]
    assert "RCC_RSR 0x00000000: IWDG1RSTF clear" in p.stdout
    assert writes and all(cmds[i - 1] == KICK for i in writes)
    assert cmds.count(KICK) == len(writes)
    assert not [c for c in cmds if c.startswith("mww") and c != KICK]
    assert "power the radio off" not in p.stdout


@pytest.mark.parametrize("row", ["restore-app", "restore-store", "flash-boot-test"])
def test_write_rows_after_fault(rig, row):
    """The mark: never refused, the reads saved in the record, then power off and on."""
    record_hash(rig)
    hb(rig, **{"0x20000010": 0xFA17FA17, "0x20000014": 0x08020ABC, "0x2001ff0c": 0x31474457})
    p = rig.run(*write_args(rig, row))
    assert p.returncode == 0, p.stdout
    assert "and verified; core reset and running" in p.stdout
    assert "watchdog mark WDG1 set" in p.stdout
    assert p.stdout.splitlines()[-2].startswith("power the radio off and on now"), p.stdout  # then the record line
    rec = "".join(f.read_text() for f in rig.runs.glob("*.txt"))
    assert "heartbeat and fault record 0x20000000: 31373150 00000006" in rec
    assert "fa17fa17 08020abc" in rec and "DTCM 0x2001ff00: " in rec and "31474457" in rec


def test_write_row_failure_after_fault(rig):
    record_hash(rig)
    rig.mem["words"]["0x2001ff0c"] = 0x31474457
    rig.env["STANDIN_BAD_WRITE"] = "1"
    p = rig.run("restore-app", "--write")
    assert p.returncode == 3 and "run restore-app --write" in p.stdout
    assert p.stdout.splitlines()[-2].startswith("power the radio off and on now"), p.stdout  # then the record line


def test_write_runs_after_a_failed_read_session(rig):
    record_hash(rig)
    rig.env["STANDIN_FAIL_AT"] = "mdw 0x20000000"
    p = rig.run("restore-app", "--write")
    assert p.returncode == 0, p.stdout
    assert ("the read session before the write failed (Error: stand-in failure at "
            "mdw 0x20000000 11); going on to the write") in p.stdout, p.stdout
    assert "restore-app: stock app restored and verified" in p.stdout
    assert len(rig.calls()) == 3 and rig.calls()[1] == WRITE_READS
    assert sector(rig.flash.read_bytes(), 1) == sector(pattern(0), 1)


def test_restore_store_runs_after_a_failed_read_session(rig):
    record_hash(rig)
    rig.env["STANDIN_FAIL_AT"] = "mdw 0x2001ff00"
    p = rig.run("restore-store", "--write")
    assert p.returncode == 0, p.stdout
    assert ("the read session before the write failed (Error: stand-in failure at "
            "mdw 0x2001ff00 4); going on to the write") in p.stdout, p.stdout
    assert "restore-store: stock stores (sectors 10-13) restored and verified" in p.stdout
    assert len(rig.calls()) == 3


@pytest.mark.parametrize("fail,why", [
    ("mdw 0x20000000", "the read session before the write failed (Error: stand-in failure at "
     "mdw 0x20000000 11)"),
    ("mdw 0x2001ff00", "the read session before the write failed (Error: stand-in failure at "
     "mdw 0x2001ff00 4)"),
    ("mdw 0x580244d0", "the read session before the write failed (Error: stand-in failure at "
     "mdw 0x580244d0)")])
def test_flash_boot_test_stops_after_a_failed_read_session(rig, fail, why):
    """No image over a link that just failed, with IWDG1RSTF unknown: one line, exit 3."""
    record_hash(rig)
    rig.env["STANDIN_FAIL_AT"] = fail
    before = rig.flash.read_bytes()
    p = rig.run(*write_args(rig, "flash-boot-test"))
    assert p.returncode == 3, p.stdout
    last = [l for l in p.stdout.splitlines() if l.startswith("flash-boot-test: ")]
    assert last == ["flash-boot-test: %s: nothing written; check the link with probe, then run "
                    "flash-boot-test ELF --write again" % why], p.stdout
    assert "going on" not in p.stdout, p.stdout
    assert len(rig.calls()) == 2 and rig.flash.read_bytes() == before


def test_flash_boot_test_stops_when_only_rsr_is_missing():
    """The session passed but RCC_RSR isn't in its output: still nothing written."""
    run = load_run()
    sent = []
    run.check_ops = lambda *a: None
    run.openocd = lambda cmds, t, rec, what: (sent.append(cmds), (0, ""))[1]
    run.parse_reads = lambda out: {}
    run.words_at = lambda reads, addr, n: None if addr == run.RCC_RSR else [0] * n
    rc, lines = run.run_write("flash-boot-test", ["init", "shutdown"], {"chunks": []}, Rec())
    assert rc == 3 and len(sent) == 1, lines
    assert lines[-1] == ("flash-boot-test: RCC_RSR not read, so a watchdog reset since power-on "
                         "can't be ruled out: nothing written; check the link with probe, then "
                         "run flash-boot-test ELF --write again"), lines
    assert "unknown; nothing written" in lines[-2], lines


class Rec:
    def add(self, *lines):
        pass


@pytest.mark.parametrize("chunks,todo", [
    ([(0x08020000, b"\1" * 0xa0000)], "run restore-app --write"),                 # sectors 1-5
    ([(0x08140000, b"\1" * 100)], "run restore-store --write"),                   # sector 10
    ([(0x08020000, b"\1" * 100), (0x08140000, b"\1" * 100)],
     "run restore-store --write then restore-app --write")])                     # 1 and 10
def test_readback_differs_names_the_restore_by_sectors(chunks, todo):
    run = load_run()
    run.write_before = lambda row, rec: ([], False, False, None)
    run.check_ops = lambda *a: None
    ctx = {"chunks": [(a, d, "/t/w%d.bin" % i, "") for i, (a, d) in enumerate(chunks)]}
    run.openocd = lambda cmds, t, rec, what: (0, "".join(       # every write landed
        "wrote %d bytes from file %s\n" % (len(d), f) for _, d, f, _ in ctx["chunks"]))
    run.read_file = lambda path: b"\0"
    rc, lines = run.run_write("flash-boot-test", [], ctx, Rec())
    assert rc == 3 and lines[-1] == "flash-boot-test: readback differs; " + todo, lines


@pytest.mark.parametrize("row", ["restore-app", "restore-store", "flash-boot-test"])
def test_write_rows_stop_after_a_watchdog_reset(rig, row):
    record_hash(rig)
    rig.mem["words"][RSR] = 0x04000000
    before = rig.flash.read_bytes()
    p = rig.run(*write_args(rig, row))
    assert p.returncode == 3, p.stdout
    assert ("%s: RCC_RSR shows a watchdog reset (IWDG1RSTF) since power-on: nothing written; "
            "power the radio off and on, then run %s again"
            % (row, "flash-boot-test ELF --write" if row == "flash-boot-test"
               else row + " --write")) in p.stdout, p.stdout
    assert len(rig.calls()) == 2 and rig.flash.read_bytes() == before


def test_write_runs_when_rsr_unknown(rig):
    record_hash(rig)
    rig.env["STANDIN_FAIL_AT"] = "mdw 0x580244d0"
    p = rig.run("restore-store", "--write")
    assert p.returncode == 0, p.stdout
    assert "RCC_RSR not read: whether the IWDG reset the radio since power-on is unknown; " \
        "going on" in p.stdout, p.stdout
    assert "before the write: DTCM 0x2001ff00: " in p.stdout and len(rig.calls()) == 3


@pytest.mark.parametrize("row,fail,line", [
    ("restore-store", "reset halt", "no write confirmed; an erase of sectors 10,11,12,13 may "
     "have begun: the core may be left halted with a part-written image; run restore-store --write"),
    ("flash-boot-test", "mww 0x58004800", "no write confirmed; an erase of sectors 1 may have "
     "begun: the core may be left halted with a part-written image; run restore-app --write"),
    ("restore-app", "flash write_image", "no write confirmed; an erase of sectors 1,2,3,4,5,6,7,"
     "8,9 may have begun: the core may be left halted with a part-written image; run "
     "restore-app --write"),
    ("restore-store", "verify_image", "an erase or write of sectors 10,11,12,13 began: the core "
     "may be left halted with a part-written image; run restore-store --write"),
    ("restore-app", "verify_image", "an erase or write of sectors 1,2,3,4,5,6,7,8,9 began: the core "
     "may be left halted with a part-written image; run restore-app --write"),
    ("flash-boot-test", "dump_image", "an erase or write of sectors 1 began: the core may be "
     "left halted with a part-written image; run restore-app --write")])
def test_write_failure_names_the_next_row(rig, row, fail, line):
    record_hash(rig)
    rig.env["STANDIN_FAIL_AT"] = fail
    p = rig.run(*write_args(rig, row))
    assert p.returncode == 3 and line in p.stdout, p.stdout
    assert "restore-app" not in p.stdout or row != "restore-store", p.stdout


def test_write_failure_across_both_regions():
    run = load_run()
    ctx = {"chunks": [(0x08120000, b"\0" * 0x40000, "", "")]}       # sectors 9 and 10
    out = "wrote 262144 bytes from file /t/w.bin in 2.1s (121.9 KiB/s)\nError: x\n"
    line = run.next_after_failure("flash-boot-test", ctx, out)
    assert line.startswith("an erase or write of sectors 9,10 began"), line
    assert line.endswith("run restore-store --write then restore-app --write"), line
    line = run.next_after_failure("flash-boot-test", ctx, "Error: x\n")
    assert line.startswith("no write confirmed; an erase of sectors 9,10 may have begun"), line
    assert line.endswith("run restore-store --write then restore-app --write"), line


def test_write_rows_send_only_the_refresh():
    run = load_run()
    for bad in ("mww 0x58004800 0x0000cccc", "mww 0x58004800 0x00005555", "mww 0x08020000 0",
                "mww 0x52002008 0"):
        with pytest.raises(run.Refused):
            run.check_ops("restore-app", ["init", "reset halt", bad, "shutdown"])
    run.check_ops("restore-app", ["init", "reset halt", KICK, "shutdown"])


def hb(rig, **w):
    base = {"0x20000000": 0x31373150, "0x20000004": 6, "0x20000008": [100, 140],
            "0x2000000c": [5000, 6000], "0x20000010": 0}
    base.update(w)
    rig.mem["words"].update(base)


def test_heartbeat_running(rig):
    hb(rig)
    p = rig.run("heartbeat")
    assert p.returncode == 0, p.stdout
    assert "magic ok, stage 6 looping" in p.stdout
    assert "loop counter 100 -> 140 (moving), tick 5000 -> 6000 ms" in p.stdout
    assert "verdict: running" in p.stdout


def test_heartbeat_fault_and_stopped(rig):
    hb(rig, **{"0x20000010": 0xFA17FA17, "0x20000014": 0x08020ABC, "0x20000008": 7})
    p = rig.run("heartbeat")
    assert p.returncode == 3
    assert "fault: PC 0x08020abc" in p.stdout and "(stopped)" in p.stdout
    hb(rig, **{"0x20000004": 0xEE000002, "0x20000010": 0})
    p = rig.run("heartbeat")
    assert p.returncode == 3 and "failed at stage 2 (clocks)" in p.stdout
    rig.mem["words"]["0x20000000"] = 0xFFFFFFFF
    p = rig.run("heartbeat")
    assert p.returncode == 3 and "no magic (0xffffffff)" in p.stdout


def test_gpio_label_and_decode(rig):
    assert "needs --label" in rig.run("gpio").stdout
    assert "label must be" in rig.run("gpio", "--label", "R X").stdout
    rig.mem["words"].update({"0x580244e0": 0x1FF, "0x58020400": 0xFFFFFFF7,
                             "0x58020414": 0x1202, "0x58020410": 0x1003,
                             "0x40003800": 0x1, "0x40003808": 0x30070007, "0x4000380c": 0x84400000})
    p = rig.run("gpio", "--label", "tx")
    assert p.returncode == 0, p.stdout
    assert "PB fffffff7 00000000 00000000 1202 1003" in p.stdout
    assert "PJ 00000000 00000000 00000000 0000 0000 (clock off)" in p.stdout
    rec = [n for n in rig.records() if n.endswith("-gpio-tx.txt")]
    assert len(rec) == 1
    text = (rig.runs / rec[0]).read_text()
    assert "PB1: out af0 odr 1 idr 1" in text and "PB12: analog af0 odr 1 idr 1" in text
    spi = "SPI2 CR1 00000001 CFG1 30070007 CFG2 84400000: SPE 1, AFCNTR 1, SSM 1, MASTER 1, mode 0, MBR /16"
    assert spi in p.stdout and spi in text, p.stdout


def test_stock_ram_decode(rig):
    rig.mem["words"].update({"0x24000b20": 0x12345678, "0x40003808": 0x30070007,
                             "0x24000ca4": 0x002001F6})
    rig.mem["bytes"]["0x2405d96f"] = 0x5A
    p = rig.run("stock-ram")
    assert p.returncode == 0, p.stdout
    assert "expanders 0-7 (0x24000b20): 12345678 00000000" in p.stdout
    assert "  0: 002001f6 00000000" in p.stdout
    assert "CFG1 30070007 (clock /16, 8-bit)" in p.stdout
    assert "2405d96f=5a" in p.stdout


def test_wrong_file_arguments(rig):
    assert "only flash-boot-test, diag, key-code and core-state take a file" in rig.run("probe", "x.elf").stdout
    assert "needs an ELF file" in rig.run("flash-boot-test", "--write").stdout


# eeprom-cache

STORE = "0x2405d5ee"


def cache_bytes(rig, seed, header=(15, 0x00)):
    want = bytes(header) + bytes((seed + 7 * i) & 0xFF for i in range(2, 0x49A))
    for i, b in enumerate(want):
        rig.mem["bytes"]["0x%08x" % (0x2405D994 + i)] = b
    return want


@pytest.mark.parametrize("store,state", [(0xAA, "a save is using the copy"),
                                         (0x00, "settings go to the chip")])
def test_eeprom_cache_saved(rig, store, state):
    rig.mem["bytes"][STORE] = store
    want = cache_bytes(rig, 0x3C)
    p = rig.run("eeprom-cache")
    assert p.returncode == 0, p.stdout
    h = hashlib.sha256(want).hexdigest()
    assert "store byte (0x2405d5ee): %02x before, %02x after" % (store, store) in p.stdout
    assert "store state: %s" % state in p.stdout
    assert "cache header type: 15" in p.stdout
    assert "eeprom-cache: 1178 bytes from 0x2405d994, sha256 %s" % h in p.stdout
    bins = list(rig.runs.glob("*-eeprom-cache.bin"))
    assert len(bins) == 1 and bins[0].read_bytes() == want
    assert oct(bins[0].stat().st_mode & 0o777) == "0o600"
    # the values stay in the binary: neither the summary nor the record shows them
    rec = (rig.runs / rig.records()[0]).read_text()
    for text in (p.stdout, rec):
        assert want[2:10].hex() not in text.replace(" ", "")
    for cmds in rig.calls():
        for c in cmds:
            assert not any(f in c.split(" {")[0] for f in FORBIDDEN), c


@pytest.mark.parametrize("store,line,code", [
    (0x05, "refused: the store byte is the store's error state", 2),
    (0xFF, "refused: the store byte is the flash store", 2),
    (0x10, "refused: the store byte is not a state the stock sets", 2),
    ([0x00, 0xAA], "refused: the store byte changed between its reads", 2),
    ([0xAA, 0x00], "refused: the store byte changed between its reads", 2),
])
def test_eeprom_cache_refused_on_store_byte(rig, store, line, code):
    rig.mem["bytes"][STORE] = store
    cache_bytes(rig, 1)
    p = rig.run("eeprom-cache")
    assert p.returncode == code and line in p.stdout, p.stdout
    assert not list(rig.runs.glob("*.bin"))


@pytest.mark.parametrize("header,line", [
    ((0, 0), "refused: the cache header's type isn't a usable EEPROM type"),
    ((14, 0), "refused: the cache header's type isn't a usable EEPROM type"),
    ((15, 0xAA), "refused: the cache header's store byte isn't 0x00"),
])
def test_eeprom_cache_refused_on_header(rig, header, line):
    rig.mem["bytes"][STORE] = 0x00
    cache_bytes(rig, 1, header)
    p = rig.run("eeprom-cache")
    assert p.returncode == 2 and line in p.stdout, p.stdout
    assert not list(rig.runs.glob("*.bin"))


def test_eeprom_cache_changed_between_reads(rig):
    rig.mem["bytes"][STORE] = 0xAA
    rig.mem["bytes"]["0x2405d994"] = [0x11, 0x22]
    p = rig.run("eeprom-cache")
    assert p.returncode == 3 and "changed between its two reads; nothing saved" in p.stdout
    assert not list(rig.runs.glob("*.bin"))


# Receive-state rows (swd-reads)

def load_run():
    spec = importlib.util.spec_from_file_location("swd_run", RUN)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


BAD = ["halt", "reset halt", "reset run", "resume", "step", "mww 0x24000b20 0",
       "mwb 0x24000b20 0", "mwh 0x24000b20 0", "load_image {x.bin} 0x24000000",
       "flash write_image erase {x.bin} 0x08020000 bin", "verify_image {x.bin}",
       "mdw 0x24000b20; halt", "mdw 0x24000b20 [mww 0x24000b20 0]", "mdw 0x24000b20 1\nhalt",
       "mdb 0x2405d3bf 1;reset halt", "sleep 10; reset", "echo {a}; halt", "echo [halt]",
       "dump_image {x.bin} 0x24000000 0x10; halt", "mdw $a", "init; halt"]


def test_new_rows_refuse_writes_and_halts():
    run = load_run()
    for row in ("tune", "keys", "encoder", "audio", "gpio", "stock-ram", "heartbeat"):
        label = {"encoder": "cw"}.get(row, "rx")
        args = types.SimpleNamespace(row=row, label=label, write=False, elf=None, backup=None, stock="V3.7.2")
        cmds, _ = run.prepare(args, "<tmp>", True)
        run.check_ops(row, cmds)                   # the row's own commands pass
        for c in BAD:
            with pytest.raises(run.Refused):
                run.check_ops(row, cmds[:-1] + [c, "shutdown"])


@pytest.mark.parametrize("args,reason", [
    (["tune"], "tune needs --label"), (["keys"], "keys needs --label"),
    (["audio"], "audio needs --label"), (["encoder", "--label", "up"], "cw or --label ccw"),
    (["tune", "--label", "7.1"], "label must be lower-case")])
def test_new_rows_label_checks(rig, args, reason):
    p = rig.run(*args)
    assert p.returncode == 2 and reason in p.stdout, p.stdout
    assert rig.calls() == []


def test_tune_decode(rig):
    rig.mem["words"].update({"0x24000b2c": 0x0C000446, "0x24000b30": 0x81480048,
                             "0x2405d20c": 0x00A1B2C3, "0x2405d228": 0x01000000,
                             "0x40013408": 0x10070007, "0x2405d3ec": 45000000})
    rig.mem["bytes"].update({"0x2405d3bf": 1, "0x30000fdd": 1, "0x2405d96f": 2})
    p = rig.run("tune", "--label", "145-b")
    assert p.returncode == 0, p.stdout
    assert p.stdout.startswith("set: stock firmware in receive, tuned")
    assert "tune 145-b: expanders 0-7: 00000000 00000000 00000000 0c000446 81480048" in p.stdout
    assert "exp 3 (hi): bit 2 0, bit 3 0, bit 10 1, strobe 11 1, relay 0" in p.stdout
    assert "exp 4 (hi): pins 15 7 8 = 1 0 1, pins 9-12 = 0x0" in p.stdout
    assert "SPI4 obj +04-+1c: 00a1b2c3 00000000" in p.stdout
    assert "+20 00, +23 01; SPI4 CR1 00000000 CFG1 10070007 (clock /4, 8-bit)" in p.stdout
    assert "A/B 01" in p.stdout and "var A 02" in p.stdout
    assert "A/B saved copy 01; TX IF 45000000 Hz" in p.stdout
    assert any(n.endswith("-tune-145-b.txt") for n in rig.records())


def test_keys_decode_and_unsteady(rig):
    rig.mem["words"].update({"0x2405d988": 1 << 3 | 1 << 21 | 1 << 9, "0x58020410": 0xFFFB})
    p = rig.run("keys", "--label", "band")
    assert p.returncode == 0, p.stdout
    assert "key map 00200208 then 00200208: bits 3 band, 9 (unnamed), 21 digit 2" in p.stdout
    assert "IDR PB fffb PC 0000" in p.stdout
    rig.mem["words"]["0x2405d988"] = [0, 1 << 10]
    p = rig.run("keys", "--label", "menu")
    assert p.returncode == 3 and "FAIL: the reads 0.5 s apart differ" in p.stdout, p.stdout


def test_encoder_decode(rig):
    turn = [0x30] * 40 + [0x10] * 30 + [0x00] * 30 + [0x20] * 30 + [0x30]
    rig.mem["words"]["0x58020c10"] = turn
    p = rig.run("encoder", "--label", "cw")
    assert p.returncode == 0, p.stdout
    assert "turn now: one detent cw" in p.stdout
    assert "1500 samples, A (PD4) 11 first, 11 last" in p.stdout
    assert "A edges 2, B edges 2, the stock's count +2, skipped states 0" in p.stdout
    rig.mem["words"]["0x58020c10"] = [0x30] * 10 + [0x00]
    p = rig.run("encoder", "--label", "ccw")
    assert p.returncode == 3 and "states skipped between samples" in p.stdout, p.stdout
    rig.mem["words"]["0x58020c10"] = 0x30
    p = rig.run("encoder", "--label", "ccw")
    assert p.returncode == 3 and "no A edge seen" in p.stdout, p.stdout


def test_audio_decode(rig):
    rig.mem["words"].update({"0x40015c04": 0x00030081, "0x40015c0c": 0x3F,
                             "0x40015c10": 0x00030100, "0x40020828": 89,
                             "0x40020440": 0x501, "0x40020444": [256, 200],
                             "0x40020448": 0x40015C20})
    p = rig.run("audio", "--label", "rx")
    assert p.returncode == 0, p.stdout
    assert ("SAI2 A CR1 00030081 CR2 00000000 FRCR 0000003f SLOTR 00030100: master rx, "
            "16-bit, on, DMA, frame 64, 2 slots, enabled 0003") in p.stdout
    assert ("DMA2 S2 CR 00000501 (on, p2m, circular) NDTR 256 then 200, PAR 40015c20 "
            "M0AR 00000000, request 89 SAI2_A") in p.stdout


# flash-checks: the option-byte guard, verify-store and the reset rows (chanstore-reread's
# device checks 1-5)

OPTSR, VEC, RSR, SEC = "0x5200201c", "0x08020004", "0x580244d0", 0x20000
RESET_ROWS = ("dtcm-reset", "iwdg-reset", "fault-ignore")
NEVER = ("flash", "erase", "write_image", "load_image", "mwb", "program", "verify_image",
         "0x52002", "reset halt")
WRITABLE = {0x2001FF00, 0x2001FF04, 0x2001FF08, 0x2001FF0C, 0x580244D0, 0x58004800, 0xE000ED0C,
            0x24070000, 0x24070002, 0xE000ED14}
DTCM_W = ["mww 0x2001ff00 0x464c5431", "mww 0x2001ff04 0x00000001", "mww 0x2001ff08 0xfffffffe",
          "mww 0x2001ff0c 0x5aa5c33c"]
DTCM_1 = (["init", "mdw 0x08020004", "halt", "mdw 0x2001ff0c"] + DTCM_W
          + ["reset run", "sleep 3000", "halt", "mdw 0x2001ff00 4", "resume", "shutdown"])
DTCM_2 = (["init", "halt", "mdw 0x2001ff0c", "bp 0x080202d8 2 hw"] + DTCM_W
          + ["reset run", "sleep 3000", "halt", "reg pc", "mdw 0x2001ff00 4", "rbp 0x080202d8",
             "resume", "shutdown"])
IWDG_HEAD = ["init", "halt", "mww 0x580244d0 0x00010000", "mww 0x580244d0 0x00000000"]
IWDG_TAIL = ["mww 0xe000ed0c 0x05fa0004", "sleep 3000", "mdw 0x580244d0", "halt", "resume",
             "shutdown"]
FAULT = ["init", "halt", "mdw 0xe000ed28", "mwh 0x24070000 0x6808", "mwh 0x24070002 0xe7fe",
         "reg r1 0x00200000", "reg faultmask 1", "mmw 0xe000ed14 0x00000100 0",
         "reg pc 0x24070000", "step", "reg pc", "mdw 0xe000ed28", "mdw 0xe000ed38",
         "reset run", "shutdown"]


def reset_sessions(rig):
    calls = rig.calls()
    assert calls[0] == GUARDS
    for cmds in calls[1:]:
        for c in cmds:
            assert not any(f in c for f in NEVER), c
            if c.startswith(("mww", "mwh", "mmw")):
                assert int(c.split()[1], 16) in WRITABLE, c
    return calls[1:]


def test_guard_prints_iwdg_and_swap(rig):
    p = rig.run("probe")
    assert p.returncode == 0 and "RDP level 0 (0xaa), IWDG1_SW 1, SWAP_BANK 0" in p.stdout


@pytest.mark.parametrize("optsr,line", [(0x0BC6AAE0, "IWDG1_SW 0, SWAP_BANK 0"),
                                        (0x8BC6AAF0, "IWDG1_SW 1, SWAP_BANK 1")])
def test_write_and_reset_rows_need_iwdg_sw_and_no_swap(rig, optsr, line):
    record_hash(rig)
    rig.mem["words"][OPTSR] = optsr
    p = rig.run("probe")
    assert p.returncode == 0 and line in p.stdout              # read rows still run
    for args in (["restore-app", "--write"], ["dtcm-reset", "--reset"],
                 ["iwdg-reset", "--reset"], ["fault-ignore", "--reset"]):
        rig.log.unlink(missing_ok=True)
        p = rig.run(*args)
        assert p.returncode == 2, p.stdout
        assert "refused: " + line + ": write and reset rows need" in p.stdout
        assert rig.calls() == [GUARDS]
    assert rig.flash.read_bytes() == pattern(0)


def test_verify_store(rig):
    rig.flash.write_bytes(pattern(0))
    p = rig.run("verify-store")
    assert p.returncode == 0, p.stdout
    assert all("sector %d: match" % n in p.stdout for n in range(10, 16))
    assert "verify-store: sectors 10-15 match the backup" in p.stdout
    cmds = rig.calls()[1]
    assert len(cmds) == 3 and cmds[1].startswith("dump_image {")
    assert cmds[1].endswith("} 0x08140000 0xc0000")
    assert not any(f in c.split(" {")[0] for c in cmds for f in FORBIDDEN)
    dev = bytearray(pattern(0))
    dev[12 * SEC + 5] ^= 1
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("verify-store")
    assert p.returncode == 3 and "sector 12: differs" in p.stdout and "sector 11: match" in p.stdout
    assert "sectors 12 differ from the backup: stop the flash" in p.stdout
    assert not re.search(r"[0-9a-f]{16}", p.stdout)            # no bytes, no hashes
    rec = (rig.runs / rig.records()[-1]).read_text()
    assert re.search(r"sector 12: device [0-9a-f]{64} backup [0-9a-f]{64} DIFFERS", rec)
    assert rig.flash.read_bytes() == bytes(dev)


def test_verify_store_refusals_and_read_error(rig):
    rig.flash.write_bytes(pattern(0))
    rig.env["STANDIN_FAIL_AT"] = "dump_image"
    p = rig.run("verify-store")
    assert p.returncode == 1 and "error: openocd failed: Error: stand-in failure" in p.stdout
    del rig.env["STANDIN_FAIL_AT"]
    p = rig.run("verify-store", "--reset")
    assert p.returncode == 2 and "only dtcm-reset, iwdg-reset, fault-ignore, core-state take --reset" in p.stdout
    rig.mem["words"][OPTSR] = 0x0BC6BBF0
    rig.log.unlink()
    p = rig.run("verify-store")
    assert p.returncode == 2 and "refused: readout protection level 1" in p.stdout
    assert rig.calls() == [GUARDS]


@pytest.mark.parametrize("row", RESET_ROWS)
def test_reset_rows_refusals(rig, row):
    for args, why in (([], "it needs --reset"), (["--reset", "--write"], "not --write"),
                      (["--reset", "x.elf"], "only flash-boot-test, diag, key-code and core-state take a file")):
        p = rig.run(row, *args)
        assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == []
    rig.mem["words"][OPTSR] = 0x0BC6BBF0
    p = rig.run(row, "--reset")
    assert p.returncode == 2 and "refused: readout protection level 1" in p.stdout
    assert rig.calls() == [GUARDS]
    h = subprocess.run([sys.executable, "-I", str(RUN), row, "--help"], capture_output=True,
                       text=True, stdin=subprocess.DEVNULL, timeout=60)
    assert h.returncode == 0 and "--reset" in h.stdout and row in h.stdout


RESET_BAD = ["flash write_image erase {x.bin} 0x08020000 bin", "mww 0x08140000 0",
             "mww 0x52002008 0x08192a3b", "mww 0x2001ff00 0", "mwb 0x24070000 0",
             "load_image {x.bin} 0x24000000", "bp 0x00000000 2 hw", "bp 0x08140000 2 hw",
             "rbp 0x08020001", "reset halt", "mdw 0x2001ff00 3; mww 0x52002008 0",
             "flash erase_sector 1 14 14", "reg pc 0x08000000", "mww 0x58004800 0x00005555"]


def test_reset_rows_send_only_their_own_commands():
    run = load_run()
    for row in RESET_ROWS:
        args = types.SimpleNamespace(row=row, label=None, stock="V3.7.2", write=False, elf=None, backup=None,
                                     reset=True)
        cmds, _ = run.prepare(args, "<tmp>", False)
        run.check_ops(row, cmds)
        run.check_ops(row, {"dtcm-reset": run.dtcm_cmds(0x080202D8),
                            "iwdg-reset": run.iwdg_cmds(True)}.get(row, []))
        for c in RESET_BAD:
            with pytest.raises(run.Refused):
                run.check_ops(row, cmds[:-1] + [c, "shutdown"])


def test_dtcm_reset_kept(rig):
    rig.mem["words"][VEC] = 0x080202D9
    p = rig.run("dtcm-reset", "--reset")
    assert p.returncode == 0 and "dtcm-reset: DTCM kept over a reset; stock running" in p.stdout
    assert reset_sessions(rig) == [DTCM_1]


@pytest.mark.parametrize("on,code,line", [
    ({"reset": {"0x2001ff04": 0}}, 0, "kept up to the app's entry"),
    ({"reset": {"0x2001ff04": 0}, "at_entry": {"0x2001ff04": 0}}, 3,
     "changed before the app's entry")])
def test_dtcm_reset_second_pass(rig, on, code, line):
    rig.mem["words"][VEC] = 0x080202D9
    rig.mem["on"] = on
    p = rig.run("dtcm-reset", "--reset")
    assert p.returncode == code and line in p.stdout, p.stdout
    assert "pc 0x080202d8" in p.stdout
    assert reset_sessions(rig) == [DTCM_1, DTCM_2]


def test_dtcm_reset_reads_mark_word(rig):
    rig.mem["words"][VEC] = 0x080202D9
    rig.mem["words"]["0x2001ff0c"] = 0x31474457
    p = rig.run("dtcm-reset", "--reset")
    assert ("0x2001ff0c (the fault path's mark word) before the test: 0x31474457, the mark "
            "WDG1, now overwritten") in p.stdout, p.stdout
    assert "464c5431 00000001 fffffffe 5aa5c33c (wrote 464c5431 00000001 fffffffe 5aa5c33c)" \
        in p.stdout, p.stdout
    rig.mem["on"] = {"reset": {"0x2001ff0c": 0}}
    p = rig.run("dtcm-reset", "--reset")
    assert p.returncode == 0, p.stdout          # the fourth word decides pass 1 too
    assert "DTCM kept over a reset" not in p.stdout and "kept up to the app's entry" in p.stdout


def test_dtcm_test_word_is_never_the_mark():
    run = load_run()
    assert len(run.DTCM_VALS) == 4 and run.WDG_MARK not in run.DTCM_VALS


def test_iwdg_reset_reads_csr(rig):
    rig.mem["on"] = {"aircr": {RSR: 0x01000000}}
    rig.mem["words"]["0x58024474"] = 0x00000003
    p = rig.run("iwdg-reset", "--reset")
    assert p.returncode == 0, p.stdout
    assert ("RCC_CSR 0x00000003 after the start (LSIRDY 1), 0x00000003 after the reset "
            "(LSIRDY 1)") in p.stdout, p.stdout
    assert "pass 1 (IWDG not started): RCC_RSR 0x01000000, SFTRSTF 1, IWDG1RSTF 0\n" in p.stdout


def test_dtcm_reset_bad_vector(rig):
    rig.mem["words"][VEC] = 0xFFFFFFFF
    rig.mem["on"] = {"reset": {"0x2001ff00": 0}}
    p = rig.run("dtcm-reset", "--reset")
    assert p.returncode == 3 and "pass 2 not run" in p.stdout
    assert reset_sessions(rig) == [DTCM_1]


@pytest.mark.parametrize("on,code,line,n", [
    ({"aircr": {RSR: 0x01000000}}, 0, "a system reset stops the IWDG; stock running", 2),
    ({"aircr": {RSR: 0x05000000}}, 3, "IWDG not started: stopped before pass 2", 1),
    ({"aircr": {RSR: 0x01000000}, "aircr_kr": {RSR: 0x05000000}}, 3,
     "doesn't stop the IWDG; if the radio keeps restarting, power-cycle it", 2),
    ({}, 3, "no software reset recorded in pass 1: stopped", 1)])
def test_iwdg_reset(rig, on, code, line, n):
    rig.mem["on"] = on
    p = rig.run("iwdg-reset", "--reset")
    assert p.returncode == code and line in p.stdout, p.stdout
    want = [IWDG_HEAD + IWDG_TAIL, IWDG_HEAD + ["mww 0x58004800 0x0000cccc", "mdw 0x58024474"]
            + IWDG_TAIL[:3] + ["mdw 0x58024474"] + IWDG_TAIL[3:]]
    assert reset_sessions(rig) == want[:n]


@pytest.mark.parametrize("env,on,code,line", [
    ({}, {"step": {"0xe000ed28": 0x8200, "0xe000ed38": 0x00200000}}, 0,
     "BFHFNMIGN ignores it; CFSR records it"),
    ({}, {}, 0, "CFSR doesn't record it: SR2's flag decides alone"),
    ({"STANDIN_STEP_FAULT": "1"}, {}, 3, "the load wasn't ignored (lockup)")])
def test_fault_ignore(rig, env, on, code, line):
    rig.env.update(env)
    rig.mem["on"] = on
    p = rig.run("fault-ignore", "--reset")
    assert p.returncode == code and line in p.stdout, p.stdout
    assert reset_sessions(rig) == [FAULT]


def test_reset_row_openocd_failure(rig):
    rig.env["STANDIN_FAIL_AT"] = "step"
    p = rig.run("fault-ignore", "--reset")
    assert p.returncode == 1 and "openocd failed in pass 1" in p.stdout
    assert "power-cycle the radio if the stock isn't running" in p.stdout


def test_reset_rows_dry_run(rig):
    p = rig.run("iwdg-reset", "--dry-run")
    assert p.returncode == 0 and dry(p, "pass 2 (if pass 1 passes): ")[4] == "mww 0x58004800 0x0000cccc"
    p = rig.run("dtcm-reset", "--dry-run")
    assert p.returncode == 0 and "bp V 2 hw" in dry(p, "pass 2 (if pass 1 differs; V the app's reset vector, less 1): ")
    assert rig.calls() == []


# save-store: a local copy of sector 14 before the first flash

S14 = 14 * SEC


def stores(rig):
    return sorted((rig.tmp / "stores").glob("store-*"))


def test_save_store(rig):
    rig.flash.write_bytes(pattern(0))
    p = rig.run("save-store", "--store-dir", str(rig.tmp / "stores"))
    assert p.returncode == 0, p.stdout
    d = stores(rig)
    assert len(d) == 1
    want = pattern(0)[S14:S14 + SEC]
    assert (d[0] / "sector14.bin").read_bytes() == want
    import hashlib
    h = hashlib.sha256(want).hexdigest()
    assert (d[0] / "sector14.bin.sha256").read_text().split()[0] == h
    assert h[:16] in p.stdout and h not in p.stdout and str(d[0] / "sector14.bin") in p.stdout
    assert h not in (rig.runs / rig.records()[-1]).read_text()
    cmds = rig.calls()[1]
    assert [c.split(" {")[0] for c in cmds] == ["init", "dump_image", "dump_image", "shutdown"]
    assert all(c.endswith("} 0x081c0000 0x20000") for c in cmds[1:3])
    assert not any(f in c.split(" {")[0] for c in cmds for f in FORBIDDEN)
    assert rig.flash.read_bytes() == pattern(0)


def test_save_store_refusals(rig, monkeypatch):
    rig.flash.write_bytes(pattern(0))
    sd = str(rig.tmp / "stores")
    rig.mem["words"][OPTSR] = 0x0BC6BBF0
    p = rig.run("save-store", "--store-dir", sd)
    assert p.returncode == 2 and "readout protection level 1" in p.stdout
    assert stores(rig) == []
    rig.mem["words"][OPTSR] = 0x0BC6AAF0
    rig.env["STANDIN_FAIL_AT"] = "dump_image"
    p = rig.run("save-store", "--store-dir", sd)
    assert p.returncode == 1 and stores(rig) == []


def test_verify_store_matches_saved_copy(rig):
    rig.flash.write_bytes(pattern(0))
    sd = str(rig.tmp / "stores")
    dev = bytearray(pattern(0))
    dev[S14 + 7] ^= 1
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("verify-store", "--store-dir", sd)
    assert p.returncode == 3 and "sector 14: differs" in p.stdout     # no copy yet
    p = rig.run("save-store", "--store-dir", sd)
    assert p.returncode == 0
    p = rig.run("verify-store", "--store-dir", sd)
    assert p.returncode == 0, p.stdout
    assert "sector 14: differs from the backup, matches the saved copy store-" in p.stdout
    assert "sectors 10-15 match the backup" in p.stdout
    dev[S14 + 9] ^= 1                      # the store changes again
    rig.flash.write_bytes(bytes(dev))
    assert rig.run("verify-store", "--store-dir", sd).returncode == 3
    dev = bytearray(pattern(0))            # another sector differing still fails
    dev[S14 + 7] ^= 1
    dev[12 * SEC] ^= 1
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("verify-store", "--store-dir", sd)
    assert p.returncode == 3 and "sectors 12 differ" in p.stdout


# save-poll: the stock's settings save caught, its RAM copy of the EEPROM kept

need_jimsh = pytest.mark.skipif(not __import__("shutil").which("jimsh"),
                                reason="the poll loop runs in jimsh, OpenOCD's Tcl")


def copy_bytes(seed, header=(15, 0x00)):
    return bytes(header) + bytes((seed + 7 * i) & 0xFF for i in range(2, 0x49A))


def poll(rig, store, copies, fail_after=-1, *extra):
    rig.mem["poll"] = {"store": store, "copies": [c.hex() for c in copies],
                       "fail_after": fail_after}
    sd = rig.tmp / "stores"
    p = rig.run("save-poll", "--store-dir", str(sd), "--cap", "2", *extra)
    return p, sorted(sd.glob("calib-*/eeprom-cache.bin")) if sd.exists() else []


@need_jimsh
def test_save_poll_saved(rig):
    want = copy_bytes(0x3C)
    p, bins = poll(rig, [0, 0, 0xAA, 0xAA, 0, 0], [want])
    assert p.returncode == 0, p.stdout + p.stderr
    h = hashlib.sha256(want).hexdigest()
    assert len(bins) == 1 and bins[0].read_bytes() == want
    assert oct(bins[0].stat().st_mode & 0o777) == "0o600"
    assert (bins[0].parent / "eeprom-cache.bin.sha256").read_text() == "%s  eeprom-cache.bin\n" % h
    out = p.stdout.splitlines()
    assert "press now: long-press MENU, then long-press MENU again" in out
    for line in ("saved: %s" % bins[0], "sha256 %s" % h[:16], "header type 15",
                 "store byte 0x00 (settings go to the chip)"):
        assert line in out, p.stdout
    rec = (rig.runs / rig.records()[0]).read_text()
    for text in (p.stdout, rec):
        assert want[2:10].hex() not in text.replace(" ", "")
    assert "store byte aa, header type 15" in rec and "pair 1: the two reads match" in rec
    calls = rig.calls()
    assert len(calls) == 2 and calls[1][0] == "init" and calls[1][2] == "shutdown"
    assert not any(f in calls[1][1] for f in FORBIDDEN)


@need_jimsh
@pytest.mark.parametrize("store,code,line", [
    ([0], 4, "no save seen within 2 s"),
    ([0, 0xAA], 4, "reached 0xaa but didn't return to 0x00 within 2 s"),
    ([0, 0x05], 2, "refused: the store byte read 0x05, the store's error state"),
    ([0, 0xAA, 0x10], 2, "refused: the store byte read 0x10, not a state the stock sets"),
    ([0, 0xAA, 0, 0xAA], 3, "the store byte read 0xaa after the two reads"),
])
def test_save_poll_refusals(rig, store, code, line):
    p, bins = poll(rig, store, [copy_bytes(1)])
    assert p.returncode == code and line in p.stdout, p.stdout
    assert not bins


@need_jimsh
@pytest.mark.parametrize("header", [(0, 0), (14, 0), (15, 0xAA)])
def test_save_poll_header_refused(rig, header):
    p, bins = poll(rig, [0xAA, 0], [copy_bytes(2, header)])
    assert p.returncode == 2 and "refused: the copy's header isn't one" in p.stdout, p.stdout
    assert not bins


@need_jimsh
def test_save_poll_reads_differ(rig):
    p, bins = poll(rig, [0xAA, 0], [copy_bytes(3), copy_bytes(4)])
    assert p.returncode == 3 and "the two reads of the copy differ" in p.stdout, p.stdout
    assert not bins


@need_jimsh
def test_save_poll_power_off_keeps_last_pair(rig):
    a, b, c = copy_bytes(5), copy_bytes(6), copy_bytes(7)
    # pair 1 (a), a second save, pair 2 (b), then the target goes away in pair 3
    p, bins = poll(rig, [0, 0xAA, 0, 0, 0xAA, 0, 0], [a, a, b, b, c], 5, "--power-off")
    assert p.returncode == 0, p.stdout
    assert "power off now: press the power key as usual" in p.stdout
    assert len(bins) == 1 and bins[0].read_bytes() == b
    rec = (rig.runs / rig.records()[0]).read_text()
    assert "read failed: unable to connect to the target" in rec


@need_jimsh
@pytest.mark.parametrize("copies,fail_after", [((5, 6, 7, 8), 4), ((5, 6), 1)])
def test_save_poll_power_off_no_pair(rig, copies, fail_after):
    p, bins = poll(rig, [0xAA, 0], [copy_bytes(x) for x in copies], fail_after, "--power-off")
    assert p.returncode == 5, p.stdout
    assert not bins


@need_jimsh
def test_save_poll_target_lost_before_save(rig):
    p, bins = poll(rig, [0], [copy_bytes(1)], 0)
    assert p.returncode == 1 and "lost the target before a save was seen" in p.stdout, p.stdout


def test_save_poll_options_and_halts(rig, tmp_path):
    run = load_run()
    args = types.SimpleNamespace(row="save-poll", label=None, stock="V3.7.2", write=False, elf=None,
                                 backup=None, store_dir=str(tmp_path), cap=None,
                                 power_off=True)
    cmds, ctx = run.prepare(args, "<tmp>", True)
    assert ctx["cap"] == 120 and "< 120000}" in cmds[1] and "$n >= 100}" in cmds[1]
    run.check_ops("save-poll", cmds)
    loop = cmds[1]
    for bad in BAD + [loop.replace("incr n;", "incr n; halt;"),
                      loop.replace("8 1]", "8 1]; reset halt"), loop + "; halt",
                      loop.replace("{<tmp>}", "{<tmp>} ; halt")]:
        with pytest.raises(run.Refused):
            run.check_ops("save-poll", ["init", bad, "shutdown"])
    for extra, reason in ((["--cap", "0"], "--cap must be 1-600 s"),
                          (["--cap", "601"], "--cap must be 1-600 s")):
        p = rig.run("save-poll", "--store-dir", str(tmp_path), *extra)
        assert p.returncode == 2 and reason in p.stdout, p.stdout
    p = rig.run("eeprom-cache", "--power-off")
    assert p.returncode == 2 and "only save-poll takes" in p.stdout
    assert not rig.calls()


# first-boot-2: the SPI2 and panel failure codes, and core-state

def test_heartbeat_spi2_and_panel_failures(rig):
    hb(rig, **{"0x20000004": 0xEE040202})
    p = rig.run("heartbeat")
    assert p.returncode == 3 and "failed at stage 4 (SPI2): SPI2 SR 0x0202 (TXP+MODF)" in p.stdout
    hb(rig, **{"0x20000004": 0xEE050002})
    p = rig.run("heartbeat")
    assert p.returncode == 3 and "failed at stage 5 (panel): SPI2 SR 0x0002 (TXP)" in p.stdout
    hb(rig, **{"0x20000004": 0xEE000004})
    assert "failed at stage 4 (SPI2)" in rig.run("heartbeat").stdout


def make_sym_elf(path, syms):
    """An ARM ELF with only a symbol table: syms (name, value, size, type)."""
    strtab, entries = b"\0", b"\0" * 16
    for name, value, size, typ in syms:
        entries += struct.pack("<IIIBBH", len(strtab), value, size, 0x10 | typ, 0, 1)
        strtab += name.encode() + b"\0"
    sym_off = 52
    str_off = sym_off + len(entries)
    sh_off = str_off + len(strtab)
    sh = (b"\0" * 40 + struct.pack("<10I", 0, 2, 0, 0, sym_off, len(entries), 2, 1, 4, 16)
          + struct.pack("<10I", 0, 3, 0, 0, str_off, len(strtab), 0, 0, 1, 0))
    hdr = (b"\x7fELF\x01\x01\x01" + b"\0" * 9
           + struct.pack("<HHIIIIIHHHHHH", 2, 40, 1, 0x08020001, 0, sh_off, 0,
                         52, 32, 0, 40, 3, 0))
    path.write_bytes(hdr + entries + strtab + sh)
    return path


CORE_READS = ["mdw 0xe000e010 3", "mdw 0xe000ed04", "mdw 0xe000ed08", "mdw 0x40003800 6",
              "mdw 0x58024400", "mdw 0x580244e8", "mdw 0x58024450", "mdw 0x20000000 11",
              "halt", "reg pc", "reg lr", "reg xPSR", "reg primask", "resume", "shutdown"]


def test_core_state_without_elf(rig):
    p = rig.run("core-state")
    assert p.returncode == 2 and "it needs --reset" in p.stdout and rig.calls() == []
    hb(rig, **{"0x20000004": 4})
    rig.mem["words"].update({"0x40003800": 0x1000, "0x4000380c": 0x84000000,
                             "0x40003814": 0x202, "0x58024450": 0x2041,
                             "0x58024400": 0x02025025, "0x580244e8": 1 << 14})
    p = rig.run("core-state", "--reset")
    assert p.returncode == 0, p.stdout
    assert rig.calls()[1] == ["init"] + CORE_READS
    assert "uwTick skipped (no ELF)" in p.stdout
    assert "SPI2: SPE 0, MASTER 0, SSM 1, SSI 1; SR TXP+MODF" in p.stdout
    assert "SPI123SEL 2 pll3_p" in p.stdout and "SPI2EN 1" in p.stdout
    assert "HSI ready /1, HSE ready, PLL1 ready, PLL2 off, PLL3 off" in p.stdout
    assert "heartbeat: magic ok, stage 4 SPI2" in p.stdout
    assert "pc 0x08000000 (no ELF" in p.stdout and "core-state: read, core resumed" in p.stdout


def test_core_state_with_elf(rig, tmp_path):
    elf = make_sym_elf(tmp_path / "boot.elf", [("uwTick", 0x20000100, 4, 1),
                                               ("spi2_byte", 0x07FFFFF1, 0x40, 2),
                                               ("main", 0x08001001, 0x80, 2)])
    hb(rig)
    rig.mem["words"]["0x20000100"] = 45123
    p = rig.run("core-state", str(elf), "--reset")
    assert p.returncode == 0, p.stdout
    assert rig.calls()[1] == ["init", "mdw 0x20000100"] + CORE_READS
    assert "uwTick 45123 ms" in p.stdout and "pc 0x08000000 in spi2_byte, " in p.stdout
    nosym = make_sym_elf(tmp_path / "nosym.elf", [("main", 0x08001001, 0x80, 2)])
    p = rig.run("core-state", str(nosym), "--reset")
    assert "uwTick skipped (not in the ELF)" in p.stdout and "in no function" in p.stdout
    p = rig.run("core-state", str(rig.backup), "--reset")
    assert p.returncode == 2 and "is not a 32-bit little-endian ARM ELF" in p.stdout


def test_core_state_sends_only_its_list():
    run = load_run()
    run.check_ops("core-state", run.core_cmds())
    run.check_ops("core-state", run.core_cmds(0x24000010))
    for cmds in (run.core_cmds(0x08020000), run.core_cmds(0x20000002),
                 run.core_cmds() + ["mww 0x40003800 0"],
                 run.core_cmds()[:-3] + ["reg pc 0x08000000", "resume", "shutdown"],
                 ["init", "mww 0x20000000 0"] + run.core_cmds()[1:],
                 [c for c in run.core_cmds() if c != "resume"]):
        with pytest.raises(run.Refused):
            run.check_ops("core-state", cmds)


# watch: a set of words polled while the owner acts; events in order, noisy bits left out

KMAP, PB_IDR, PD, BT_AUDIO, BT_BUF = "0x2405d988", "0x58020410", "0x58020c10", "0x2405d404", \
    "0x30007420"
MAC = re.compile(r"([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}")


def watch(rig, wset, words, *extra, fail_ms=-1, fail_n=-1, toggle=None):
    rig.mem["watch"] = {"words": words, "fail_ms": fail_ms, "fail_n": fail_n,
                        "toggle": toggle or {}}
    p = rig.run("watch", "--set", wset, *extra)
    recs = rig.records()
    text = (rig.runs / recs[-1]).read_text() if recs else ""
    return p, text


@need_jimsh
def test_watch_keys_two_holds_and_noisy_bit(rig):
    words = {KMAP: [[0, 0], [7000, 8], [9000, 0], [11000, 16], [13000, 0]],
             PB_IDR: [[0, 0x10], [1000, 0x11], [2000, 0x10], [8000, 0x11], [8500, 0x10]]}
    p, text = watch(rig, "keys", words, "--cap", "20")
    assert p.returncode == 0, p.stdout + p.stderr
    out = p.stdout
    assert "noisy in the baseline, left out: PB0" in out and "act now" in out, out
    assert "1 +2.0 2.0s map.3 band" in out and "2 +6.0 2.0s map.4 bw" in out, out
    assert out.index("map.3 band") < out.index("map.4 bw") and "ran to the cap" in out
    assert "PB0" not in out.split("left out:")[1].split("\n", 1)[1], out
    assert "event 2:" in text and "wr-pass" in text
    assert all("halt" not in c and "reset" not in c for call in rig.calls() for c in call)
    p, _ = watch(rig, "keys", words, "--cap", "20", "--events", "1")
    assert p.returncode == 0 and "stopped after 1 events" in p.stdout, p.stdout
    assert "map.3 band" in p.stdout and "map.4" not in p.stdout, p.stdout


@need_jimsh
def test_watch_encoder_counts(rig):
    cw, ccw = [0x20, 0x00, 0x10, 0x30] * 2, [0x10, 0x00, 0x20, 0x30] * 2
    steps = ([[0, 0x30]] + [[7000 + 20 * i, v] for i, v in enumerate(cw)]
             + [[10000 + 20 * i, v] for i, v in enumerate(ccw)])
    p, text = watch(rig, "encoder", {PD: steps}, "--cap", "15")
    assert p.returncode == 0, p.stdout + p.stderr
    assert "PD4, PD5 count -4" in p.stdout and "PD4, PD5 count +4" in p.stdout, p.stdout
    assert p.stdout.index("count -4") < p.stdout.index("count +4")
    assert "3 +" not in p.stdout and "event 2:" in text
    assert "count -4 detents A-first 2 B-first 0" in p.stdout, p.stdout
    assert "count +4 detents A-first 0 B-first 2" in p.stdout, p.stdout


def test_watch_encoder_reversals_and_short_detents(rig):
    """A turn that goes back before rest is no detent, a bounce cancels, a missed state
    loses only its own detent, and a 40 ms detent is an event, not a blip (--min-ms 10)."""
    back = [0x20, 0x00, 0x20, 0x30]                      # two states A-first, then back
    bounce = [0x20, 0x30, 0x20, 0x00, 0x10, 0x00, 0x10, 0x30]
    missed = [0x00, 0x10, 0x30]                          # 11 to 00 at once, then on
    steps = ([[0, 0x30]] + [[7000 + 10 * i, v] for i, v in enumerate(back)]
             + [[9000 + 10 * i, v] for i, v in enumerate(bounce)]
             + [[11000 + 10 * i, v] for i, v in enumerate(missed)])
    p, text = watch(rig, "encoder", {PD: steps}, "--cap", "15")
    assert p.returncode == 0, p.stdout + p.stderr
    out = " ".join(p.stdout.split())
    assert "count +0 detents A-first 0 B-first 0" in out, p.stdout
    assert "detents A-first 1 B-first 0" in out, p.stdout
    assert "detents A-first 0 B-first 0 skip 1" in out, p.stdout
    assert "blips under" not in out, p.stdout


@need_jimsh
def test_watch_bt_words_never_names_or_addresses(rig):
    buf = b"\r\nQV\r\n+NAMA:JOHN\r\nAA:BB:CC:DD:EE:FF\r\nCONNECTED\r\nZEBRA\r\nACCDEF\r\n"
    buf = buf + bytes(64 - len(buf))
    words = {BT_BUF: [[0, [0] * 64], [7000, list(buf)]], BT_AUDIO: [[0, 0], [8000, 0x40],
                                                                     [9000, 0]]}
    p, text = watch(rig, "bt", words, "--cap", "12")
    assert p.returncode == 0, p.stdout + p.stderr
    for w in ("QV", "NAMA", "CONNECTED", "ZEBRA", "bt-audio"):
        assert w in p.stdout, p.stdout
    for t in (p.stdout, text):
        assert "JOHN" not in t and "ACCDEF" not in t and not MAC.search(t), t[-2000:]
        assert not re.search(r"\b(AA|BB|FF)\b", t)
    assert "(buffer withheld)" in text and "0x4a 0x4f" not in text.lower()
    assert "8 other words withheld" in p.stdout, p.stdout
    raw = list(rig.runs.glob("*-bt-raw.bin"))
    assert len(raw) == 1 and raw[0].stat().st_mode & 0o777 == 0o600
    assert buf in raw[0].read_bytes()


def test_watch_check_ops_refuses_halts():
    run = load_run()
    for wset in ("keys", "encoder", "bt"):
        args = types.SimpleNamespace(row="watch", wset=wset, stock="V3.7.2", cap=None, power_off=False,
                                     settle=None, events=None, label=None, write=False,
                                     elf=None, backup=None)
        cmds, _ = run.prepare(args, "/tmp/x", True)
        run.check_ops("watch", cmds)
        for c in BAD + [cmds[1].replace("read_memory", "halt; read_memory", 1),
                        cmds[1] + "; halt", cmds[1].replace("120000", "[halt]")]:
            with pytest.raises(run.Refused):
                run.check_ops("watch", cmds[:-1] + [c, "shutdown"])


@need_jimsh
def test_watch_cap_and_no_event(rig):
    p, text = watch(rig, "keys", {}, "--cap", "3", "--settle", "1")
    assert p.returncode == 4 and "no event seen in 2 s" in p.stdout, p.stdout
    assert "passes in 3.0 s" in p.stdout and "< 3000}" in rig.calls()[-1][1]
    for extra, line in ((["--cap", "601"], "--cap must be 1-600"),
                        (["--cap", "3", "--settle", "3"], "--settle must be"),
                        (["--events", "0"], "--events must be 1-99"),
                        (["--min-ms", "0"], "--min-ms must be 1-5000"),
                        (["--stuck-s", "601"], "--stuck-s must be 1-600")):
        p, _ = watch(rig, "keys", {}, *extra)
        assert p.returncode == 2 and line in p.stdout, p.stdout
    p = rig.run("keys", "--label", "none", "--set", "keys")
    assert p.returncode == 2 and "only watch takes" in p.stdout, p.stdout


NW = 9      # the keys set's words: one read each a pass, 1 ms each in the stand-in


@need_jimsh
def test_watch_keys_one_pass_blip_not_counted(rig):
    assert len(load_run().WATCH_WORDS["keys"]) == NW
    words = {KMAP: [[0, 0], [7000, 8], [7000 + NW, 0], [9000, 16], [9500, 0]]}
    p, text = watch(rig, "keys", words, "--cap", "20", "--events", "1")
    assert p.returncode == 0 and "stopped after 1 events" in p.stdout, p.stdout
    assert "1 +4.0 0.5s map.4 bw" in p.stdout and "map.3 band" not in p.stdout.split(
        "events (n")[1].split("blips")[0], p.stdout
    assert "blips under 100 ms, not counted (1): +2.0" in p.stdout, p.stdout
    assert "blip: " in text and "event 1:" in text and "event 2:" not in text


@need_jimsh
def test_watch_stuck_bit_moves_to_the_baseline(rig):
    d2 = 1 << 21
    words = {KMAP: [[0, 0], [6000, d2], [13000, d2 | 8], [13500, d2], [15000, d2 | 16],
                    [15500, d2]]}
    p, text = watch(rig, "keys", words, "--cap", "20")
    assert p.returncode == 0, p.stdout + p.stderr
    out = p.stdout
    assert "changed for more than 5 s, moved to the baseline: map.21 digit 2 +6." in out, out
    assert "1 +8.0 0.5s map.3 band" in out and "2 +10.0 0.5s map.4 bw" in out, out
    assert "3 +" not in out and "digit 2" not in out.split("events (n")[1].split("changed")[0]
    assert "moved to the baseline at" in text and "event 2:" in text


@need_jimsh
def test_watch_noisy_bits_keep_the_record_whole(rig):
    words = {KMAP: [[0, 0], [50000, 8], [50500, 0]]}
    p, text = watch(rig, "keys", words, "--cap", "60", toggle={PB_IDR: [NW, 1]})
    assert p.returncode == 0, p.stdout + p.stderr
    assert "noisy in the baseline, left out: PB0" in p.stdout, p.stdout
    assert "1 +45.0 0.5s map.4" not in p.stdout and "1 +45.0 0.5s map.3 band" in p.stdout
    n = int(re.search(r"(\d+) passes left out of the record", p.stdout).group(1))
    passes = [ln.split() for ln in text.splitlines() if ln.startswith("wr-pass ")]
    assert n > 4000 and 60 <= len(passes) < 200, (n, len(passes))
    assert [x[3] for x in passes].count("0x8") >= 1 and "not kept" not in text
    assert any(int(x[1]) - int(passes[0][1]) > 59000 for x in passes)


@need_jimsh
def test_watch_a_failed_read_is_tried_again(rig):
    p, text = watch(rig, "keys", {KMAP: [[0, 0], [7000, 8], [7500, 0], [12000, 4], [12500, 0]]},
                    "--cap", "20", fail_ms=9000, fail_n=3)
    assert p.returncode == 0, p.stdout + p.stderr
    assert "3 reads failed once and were tried again (the link held), first at +4.0" in p.stdout
    assert "1 +2.0 0.5s map.3 band" in p.stdout and "2 +7.0 0.5s map.2" in p.stdout, p.stdout
    retries = [ln for ln in text.splitlines() if ln.startswith("wr-retry ")]
    assert "the link dropped" not in p.stdout and len(retries) == 3, retries


@need_jimsh
def test_watch_link_drop_keeps_the_log(rig):
    p, text = watch(rig, "keys", {KMAP: [[0, 0], [7000, 8], [7500, 0]]}, "--cap", "20",
                    fail_ms=9000)
    assert p.returncode == 3, p.stdout + p.stderr
    assert "1 +2.0 0.5s map.3 band" in p.stdout and "the link dropped at +4.1" in p.stdout
    assert "4 reads failed once and were tried again" in p.stdout     # then the fifth ends it
    assert "unable to read memory" in text and "event 1:" in text


def test_heartbeat_full_image_stages(rig):
    hb(rig, **{"0x20000004": 0x15})
    p = rig.run("heartbeat")
    assert p.returncode == 0, p.stdout
    assert "magic ok, stage 0x15 main loop running" in p.stdout and "verdict: running" in p.stdout
    for st, name in ((0x10, "HAL start-up"), (0x16, "clocks"), (0x17, "peripherals"),
                     (0x11, "bus and expanders"), (0x12, "panel"), (0x13, "PLL and receive"),
                     (0x18, "config and channel stores"), (0x14, "audio")):
        hb(rig, **{"0x20000004": st, "0x20000008": 7})
        p = rig.run("heartbeat")
        assert p.returncode == 3 and "stage 0x%02x %s" % (st, name) in p.stdout, p.stdout
        assert "(stopped)" in p.stdout and "verdict: not running as expected" in p.stdout
    hb(rig, **{"0x20000004": 0x15, "0x20000010": 0xFA17FA17, "0x20000014": 0x0803A1B2,
               "0x20000018": 0x0802F00D, "0x2000001c": 0x00008200})
    p = rig.run("heartbeat")
    assert p.returncode == 3 and "fault: PC 0x0803a1b2 LR 0x0802f00d CFSR 0x00008200" in p.stdout, p.stdout



def test_heartbeat_stopped_reads_core(rig):
    hb(rig, **{"0x20000004": 0x18, "0x20000008": 7, "0xe000edf0": 0x00080003, "0xe000101c": 0x0802B0C4})
    p = rig.run("heartbeat")
    assert p.returncode == 3 and "stage 0x18 config and channel stores" in p.stdout, p.stdout
    assert "core: DHCSR 0x00080003 (locked up), PC samples 0x0802b0c4 0x0802b0c4 0x0802b0c4" in p.stdout, p.stdout
    hb(rig, **{"0xe000edf0": 0x01030003, "0xe000101c": 0xFFFFFFFF})
    hb(rig, **{"0x20000008": 7})
    assert "core: DHCSR 0x01030003 (halted), PC samples none" in rig.run("heartbeat").stdout
    hb(rig, **{"0x20000010": 0xFA17FA17, "0x20000028": 2})
    p = rig.run("heartbeat")
    assert "exception 2 NMI" in p.stdout and "core:" not in p.stdout, p.stdout   # moving: no core line
    hb(rig, **{"0x20000010": 0xFA17FA17, "0x20000028": 16 + 7})
    assert "exception 23 IRQ 7" in rig.run("heartbeat").stdout

def test_restore_store_and_full_image_rows(rig):
    (rig.runs).mkdir()
    (rig.runs / "backup.sha256").write_text(hashlib.sha256(pattern(0)).hexdigest() + "\n")
    p = rig.run("restore-store", "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "row restore-store: ") == [
        "init", "reset halt",
        "mww 0x58004800 0x0000aaaa",
        "flash write_image erase {<tmp>/write-0.bin} 0x08140000 bin",
        "verify_image {<tmp>/write-0.bin} 0x08140000 bin",
        "dump_image {<tmp>/readback-0.bin} 0x08140000 0x80000",
        "reset run", "shutdown"]
    assert "needs --write" in rig.run("restore-store").stdout
    elf = make_elf(rig.tmp / "full.elf", [(0x08020000, b"\x02" * 0x100000), (0x24000000, 4096)])
    p = rig.run("flash-boot-test", str(elf), "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "row flash-boot-test: ") == [
        "init", "reset halt",
        "mww 0x58004800 0x0000aaaa",
        "flash write_image erase {<tmp>/write-0.bin} 0x08020000 bin",
        "verify_image {<tmp>/write-0.bin} 0x08020000 bin",
        "mww 0x58004800 0x0000aaaa",
        "flash write_image erase {<tmp>/write-1.bin} 0x08100000 bin",
        "verify_image {<tmp>/write-1.bin} 0x08100000 bin",
        "dump_image {<tmp>/readback-0.bin} 0x08020000 0xe0000",
        "dump_image {<tmp>/readback-1.bin} 0x08100000 0x20000",
        "reset run", "shutdown"]
    assert rig.calls() == []
    p = rig.run("restore-store", "--write")
    assert p.returncode == 0, p.stdout
    assert "restore-store: stock stores (sectors 10-13) restored and verified" in p.stdout
    assert "(sectors 10,11,12,13): read back ok" in p.stdout
    p = rig.run("flash-boot-test", str(elf), "--write")
    assert p.returncode == 0, p.stdout
    assert "flash-boot-test: image written and verified" in p.stdout



# Writes that prove they landed, restore-all, diag (runner-diag)

@pytest.mark.parametrize("mode,why", [("zero", "openocd wrote 0 bytes"),
                                      ("short", "openocd wrote 393216 bytes"),
                                      ("none", 'no "wrote" line')])
def test_write_must_land(rig, mode, why):
    """The flash already matches, so verify and readback pass: only the count catches it."""
    record_hash(rig)
    rig.flash.write_bytes(pattern(0))
    rig.env["STANDIN_WROTE"] = mode
    p = rig.run("restore-app", "--write")
    assert p.returncode == 3, p.stdout
    assert ("restore-app: write did not land: sectors 1,2,3,4,5,6,7 (0x08020000 +0xe0000): "
            + (why if mode != "short" else "openocd wrote 458752 bytes")) in p.stdout, p.stdout
    assert ("restore-app: write did not land: sectors 8,9 (0x08100000 +0x40000): "
            + (why if mode != "short" else "openocd wrote 131072 bytes")) in p.stdout, p.stdout
    assert "then run restore-app --write" in p.stdout and "restored and verified" not in p.stdout


def test_write_lands_when_flash_already_matches(rig):
    record_hash(rig)
    rig.flash.write_bytes(pattern(0))
    p = rig.run("restore-app", "--write")
    assert p.returncode == 0 and "stock app restored and verified" in p.stdout, p.stdout


def test_landed_matches_each_chunk_by_file():
    run = load_run()
    ctx = {"chunks": [(0x08020000, b"\0" * 0xE0000, "/t/write-0.bin", ""),
                      (0x08100000, b"\0" * 0x40000, "/t/write-1.bin", "")]}
    out = ("auto erase enabled\nwrote 917504 bytes from file /t/write-0.bin in 9.1s (98 KiB/s)\n"
           "auto erase enabled\nwrote 262144 bytes from file /t/write-1.bin in 2.1s (121 KiB/s)\n")
    assert run.landed(ctx, out) == []
    assert run.landed(ctx, out.replace("262144", "0")) == [
        "sectors 8,9 (0x08100000 +0x40000): openocd wrote 0 bytes"]
    assert len(run.landed(ctx, "")) == 2


def test_restore_all_one_session_stores_first(rig):
    record_hash(rig)
    dev = pattern(0x5A)
    rig.flash.write_bytes(dev)
    p = rig.run("restore-all", "--write")
    assert p.returncode == 0, p.stdout
    assert "stock stores (sectors 10-13) then app (sectors 1-9) restored" in p.stdout
    got, bk = rig.flash.read_bytes(), pattern(0)
    for n in range(16):
        assert sector(got, n) == (sector(bk, n) if 1 <= n <= 13 else sector(dev, n)), n
    calls = rig.calls()
    assert len(calls) == 3 and calls[1] == WRITE_READS
    cmds = calls[2]
    assert cmds[:3] == ["init", "reset halt", KICK] and cmds[-2:] == ["reset run", "shutdown"]
    addrs = [c.split()[-2] for c in cmds if c.startswith("flash write_image")]
    assert addrs == ["0x08140000", "0x08020000", "0x08100000"]
    assert cmds.count("reset halt") == 1 and cmds.count("reset run") == 1


def test_restore_all_needs_write_and_names_itself(rig):
    record_hash(rig)
    p = rig.run("restore-all")
    assert p.returncode == 2 and "restore-all writes flash: it needs --write" in p.stdout
    rig.env["STANDIN_FAIL_AT"] = "verify_image"
    p = rig.run("restore-all", "--write")
    assert p.returncode == 3 and "run restore-all --write" in p.stdout, p.stdout
    assert "restore-app --write" not in p.stdout
    rig.env.pop("STANDIN_FAIL_AT")
    rig.env["STANDIN_WROTE"] = "zero"
    rig.flash.write_bytes(pattern(0))
    p = rig.run("restore-all", "--write")
    assert p.returncode == 3 and "write did not land: sectors 10,11,12,13" in p.stdout, p.stdout
    assert "then run restore-all --write" in p.stdout


DIAG = 0x2400219C


def diag_rig(rig, line="2400219c 00000040 B pmr171_diag"):
    nm = rig.bindir / "arm-none-eabi-nm"
    nm.write_text("#!/bin/sh\necho '08020000 T Reset_Handler'\necho %s\n" % shlex.quote(line))
    nm.chmod(0o755)
    return str(make_elf(rig.tmp / "rx.elf", [(0x08020000, b"\x01" * 100)]))


def diag_mem(rig, **w):
    words = [0x44494147, (1 << 22) | (1 << 21) | (1 << 26), [1000, 2500], 0x01010000,
             0x77890002, [0x00000000, 0x012C0101], [10, 110], 0x00030001,
             0x0020FF00, 0x00001000, [0x0000142C, 0x0000202C], [153600, 307200], 0, 0x24400207,
             0x010000E0, 0x84400000]
    for k, v in w.items():
        words[int(k[1:])] = v
    rig.mem["words"].update({"0x%08x" % (DIAG + 4 * i): v for i, v in enumerate(words)})


def test_diag_decodes_two_reads(rig):
    elf = diag_rig(rig)
    diag_mem(rig)
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    rd = "mdw 0x2400219c 16"
    assert rig.calls()[1] == ["init", rd, "sleep 1000", rd, "shutdown"]
    for line in ("diag: magic ok at 0x2400219c",
                 "reset cause RCC_RSR 0x04600000 at main: BORRSTF, PINRSTF, IWDG1RSTF",
                 "dim_ticks 1000 -> 2500: moving, 1500 in 1 s",
                 "backlight 0x01010000: level 0, blanked 0, PD2 high, PD2 mode output",
                 "display 0x77890002: type 2, device code 0x7789 (ST7789V)",
                 "power key: pressed 0 -> 1, seen released 0 -> 1, held 0 -> 3000 ms; polls 10 -> 110",
                 "leds 0x00030001: green PB9 1, key light setting 0, LED level 3",
                 "expanders 0x0020ff00: failed mask 0x00, started 0xff, exp 0 output 0x0020 (bit 5, the panel reset, high)",
                 "panel reset 0x00001000: done, writes 0 0 0 (0 ok, 1 bus error, 3 not started), I2C stalls 0",
                 "panel commands 20 -> 32, last 0x2c",
                 "panel bytes 153600 -> 307200",
                 "SPI2 failures 0, last status 0, error code 0x00",
                 "SPI2 0x24400207: prescaler /8, 8-bit, mode 0, master 1, soft select 1, kernel clock pll3_p",
                 "exp 0 inputs 0x00e0 after the panel reset, read status 0 (0 ok): bit 5, the panel reset, reads high",
                 "SPI2 CFG2 0x84400000 after the start-up: AFCNTR 1, SSM 1, MASTER 1, mode 0"):
        assert line in p.stdout, (line, p.stdout)



def test_diag_dial(rig):
    """dial-own: pmr171_linkdiag's knob words and the longest passes, read after the diag block;
    linked-off-3 moved them from words 30-34 to 43-47, and both layouts are read."""
    lkd = 0x24003000
    for n in (48, 35):
        elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_linkdiag" % (lkd, 4 * n))
        diag_mem(rig)
        w = [0] * n
        w[0], w[25], w[n - 5:n] = 0x4C4B4431, 95, [12, 9, 14, 41, 120]
        rig.mem["words"].update({"0x%08x" % (lkd + 4 * i): v for i, v in enumerate(w)})
        p = rig.run("diag", elf)
        assert p.returncode == 0, p.stdout
        assert "mdw 0x%08x %d" % (lkd, n) in rig.calls()[-1]
        rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()   # stdout is capped at SUMMARY_MAX
        for line in ("dial: 12 detents read, 9 timed to their LO write: last 14 ms, longest 41 ms",
                     "main loop: longest pass 120 ms since boot, 95 ms since the link's last clear"):
            assert line in rec, (n, line, rec)
    old = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_linkdiag" % (lkd, 4 * 30))
    p = rig.run("diag", old)                                 # an image before dial-own: no dial line, no refusal
    assert p.returncode == 0 and "dial:" not in p.stdout, p.stdout


def test_diag_knob(rig):
    """enc-step: pmr171_knobdiag's counts, read after the diag block; an older image has none."""
    kn = 0x24003400
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_knobdiag" % (kn, 4 * 16))
    diag_mem(rig)
    w = [0x4B4E4232, 20, 19, 7, 19, 1, 0, 0, 0, 0, 0, 2, 2, 16, 13, 10000]
    rig.mem["words"].update({"0x%08x" % (kn + 4 * i): v for i, v in enumerate(w)})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "mdw 0x%08x 16" % kn in rig.calls()[1]
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()   # stdout is capped at SUMMARY_MAX
    for line in ("knob: 20 presses at the pin, 19 events from the scan (7 held for it), 19 acted on",
                 "knob dropped: 1 with another key held, 0 queue full, 0 too fast, 0 with no reason"
                 "; 0 stopped a TX, 0 to channel mode, 0 routed nowhere; 2 from the link",
                 "knob acts: 2 stepped, 16 woke the screen, 1 other; last act 13, step 10000 Hz"):
        assert line in rec, (line, rec)
    rig.mem["words"]["0x%08x" % (kn + 4 * 5)] = 0                  # one press gone with no reason
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "0 too fast, 1 with no reason" in rec, rec
    old = diag_rig(rig, "2400219c 00000040 B pmr171_diag")
    p = rig.run("diag", old)                                     # an image before enc-step: no knob line
    assert p.returncode == 0 and "knob:" not in p.stdout, p.stdout

def test_diag_txlast(rig):
    """tx-meter: pmr171_txlast, the last key-up's peaks, drive and trips, read with the diag block."""
    txl = 0x24003400
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_txlast" % (txl, 4 * 16))
    diag_mem(rig)
    w = [0x54584C32, 3, 7165000, 3010, 23000, 2150, 190, 25, 1000 | 2000 << 16, 1500, 100 | 2300 << 16, 2 | 16 | 3 << 8, 31 | 45 << 16, 0x8000,
         1234 | 57 << 16]
    rig.mem["words"].update({"0x%08x" % (txl + 4 * i): v for i, v in enumerate(w)})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "mdw 0x%08x 15" % txl in rig.calls()[1]
    for line in ("last key-up (3 since start, ended): 7165000 Hz, 3010 ms; peak forward 23.00 W, reflected 2.15 W, SWR 1.90; "
                 "raw counts at the forward peak: forward 1234, reflected 57",
                 "last key-up drive at the forward peak: step 25, DAC1 1000 and 2000, factor 1.500; forward trim 100, "
                 "meter scale 2300 %; the watt limit acted, the heat guard acted",
                 "last key-up PA temperature: at key-up 31 degC, peak while keyed 45 degC, at unkey not known"):
        rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()   # stdout is capped at SUMMARY_MAX
        assert line in rec, (line, rec)
    rig.mem["words"].update({"0x%08x" % txl: 0x54584C31})   # "TXL1", an image before the counts word
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "peak forward 23.00 W, reflected 2.15 W, SWR 1.90\n" in rec and "raw counts" not in rec, rec
    w[1] = 0
    rig.mem["words"].update({"0x%08x" % (txl + 4): 0})
    p = rig.run("diag", elf)
    assert "last key-up: none since start" in p.stdout, p.stdout
    p = rig.run("diag", diag_rig(rig, "2400219c 00000040 B pmr171_diag"))   # an image before tx-meter
    assert p.returncode == 0 and "last key-up" not in p.stdout, p.stdout


KEYLOG = 0x24001230


def test_diag_decodes_rx_settings(rig):
    elf = diag_rig(rig, "2400219c 00000048 B pmr171_diag")
    diag_mem(rig)
    rig.mem["words"].update({"0x%08x" % (DIAG + 64): 0x00020901, "0x%08x" % (DIAG + 68): 0xFF02012C})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    rd = "mdw 0x2400219c 18"
    assert rig.calls()[1] == ["init", rd, "sleep 1000", rd, "shutdown"]
    for line in ("rx settings 0x00020901: mode LSB, DSP active 0x09 (NR 1, NB 1), AGC slow, NB setting 0",
                 "rx store 0xff02012c: filter 300 Hz, store flash, no record of ours: every setting at its default"):
        assert line in p.stdout, (line, p.stdout)


def keylog_mem(rig, last, count, seen, magic=0x4B455953):
    elf = diag_rig(rig, "24001230 00000010 D pmr171_keylog")
    rig.mem["words"].update({"0x%08x" % (KEYLOG + 4 * i): v
                             for i, v in enumerate([magic, last, count, seen])})
    return elf


def test_key_code_names_the_last_press(rig):
    elf = keylog_mem(rig, 30 | 1 << 8 | 1 << 16, 3, 1 << 30 | 1 << 26 | 1 << 16)
    p = rig.run("key-code", elf)
    assert p.returncode == 0, p.stdout
    assert rig.calls()[1] == ["init", "mdw 0x24001230 4", "shutdown"]
    for line in ("key-code: magic ok at 0x24001230",
                 "last key: code 30, short press, from the panel or mic: unnamed",
                 "key events since start: 3",
                 'codes seen: 16 unnamed (PC8, power button candidate), 26 "7" (guess), 30 unnamed'):
        assert line in p.stdout, (line, p.stdout)


def test_key_code_named_long_from_link_none_and_no_magic(rig):
    elf = keylog_mem(rig, 15 | 2 << 8, 1, 1 << 15)
    p = rig.run("key-code", elf)
    assert p.returncode == 0 and 'code 15, long press, from the link: "MODE" (likely)' in p.stdout, p.stdout
    elf = keylog_mem(rig, 0, 0, 0)
    p = rig.run("key-code", elf)
    assert p.returncode == 0 and "no key event since start" in p.stdout, p.stdout
    elf = keylog_mem(rig, 0, 0, 0, magic=0)
    p = rig.run("key-code", elf)
    assert p.returncode == 3 and "key-code: no magic" in p.stdout, p.stdout


def test_key_code_needs_the_elf_and_its_symbol(rig):
    assert "key-code needs an ELF file" in rig.run("key-code").stdout
    elf = diag_rig(rig)
    p = rig.run("key-code", elf)
    assert p.returncode != 0 and "no pmr171_keylog symbol" in p.stdout, p.stdout
    assert len(rig.calls()) == 0 or "mdw" not in str(rig.calls()[1:])


def test_diag_counter_down_is_a_restart(rig):
    elf = diag_rig(rig)
    diag_mem(rig, w2=[90000, 300])
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "dim_ticks 90000 -> 300: went down: the image restarted between the reads" in p.stdout, p.stdout
    # A wrapped difference would print as 4294xxxxxx; the record name holds the time, which can contain "4294".
    assert not re.search(r"\b4294\d{6}\b", p.stdout), p.stdout


def test_diag_counter_from_zero_is_a_start_not_a_rate(rig):
    # 1 Dec 2026, image I: "0 -> 332" was the interrupt starting inside the second, not a slow rate.
    elf = diag_rig(rig)
    diag_mem(rig, w2=[0, 332])
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "dim_ticks 0 -> 332: started between the reads: 332 ticks in under 1 s, not a rate" in p.stdout, p.stdout
    assert "332 in 1 s" not in p.stdout, p.stdout


def test_diag_stopped_and_no_magic(rig):
    elf = diag_rig(rig)
    diag_mem(rig, w2=7, w1=0)
    p = rig.run("diag", elf)
    assert p.returncode == 0 and "dim_ticks 7 -> 7: not moving" in p.stdout, p.stdout
    assert "no reset flag set" in p.stdout
    diag_mem(rig, w0=[0x44494147, 0xFFFFFFFF])
    p = rig.run("diag", elf)
    assert p.returncode == 3 and "diag: no magic in read 2" in p.stdout, p.stdout


@pytest.mark.parametrize("line,why", [
    ("2400219c 00000038 B other_sym", "has no pmr171_diag symbol"),
    ("08020000 00000040 T pmr171_diag", "is not word-aligned RAM"),
    ("2400219c 00000010 B pmr171_diag", "pmr171_diag is 16 bytes")])
def test_diag_refused_without_the_symbol(rig, line, why):
    elf = diag_rig(rig, line)
    p = rig.run("diag", elf)
    assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == []


def test_diag_needs_an_elf(rig):
    diag_rig(rig)
    p = rig.run("diag")
    assert p.returncode == 2 and "diag needs an ELF file" in p.stdout
    p = rig.run("diag", str(rig.backup))
    assert p.returncode == 2 and "not a 32-bit little-endian ARM ELF" in p.stdout
    assert rig.calls() == []


_GIT = subprocess.run(["git", "-C", os.path.dirname(os.path.abspath(__file__)), "rev-parse", "--path-format=absolute",
                       "--git-common-dir"], capture_output=True, text=True).stdout.strip()
RX_ELF = os.path.join(os.path.dirname(_GIT) if _GIT else "/nonexistent", "build/flash/rx-aafc5dc6.elf")  # panel-fix A: 16 diag words


@pytest.mark.skipif(not (os.path.exists(RX_ELF) and shutil.which("arm-none-eabi-nm")),
                    reason="the rx-power ELF or the toolchain's nm is not here")
def test_diag_symbol_in_the_panel_fix_elf():
    assert load_run().diag_symbol(RX_ELF) == DIAG


def test_diag_panel_reset_failed(rig):
    elf = diag_rig(rig)
    diag_mem(rig, w8=0x00000101, w9=0x00031333, w12=0x0103002A, w13=0x27000207, w14=0, w15=0x04400000)
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    for line in ("expanders 0x00000101: failed mask 0x01, started 0x01, exp 0 output 0x0000 (bit 5, the panel reset, low)",
                 "panel reset 0x00031333: done, writes 3 3 3 (0 ok, 1 bus error, 3 not started), I2C stalls 3",
                 "SPI2 failures 42, last status 3, error code 0x01",
                 "SPI2 0x27000207: prescaler /8, 8-bit, mode 3, master 0, soft select 1, kernel clock pll3_p",
                 "exp 0 inputs: not read (the panel reset did not run)",
                 "SPI2 CFG2 0x04400000 after the start-up: AFCNTR 0, SSM 1, MASTER 1, mode 0"):
        assert line in p.stdout, (line, p.stdout)


@pytest.mark.parametrize("n, ok", [(694892, True), (694912, True), (694913, False), (694880, False),
                                   (694944, False), (0, False)])
def test_landed_takes_the_count_rounded_to_32_bytes(n, ok):
    run = load_run()
    ctx = {"chunks": [(0x08020000, b"\xff" * 694892, "/x/app.bin", None)]}
    bad = run.landed(ctx, "wrote %d bytes from file /x/app.bin in 9.1s (74.5 KiB/s)\n" % n)
    assert (bad == []) == ok, bad


def test_landed_exact_multiple_of_32_takes_only_itself():
    run = load_run()
    ctx = {"chunks": [(0x08020000, b"\xff" * 64, "/x/a.bin", None)]}
    assert run.landed(ctx, "wrote 64 bytes from file /x/a.bin\n") == []
    assert run.landed(ctx, "wrote 96 bytes from file /x/a.bin\n") != []


LCDLOG = 0x24002400
LCDLOG_NM = "2400219c 00000040 B pmr171_diag\n24002400 000003a0 B pmr171_lcdlog"


def be_bytes(v, n):
    return [v >> 8 * (n - 1 - i) & 0xFF for i in range(n)]


def lcdlog_mem(rig, raw_id=None, raw_st=None, pm=(0x9C, 0x00), misc=1 << 24, restart=(5003, 30),
               magic=0x4C434C47):
    """A made-up pmr171_lcdlog: 4 commands, the last a RAMWR through WriteIndexSpi."""
    ids = raw_id if raw_id is not None else be_bytes(0x858552 << 7, 4)   # the dummy clock first
    st = raw_st if raw_st is not None else be_bytes(0x84530000 << 7, 5)
    w = [0] * 232
    w[0:8] = [magic, 4, 1, sum(b << 8 * i for i, b in enumerate(ids)),
              sum(b << 8 * i for i, b in enumerate(st[:4])),
              st[4] | pm[0] << 8 | pm[1] << 16 | misc, restart[0], restart[1]]
    for i, (c, path, n, t) in enumerate([(0x01, 0, 0, 100), (0x11, 0, 0, 250), (0x3A, 0, 1, 400),
                                         (0x2C, 1, 153600, 900)]):
        w[8 + 2 * i], w[9 + 2 * i] = c | path << 8 | n << 10, t
    for c, n in ((0x01, 1), (0x11, 1), (0x3A, 1), (0x2C, 0xFFFF), (0x8F, 2)):
        w[104 + c // 2] |= n << 16 * (c % 2)
    rig.mem["words"].update({"0x%08x" % (LCDLOG + 4 * i): v for i, v in enumerate(w)})


def flat(text):
    """stdout's lines with the record's (the summary is capped), spaces squeezed."""
    rec = re.findall(r"^record: (\S+)$", text, re.M)
    full = text + "".join(open(r).read() for r in rec)
    return [" ".join(l.split()) for l in full.splitlines()]


def test_diag_reads_and_decodes_the_command_log(rig):
    elf = diag_rig(rig, LCDLOG_NM)
    diag_mem(rig)
    lcdlog_mem(rig)
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    rd = "mdw 0x2400219c 16"
    assert rig.calls()[1] == ["init", rd, "sleep 1000", rd, "mdw 0x24002400 232", "shutdown"]
    out = flat(p.stdout)
    for line in ("lcdlog: 4 commands, 1 through WriteIndexSpi; first 4:",
                 "0 100 ms 0x01 SWRESET bus data 0",
                 "1 250 ms 0x11 SLPOUT bus data 0",
                 "2 400 ms 0x3a COLMOD bus data 1",
                 "3 900 ms 0x2c RAMWR index data 153600",
                 "command counts: 0x01 SWRESET 1, 0x11 SLPOUT 1, 0x2c RAMWR 65535+, 0x3a COLMOD 1, 0x8f 2",
                 "panel read-back raw: RDDID 42 c2 a9 00, RDDST 42 29 80 00 00, RDDPM 9c 00",
                 "after the one-clock dummy (24- and 32-bit reads): RDDID 0x858552 (ST7789V 0x858552), "
                 "RDDST 0x84530000; RDDPM 0x9c, no dummy (0x9c: booster, awake, normal, display on)",
                 "re-start at 5003 ms, after command 30"):
        assert line in out, (line, p.stdout)


def test_diag_command_log_idle_line_and_not_run(rig):
    elf = diag_rig(rig, LCDLOG_NM)
    diag_mem(rig)
    lcdlog_mem(rig, raw_id=[0xFF] * 4, raw_st=[0xFF] * 5, pm=(0xFF, 0xFF), misc=1 << 24 | 1 << 26,
               restart=(0, 0))
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    out = flat(p.stdout)
    assert ("panel read-back raw: RDDID ff ff ff ff, RDDST ff ff ff ff ff, RDDPM ff ff all 0xff: the "
            "line's idle level, so MISO (PI2) may not reach the panel; SPI2 failed on RDDST") in out, p.stdout
    assert "re-start: not run" in out
    lcdlog_mem(rig, misc=0, magic=0)
    p = rig.run("diag", elf)
    assert p.returncode == 0 and "lcdlog: no magic (0x00000000; want 0x4c434c47): the panel start-up has " \
        "not run" in flat(p.stdout), p.stdout
    lcdlog_mem(rig, misc=0)
    assert "panel read-back: not run" in flat(rig.run("diag", elf).stdout)


def test_diag_refuses_a_short_command_log(rig):
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n24002400 00000100 B pmr171_lcdlog")
    p = rig.run("diag", elf)
    assert p.returncode == 2 and "pmr171_lcdlog is 256 bytes" in p.stdout, p.stdout
    assert rig.calls() == []


def test_diag_reads_the_band_path_variant(rig):
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n24016548 0000001c B pmr171_expanders\n"
                   "24000cb0 00000014 D pmr171_rfpath_diag")
    diag_mem(rig)
    rig.mem["words"].update({"0x%08x" % (0x24000cb0 + 4 * i): v for i, v in enumerate(
        [91, 0, 0, 145018000, 0x06FF0201])})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert rig.calls()[1][-2] == "mdw 0x24000cb0 5", rig.calls()
    out = flat(p.stdout)
    for line in ("band path: 91 calls, 0 variant reads failed, last apply 0 (OK) at 145018000 Hz",
                 "band path variant: row 0 read, A 2, model setting 0xff, model used 6"):
        assert line in out, (line, p.stdout)
    rig.mem["words"]["0x%08x" % (0x24000cb0 + 16)] = 0xFFFF0202
    p = rig.run("diag", elf)
    assert "band path variant: row 0 not in the tables, A 2, model setting 0xff, model used none " \
        "(nothing switched)" in flat(p.stdout), p.stdout


def test_diag_reads_the_band_path(rig):
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n24016548 0000001c B pmr171_expanders\n"
                   "24000cb0 00000010 D pmr171_rfpath_diag")
    diag_mem(rig)
    rig.mem["words"].update({"0x%08x" % (0x24016548 + 4 * i): v for i, v in enumerate(
        [0x08001234, 0x408E0028, 0x0C001840, 0x44001080, 0x08035AB4, 0x00FF, 0x2, 0])})
    rig.mem["words"].update({"0x%08x" % (0x24000cb0 + 4 * i): v for i, v in enumerate(
        [5, 1, 0xFFFFFFFF, 7100000])})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    rd = "mdw 0x2400219c 16"
    assert rig.calls()[1] == ["init", rd, "sleep 1000", rd, "mdw 0x24016548 7",
                              "mdw 0x24000cb0 4", "shutdown"]
    out = flat(p.stdout)
    for line in ("expanders: started 0xff, FM audio 0, FM moves refused 2; outputs 0:0x0028 "
                 "1:0x408e 2:0x1840 3:0x0c00 4:0x1080 5:0x4400 6:0x5ab4 7:0x0803",
                 "band path: 5 calls, 1 variant reads failed, last apply -1 (none yet) at 7100000 Hz"):
        assert line in out, (line, p.stdout)


def test_mpu_left_names_each_region():
    """store-review-3: MPU_Config's record of the regions 3-15 an earlier stage left on."""
    run = load_run()
    w = [0] * 27
    w[0] = 0x4D << 24 | 16 << 16 | 1 << 5
    w[5], w[6] = 0x08000005, 1 | 20 << 1 | 1 << 17 | 3 << 24      # region 5: 2 MB at 0x08000000, TEX 0 C 1
    lines = run.mpu_lines([(0x20002000, 4, w)], {"mpu": 0x20002000})
    assert lines == ["mpu left 0x4d100020: 16 regions in MPU_TYPE; on before MPU_Config, now off: 5",
                     "mpu left region 5: RBAR 0x08000005 RASR 0x03020029: base 0x08000000, 2 MB, TEX 0 C 1 B 0"
                     " S 0, cached, AP 3, XN 0, subregions off 0x00; covers bank 2"]
    assert run.mpu_region_line(3, 0x24000003, 1 | 18 << 1 | 1 << 19).endswith(
        "512 KB, TEX 1 C 0 B 0 S 0, not cached, AP 0, XN 0, subregions off 0x00")
    w[0] = 0x4D << 24 | 16 << 16
    assert run.mpu_lines([(0x20002000, 4, w)], {"mpu": 0x20002000}) == [
        "mpu left 0x4d100000: 16 regions in MPU_TYPE; none of 3-15 on before MPU_Config"]
    assert run.mpu_lines([(0x20002000, 4, [0] * 27)], {"mpu": 0x20002000}) == [
        "mpu left 0x00000000: not recorded, MPU_Config has not run this image"]
    assert run.mpu_lines([], {"mpu": 0x20002000}) == ["mpu left: the read of pmr171_mpu_left missing"]
    assert run.mpu_lines([], {}) == []


def test_store_state_names_the_failed_step():
    """rx-store's words 2-3: the step, the flash word and bank 2's error bits; an image
    before rx-store (2 words) still reads its line."""
    run = load_run()
    reads = [(0x20001000, 4, [0x00030001, 0x0000FFFF, 0x00000106, 0x00400002])]
    lines = run.store_lines(reads, {"store": 0x20001000, "store_n": 4})
    assert lines[1] == ("store failure 0x00000106 0x00400002: program failed, flash word 1 of"
                        " sector 10 (0x08140020); SR2 OPERR; HAL code PGS")
    assert "flash start failed, code 0x0001" in lines[0]
    assert run.store_lines(reads, {"store": 0x20001000}) == lines[:1]
    assert run.store_fail_line(0, 0) == "store failure: none since start"
    assert run.store_fail_line(8 | 2 << 8 | 1 << 22 | 2 << 26 | 1 << 30, 1 << 26) == (
        "store note 0x48400208 0x04000000: read back passed within 2-3 reads, flash word 2 of sector 10"
        " (0x08140040); first read unreadable, SR2 DBECCERR, bus fault status 0x00")
    assert run.store_fail_line(8 | 3 << 23 | 15 << 26, 0) == (
        "store failure 0x3d800008 0x00000000: read back differs after 16384 or more reads, flash word 0"
        " of sector 10 (0x08140000); first read word 3 read 0x00000000")
    # the index counts from sector 10, the label names sector 12
    assert run.store_fail_line(0x3C200208, 0xFFFFFFFF) == (
        "store failure 0x3c200208 0xffffffff: read back differs after 16384 or more reads, flash word 2"
        " of sector 12 (0x08180040); first read word 0 read 0xffffffff")
    # store-13: a program that ended after the HAL's wait, passed and failed
    assert run.store_fail_line(0xCC000108, 0xFFFFFFFF) == (
        "store note 0xcc000108 0xffffffff: read back passed within 4-7 reads, the program ended after"
        " the HAL's wait (EOP seen late), flash word 1 of sector 10 (0x08140020); first read word 0"
        " read 0xffffffff")
    assert run.store_fail_line(0x7C000109, 0xFFFFFFFF) == (
        "store note 0x7c000109 0xffffffff: read back blank after 16384 or more reads, passed after a"
        " second issue, flash word 1 of sector 10 (0x08140020); first read word 0 read 0xffffffff")
    assert run.store_fail_line(0x3C000009, 0xFFFFFFFF) == (
        "store failure 0x3c000009 0xffffffff: read back blank after 16384 or more reads, still wrong"
        " after a second issue, flash word 0 of sector 10 (0x08140000); first read word 0 read 0xffffffff")
    assert run.store_fail_line(0xBC000008, 0xFFFFFFFF) == (
        "store failure 0xbc000008 0xffffffff: read back differs after 16384 or more reads, the program"
        " ended after the HAL's wait (EOP seen late), flash word 0 of sector 10 (0x08140000); first"
        " read word 0 read 0xffffffff")
    assert run.store_fail_line(0x3C00000A, 0xFFFFFFFF) == (
        "store failure 0x3c00000a 0xffffffff: read back blank after 16384 or more reads though the HAL"
        " saw the program end (EOP), not issued again, flash word 0 of sector 10 (0x08140000); first"
        " read word 0 read 0xffffffff")


def test_flash_state_row(rig):
    """store-12: bank 2's registers, sector 10's and 12's first flash words, decoded."""
    regs = {0x01C: 0x0BC6AAF0, 0x00C: 0x00000031, 0x010: 0, 0x10C: 0x00000033,
            0x110: 0x00210004, 0x128: 0x000000FF, 0x130: 0x800000FF, 0x138: 0x000000FB,
            0x160: 0x00000802}
    for o in range(0, 0x168, 4):
        rig.mem["words"]["0x%08x" % (0x52002000 + o)] = regs.get(o, 0)
    for i in range(32):
        rig.mem["words"]["0x%08x" % (0x08140000 + 4 * i)] = 0x5A5A0000 + i if i < 8 else 0xFFFFFFFF
        rig.mem["words"]["0x%08x" % (0x08180000 + 4 * i)] = 0xFFFFFFFF
    p = rig.run("flash-state")
    assert p.returncode == 0, p.stdout
    for line in ("flash regs: OPTSR_CUR 0x0bc6aaf0 (SWAP_BANK 0); CR1 0x00000031 (LOCK); "
                 "SR1 0x00000000 (clear)",
                 "bank 2: CR2 0x00000033 (LOCK PG); SR2 0x00210004 (QW EOP INCERR); "
                 "ECC_FA2 0x00000802",
                 "bank 2 protection: WPSN_CUR2 0x000000fb (write-protected: sector 10); PCROP none; secure none",
                 "sector 10 word 0 (0x08140000): " + " ".join("%08x" % (0x5A5A0000 + i) for i in range(8)),
                 "sector 10 word 1 (0x08140020): blank", "sector 12 word 3 (0x08180060): blank"):
        assert line in p.stdout, (line, p.stdout)


def test_flash_state_commands(rig):
    p = rig.run("flash-state", "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "row flash-state: ") == ["init", "mdw 0x52002000 90", "mdw 0x08140000 32",
                                            "mdw 0x08180000 32", "shutdown"]


# diag-problems: the last line lists what is not zero, and with --since what is new or rose
run_mod = load_run()
FULL_OK = [
    "SPI2 failures 0, last status 0, error code 0x00",
    "expanders 0x0020ff00: failed mask 0x00, started 0xff, exp 0 output 0x0020 (bit 5, the panel reset, high)",
    "panel reset 0x00001000: done, writes 0 0 0 (0 ok, 1 bus error, 3 not started), I2C stalls 0",
    "rx store 0x00020000: filter 0 Hz, store serial EEPROM, no record of ours: every setting at its default",
    "store state 0x00030000 0x00010000: flash start ok; before the unlock bank 1 locked, bank 2 locked; "
    "bank 2 unlocked after; last save ok, saves since start 1",
    "store failure: none since start",
    "band path: 7 calls, 0 variant reads failed, last apply 0 (OK) at 7100000 Hz"]
ALL_SYMS = {"diag": 1, "lcdlog": 2, "exps": 3, "rfpd": 4, "store": 5}


def test_problems_none():
    assert run_mod.problems_line(FULL_OK, ALL_SYMS) == "problems: none"


def test_problems_one_counter():
    ln = [FULL_OK[0].replace("failures 0", "failures 4")] + FULL_OK[1:]
    assert run_mod.problems_line(ln, ALL_SYMS) == "problems: SPI2 failures 4"


def test_problems_several():
    ln = ["SPI2 failures 9, last status 2, error code 0x05",
          FULL_OK[1].replace("mask 0x00", "mask 0x03"),
          FULL_OK[2].replace("stalls 0", "stalls 2").replace("writes 0 0 0", "writes 1 0 3"),
          "rx store 0x05020000: filter 0 Hz, store error, no store, no record of ours: every setting at its default",
          FULL_OK[4].replace("flash start ok", "flash start failed, code 0x0001"),
          "store failure 0x00000203 0x00020000: erase failed, sector 2; SR2 WRPERR; HAL code none"]
    out = run_mod.problems_line(ln, ALL_SYMS)
    for t in ("SPI2 failures 9", "SPI2 error code 5", "expander failed mask 3", "panel reset I2C stalls 2",
              "panel reset failed writes 2", "store error state 0x05", "Flash_Init failed: 0x0001",
              "store failure: 0x00000203 0x00020000: erase failed"):
        assert t in out, (t, out)
    assert "problems: none" not in out


def test_problems_missing_read_and_symbol():
    ln = ["error: the two reads of pmr171_diag missing in openocd output"]
    out = run_mod.problems_line(ln, {"diag": 1, "store": None, "lcdlog": 2})
    assert "a read failed: the two reads of pmr171_diag missing" in out
    assert "symbol pmr171_store_state missing from the ELF" in out
    assert "lcdlog" not in out
    assert "store read missing" in run_mod.problems_line(
        ["store state: the read of pmr171_store_state missing"], ALL_SYMS)


def test_problems_since(tmp_path):
    old = tmp_path / "20260101T000000Z-diag-a.txt"
    old.write_text("junk\n== summary\n" + "\n".join(
        ["SPI2 failures 4, last status 0, error code 0x00", FULL_OK[1],
         FULL_OK[2].replace("stalls 0", "stalls 1"), "problems: SPI2 failures 4"]) + "\n")
    since = run_mod.read_since(str(old))
    assert since == {"SPI2 failures": 4, "panel reset I2C stalls": 1}
    now = ["SPI2 failures 6, last status 0, error code 0x00", FULL_OK[1],
           FULL_OK[2].replace("stalls 0", "stalls 1"),
           FULL_OK[4].replace("flash start ok", "flash start failed, code 0x0001")]
    out = run_mod.problems_line(now, ALL_SYMS, since, str(old))
    assert out.endswith("| since %s: SPI2 failures rose 4 -> 6; Flash_Init failed new" % old.name), out
    same = run_mod.problems_line(now[:1] + now[1:3], ALL_SYMS, {"SPI2 failures": 6, "panel reset I2C stalls": 1}, "x")
    assert same.endswith("since x: nothing new")


def test_diag_ends_with_problems_line(rig):
    elf = diag_rig(rig)
    diag_mem(rig, w12=4)
    p = rig.run("diag", elf)
    last = p.stdout.splitlines()[-2]          # the record line is last
    assert last.startswith("problems: SPI2 failures 4; symbol pmr171_lcdlog missing"), p.stdout
    rec = [ln for ln in p.stdout.splitlines() if ln.startswith("record: ")][0][8:]
    p2 = rig.run("diag", elf, "--since", rec)
    assert "since " in p2.stdout.splitlines()[-2] and "nothing new" in p2.stdout.splitlines()[-2], p2.stdout
    assert "only diag takes --since" in rig.run("probe", "--since", rec).stdout


# diag-dma: the panel DMA's counters and the waterfall's lines a second
class FakeRec:
    def __init__(self, name):
        self.path = name


def dma_words(runs=0, fb=0, to=0, wf=0):
    return [0] * 18 + [runs, fb | to << 16, wf]


def test_dma_none_wrong():
    out = run_mod.dma_lines(dma_words(5000, 0, 0, 120), FakeRec("x"), {}, 21)
    assert out == ["panel DMA: runs 5000, fallbacks 0, timed out 0, waterfall lines 120"]
    assert run_mod.problems_line(FULL_OK + out, ALL_SYMS) == "problems: none"


def test_dma_fallback_and_timeout():
    out = run_mod.dma_lines(dma_words(10, 3, 0, 1), FakeRec("x"), {}, 21)
    assert run_mod.problems_line(FULL_OK + out, ALL_SYMS) == "problems: panel DMA fallbacks 3"
    out = run_mod.dma_lines(dma_words(10, 3, 2, 1), FakeRec("x"), {}, 21)
    assert out[0] == "panel DMA: runs 10, fallbacks 3, timed out 2, waterfall lines 1"
    assert run_mod.problems_line(FULL_OK + out, ALL_SYMS) == "problems: panel DMA fallbacks 3; panel DMA timed out 2"
    out = run_mod.dma_lines(dma_words(10, 0, 4, 1), FakeRec("x"), {}, 21)
    assert run_mod.problems_line(FULL_OK + out, ALL_SYMS) == "problems: panel DMA timed out 4"


def test_dma_rate_and_older_image(tmp_path):
    old = tmp_path / "20260101T000000Z-diag-a.txt"
    old.write_text("junk\n== summary\npanel DMA: runs 100, fallbacks 0, timed out 0, waterfall lines 40\n")
    sw = run_mod.since_wf(str(old))
    assert sw == (40, run_mod.stamp_epoch(old.name)) and sw[1] is not None
    ctx = {"since_wf": sw}
    out = run_mod.dma_lines(dma_words(900, 0, 0, 340), FakeRec("20260101T000100Z-diag-b.txt"), ctx, 21)
    assert out[1] == "waterfall: 5.0 lines a second (40 -> 340 in 60 s)", out
    out = run_mod.dma_lines(dma_words(900, 0, 0, 10), FakeRec("20260101T000100Z-diag-b.txt"), ctx, 21)
    assert "went down" in out[1]
    out = run_mod.dma_lines(dma_words(900, 0, 0, 340), FakeRec("odd.txt"), ctx, 21)
    assert "not worked out" in out[1]
    assert run_mod.since_wf(str(tmp_path / "20260101T000000Z-diag-c.txt")) is None if (tmp_path / "20260101T000000Z-diag-c.txt").write_text("== summary\n") else True
    old16 = run_mod.dma_lines([0] * 16, FakeRec("x"), ctx, 16)
    assert old16 == ["panel DMA: not in this image (an older build), nothing to read"]
    assert run_mod.problems_line(FULL_OK + old16, ALL_SYMS) == "problems: none"


def test_diag_prints_dma_through_the_rig(rig):
    elf = diag_rig(rig, "2400219c 00000054 B pmr171_diag")
    diag_mem(rig)
    rig.mem["words"].update({"0x%08x" % (DIAG + 4 * i): v for i, v in ((18, 7), (19, 2 | 1 << 16), (20, 33))})
    p = rig.run("diag", elf)
    assert "panel DMA: runs 7, fallbacks 2, timed out 1, waterfall lines 33" in p.stdout, p.stdout
    assert "mdw 0x2400219c 21" in rig.calls()[1], rig.calls()[1]
    assert "panel DMA fallbacks 2; panel DMA timed out 1" in p.stdout.splitlines()[-2], p.stdout


# rom-check and rom-dfu (usb-cable's device test 1): the chip's ROM updater over USB-C

ROM_CHECK = ["init", "mdw 0x1ff09800 2", "mdw 0x38000000", "mdw 0x58020000", "mdw 0x58020010",
             "mdw 0x58020014", "mdw 0x58020024", "shutdown"]
ROM_ENTER = ["init", "mdw 0x1ff09800 2", "halt", "mdw 0x38000000", "mww 0x38000000 0x00000099",
             "mdw 0x38000000", "reset run", "sleep 300", "mdw 0x58020000", "mdw 0x58020010",
             "mdw 0x58020014", "mdw 0x58020024"] + ["mdw 0xe000101c"] * 3 + [
             "mdw 0x38000000", "shutdown"]
ROM_LEAVE = ["init", "halt", "mww 0x38000000 0x00000000", "mdw 0x38000000", "reset run",
             "shutdown"]
# PA9 in the ROM as USART1_TX idles: alternate function 7, pin high
PA9_AF7 = {"0x58020000": 0xABEBFFFF, "0x58020010": 0x00000200, "0x58020014": 0,
           "0x58020024": 0x00000070}


def rom_rig(rig, sp=0x24040000, usb=True):
    rig.mem["words"].update({"0x1ff09800": sp, "0x1ff09804": 0x1FF0A001})
    rig.mem["on"] = {"rom": dict(PA9_AF7, **{"0xe000101c": 0x1FF0A1F2})}
    rig.env["PMR171_USB_DEVICES"] = str(rig.tmp / "usb")
    (rig.tmp / "usb").mkdir()
    if usb:
        rig.env["STANDIN_USB"] = str(rig.tmp / "usb")


def rom_writes(calls):
    return [c for cmds in calls for c in cmds if c.startswith(("mw", "mmw", "flash", "load"))]


@pytest.mark.parametrize("sp,code,line", [
    (0x24040000, 0, "SP in 0x24000000-0x24100000, so the stock bootloader jumps"),
    (0x20020000, 3, "SP outside 0x24000000-0x24100000, so the stock bootloader skips the jump")])
def test_rom_check_reads_only(rig, sp, code, line):
    rig.mem["words"].update({"0x1ff09800": sp, "0x1ff09804": 0x1FF0A001}, **PA9_AF7)
    p = rig.run("rom-check")
    assert p.returncode == code, p.stdout
    assert rig.calls() == [GUARDS, ROM_CHECK]
    assert line in p.stdout
    assert "PA9: mode af, af7 USART1_TX, odr 0, idr 1: driven high (af7)" in p.stdout


@pytest.mark.parametrize("regs,high,text", [
    ((0xABEBFFFF, 0x200, 0, 0x70), True, "mode af, af7 USART1_TX, odr 0, idr 1: driven high (af7)"),
    ((0x00040000, 0x200, 0x200, 0), True, "mode out, af0, odr 1, idr 1: driven high (output, ODR 1)"),
    ((0x00040000, 0, 0, 0), False, "mode out, af0, odr 0, idr 0: driven low"),
    ((0xABF3FFFF, 0x200, 0, 0x70), False, "mode in, af7 USART1_TX, odr 0, idr 1: not driven (in), level 1"),
    ((0xABFFFFFF, 0, 0, 0), False, "mode analog, af0, odr 0, idr 0: not driven (analog), level 0"),
    ((0, 0, 0, 0), False, "GPIOA's clock may be off")])
def test_pa9_fields(regs, high, text):
    h, line = load_run().pa9_text(*regs)
    assert h == high and text in line, line


def test_rom_dfu_needs_write(rig):
    for args, why in ((["rom-dfu"], "it needs --write"),
                      (["rom-dfu", "--write", "--reset"], "only dtcm-reset, iwdg-reset, fault-ignore, "
                                               "core-state take --reset")):
        p = rig.run(*args)
        assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == []


def test_rom_dfu_writes_only_the_ram_mark():
    run = load_run()
    run.check_ops("rom-dfu", run.rom_enter_cmds())
    run.check_ops("rom-dfu", run.ROM_LEAVE_CMDS)
    for bad in ("mww 0x38000004 0x00000099", "mww 0x08020000 0x00000099",
                "mww 0x38000000 0x00000055", "mww 0x38000000 0x00000099 ", "mwh 0x38000000 0x0099",
                "mwb 0x38000000 0x99", "mmw 0x38000000 0x00000099 0", "reset halt",
                "flash write_image erase {/tmp/x.bin} 0x08020000 bin", "flash erase_sector 0 1 1",
                "mdw 0x38000000; mww 0x38000004 1", "mww 0x58020018 0x00000200"):
        with pytest.raises(run.Refused):
            run.check_ops("rom-dfu", ["init", "halt", bad, "shutdown"])


def test_rom_dfu_enters_sees_dfu_and_leaves(rig):
    rom_rig(rig)
    p = rig.run("rom-dfu", "--write")
    assert p.returncode == 0, p.stdout
    calls = rig.calls()
    assert calls == [GUARDS, ROM_ENTER, ROM_LEAVE]
    assert rom_writes(calls) == ["mww 0x38000000 0x00000099", "mww 0x38000000 0x00000000"]
    out = p.stdout + (rig.runs / rig.records()[0]).read_text()
    for line in ("mark 0x38000000: 0x00000000 before, 0x00000099 after the write, 0x00000000",
                 "in the ROM, PA9: mode af, af7 USART1_TX, odr 0, idr 1: driven high",
                 "PC samples 1ff0a1f2 1ff0a1f2 1ff0a1f2: in the ROM", "0483:df11 seen",
                 "interface 1-2:1.0: @Internal Flash   /0x08000000/16*128Kg",
                 "with no 30 s wait", "leave: mark 0x38000000 back to 0, reset and run",
                 "the ROM ran inside it"):
        assert line in out, line
    assert p.stdout.splitlines()[-2] == ("rom-dfu: 0483:df11 seen, PA9 driven high in the ROM; "
                                         "wait 30 s, then run diag")
    assert not list((rig.tmp / "usb").iterdir())


def test_rom_dfu_no_dfu_still_leaves(rig):
    rom_rig(rig, usb=False)
    p = rig.run("rom-dfu", "--write")
    assert p.returncode == 3, p.stdout
    assert rig.calls() == [GUARDS, ROM_ENTER, ROM_LEAVE]
    assert "no 0483:df11 on this PC within 10 s" in p.stdout
    assert p.stdout.splitlines()[-2].endswith("wait 30 s, then run diag")


@pytest.mark.parametrize("fail", ["mww 0x38000000 0x00000099", "mdw 0x58020000"])
def test_rom_dfu_leaves_after_a_failed_step(rig, fail):
    rom_rig(rig)
    rig.env["STANDIN_FAIL_AT"] = fail
    p = rig.run("rom-dfu", "--write")
    assert p.returncode == 1, p.stdout
    calls = rig.calls()
    assert calls[0] == GUARDS and calls[1] == ROM_ENTER and calls[2] == ROM_LEAVE
    assert "error: rom-dfu enter session failed: Error: stand-in failure at " + fail in p.stdout
    assert "leave: mark 0x38000000 back to 0, reset and run: our app is starting" in p.stdout
    assert "0483:df11" not in p.stdout.splitlines()[-2] or "no 0483:df11" in p.stdout
    assert p.stdout.splitlines()[-2].endswith("wait 30 s, then run diag")


@pytest.mark.parametrize("fail,why", [("halt", "SWD could not attach"),
                                      ("reset run", "leave failed")])
def test_rom_dfu_leave_failure_names_the_power_cycle(rig, fail, why):
    rom_rig(rig)
    rig.env["STANDIN_FAIL_AT"] = fail
    p = rig.run("rom-dfu", "--write")
    assert p.returncode == 1, p.stdout
    assert len(rig.calls()) == 3
    assert why in p.stdout and "the owner turns the radio off and on" in p.stdout
    assert p.stdout.splitlines()[-2].endswith("turn the radio off and on, then wait 30 s and "
                                              "run diag")


def test_rom_dfu_refuses_with_dfu_already_there(rig):
    rom_rig(rig)
    run_dir = rig.tmp / "usb" / "3-1"
    run_dir.mkdir()
    (run_dir / "idVendor").write_text("0483\n")
    (run_dir / "idProduct").write_text("df11\n")
    p = rig.run("rom-dfu", "--write")
    assert p.returncode == 2 and "a 0483:df11 device is on this PC already" in p.stdout
    assert rig.calls() == [GUARDS]


def test_rom_rows_dry_run(rig):
    p = rig.run("rom-check", "--dry-run")
    assert p.returncode == 0 and dry(p, "row rom-check: ") == ROM_CHECK
    p = rig.run("rom-dfu", "--dry-run")
    assert p.returncode == 0 and dry(p, "row rom-dfu: ") == ROM_ENTER
    assert dry(p, "leave (always, whatever happened): ") == ROM_LEAVE
    assert rig.calls() == []


# verify-protected: sectors 0, 14 and 15 read back for A8, nothing written

PROT = {0: "0x08000000", 14: "0x081c0000", 15: "0x081e0000"}


def only_reads(rig):
    """Every session the row sent holds reads only: no write, erase, halt or reset."""
    for cmds in rig.calls():
        for c in cmds:
            verb = c.split(" {")[0].split()[0]
            assert verb in ("init", "mdw", "dump_image", "shutdown"), c
            assert not any(f in c.split(" {")[0] for f in FORBIDDEN), c


def test_verify_protected_all_match(rig):
    rig.flash.write_bytes(pattern(0))
    p = rig.run("verify-protected")
    assert p.returncode == 0, p.stdout
    assert all("sector %d: match" % n in p.stdout for n in PROT)
    assert "verify-protected: sectors 0, 14, 15 match the backup" in p.stdout
    cmds = rig.calls()[1]
    assert [c.split(" {")[0] for c in cmds] == ["init"] + ["dump_image"] * 3 + ["shutdown"]
    assert [c.split("} ")[1] for c in cmds[1:4]] == ["%s 0x20000" % PROT[n] for n in (0, 14, 15)]
    assert not re.search(r"[0-9a-f]{16}", p.stdout)            # no bytes, no hashes
    rec = (rig.runs / rig.records()[-1]).read_text()
    assert all(re.search(r"sector %d: device [0-9a-f]{64} backup [0-9a-f]{64} ok" % n, rec)
               for n in PROT)
    only_reads(rig)
    assert rig.flash.read_bytes() == pattern(0)


def test_verify_protected_sector0_differs(rig):
    dev = bytearray(pattern(0))
    dev[3] ^= 1
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("verify-protected")
    assert p.returncode == 3, p.stdout
    assert "sector 0: differs" in p.stdout and "sector 15: match" in p.stdout
    assert "verify-protected: sectors 0 differ from the backup" in p.stdout
    rec = (rig.runs / rig.records()[-1]).read_text()
    assert re.search(r"sector 0: device [0-9a-f]{64} backup [0-9a-f]{64} DIFFERS", rec)
    only_reads(rig)
    assert rig.flash.read_bytes() == bytes(dev)


def test_verify_protected_sector14_equals_saved_copy(rig):
    sd = str(rig.tmp / "stores")
    dev = bytearray(pattern(0))
    dev[S14 + 7] ^= 1
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("verify-protected", "--store-dir", sd)
    assert p.returncode == 3 and "sector 14: differs" in p.stdout      # no copy yet
    assert rig.run("save-store", "--store-dir", sd).returncode == 0
    p = rig.run("verify-protected", "--store-dir", sd)
    assert p.returncode == 0, p.stdout
    assert "sector 14: differs from the backup, matches the saved copy store-" in p.stdout
    dev[15 * SEC] ^= 1                     # sector 15 still has to match the backup
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("verify-protected", "--store-dir", sd)
    assert p.returncode == 3 and "sectors 15 differ" in p.stdout
    only_reads(rig)


def test_verify_protected_short_read(rig):
    rig.flash.write_bytes(pattern(0)[:15 * SEC + 100])     # sector 15 comes back short
    p = rig.run("verify-protected")
    assert p.returncode == 1 and "error: readback of sector 15 missing or short" in p.stdout
    rig.flash.write_bytes(pattern(0))
    rig.env["STANDIN_FAIL_AT"] = "dump_image"
    p = rig.run("verify-protected")
    assert p.returncode == 1 and "error: openocd failed" in p.stdout
    only_reads(rig)


def test_verify_protected_refused_at_level1(rig):
    rig.flash.write_bytes(pattern(0))
    rig.mem["words"][OPTSR] = 0x0BC6BBF0
    p = rig.run("verify-protected")
    assert p.returncode == 2 and "refused: readout protection level 1" in p.stdout
    assert rig.calls() == [GUARDS]
    rig.mem["words"][OPTSR] = 0x0BC6AAF0
    p = rig.run("verify-protected", "--reset")
    assert p.returncode == 2 and "take --reset" in p.stdout
    assert rig.calls() == [GUARDS]
    p = rig.run("verify-protected", "--write")      # ignored, as on every read row: still reads only
    assert p.returncode == 0, p.stdout
    only_reads(rig)
    assert rig.flash.read_bytes() == pattern(0)


def test_verify_protected_backup_hash_guard(rig):
    record_hash(rig)
    b = bytearray(rig.backup.read_bytes())
    b[0] ^= 1
    rig.backup.write_bytes(bytes(b))
    p = rig.run("verify-protected")
    assert p.returncode == 2 and "differs from" in p.stdout and "recorded at its first read" in p.stdout
    only_reads(rig)
    assert rig.flash.read_bytes() == pattern(0)


# key: the SWD key word in SRAM4, a RAM write only
KEY_W = "mww 0x38000020 0x%08x"


def test_key_needs_write_and_a_code(rig):
    for args, why in ((["key", "--key", "5"], "it needs --write"),
                      (["key", "--write"], "key needs --key 0-31"),
                      (["key", "--write", "--key", "32"], "key needs --key 0-31")):
        p = rig.run(*args)
        assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == []


def test_key_writes_only_its_word():
    run = load_run()
    run.check_ops("key", run.key_cmds(run.key_word(5, True)))
    for bad in ("mww 0x38000000 0x00000099", KEY_W % 0x1234, KEY_W % 0x4B590305, KEY_W % 0x4B590120,
                "mww 0x08020000 0x4b590105", "mdw 0x38000000", "reset run", "halt", "sleep 9000"):
        with pytest.raises(run.Refused):
            run.check_ops("key", ["init", bad, "shutdown"])


def test_key_taken(rig):
    run = load_run()
    rig.mem["on"] = {"sleep": {"0x38000020": 0}}
    p = rig.run("key", "--write", "--key", "5", "--long")
    assert p.returncode == 0 and "taken: the firmware read the word" in p.stdout, p.stdout
    assert run.key_cmds(0x4B590205) in rig.calls(), rig.calls()


def test_key_not_taken_is_withdrawn(rig):
    run = load_run()
    p = rig.run("key", "--write", "--key", "5")
    assert p.returncode == 3 and "not taken in 500 ms: withdrawn (now 0x00000000)" in p.stdout, p.stdout
    assert rig.calls()[-1] == run.key_cmds(0x4B590105)


# nor-read (nor-flash): the SPI NOR read through pmr171_nor's buffer
NOR_BASE = 0x240370c0


def test_nor_read_needs_write_and_the_elf(rig):
    for args, why in ((["nor-read"], "it needs --write"),
                      (["nor-read", "--write"], "needs the running image's ELF")):
        p = rig.run(*args)
        assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == []


def test_nor_cmds_touch_only_the_request_words():
    run = load_run()
    cmds = run.nor_chunk_cmds(NOR_BASE, [0, 4096], 5, lambda i: "/x/c%d.bin" % i, 30)
    run.check_nor_ops(NOR_BASE, cmds)
    run.check_nor_ops(NOR_BASE, run.nor_header_cmds(NOR_BASE))
    assert "mww 0x%08x 0x00001000" % (NOR_BASE + 24) in cmds and "mww 0x%08x 0x00000007" % (NOR_BASE + 28) in cmds
    for bad in ("mww 0x%08x 0x00000001" % NOR_BASE, "mww 0x%08x 0x00000001" % (NOR_BASE + 32),
                "mww 0x08020000 0x00000001", "mdw 0x%08x 13" % NOR_BASE, "mdw 0x%08x" % (NOR_BASE + 48),
                "dump_image {/x/c.bin} 0x%08x 0x1000" % NOR_BASE,
                "dump_image {/x/c.bin} 0x%08x 0x2000" % (NOR_BASE + 48),
                "reset run", "halt", "mwb 0x%08x 0x01" % (NOR_BASE + 24), "flash erase_sector 0 0 0"):
        with pytest.raises(run.Refused):
            run.check_nor_ops(NOR_BASE, ["init", bad, "shutdown"])


def test_nor_header_decoded():
    run = load_run()
    w = [0x314F524E, 0, 0x011840EF, 16 << 20, 16 << 20, 16 << 20, 0, 3, 3, 0, 0, 1]
    h = run.decode_nor_header(w)
    assert h["magic"] == run.NOR_MAGIC and h["jedec"] == [0xEF, 0x40, 0x18] and h["size_from"] == 1
    assert h["size"] == 16 << 20 and h["done_seq"] == 3
    line = run.nor_header_line(h)
    assert "JEDEC ID EF 40 18" in line and "16777216 bytes (SFDP" in line, line
    w[1] = 0xFFFFFFFE
    assert run.decode_nor_header(w)["probe_rc"] == -2


def test_nor_diag_read_and_decoded():
    run = load_run()
    run.check_nor_ops(NOR_BASE, ["init", "mdw 0x%08x 8" % (NOR_BASE + 4144), "shutdown"])
    for bad in ("mdw 0x%08x 9" % (NOR_BASE + 4144), "mdw 0x%08x 8" % (NOR_BASE + 4148)):
        with pytest.raises(run.Refused):
            run.check_nor_ops(NOR_BASE, ["init", bad, "shutdown"])
    assert "mdw 0x%08x 8" % (NOR_BASE + 4144) in run.nor_header_cmds(NOR_BASE)
    w = [0xFFFFFFE9, 50, 1, 0, 0x00070007, 0x04400000, 2 | 2 << 2 | 5 << 4 | 0 << 8 | 1 << 9, 0x1002]
    d = run.decode_nor_diag(w)
    assert d["fail"] == -23 and d["fails"] == 50 and d["pi2_af"] == 5 and d["pd7"] == 0 and d["pg3"] == 1
    line = run.nor_diag_line(d)
    assert "last -23 (display select PD7 low)" in line and "PI2 alternate AF5" in line and "PG3 alternate" in line, line
    assert run.nor_diag_line(run.decode_nor_diag([0] * 8)) == "NOR bus: no failed transfer"


def test_nor_chunk_status_needs_its_sequence_and_rc():
    run = load_run()
    a = NOR_BASE + 28
    out = "\n".join(["0x%08x: 00000006 00000006 00000000 00001000" % a,
                     "0x%08x: 00000007 00000006 00000000 00001000" % a,      # not served yet
                     "0x%08x: 00000008 00000008 fffffffe 00000000" % a])     # the bus was busy
    st = run.nor_chunk_status(run.parse_reads(out), NOR_BASE, 4, 5)
    assert st == [(True, 4096), (False, 0), (False, 0), (False, 0)], st


def test_nor_dump_stays_out_of_the_repository(tmp_path):
    run = load_run()
    with pytest.raises(run.Refused):
        run.nor_out_path(run.REPO_ROOT, [1, 2, 3])
    with pytest.raises(run.Refused):
        run.nor_out_path(os.path.join(run.REPO_ROOT, "docs"), [1, 2, 3])
    p = run.nor_out_path(str(tmp_path), [0xEF, 0x40, 0x18])
    assert p.startswith(str(tmp_path)) and p.endswith("-ef4018.bin")


def test_nor_snapshot_read_and_decoded():
    """nor-flash-3: the 26 words from 4176, read only with a new image, decoded per rate and pin."""
    run = load_run()
    cmds = run.nor_header_cmds(NOR_BASE, True)
    assert "mdw 0x%08x 26" % (NOR_BASE + 4176) in cmds
    run.check_nor_ops(NOR_BASE, cmds)
    assert not any("0x%08x" % (NOR_BASE + 4176) in c for c in run.nor_header_cmds(NOR_BASE))
    for bad in ("mdw 0x%08x 27" % (NOR_BASE + 4176), "mww 0x%08x 0x1" % (NOR_BASE + 4176)):
        with pytest.raises(run.Refused):
            run.check_nor_ops(NOR_BASE, ["init", bad, "shutdown"])
    rx0 = bytes([0xFF, 0xEF, 0x40, 0x18, 0xFF, 0xFF, 0xFF, 0xFF, 0x17, 0xFF, 0xFF, 0xFF, 0xFF, 0xEF, 0x17,
                 0xFF, 0x00, 0xFF, 0xFF, 0xFF, 0xFF] + list(range(8)) + [0, 0, 0])
    pins = [0x0101, 0x0052, 0x0052, 0x0052, 0x0101, 0x0101, 0x0101 | 1 << 2, 0x0101]
    b = struct.pack("<IiiIII8H", 2, 0, -23, 0x70000007, 0x04400000, 0x1002, *pins) + rx0 + bytes(32)
    w = list(struct.unpack("<26I", b))
    d = run.decode_nor_snap(w)
    lines = run.nor_snap_lines(d)
    assert "2 snapshots" in lines[0] and "CFG1 0x70000007" in lines[0], lines
    assert "9F: FF | EF 40 18" in lines[1] and "AB: FF FF FF FF | 17" in lines[1] and "90: FF FF FF FF | EF 17" in lines[1], lines
    assert "05: FF | 00" in lines[1] and "03 @0: FF FF FF FF | 00 01 02 03 04 05 06 07" in lines[1], lines
    assert "rc -23 (display select PD7 low)" in lines[2], lines
    assert "PG3 output no pull AF0 level 1" in lines[3] and "PI2 alternate no pull AF5 level 0" in lines[3], lines
    assert "PD6 output pull-up AF0 level 1" in lines[3], lines
    assert run.nor_snap_lines(run.decode_nor_snap([0] * 26)) == ["NOR raw: no snapshot taken"]


def test_diag_bk4819_sequences():
    """nor-flash-3: pmr171_diag.bk_seq (+84): skipped in bits 0-15, run in 16-31; older layouts say so."""
    run = load_run()
    w = [0] * 22
    w[21] = 7 << 16 | 2
    assert run.bk_lines(w, 22) == ["BK4819 writes: 7 sequences run, 2 skipped (a write not sent)"]
    assert run.bk_lines(w[:21], 21) == []
    assert run.DIAG_WORDS_BK == 22


def test_diag_scope_frames_dropped():
    """scope-blank: pmr171_diag.scope_bad (+88), the FFT frames dropped; not zero is a problem."""
    run = load_run()
    w = [0] * 23
    assert run.scope_lines(w, 23) == ["scope: 0 FFT frames dropped (a magnitude not finite: NaN or infinite)"]
    assert run.problems_of(run.scope_lines(w, 23)) == {}
    w[22] = 3
    lines = run.scope_lines(w, 23)
    assert run.problems_of(lines) == {"scope FFT frames dropped": (3, "scope FFT frames dropped 3")}
    assert "scope FFT frames dropped 3" in run.problems_line(lines, {})
    assert run.scope_lines(w[:22], 22) == []
    assert run.DIAG_WORDS_SC == 23


def test_ft8_mode_writes_only_its_byte():
    run = load_run()
    a = 0x2400AE39
    run.check_ops("ft8-mode", run.ft8_mode_cmds(a, 1))
    run.check_ops("ft8-mode", run.ft8_mode_cmds(a))
    for bad in ("mwb 0x2400ae39 0x09", "mwb 0x2400ae3a 0x01", "mww 0x2400ae38 0x00000001", "mwb 0x08020000 0x01",
                "mdb 0x2400ae3a 1", "mww 0x38000020 0x4b590105", "reset run", "halt", "sleep 9000"):
        with pytest.raises(run.Refused):
            run.check_ops("ft8-mode", ["init", "mdb 0x2400ae39 1", bad, "shutdown"])
    with pytest.raises(run.Refused):                       # one write a session
        run.check_ops("ft8-mode", ["init", "mwb 0x2400ae39 0x01", "mwb 0x2400ae39 0x00", "shutdown"])
    with pytest.raises(run.Refused):                       # RAM only
        run.check_ops("ft8-mode", ["init", "mdb 0x08020000 1", "mwb 0x08020000 0x01", "shutdown"])


def test_ft8_mode_decode():
    run = load_run()
    ctx = {"ft8_addr": 0x2400AE39, "value": 1}
    rd = lambda v: (0x2400AE39, 1, [v])
    assert run.decode_ft8_mode([rd(0), rd(1)], ctx)[0] == 0
    assert run.decode_ft8_mode([rd(0), rd(0)], ctx)[0] == 3
    assert run.decode_ft8_mode([rd(0x5A), rd(1)], ctx)[0] == 3
    assert run.decode_ft8_mode([rd(2)], {"ft8_addr": 0x2400AE39, "value": None}) == (
        0, ["ft8-mode: pmr171_ft8_mode at 0x2400ae39 reads 2"])


# keyslot-fix: store-check judges sectors 12-13 by the firmware's own store checks (chanstore.c)
def chs_head(gen, layout=2):
    h = bytearray(32)
    struct.pack_into("<IIHHBBB", h, 0, 0x31534843, gen, 1000, 0x74, 1, 16, layout)
    struct.pack_into("<I", h, 28, zlib.crc32(bytes(h[:28])))
    return bytes(h)


def chs_entry(kind, ch):   # kind 1 channel, 2 ext, 3 chan+ext (layout 3)
    e = bytearray((4 if kind in (1, 3) else 1) * 32)
    e[0], e[1] = 0xA5, kind
    struct.pack_into("<H", e, 2, ch)
    sz = {1: 0x74, 2: 16, 3: 0x78}[kind]
    e[4:4 + sz] = bytes([0x11 + ch & 0xFF]) * sz
    struct.pack_into("<I", e, len(e) - 4, zlib.crc32(bytes(e[:-4])))
    return bytes(e)


def chs_sec(*parts):
    b = b"".join(parts)
    return b + b"\xff" * (S - len(b))


def torn(b, at):
    b = bytearray(b)
    b[at] ^= 0xFF
    return bytes(b)


BLANK = b"\xff" * S
GOOD = chs_sec(chs_head(5), chs_entry(1, 0), chs_entry(1, 7), chs_entry(2, 7))
GOOD3 = chs_sec(chs_head(5, layout=3), chs_entry(3, 0), chs_entry(1, 7), chs_entry(2, 7), chs_entry(3, 9))


@pytest.mark.parametrize("s12,s13,code,lines", [
    (GOOD, BLANK, 0, ["sector 12: header good, generation 5", "sector 13: blank",
                      "active: sector 12, 2 channels, 1 exts, 0 entries skipped", "store-check: valid"]),
    (GOOD, chs_sec(chs_head(6), chs_entry(1, 1)), 0,
     ["active: sector 13, 1 channels, 0 exts", "sector 12: not active and not blank", "store-check: valid"]),
    (chs_sec(chs_head(0xFFFFFFFF)), chs_sec(chs_head(0), chs_entry(2, 3)), 0,
     ["active: sector 13, 0 channels, 1 exts", "store-check: valid"]),
    (chs_sec(chs_head(5), chs_entry(1, 0), torn(chs_entry(1, 1), 100)), BLANK, 0,
     ["active: sector 12, 1 channels, 0 exts, 1 entries skipped", "store-check: valid"]),
    (torn(GOOD, 29), BLANK, 3, ["sector 12: our magic, header torn (CRC fails)",
                                "store-check: not valid: no sector with a good header"]),
    (BLANK, BLANK, 3, ["sector 12: blank", "store-check: not valid: both sectors blank, no store yet"]),
    (chs_sec(chs_head(5, layout=1)), GOOD, 3, ["sector 12: header good, another layout or model",
                                               "store-check: not valid for this firmware"]),
    (GOOD, BLANK, 0, ["sector 12: header good, generation 5, layout 2", "layout 2, 0 chan+ext entries",
                      "store-check: valid (layout 2)"]),
    (GOOD3, BLANK, 0, ["sector 12: header good, generation 5, layout 3",
                       "active: sector 12, 3 channels, 3 exts, 0 entries skipped",
                       "layout 3, 2 chan+ext entries", "store-check: valid (layout 3)"]),
    (chs_sec(chs_head(5, layout=3), chs_entry(3, 0), torn(chs_entry(3, 1), 100), chs_entry(3, 2)), BLANK, 0,
     ["active: sector 12, 2 channels, 2 exts, 1 entries skipped", "layout 3, 2 chan+ext entries"]),
    (chs_sec(chs_head(5, layout=2), chs_entry(1, 0), chs_entry(3, 1), chs_entry(1, 2)), BLANK, 0,
     ["active: sector 12, 2 channels, 0 exts, 1 entries skipped", "layout 2, 0 chan+ext entries"]),
    (chs_sec(chs_head(5, layout=4)), GOOD3, 3, ["sector 12: header good, another layout or model (layout byte 4)",
                                                "store-check: not valid for this firmware"]),
    (GOOD, chs_sec(chs_head(6, layout=3), chs_entry(3, 4)), 0,
     ["active: sector 13, 1 channels, 1 exts", "layout 3, 1 chan+ext entries", "store-check: valid (layout 3)"]),
], ids=["valid", "newer-13", "generation-wrap", "torn-entry", "torn-header", "blank", "other-layout",
        "layout2-named", "layout3-chanx", "layout3-torn-chanx", "layout2-chanx-skipped", "layout4", "layout3-newer"])
def test_store_check(rig, s12, s13, code, lines):
    dev = bytearray(pattern(0))
    dev[12 * S:13 * S], dev[13 * S:14 * S] = s12, s13
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("store-check")
    assert p.returncode == code, p.stdout
    for line in lines:
        assert line in p.stdout, (line, p.stdout)
    cmds = rig.calls()[1]
    assert len(cmds) == 3 and cmds[1].startswith("dump_image {") and cmds[1].endswith("} 0x08180000 0x40000")
    assert not any(f in c.split(" {")[0] for c in cmds for f in FORBIDDEN)
    assert rig.flash.read_bytes() == bytes(dev)


# --stock: the stock's RAM addresses by build (tools/stockaddrs.py)

def test_stock_rows_need_a_build(rig):
    rig.stock = None
    for row, extra in (("stock-ram", []), ("keys", ["--label", "band"]), ("tune", ["--label", "1"]),
                       ("eeprom-cache", []), ("save-poll", []), ("watch", ["--set", "bt"])):
        p = rig.run(row, *extra, "--dry-run")
        assert p.returncode == 2 and "name the build with --stock (V3.7.2, V3.7.7)" in p.stdout, p.stdout
    assert rig.calls() == []


def test_stock_unknown_build_refused(rig):
    rig.stock = None
    p = rig.run("stock-ram", "--stock", "V3.7.3", "--dry-run")
    assert p.returncode == 2 and "unknown stock version 'V3.7.3'" in p.stdout, p.stdout
    assert rig.calls() == []


def test_stock_v372_reads_its_addresses(rig):
    p = rig.run("stock-ram", "--stock", "V3.7.2", "--dry-run")
    assert dry(p, "row stock-ram: ")[1] == "mdw 0x24000b20 8", p.stdout
    p = rig.run("keys", "--label", "band", "--stock", "V3.7.2", "--dry-run")
    assert dry(p, "row keys: ")[1] == "mdw 0x2405d988", p.stdout


def test_stock_v377_refuses_what_it_does_not_know(rig):
    rig.stock = None
    p = rig.run("tune", "--label", "1", "--stock", "V3.7.7", "--dry-run")
    assert p.returncode == 2 and "stock V3.7.7: ab_saved not known" in p.stdout, p.stdout
    assert rig.calls() == []


# V3.7.7's addresses: docs/reports/stock-377-9.md
V377_TS = 0x2403E7A0


def test_stock_v377_reads_its_addresses(rig):
    p = rig.run("stock-ram", "--stock", "V3.7.7", "--dry-run")
    c = dry(p, "row stock-ram: ")
    assert c[1:3] == ["mdw 0x24000b24 8", "mdw 0x24000ca8 48"], p.stdout
    assert [x for x in c if x.startswith("mdb")] == ["mdb 0x%08x 1" % a for a in (
        V377_TS + 0x5CB, V377_TS + 0x59E, V377_TS + 0x5B9, 0x2403F5EC, 0x240185C0)], p.stdout
    p = rig.run("keys", "--label", "band", "--stock", "V3.7.7", "--dry-run")
    assert dry(p, "row keys: ")[1] == "mdw 0x2403ed84", p.stdout
    p = rig.run("eeprom-cache", "--stock", "V3.7.7", "--dry-run")
    c = dry(p, "row eeprom-cache: ")
    assert c[1] == "mdb 0x%08x 1" % (V377_TS + 0x24A) and c[2].endswith(" 0x2403ed90 0x49a"), p.stdout
    p = rig.run("save-poll", "--stock", "V3.7.7", "--dry-run")
    assert p.returncode == 0 and "read_memory 0x%08x 8 1" % (V377_TS + 0x24A) in p.stdout, p.stdout
    assert "read_memory 0x2403ed90 8 2" in p.stdout and "0x2405d" not in p.stdout, p.stdout
    assert rig.calls() == []


def test_stock_v377_watch_reads_its_addresses():
    run = load_run()
    want = {"keys": ["0x2403ed84 32"],
            "bt": ["0x%08x 8" % (V377_TS + 0x456), "0x%08x 8" % (V377_TS + 0x64),
                   "0x%08x 8" % (V377_TS + 0x59E), "0x24000b24 32", "0x24000b2c 32"]}
    for ver, wset in (("V3.7.7", "keys"), ("V3.7.7", "bt"), ("V3.7.2", "keys")):
        args = types.SimpleNamespace(row="watch", wset=wset, stock=ver, cap=None, power_off=False,
                                     settle=None, events=None, label=None, write=False,
                                     elf=None, backup=None)
        cmds, _ = run.prepare(args, "/tmp/x", True)
        run.check_ops("watch", cmds)
        reads = re.findall(r"read_memory (0x[0-9a-f]{8} \d+) 1", cmds[1])
        assert reads[:len(want[wset])] == (want[wset] if ver == "V3.7.7" else ["0x2405d988 32"]), cmds[1]


def test_stock_v377_tune_addresses(monkeypatch):
    run = load_run()
    monkeypatch.setitem(run.stockaddrs.STOCK["V3.7.7"], "ab_saved", 0x30000000)   # as if it were known
    run.stock_select(types.SimpleNamespace(row="tune", wset=None, stock="V3.7.7"))
    assert run.PLL_OBJ == 0x2403E608
    assert run.FLAG_BYTES == [0x2403F5EC, 0x2403F5ED, 0x240185C0, 0x2400DD24, 0x2400DD2C, 0x2400DD38]
    assert [run.ts_addr(o) - V377_TS for o in (0x1D, 0x1F, 0x4C, 0xB3, 0x1E6, 0x1F8)] == [
        0x1D, 0x1F, 0x4C, 0xB3, 0x1E2, 0x1F4]
    with pytest.raises(ValueError):
        run.stockaddrs.ts_field("V3.7.7", 0x140)
    run.stock_select(types.SimpleNamespace(row="tune", wset=None, stock="V3.7.2"))
    assert run.PLL_OBJ == 0x2405D208 and run.ts_addr(0x1E6) == 0x2405D586


def test_stock_v377_picks_its_expanders(monkeypatch):
    spec = importlib.util.spec_from_file_location("swd_run_stock", RUN)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    assert mod.stockaddrs.pick("V3.7.7", "exp")["exp"] == 0x24000B24
    monkeypatch.setitem(mod.stockaddrs.STOCK["V3.7.7"], "ts", 0x2403E7A0)   # as if the rest were known
    mod.stock_select(types.SimpleNamespace(row="stock-ram", wset=None, stock="V3.7.7"))
    assert mod.EXP_CACHE == 0x24000B24
    mod.stock_select(types.SimpleNamespace(row="stock-ram", wset=None, stock="V3.7.2"))
    assert mod.EXP_CACHE == 0x24000B20


# link-keys: symbol reads past 64 words, from an offset, within the symbol and RAM
def symbol_rig(rig, line="24001000 00000400 B ts"):
    return diag_rig(rig, line)


def symbol_reads(rig):
    return [c for call in rig.calls() for c in call if c.startswith("mdw 0x2400")]


def test_symbol_offset_and_words_past_64(rig):
    elf = symbol_rig(rig)
    p = rig.run("symbol", elf, "--sym", "ts", "--offset", "0x190", "--words", "100")
    assert p.returncode == 0, p.stdout
    assert symbol_reads(rig) == ["mdw 0x24001190 100"] * 2
    assert "symbol: ts+0x190 at 0x24001190, 100 words" in p.stdout and "+310:" in p.stdout, p.stdout


def test_symbol_default_stays_64_words(rig):
    elf = symbol_rig(rig)
    p = rig.run("symbol", elf, "--sym", "ts")
    assert p.returncode == 0, p.stdout
    assert symbol_reads(rig) == ["mdw 0x24001000 64"] * 2


@pytest.mark.parametrize("size,args,why", [
    (0x400, ("--offset", "2"), "a multiple of 4"),
    (0x400, ("--offset", "0x400"), "a multiple of 4 inside ts's 256 words"),
    (0x400, ("--offset", "0x190", "--words", "157"), "--words 157: 1 to 156"),
    (0x400, ("--words", "0"), "--words 0: 1 to 256"),
    (0x2000, ("--words", "1025"), "at most 1024")])
def test_symbol_refuses_a_bad_span(rig, size, args, why):
    elf = symbol_rig(rig, "24001000 %08x B ts" % size)
    p = rig.run("symbol", elf, "--sym", "ts", *args)
    assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == []


def test_symbol_refuses_past_ram(rig):
    elf = symbol_rig(rig, "2001ff00 00000400 B ts")
    p = rig.run("symbol", elf, "--sym", "ts", "--words", "65")
    assert p.returncode == 2 and "is not word-aligned RAM" in p.stdout, p.stdout
    assert rig.calls() == []


# settings-check: settings-read judges sectors 10-11 by the fork's store code (uhsdr_flash.c,
# keyslot.c) and prints a key slot's state only, never its bytes. Made-up sectors.
SR_RECV = struct.pack("<8I", 0x31373150, 0x726F7473, 0x76636572, 1,
                      0xCEC8CEAF, 0x8D908B8C, 0x899C9A8D, 0xFFFFFFFE)
SR_VALID = struct.pack("<8I", 0x31373150, 0x726F7473, 0x64696C61, 1,
                       0xCEC8CEAF, 0x8D908B8C, 0x9B96939E, 0xFFFFFFFE)


def sr_var(i, v, torn=False):
    w0 = (0xAA01 + i) << 16 | v
    return struct.pack("<8I", w0, w0 ^ 0xFFFFFFFF ^ (1 if torn else 0), 0, 0, 0, 0, 0, 0)


def sr_fnv(w):
    h = 0x811C9DC5
    for x in w[:1] + w[2:]:
        for b in x.to_bytes(4, "little"):
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def sr_key(slot, rec, torn_part=None):
    out = b""
    for part in ((0, 1) if rec[0] else (0,)):
        w = [0x4B590000 | slot << 8 | part, 0] + list(struct.unpack("<6I", rec[part * 24:part * 24 + 24]))
        w[1] = sr_fnv(w) ^ (1 if part == torn_part else 0)
        out += struct.pack("<8I", *w)
    return out


def sr_page(*slots, marks=SR_RECV + SR_VALID):
    b = marks + b"".join(slots)
    return b + b"\xff" * (S - len(b))


SR_MASTER = bytes((0xC3 + 29 * i) & 0xFF for i in range(32))
SR_NET = b"ZQXNETW"
SR_KEY = bytes([1, len(SR_NET), 0xBE, 0xEF]) + SR_NET.ljust(12, b"\0") + SR_MASTER
SR_KEY2 = bytes([1, 3, 0x5A, 0xA5]) + b"QJV".ljust(12, b"\0") + bytes(range(0x81, 0xA1))
SR_CLEAR = bytes(48)
SR_BADNET = bytes([1, 13]) + SR_KEY[2:]
SR_BLANK = b"\xff" * S
SR_DIALS = [sr_var(183 + 3, 1 << 8), sr_var(201 + 3, 7074000 >> 16), sr_var(219 + 3, 7074000 & 0xFFFF),
            sr_var(237 + 3, 5 << 8 | 2), sr_var(255 + 3, 0x00D6), sr_var(273 + 16, 0x1234), sr_var(183 + 4, 7 << 8)]


@pytest.mark.parametrize("s10,s11,args,code,lines", [
    (sr_page(sr_var(5, 42)), SR_BLANK, ["--id", "5", "--id", "9"], 0,
     ["sector 10: valid; sector 11: blank", "live: sector 10, 1 of 4094 slots used: 1 values, 0 key words, 0 skipped",
      "id 5: 42 (0x002a)", "id 9: nothing stored", "!next start", "key slots (1-4, as the Keys screen names them): 1 empty "
      "(never set), 2 empty (never set), 3 empty (never set), 4 empty (never set)", "settings-read: valid, live sector 10"]),
    (sr_page(sr_var(5, 1), sr_var(6, 8), sr_var(5, 2), sr_var(5, 3)), SR_BLANK, ["--id", "5", "--id", "6"], 0,
     ["id 5: 3 (0x0003)", "id 6: 8 (0x0008)", "4 values"]),
    (sr_page(sr_var(5, 1), sr_var(5, 2, torn=True)), SR_BLANK, ["--id", "5"], 0,
     ["id 5: 1 (0x0001)", "1 values, 0 key words, 1 skipped"]),
    (SR_BLANK, sr_page(sr_var(5, 7)), ["--id", "5"], 0, ["sector 10: blank; sector 11: valid", "id 5: 7",
                                                        "settings-read: valid, live sector 11"]),
    (sr_page(sr_var(5, 7)), sr_page(sr_var(5, 9), marks=SR_RECV + b"\xff" * 32), ["--id", "5"], 0,
     ["sector 11: receiving a copy", "finishes the copy from sector 10 into sector 11", "id 5: 7"]),
    (sr_page(sr_var(5, 7), marks=SR_RECV + b"\xff" * 32), SR_BLANK, ["--id", "5"], 3,
     ["sector 10: receiving a copy", "marks sector 10 valid", "settings-read: not valid: no valid page"]),
    (sr_page(sr_var(5, 7), marks=SR_RECV + SR_RECV), SR_BLANK, [], 3,
     ["copied, its valid mark torn", "copies sector 10 again into sector 11"]),
    (pattern(0)[:S], SR_BLANK, [], 3, ["sector 10: not ours", "the next start formats the store"]),
    (sr_page(*SR_DIALS), SR_BLANK, ["--dials"], 0,
     ["band 2: A - -, B - -; band 3: A 7074000 LSB (0), B - FM (2)", "band 16: A - -, B - -", "band 4: A - mode 7 (0), B - -",
      "7 values"]),
    (sr_page(sr_key(0, SR_KEY), sr_key(1, SR_KEY), sr_key(1, SR_CLEAR), sr_key(2, SR_BADNET),
             sr_key(3, SR_KEY), sr_key(3, SR_BADNET, torn_part=1), sr_key(3, SR_CLEAR, torn_part=0)), SR_BLANK, [], 0,
     ["key slots (1-4, as the Keys screen names them): 1 in use, 2 empty (cleared), "
      "3 empty (a whole record keyslot refuses), 4 in use (2 torn parts skipped)", "0 values, 10 key words, 2 skipped"]),
    (sr_page(sr_key(0, bytes([2]) + SR_KEY[1:]), sr_key(1, SR_KEY[:4] + b"ZQ\x07" + SR_KEY[7:])), SR_BLANK, [], 0,
     ["1 empty (a whole record keyslot refuses), 2 empty (a whole record keyslot refuses), 3 empty (never set)"]),
    (sr_page(sr_var(5, 7)), sr_page(sr_var(5, 9)), ["--id", "5"], 0,
     ["sector 10: valid; sector 11: valid", "the next start formats the store", "id 5: 7", "live sector 10"]),
    (sr_page(sr_var(5, 7)), pattern(0)[:S], [], 0, ["sector 11: not ours", "the next start erases sector 11 (not blank)"]),
], ids=["valid", "twice", "torn", "page1", "copying", "receiving",
       "mark-torn", "not-ours", "dials", "keys", "keys-refused", "both-valid", "junk"])
def test_settings_read(rig, s10, s11, args, code, lines):
    dev = bytearray(pattern(0))
    dev[10 * S:11 * S], dev[11 * S:12 * S] = s10, s11
    rig.flash.write_bytes(bytes(dev))
    (rig.tmp / "t").mkdir()
    rig.env["TMPDIR"] = str(rig.tmp / "t")
    p = rig.run("settings-read", *args)
    assert p.returncode == code, p.stdout
    for line in lines:
        assert (line[1:] not in p.stdout) if line[0] == "!" else (line in p.stdout), (line, p.stdout)
    cmds = rig.calls()[1]
    assert len(cmds) == 3 and cmds[1].startswith("dump_image {") and cmds[1].endswith("} 0x08140000 0x40000")
    assert not any(f in c.split(" {")[0] for c in cmds for f in FORBIDDEN)
    assert rig.flash.read_bytes() == bytes(dev)
    assert not any((rig.tmp / "t").iterdir())      # no dump of the key slots left behind
    # no key byte reaches the output or the record: the masters, nets, ids and check words, in any form
    text = p.stdout + "".join(f.read_text() for f in rig.runs.glob("*.txt"))
    secrets = [SR_NET.decode(), "QJV"]
    for k in (SR_KEY, SR_KEY2):
        secrets += [k[16:].hex(), k[16:].hex().upper(), k[2:4].hex(), str(k[2] << 8 | k[3])]
        for i in range(16, 48, 4):
            for v in (int.from_bytes(k[i:i + 4], "little"), int.from_bytes(k[i:i + 4], "big")):
                secrets += ["%08x" % v, "%08X" % v, str(v)]
    for w in re.findall(rb"(?s).{32}", s10):
        if w[2:4] == b"\x59\x4b":
            secrets += ["%08x" % int.from_bytes(w[4:8], "little"), str(int.from_bytes(w[4:8], "little"))]
    leaked = [x for x in secrets if x in text]
    assert not leaked, leaked


def test_settings_read_args(rig):
    for args in (["store-check", "--dials"], ["settings-read", "--id", "22015"], ["settings-read", "--id", "-1"]):
        p = rig.run(*args)
        assert p.returncode == 2 and not rig.calls(), (args, p.stderr)
    p = rig.run("settings-read", "--id", "22014", "--dials", "--dry-run")
    assert p.returncode == 0 and "0x08140000 0x40000" in p.stdout


def test_settings_read_page_end(rig):   # a key record's part 0 in a full page's last slot: no part 1 past the page
    vars_ = b"".join(sr_var(i % 50, 1) for i in range(2, S // 32 - 1))
    dev = bytearray(pattern(0))
    dev[10 * S:11 * S] = SR_RECV + SR_VALID + vars_ + sr_key(0, SR_KEY)[:32]
    dev[11 * S:12 * S] = SR_BLANK
    rig.flash.write_bytes(bytes(dev))
    p = rig.run("settings-read")
    assert p.returncode == 0 and "4094 of 4094 slots used" in p.stdout and "1 empty (never set)" in p.stdout, p.stdout


class SrRec:
    def __init__(self):
        self.lines = []

    def add(self, line):
        self.lines.append(line)


@pytest.mark.parametrize("data", [b"\xff" * 100, sr_page(sr_key(0, SR_KEY)) + SR_BLANK], ids=["short", "whole"])
def test_settings_dump_removed(tmp_path, data):   # the dump holds key bytes: gone after the decode, raise or not
    m = load_run()
    d = tmp_path / "settings-readback.bin"
    d.write_bytes(data)
    ctx = {"dump": str(d), "ids": [], "dials": False}
    if len(data) != 2 * S:
        with pytest.raises(m.RunError):
            m.decode_settings(ctx, SrRec())
    else:
        assert m.decode_settings(ctx, SrRec())[0] == 0
    assert not d.exists()


# review-fixes (night-review finding 1): a row stopped mid-read (a signal, timeout) leaves no dump
# of sectors 10-15 behind; openocd is stopped first, so nothing writes one after the cleanup
def stop_mid_read(rig, row, stop):
    t = rig.tmp / "t"
    t.mkdir()
    rig.env.update(TMPDIR=str(t), STANDIN_HANG_AFTER="dump_image")
    argv = (["timeout", "8"] if stop == "timeout" else []) + rig.argv(row)
    p = subprocess.Popen(argv, env=rig.environ(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL)
    try:
        for _ in range(400):                  # 20 s at most for the first dump to show
            seen = glob.glob(str(t / "pmr171-swd-*" / "*.bin"))
            if seen or p.poll() is not None:
                break
            time.sleep(0.05)
        assert seen, "no dump was written before the stop"
        assert os.stat(os.path.dirname(seen[0])).st_mode & 0o777 == 0o700
        if stop != "timeout":
            p.send_signal(getattr(signal, "SIG" + stop))
        rc = p.wait(timeout=30)
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
    return rc, t


@pytest.mark.parametrize("stop", ["TERM", "INT", "HUP"])
@pytest.mark.parametrize("row", ["settings-read", "store-check", "verify-store", "verify-protected"])
def test_dump_gone_when_stopped(rig, row, stop):
    rc, t = stop_mid_read(rig, row, stop)
    assert rc != 0 and os.listdir(t) == [], os.listdir(t)


def test_dump_gone_after_timeout(rig):
    rc, t = stop_mid_read(rig, "settings-read", "timeout")
    assert rc == 124 and os.listdir(t) == [], os.listdir(t)


def test_stale_folder_swept(rig):   # a run killed where nothing could run (SIGKILL): its folder goes next time
    t = rig.tmp / "t"
    t.mkdir()
    rig.env["TMPDIR"] = str(t)
    q = subprocess.Popen(["true"])
    q.wait()
    dead, live = t / ("pmr171-swd-%d-x" % q.pid), t / ("pmr171-swd-%d-y" % os.getpid())
    for d in (dead, live):
        d.mkdir(mode=0o700)
        (d / "settings-readback.bin").write_bytes(b"\0")
    rig.run("settings-read")
    assert not dead.exists() and live.exists()


def test_swd_khz_sets_adapter_speed(rig):
    # default: no speed, the target file's clock, as before
    p = rig.run("probe", "--dry-run")
    assert p.returncode == 0 and "adapter speed" not in p.stdout, p.stdout
    p = rig.run("probe", "--swd-khz", "1000", "--dry-run")
    assert p.returncode == 0, p.stdout
    assert ("-f target/stm32h7x.cfg -c adapter speed 1000 -c gdb_port disabled"
            in dry(p, "openocd ")[0]), p.stdout
    assert rig.run("probe", "--swd-khz", "0", "--dry-run").returncode != 0
    assert rig.calls() == []
    # a real call (stand-in): every openocd start carries it, right after the target file
    assert rig.run("probe", "--swd-khz", "1000").returncode == 0
    argvs = [json.loads(line) for line in rig.log.read_text().splitlines()]
    assert argvs
    for argv in argvs:
        i = argv.index("target/stm32h7x.cfg")
        assert argv[i + 1:i + 3] == ["-c", "adapter speed 1000"], argv
        assert argv.count("adapter speed 1000") == 1, argv


# tx-rows: run.py tx-row N, one call per TX radio row; the stand-in openocd, a stand-in gdb, never a key-up
TXL, EXPS = 0x24000804, 0x24003000
TXF = {"ts.power_level": (0x2400940C, 1), "ts.txrx_mode": (0x2400938A, 1), "df.tune_new": (0x2400BD38, 4),
       "ts.dmod_mode": (0x24009394, 1), "ts.cw_sidetone_freq": (0x240093A0, 2), "ts.vfo_mem_mode": (0x24009390, 1),
       "ts.tune_power_level": (0x2400940D, 1), "'pmr171_uikeys_glue.c'::st.rx.sel": (0x2400A001, 1),
       "ts.cw_offset_mode": (0x240093A4, 1)}
XITF = "'pmr171_uikeys_glue.c'::st.rx.sel"
WATT_ON, WATT_W = 0x24003300, 0x24003301
# gdb's print of the two tables, as the image before #61 has them (672 and 673) and after (673 renamed)
GDB_TABLES = {"ConfigEntryInfo": "{{typeId = 1, id = 672, val_ptr = 0x%x <pmr171_watt_on>, val_default = 1}, "
              "{typeId = 1, id = 673, val_ptr = 0x%x <pmr171_watt_w>, val_default = 21}}" % (WATT_ON, WATT_W),
              "st_table": "{{key = 672, group = 2 '\\002', kind = 1 '\\001', mul = 1 '\\001', lo = 0, hi = 1, step = 1, "
              "label = 0x8123 \"Watt limit\", unit = 0x8130 \"\"}, {key = 673, group = 2 '\\002', mul = 1 '\\001', "
              "lo = 1, hi = 50, step = 1, label = 0x8140 \"HF watt limit\", unit = 0x8150 \" W\"}}"}
GDB_TABLES_61 = {"ConfigEntryInfo": "{{typeId = 1, id = 673, val_ptr = 0x%x <pmr171_watt_w>, val_default = 21}}" % WATT_W,
                 "st_table": "{{key = 673, group = 2 '\\002', mul = 1 '\\001', lo = 1, hi = 50, step = 1, "
                 "label = 0x8140 \"Watt protection\", unit = 0x8150 \" W\"}}"}
FAKE_GDB = r'''import json, os, sys
f = json.loads(os.environ.get("STANDIN_GDB", "{}"))
P = json.loads(os.environ.get("STANDIN_GDB_PRINT", "{}"))
I = json.loads(os.environ.get("STANDIN_GDB_INFO", "{}"))
with open(os.environ["STANDIN_GDB_LOG"], "a") as log:
    log.write("gdb\n")
a, k = sys.argv[1:], 0
for i, x in enumerate(a[:-1]):
    if a[i] != "-ex":
        continue
    e = a[i + 1]
    if e.startswith("echo @@"):
        print(e[5:-2])
    elif e.startswith("print/x &("):
        k += 1
        v = f.get(e[10:-1])
        print("$%d = (unsigned char *) 0x%x" % (k, v[0]) if v else 'No symbol "x" in current context.')
    elif e.startswith("print sizeof("):
        k += 1
        v = f.get(e[13:-1])
        print("$%d = %d" % (k, v[1]) if v else 'No symbol "x" in current context.')
    elif e.startswith("info address "):
        print(I.get(e[13:], 'No symbol "%s" in current context.' % e[13:]))
    elif e.startswith("print ") and e[6:] in P:
        k += 1
        print("$%d = %s" % (k, P[e[6:]]))
'''


def tx_rig(rig, step=5, hz=7165000, mode=5, txrx=0, pitch=600, count=(0, 0, 1, 1, 1, 1, 1, 1),
           flags=(0, 0, 1, 1, 0, 0, 0, 0), ms=3010, exp2=0x1848, fields=TXF, syms=True, split=0, tune=25,
           scale=2300, confirm=True, xit=0, tables=GDB_TABLES, watt=(1, 10), raw_mw=400, offset=0):
    """A diag image with pmr171_txlast and pmr171_expanders; the key-up's words change across sessions."""
    nm = "2400219c 00000040 B pmr171_diag"
    if syms:
        nm += "\n%08x 0000003c D pmr171_txlast\n%08x 0000001c B pmr171_expanders\n240030be 00000001 B " \
              "pmr171_eepromcal_result" % (TXL, EXPS)
    elf = diag_rig(rig, nm)
    diag_mem(rig)
    g = rig.bindir / "arm-none-eabi-gdb"
    g.write_text("#!/bin/sh\nexec %s -I -c %s \"$@\"\n" % (shlex.quote(sys.executable), shlex.quote(FAKE_GDB)))
    g.chmod(0o755)
    rig.env.update(STANDIN_GDB=json.dumps({k: list(v) for k, v in fields.items()}),
                   STANDIN_GDB_LOG=str(rig.tmp / "gdb.log"), PMR171_TXROW_POLL_S="0",
                   STANDIN_GDB_PRINT=json.dumps(tables))
    b = rig.mem["bytes"]
    b.update({"0x%08x" % TXF["ts.power_level"][0]: 25 - step, "0x%08x" % TXF["ts.txrx_mode"][0]: txrx,
              "0x%08x" % TXF["ts.dmod_mode"][0]: mode, "0x240030be": 1,
              "0x%08x" % TXF["ts.vfo_mem_mode"][0]: split, "0x%08x" % TXF["ts.tune_power_level"][0]: tune,
              "0x%08x" % WATT_ON: watt[0], "0x%08x" % WATT_W: watt[1]})
    if XITF in TXF:
        b["0x%08x" % TXF[XITF][0]] = xit
    b["0x%08x" % TXF["ts.cw_offset_mode"][0]] = offset
    b.update({"0x%08x" % (TXF["df.tune_new"][0] + i): hz >> 8 * i & 0xFF for i in range(4)})
    b.update({"0x%08x" % (TXF["ts.cw_sidetone_freq"][0] + i): pitch >> 8 * i & 0xFF for i in range(2)})
    w = [0x54584C32, 0, hz, ms, 5000, 100, 110, step, 1000, 1000 | raw_mw << 16, 100 | scale << 16, 0, 31, 0, 0]   # TXL2, 15 words
    rig.mem["words"].update({"0x%08x" % (TXL + 4 * i): v for i, v in enumerate(w)})
    rig.mem["persist"] = {"0x%08x" % (TXL + 4): list(count), "0x%08x" % (TXL + 44): list(flags)}
    e = [1, 0x00080000, exp2, 0, 0, 0x0101, 0]
    rig.mem["words"].update({"0x%08x" % (EXPS + 4 * i): v for i, v in enumerate(e)})
    p = rig.memf.with_name(rig.memf.name + ".persist")
    if p.exists():
        p.unlink()
    if confirm:   # a step-1 key-up's SWR into the antenna tx_run names, which rows above step 1 need first
        # fix-sitting-5 (review-sitting-3 M-a, L-a): the step-1 row that can key there, on the dial it keys on: row 63
        # at 7.030 MHz, else row 2, which keys at 7.165 MHz only, whatever the row's dial
        if hz == 7030000:
            step1_file(rig, elf, name="row-63-20261216T000000Z.txt", extra="dial 7030000 Hz (as do_row writes it)\n")
        else:
            step1_file(rig, elf, extra="dial 7165000 Hz (as do_row writes it)\n")
    return elf


def step1_file(rig, elf, name="row-02-20261216T000000Z.txt", age_s=60, sha=None, result="result: passed",
               fwd=5.0, refl=0.10, swr=1.10, valid="yes", keyups=0, extra="", scale=100, dial="auto"):
    """A finished step-1 row file as do_row writes one: its start time age_s ago, the ELF's SHA-256, the
    key-up count it ended with, the SWR lines and the result line (result=None: a row stopped before it)."""
    rows = rig.tmp / "rows"
    rows.mkdir(parents=True, exist_ok=True)
    at = time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime(time.time() - age_s))
    sha = sha or hashlib.sha256(open(elf, "rb").read()).hexdigest()
    if dial == "auto":   # fix-sitting-5: rows 2-4 and 23 key at 7.165 MHz only, and do_row writes the dial it read
        dial = 7165000 if name[:6] in ("row-02", "row-03", "row-04", "row-23") and "dial " not in extra else None
    extra += "dial %d Hz (as do_row writes it)\n" % dial if dial else ""
    t = ("tx-row 2: step 1\nstarted %s UTC\nELF SHA-256: %s\nantenna: dummy load\nkey-ups since start: %d\n"
         "peak forward W: %.2f\nreflected W: %.2f\nSWR: %.2f\nSWR valid: %s\n%s%s%s"
         % (at, sha, keyups, fwd, refl, swr, valid, "meter scale %%: %d\n" % scale if scale is not None else "",
            result + "\n" if result else "", extra))
    (rows / name).write_text(t)
    return rows / name


def tx_run(rig, *a):
    return rig.run("tx-row", *a, "--rows-dir", str(rig.tmp / "rows"), "--antenna", "dummy load")


def tx_file(p):
    path = [l for l in p.stdout.splitlines() if l.startswith("row file: ")][-1][10:]
    return path, open(path).read()


def no_writes(rig):
    for c in rig.calls():
        for x in c:
            assert not any(x.startswith(f) for f in FORBIDDEN), x


def test_tx_row_waits_for_the_owner_reads_keyed_and_after(rig):
    elf = tx_rig(rig)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0, p.stdout
    for line in ("power step read back: 5 (ts.power_level = 20)", "dial 7165000 Hz (40 m)",
                 "the owner keys now: PTT on the mic, 3 s; 7165000 Hz FM, step 5, keyed 3 s at most, antenna: dummy load; "
                 "this call waits 120 s", "keyed: key-up 1 since start, at 7165000 Hz",
                 "unkeyed: 3010 ms keyed", "exp 2 after the unkey: 0x1848, the row needs 0x1848: yes",
                 "peak forward 5.00 W, reflected 0.10 W, SWR 1.10, step 5 at the peak"):
        assert line in p.stdout, (line, p.stdout)
    path, text = tx_file(p)
    assert os.path.basename(path).startswith("row-05-")
    for part in ("== diag before (run.py diag", "== diag keyed (run.py diag", "== diag after (run.py diag",
                 "expanders: started", "peak forward W: 5.00", "-- its record:"):
        assert part in text, part
    no_writes(rig)


@pytest.mark.parametrize("n,kw,extra,why", [
    ("5", dict(step=4), (), "power step 4, the row needs step 5: set it first"),
    ("2", dict(step=1), ("--swd-khz", "1000"), "the radio is not in receive"),
    ("5", dict(hz=10125000), (), "dial 10125000 Hz is outside the bands these rows use"),
    ("5", dict(hz=7100000), (), "dial 7100000 Hz, the row needs 7165000 Hz"),
    ("5", dict(mode=0), (), "mode USB, the row needs FM"),
    ("14", dict(step=25, mode=2, hz=7030000, pitch=600), (), "CW pitch 600 Hz, the row needs 400 Hz"),
    ("5", dict(flags=(1,)), (), "the radio reads keyed before the row: unkey first"),
    ("5", dict(), ("--key-by", "coordinator", "--owner-ok"), "step 5: only the owner keys this row"),
    ("5", dict(), ("--key-by", "coordinator", "--owner-watching"), "the coordinator keys only at step 1 and with the owner's OK"),
    ("18", dict(step=1), ("--key-by", "coordinator"), "the coordinator keys only at step 1 and with the owner's OK"),
    ("2", dict(step=1), (), "row 2 reads at --swd-khz 1000"),
    ("20", dict(), (), "row 20 is not served over SWD"),
    ("5", dict(syms=False), (), "has no pmr171_txlast: an image before tx-meter"),
    ("5", dict(fields={}), (), "the power step could not be read"),
    ("5", dict(split=0x80), (), "split is on (ts.vfo_mem_mode = 0x80): the row keys on the dial"),
    ("5", dict(fields={k: v for k, v in TXF.items() if k != "ts.vfo_mem_mode"}), (), "split could not be read"),
    ("16", dict(step=25, tune=24), (), "power step 1, the row needs step 25"),
    ("5", dict(xit=2), (), "XIT is on ('pmr171_uikeys_glue.c'::st.rx.sel = 2): the key-up would move off the dial"),
    ("5", dict(fields={k: v for k, v in TXF.items() if k != XITF}), (), "XIT could not be read"),
    ("10", dict(step=25, watt=(1, 21)), (), "HF watt limit (setting 673) is 21 W, the row needs 10 W: set it first"),
    ("10", dict(step=25, watt=(0, 10)), (), "Watt limit (setting 672) is off, the row needs on: set it first"),
    ("10", dict(step=25, tables={}), (), "this image has no setting 673"),
])
def test_tx_row_guards_refuse_before_any_key_up(rig, n, kw, extra, why):
    if n == "2" and kw.get("step") == 1 and "--swd-khz" in extra:
        kw = dict(kw, txrx=1)
    elf = tx_rig(rig, **kw)
    p = tx_run(rig, n, elf, *extra)
    assert p.returncode == 2 and "refused: " in p.stdout and why in p.stdout, p.stdout
    assert "keys now" not in p.stdout and "key-up step" not in p.stdout
    poll = ["init", "mdb 0x%08x 1" % TXF["ts.power_level"][0], "mdw 0x%08x 14" % TXL, "mdw 0x%08x 7" % EXPS, "shutdown"]
    assert poll not in rig.calls(), "a poll ran after a refusal"
    no_writes(rig)


@pytest.mark.parametrize("focus,calls,why", [
    ("mCurrentFocus=Window{1 u0 com.other/.Main}", "mCallState=0", "does not have the focus"),
    ("mCurrentFocus=Window{1 u0 org.openpmr/.Main}", "mCallState=0\nmCallState=2", "a call is active"),
])
def test_tx_row_phone_guard(rig, focus, calls, why):
    elf = tx_rig(rig)
    adb = rig.bindir / "adb"
    adb.write_text("#!/bin/sh\ncase \"$*\" in *window*) echo %s;; *) printf '%%s\\n' %s;; esac\n"
                   % (shlex.quote(focus), shlex.quote(calls)))
    adb.chmod(0o755)
    p = tx_run(rig, "5", elf, "--phone", "S1", "--app", "org.openpmr")
    assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == [], "openocd ran after the phone guard refused"
    adb.write_text("#!/bin/sh\ncase \"$*\" in *window*) echo 'mCurrentFocus=Window{1 u0 org.openpmr/.Main}';; "
                   "*) echo mCallState=0;; esac\n")
    elf = tx_rig(rig)
    p = tx_run(rig, "5", elf, "--phone", "S1", "--app", "org.openpmr")
    assert p.returncode == 0 and "phone: org.openpmr has the focus, no call active" in p.stdout, p.stdout


def test_tx_row_coordinator_step_and_no_key_up(rig):
    elf = tx_rig(rig, step=1, count=(0,), flags=(0,))
    p = tx_run(rig, "18", elf, "--key-by", "coordinator", "--owner-ok", "--wait", "1")
    assert p.returncode == 4, p.stdout
    assert ("key-up step for the coordinator, with the owner's OK only: PTT held past 40 s, then released; "
            "7165000 Hz FM, step 1, keyed 40 s at most, antenna: dummy load, set first: TX timer 40 s; "
            "this call waits 1 s") in p.stdout
    assert "no key-up within 1 s: nothing keyed, the row is not settled" in p.stdout
    assert "set: TX timer 40 s" in p.stdout
    no_writes(rig)


def test_tx_row_watt_limit_and_timer_checks(rig):
    elf = tx_rig(rig, step=25, flags=(0, 0, 1, 1, 2, 2, 2, 2))
    p = tx_run(rig, "10", elf)
    assert p.returncode == 0 and "check: the watt limit acted: yes" in p.stdout, p.stdout
    elf = tx_rig(rig, step=1, ms=40100, flags=(0, 0, 1, 1, 2 << 8, 2 << 8, 2 << 8, 2 << 8))
    p = tx_run(rig, "18", elf)
    assert "check: TX timer after 40100 ms: yes (reason 2)" in p.stdout, p.stdout
    assert "check: no key-up again for 10 s with PTT held: yes" in p.stdout, p.stdout
    elf = tx_rig(rig, step=1, ms=40100, count=(0, 0, 1, 1, 1, 1, 1, 2), flags=(0, 0, 1, 1, 2 << 8, 2 << 8, 2 << 8, 2 << 8))
    p = tx_run(rig, "18", elf)
    assert "check: no key-up again for 10 s with PTT held: no" in p.stdout, p.stdout
    assert p.returncode == 3 and "result: 1 check failed: exit 3" in p.stdout, p.stdout


def test_tx_row_ratios_need_the_raw_forward(rig):
    # fix-107-2 (review of #107, M2): an image whose record has no raw forward gives no factor, never one from the peak
    for n, step in ((5, 5), (6, 10), (7, 15), (8, 25)):
        p = tx_run(rig, str(n), tx_rig(rig, step=step, raw_mw=0))
        assert p.returncode == 0, p.stdout
        path, text = tx_file(p)
        assert "raw forward W: not in this image's record" in text, text
        q = tx_run(rig, str(n), "--owner-watts", "5.6", "--row-file", path)
        assert "ratio owner / raw forward: none, the row's record has no raw forward" in q.stdout, q.stdout
    assert "ratios: rows 5, 6, 7, 8 have no owner's reading over a raw forward yet" in q.stdout, q.stdout
    assert "limit_x100: not worked out" in q.stdout and "limit_x100 (" not in q.stdout, q.stdout
    p = tx_run(rig, "5", tx_rig(rig, step=5, raw_mw=357))
    assert "raw forward W: 0.357" in tx_file(p)[1], p.stdout


def test_tx_row_107_record_gives_forward_and_factor(rig):
    # sitting-1: #107's layout of word 9, the factor x1000 in the low 16 and the raw forward (F, mW) in the high 16,
    # read through the merged runner: the row's raw forward and diag's factor each from their own half
    elf = tx_rig(rig, step=5, raw_mw=1770)
    rig.mem["words"]["0x%08x" % (TXL + 36)] = 14120 | 1770 << 16
    rig.memf.write_text(json.dumps(rig.mem))
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0, p.stdout
    path, text = tx_file(p)
    assert "raw forward W: 1.770" in text and "peak forward W: 5.00" in text, text
    assert "factor 14.120;" in text and "factor 116" not in text, text
    assert "SWR valid: yes" in text, text
    q = tx_run(rig, "5", "--owner-watts", "24.78", "--row-file", path)
    assert "ratio owner / raw forward: 14.000" in q.stdout, q.stdout
    # a raw forward under the firmware's floor makes our SWR no reading, whatever the curve's peak says
    elf = tx_rig(rig, step=5, raw_mw=50)
    _, text = tx_file(tx_run(rig, "5", elf))
    assert "raw forward W: 0.050" in text and "SWR valid: no" in text, text


def test_tx_row_exp0_bit3_keyed(rig):
    elf = tx_rig(rig, step=25, mode=2, hz=7030000)
    rig.mem["words"]["0x%08x" % (EXPS + 4)] = 0x00080008
    p = tx_run(rig, "13", elf)
    assert "keyed exp 0 0x0008: bit 3 1 (the row needs 0: no)" in p.stdout, p.stdout


def test_tx_row_owner_watts_and_ratios(rig):
    rows = rig.tmp / "rows"
    for n, step in ((5, 5), (6, 10), (7, 15), (8, 25)):
        elf = tx_rig(rig, step=step, scale=100)   # no scale saved: the ratio at x1 is the meter's
        p = tx_run(rig, str(n), elf)
        assert p.returncode == 0, p.stdout
        path, _ = tx_file(p)
        q = tx_run(rig, str(n), "--owner-watts", "5.6", "--row-file", path)
        assert q.returncode == 0 and "ratio owner / peak forward: 1.120" in q.stdout, q.stdout
        assert "ratio owner / raw forward: 14.000" in q.stdout, q.stdout   # fix-107-2: the stock's factor, not the curve's error
    assert "ratios rows 5-8 (owner / raw forward): 14.000, 14.000, 14.000, 14.000, mean 14.000, all within 10 %" in q.stdout, q.stdout
    assert "limit_x100 (the mean x 100, to the nearest 10): 1400" in q.stdout, q.stdout
    elf = tx_rig(rig, step=25)
    path, _ = tx_file(tx_run(rig, "9", elf))
    q = tx_run(rig, "9", "--owner-watts", "5.4", "--row-file", path)
    assert "check: ours 5.00 W within 10 % of the owner's: yes (7.4 %)" in q.stdout, q.stdout
    q = tx_run(rig, "8", "--owner-watts", "5", "--row-file", path)
    assert q.returncode == 2 and "is not a file of row 8" in q.stdout, q.stdout
    assert len(list(rows.glob("row-*.txt"))) == 6   # 5 and tx_rig's step-1 file


def test_tx_row_one_reads_without_a_key_up(rig):
    elf = tx_rig(rig)
    p = tx_run(rig, "1", elf)
    assert "pmr171_eepromcal_result: 1" in p.stdout and "settings-read: exit" in p.stdout, p.stdout
    assert "keys now" not in p.stdout
    no_writes(rig)


def test_tx_row_dry_run_caches_the_fields(rig):
    elf = tx_rig(rig)
    for _ in range(2):
        p = tx_run(rig, "5", elf, "--dry-run")
        assert p.returncode == 0 and "step 0x2400940c/1" in p.stdout and "pitch 0x240093a0/2" in p.stdout, p.stdout
    assert (rig.tmp / "gdb.log").read_text() == "gdb\n"
    assert rig.calls() == []


def test_tx_row_shown_lines_print_at_once(capsys):
    import importlib.util
    import types
    spec = importlib.util.spec_from_file_location("pmr171_txrows_t", os.path.join(os.path.dirname(
        os.path.abspath(__file__)), "txrows.py"))
    t = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(t)
    r = types.SimpleNamespace(lines=[], summary=[], fails=[], flush=lambda: None)
    t.Row.add(r, "the keyed frequency 1 Hz is not the row's 2 Hz: unkey now", show=True)
    assert capsys.readouterr().out == "the keyed frequency 1 Hz is not the row's 2 Hz: unkey now\n"
    t.Row.add(r, "only in the file")
    assert capsys.readouterr().out == "" and r.lines[-1] == "only in the file"


def test_tx_row_failed_checks_exit_3(rig):
    elf = tx_rig(rig, step=25)
    p = tx_run(rig, "10", elf)
    assert p.returncode == 3 and "check: the watt limit acted: no" in p.stdout, p.stdout
    elf = tx_rig(rig, step=1)
    p = tx_run(rig, "18", elf)
    assert p.returncode == 3 and "check: TX timer after 3010 ms: no (reason 0)" in p.stdout, p.stdout
    elf = tx_rig(rig)
    rig.mem["persist"]["0x%08x" % DIAG] = [0x44494147, 0x44494147, 0, 0, 0x44494147]
    p = tx_run(rig, "5", elf)
    assert p.returncode == 3 and "check: the keyed diag read: no (exit 3)" in p.stdout, p.stdout
    elf = tx_rig(rig)
    rig.mem["words"]["0x%08x" % (TXL + 28)] = 4
    p = tx_run(rig, "5", elf)
    assert p.returncode == 3 and "check: step at the peak 4, the row's 5: no" in p.stdout, p.stdout


def test_tx_row_keyed_off_the_row_says_unkey_now(rig):
    elf = tx_rig(rig)
    rig.mem["persist"]["0x%08x" % (TXL + 8)] = [7165000, 7165000, 7100000]
    p = tx_run(rig, "5", elf)
    assert p.returncode == 3, p.stdout
    assert "the keyed frequency 7100000 Hz is not the row's 7165000 Hz: unkey now" in p.stdout, p.stdout
    elf = tx_rig(rig)
    rig.mem["persist"]["0x%08x" % TXF["ts.power_level"][0]] = [20, 24]
    p = tx_run(rig, "5", elf)
    assert p.returncode == 3, p.stdout
    assert "keyed at step 1 (ts.power_level = 24), the row's is 5: unkey now" in p.stdout, p.stdout
    elf = tx_rig(rig)
    rig.mem["persist"]["0x%08x" % TXL] = [0x54584C32, 0x54584C32, 0x54584C32, 0]
    p = tx_run(rig, "5", elf)
    assert p.returncode == 1 and "the SWD read failed while keyed: unkey now" in p.stdout, p.stdout


def test_tx_row_key_up_needs_the_antenna(rig):
    elf = tx_rig(rig)
    p = rig.run("tx-row", "5", elf, "--rows-dir", str(rig.tmp / "rows"))
    assert p.returncode == 2 and "row 5 keys up: name what it keys into with --antenna" in p.stdout, p.stdout
    assert rig.calls() == []


def test_tx_row_tune_reads_the_tune_power_level(rig):
    elf = tx_rig(rig, step=1, tune=0)
    rig.mem["words"]["0x%08x" % (TXL + 28)] = 25
    p = tx_run(rig, "16", elf)
    assert p.returncode == 0 and "power step read back: 25 (ts.tune_power_level = 0)" in p.stdout, p.stdout
    elf = tx_rig(rig, step=25)
    p = tx_run(rig, "16", elf)
    assert p.returncode == 0 and "power step read back: 25 (ts.power_level = 0)" in p.stdout, p.stdout
def test_probe_type_default_is_stlink(rig):
    p = rig.run("probe", "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "openocd ")[0].startswith("-f interface/stlink.cfg -c set DUAL_BANK 1 "), p.stdout
    assert "jlink" not in p.stdout and "adapter serial" not in p.stdout
    assert rig.run("probe", "--probe-type", "stlink", "--dry-run").stdout == p.stdout


def test_probe_type_jlink_dry_run(rig):
    p = rig.run("probe", "--probe-type", "jlink", "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "openocd ")[0].startswith(
        "-f interface/jlink.cfg -c transport select swd -c set DUAL_BANK 1 -f target/stm32h7x.cfg "), p.stdout
    assert "stlink" not in p.stdout
    p = rig.run("probe", "--probe-type", "jlink", "--probe-serial", "801234567", "--swd-khz", "1000",
                "--dry-run")
    assert p.returncode == 0, p.stdout
    assert ("-f interface/jlink.cfg -c transport select swd -c adapter serial 801234567 -c set DUAL_BANK 1 "
            "-f target/stm32h7x.cfg -c adapter speed 1000 -c gdb_port disabled") in dry(p, "openocd ")[0]
    for bad in ("80 12", "801;init", "{x}", "", "9" * 41):
        assert rig.run("probe", "--probe-type", "jlink", "--probe-serial", bad, "--dry-run").returncode != 0
    assert rig.run("probe", "--probe-type", "cmsis-dap", "--dry-run").returncode != 0
    assert rig.calls() == []


def test_probe_type_jlink_guards(rig):
    p = rig.run("probe", "--probe-type", "jlink")
    assert p.returncode == 0, p.stdout
    assert "guards ok: 3.21 V, Cortex-M7 r1p1" in p.stdout
    argvs = [json.loads(line) for line in rig.log.read_text().splitlines()]
    assert argvs
    for argv in argvs:
        assert argv[:4] == ["-f", "interface/jlink.cfg", "-c", "transport select swd"], argv
        assert "interface/stlink.cfg" not in argv


@pytest.mark.parametrize("setup,reason", [
    ({"STANDIN_MODE": "noprobe"}, "probe not answering: Error: No J-Link device found"),
    ({"STANDIN_VOLTAGE": "0.000"}, "target voltage 0.00 V outside 3.0-3.4 V"),   # VTref not on 3V3
    ({"STANDIN_VOLTAGE": "3.612"}, "target voltage 3.61 V outside"),
    ({"STANDIN_MODE": "notarget"}, "target not answering: Error: init mode failed"),
])
def test_probe_type_jlink_refusals(rig, setup, reason):
    rig.env.update(setup)
    p = rig.run("probe", "--probe-type", "jlink")
    assert p.returncode == 2 and "refused: " + reason in p.stdout, p.stdout
    assert len(rig.calls()) == 1


def test_probe_lines_kept_apart():
    # an ST-Link's init lines never pass the J-Link guard, and a J-Link's never the ST-Link's
    spec = importlib.util.spec_from_file_location("swd_run_probe", RUN)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    st = "Info : STLINK V2J37S7 (API v2) VID:PID 0483:3748\nInfo : Target voltage: 3.208471\n"
    jl = "Info : J-Link EDU Mini V1 compiled Jan  1 2026 00:00:00\nInfo : VTarget = 3.208 V\n"
    for probe, own, other in (("stlink", st, jl), ("jlink", jl, st)):
        alive, volt, _ = m.PROBE_LINES[probe]
        assert re.search(alive, own) and re.search(volt, own).group(1).startswith("3.208")
        assert not re.search(alive, other) and not re.search(volt, other)
    assert m.OPENOCD_CFG[:2] == m.PROBE_CFG["stlink"]


def test_probe_type_jlink_verify_app(rig):
    # the read path the backup check takes: whole-sector dumps, compared with the backup
    rig.flash.write_bytes(pattern(0))
    p = rig.run("verify-app", "--probe-type", "jlink")
    assert p.returncode == 0 and "sectors 1-9 match the backup" in p.stdout, p.stdout


# txrows-followup: the follow-ups from PR #34's review
def test_tx_row_higher_step_needs_swr_at_step_1(rig):
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("refused: row 5 keys at step 5: first a step-1 key-up (row 2, 3, 4, 62 or 63) into "
                                  "'dummy load' on 40 m") in p.stdout, p.stdout
    assert rig.calls() == []
    elf = tx_rig(rig, step=1, confirm=False)
    p = tx_run(rig, "2", elf, "--swd-khz", "1000")
    assert p.returncode == 0, p.stdout
    _, t = tx_file(p)
    sha = hashlib.sha256(open(elf, "rb").read()).hexdigest()
    assert "antenna: dummy load\n" in t and "SWR: 1.10\nSWR valid: yes\n" in t, t
    # what the gate reads later: the ELF's SHA-256, the key-up count it ended with, a passed result line
    assert "ELF SHA-256: %s\n" % sha in t and "key-ups since start: 1\n" in t and t.endswith("result: passed\n"), t
    # the radio's count goes on from the step-1 row's 1
    elf = tx_rig(rig, step=5, confirm=False, count=(1, 1, 2, 2, 2, 2, 2, 2))
    p = rig.run("tx-row", "5", elf, "--rows-dir", str(rig.tmp / "rows"), "--antenna", "the dipole")
    assert p.returncode == 2 and "into 'the dipole' on 40 m" in p.stdout, p.stdout
    assert "does not count: its antenna is 'dummy load'" in p.stdout, p.stdout
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0 and ("antenna and SWR before step 5: SWR 1.10 at step 1 into 'dummy load' (row 2, row-02-"
                                  in p.stdout), p.stdout
    assert "step-1 row: 0 min old (limit 30), passed, same ELF (SHA-256 %s)" % sha[:16] in p.stdout, p.stdout
    assert "key-up count 1, not under the step-1 row's 1" in p.stdout, p.stdout
    step1_file(rig, elf, name="row-02-20991231T000000Z.txt", age_s=0, swr=2.50, keyups=1)
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("the SWR at step 1 into 'dummy load' was 2.50 (row 2, row-02-20991231T000000Z.txt): "
                                  "over 2.0") in p.stdout, p.stdout


@pytest.mark.parametrize("scale,want", [(200, "4600, at x1: save it as the meter scale (setting 988)"),
                                        (2300, "52900, at x1: outside the meter scale's 50-5000 %, not saved")])
def test_tx_row_ratios_at_x1_with_a_saved_scale(rig, scale, want):
    # the peak forward in the key-up record is the meter's, times the scale saved then
    for n, step in ((5, 5), (6, 10), (7, 15), (8, 25)):
        elf = tx_rig(rig, step=step, scale=scale)
        path, t = tx_file(tx_run(rig, str(n), elf))
        assert "meter scale %%: %d\n" % scale in t, t
        q = tx_run(rig, str(n), "--owner-watts", "115", "--row-file", path)
        assert "ratio owner / forward at x1 (meter scale %d %%): %.3f" % (scale, 23 * scale / 100.0) in q.stdout, q.stdout
    assert "scale (the plan's mean x 100, to the nearest 10): " + want in q.stdout, q.stdout


def test_tx_row_probe_type_reaches_the_nested_rows(rig):
    elf = tx_rig(rig, step=5)
    p = tx_run(rig, "5", elf, "--probe-type", "jlink", "--probe-serial", "801234567")
    assert p.returncode == 0, p.stdout
    _, t = tx_file(p)
    assert "run.py diag %s --probe-type jlink --probe-serial 801234567" % elf in t, t
    argvs = [json.loads(line) for line in rig.log.read_text().splitlines()]
    assert len(argvs) > 3
    for argv in argvs:   # the row's own sessions and the nested rows' alike, the probe's words once
        assert argv[:6] == ["-f", "interface/jlink.cfg", "-c", "transport select swd", "-c",
                            "adapter serial 801234567"], argv
        assert argv.count("transport select swd") == 1 and "interface/stlink.cfg" not in argv, argv
    assert tx_run(rig, "5", elf, "--probe-serial", "80 12").returncode != 0


def test_tx_row_rit_is_no_guard(rig):
    """R/X on RIT (1) moves receive only: the row keys as usual. XIT (2) refuses (the guards' table)."""
    elf = tx_rig(rig, xit=1)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0 and "the owner keys now" in p.stdout, p.stdout


def test_tx_row_10_reads_the_watt_setting_by_id(rig):
    """Row 10 reads setting 673 (and 672 where the image has it) by id, named as the image's settings table
    names it: "HF watt limit" before #61, "Watt protection" after."""
    for tables, names in ((GDB_TABLES, ("HF watt limit (setting 673): 10 W", "Watt limit (setting 672): on",
                                        "set first: HF watt limit 10 W, Watt limit on")),
                          (GDB_TABLES_61, ("Watt protection (setting 673): 10 W", "set first: Watt protection 10 W"))):
        shutil.rmtree(str(rig.tmp / "rows"), ignore_errors=True)
        elf = tx_rig(rig, step=25, tables=tables, flags=(0, 0, 1, 3, 2, 2, 2, 2))
        p = tx_run(rig, "10", elf)
        assert p.returncode == 0 and all(n in p.stdout for n in names), p.stdout
        assert ("Watt limit (setting 672)" in p.stdout) == (tables is GDB_TABLES), p.stdout
        # sitting-fix-1 (review-sitting-1, L5): a retired 672 is said, not skipped silently
        assert ("setting 672 is not in this image, not checked: the watt limit on/off, retired" in p.stdout) == \
            (tables is GDB_TABLES_61), p.stdout


def test_tx_row_still_keyed_at_the_rows_key_time():
    """"still keyed: unkey now" comes at the row's key time plus KEY_GRACE_S, not 60 s later; row 18's key
    time runs to the end of its TX timer window (42 s)."""
    import types
    spec = importlib.util.spec_from_file_location("pmr171_txrows_k", os.path.join(os.path.dirname(
        os.path.abspath(__file__)), "txrows.py"))
    t = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(t)
    assert t.key_deadline(t.ROWS[5]) == 3 + t.KEY_GRACE_S and t.key_deadline(t.ROWS[18]) == 42 + t.KEY_GRACE_S
    clk, lines, fails = [0.0], [], []
    def session(title, cmds):
        clk[0] += 1.0
        return [clk[0]]
    def state(rd, txl):   # keyed from the first poll until 9 s, then released
        return [t.run.TXL_MAGIC, 1, 7165000, 9000, 0, 0, 0, 5, 0, 0, 0, 1 if rd[0] < 9 else 0, 0, 0, 0]
    t.time = types.SimpleNamespace(monotonic=lambda: clk[0], sleep=lambda s: None)
    t.txl_state, t.exp_rows = state, lambda rd, e: None
    t.row_step = lambda sp, rd, f: (5, "ts.power_level", 20)
    row = types.SimpleNamespace(spec=t.ROWS[5], args=types.SimpleNamespace(wait=30, antenna="x", key_by="owner", elf="x.elf"),
                                session=session, sub=lambda *a: (0, []), check=lambda l, ok: None,
                                add=lambda *l, show=False: lines.extend((clk[0], x) for x in l),
                                fail=fails.append)
    w = t.keyup(row, {"step": (1, 1)}, 0, None, 0, [])
    warn = [c for c, l in lines if l.startswith("still keyed")]
    assert w is not None and not fails and len(warn) == 1 and warn[0] <= 3 + t.KEY_GRACE_S + 1, (warn, lines)


def test_tx_row_swr_under_the_floor_and_the_owners_swr(rig):
    # 16 Dec 2026: step 1 read 0.01 W forward and 0.02 W reflected, flagged valid; under the meter's floor
    # it is no SWR; a typed --owner-swr on that file does not confirm it (Aram's review of PR #70, round 4: on
    # 40 m the outside meter reads 0 W at step 1 too); row 23 must
    rows = rig.tmp / "rows"
    elf = tx_rig(rig, step=5, confirm=False)
    f = step1_file(rig, elf, name="row-02-20991231T000000Z.txt", fwd=0.01, refl=0.02, swr=1.00)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and "first a step-1 key-up (row 2, 3, 4, 62 or 63)" in p.stdout, p.stdout
    assert "does not count: forward too low to measure SWR (peak forward 0.01 W, under 0.08 W)" in p.stdout, p.stdout
    p = rig.run("tx-row", "2", "--owner-swr", "0.5", "--row-file", str(f), "--rows-dir", str(rows))
    assert p.returncode == 2 and "an SWR is 1.0 or more" in p.stdout, p.stdout
    p = rig.run("tx-row", "2", "--owner-swr", "1.4", "--row-file", str(f), "--rows-dir", str(rows))
    assert p.returncode == 0 and "owner SWR: 1.40" in f.read_text(), p.stdout
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("does not count: forward too low to measure SWR (peak forward 0.01 W, under 0.08 W); "
                                  "row 23 at step 11 must confirm instead") in p.stdout, p.stdout
    assert rig.calls() == [] and "keys now" not in p.stdout, p.stdout
    # row 23 still keys on that file: the step-1 row passed every check but the floor
    elf = tx_rig(rig, step=11, confirm=False)
    p = tx_run(rig, "23", elf)
    assert p.returncode == 0 and "read under the meter's floor (row 2, row-02-20991231T000000Z.txt)" in p.stdout, p.stdout


@pytest.mark.parametrize("swr,own,code,want", [
    (14.0, "1.3", 2, "the SWR at step 1 into 'dummy load' was 14.00 (row 2,"),
    (1.10, "1.6", 0, "SWR 1.60 at step 1 into 'dummy load' (row 2,"),
    (1.60, "1.1", 0, "SWR 1.60 at step 1 into 'dummy load' (row 2,"),
])
def test_tx_row_swr_the_worse_of_ours_and_the_owners(rig, swr, own, code, want):
    # Aram's review of PR #70, round 4: a typed 1.3 replaced the radio's own valid 14.0 without a word; the
    # worse of the two is used wherever both are in a step-1 row's file
    rows = rig.tmp / "rows"
    elf = tx_rig(rig, step=5, confirm=False)
    f = step1_file(rig, elf, name="row-02-20991231T000000Z.txt", swr=swr)
    p = rig.run("tx-row", "2", "--owner-swr", own, "--row-file", str(f), "--rows-dir", str(rows))
    assert p.returncode == 0 and ("owner SWR: %.2f" % float(own)) in f.read_text(), p.stdout
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf)
    assert p.returncode == code and want in p.stdout, p.stdout


def txrows_module(name):
    spec = importlib.util.spec_from_file_location(name, str(HERE / "txrows.py"))
    t = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(t)
    return t


@pytest.mark.parametrize("swr,result,code,want", [
    (2.80, "result: failed", 2, "the newest row above step 1 into 'dummy load' on 40 m, row 6 (row-06-"),
    (2.80, "result: passed", 2, "step 10), read SWR 2.80: over 2.0; check the antenna and the tuner first"),
    (1.30, "result: passed", 0, "SWR above step 1: 1.30 at step 10 into 'dummy load' (row 6, row-06-"),
])
def test_tx_row_swr_a_higher_rows_reading_gates_the_next(rig, swr, result, code, want):
    # review-sitting-1, M1: a step-1 SWR of 1.10 let row 7 key after row 6 read 2.8
    elf = tx_rig(rig, step=15)
    step1_file(rig, elf, name="row-06-20991231T000001Z.txt", age_s=30, swr=swr, result=result)
    p = tx_run(rig, "7", elf)
    assert p.returncode == code and want in p.stdout and ("keys now" in p.stdout) == (code == 0), p.stdout


def test_tx_row_swr_over_the_limit_fails_the_row_and_stops_the_next(rig):
    # review-sitting-1, M1: checks() had no SWR limit; row 6 reading 2.80 passed
    elf = tx_rig(rig, step=10)
    rig.mem["words"]["0x%08x" % (TXL + 24)] = 280
    rig.memf.write_text(json.dumps(rig.mem))
    p = tx_run(rig, "6", elf)
    assert p.returncode == 3 and "check: SWR 2.80, at most 2.0: no" in p.stdout, p.stdout
    elf = tx_rig(rig, step=15, confirm=False)
    p = tx_run(rig, "7", elf)
    assert p.returncode == 2 and "read SWR 2.80: over 2.0" in p.stdout and "keys now" not in p.stdout, p.stdout


def test_tx_row_swr_a_higher_rows_reading_not_skipped(rig):
    # the owner's word skips a step-1 reading too small to make, never a high one above step 1
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, fwd=0.01, refl=0.00, swr=1.00)
    step1_file(rig, elf, name="row-06-20991231T000001Z.txt", age_s=30, swr=2.8)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "read SWR 2.80: over 2.0" in p.stdout and "skipped on" not in p.stdout, p.stdout


def test_tx_row_swr_above_step_1_only_on_this_band_and_antenna(tmp_path):
    import types
    t = txrows_module("pmr171_txrows_above")
    elf = tmp_path / "x.elf"
    elf.write_bytes(b"elf")
    sha, now, rows = hashlib.sha256(b"elf").hexdigest(), time.time(), str(tmp_path / "rows")
    r = types.SimpleNamespace(tmp=tmp_path)
    step1_file(r, str(elf), name="row-06-20991231T000001Z.txt", age_s=30, swr=2.8)
    b40, b20 = (next(b for b in t.TX_BANDS if b[2] == n) for n in ("40 m", "20 m"))
    assert t.above_swr(rows, b40, "dummy load", sha, now)[:2] == (2.8, 6)
    assert t.above_swr(rows, b40, "a dipole", sha, now) is None
    assert t.above_swr(rows, b40, "dummy load", "0" * 64, now) is None
    assert t.above_swr(rows, b40, "dummy load", sha, now + t.CONFIRM_MAX_AGE_S) is None
    t.ROWS[6] = dict(t.ROWS[6], hz=14200000)     # the same reading made on 20 m doesn't gate 40 m
    assert t.above_swr(rows, b40, "dummy load", sha, now) is None
    assert t.above_swr(rows, b20, "dummy load", sha, now)[:2] == (2.8, 6)
    # a row on the owner's dial (no fixed frequency, its band named) counts on its band, and doesn't break the gate
    step1_file(r, str(elf), name="row-44-20991231T000002Z.txt", age_s=20, swr=2.9)
    assert t.ROWS[44]["hz"] is None and t.ROWS[44]["band"] == "40 m"
    assert t.above_swr(rows, b40, "dummy load", sha, now)[:2] == (2.9, 44)
    assert t.above_swr(rows, b20, "dummy load", sha, now)[:2] == (2.8, 6)


def test_tx_row_swr_gate_floor_on_the_raw_forward(rig):
    # review-sitting-1, L4: x1 5.00 W is over the floor, the raw forward 50 mW is under it
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, scale=100, extra="raw forward W: 0.050\n")
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("does not count: forward too low to measure SWR (peak forward 5.00 W, raw forward "
                                  "0.050 W, under 0.08 W)") in p.stdout, p.stdout


def test_tx_row_more_reflected_than_the_raw_forward(rig):
    # review-sitting-1, L1: the reflected (no curve) is set against the raw forward, not the curve's 5 W
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, fwd=5.0, refl=0.15, scale=100, extra="raw forward W: 0.100\n")
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and "does not count: more reflected than forward" in p.stdout, p.stdout
    shutil.rmtree(str(rig.tmp / "rows"))
    elf = tx_rig(rig, step=5, scale=100, raw_mw=100)
    rig.mem["words"]["0x%08x" % (TXL + 20)] = 150
    rig.memf.write_text(json.dumps(rig.mem))
    path, text = tx_file(tx_run(rig, "5", elf))
    assert "reflected W: 0.15" in text and "raw forward W: 0.100" in text and "SWR valid: no" in text, text


def test_tx_row_swr_skip_on_the_owners_word(rig):
    # 16 Dec 2026: the owner saw no SWR on the radio and said to go on; --swr-skip-owner records that in the row.
    # Review of PR #141: only with --owner-watching, only for the first row above step 1 after a step-1 row that
    # read no SWR, and the key-up count check runs either way
    (rig.tmp / "rows").mkdir(parents=True, exist_ok=True)
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and "first a step-1 key-up (row 2, 3, 4, 62 or 63)" in p.stdout, p.stdout
    # refused without --owner-watching, before anything is read
    p = tx_run(rig, "5", elf, "--swr-skip-owner")
    assert p.returncode == 2 and "--swr-skip-owner needs --owner-watching" in p.stdout + p.stderr, (p.stdout, p.stderr)
    assert "row file: " not in p.stdout and rig.calls() == [], p.stdout
    # no step-1 key-up at all: nothing to skip from
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "the skip is for a step-1 key-up (row 2, 3, 4, 62 or 63)" in p.stdout, p.stdout
    # the step-1 row must count in every other way: an old, unfinished file of another image refuses
    step1_file(rig, elf, age_s=3600, sha="0" * 64, result=None, fwd=0.02)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "does not count: no passed result line" in p.stdout, p.stdout
    # and its key-up count is still checked against the radio's
    step1_file(rig, elf, fwd=0.02, keyups=9)
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "the radio's key-up count is 0, under the 9" in p.stdout, p.stdout
    # a step-1 row under the meter's floor: the first row above step 1 goes on, its count checked
    step1_file(rig, elf, fwd=0.02, keyups=0)
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 0 and "not confirmed; skipped on the owner's word (--swr-skip-owner)" in p.stdout, p.stdout
    assert "key-up count 0, not under the step-1 row's 0" in p.stdout, p.stdout
    assert "skipped on the owner's word" in tx_file(p)[1]
    # used at a second gate: refused, that row keeps its gate
    elf = tx_rig(rig, step=10, confirm=False)
    p = tx_run(rig, "6", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "the skip covers only the first row above step 1 after the step-1 row" in p.stdout \
        and "this row keeps its SWR gate" in p.stdout and "keys now" not in p.stdout, p.stdout


def test_tx_row_swr_skip_with_a_reading_keeps_the_gate(rig):
    # the step-1 row read an SWR: the skip doesn't apply, and a reading over the limit still refuses
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, swr=3.0)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "has an SWR reading, so the gate runs" in p.stdout, p.stdout
    assert "the SWR at step 1 into 'dummy load' was 3.00" in p.stdout and "skipped on" not in p.stdout, p.stdout


# The rig's byte reads: 0 the state read, 1 the key-up poll, 2 the keyed loop's first poll with LOOP's flags (the
# default flags unkey by then); with PRE's flags, 1 is a poll before the key-up and 2 the key-up poll
LOOP, PRE = dict(flags=(0, 0, 1, 1, 1, 0, 0, 0)), dict(flags=(0, 0, 0, 1, 1, 0, 0, 0), count=(0, 0, 0, 1, 1, 1, 1, 1))


@pytest.mark.parametrize("at,kw,moved,why", [
    # review-70 L2: the key-up poll's check and the keyed loop's, each on its own
    (1, {}, 7100000, "the dial while keyed: 7100000 Hz, the row's is 7165000 Hz: unkey now; the row stops here"),
    (1, {}, 7300000, "the dial while keyed: 7300000 Hz, outside the bands these rows use (80 m, 40 m, 20 m, 12 m, 10 m, 2 m): unkey now"),
    (2, LOOP, 7100000, "the dial while keyed: 7100000 Hz, the row's is 7165000 Hz: unkey now; the row stops here"),
    (2, LOOP, 7300000, "the dial while keyed: 7300000 Hz, outside the bands these rows use (80 m, 40 m, 20 m, 12 m, 10 m, 2 m): unkey now"),
    # review-70 L1: a poll before the key-up
    (1, PRE, 7100000, "the dial before the key-up: 7100000 Hz, the row's is 7165000 Hz: do not key up; if keyed, "
                 "unkey now; the row stops here"),
])
def test_tx_row_dial_moved_while_keyed_stops_the_row(rig, at, kw, moved, why):
    # review of PR #141: the dial was read once before the key-up; the keyed poll reads it too
    elf = tx_rig(rig, **kw)
    for i in range(4):
        rig.mem["persist"]["0x%08x" % (TXF["df.tune_new"][0] + i)] = [7165000 >> 8 * i & 0xFF] * at + [moved >> 8 * i & 0xFF]
    p = tx_run(rig, "5", elf)
    assert p.returncode == 3 and why in p.stdout, p.stdout
    assert "unkeyed:" not in p.stdout and why in tx_file(p)[1], p.stdout


@pytest.mark.parametrize("addr,kw,seq,why", [
    # review-70 M2: the step and the keyed frequency are checked in every keyed poll, and one off the row stops it;
    # the keyed frequency is a txlast word: read 2 the key-up poll, 4 the keyed loop's first (3 is diag keyed's)
    ("step", {}, [20, 24], "keyed at step 1 (ts.power_level = 24), the row's is 5: unkey now; the row stops here"),
    ("step", LOOP, [20, 20, 15], "keyed at step 10 (ts.power_level = 15), the row's is 5: unkey now; the row stops here"),
    ("freq", {}, [7165000, 7165000, 7100000], "the keyed frequency 7100000 Hz is not the row's 7165000 Hz: unkey now; "
                                          "the row stops here"),
    ("freq", LOOP, [7165000] * 4 + [7100000], "the keyed frequency 7100000 Hz is not the row's 7165000 Hz: "
                                                   "unkey now; the row stops here"),
    # review-70 L1: the step in a poll before the key-up
    ("step", PRE, [20, 15], "step 10 before the key-up (ts.power_level = 15), the row's is 5: do not key up; if keyed, "
                       "unkey now; the row stops here"),
])
def test_tx_row_step_or_frequency_off_the_row_stops_it(rig, addr, kw, seq, why):
    elf = tx_rig(rig, **kw)
    rig.mem["persist"]["0x%08x" % (TXF["ts.power_level"][0] if addr == "step" else TXL + 8)] = seq
    p = tx_run(rig, "5", elf)
    assert p.returncode == 3 and why in p.stdout, p.stdout
    assert "unkeyed:" not in p.stdout and why in tx_file(p)[1], p.stdout


def test_tx_row_swr_skip_once_by_the_radios_count(rig):
    # review-70 M1: a key-up since the step-1 row, with a row file or none, uses the skip up
    elf = tx_rig(rig, step=5, confirm=False, count=(1, 1, 2, 2, 2, 2, 2, 2))
    step1_file(rig, elf, fwd=0.02, keyups=0)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "the radio's key-up count is 1, the step-1 row ended with 0" in p.stdout \
        and "keys now" not in p.stdout and "skip is used" in p.stdout, p.stdout


def test_tx_row_swr_skip_not_after_more_reflected(rig):
    # review-70 L3: more reflected than forward at step 1 is a fault to check, not a reading too small to make
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, fwd=0.50, refl=0.60, swr=1.00)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "read more reflected than forward" in p.stdout and "keys now" not in p.stdout \
        and "skipped on" not in p.stdout, p.stdout


@pytest.mark.parametrize("kw,why", [
    # review of #70 (17 Dec 2026), M2: only "forward too low" is skipped; an invalid SWR or no meter scale keeps the gate
    (dict(fwd=0.50, refl=0.20, swr=4.50, valid="no"), "doesn't count for the skip: its SWR is not valid"),
    (dict(fwd=0.02, refl=0.00, swr=1.00, scale=None), "doesn't count for the skip: no meter scale inside it"),
])
def test_tx_row_swr_skip_only_for_a_reading_too_small(rig, kw, why):
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, **kw)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and why in p.stdout and "keys now" not in p.stdout and "skipped on" not in p.stdout, \
        p.stdout


def test_tx_row_swr_skip_under_the_floor_with_the_reflected_offset(rig):
    # under the forward floor, more reflected than forward is the reflected reading's fixed offset (22-25 mW into a
    # good load, #15 on 18 Dec 2026), not a fault: the skip still goes on, its count checked
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, fwd=0.01, refl=0.02, swr=1.00, keyups=0)
    p = tx_run(rig, "5", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 0 and "skipped on the owner's word (--swr-skip-owner)" in p.stdout, p.stdout


def test_tx_row_swr_skip_reaches_only_the_confirm_rows_step(rig):
    # review of #70 (17 Dec 2026), M3: from a step-1 row that read no SWR, the skip can't jump past row 23's step 11
    elf = tx_rig(rig, step=25, confirm=False)
    step1_file(rig, elf, fwd=0.02, keyups=0)
    p = tx_run(rig, "8", elf, "--swr-skip-owner", "--owner-watching")
    assert p.returncode == 2 and "the skip reaches only step 11 (row 23 confirms the SWR there)" in p.stdout \
        and "keys now" not in p.stdout and rig.calls() == [], p.stdout


# Aram's review of PR #70 (16 Dec 2026): the step-1 row counts only if it measured an SWR, finished with a
# passed result, is under 30 min old and was made with this image, and the radio's key-up count hasn't gone back
@pytest.mark.parametrize("kw,why", [
    (dict(fwd=0.06, refl=0.00, swr=1.00), "forward too low to measure SWR (peak forward 0.06 W, under 0.08 W)"),
    (dict(fwd=0.02, refl=0.00, swr=1.00), "forward too low to measure SWR (peak forward 0.02 W, under 0.08 W)"),
    (dict(fwd=0.50, refl=0.60, swr=1.00), "more reflected than forward: no SWR"),
    # Aram's review of PR #70, round 3: the row's peak forward has the meter scale in it, the floor doesn't
    (dict(fwd=0.85, refl=0.80, swr=1.00, scale=1500), "forward too low to measure SWR (peak forward 0.85 W, "
                                                      "0.057 W at x1 by the meter scale 1500 %, under 0.08 W)"),
    (dict(scale=None), "no meter scale inside it"),
    (dict(scale=20), "its meter scale 20 % is outside 50-5000 %"),
    (dict(age_s=31 * 60), "31 min old, over the 30 min limit"),
    (dict(age_s=-3600), "its start time is in the future"),
    (dict(sha="ab" * 32), "made with another image (ELF SHA-256 abababababababab, this one "),
    (dict(result=None), "no passed result line (the row stopped before its end, or a check failed)"),
    (dict(result="result: 1 check failed: exit 3"), "no passed result line"),
])
def test_tx_row_step_1_row_that_does_not_count(rig, kw, why):
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, **kw)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("the newest step-1 row on 40 m, row-02-20261216T000000Z.txt, does not count: "
                                  + why) in p.stdout, p.stdout
    assert rig.calls() == [] and "keys now" not in p.stdout, p.stdout


def test_tx_row_step_1_row_newest_by_its_own_time(rig):
    # the newest by the start time inside the file, not by its name: a newer file name with an old start
    # time doesn't count, and an older name made 1 min ago does
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, name="row-02-20991231T000000Z.txt", age_s=40 * 60, swr=1.90)
    step1_file(rig, elf, name="row-03-20200101T000000Z.txt", age_s=60, swr=1.30)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0 and "SWR 1.30 at step 1 into 'dummy load' (row 3, row-03-20200101T000000Z.txt)" \
        in p.stdout, p.stdout


def test_tx_row_key_up_count_gone_back_refuses(rig):
    # the radio's count (0 in the state read) under the 3 the step-1 row ended with: restarted or another radio
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, keyups=3)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("the radio's key-up count is 0, under the 3 the step-1 row ended with: the radio "
                                  "restarted or is another radio since") in p.stdout, p.stdout
    assert "keys now" not in p.stdout and no_writes(rig) is None, p.stdout


def test_tx_row_newest_step_1_row_into_the_antenna_decides(rig):
    # Aram's review of PR #70, round 3: a newer failed step-1 row into the same antenna is not passed over
    # for an older good one; a newer row into another antenna doesn't count against it
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, name="row-02-20261216T000000Z.txt", age_s=20 * 60, swr=1.20)
    step1_file(rig, elf, name="row-03-20261216T000100Z.txt", age_s=60, swr=9.90,
               result="result: 1 check failed: exit 3")
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("the newest step-1 row on 40 m, row-03-20261216T000100Z.txt, does not count: "
                                  "no passed result line") in p.stdout, p.stdout
    assert rig.calls() == [] and "keys now" not in p.stdout, p.stdout
    (rig.tmp / "rows" / "row-03-20261216T000100Z.txt").unlink()
    f = step1_file(rig, elf, name="row-04-20261216T000200Z.txt", age_s=30)
    f.write_text(f.read_text().replace("antenna: dummy load", "antenna: the dipole"))
    elf = tx_rig(rig, step=5, confirm=False)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0 and "SWR 1.20 at step 1 into 'dummy load' (row 2, row-02-20261216T000000Z.txt)" \
        in p.stdout, p.stdout


def test_tx_row_23_confirms_where_step_1_reads_nothing(rig):
    # Aram's review of PR #70, round 3: on 40 m steps 1-6 read 0.01 W; row 23 keys at step 11, the lowest
    # step that read, and counts with the owner's outside SWR beside ours, the worse of the two
    rows = rig.tmp / "rows"
    elf = tx_rig(rig, step=5, confirm=False)
    step1_file(rig, elf, fwd=0.01, refl=0.02, swr=1.00, age_s=120)
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and "row 23 at step 11 must confirm instead" in p.stdout, p.stdout
    assert "(--owner-swr) or row" not in p.stdout, p.stdout
    elf = tx_rig(rig, step=11, confirm=False)
    p = tx_run(rig, "23", elf)
    assert p.returncode == 0 and ("antenna and SWR before step 11: step 1 into 'dummy load' read under the meter's "
                                  "floor (row 2, row-02-20261216T000000Z.txt)") in p.stdout, p.stdout
    f, t = tx_file(p)
    assert "SWR: 1.10\nSWR valid: yes\n" in t and t.endswith("result: passed\n"), t
    elf = tx_rig(rig, step=5, confirm=False, count=(1, 1, 2, 2, 2, 2, 2, 2))
    p = tx_run(rig, "5", elf)
    assert p.returncode == 2 and ("the newest row 23 on 40 m, %s, does not count: no owner's SWR inside it"
                                  % os.path.basename(f)) in p.stdout, p.stdout
    p = rig.run("tx-row", "23", "--owner-swr", "1.30", "--row-file", f, "--rows-dir", str(rows))
    assert p.returncode == 0, p.stdout
    elf = tx_rig(rig, step=5, confirm=False, count=(1, 1, 2, 2, 2, 2, 2, 2))
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0 and ("antenna and SWR before step 5: SWR 1.30 at step 11 into 'dummy load' (row 23, %s)"
                                  % os.path.basename(f)) in p.stdout, p.stdout
    assert "row 23: 0 min old (limit 30), passed, same ELF" in p.stdout, p.stdout
    # the worse of the two: ours 1.10 against the owner's 1.05
    p = rig.run("tx-row", "23", "--owner-swr", "1.05", "--row-file", f, "--rows-dir", str(rows))
    elf = tx_rig(rig, step=5, confirm=False, count=(1, 1, 2, 2, 2, 2, 2, 2))
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0 and "SWR 1.10 at step 11" in p.stdout, p.stdout


@pytest.mark.parametrize("kw,why", [
    (dict(fwd=0.01, refl=0.02, swr=1.00, age_s=31 * 60), "31 min old, over the 30 min limit"),
    (dict(fwd=0.01, refl=0.02, swr=1.00, result=None), "no passed result line"),
    (dict(fwd=0.01, refl=0.02, swr=1.00, sha="ab" * 32), "made with another image"),
    (dict(fwd=0.50, refl=0.60, swr=1.00), "more reflected than forward"),
])
def test_tx_row_23_needs_a_step_1_row_that_counts_but_for_the_floor(rig, kw, why):
    # row 23 keys at step 11 only after a step-1 row that passed every other check
    elf = tx_rig(rig, step=11, confirm=False)
    step1_file(rig, elf, **kw)
    p = tx_run(rig, "23", elf)
    assert p.returncode == 2 and ("the newest step-1 row on 40 m, row-02-20261216T000000Z.txt, does not count: "
                                  + why) in p.stdout, p.stdout
    assert rig.calls() == [] and "keys now" not in p.stdout, p.stdout


# The sitting's CW block (cw-rows-runner): #130's radio rows 1-5, CW against FM on 40, 12 and 80 m, fm-10m.
# n: (rig settings, the set line, the asks on the row file, the row it pairs with or None, the step-1 file it needs)
CW_DIAL = {"40 m": 7030000, "12 m": 24940000, "80 m": 3560000}
S62, S63 = "row-62-20261218T000000Z.txt", "row-63-20261218T000000Z.txt"   # fix-sitting-5: the 40 m step-1 rows
CW_ROWS = {
    30: (dict(mode=2, step=5, pitch=400), "CW, offset mode 0, pitch 400 Hz", ("watts", "rx", "tone"), None, S63),
    31: (dict(mode=2, step=5, pitch=750), "CW, offset mode 0, pitch 750 Hz", ("watts", "rx", "tone"), None, S63),
    32: (dict(mode=2, step=5, pitch=1500), "CW, offset mode 0, pitch 1500 Hz", ("watts", "rx", "tone"), None, S63),
    33: (dict(mode=2, step=25, pitch=400), "CW, offset mode 0, pitch 400 Hz", ("watts", "rx", "tone"), None, S63),
    34: (dict(mode=2, step=25, pitch=750), "CW, offset mode 0, pitch 750 Hz", ("watts", "rx", "tone"), None, S63),
    35: (dict(mode=2, step=25, pitch=1500), "CW, offset mode 0, pitch 1500 Hz", ("watts", "rx", "tone"), None, S63),
    36: (dict(mode=5, step=5), None, ("watts", "rx"), None, S63),
    37: (dict(mode=5, step=25), None, ("watts", "rx"), None, S63),
    38: (dict(mode=2, step=25, pitch=750, offset=6), "CW, offset mode 6, pitch 750 Hz", ("watts", "rx"), None, S63),
    39: (dict(mode=2, step=25, pitch=750, offset=7), "CW, offset mode 7, pitch 750 Hz", ("watts", "rx"), None, S63),
    40: (dict(mode=2, step=25, pitch=750, offset=8), "CW, offset mode 8, pitch 750 Hz", ("watts", "rx"), None, S63),
    41: (dict(mode=2, step=5, tune=25), "CW", ("watts", "rx"), None, S63),
    42: (dict(mode=2, step=5, hz=7012300), "CW, offset mode 0, the dial zero-beat", ("rx", "note"), None, S62),
    43: (dict(mode=2, step=5, hz=7012300, offset=3), "CW, offset mode 3, the dial zero-beat", ("rx", "note"), None, S62),
    44: (dict(mode=2, step=5, hz=CW_DIAL["40 m"]), "CW, a dial in 40 m", ("watts",), None, S62),
    45: (dict(mode=5, step=5, hz=CW_DIAL["40 m"]), "FM, the dial row 44 passed on", ("watts",), 44, S62),
    46: (dict(mode=2, step=5, hz=CW_DIAL["12 m"]), "CW, a dial in 12 m", ("watts",), None, "row-52-20261218T000000Z.txt"),
    47: (dict(mode=5, step=5, hz=CW_DIAL["12 m"]), "FM, the dial row 46 passed on", ("watts",), 46, "row-52-20261218T000000Z.txt"),
    48: (dict(mode=2, step=5, hz=CW_DIAL["80 m"]), "CW, a dial in 80 m", ("watts",), None, "row-53-20261218T000000Z.txt"),
    49: (dict(mode=5, step=5, hz=CW_DIAL["80 m"]), "FM, the dial row 48 passed on", ("watts",), 48, "row-53-20261218T000000Z.txt"),
    50: (dict(mode=5, step=1, hz=29600000), None, ("watts",), None, None),
    51: (dict(mode=5, step=1, hz=29600000), None, ("watts",), None, None),
    52: (dict(mode=5, step=1, hz=CW_DIAL["12 m"]), "FM, a dial in 12 m", (), None, None),
    53: (dict(mode=5, step=1, hz=CW_DIAL["80 m"]), "FM, a dial in 80 m", (), None, None),
    62: (dict(mode=5, step=1, hz=CW_DIAL["40 m"]), "FM, a dial in 40 m", (), None, None),
    63: (dict(mode=5, step=1, hz=7030000), None, (), None, None),
}
CW_ASK_ARGS = {"watts": ("--owner-watts", "4.2"), "rx": ("--rx-hz", "7030750"), "tone": ("--tone", "750"),
               "note": ("--note", "known carrier 7012300 Hz, screen 7.012.300")}


def cw_rig(rig, n, **over):
    kw = dict(hz=7030000, pitch=600, offset=0)
    kw.update(CW_ROWS[n][0])
    kw.update(over)
    pair, s1 = CW_ROWS[n][3], CW_ROWS[n][4]
    elf = tx_rig(rig, **dict(kw, confirm=not s1 and kw["step"] > 1))
    if s1:
        step1_file(rig, elf, name=s1, extra="dial %d Hz (as do_row writes it)\n" % kw["hz"])
    return elf, kw


@pytest.mark.parametrize("n", sorted(CW_ROWS))
def test_tx_row_cw_block_rows_prompt_check_and_record(rig, n):
    set_line, asks, pair = CW_ROWS[n][1], CW_ROWS[n][2], CW_ROWS[n][3]
    if pair:   # the FM row keys on the dial its CW row passed on: that row first, in the same rows dir
        elf, kw = cw_rig(rig, pair)
        assert tx_run(rig, str(pair), elf).returncode == 0
    elf, kw = cw_rig(rig, n)
    rig.mem["words"]["0x%08x" % (TXL + 28)] = kw["step"]
    p = tx_run(rig, str(n), elf)
    assert p.returncode == 0, p.stdout
    assert "the owner keys now: " in p.stdout and "%d Hz %s, step %d" % (kw["hz"], "CW" if kw["mode"] == 2 else "FM",
                                                                         kw["step"]) in p.stdout, p.stdout
    if set_line:
        assert "set first: " + set_line in p.stdout, p.stdout
    if kw["mode"] == 2:
        assert "CW pitch read back: %d Hz" % kw["pitch"] in p.stdout and \
            "CW offset mode read back: %d" % kw["offset"] in p.stdout, p.stdout
    path, text = tx_file(p)
    assert os.path.basename(path).startswith("row-%02d-" % n) and "dial %d Hz" % kw["hz"] in text
    assert "result: passed" in text
    if not asks:
        assert "then, no radio" not in p.stdout
        return
    want = "then, no radio: run.py tx-row %d %s --row-file %s" % (n, " ".join(
        {"watts": "--owner-watts W", "rx": "--rx-hz HZ", "tone": "--tone none|HZ", "note": '--note "..."'}[k]
        for k in asks), path)
    assert want in p.stdout, p.stdout
    q = tx_run(rig, str(n), *sum((CW_ASK_ARGS[k] for k in asks), ()), "--row-file", path)
    assert q.returncode == 0, q.stdout
    text = open(path).read()
    for k, line in (("watts", "owner watts: 4.20"), ("rx", "second receiver Hz: 7030750"),
                    ("rx", "second receiver from the dial Hz: %+d" % (7030750 - kw["hz"])),
                    ("tone", "speaker tone: 750 Hz"), ("tone", "speaker tone from the pitch Hz: %+d" % (750 - kw["pitch"])),
                    ("note", "note: known carrier 7012300 Hz")):
        if k in asks:
            assert line in text, (line, text)
    if pair:
        assert "against row %d: 4.20 W here" % pair in q.stdout or "against row %d: no owner's reading" % pair in q.stdout, q.stdout
    no_writes(rig)


@pytest.mark.parametrize("n,over,why", [
    (30, dict(offset=3), "CW offset mode 3, the row needs 0: set it first"),
    (38, dict(offset=0), "CW offset mode 0, the row needs 6: set it first"),
    (33, dict(pitch=750), "CW pitch 750 Hz, the row needs 400 Hz"),
    (31, dict(hz=7031000), "dial 7031000 Hz, the row needs 7030000 Hz"),
    (36, dict(mode=2), "mode CW, the row needs FM"),
    (41, dict(mode=5), "mode FM, the row needs CW"),
    (46, dict(hz=7030000), "dial 7030000 Hz (40 m), the row needs a dial in 12 m"),
    (48, dict(hz=3900000), "dial 3900000 Hz is outside the bands these rows use"),
    (42, dict(hz=14030000), "dial 14030000 Hz (20 m), the row needs a dial in 40 m"),
    (45, dict(), "row 45 keys on the dial row 44 passed on; no passed row 44"),
    (50, dict(hz=29610000), "dial 29610000 Hz, the row needs 29600000 Hz"),
])
def test_tx_row_cw_block_refuses_a_wrong_setting(rig, n, over, why):
    elf, _ = cw_rig(rig, n, **over)
    p = tx_run(rig, str(n), elf)
    assert p.returncode == 2 and "refused: " in p.stdout and why in p.stdout, p.stdout
    assert "keys now" not in p.stdout
    no_writes(rig)


def test_tx_row_cw_block_pairs_and_band_confirm(rig):
    elf, _ = cw_rig(rig, 46)
    assert tx_run(rig, "46", elf).returncode == 0
    elf, _ = cw_rig(rig, 47, hz=24950000)    # another 12 m dial than row 46's
    p = tx_run(rig, "47", elf)
    assert p.returncode == 2 and "dial 24950000 Hz, row 46 passed on 24940000 Hz" in p.stdout, p.stdout
    for p in (rig.tmp / "rows").glob("row-5[23]-*"):
        p.unlink()
    elf = tx_rig(rig, mode=2, step=5, hz=CW_DIAL["80 m"], confirm=False)
    p = tx_run(rig, "48", elf)
    assert p.returncode == 2 and "first a step-1 key-up (row 53) into 'dummy load' on 80 m" in p.stdout, p.stdout
    step1_file(rig, elf, name="row-02-20261218T000000Z.txt")    # a 40 m step-1 row does not count on 80 m
    p = tx_run(rig, "48", elf)
    assert p.returncode == 2 and "row 53" in p.stdout, p.stdout


@pytest.mark.parametrize("args,why", [(("--tone", "loud"), "--tone loud: none, or the tone's pitch in Hz"),
                                      (("--rx-hz", "12"), "--rx-hz 12: the second receiver's reading in Hz")])
def test_tx_row_cw_block_owner_notes_refuse(rig, args, why):
    elf, _ = cw_rig(rig, 30)
    path, _ = tx_file(tx_run(rig, "30", elf))
    q = tx_run(rig, "30", *args, "--row-file", path)
    assert q.returncode == 2 and why in q.stdout, q.stdout
    q = tx_run(rig, "30", "--tone", "none", "--row-file", path)
    assert q.returncode == 0 and "speaker tone: none" in open(path).read()


# rows-runner-2: cap-80m (54-56), pa-temp-limit's refusal (57), tuner-plan rows 5, 7 and 8 (58-61).
# n: (rig settings, the set line, the asks, the row it pairs with or None, the step-1 file it needs)
PA_LIM = 0x24003302
HOLD_569 = 0x24003304      # rows 58, 60 and 61 need setting 569 in 2 to 25 (review-sitting-2 L6); a stand-in entry
GDB_TABLES_569 = {"ConfigEntryInfo": GDB_TABLES["ConfigEntryInfo"][:-1] + ", {typeId = 1, id = 569, val_ptr = 0x%x "
                  "<stand_in_569>, val_default = 25}}" % HOLD_569,
                  "st_table": GDB_TABLES["st_table"][:-1] + ", {key = 569, group = 2 '\\002', mul = 1 '\\001', lo = 0, "
                  "hi = 255, step = 1, label = 0x8180 \"Setting 569\", unit = 0x8190 \"\"}}"}
GDB_TABLES_878 = {"ConfigEntryInfo": "{{typeId = 1, id = 878, val_ptr = 0x%x <pmr171_pa_temp_limit>, "
                  "val_default = 70}}" % PA_LIM,
                  "st_table": "{{key = 878, group = 2 '\\002', mul = 1 '\\001', lo = 40, hi = 70, step = 1, "
                  "label = 0x8160 \"PA temp limit\", unit = 0x8170 \" C\"}}"}
R2_ROWS = {
    54: (dict(mode=5, step=25, hz=CW_DIAL["80 m"]), "FM, a dial in 80 m", ("watts",), None, "row-53-20261218T000000Z.txt"),
    55: (dict(mode=2, step=25, hz=CW_DIAL["80 m"]), "CW, the dial row 54 passed on", ("watts",), 54,
         "row-53-20261218T000000Z.txt"),
    56: (dict(mode=5, step=25, hz=7165000), None, ("watts",), None, None),
    58: (dict(mode=5, step=1, hz=7100000), "a dial in 40 m, the power step", ("watts", "note"), None, None),
    59: (dict(mode=5, step=1, hz=7100000), "power off and on, FM, the dial row 58 passed on", ("note",), 58, None),
    60: (dict(mode=5, step=1, hz=14100000), "a dial in 20 m, the power step", ("watts", "note"), None, None),
    61: (dict(mode=5, step=1, hz=CW_DIAL["80 m"]), "a dial in 80 m, the power step", ("watts", "note"), None, None),
}


def unblocked(rig):
    """M3's block stays (the coordinator, 18 Dec 2026): rows 58-61 refuse on every image. Their row logic
    runs here on a copy of the runner whose rows have blocked cleared, for the day the relay image carries a
    marker the runner can check; test_tx_row_tuner_rows_refuse_without_the_relay_image keeps the refusal."""
    d = rig.tmp / "unblocked" / "tools"
    (d / "swd").mkdir(parents=True, exist_ok=True)
    shutil.copy(HERE.parent / "stockaddrs.py", d / "stockaddrs.py")
    shutil.copy(RUN, d / "swd" / "run.py")
    t = (HERE / "txrows.py").read_text()
    assert t.count("blocked=RELAY_BLOCK") == 3     # rows 58, 59 and 60-61
    (d / "swd" / "txrows.py").write_text(t.replace("blocked=RELAY_BLOCK", "blocked=None"))
    rig.run_py = d / "swd" / "run.py"


def r2_rig(rig, n, **over):
    if n in (54, 55):   # the 80 m cap image: LTO leaves drive_caps in the debug info only (fix-sitting-3)
        rig.env["STANDIN_GDB_INFO"] = json.dumps({"drive_caps": 'Symbol "drive_caps" is optimized out.'})
    if n in (58, 59, 60, 61):
        unblocked(rig)
    kw = dict(hz=7030000, pitch=600, offset=0)
    kw.update(R2_ROWS[n][0])
    kw.update(over)
    s1 = R2_ROWS[n][4]
    if n in (58, 59, 60, 61):
        kw.setdefault("tables", GDB_TABLES_569)
    elf = tx_rig(rig, **dict(kw, confirm=not s1 and kw["step"] > 1))
    if s1:
        step1_file(rig, elf, name=s1, extra="dial %d Hz (as do_row writes it)\n" % kw["hz"])
    rig.mem["bytes"]["0x%08x" % HOLD_569] = 10
    rig.mem["words"]["0x%08x" % (TXL + 28)] = kw["step"]
    return elf, kw


@pytest.mark.parametrize("n", sorted(R2_ROWS))
def test_tx_row_rows2_prompt_check_and_record(rig, n):
    set_line, asks, pair = R2_ROWS[n][1], R2_ROWS[n][2], R2_ROWS[n][3]
    if pair:
        elf, _ = r2_rig(rig, pair)
        assert tx_run(rig, str(pair), elf).returncode == 0
    elf, kw = r2_rig(rig, n)
    p = tx_run(rig, str(n), elf)
    assert p.returncode == 0, p.stdout
    mode = "TUNE, any mode" if n in (58, 60, 61) else "CW" if kw["mode"] == 2 else "FM"
    assert "the owner keys now: " in p.stdout and "%d Hz %s, step %d" % (kw["hz"], mode, kw["step"]) in p.stdout, p.stdout
    if set_line:   # rows 58, 60 and 61 name setting 569's range first (review-sitting-2 L6)
        pre = "Setting 569 2 s to 25 s; " if n in (58, 60, 61) else ""
        assert "set first: " + pre + set_line in p.stdout, p.stdout
    if n == 59:
        assert "key-up count 0: no key-up since the radio started" in p.stdout, p.stdout
    path, text = tx_file(p)
    assert os.path.basename(path).startswith("row-%02d-" % n) and "dial %d Hz" % kw["hz"] in text
    assert "result: passed" in text
    want = "then, no radio: run.py tx-row %d %s --row-file %s" % (n, " ".join(
        {"watts": "--owner-watts W", "note": '--note "..."'}[k] for k in asks), path)
    assert want in p.stdout, p.stdout
    q = tx_run(rig, str(n), *sum((CW_ASK_ARGS[k] for k in asks), ()), "--row-file", path)
    assert q.returncode == 0, q.stdout
    text = open(path).read()
    for k, line in (("watts", "owner watts: 4.20"), ("note", "note: known carrier 7012300 Hz")):
        if k in asks:
            assert line in text, (line, text)
    no_writes(rig)


@pytest.mark.parametrize("n,over,why", [
    (54, dict(hz=7030000), "dial 7030000 Hz (40 m), the row needs a dial in 80 m"),
    (55, dict(), "row 55 keys on the dial row 54 passed on; no passed row 54"),
    (56, dict(step=5), "power step 5, the row needs step 25: set it first"),
    (58, dict(step=5), "power step 5, the row needs step 1: set it first"),
    (58, dict(tune=20), "power step 5, the row needs step 1: set it first"),
    (60, dict(hz=7100000), "dial 7100000 Hz (40 m), the row needs a dial in 20 m"),
    (59, dict(count=(2, 2, 3, 3, 3, 3, 3, 3)), "the radio's key-up count is 2: the row needs the radio powered off and on first"),
])
def test_tx_row_rows2_refuses_a_wrong_setting(rig, n, over, why):
    elf, _ = r2_rig(rig, n, **over)
    p = tx_run(rig, str(n), elf)
    assert p.returncode == 2 and "refused: " in p.stdout and why in p.stdout, p.stdout
    assert "keys now" not in p.stdout
    no_writes(rig)


def pa_rig(rig, limit=45, count=(0,) * 8, flags=(0,) * 8, tables=GDB_TABLES_878, temp=48):
    elf = tx_rig(rig, step=1, mode=5, count=count, flags=flags, tables=tables, confirm=False)
    rig.mem["bytes"]["0x%08x" % PA_LIM] = limit
    rig.mem["words"]["0x%08x" % (TXL + 52)] = temp & 0xFFFF     # the last key-up's PA temperature at its unkey
    return elf


def test_tx_row_pa_temp_refusal_passes_with_no_key_up(rig):
    elf = pa_rig(rig)
    p = tx_run(rig, "57", elf, "--wait", "1")
    assert p.returncode == 0, p.stdout
    assert "PA temp limit (setting 878): 45" in p.stdout and "set: PA temp limit 40" in p.stdout and \
        "to 70" in p.stdout and "; the PA temp limit under" in p.stdout, p.stdout
    assert "the owner presses now: PTT on the mic, 3 s; 7165000 Hz FM, step 1" in p.stdout, p.stdout
    assert "no key-up in 1 s: refused, as the row expects" in p.stdout and "the owner keys now" not in p.stdout
    path, text = tx_file(p)
    assert "result: passed" in text and "PA temp limit (setting 878): 45" in text
    assert ("then, no radio: run.py tx-row 57 --note \"...\" --row-file %s" % path) in p.stdout, p.stdout
    q = tx_run(rig, "57", "--note", "PA 48 C, limit 45 C, NO TX: HIGH TEMP", "--row-file", path)
    assert q.returncode == 0 and "note: PA 48 C, limit 45 C" in open(path).read(), q.stdout
    no_writes(rig)


def test_tx_row_pa_temp_refusal_fails_on_a_key_up(rig):
    elf = pa_rig(rig, count=(0, 0, 1, 1, 1, 1, 1, 1), flags=(0, 0, 1, 1, 0, 0, 0, 0))
    p = tx_run(rig, "57", elf, "--wait", "5")
    assert p.returncode == 3, p.stdout
    assert "keyed: key-up 1 since start at 7165000 Hz: the refusal did not act; unkey now" in p.stdout, p.stdout
    assert "result: passed" not in tx_file(p)[1]


@pytest.mark.parametrize("over,why", [
    (dict(limit=75), "PA temp limit (setting 878) is 75"),
    (dict(limit=30), "PA temp limit (setting 878) is 30"),
    (dict(tables=GDB_TABLES), "this image has no setting 878"),
])
def test_tx_row_pa_temp_refuses_a_wrong_setting(rig, over, why):
    elf = pa_rig(rig, **over)
    p = tx_run(rig, "57", elf, "--wait", "1")
    assert p.returncode == 2 and why in p.stdout, p.stdout
    assert "presses now" not in p.stdout
    no_writes(rig)


def test_setting_text_units():
    t = txrows_module("pmr171_txrows_units")
    assert t.setting_text((878, "PA TEMP LIMIT", 40, 70), 45, 878) == "45 °C"
    assert t.setting_text((673, "WATT LIMIT", 1, 25), 10, 673) == "10 W"
    assert t.setting_text((672, "WATT PROTECT", 0, 1), 1, 672) == "on"
    assert t.setting_text((569, "Tuner time limit", 2, 40), 25, 569) == "25 s"


# fix-sitting-2: review-sitting-2's findings
S53 = "row-53-20261218T000000Z.txt"


def test_tx_row_owner_dial_gate_counts_only_near_its_dial(rig):
    elf, kw = cw_rig(rig, 48)
    step1_file(rig, elf, name=S53, extra="dial 3790000 Hz (80 m)\n")     # M1: 230 kHz from row 48's dial
    p = tx_run(rig, "48", elf)
    assert p.returncode == 2 and "keyed on 3790000 Hz; its SWR counts within 17800 Hz" in p.stdout, p.stdout
    assert "the owner keys now" not in p.stdout
    elf, kw = cw_rig(rig, 48)          # a fresh rig: the refused run above used up the stand-in's unkeyed reads
    step1_file(rig, elf, name=S53)                                         # no dial line: refused too
    p = tx_run(rig, "48", elf)
    assert p.returncode == 2 and "row-53-20261218T000000Z.txt has no dial" in p.stdout, p.stdout
    assert "the owner keys now" not in p.stdout


def test_tx_row_80m_cap_rows_need_the_cap_image(rig):
    elf = tx_rig(rig, step=25, hz=CW_DIAL["80 m"], confirm=False)
    step1_file(rig, elf, name=S53, extra="dial %d Hz\n" % CW_DIAL["80 m"])
    for n in ("54", "55"):
        p = tx_run(rig, n, elf)
        assert p.returncode == 2 and "needs an image with drive_caps (the 80 m cap, #50)" in p.stdout, p.stdout


def test_tx_row_80m_cap_rows_read_the_cap_from_debug_info(rig):
    # fix-sitting-3: LTO leaves no nm symbol for drive_caps; gdb's "optimized out" is the cap image
    elf = tx_rig(rig, step=25, hz=CW_DIAL["80 m"], confirm=False)
    step1_file(rig, elf, name=S53, extra="dial %d Hz\n" % CW_DIAL["80 m"])
    rig.env["STANDIN_GDB_INFO"] = json.dumps({"drive_caps": 'Symbol "drive_caps" is optimized out.'})
    p = tx_run(rig, "54", elf)
    assert "drive_caps: in this image (its debug info)" in tx_file(p)[1] and "needs an image with" not in p.stdout, p.stdout
    rig.env["STANDIN_GDB_INFO"] = json.dumps({"drive_caps": 'No symbol table is loaded.  Use the "file" command.'})
    log = (rig.tmp / "gdb.log").read_text()
    p = tx_run(rig, "55", elf)          # review-sitting-3 L-d: the answer is cached by the ELF's hash; no gdb run
    assert "drive_caps: in this image (its debug info)" in tx_file(p)[1] and "gdb gave no answer" not in p.stdout, p.stdout
    assert (rig.tmp / "gdb.log").read_text() == log
    for c in (rig.tmp / "rows").glob("sym-*.json"):
        c.unlink()                      # no cache: gdb's answer decides, and an answer that is neither refuses
    p = tx_run(rig, "55", elf)
    assert p.returncode == 2 and "gdb gave no answer on drive_caps" in p.stdout, p.stdout


CAP80M_ELF = Path.home() / "Work/pmr171-wt/cap-80m/build/uhsdr/fw-i40h7-pmr171.elf"
NOCAP_ELF = Path.home() / "Work/pmr171-wt/cw-fix/build/uhsdr/fw-i40h7-pmr171.elf"


@pytest.mark.parametrize("elf,has", [(CAP80M_ELF, True), (NOCAP_ELF, False)])
def test_tx_row_80m_cap_check_on_real_images(elf, has):
    # fix-sitting-3: cap-80m's image (drive_caps optimized out, no nm symbol) and cw-fix's (no drive_caps)
    if not elf.exists() or not shutil.which("gdb"):
        pytest.skip("needs %s and gdb" % elf)
    spec = importlib.util.spec_from_file_location("pmr171_txrows_cap", HERE / "txrows.py")
    t = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(t)
    assert t.has_symbol(str(elf), "drive_caps") is has


@pytest.mark.parametrize("n", ["58", "59", "60", "61"])
def test_tx_row_tuner_rows_refuse_without_the_relay_image(rig, n):
    elf = tx_rig(rig, step=1, hz=7100000, confirm=False)
    p = tx_run(rig, n, elf)
    assert p.returncode == 2 and "needs the tuner relay image" in p.stdout and "tuner-plan row 2" in p.stdout, p.stdout
    assert "the owner keys now" not in p.stdout


def test_tx_row_long_tune_hold_bounds_setting_569():
    t = txrows_module("txrows_l6")
    for n in (58, 60, 61):
        assert t.ROWS[n]["need_in"] == {569: (2, 25)} and t.ROWS[n]["hold"] == 25


def test_tx_row_pa_temp_refusal_key_up_followed_to_its_unkey(rig):
    elf = pa_rig(rig, count=(0, 0, 1, 1, 1, 1, 1, 1), flags=(0, 0, 1, 1, 0, 0, 0, 0))
    p = tx_run(rig, "57", elf, "--wait", "5")
    assert p.returncode == 3 and "the refusal did not act; unkey now" in p.stdout, p.stdout
    assert "unkeyed: 3010 ms keyed" in p.stdout, p.stdout       # L1: watched to the unkey


@pytest.mark.parametrize("temp,shown", [(40, "40 degC"), (0x8000, "not known")])
def test_tx_row_pa_temp_refusal_needs_the_pa_at_the_limit(rig, temp, shown):
    p = tx_run(rig, "57", pa_rig(rig, temp=temp), "--wait", "1")
    assert p.returncode == 2 and "the PA temperature the radio last read (%s) is not at or over the limit read " \
        "back (45)" % shown in p.stdout, p.stdout
    assert "presses now" not in p.stdout


def test_tx_row_pa_temp_refusal_asks_for_the_limit_back(rig):
    p = tx_run(rig, "57", pa_rig(rig), "--wait", "1")
    assert p.returncode == 0 and "PA temperature at the last key-up's unkey: 48 degC" in p.stdout, p.stdout
    assert "sets the PA temp limit (setting 878) back over the PA's temperature" in p.stdout, p.stdout


def test_tx_row_under_the_floor_off_40m_names_no_row_23(rig):
    elf, kw = cw_rig(rig, 48)
    step1_file(rig, elf, name=S53, fwd=0.01, extra="dial %d Hz\n" % kw["hz"])
    p = tx_run(rig, "48", elf)
    assert p.returncode == 2 and "no row confirms at a higher step on 80 m (row 23 is 40 m only)" in p.stdout, p.stdout
    assert "row 23 at step" not in p.stdout


def test_tx_row_same_as_needs_a_row_that_counts(rig):
    elf, kw = cw_rig(rig, 44)
    rig.mem["words"]["0x%08x" % (TXL + 28)] = kw["step"]
    path, text = tx_file(tx_run(rig, "44", elf))
    assert "result: passed" in text
    open(path, "w").write(text.replace("antenna: dummy load", "antenna: another"))     # L5
    elf, kw = cw_rig(rig, 45)
    p = tx_run(rig, "45", elf)
    assert p.returncode == 2 and "no passed row 44 into 'dummy load', made with this ELF" in p.stdout, p.stdout


# fix-sitting-5: review-sitting-3's findings
@pytest.mark.parametrize("n,s1,mode,step", [(44, 62, 2, 5), (37, 63, 5, 25), (31, 63, 2, 5)])
def test_tx_row_40m_gate_needs_a_step1_row_near_the_dial(rig, n, s1, mode, step):
    # M-a (rows 42-45, the owner's 40 m dial) and L-a (the rows at 7.030 MHz): row 2's 7.165 MHz reading is
    # 135 kHz away, over the 35 kHz window; the step-1 row on this dial clears it
    kw = dict(pitch=750, offset=0) if n == 31 else {}
    elf = tx_rig(rig, step=step, mode=mode, hz=7030000, confirm=False, **kw)
    step1_file(rig, elf, extra="dial 7165000 Hz (as do_row writes it)\n")     # row 2's file: its only dial
    p = tx_run(rig, str(n), elf)
    assert p.returncode == 2 and "keyed on 7165000 Hz; its SWR counts within 35150 Hz" in p.stdout, p.stdout
    assert "key up at step 1 on this dial first (row %d)" % s1 in p.stdout and "the owner keys now" not in p.stdout
    elf = tx_rig(rig, step=1, mode=5, hz=7030000, confirm=False)
    p = tx_run(rig, str(s1), elf)
    assert p.returncode == 0 and "dial 7030000 Hz" in tx_file(p)[1], p.stdout
    elf = tx_rig(rig, step=step, mode=mode, hz=7030000, confirm=False, count=(1, 1, 2, 2, 2, 2, 2, 2), **kw)
    p = tx_run(rig, str(n), elf)
    assert p.returncode == 0 and "SWR gate's dial 7030000 Hz, within 35150 Hz" in p.stdout, p.stdout
    assert "row-%02d-" % s1 in p.stdout and "the owner keys now" in p.stdout, p.stdout


def test_tx_row_pa_temp_watch_fails_once_per_cause(rig):
    # L-c: a key-up off the row's frequency fails once, not at every poll until the unkey
    elf = pa_rig(rig, count=(0, 0, 1, 1, 1, 1, 1, 1), flags=(0, 0, 1, 1, 1, 1, 1, 0))
    rig.mem["words"]["0x%08x" % (TXL + 8)] = 7100000
    p = tx_run(rig, "57", elf, "--wait", "5")
    assert p.returncode == 3 and "the refusal did not act; unkey now" in p.stdout, p.stdout
    line = "the keyed frequency 7100000 Hz is not the row's 7165000 Hz"
    assert tx_file(p)[1].count(line) == 1 and "unkeyed: " in p.stdout, p.stdout

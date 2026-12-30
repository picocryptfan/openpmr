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


VT = struct.pack("<2I", 0x2407FFF8, 0x08020021)      # a valid vector table's start: stack pointer, reset vector


def app(n, fill=b"\x01"):
    """A fake app image of n bytes that starts with a valid vector table."""
    return VT + fill * (n - len(VT))


def pattern(seed):
    d = b"".join(bytes([(17 * n + seed) & 0xFF]) * S for n in range(16))
    return d[:S] + VT + d[S + len(VT):]


def sector(data, n):
    return data[n * S:(n + 1) * S]


def app_image(fill):
    """256 bytes run.py's vector check (check_vectors) takes as an app: a stack pointer in the AXI SRAM, a Thumb reset
    vector inside the image, then fill."""
    return struct.pack("<II", 0x24080000, 0x08020081) + fill * 248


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
        self.path = tmp / "path"
        self.path.mkdir()
        for t in self.tools:            # wrappers, so PATH holds nothing else (never /usr/bin's openocd)
            real = shutil.which(t)
            if real:
                (self.path / t).write_text("#!/bin/sh\nexec %s \"$@\"\n" % shlex.quote(real))
                (self.path / t).chmod(0o755)
        self.bindir, self.proc = bindir, tmp / "proc"
        self.proc.mkdir()
        self.runs, self.log, self.memf = tmp / "runs", tmp / "openocd.log", tmp / "mem.json"
        self.mem = {"words": {}, "bytes": {}}
        self.backup = tmp / "flash_2M.bin"
        self.backup.write_bytes(pattern(0))
        self.flash = tmp / "device.bin"
        self.flash.write_bytes(pattern(0x5A))
        self.env = {}

    tools = ("jimsh", "timeout", "arm-none-eabi-nm", "arm-none-eabi-addr2line")   # what the rows and stand-ins run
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
        return [sys.executable, "-I", str(RUN), *args, "--runs-dir", str(self.runs), "--backup", str(self.backup)]

    def environ(self):
        self.memf.write_text(json.dumps(self.mem))
        env = dict(os.environ, PATH="%s:%s" % (self.bindir, self.path), OPENPMR_TEST="1",
                   OPENPMR_TEST_OPENOCD=str(self.bindir / "openocd"),
                   PMR171_SWD_PROC=str(self.proc), STANDIN_LOG=str(self.log),
                   STANDIN_MEM=str(self.memf), STANDIN_FLASH=str(self.flash))
        env.update(self.env)
        return env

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
        "verify-app": ["init", "dump_image {<tmp>/app-readback.bin} 0x08020000 0x160000",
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
        "dump_image {<tmp>/readback-1.bin} 0x08100000 0x80000",
        "reset run", "shutdown"]
    assert dry(p, "reads before the write: ") == WRITE_READS
    elf = make_elf(rig.tmp / "boot.elf", [(0x08020000, app(10836)), (0x20000000, 40)])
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
    elf = make_elf(rig.tmp / "boot.elf", [(0x08020000, app(64))])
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
    assert p.returncode == 3 and "sectors 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 differ" in p.stdout
    assert (rig.runs / "backup.sha256").read_text().startswith(
        hashlib.sha256(pattern(0)).hexdigest())
    rig.flash.write_bytes(pattern(0))
    p = rig.run("verify-app")
    assert p.returncode == 0 and "sectors 1-11 match the backup" in p.stdout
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
        assert sector(got, n) == (sector(bk, n) if 1 <= n <= 11 else sector(bytes(dev), n)), n   # never 0, 12-15
    assert write_calls(rig, "restore-app")[1] == WRITE_READS
    cmds = write_calls(rig, "restore-app")[2]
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
    code = VT + (bytes(range(256)) * 42 + b"\xab" * 84)[len(VT):]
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
    return [row, str(make_elf(rig.tmp / "boot.elf", [(0x08020000, app(100))])), "--write"]


def write_calls(rig, row):
    """The run's sessions without restore-app's look at sectors 10-13 (layout-11), which must be the first after the guards
    and only read."""
    c = rig.calls()
    if row != "restore-app":
        return c
    assert len(c[1]) == 6 and all(x.startswith("dump_image ") for x in c[1][1:5]), c[1]
    return c[:1] + c[2:]


@pytest.mark.parametrize("row", ["restore-app", "restore-store", "flash-boot-test"])
def test_write_rows_read_refresh_then_program(rig, row):
    """Reads before anything runs the loader; a refresh just before each program step."""
    record_hash(rig)
    p = rig.run(*write_args(rig, row))
    assert p.returncode == 0, p.stdout
    assert write_calls(rig, row)[1] == WRITE_READS
    cmds = write_calls(rig, row)[2]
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
    assert len(write_calls(rig, "restore-app")) == 3 and write_calls(rig, "restore-app")[1] == WRITE_READS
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
    ([(0x08140000, b"\1" * 100)], "run restore-app --write"),                     # sector 10: image (layout 11)
    ([(0x08020000, b"\1" * 100), (0x08140000, b"\1" * 100)],
     "run restore-app --write"),                                                 # 1 and 10
    ([(0x08180000, b"\1" * 100)], "run restore-store --write"),                   # sector 12: the store
    ([(0x08020000, b"\1" * 100), (0x08180000, b"\1" * 100)],
     "run restore-store --write then restore-app --write")])                     # 1 and 12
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
    assert len(write_calls(rig, row)) == 2 and rig.flash.read_bytes() == before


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
     "8,9,10,11 may have begun: the core may be left halted with a part-written image; run "
     "restore-app --write"),
    ("restore-store", "verify_image", "an erase or write of sectors 10,11,12,13 began: the core "
     "may be left halted with a part-written image; run restore-store --write"),
    ("restore-app", "verify_image", "an erase or write of sectors 1,2,3,4,5,6,7,8,9,10,11 began: the core "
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
    ctx = {"chunks": [(0x08120000, b"\0" * 0x80000, "", "")]}       # sectors 9 to 12
    out = "wrote 524288 bytes from file /t/w.bin in 2.1s (121.9 KiB/s)\nError: x\n"
    line = run.next_after_failure("flash-boot-test", ctx, out)
    assert line.startswith("an erase or write of sectors 9,10,11,12 began"), line
    assert line.endswith("run restore-store --write then restore-app --write"), line
    line = run.next_after_failure("flash-boot-test", ctx, "Error: x\n")
    assert line.startswith("no write confirmed; an erase of sectors 9,10,11,12 may have begun"), line
    assert line.endswith("run restore-store --write then restore-app --write"), line
    ctx = {"chunks": [(0x08120000, b"\0" * 0x40000, "", "")]}       # 9 and 10: restore-app covers both (layout-11)
    line = run.next_after_failure("flash-boot-test", ctx, "Error: x\n")
    assert line.startswith("no write confirmed; an erase of sectors 9,10 may have begun"), line
    assert line.endswith("part-written image; run restore-app --write"), line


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


def test_heartbeat_stall_named(rig):
    hb(rig, **{"0x20000010": 0xFA17FA17, "0x20000014": 0x08020ABC, "0x20000028": 15, "0x20000008": 7})
    p = rig.run("heartbeat")
    assert "exception 15 SysTick: the stall guard, a keyed main loop held up (issue #152)" in p.stdout, p.stdout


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
            0x24070000, 0x24070002, 0xE000ED14, 0x2001FF10}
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
    assert p.returncode == 2 and "only dtcm-reset, iwdg-reset, fault-ignore, core-state, store-fault, reset-run take --reset" in p.stdout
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
             "load_image {x.bin} 0x24000000", "bp 0x00000000 2 hw", "bp 0x08180000 2 hw",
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


@need_jimsh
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
    elf = make_elf(rig.tmp / "full.elf", [(0x08020000, app(0x100000, b"\x02")), (0x24000000, 4096)])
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
    assert ("restore-app: write did not land: sectors 8,9,10,11 (0x08100000 +0x80000): "
            + (why if mode != "short" else "openocd wrote 262144 bytes")) in p.stdout, p.stdout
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
HB_RD = ["mdw 0x20000000 11", "mdw 0x2001ff00 3"]   # diag's heartbeat and boot-fault count (issue #153)


def diag_rig(rig, line="2400219c 00000040 B pmr171_diag"):
    nm = rig.bindir / "arm-none-eabi-nm"
    nm.write_text("#!/bin/sh\necho '08020000 T Reset_Handler'\necho %s\n" % shlex.quote(line))
    nm.chmod(0o755)
    return str(make_elf(rig.tmp / "rx.elf", [(0x08020000, app(100))]))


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
    assert rig.calls()[1] == ["init", rd, "sleep 1000", rd, *HB_RD, "shutdown"]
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


def test_diag_js8(rig):
    """fix-370: the JS8 slots lost and why; TX's and the slot it was turned on in are no problem, any other is."""
    at = 0x24003800
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_js8diag" % (at, 4 * 12))
    diag_mem(rig)
    w = [0x4A533831, 1, 61, 56, 4, 1, 0, 3, 0, 0, 2, 6100000]
    for lost, short, line, bad in ((4, 0, "0 dropped, 0 short, 0 with no sample, 0 with no reason; 2 decodes hurried", False),
                                   (6, 1, "0 dropped, 1 short, 0 with no sample, 1 with no reason; 2 decodes hurried", True)):
        w[4], w[8] = lost, short
        rig.mem["words"].update({"0x%08x" % (at + 4 * i): v for i, v in enumerate(w)})
        p = rig.run("diag", elf)
        assert p.returncode == 0, p.stdout
        rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()   # stdout is capped at SUMMARY_MAX
        assert "js8 Fast: 61 slots, 56 decoded, %d lost, %d in hand; longest slice 6100000 cycles" % (lost, 5 - lost if lost < 5 else 0) in rec, rec
        assert "js8 lost: 3 by TX, 1 late (one: it was turned on in that slot), " + line in rec, rec
        assert ("js8 slots lost, not by TX 2" in rec) == bad, rec
    # js8-all-speeds: 33 words, the other speeds' slots and each speed's cycles
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_js8diag" % (at, 4 * 33))
    w += [1] + [40, 0, 100, 20] + [0, 0, 7, 0] + [1, 0, 2, 0] + [3100000, 4900000, 5000000, 2800000] + [90000000, 80000000, 70000000, 60000000]
    for on in (1, 0):
        w[12] = on
        rig.mem["words"].update({"0x%08x" % (at + 4 * i): v for i, v in enumerate(w)})
        p = rig.run("diag", elf)
        assert p.returncode == 0, p.stdout
        rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
        assert "js8 speeds: %s heard" % ("all" if on else "the chosen one alone") in rec, rec
        assert "js8 Fast: longest slice 4900000 cycles, longest decode 80000000" in rec, rec
        assert ("js8 Turbo: 100 slots read, 7 of them cut short, 2 lost (by TX too); longest slice 5000000 cycles, longest decode 70000000" in rec) == bool(on), rec
    p = rig.run("diag", diag_rig(rig, "2400219c 00000040 B pmr171_diag"))       # an image before fix-370: no JS8 line
    assert p.returncode == 0 and "js8 " not in p.stdout, p.stdout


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


def test_diag_txlast_raw(rig):
    """txlast-raw (issue #15): a TXL3 image's 20 words, the detectors' counts at rest, first, steady and now."""
    txl = 0x24003400
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_txlast" % (txl, 4 * 39))
    diag_mem(rig)
    w = [0x54584C33, 2, 7100000, 900, 12000, 25, 104, 6, 1000 | 2000 << 16, 1500, 100 | 100 << 16, 0, 31 | 31 << 16, 31,
         1002 | 122 << 16, 64 | 62 << 16, 200 | 30 << 16, 1001 | 121 << 16, 5 | 8 << 8 | 12 << 16, 65 | 63 << 16]
    rig.mem["words"].update({"0x%08x" % (txl + 4 * i): v for i, v in enumerate(w)})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "mdw 0x%08x 22" % txl in rig.calls()[1]    # pa-record-2: the symbol holds TXL4's 22 words; the magic says TXL3
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "key-up supply" not in rec, rec           # pa-record-2: no supply line from a TXL3 record
    for line in ("raw counts at the forward peak: forward 1002, reflected 122",
                 "last key-up detector counts (5-read averages, forward/reflected): rest before the key-up 64/62, "
                 "first 200/30, steady 1001/121 (the last 8 of 12 results), now 65/63; step 5 at the first result"):
        assert line in rec, (line, rec)
    rig.mem["words"].update({"0x%08x" % (txl + 4 * 15): 0})
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "rest before the key-up not read, first 200/30" in rec, rec
    rig.mem["words"].update({"0x%08x" % (txl + 4): 0})
    p = rig.run("diag", elf)
    assert "last key-up: none since start; detector counts now: forward 65, reflected 63" in p.stdout, p.stdout
    rig.mem["words"].update({"0x%08x" % txl: 0x54584C32, "0x%08x" % (txl + 4): 2})   # "TXL2" read as 20 words: no raw line
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "raw counts at the forward peak" in rec and "detector counts" not in rec, rec


def test_diag_txlast_supply(rig):
    """pa-record-2: a TXL4 record, 22 words: TXL3's, then the supply before the key-up and while keyed, and the drop."""
    txl = 0x24003400
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_txlast" % (txl, 4 * 46))
    diag_mem(rig)
    w = [0x54584C34, 3, 7165000, 3010, 23000, 2150, 190, 25, 1000 | 2000 << 16, 1500, 100 | 2300 << 16, 0, 31 | 45 << 16, 0x8000,
         1234 | 57 << 16, 64 | 62 << 16, 200 | 30 << 16, 1001 | 121 << 16, 5 | 8 << 8 | 12 << 16, 65 | 63 << 16,
         1380 | 1320 << 16, 1310 | 12 << 16]
    rig.mem["words"].update({"0x%08x" % (txl + 4 * i): v for i, v in enumerate(w)})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "mdw 0x%08x 22" % txl in rig.calls()[1]
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    line = ("last key-up supply: receive before the key-up 13.80 V, keyed mean 13.20 V, keyed low 13.10 V (12 reads); "
            "drop 0.60 V mean, 0.70 V at the low")
    for want in (line, "raw counts at the forward peak: forward 1234, reflected 57",
                 "steady 1001/121 (the last 8 of 12 results), now 65/63; step 5 at the first result"):
        assert want in rec, (want, rec)
    rig.mem["words"].update({"0x%08x" % (txl + 4 * 20): 1380, "0x%08x" % (txl + 4 * 21): 0})
    rec = open(rig.run("diag", elf).stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "last key-up supply: receive before the key-up 13.80 V; no keyed read" in rec, rec
    rig.mem["words"].update({"0x%08x" % (txl + 4 * 20): 1320 << 16, "0x%08x" % (txl + 4 * 21): 1310 | 12 << 16})
    rec = open(rig.run("diag", elf).stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert ("last key-up supply: receive before the key-up not read, keyed mean 13.20 V, keyed low 13.10 V (12 reads)\n"
            in rec + "\n" and "drop" not in rec), rec
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_txlast" % (txl, 4 * 20))
    p = rig.run("diag", elf)                         # a TXL4 record in a 20-word symbol: the ELF is not the image's
    rec = p.stdout + open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "pmr171_txlast magic 0x54584c34 in a 20-word symbol, not 22" in rec and "key-up supply" not in rec, rec


def test_diag_cpuload(rig):
    """cpu-idle: pmr171_cpuload, the last 1 s window's free time and handler shares and the peaks,
    read with the diag block; an image before it, or built with PMR171_CPULOAD=0, has none."""
    cpu = 0x24003800
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_cpuload" % (cpu, 4 * 19))
    diag_mem(rig)
    hz = 400000000
    w = [0x43505531, hz, 42, hz, 60000000, 4000000, 1500, 1500, 23456, 1500, 100, 8400,
         2275, 150, 2410, 52000, 8000, 40000000, 0]
    rig.mem["words"].update({"0x%08x" % (cpu + 4 * i): v for i, v in enumerate(w)})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "mdw 0x%08x 19" % cpu in rig.calls()[1]
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()   # stdout is capped at SUMMARY_MAX
    for line in ("cpu: free 84.00 % in the last 1000.0 ms (window 42): audio handler 15.00 % in 1500 blocks, "
                 "PendSV 1.00 % in 1500 entries; 23456 main-loop passes",
                 "cpu peaks since boot: audio 22.75 %, PendSV 1.50 %, both 24.10 %; longest audio block 130.0 us, "
                 "longest PendSV 20.0 us, longest main-loop pass 100.0 ms"):
        assert line in rec, (line, rec)
    assert "cpu audio blocks" not in rec, rec                 # 19 words: an image before audio-late
    rig.mem["words"].update({"0x%08x" % (cpu + 4 * 17): 0xFFFFFFFF, "0x%08x" % (cpu + 4 * 18): 2})
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "main-loop passes; 2 windows over 8 s dropped" in rec and "longest main-loop pass over 8 s" in rec, rec
    rig.mem["words"].update({"0x%08x" % (cpu + 8): 0, "0x%08x" % (cpu + 4 * 18): 0})
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "cpu: 400 MHz, the first window still open\n" in rec, rec
    rig.mem["words"].update({"0x%08x" % cpu: 0})
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "cpu: pmr171_cpuload magic 0x00000000, not 0x43505531" in rec, rec
    p = rig.run("diag", diag_rig(rig, "2400219c 00000040 B pmr171_diag"))   # an image before cpu-idle
    assert p.returncode == 0 and "cpu:" not in p.stdout, p.stdout


def test_diag_cpuload_blocks(rig):
    """audio-late (issue #153): pmr171_cpuload's 23-word layout adds the audio blocks' period,
    late and missed counts and the longest gap, on a line of their own."""
    cpu = 0x24003800
    elf = diag_rig(rig, "2400219c 00000040 B pmr171_diag\n%08x %08x B pmr171_cpuload" % (cpu, 4 * 23))
    diag_mem(rig)
    hz = 400000000
    w = [0x43505531, hz, 42, hz, 60000000, 4000000, 1500, 1500, 23456, 1500, 100, 8400,
         2275, 150, 2410, 52000, 8000, 40000000, 0, 266667, 3, 5, 1066668]
    rig.mem["words"].update({"0x%08x" % (cpu + 4 * i): v for i, v in enumerate(w)})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "mdw 0x%08x 23" % cpu in rig.calls()[1]
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    for line in ("cpu: free 84.00 % in the last 1000.0 ms (window 42)",
                 "cpu audio blocks since boot: 3 late (a gap over 1.5 periods of 666.7 us), 5 missed; "
                 "longest gap 2666.7 us"):
        assert line in rec, (line, rec)
    rig.mem["words"].update({"0x%08x" % (cpu + 4 * 20): 0xFFFFFFFF, "0x%08x" % (cpu + 4 * 21): 0xFFFFFFFF})
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "4294967295 or more late" in rec and "4294967295 or more missed" in rec, rec
    rig.mem["words"].update({"0x%08x" % (cpu + 4 * 19): 0})
    p = rig.run("diag", elf)
    rec = open(p.stdout.rstrip().splitlines()[-1].split("record: ", 1)[1]).read()
    assert "cpu audio blocks since boot: not timed yet" in rec, rec


KEYLOG = 0x24001230


def test_diag_decodes_rx_settings(rig):
    elf = diag_rig(rig, "2400219c 00000048 B pmr171_diag")
    diag_mem(rig)
    rig.mem["words"].update({"0x%08x" % (DIAG + 64): 0x00020901, "0x%08x" % (DIAG + 68): 0xFF02012C})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    rd = "mdw 0x2400219c 18"
    assert rig.calls()[1] == ["init", rd, "sleep 1000", rd, *HB_RD, "shutdown"]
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
                 'last key: code 30, short press, from the panel or mic: "PTT" (likely)',
                 "key events since start: 3",
                 'codes seen: 16 unnamed (PC8, power button candidate), 26 "7" (guess), 30 "PTT" (likely)'):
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
    assert "heartbeat: no magic (0x00000000), no uptime or fault record" in p.stdout, p.stdout


def boot_count(rig, n, inv=None):
    rig.mem["words"].update({"0x2001ff00": 0x464C5431, "0x2001ff04": n,
                             "0x2001ff08": ~n & 0xFFFFFFFF if inv is None else inv})


def test_diag_heartbeat_no_fault(rig):
    """Issue #153: diag reads the heartbeat once, after the diag block's second read."""
    elf = diag_rig(rig)
    diag_mem(rig)
    hb(rig, **{"0x20000004": 0x15, "0x2000000c": 3723456})
    boot_count(rig, 0)
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert ("heartbeat: stage 0x15 main loop running, loops 100, uptime 1 h 02 min 03 s (tick 3723456 ms "
            "at the last loop pass); last fault since power-on: none; boot faults: 0 in a row (count valid)"
            in p.stdout), p.stdout
    prob = [ln for ln in p.stdout.splitlines() if ln.startswith("problems: ")][0]
    assert "fault since power-on" not in prob and "boot faults" not in prob, prob


def test_diag_heartbeat_fault_and_boot_faults(rig):
    elf = diag_rig(rig)
    diag_mem(rig)
    hb(rig, **{"0x20000004": 0x18, "0x20000008": 0, "0x20000010": 0xFA17FA17, "0x20000014": 0x08020ABC,
               "0x20000018": 0x080201F3, "0x2000001c": 0x00000400, "0x20000020": 0x40000000,
               "0x20000028": 3})
    boot_count(rig, 1)
    p = rig.run("diag", elf)
    assert ("heartbeat: stage 0x18 config and channel stores, loops 0, no main loop pass yet; "
            "last fault since power-on: PC 0x08020abc LR 0x080201f3 CFSR 0x00000400 HFSR 0x40000000 "
            "BFAR 0x00000000, exception 3 HardFault; boot faults: 1 in a row (count valid)" in p.stdout), p.stdout
    prob = [ln for ln in p.stdout.splitlines() if ln.startswith("problems: ")][0]
    assert "fault since power-on: PC 0x08020abc" in prob and "boot faults 1" in prob, prob
    rig.mem["words"]["0x20000028"] = 15        # the stall guard's mark (#238), or SysTick before it
    boot_count(rig, 2)
    p = rig.run("diag", elf)
    assert "exception 15 SysTick" in p.stdout and "15 unknown" not in p.stdout, p.stdout
    assert "boot faults: 2 in a row (count valid, the store stays closed)" in p.stdout, p.stdout


@pytest.mark.parametrize("words,why", [
    ((0x464C5431, 2, 0), "magic 0x464c5431, n 0x00000002, ~n 0x00000000"),
    ((0x464C5431, 100, ~100 & 0xFFFFFFFF), "magic 0x464c5431, n 0x00000064, ~n 0xffffff9b"),
    ((0, 0, 0), "magic 0x00000000, n 0x00000000, ~n 0x00000000")])
def test_diag_boot_faults_invalid(rig, words, why):
    elf = diag_rig(rig)
    diag_mem(rig)
    hb(rig)
    rig.mem["words"].update({"0x%08x" % (0x2001FF00 + 4 * i): w for i, w in enumerate(words)})
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "boot faults: no valid count (%s), the image reads 0" % why in p.stdout, p.stdout


def test_diag_heartbeat_reads_missing():
    """An openocd output without the two reads: a line says so, nothing raises."""
    class R:
        def add(self, *a):
            raise AssertionError("nothing read, nothing recorded")
    assert run_mod.hb_diag_line([], R()) == "heartbeat: not read; boot faults: not read"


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
    assert rig.calls()[1] == ["init", rd, "sleep 1000", rd, "mdw 0x24002400 232", *HB_RD, "shutdown"]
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
    assert rig.calls()[1][-4] == "mdw 0x24000cb0 5", rig.calls()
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
                              "mdw 0x24000cb0 4", *HB_RD, "shutdown"]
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
                                               "core-state, store-fault, reset-run take --reset")):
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


# issue #153: the stack fill's gap, from the full image's own symbols (Arm GNU Toolchain 15.2.Rel1 build)
SK_END, SK_TOP, SK_BRK, SK_FILL = 0x2405A7F0, 0x2407FFF8, 0x2405A7EC, 0xA5A5A5A5
SK_GAP = SK_TOP - SK_END


def stack_nm(rig, fill=True, end=True, brk=True):
    """A stand-in nm for diag's symbols and the stack fill's (nm without -S: three fields)."""
    lines = ["08020000 T Reset_Handler", "2400219c 00000040 B pmr171_diag"]
    lines += ["2405a7f0 ? _end"] if end else []
    lines += ["2407fff8 T _estack"] + (["a5a5a5a5 A pmr171_stackfill"] if fill else [])
    lines += ["2405a7ec b heap_end.0"] if brk else []
    nm = rig.bindir / "arm-none-eabi-nm"
    nm.write_text("#!/bin/sh\n" + "".join("echo %s\n" % shlex.quote(ln) for ln in lines))
    nm.chmod(0o755)


def stack_gap(heap_top, deep, holes=()):
    """The gap's bytes: heap blocks (with an unwritten word, the pattern) up to heap_top, the pattern up to
    deep, then stack words, the pattern at the offsets from deep in holes (a frame's unwritten slots)."""
    w = []
    for a in range(SK_END, SK_TOP, 4):
        w.append(SK_FILL if a == SK_END + 64 or heap_top <= a < deep or a - deep in holes else
                 0x11111111 if a < heap_top else 0x22222222)
    return struct.pack("<%dI" % len(w), *w)


def test_diag_stack_high_water_mark(rig):
    elf = diag_rig(rig)
    stack_nm(rig)
    diag_mem(rig)
    gap = rig.tmp / "gap.bin"
    gap.write_bytes(stack_gap(0x2405B000, 0x2407D000, holes=(8, 0x100, 0x104)))
    rig.mem["words"]["0x%08x" % SK_BRK] = 0x2405B000
    rig.mem["files"] = {"0x%08x" % SK_END: str(gap)}
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    rd = "mdw 0x2400219c 16"
    c = rig.calls()[1]
    assert c[:4] == ["init", rd, "sleep 1000", rd] and "mdw 0x2405a7ec" in c and c[-1] == "shutdown", c
    assert [x for x in c if re.fullmatch(r"dump_image \{.*/stack-gap\.bin\} 0x2405a7f0 0x25808", x)], c
    assert ("diag: magic ok at 0x2400219c; stack: 12280 B used at most (deepest word 0x2407d000), 139264 B left"
            " above the heap's top 0x2405b000 (heap 2064 B); 153608 B from _end 0x2405a7f0 to _estack 0x2407fff8"
            in p.stdout.splitlines()), p.stdout
    assert not [ln for ln in p.stdout.splitlines() if ln.startswith("problems:") and "stack" in ln], p.stdout


def test_diag_no_stack_fill(rig):
    """An image built with PMR171_STACKFILL=0, or before it: no pmr171_stackfill, nothing more read."""
    elf = diag_rig(rig)
    stack_nm(rig, fill=False)
    diag_mem(rig)
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert not [x for x in rig.calls()[1] if x.startswith("dump_image") or x == "mdw 0x2405a7ec"]
    assert "diag: magic ok at 0x2400219c; stack: no stack fill in this image" in p.stdout.splitlines(), p.stdout
    assert not [ln for ln in p.stdout.splitlines() if ln.startswith("problems:") and "stack" in ln], p.stdout


def test_diag_stack_symbols_missing(rig):
    """The fill's symbol without _end: said on the line, the gap not read."""
    elf = diag_rig(rig)
    stack_nm(rig, end=False)
    diag_mem(rig)
    p = rig.run("diag", elf)
    assert p.returncode == 0, p.stdout
    assert "dump_image" not in " ".join(rig.calls()[1])
    assert "; stack: not read (_end or _estack not in the ELF)" in p.stdout, p.stdout


def test_diag_stack_read_missing():
    run = load_run()
    rec = types.SimpleNamespace(add=lambda *a: None)
    ctx = {"stk": {"fill": SK_FILL, "end": SK_END, "estack": SK_TOP, "brk": SK_BRK, "why": None},
           "stk_dump": "/nonexistent/stack-gap.bin"}
    t = run.stack_text([], ctx, rec)
    assert t == "; stack: the read of the gap from _end to _estack missing or short"
    assert "stack read missing" in run.problems_of(["diag: magic ok at 0x2400219c" + t])
    assert run.stack_text([], {}, rec) == ""                        # prepare didn't look: nothing said


def test_stack_scan_edges():
    run = load_run()
    scan = lambda data, brk, known=True: run.stack_scan(data, SK_END, SK_TOP, SK_FILL, brk, known)
    tail = "; 153608 B from _end 0x2405a7f0 to _estack 0x2407fff8"
    data = stack_gap(0x2405B000, 0x2407D000)
    # the heap unused (break 0), not known (no heap_end), not read, or outside the gap: scanned from _end, where
    # the heap's blocks read as stack
    for brk, known, note in ((0, True, "heap unused"),
                             (None, False, "heap's top not known (no heap_end in the ELF): scanned from _end, so "
                                           "heap use reads as stack"),
                             (None, True, "heap break not read: scanned from _end, so heap use reads as stack"),
                             (0x30000000, True, "heap break 0x30000000 outside the gap: scanned from _end")):
        assert scan(data, brk, known) == ("stack: no margin left, the first word above the heap's top is not the "
                                          "pattern: 153608 B used at most (deepest word 0x2405a7f0), 0 B left above "
                                          "the heap's top 0x2405a7f0 (%s)" % note + tail)
    # an unaligned break rounds up to the next word; a pattern word in a heap block below it doesn't count
    assert scan(data, 0x2405AFFD) == ("stack: 12280 B used at most (deepest word 0x2407d000), 139264 B left above "
                                      "the heap's top 0x2405b000 (heap 2061 B)" + tail)
    # the stack met the heap: a problem
    t = scan(stack_gap(0x2405B000, 0x2405B000, holes=(0x100,)), 0x2405B000)
    assert t.startswith("stack: no margin left, the first word above the heap's top is not the pattern: "
                        "151544 B used at most (deepest word 0x2405b000), 0 B left")
    assert run.problems_of(["diag: magic ok at 0x2400219c; " + t]) == {
        "stack no margin": (1, "stack no margin: no margin left")}
    # holes in the frames above the deepest word don't move it; a hole at the deepest word itself reads 4 B less
    assert "12280 B used at most" in scan(stack_gap(0x2405B000, 0x2407D000, holes=(4, 64, 4096)), 0x2405B000)
    assert "12276 B used at most (deepest word 0x2407d004)" in scan(stack_gap(0x2405B000, 0x2407D000, holes=(0,)),
                                                                    0x2405B000)
    # nothing written above the heap: 0 B used, the whole rest left
    t = scan(stack_gap(0x2405B000, SK_TOP), 0x2405B000)
    assert t.startswith("stack: 0 B used at most (deepest word 0x2407fff8), 151544 B left")
    # no pattern at all (RAM of an image without the fill, run with this ELF): said, and a problem
    t = scan(bytes(SK_GAP), 0x2405B000)
    assert t == ("stack: no fill pattern 0xa5a5a5a5 above 0x2405b000 in the 153608 B from _end to _estack: the "
                 "image running is not this ELF, or the stack and heap used all of it (heap 2064 B)")
    assert "stack fill not found" in run.problems_of(["diag: magic ok at 0x2400219c; " + t])


def test_stack_fill_pattern_matches_the_startup_code():
    """The pattern run.py is told by pmr171_stackfill is the one Reset_Handler stores."""
    src = (HERE.parent.parent / "uhsdr" / "mchf-eclipse" / "basesw" / "ovi40-h7" / "Src"
           / "startup_stm32h743xx.S").read_text()
    sym = re.search(r"\.set\s+pmr171_stackfill,\s*(0x[0-9A-Fa-f]{8})", src)
    stored = re.search(r"mov\.w\s+r1,\s*#(0x[0-9A-Fa-f]{8})\s*\n\s*mov\s+r3,\s*sp", src)
    assert sym and stored and int(sym.group(1), 16) == int(stored.group(1), 16) == SK_FILL
    assert re.search(r"#ifndef PMR171_STACKFILL\s*\n#define PMR171_STACKFILL 1\b", src)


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



# store-v3-2: a CHS2 store (chs2.h), made up: settings, a key slot of made-up bytes, channels, exts
def chs2_rec(c):
    return bytes([0x11 + c & 0xFF]) * 0x74


def chs2_ext(c):
    return bytes([1, 0, 0x20 + c & 0xFF, 2, 3, 4]) + bytes(10)   # layout 3's inline form


def chs2_sec(gen, chans=(), exts=(), inline=(), sets=None, keys=(), log=(), layout=0x83):
    setmap, setval, keyb = bytearray(128), bytearray(2048), bytearray(192)
    for i, v in (sets or {}).items():
        setmap[i >> 3] |= 1 << (i & 7)
        struct.pack_into("<H", setval, 2 * i, v)
    for k in keys:
        keyb[48 * k:48 * k + 48] = bytes([1]) + bytes(range(47))
    maps = [bytearray(128) for _ in range(3)]
    for m, cs in zip(maps, (chans, exts, inline)):
        for c in cs:
            m[c >> 3] |= 1 << (c & 7)
    base = (bytes(setmap) + bytes(setval) + bytes(keyb) + b"".join(map(bytes, maps))
            + b"".join(chs2_rec(c) for c in sorted(chans))
            + b"".join(chs2_ext(c)[2:6] if c in inline else chs2_ext(c) for c in sorted(exts)))
    bw = -(-len(base) // 32)
    h = bytearray(32)
    struct.pack_into("<IIHHBBBBHHHHI", h, 0, 0x31534843, gen, 1000, 0x74, 1, 16, layout, 0, bw, len(chans),
                     len(exts), 1024, zlib.crc32(base))
    struct.pack_into("<I", h, 28, zlib.crc32(bytes(h[:28])))
    return chs_sec(bytes(h) + base + b"\xff" * (bw * 32 - len(base)) + b"".join(log))


def chs2_entry(kind, a, body):
    n = {1: 4, 2: 1, 3: 2, 4: 1, 5: 5, 6: 4, 8: 1}[kind]
    e = bytearray(n * 32)
    e[0], e[1] = 0xA5, kind
    struct.pack_into("<H", e, 2, a)
    e[4:4 + len(body)] = body
    struct.pack_into("<I", e, len(e) - 4, zlib.crc32(bytes(e[:-4])))
    return bytes(e)


CHS2_LOG = (chs2_entry(8, 0, struct.pack("<I", 9)), chs2_entry(1, 3, chs2_rec(3)), chs2_entry(2, 3, chs2_ext(3)), chs2_entry(3, 2, bytes([1]) + bytes(47)),
            chs2_entry(4, 2, struct.pack("<HHHH", 6, 1, 7, 2)), chs2_entry(5, 10, chs2_rec(10) + chs2_ext(10)),
            chs2_entry(6, 11, chs2_rec(11) + chs2_ext(11)[2:6]))
CHS2 = chs2_sec(9, (0, 1, 2), (1, 2), (2,), {5: 7, 900: 1}, (0,), CHS2_LOG)


@pytest.mark.parametrize("s12,s13,code,lines", [
    (CHS2, BLANK, 0, ["sector 12: header good, CHS2 (layout 0x83), generation 9", "sector 13: blank",
                      "active: sector 12, CHS2, 4 settings, 2 key slots in use, 6 channels, 5 exts (2 inline), "
                      "0 entries skipped",
                      "log: 1 channel, 1 ext, 1 key, 1 settings, 1 chan+ext 5-word, 1 chan+ext 4-word entries",
                      "store-check: valid (CHS2)"]),
    (chs2_sec(9, (0,), log=CHS2_LOG[1:6] + (torn(CHS2_LOG[6], 100), CHS2_LOG[1])), BLANK, 0,
     ["active: sector 12, CHS2, 2 settings, 1 key slots in use, 3 channels, 2 exts (0 inline), 1 entries skipped",
      "1 chan+ext 5-word, 0 chan+ext 4-word entries", "store-check: valid (CHS2)"]),
    (torn(CHS2, 32 + 2752), BLANK, 3, ["sector 12: CHS2 header good, base doesn't check (a torn copy: never read)",
                                       "store-check: not valid: no sector with a good header"]),
    (chs2_sec(9, (0,), layout=0x82), BLANK, 3,
     ["sector 12: header good, layout byte 0x82: store-v2's base, never released, read only",
      "store-check: not valid for this firmware"]),
    (GOOD3, CHS2, 0, ["sector 12: header good, generation 5, layout 3", "active: sector 13, CHS2",
                      "sector 12: layout 3 store kept for a downgrade", "store-check: valid (CHS2)"]),
    (chs2_sec(10, (4,)), CHS2, 0, ["active: sector 12, CHS2, 0 settings, 0 key slots in use, 1 channels",
                                   "sector 13: not active and not blank", "store-check: valid (CHS2)"]),
    (GOOD, BLANK, 0, ["store-check: valid (layout 2)"]),
    (GOOD3, BLANK, 0, ["layout 3, 2 chan+ext entries", "store-check: valid (layout 3)"]),
    (chs2_sec(9, (0,), layout=0x84), CHS2, 3, ["sector 12: header good, another layout or model (layout byte 132)",
                                               "store-check: not valid for this firmware"]),
], ids=["chs2-every-kind", "chs2-torn-entry", "chs2-torn-base", "chs2-v2-base-0x82", "chs2-beside-layout3",
        "chs2-newer-12", "layout2-still", "layout3-still", "unknown-layout"])
def test_store_check_chs2(rig, s12, s13, code, lines):
    test_store_check(rig, s12, s13, code, lines)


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


def test_symbol_reads_a_byte_symbol(rig):
    # r6-speed: a 1-byte flag at an odd half-word reads as the word around it, little-endian
    elf = symbol_rig(rig, "2400b352 00000001 B pmr171_tuner_on")
    rig.mem["words"]["0x2400b350"] = [0x00010000, 0xAB00CDEF]
    p = rig.run("symbol", elf, "--sym", "pmr171_tuner_on")
    assert p.returncode == 0, p.stdout
    assert symbol_reads(rig) == ["mdw 0x2400b350 1"] * 2
    assert "symbol: pmr171_tuner_on at 0x2400b352, 1 byte (in 1 word from 0x2400b350)" in p.stdout
    assert "first read: 01 (1)" in p.stdout and "1 s later: 00 (0)" in p.stdout, p.stdout


def test_symbol_reads_a_half_word_across_two_words(rig):
    elf = symbol_rig(rig, "24001003 00000002 B two")
    rig.mem["words"].update({"0x24001000": 0xAB000000, "0x24001004": 0x000000CD})
    p = rig.run("symbol", elf, "--sym", "two")
    assert p.returncode == 0, p.stdout
    assert symbol_reads(rig) == ["mdw 0x24001000 2"] * 2
    assert "first read: ab cd (52651)" in p.stdout, p.stdout


@pytest.mark.parametrize("line,args,why", [
    ("2400b352 00000001 B b", ("--offset", "4"), "no --offset or --words"),
    ("2400b352 00000001 B b", ("--words", "1"), "no --offset or --words"),
    ("08020001 00000001 B b", (), "not RAM")])
def test_symbol_refuses_a_bad_byte_symbol(rig, line, args, why):
    elf = symbol_rig(rig, line)
    p = rig.run("symbol", elf, "--sym", "b", *args)
    assert p.returncode == 2 and why in p.stdout, p.stdout
    assert rig.calls() == []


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


# fix-342-5: any byte range, read as the aligned words that cover it (pmr171_rfpath_model: 18 bytes)
def test_symbol_reads_an_unaligned_odd_sized_symbol_whole(rig):
    elf = symbol_rig(rig, "24001002 00000012 B rf")           # 18 bytes, 2 past a word
    for i in range(5):
        rig.mem["words"]["0x%08x" % (0x24001000 + 4 * i)] = 0x03020100 + 0x04040404 * i
    p = rig.run("symbol", elf, "--sym", "rf")
    assert p.returncode == 0, p.stdout
    assert symbol_reads(rig) == ["mdw 0x24001000 5"] * 2
    assert "symbol: rf at 0x24001002, 18 bytes (read as 5 words from 0x24001000)" in p.stdout, p.stdout
    assert "+000: 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f 10 11" in p.stdout, p.stdout
    assert "+010: 12 13" in p.stdout and "+010: 12 13 " not in p.stdout, p.stdout


def test_symbol_reads_a_byte_range_from_an_unaligned_offset(rig):
    elf = symbol_rig(rig)
    rig.mem["words"]["0x24001004"] = 0x44332211
    rig.mem["words"]["0x24001008"] = 0x88776655
    p = rig.run("symbol", elf, "--sym", "ts", "--offset", "5", "--bytes", "5")
    assert p.returncode == 0, p.stdout
    assert symbol_reads(rig) == ["mdw 0x24001004 2"] * 2
    assert "symbol: ts+0x5 at 0x24001005, 5 bytes" in p.stdout and "+005: 22 33 44 55 66" in p.stdout, p.stdout


def test_symbol_bytes_covers_a_range_across_a_word_edge():
    # review-342-2: hi_w as lo_w plus n_b rounded up misses the last word of bytes 7-8
    run = load_run()
    assert run.symbol_bytes("ts", 0x24001000, 1024, 7, 2) == (0x24001004, 2, 3, 2)
    assert run.symbol_bytes("ts", 0x24001000, 1024, 3, 2) == (0x24001000, 2, 3, 2)
    assert run.symbol_bytes("ts", 0x24001000, 1024, 4, 4) == (0x24001004, 1, 0, 4)


def test_symbol_of_size_0_is_refused(rig):
    elf = symbol_rig(rig, "24001000 00000000 B ts")
    p = rig.run("symbol", elf, "--sym", "ts")
    assert p.returncode == 2 and "ts has size 0" in p.stdout, p.stdout
    assert rig.calls() == []


@pytest.mark.parametrize("args,why", [
    (("--offset", "0x3ff", "--bytes", "2"), "--bytes 2: 1 to 1"),
    (("--offset", "0x400", "--bytes", "1"), "inside ts's 1024 bytes"),
    (("--bytes", "4", "--words", "1"), "--bytes or --words, not both"),
    (("--bytes", "0"), "--bytes 0: 1 to 1024")])
def test_symbol_refuses_a_bad_byte_range(rig, args, why):
    elf = symbol_rig(rig)
    p = rig.run("symbol", elf, "--sym", "ts", *args)
    assert p.returncode == 2 and why in p.stdout, p.stdout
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
    assert len(cmds) == 3 and cmds[1].startswith("dump_image {") and cmds[1].endswith("} 0x08140000 0x80000")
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


# fix-6-4: after the store move the live settings are in sectors 12-13 (CHS2); sectors 10-11 are read
# only when 12-13 hold no CHS2 store, and are then said to be the old copy.
SR3_LIVE = chs2_sec(9, sets={5: 7, 900: 1}, keys=(0,), log=(chs2_entry(4, 2, struct.pack("<HHHH", 5, 21, 6, 2)),))
SR3_OLDER = chs2_sec(8, sets={5: 3})
SR3_TORN_SAVE = chs2_sec(9, sets={5: 7}, log=(chs2_entry(4, 1, struct.pack("<HH", 5, 21)),
                                              torn(chs2_entry(4, 1, struct.pack("<HH", 5, 44)), 20),
                                              chs2_entry(4, 1, struct.pack("<HH", 6, 2))))


def sr3_gen(gen, value, header=True):
    """A copy of ours with its generation word, a save after it; header False: the header fails its check."""
    s = chs2_sec(gen, sets={5: 7}, log=(chs2_entry(8, 0, struct.pack("<I", gen)), chs2_entry(4, 1, struct.pack("<HH", 5, value))))
    return s if header else torn(s, 28)


@pytest.mark.parametrize("s12,s13,args,code,lines", [
    (SR3_LIVE, BLANK, ["--id", "5", "--id", "6", "--id", "7"], 0,
     ["live: sector 12, CHS2 copy, generation 9", "id 5: 21 (0x0015)", "id 6: 2 (0x0002)", "id 7: nothing stored",
      "key slots (1-4, as the Keys screen names them): 1 in use, 2 empty, 3 empty, 4 empty",
      "settings-read: valid, live sector 12 (CHS2 store, generation 9)", "!old copy", "!sector 10:"]),
    (SR3_OLDER, SR3_LIVE, ["--id", "5"], 0, ["live: sector 13, CHS2 copy, generation 9", "id 5: 21", "!id 5: 3"]),
    (BLANK, BLANK, ["--id", "5"], 0,
     ["sectors 12-13 hold no CHS2 store: reading sectors 10-11, the old copy", "id 5: 7", "live sector 10"]),
    (GOOD3, BLANK, ["--id", "5"], 0, ["sectors 12-13 hold no CHS2 store", "id 5: 7", "live sector 10"]),
    (torn(SR3_LIVE, 20), BLANK, ["--id", "5"], 3,
     ["sector 12: our magic, header torn", "STORE DAMAGED, TX OFF", "not valid: store damaged", "!id 5:"]),
    (torn(chs2_sec(10, sets={5: 9}), 32 + 500), SR3_LIVE, ["--id", "5"], 3,
     ["sector 12: CHS2 header good, base doesn't check, generation 10", "STORE DAMAGED, TX OFF", "!id 5:"]),
    (sr3_gen(9, 21), sr3_gen(8, 3, False), ["--id", "5"], 0,
     ["sector 13: passed over, an older copy (generation 8), its header gone", "id 5: 21", "0 log entries skipped"]),
    (sr3_gen(9, 21), sr3_gen(10, 3, False), ["--id", "5"], 3, ["STORE DAMAGED, TX OFF"]),
    (SR3_LIVE, torn(chs2_sec(8, sets={5: 1}), 32 + 500), ["--id", "5"], 0,
     ["live: sector 12, CHS2 copy, generation 9", "id 5: 21", "!STORE DAMAGED"]),
    (SR3_TORN_SAVE, BLANK, ["--id", "5", "--id", "6"], 0,
     ["SAVE LOST: OLDER VALUE USED (1 save in the log", "id 5: 21 (0x0015)", "id 6: 2 (0x0002)",
      "settings-read: valid, live sector 12"]),
    (chs2_sec(9, sets={5: 7}, log=(chs2_entry(4, 1, struct.pack("<HH", 5, 21)),
                                   torn(chs2_entry(4, 1, struct.pack("<HH", 5, 44)), 20))), BLANK, ["--id", "5"], 0,
     ["id 5: 21", "!SAVE LOST"]),
], ids=["live-12-13", "newest-13", "none-10-11", "chs1-only-10-11", "damaged-newest-header", "damaged-newer-than-good",
        "older-by-its-word", "newer-by-its-word", "damaged-older-than-good", "torn-save-lost", "torn-last-write-not-lost"])
def test_settings_read_chs2(rig, s12, s13, args, code, lines):
    dev = bytearray(pattern(0))
    dev[10 * S:11 * S], dev[11 * S:12 * S] = sr_page(sr_var(5, 7)), sr_page(sr_var(5, 7))
    dev[12 * S:13 * S], dev[13 * S:14 * S] = s12, s13
    rig.flash.write_bytes(bytes(dev))
    (rig.tmp / "t").mkdir()
    rig.env["TMPDIR"] = str(rig.tmp / "t")
    p = rig.run("settings-read", *args)
    assert p.returncode == code, p.stdout
    for line in lines:
        assert (line[1:] not in p.stdout) if line[0] == "!" else (line in p.stdout), (line, p.stdout)
    assert rig.calls()[1][1].endswith("} 0x08140000 0x80000")
    assert rig.flash.read_bytes() == bytes(dev) and not any((rig.tmp / "t").iterdir())


def test_settings_read_args(rig):
    for args in (["store-check", "--dials"], ["settings-read", "--id", "22015"], ["settings-read", "--id", "-1"]):
        p = rig.run(*args)
        assert p.returncode == 2 and not rig.calls(), (args, p.stderr)
    p = rig.run("settings-read", "--id", "22014", "--dials", "--dry-run")
    assert p.returncode == 0 and "0x08140000 0x80000" in p.stdout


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


@pytest.mark.parametrize("data", [b"\xff" * 100, sr_page(sr_key(0, SR_KEY)) + SR_BLANK + b"\xff" * (2 * S)], ids=["short", "whole"])   # sectors 10-13; 12-13 blank: the old copy
def test_settings_dump_removed(tmp_path, data):   # the dump holds key bytes: gone after the decode, raise or not
    m = load_run()
    d = tmp_path / "settings-readback.bin"
    d.write_bytes(data)
    ctx = {"dump": str(d), "ids": [], "dials": False}
    if len(data) != 4 * S:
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


# store-run (docs/briefs/store-run.md): save-store --span 10-13, restore-store --from, store-fault

ST = slice(10 * SEC, 14 * SEC)


def test_save_store_span_10_13(rig):
    rig.flash.write_bytes(pattern(7))
    p = rig.run("save-store", "--span", "10-13", "--store-dir", str(rig.tmp / "stores"))
    assert p.returncode == 0 and "sectors 10-13 read twice, identical" in p.stdout, p.stdout
    d = stores(rig)[0]
    assert (d / "sectors10-13.bin").read_bytes() == pattern(7)[ST]
    assert (d / "sectors10-13.bin.sha256").read_text().split() == [
        hashlib.sha256(pattern(7)[ST]).hexdigest(), "sectors10-13.bin"]
    assert [c.split()[2:] for c in rig.calls()[1][1:3]] == [["0x08140000", "0x80000"]] * 2
    assert rig.flash.read_bytes() == pattern(7)


def test_span_and_from_only_on_their_rows(rig):
    assert "only save-store takes --span" in rig.run("verify-store", "--span", "10-13").stdout
    p = rig.run("restore-app", "--from", "x.bin", "--dry-run")
    assert p.returncode == 2 and "only restore-store takes --from" in p.stdout, p.stdout


# fix-6-1 3: standin_openocd's made-up chip ID, as save-store records it
UNIT = hashlib.sha256(b"".join(w.to_bytes(4, "little") for w in (0x00360035, 0x3532510B, 0x30383934))).hexdigest()[:16]


def saved_stores(rig, data, sha=True, unit=UNIT):
    d = rig.tmp / "stores" / "store-x"
    d.mkdir(parents=True)
    f = d / "sectors10-13.bin"
    f.write_bytes(data)
    if sha:
        (d / "sectors10-13.bin.sha256").write_text(
            "%s  sectors10-13.bin\n" % hashlib.sha256(data[:4 * SEC]).hexdigest())
    if unit:
        (d / "sectors10-13.bin.unit").write_text(unit + "  chip unique ID\n")
    return f


def test_save_store_records_the_radio(rig):
    rig.flash.write_bytes(pattern(7))
    p = rig.run("save-store", "--span", "10-13", "--store-dir", str(rig.tmp / "stores"))
    assert p.returncode == 0, p.stdout
    assert (stores(rig)[0] / "sectors10-13.bin.unit").read_text().split()[0] == UNIT
    assert "mdw 0x1ff1e800 3" in rig.calls()[0]
    rec = "".join(f.read_text() for f in rig.runs.glob("*.txt"))   # fix-6-5 2: the ID itself stays out of the record
    assert "0x1ff1e800: (not recorded)" in rec, rec
    assert not any(w in rec.lower() for w in ("00360035", "3532510b", "30383934")), rec


def from_args(rig, row, f, *more):
    elf = [str(make_elf(rig.tmp / "a.elf", [(0x08020000, app_image(b"\1"))]))] if row == "flash-boot-test" else []
    return [row] + elf + ["--from", str(f), "--write"] + list(more)


@pytest.mark.parametrize("row", ["restore-store", "flash-boot-test"])
@pytest.mark.parametrize("unit,line", [("0123456789abcdef", "was saved from another radio (chip ID hash 0123456789abcdef"),
                                       (None, ".unit missing: no record of which radio")], ids=["other radio", "no record"])
def test_store_file_from_another_radio_refused(rig, row, unit, line):
    record_hash(rig)
    f = saved_stores(rig, pattern(9)[ST], unit=unit)
    old = rig.flash.read_bytes()
    p = rig.run(*from_args(rig, row, f))
    assert p.returncode == 2 and line in p.stdout and "--allow-other-radio writes it anyway" in p.stdout, p.stdout
    assert not any("write_image" in c for cmds in rig.calls() for c in cmds)
    assert rig.flash.read_bytes() == old


def test_store_file_from_another_radio_with_the_flag(rig):
    record_hash(rig)
    f = saved_stores(rig, pattern(9)[ST], unit="0123456789abcdef")
    p = rig.run(*from_args(rig, "restore-store", f, "--allow-other-radio"))
    assert p.returncode == 0 and "--allow-other-radio given: written anyway" in p.stdout, p.stdout
    assert rig.flash.read_bytes()[ST] == pattern(9)[ST]


def test_allow_other_radio_only_with_from(rig):
    p = rig.run("restore-store", "--allow-other-radio", "--write")
    assert p.returncode == 2 and "--allow-other-radio goes only with --from" in p.stdout, p.stdout


def test_restore_store_from_file(rig):
    record_hash(rig)
    f = saved_stores(rig, pattern(9)[ST])
    old = rig.flash.read_bytes()
    p = rig.run("restore-store", "--from", str(f), "--write")
    assert p.returncode == 0, p.stdout
    assert "restore-store: stores (sectors 10-13) restored from sectors10-13.bin and verified" in p.stdout
    dev = rig.flash.read_bytes()
    assert dev[ST] == pattern(9)[ST]
    assert dev[:10 * SEC] == old[:10 * SEC] and dev[14 * SEC:] == old[14 * SEC:]


def test_restore_store_from_file_failure_names_the_file(rig):
    record_hash(rig)
    f = saved_stores(rig, pattern(9)[ST])
    rig.env["STANDIN_BAD_WRITE"] = "1"
    p = rig.run("restore-store", "--from", str(f), "--write")
    assert p.returncode != 0 and "restore-store --from %s --write" % f in p.stdout, p.stdout
    assert "restore-store --write" not in p.stdout.replace("--from %s --write" % f, ""), p.stdout


@pytest.mark.parametrize("data,sha,line", [
    (pattern(9)[10 * SEC:15 * SEC], True, "not 0x80000 (sectors 10-13): one longer would reach sector 14"),
    (pattern(9)[10 * SEC:16 * SEC], True, "one longer would reach sector 14"),
    (pattern(9)[10 * SEC:14 * SEC - 1], True, "not 0x80000"),
    (pattern(9)[ST], False, ".sha256 missing or empty: nothing written")],
    ids=["sectors 10-14", "sectors 10-15", "short", "no sha256"])
def test_restore_store_from_file_refused(rig, data, sha, line):
    record_hash(rig)
    f = saved_stores(rig, data, sha)
    old = rig.flash.read_bytes()
    p = rig.run("restore-store", "--from", str(f), "--write")
    assert p.returncode == 2 and line in p.stdout, p.stdout
    assert not any("write_image" in c for cmds in rig.calls() for c in cmds)
    assert rig.flash.read_bytes() == old


def test_restore_store_from_file_hash_differs(rig):
    record_hash(rig)
    f = saved_stores(rig, pattern(9)[ST])
    f.write_bytes(pattern(8)[ST])
    old = rig.flash.read_bytes()
    p = rig.run("restore-store", "--from", str(f), "--write")
    assert p.returncode == 2 and "doesn't match its .sha256: nothing written" in p.stdout, p.stdout
    assert rig.flash.read_bytes() == old


SF_STOP, SF_ENTRY = 0x080768CC, 0x080202F8
SF_CMDS = ["init", "halt", "bp 0x080768cc 2 hw", "reset run", "wait_halt 30000", "reg pc",
           "mdw 0x2001ff00 8", "rbp 0x080768cc", "mww 0x2001ff10 0x53544f52", "mdw 0x2001ff00 8",
           "bp 0x080202f8 2 hw", "reg pc 0x00200000", "resume", "sleep 3000", "halt", "reg pc",
           "mdw 0x2001ff00 8", "mdw 0x580244d0", "rbp 0x080202f8", "resume", "shutdown"]


def sf_elf(rig, stop=SF_STOP):
    return str(make_sym_elf(rig.tmp / "sv.elf", [("Pmr171Chan_Init", stop | 1, 64, 2),
                                                 ("Reset_Handler", SF_ENTRY | 1, 8, 2)]))


def test_store_fault_dry_run(rig):
    p = rig.run("store-fault", sf_elf(rig), "--dry-run")
    assert p.returncode == 0 and dry(p, "row store-fault: ") == SF_CMDS, p.stdout
    assert rig.calls() == []


@pytest.mark.parametrize("fault,line", [
    ({"0x2001ff10": 0, "0x2001ff14": 1, "0x2001ff18": 0xFFFFFFFE},
     "[5]-[6] kept over the restart and the bootloader, the store fault counted"),
    ({"0x2001ff10": 0, "0x2001ff14": 0, "0x2001ff18": 0},
     "[5]-[6] not as the fault path left them")])
def test_store_fault(rig, fault, line):
    rig.mem["words"] = {"0x2001ff00": 0x464C5431, "0x2001ff14": 0, "0x2001ff18": 0xFFFFFFFF}
    rig.mem["on"] = {"fault": fault}
    p = rig.run("store-fault", sf_elf(rig), "--reset")
    assert p.returncode == 0 and line in p.stdout, p.stdout
    assert "mark set: [4] the store's mark, [5]-[6] 00000000 ffffffff (store faults 0)" in p.stdout
    assert "stop at Pmr171Chan_Init 0x080768cc: pc 0x080768cc" in p.stdout
    assert reset_sessions(rig) == [SF_CMDS]


@pytest.mark.parametrize("args,line", [
    (["--sym", "nothing"], "no nothing in its symbols"),
    (["--sym", "Reset_Handler"], None),
    ([], None)])
def test_store_fault_refused(rig, args, line):
    elf = sf_elf(rig, 0x08180000 if line is None and not args else SF_STOP)
    p = rig.run("store-fault", elf, "--reset", *args)
    if args == ["--sym", "Reset_Handler"]:          # a stop the row allows: its own list
        assert p.returncode == 0, p.stdout
        return
    want = line or "Pmr171Chan_Init at 0x08180000 is not in sectors 1-11"
    assert p.returncode == 2 and want in p.stdout, p.stdout
    assert rig.calls() == [] or all(c == GUARDS for c in rig.calls())
    assert "needs --reset" in rig.run("store-fault", sf_elf(rig)).stdout


def test_store_fault_openocd_failure(rig):
    rig.env["STANDIN_FAIL_AT"] = "wait_halt"
    p = rig.run("store-fault", sf_elf(rig), "--reset")
    assert p.returncode == 1 and "openocd failed" in p.stdout and "breakpoint set" in p.stdout
    sf = [cmds for cmds in rig.calls() if "wait_halt 30000" in cmds]
    assert len(sf) == 1 and not any(c.startswith("mww") for c in sf[0][:sf[0].index("wait_halt 30000")])


def make_full_elf(path, segs, syms):
    """make_elf's segments and make_sym_elf's symbols in one file."""
    make_elf(path, segs)
    d = bytearray(path.read_bytes())
    strtab, ents = b"\0", b"\0" * 16
    for name, value, size, typ in syms:
        ents += struct.pack("<IIIBBH", len(strtab), value, size, 0x10 | typ, 0, 0xFFF1)  # absolute
        strtab += name.encode() + b"\0"
    sym_off = len(d)
    str_off = sym_off + len(ents)
    sh_off = str_off + len(strtab)
    d += (ents + strtab + b"\0" * 40
          + struct.pack("<10I", 0, 2, 0, 0, sym_off, len(ents), 2, 1, 4, 16)
          + struct.pack("<10I", 0, 3, 0, 0, str_off, len(strtab), 0, 0, 1, 0))
    struct.pack_into("<I", d, 32, sh_off)
    struct.pack_into("<HH", d, 46, 40, 3)
    path.write_bytes(bytes(d))
    return path


# store-run-2: step 5's stores and app in one halted session
def test_flash_boot_test_from_file(rig):
    record_hash(rig)
    f = saved_stores(rig, pattern(9)[ST])
    elf = make_elf(rig.tmp / "a.elf", [(0x08020000, app_image(b"\1"))])
    old = rig.flash.read_bytes()
    p = rig.run("flash-boot-test", str(elf), "--from", str(f), "--write")
    assert p.returncode == 0, p.stdout
    assert ("flash-boot-test: stores (sectors 10-13) from sectors10-13.bin, then the image, written in "
            "one halted session and verified") in p.stdout, p.stdout
    dev = rig.flash.read_bytes()
    assert dev[ST] == pattern(9)[ST] and dev[0x20000:0x20100] == app_image(b"\1")
    assert dev[:0x20000] == old[:0x20000] and dev[14 * SEC:] == old[14 * SEC:]
    s = [c for c in rig.calls() if any("write_image" in x for x in c)]
    assert len(s) == 1, s
    w = [x.split()[-2] for x in s[0] if x.startswith("flash write_image")]
    assert w == ["0x08140000", "0x08020000"], w
    assert s[0][1] == "reset halt" and sum(x.startswith("reset") for x in s[0]) == 2 and s[0][-2] == "reset run", s[0]


# store-next-3: an image from before the settings moved to sectors 12-13 over the new store
OLD_LAY = (0x08140000, 0x08180000, 0x08140000, 0x081C0000)
NEW_LAY = (0x08180000, 0x081C0000, 0x08180000, 0x081C0000)


def laid_elf(rig, lay, name="a.elf"):
    return make_elf(rig.tmp / name, [(0x08020000, app_image(b"\1") + struct.pack("<4I", *lay))])


def put_store(rig, s12, s13):
    d = bytearray(rig.flash.read_bytes())
    d[12 * SEC:14 * SEC] = s12 + s13
    rig.flash.write_bytes(bytes(d))


def wrote(rig):
    return [c for s in rig.calls() for c in s if c.startswith("flash write_image")]


def test_image_store_reads_the_layout_table():
    r = load_run()
    pad = app_image(b"\1")
    assert r.image_store(pad) is None
    assert r.image_store(pad + struct.pack("<4I", *OLD_LAY)) == 0x08140000
    assert r.image_store(pad + struct.pack("<4I", *NEW_LAY)) == 0x08180000
    assert r.image_store(pad + b"\0" + struct.pack("<4I", *OLD_LAY)) is None          # not on a word
    for lay in ((0x08140000, 0x08160000, 0x08140000, 0x08180000), (0x08140000, 0x08180000, 0x08120000, 0x081C0000),
                (0x08140010, 0x08180000, 0x08140000, 0x081C0000), (0x08180000, 0x08180000, 0x08140000, 0x081C0000)):
        assert r.image_store(pad + struct.pack("<4I", *lay)) is None, lay
    assert r.image_store(struct.pack("<I", 0x081C0000)) is None


@pytest.mark.parametrize("s12,s13,named", [(CHS2, GOOD3, "12"), (GOOD3, CHS2, "13"), (CHS2, CHS2, "12 and 13"),
                                           (chs2_sec(9, (0,), layout=0x84), BLANK, "12")],
                         ids=["12", "13", "both", "later-layout"])
def test_older_image_over_the_new_store_needs_its_flag(rig, s12, s13, named):
    record_hash(rig)
    put_store(rig, s12, s13)
    before = rig.flash.read_bytes()
    elf = laid_elf(rig, OLD_LAY)
    p = rig.run("flash-boot-test", str(elf), "--write")
    assert p.returncode == 2 and "the radio holds the new store (sector %s)" % named in p.stdout, p.stdout
    assert "--allow-older-image" in p.stdout and "Nothing written" in p.stdout, p.stdout
    assert rig.flash.read_bytes() == before and not wrote(rig)
    p = rig.run("flash-boot-test", str(elf), "--allow-older-image", "--write")
    assert p.returncode == 0 and "older image: written over whatever store the radio has" in p.stdout, p.stdout
    got = rig.flash.read_bytes()
    assert got[0x20000:0x20100] == app_image(b"\1") and got[10 * SEC:] == before[10 * SEC:]


@pytest.mark.parametrize("lay,s12,s13", [(OLD_LAY, GOOD3, BLANK), (OLD_LAY, BLANK, BLANK), (OLD_LAY, torn(CHS2, 20), GOOD3),
                                         (NEW_LAY, CHS2, GOOD3), (None, CHS2, GOOD3)],
                         ids=["older-store", "blank", "torn-header", "newer-image", "no-table"])
def test_other_images_and_stores_need_no_flag(rig, lay, s12, s13):
    """An older image over an older store, a newer one over the new store, and one with no table."""
    record_hash(rig)
    put_store(rig, s12, s13)
    elf = laid_elf(rig, lay) if lay else make_elf(rig.tmp / "a.elf", [(0x08020000, app_image(b"\1"))])
    p = rig.run("flash-boot-test", str(elf), "--write")
    assert p.returncode == 0, p.stdout
    assert ("the radio has no new store" in p.stdout) == (lay == OLD_LAY), p.stdout


def test_older_image_stops_when_the_store_cannot_be_read(rig):
    record_hash(rig)
    put_store(rig, CHS2, GOOD3)
    rig.env["STANDIN_FAIL_AT"] = "dump_image"
    p = rig.run("flash-boot-test", str(laid_elf(rig, OLD_LAY)), "--write")
    assert p.returncode == 2 and "couldn't be read" in p.stdout and not wrote(rig), p.stdout


def test_older_image_with_its_own_stores_needs_no_flag(rig):
    """--from decides: the older stores go on with it; a file that holds the new store is refused before any call."""
    record_hash(rig)
    put_store(rig, CHS2, GOOD3)
    elf = laid_elf(rig, OLD_LAY)
    f = saved_stores(rig, pattern(9)[10 * SEC:12 * SEC] + GOOD3 + BLANK)
    p = rig.run("flash-boot-test", str(elf), "--from", str(f), "--write")
    assert p.returncode == 0 and rig.flash.read_bytes()[12 * SEC:13 * SEC] == GOOD3, p.stdout
    n = len(rig.calls())
    data = pattern(9)[10 * SEC:12 * SEC] + GOOD3 + CHS2
    f.write_bytes(data)
    (f.parent / (f.name + ".sha256")).write_text("%s  %s\n" % (hashlib.sha256(data).hexdigest(), f.name))
    p = rig.run("flash-boot-test", str(elf), "--from", str(f), "--write")
    assert p.returncode == 2 and "the --from file holds the new store (sector 13)" in p.stdout, p.stdout
    assert len(rig.calls()) == n
    p = rig.run("flash-boot-test", str(elf), "--from", str(f), "--allow-older-image", "--write")
    assert p.returncode == 0, p.stdout


# layout-11: an image past sector 9 over the settings pages of an older build
def big_elf(rig, sectors=9):
    return make_elf(rig.tmp / "big.elf", [(0x08020000, app_image(b"\1") + struct.pack("<4I", *NEW_LAY)),
                                          (0x08020000 + sectors * SEC - 64, bytes(range(96)))])


@pytest.mark.parametrize("page", [10, 11])
@pytest.mark.parametrize("s12,s13,ok", [(BLANK, BLANK, False), (GOOD3, BLANK, False), (torn(CHS2, 20), BLANK, False), (torn(CHS2, 40), BLANK, False), (CHS2[:32] + BLANK[32:], BLANK, False),
                                        (CHS2, GOOD3, True), (BLANK, CHS2, True)],
                         ids=["blank", "test13", "torn", "damaged-base", "header-only", "12", "13"])
def test_image_past_sector_9_never_over_settings_that_did_not_move(rig, page, s12, s13, ok):
    record_hash(rig)
    d = bytearray(rig.flash.read_bytes())
    d[10 * SEC:12 * SEC] = b"\xff" * (2 * SEC)
    mark = load_run().OLD_MARK
    assert mark[:12] == b"P171storrecv"
    d[page * SEC:page * SEC + 32] = mark
    rig.flash.write_bytes(bytes(d))
    put_store(rig, s12, s13)
    before = rig.flash.read_bytes()
    p = rig.run("flash-boot-test", str(big_elf(rig)), "--write")
    if ok:
        assert p.returncode == 0 and "no settings left to move" in p.stdout, p.stdout
        assert rig.flash.read_bytes()[12 * SEC:] == before[12 * SEC:]
    else:
        assert p.returncode == 2 and "the radio has settings in sectors 10-11 that never moved" in p.stdout, p.stdout
        assert rig.flash.read_bytes() == before and not wrote(rig)
        f = saved_stores(rig, before[10 * SEC:14 * SEC])
        p = rig.run("flash-boot-test", str(big_elf(rig)), "--from", str(f), "--write")
        assert p.returncode == 2 and "the --from file has settings in sectors 10-11" in p.stdout and not wrote(rig), p.stdout
        assert rig.run("flash-boot-test", str(big_elf(rig, 8)), "--write").returncode == 0       # ends in sector 9: goes on


def unmoved_radio(rig, backup_blank, page=10, store=BLANK):
    """The backup (its sectors 10-11 blank or not) recorded, then a radio with an older build's page in 10 and no new store."""
    bk = bytearray(pattern(0))
    if backup_blank:
        bk[10 * SEC:12 * SEC] = b"\xff" * (2 * SEC)
    rig.backup.write_bytes(bytes(bk))
    rig.flash.write_bytes(bytes(bk))
    assert rig.run("verify-app").returncode == 0
    d = bytearray(pattern(0x5A))
    d[10 * SEC:14 * SEC] = b"\xff" * (4 * SEC)
    d[page * SEC:page * SEC + 64] = load_run().OLD_MARK + b"settings and keys, the only copy"
    d[12 * SEC:13 * SEC] = store
    rig.flash.write_bytes(bytes(d))
    return bytes(d)


@pytest.mark.parametrize("blank", [True, False], ids=["backup-in-9", "backup-past-9"])
def test_restore_app_never_over_settings_that_did_not_move(rig, blank):
    was = unmoved_radio(rig, blank)
    p = rig.run("restore-app", "--write")
    assert p.returncode == 2 and "settings in sectors 10-11 that never moved" in p.stdout, p.stdout
    assert "save-store --span 10-13" in p.stdout and ("--keep-10-11" in p.stdout) == blank, p.stdout
    assert rig.flash.read_bytes() == was and not wrote(rig)
    f = saved_stores(rig, was[10 * SEC:11 * SEC] + torn(BLANK, 9) + 2 * BLANK)        # a copy of other sectors 10-11 is no copy
    p = rig.run("restore-app", "--write", "--store-dir", str(f.parent.parent))
    assert p.returncode == 2 and not wrote(rig), p.stdout
    data = was[10 * SEC:14 * SEC]
    f.write_bytes(data)
    p = rig.run("restore-app", "--write", "--store-dir", str(f.parent.parent))         # its .sha256 is the other copy's
    assert p.returncode == 2 and not wrote(rig), p.stdout
    (f.parent / (f.name + ".sha256")).write_text("%s  %s\n" % (hashlib.sha256(data).hexdigest(), f.name))
    p = rig.run("restore-app", "--write", "--store-dir", str(f.parent.parent))
    assert p.returncode == 0 and "saved in %s: going on" % f in p.stdout, p.stdout
    assert rig.flash.read_bytes()[SEC:12 * SEC] == rig.backup.read_bytes()[SEC:12 * SEC]


@pytest.mark.parametrize("page", [10, 11])
def test_plain_restore_app_leaves_the_page_of_a_radio_whose_settings_moved(rig, page):
    was = unmoved_radio(rig, True, page, CHS2)
    p = rig.run("restore-app", "--write")
    got, bk = rig.flash.read_bytes(), rig.backup.read_bytes()
    assert p.returncode == 0 and got[10 * SEC:] == was[10 * SEC:] and got[SEC:10 * SEC] == bk[SEC:10 * SEC], p.stdout
    assert "left as they are, sectors 1-9 written only" in p.stdout and "no settings left to move" not in p.stdout, p.stdout
    rig.env["STANDIN_FAIL_AT"] = "flash write_image"           # and one that fails names the restore that leaves it too
    p = rig.run("restore-app", "--write")
    assert p.returncode == 3 and "run restore-app --keep-10-11 --write" in p.stdout, p.stdout
    assert rig.flash.read_bytes()[10 * SEC:] == was[10 * SEC:]


def test_plain_restore_app_past_9_wants_a_copy_of_a_moved_radios_page(rig):
    was = unmoved_radio(rig, False, 10, CHS2)
    p = rig.run("restore-app", "--write")
    assert p.returncode == 2 and "of the day the settings moved" in p.stdout and "save-store --span 10-13" in p.stdout, p.stdout
    assert "never moved" not in p.stdout and rig.flash.read_bytes() == was and not wrote(rig)
    f = saved_stores(rig, was[10 * SEC:14 * SEC])
    p = rig.run("restore-app", "--write", "--store-dir", str(f.parent.parent))
    assert p.returncode == 0 and "saved in %s: going on" % f in p.stdout and "starts on default settings after this" in p.stdout, p.stdout
    assert rig.flash.read_bytes()[SEC:12 * SEC] == rig.backup.read_bytes()[SEC:12 * SEC]


def test_restore_app_keeps_10_and_11_when_told(rig):
    was = unmoved_radio(rig, True)
    p = rig.run("restore-app", "--keep-10-11", "--write")
    got = rig.flash.read_bytes()
    assert p.returncode == 0 and got[10 * SEC:] == was[10 * SEC:] and got[SEC:10 * SEC] == rig.backup.read_bytes()[SEC:10 * SEC], p.stdout
    p = rig.run("verify-app", "--keep-10-11")
    assert p.returncode == 2 and "only restore-app takes --keep-10-11" in p.stdout, p.stdout


@pytest.mark.parametrize("flag", [[], ["--keep-10-11"]], ids=["whole", "keep"])
@pytest.mark.parametrize("fail", ["flash write_image", "watchdog"])
def test_a_failed_restore_app_names_itself(rig, flag, fail):
    was = unmoved_radio(rig, True)
    if not flag:                       # nothing to keep: the whole restore goes on, and its first part fails
        rig.flash.write_bytes(was[:10 * SEC] + 2 * BLANK + was[12 * SEC:])
    if fail == "watchdog":
        rig.mem["words"][RSR] = 0x04000000
    else:
        rig.env["STANDIN_FAIL_AT"] = fail
    p = rig.run("restore-app", "--write", *flag)
    assert p.returncode == 3 and "run " + " ".join(["restore-app"] + flag + ["--write"]) in p.stdout, p.stdout


def test_restore_app_keep_refused_when_the_backup_goes_past_9(rig):
    was = unmoved_radio(rig, False)
    p = rig.run("restore-app", "--keep-10-11", "--write")
    assert p.returncode == 2 and "only part of it" in p.stdout and rig.flash.read_bytes() == was, p.stdout


def test_restore_app_stops_when_10_to_13_cannot_be_read(rig):
    was = unmoved_radio(rig, True)
    rig.env["STANDIN_FAIL_AT"] = "dump_image"
    p = rig.run("restore-app", "--write")
    assert p.returncode == 2 and "couldn't be read" in p.stdout and "--keep-10-11" in p.stdout, p.stdout
    assert rig.flash.read_bytes() == was and not wrote(rig)


def test_failed_flash_in_9_names_a_restore_that_leaves_10_and_11(rig):
    was = unmoved_radio(rig, True)
    rig.env["STANDIN_BAD_WRITE"] = "1"
    p = rig.run("flash-boot-test", str(big_elf(rig, 8)), "--write")
    assert p.returncode == 3 and "run restore-app --keep-10-11 --write" in p.stdout, p.stdout
    del rig.env["STANDIN_BAD_WRITE"]
    p = rig.run("restore-app", "--keep-10-11", "--write")
    assert p.returncode == 0 and rig.flash.read_bytes()[10 * SEC:] == was[10 * SEC:], p.stdout


@pytest.mark.parametrize("chunks,todo", [
    ([(0x08020000, 0x120000)], ["restore-app --keep-10-11 --write"]),                                      # 1-9
    ([(0x08020000, 0xE0000), (0x08100000, 0x40001)], ["restore-app --write"]),                             # 1-10
    ([(0x08140000, 0x80000), (0x08020000, 0xE0000)], ["restore-store --write", "restore-app --keep-10-11 --write"]),   # --from
    ([(0x08180000, 0x40000), (0x08020000, 0xE0000), (0x08100000, 0x40001)], ["restore-store --write", "restore-app --write"]),
    ([(0x08140000, 0x80000)], ["restore-store --write"])])
def test_restores_names_no_more_than_the_parts_reach(chunks, todo):
    run = load_run()
    parts = [(a, b"\0" * n, "", "") for a, n in chunks]
    bk = b"\0" * (10 * SEC) + b"\xff" * (2 * SEC) + b"\0" * (4 * SEC)
    assert run.restores(parts, bk)[1] == todo
    past = [t.replace("--keep-10-11 ", "") for t in todo]
    assert run.restores(parts, bk[:11 * SEC] + b"\0" + bk[11 * SEC + 1:])[1] == past and run.restores(parts)[1] == past


def test_image_into_the_store_refused(rig):
    record_hash(rig)
    elf = make_elf(rig.tmp / "far.elf", [(0x08020000, app_image(b"\1")), (0x08180000 - 32, bytes(33))])
    p = rig.run("flash-boot-test", str(elf), "--write")
    assert p.returncode == 2 and "reaches 0x08180000: an image ends in sector 11 at most" in p.stdout and rig.calls() == [], p.stdout


def test_image_past_sector_9_stops_when_the_sectors_cannot_be_read(rig):
    record_hash(rig)
    rig.env["STANDIN_FAIL_AT"] = "dump_image"
    p = rig.run("flash-boot-test", str(big_elf(rig)), "--write")
    assert p.returncode == 2 and "couldn't be read" in p.stdout and not wrote(rig), p.stdout


def test_image_past_sector_9_with_moved_stores_writes_12_and_13_from_the_file(rig):
    record_hash(rig)
    f = saved_stores(rig, pattern(9)[10 * SEC:12 * SEC] + CHS2 + BLANK)
    p = rig.run("flash-boot-test", str(big_elf(rig)), "--from", str(f), "--write")
    got = rig.flash.read_bytes()
    assert p.returncode == 0 and got[12 * SEC:14 * SEC] == CHS2 + BLANK and got[10 * SEC:10 * SEC + 32] == bytes(range(64, 96)), p.stdout


def test_older_image_flag_belongs_to_its_row_and_shows_dry(rig):
    p = rig.run("restore-app", "--allow-older-image", "--write")
    assert p.returncode == 2 and "only flash-boot-test takes --allow-older-image" in p.stdout and rig.calls() == [], p.stdout
    record_hash(rig)
    p = rig.run("flash-boot-test", str(laid_elf(rig, OLD_LAY)), "--dry-run")
    assert p.returncode == 0 and "refused if these find the new store: init; dump_image" in p.stdout, p.stdout


def test_flash_boot_test_from_file_refused_and_named(rig):
    record_hash(rig)
    elf = make_elf(rig.tmp / "a.elf", [(0x08020000, app_image(b"\1"))])
    f = saved_stores(rig, pattern(9)[10 * SEC:15 * SEC])        # 10-14: one sector long
    p = rig.run("flash-boot-test", str(elf), "--from", str(f), "--write")
    assert p.returncode == 2 and "would reach sector 14" in p.stdout and rig.calls() == [], p.stdout
    f.write_bytes(pattern(9)[ST])
    (rig.tmp / "stores" / "store-x" / "sectors10-13.bin.sha256").write_text(
        "%s  sectors10-13.bin\n" % hashlib.sha256(pattern(9)[ST]).hexdigest())
    rig.env["STANDIN_BAD_WRITE"] = "1"
    p = rig.run("flash-boot-test", str(elf), "--from", str(f), "--write")
    assert p.returncode != 0 and "run restore-store --from %s --write then restore-app --write" % f in p.stdout, p.stdout


def test_store_run_dry_run(rig):
    record_hash(rig)
    syms = [("pmr171_diag", 0x2400240C, 64, 1), ("Pmr171Chan_Init", SF_STOP | 1, 64, 2),
            ("Reset_Handler", SF_ENTRY | 1, 8, 2)]
    new = make_full_elf(rig.tmp / "new.elf", [(0x08020000, app_image(b"\1"))], syms)
    old = make_full_elf(rig.tmp / "old.elf", [(0x08020000, app_image(b"\2"))], syms)
    nm = rig.bindir / "arm-none-eabi-nm"           # diag's symbols, as the diag tests do
    nm.write_text("#!/bin/sh\necho '2400240c 00000040 B pmr171_diag'\n")
    nm.chmod(0o755)
    env = dict(os.environ, PATH="%s:%s" % (rig.bindir, os.environ["PATH"]),
               PMR171_SWD_PROC=str(rig.proc), STORE_DIR=str(rig.tmp / "stores"),
               SWD_ARGS="--runs-dir %s --backup %s" % (rig.runs, rig.backup))
    p = subprocess.run(["bash", str(HERE / "store-run.sh"), "--dry-run", str(new), str(old)],
                       env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL,
                       timeout=300)
    assert p.returncode == 0 and p.stdout.rstrip().endswith("store-run: all steps done"), p.stdout[-3000:]
    rows = [ln[3:].split()[0] for ln in p.stdout.splitlines()
            if ln.startswith("== ") and not ln.startswith("== step")]
    assert rows == ["verify-protected", "save-store", "diag", "flash-boot-test", "diag", "save-store",
                    "store-fault", "diag", "flash-boot-test", "diag", "verify-protected"], rows
    assert "row store-fault: " + "; ".join(SF_CMDS) in p.stdout
    addrs = [int(a, 16) for a in re.findall(r"flash write_image erase \{[^}]*\} (0x[0-9a-f]+)", p.stdout)]
    assert len(addrs) == 2 and all(a == 0x08020000 for a in addrs), addrs
    assert "(dry run: flash-boot-test OLD_ELF --from <step 1's sectors10-13.bin> --write; the app's part:)" in p.stdout
    assert "(dry run: storedump compare <step 1's sectors10-13.bin> <step 3's>)" in p.stdout
    assert rig.calls() == [] and not (rig.tmp / "stores").exists()


def test_store_run_refuses_a_store_dir_in_the_repository(rig):
    elf = make_elf(rig.tmp / "a.elf", [(0x08020000, b"\1" * 256)])
    p = subprocess.run(["bash", str(HERE / "store-run.sh"), "--dry-run", str(elf), str(elf)],
                       env=dict(os.environ, STORE_DIR=str(HERE)), capture_output=True, text=True,
                       stdin=subprocess.DEVNULL, timeout=60)
    assert p.returncode == 2 and "is in the repository: refused" in p.stdout, p.stdout


# tx-rows: run.py tx-row N, one call per TX radio row; the stand-in openocd, a stand-in gdb, never a key-up
TXL, EXPS = 0x24000804, 0x24003000
STEPS_INFO, STEPS_LEVELS = 0x080C5680, 0x080C1FCC   # runner-30: as in the sitting-22dec image
LOWP, PWRW = 0x2400B001, 0x2400B010                 # tuner-floor: pmr171_low_power, pmr171_pwr_w
TXF = {"ts.power_level": (0x2400940C, 1), "ts.txrx_mode": (0x2400938A, 1), "df.tune_new": (0x2400BD38, 4),
       "ts.dmod_mode": (0x24009394, 1), "ts.cw_sidetone_freq": (0x240093A0, 2), "ts.vfo_mem_mode": (0x24009390, 1),
       "ts.tune_power_level": (0x2400940D, 1)}
FAKE_GDB = r'''import json, os, sys
f = json.loads(os.environ.get("STANDIN_GDB", "{}"))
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
'''


def tx_rig(rig, step=5, hz=7165000, mode=5, txrx=0, pitch=600, count=(0, 0, 1, 1, 1, 1, 1, 1),
           flags=(0, 0, 1, 1, 0, 0, 0, 0), ms=3010, exp2=0x1848, fields=TXF, syms=True, split=0, tune=None, txl3=None, curve=None, scale=100, txl4=None,
           top=30, low=None, watts=None):
    """A diag image with pmr171_txlast and pmr171_expanders; the key-up's words change across sessions."""
    nm = "2400219c 00000040 B pmr171_diag"
    if syms:
        nm += "\n%08x %08x D pmr171_txlast\n%08x 0000001c B pmr171_expanders\n240030be 00000001 B " \
              "pmr171_eepromcal_result" % (TXL, 0x58 if txl4 else 0x50 if txl3 else 0x3c, EXPS)
    if top is not None:   # runner-30: the image's top step, pmr171_step_levelsInfo's count; None: an image without it
        nm += "\n%08x 00000008 T pmr171_step_levelsInfo.lto_priv.0\n%08x %08x T pmr171_step_levels.lto_priv.0" % (
            STEPS_INFO, STEPS_LEVELS, 8 * top)
    if low is not None:   # tuner-floor's row, 0 or 1
        nm += "\n%08x 00000001 B pmr171_low_power" % LOWP
        rig.mem["bytes"]["0x%08x" % LOWP] = low
    if watts is not None:
        nm += "\n%08x 00000002 B pmr171_pwr_w" % PWRW
        rig.mem["bytes"].update({"0x%08x" % (PWRW + i): watts >> 8 * i & 0xFF for i in range(2)})
    elf = diag_rig(rig, nm)
    if top is not None:
        make_elf(rig.tmp / "rx.elf", [(0x08020000, b"\x01" * 100), (STEPS_INFO, struct.pack("<II", STEPS_LEVELS, top))])
    kt = top or 25
    diag_mem(rig)
    g = rig.bindir / "arm-none-eabi-gdb"
    g.write_text("#!/bin/sh\nexec %s -I -c %s \"$@\"\n" % (shlex.quote(sys.executable), shlex.quote(FAKE_GDB)))
    g.chmod(0o755)
    if curve is not None:          # meter-fit-4: the live curve and the meter scale
        fields = dict(fields, **{"pmr171_meter_curve_live[%d]" % i: (CURVE_AT + 4 * i, 4) for i in range(3)})
        fields["pmr171_meter_scale"] = (CURVE_AT + 12, 2)
    rig.env.update(STANDIN_GDB=json.dumps({k: list(v) for k, v in fields.items()}),
                   STANDIN_GDB_LOG=str(rig.tmp / "gdb.log"), PMR171_TXROW_POLL_S="0")
    b = rig.mem["bytes"]
    b.update({"0x%08x" % TXF["ts.power_level"][0]: kt - step, "0x%08x" % TXF["ts.txrx_mode"][0]: txrx,
              "0x%08x" % TXF["ts.dmod_mode"][0]: mode, "0x240030be": 1,
              "0x%08x" % TXF["ts.vfo_mem_mode"][0]: split, "0x%08x" % TXF["ts.tune_power_level"][0]: kt if tune is None else tune})
    b.update({"0x%08x" % (TXF["df.tune_new"][0] + i): hz >> 8 * i & 0xFF for i in range(4)})
    b.update({"0x%08x" % (TXF["ts.cw_sidetone_freq"][0] + i): pitch >> 8 * i & 0xFF for i in range(2)})
    w = [0x54584C32, 0, 7165000, ms, 5000, 100, 110, step, 1000, 1000, 100 | 5000 << 16, 0, 31, 0, 0]   # TXL2, 15 words; 0.1 W uncorrected, a low step's
    if txl3:
        w = [0x54584C33] + w[1:] + list(txl3)                                                    # TXL3, 20 words
    if txl4:
        w = [0x54584C34] + w[1:] + list(txl4)                                    # pa-record-2: TXL4, 22 words (txl3 too)
    if curve is not None:
        w[4], w[10] = 100, 100 | scale << 16   # fix-364b: a curve image's record isn't scaled (meters.c): 0.1 W is 0.1 W
        raw = struct.pack("<3fH", *curve, scale)
        b.update({"0x%08x" % (CURVE_AT + i): raw[i] for i in range(len(raw))})
    rig.mem["words"].update({"0x%08x" % (TXL + 4 * i): v for i, v in enumerate(w)})
    rig.mem["persist"] = {"0x%08x" % (TXL + 4): list(count), "0x%08x" % (TXL + 44): list(flags)}
    e = [1, 0x00080000, exp2, 0, 0, 0x0101, 0]
    rig.mem["words"].update({"0x%08x" % (EXPS + 4 * i): v for i, v in enumerate(e)})
    p = rig.memf.with_name(rig.memf.name + ".persist")
    if p.exists():
        p.unlink()
    return elf


CURVE_AT = 0x24010000
# meter-fit-4: aramder's 7.200 MHz USB step 25 key-up (#198): counts at rest, first, steady, now; his meter 18.46 W
TXL3_RAW = [62 | 60 << 16, 1900 | 58 << 16, 1933 | 58 << 16, 10 << 8 | 20 << 16 | 25, 1933 | 58 << 16]


def test_tx_row_curve_txl4(rig):
    """pa-record-2: a TXL4 image's record reads as TXL3's: the curve's watts from the steady count."""
    elf = tx_rig(rig, step=5, txl3=TXL3_RAW, txl4=[1380 | 1320 << 16, 1310 | 12 << 16], curve=(62.0, 0.343, 0.002125))
    p = tx_run(rig, "5", elf)
    assert p.returncode == 0, p.stdout
    assert "curve forward 18.65 W from the steady count 1933, shown 18.65 W at meter scale 100" in p.stdout, p.stdout


def test_tx_row_curve_scale_advice(rig):
    """meter-fit-4: with the live curve the advice is the curve's trim from the steady count (about 100 %, not
    1300 %); an image without it keeps the advice against the stock's watts, with a line saying so."""
    for curve, want in (((62.0, 0.343, 0.002125), "ratio owner / curve forward: 0.990"),
                        (None, "ratio owner / peak forward: 3.692")):
        shutil.rmtree(rig.tmp / "rows", ignore_errors=True)
        for n, step in ((5, 5), (6, 10), (7, 15), (8, 25)):
            elf = tx_rig(rig, step=step, txl3=TXL3_RAW, curve=curve)
            p = tx_run(rig, str(n), elf)
            assert p.returncode == 0, p.stdout
            if curve:
                assert "curve forward 18.65 W from the steady count 1933, shown 18.65 W at meter scale 100" in p.stdout, p.stdout
            else:
                assert "no pmr171_meter_curve_live in this image" in p.stdout, p.stdout
            path, _ = tx_file(p)
            q = tx_run(rig, str(n), "--owner-watts", "18.46", "--row-file", path)
            assert q.returncode == 0 and want in q.stdout, q.stdout
        if curve:
            assert "ratios owner / curve rows 5-8: 0.990, 0.990, 0.990, 0.990, mean 0.990" in q.stdout, q.stdout
            assert "scale (the curve's trim: the mean x 100, to the nearest 10): 100" in q.stdout, q.stdout
        else:
            assert "no curve figure in the row: the ratio is against the stock's watts" in q.stdout, q.stdout
            assert "scale (the plan's mean x 100, to the nearest 10): 370" in q.stdout, q.stdout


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
    for line in ("power step read back: 5 (ts.power_level = 25)", "dial 7165000 Hz (40 m)",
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
    ("18", dict(step=1), ("--key-by", "coordinator"), "the coordinator keys only at step 1 and with the owner's OK"),
    ("2", dict(step=1), (), "row 2 reads at --swd-khz 1000"),
    ("20", dict(), (), "row 20 is not served over SWD"),
    ("5", dict(syms=False), (), "has no pmr171_txlast: an image before tx-meter"),
    ("5", dict(fields={}), (), "the power step could not be read"),
    ("5", dict(split=0x80), (), "split is on (ts.vfo_mem_mode = 0x80): the row keys on the dial"),
    ("5", dict(fields={k: v for k, v in TXF.items() if k != "ts.vfo_mem_mode"}), (), "split could not be read"),
    ("16", dict(step=25, top=25, tune=24), (), "power step 1, the row needs step 25"),
    ("16", dict(step=25, tune=29), (), "power step 1, the row needs step 25"),
    ("5", dict(step=4, top=25), (), "power step 4, the row needs step 5: set it first"),
    ("5", dict(top=None), (), "the image's top power step could not be read (no single pmr171_step_levelsInfo"),
    ("5", dict(), ("--steps-top", "25"), "--steps-top 25, but the image gives 30"),
    ("5", dict(low=0), (), "the Low power row is off: a step under the tuner's lowest drives at the tuner's lowest; set LINK_PORT"),
    ("5", dict(low=1, watts=40), (), "the power is set to 4.0 W, not as a step"),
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
    rig.env["OPENPMR_TEST_ADB"] = str(adb)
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


def test_tx_row_exp0_bit3_keyed(rig):
    elf = tx_rig(rig, step=25, mode=2, hz=7030000)
    rig.mem["words"]["0x%08x" % (EXPS + 4)] = 0x00080008
    p = tx_run(rig, "13", elf)
    assert "keyed exp 0 0x0008: bit 3 1 (the row needs 0: no)" in p.stdout, p.stdout


def test_tx_row_owner_watts_and_ratios(rig):
    rows = rig.tmp / "rows"
    for n, step in ((5, 5), (6, 10), (7, 15), (8, 25)):
        elf = tx_rig(rig, step=step)
        p = tx_run(rig, str(n), elf)
        assert p.returncode == 0, p.stdout
        path, _ = tx_file(p)
        q = tx_run(rig, str(n), "--owner-watts", "115", "--row-file", path)
        assert q.returncode == 0 and "ratio owner / peak forward: 23.000" in q.stdout, q.stdout
    assert "ratios rows 5-8: 23.000, 23.000, 23.000, 23.000, mean 23.000, all within 10 %" in q.stdout, q.stdout
    assert "scale (the plan's mean x 100, to the nearest 10): 2300" in q.stdout, q.stdout
    elf = tx_rig(rig, step=25)
    path, _ = tx_file(tx_run(rig, "9", elf))
    q = tx_run(rig, "9", "--owner-watts", "5.4", "--row-file", path)
    assert "check: ours 5.00 W within 10 % of the owner's: yes (7.4 %)" in q.stdout, q.stdout
    q = tx_run(rig, "8", "--owner-watts", "5", "--row-file", path)
    assert q.returncode == 2 and "is not a file of row 8" in q.stdout, q.stdout
    assert len(list(rows.glob("row-*.txt"))) == 5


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
    rig.mem["persist"]["0x%08x" % TXF["ts.power_level"][0]] = [25, 29]
    p = tx_run(rig, "5", elf)
    assert p.returncode == 3, p.stdout
    assert "keyed at step 1 (ts.power_level = 29), the row's is 5: unkey now" in p.stdout, p.stdout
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
    elf = tx_rig(rig, step=1, tune=5)
    rig.mem["words"]["0x%08x" % (TXL + 28)] = 25
    p = tx_run(rig, "16", elf)
    assert p.returncode == 0 and "power step read back: 25 (ts.tune_power_level = 5)" in p.stdout, p.stdout
    elf = tx_rig(rig, step=25)
    p = tx_run(rig, "16", elf)
    assert p.returncode == 0 and "power step read back: 25 (ts.power_level = 5)" in p.stdout, p.stdout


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
    assert p.returncode == 0 and "sectors 1-11 match the backup" in p.stdout, p.stdout


# tune-compare (tuner-gap J2): run.py tune-compare, the stock's search against ours; stand-in openocd and gdb
TCF = {"pmr171_tuner_search": (0x24000100, 1), "tn.state": (0x24000104, 1), "tn.reads": (0x24000108, 2),
       "tn.result": (0x2400010C, 1), "tn.relays": (0x24000110, 4), "last_swr": (0x24000114, 2),
       "ts.txrx_mode": (0x24000118, 1), "df.tune_new": (0x2400011C, 4), "ts.power_level": (0x24000120, 1),
       "tn.best_swr": (0x24000124, 2), "tn.byp_swr": (0x24000128, 2), "tn.cfg.search": (0x2400012C, 1),
       "pmr171_autosave[0]": (0x24000130, 4)}
TC_NM = "24000100 00000001 D pmr171_tuner_search\n24056680 00000018 r grp.lto_priv.0"


def tc_rig(rig, nm=TC_NM, state=(0, 0, 2, 1, 1, 2, 1), search=(0, 0, 0, 0, 1, 1, 0), txrx=0, hz=7100000, result=1,
           cfg=(0, 1, 0)):
    elf = diag_rig(rig, nm)
    g = rig.bindir / "arm-none-eabi-gdb"
    g.write_text("#!/bin/sh\nexec %s -I -c %s \"$@\"\n" % (shlex.quote(sys.executable), shlex.quote(FAKE_GDB)))
    g.chmod(0o755)
    rig.env.update(STANDIN_GDB=json.dumps({k: list(v) for k, v in TCF.items()}),
                   STANDIN_GDB_LOG=str(rig.tmp / "gdb.log"), PMR171_TXROW_POLL_S="0")
    b = rig.mem["bytes"]
    for k, v in (("tn.reads", 44), ("tn.result", result), ("tn.relays", 0x0F05), ("last_swr", 135),
                 ("ts.txrx_mode", txrx), ("df.tune_new", hz), ("ts.power_level", 24),
                 ("tn.best_swr", 130), ("tn.byp_swr", 300), ("pmr171_autosave[0]", 7)):
        b.update({"0x%08x" % (TCF[k][0] + i): v >> 8 * i & 0xFF for i in range(TCF[k][1])})
    rig.mem["persist"] = {"0x%08x" % TCF["tn.state"][0]: list(state), "0x%08x" % TCF["pmr171_tuner_search"][0]: list(search),
                          "0x%08x" % TCF["tn.cfg.search"][0]: list(cfg)}
    p = rig.memf.with_name(rig.memf.name + ".persist")
    if p.exists():
        p.unlink()
    return elf


def tc_run(rig, elf, *a, ok=True):
    args = list(a) + (["--owner-watching", "--write", "--antenna", "40 m ATU"] if ok else [])
    return rig.run("tune-compare", elf, *args, "--rows-dir", str(rig.tmp / "rows"), "--wait", "5")


def tc_writes(rig):
    return [c for call in rig.calls() for c in call if c.startswith(("mw", "halt", "reset", "flash", "load"))]


def test_tune_compare_runs_both_searches_and_puts_the_byte_back(rig):
    p = tc_run(rig, tc_rig(rig))
    assert p.returncode == 0, p.stdout
    for part in ("search byte 0 (stock)", "search: stock", "search: long", "readings 44", "match SWR 1.30 (tn.best_swr)",
                 "bypass SWR 3.00 (tn.byp_swr)", "last reading 1.35 (last_swr)", "no save during the row",
                 "result matched (1)", "relay bits 0x00000f05", "the search byte put back to 0 (it read 1 before)",
                 "tune-compare --owner-swr-stock X", "tune-compare --owner-swr-long X"):
        assert part in p.stdout, (part, p.stdout)
    assert tc_writes(rig) == ["mwb 0x24000100 0x00", "mwb 0x24000100 0x01", "mwb 0x24000100 0x00"]
    path = [l for l in p.stdout.splitlines() if l.startswith("row file: ")][-1][10:]
    q = rig.run("tune-compare", "--owner-swr-stock", "1.4", "--owner-swr-long", "1.3", "--row-file", path)
    assert q.returncode == 0, q.stdout
    assert "stock: the owner's meter SWR 1.40" in open(path).read()


@pytest.mark.parametrize("kw,extra,why", [
    (dict(), dict(ok=False), "every key-up needs the owner there"),
    (dict(nm="24000100 00000001 D pmr171_tuner_search"), {}, "does not drive the tuner relays"),
    (dict(nm="24000100 00000001 D pmr171_tuner_search\n24056680 00000010 r grp"), {}, "does not drive the tuner relays"),
    (dict(txrx=1), {}, "the radio is not in receive"),
    (dict(hz=10125000), {}, "dial 10125000 Hz is outside the bands"),
    (dict(state=(2,)), {}, "a tune is running"),
    (dict(search=(5,)), {}, "reads 5: is the running image the ELF's?"),
])
def test_tune_compare_refuses_before_any_write(rig, kw, extra, why):
    p = tc_run(rig, tc_rig(rig, **kw), *(["--owner-watching", "--antenna", "x"] if extra.get("ok") is False else []),
               **{k: v for k, v in extra.items() if k != "ok"}) if extra.get("ok") is not False else \
        rig.run("tune-compare", tc_rig(rig, **kw), "--write", "--antenna", "x", "--rows-dir", str(rig.tmp / "rows"))
    assert p.returncode == 2 and why in p.stdout, p.stdout
    assert tc_writes(rig) == []


def test_tune_compare_needs_write_and_dry_run_writes_nothing(rig):
    elf = tc_rig(rig)
    p = rig.run("tune-compare", elf, "--owner-watching", "--antenna", "x", "--rows-dir", str(rig.tmp / "rows"))
    assert p.returncode == 2 and "it needs --write" in p.stdout, p.stdout
    p = rig.run("tune-compare", elf, "--owner-watching", "--dry-run", "--rows-dir", str(rig.tmp / "rows"))
    assert p.returncode == 0 and "relays on" in p.stdout and "search 0x24000100/1" in p.stdout, p.stdout
    assert rig.calls() == [] and tc_writes(rig) == []


def test_tune_compare_no_tune_started_still_puts_the_byte_back(rig):
    p = tc_run(rig, tc_rig(rig, state=(0,), search=(0, 0, 0, 0, 0, 0, 0), cfg=(0,)))
    assert p.returncode == 3, p.stdout
    assert "stock: no tune started in 5 s" in p.stdout and "put back to 0" in p.stdout, p.stdout
    assert tc_writes(rig) == ["mwb 0x24000100 0x00", "mwb 0x24000100 0x00"]


# relay-start: the normal image's tuner relay start-up and rly.failed, read only
RSTART_NM = ["24001000 00000020 B pmr171_expanders", "24001020 00000028 b rly.lto_priv.0"]
RSTART_RD = ["mdw 0x24001000 8", "mdw 0x24001020 10"]


def rstart_rig(rig, lines=RSTART_NM, started=0xFF, rset=1, failed=0, tries=0):
    nm = rig.bindir / "arm-none-eabi-nm"
    nm.write_text("#!/bin/sh\necho '08020000 T Reset_Handler'\n" + "".join("echo %s\n" % shlex.quote(x) for x in lines))
    nm.chmod(0o755)
    exps = [0x24000100, 0, 0, 0x4400 << 16, 0x0803 << 16 | 0x5ABF, started, 0, rset]   # expander_t, 32 bytes
    rly = [0x0000B, 0x0000B, 0xFFFFF, 0, 40, 0, 0xFFFF, 0x0000B, tries | failed << 8, 0x08040000]   # tun_rly_t, 40 bytes
    rig.mem["words"].update({"0x%08x" % (0x24001000 + 4 * i): v for i, v in enumerate(exps)})
    rig.mem["words"].update({"0x%08x" % (0x24001020 + 4 * i): v for i, v in enumerate(rly)})
    return str(make_elf(rig.tmp / "rx.elf", [(0x08020000, b"\x01" * 100)]))


def test_relay_start_reads_only_and_passes(rig):
    elf = rstart_rig(rig)
    p = rig.run("relay-start", elf)
    assert p.returncode == 0, p.stdout
    assert rig.calls()[1] == ["init"] + RSTART_RD + ["sleep 1000"] + RSTART_RD + ["shutdown"]
    for line in ("relay-start: expanders started 0xff, relays_set 1",
                 "relays: known 0x000fffff, rly.tries 0, rly.failed 0 (TUN_RLY_OK)",
                 "the relay start-up ran to its end and rly.failed is clear: as expected"):
        assert line in p.stdout, (line, p.stdout)


def test_relay_start_not_finished_fails(rig):
    for started, rset in ((0xFF, 0), (0x9F, 1)):                 # no whole sequence; rows 5 and 6 not started
        elf = rstart_rig(rig, started=started, rset=rset)
        p = rig.run("relay-start", elf)
        assert p.returncode == 3, p.stdout
        assert "the relay start-up did not run to its end (relays_set %d" % rset in p.stdout, p.stdout
        assert "as expected" not in p.stdout, p.stdout


def test_relay_start_failed_set_fails(rig):
    elf = rstart_rig(rig, failed=2, tries=3)
    p = rig.run("relay-start", elf)
    assert p.returncode == 3, p.stdout
    assert "rly.tries 3, rly.failed 2" in p.stdout, p.stdout
    assert "rly.failed is 2 (TUN_RLY_DEAD, stopped for good): the planner gave up" in p.stdout, p.stdout
    assert "did not run to its end" not in p.stdout, p.stdout


def test_relay_start_symbol_missing_or_old_refused(rig):
    assert "relay-start needs an ELF file" in rig.run("relay-start").stdout
    for lines, want in (([RSTART_NM[0]], "no rly symbol"),
                        ([RSTART_NM[1]], "no pmr171_expanders symbol"),
                        (["24001000 0000001c B pmr171_expanders", RSTART_NM[1]],
                         "pmr171_expanders is 28 bytes in"),
                        (RSTART_NM + ["24001100 00000028 b rly.lto_priv.1"], "lists rly 2 times")):
        elf = rstart_rig(rig, lines=lines)
        n = len(rig.calls())
        p = rig.run("relay-start", elf)
        assert p.returncode == 2 and want in p.stdout, (want, p.stdout)
        assert len(rig.calls()) <= n + 1 and "mdw" not in str(rig.calls()[n + 1:]), rig.calls()[n:]


def test_screen_hold_found_by_symbol_or_the_halts_as_before(tmp_path):
    run = load_run()
    assert run.screen_hold(None, "pmr171_scrhold")[0] is None
    if not shutil.which("arm-none-eabi-nm"):
        pytest.skip("arm-none-eabi-nm not on PATH")
    real, run.nm_symbol = run.nm_symbol, lambda elf, sym: (0x2001F000, 32, 0)   # the image's nm, as the firmware links it
    addr, line = run.screen_hold("fw.elf", "pmr171_scrhold")
    run.nm_symbol = real
    assert addr == 0x2001F000 and "0x2001f000" in line
    old = make_sym_elf(tmp_path / "old.elf", [("uwTick", 0x20000100, 4, 1)])
    addr, line = run.screen_hold(str(old), "pmr171_scrhold")
    assert addr is None and "has no pmr171_scrhold" in line



def test_screen_needs_the_tx_state_to_halt(tmp_path):
    # fix-342-6: every halt reads the TX state first, so a read with no TX_SYM is refused
    run = load_run()
    with pytest.raises(run.Refused, match="reads the TX state .* first: name the running image's ELF"):
        run.screen_tx(None, "pmr171_txlast")
    if not shutil.which("arm-none-eabi-nm"):
        pytest.skip("arm-none-eabi-nm not on PATH")
    real, run.nm_symbol = run.nm_symbol, lambda elf, sym: (0x24001000, 80, 0)
    try:
        assert run.screen_tx("fw.elf", "pmr171_txlast") == 0x24001000
    finally:
        run.nm_symbol = real
    old = make_sym_elf(tmp_path / "old.elf", [("uwTick", 0x20000100, 4, 1)])
    with pytest.raises(run.Refused, match="has no pmr171_txlast"):
        run.screen_tx(str(old), "pmr171_txlast")


def test_screen_hold_only_in_the_image_the_elf_names():
    run = load_run()
    img = bytearray(range(256)) * 2   # 512 bytes: the first and the last 16 words are read, and the date-times
    img[201:221], img[301:323] = b"Dec 22 2026 23:41:07", b"Dec 22 2026 - 23:41:09"
    img = bytes(img)

    class Bus:
        def __init__(self, flash):
            self.flash, self.reads = flash, []

        def exec(self, ops):
            self.reads += [op[1] for op in ops]
            assert all(op[0] == "r" for op in ops)   # nothing written
            return [struct.unpack_from("<I", self.flash, op[1] - run.APP_LO)[0] for op in ops]

    sc = run.load_screen()
    real, run.elf_image = run.elf_image, lambda elf: (run.APP_LO, img, [])
    try:
        bus = Bus(img)
        assert run.image_differs(bus, sc, "fw.elf") is None
        assert len(bus.reads) == 32 + 6 + 6 and run.APP_LO in bus.reads and run.APP_LO + 508 in bus.reads
        other = img[:500] + b"\x00" * 12   # another build: its end differs
        why = run.image_differs(Bus(other), sc, "fw.elf")
        assert why and "differs from fw.elf at 0x%08x" % (run.APP_LO + 500) in why
        for at, was in ((220, b"7"), (322, b"9")):   # the same ends, built at another second (review-342-4 medium 2)
            assert img[at:at + 1] == was
            why = run.image_differs(Bus(img[:at] + b"8" + img[at + 1:]), sc, "fw.elf")
            assert why and "build date-time" in why, why
        img = img[:201] + bytes(20) + img[221:301] + bytes(22) + img[323:]
        assert "no build date-time" in run.image_differs(Bus(img), sc, "fw.elf")
    finally:
        run.elf_image = real

    def refuse(elf):
        raise run.Refused("not an ELF")
    run.elf_image = refuse
    try:
        assert "can't check" in run.image_differs(Bus(img), sc, "x.elf")
    finally:
        run.elf_image = real

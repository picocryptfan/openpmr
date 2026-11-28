"""Tests for tools/swd/run.py against the stand-in openocd: no probe, no device."""

import hashlib
import json
import os
import shlex
import struct
import subprocess
import sys
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
RUN = HERE / "run.py"
STANDIN = HERE / "standin_openocd.py"
FB, S = 0x08000000, 0x20000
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

    def run(self, *args):
        self.memf.write_text(json.dumps(self.mem))
        env = dict(os.environ, PATH="%s:%s" % (self.bindir, os.environ["PATH"]),
                   PMR171_SWD_PROC=str(self.proc), STANDIN_LOG=str(self.log),
                   STANDIN_MEM=str(self.memf), STANDIN_FLASH=str(self.flash), **self.env)
        p = subprocess.run([sys.executable, "-I", str(RUN), *args, "--runs-dir",
                            str(self.runs), "--backup", str(self.backup)],
                           env=env, capture_output=True, text=True,
                           stdin=subprocess.DEVNULL, timeout=120)
        assert len(p.stdout.splitlines()) <= 20, p.stdout
        return p

    def calls(self):
        if not self.log.exists():
            return []
        out = []
        for line in self.log.read_text().splitlines():
            argv = json.loads(line)
            out.append([argv[i + 1] for i in range(len(argv) - 1)
                        if argv[i] == "-c" and not argv[i + 1].endswith("_port disabled")])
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
             ("heartbeat", []), ("verify-app", [])]


# Command lists

def test_dry_run_read_rows(rig):
    want = {
        "probe": ["(guards only)"],
        "gpio": (["init", "mdw 0x580244e0", "mdw 0x58000088"]
                 + ["mdw 0x%08x 10" % (0x58020000 + 0x400 * i) for i in range(11)]
                 + ["shutdown"]),
        "stock-ram": ["init", "mdw 0x24000b20 8", "mdw 0x24000ca4 48", "mdw 0x40003800 4",
                      "mdb 0x2405d96f 1", "mdb 0x2405d942 1", "mdb 0x2405d95d 1",
                      "mdb 0x2405e1ec 1", "mdb 0x24016f8c 1", "shutdown"],
        "eeprom-cache": ["init", "mdb 0x2405d5ee 1",
                         "dump_image {<tmp>/eeprom-cache-1.bin} 0x2405d994 0x49a",
                         "dump_image {<tmp>/eeprom-cache-2.bin} 0x2405d994 0x49a",
                         "mdb 0x2405d5ee 1", "shutdown"],
        "heartbeat": ["init", "mdw 0x20000000 10", "sleep 1000", "mdw 0x20000000 10",
                      "shutdown"],
        "verify-app": ["init", "dump_image {<tmp>/app-readback.bin} 0x08020000 0x120000",
                       "shutdown"],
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
        "flash write_image erase {<tmp>/write-0.bin} 0x08020000 bin",
        "verify_image {<tmp>/write-0.bin} 0x08020000 bin",
        "flash write_image erase {<tmp>/write-1.bin} 0x08100000 bin",
        "verify_image {<tmp>/write-1.bin} 0x08100000 bin",
        "dump_image {<tmp>/readback-0.bin} 0x08020000 0xe0000",
        "dump_image {<tmp>/readback-1.bin} 0x08100000 0x40000",
        "reset run", "shutdown"]
    elf = make_elf(rig.tmp / "boot.elf", [(0x08020000, b"\x01" * 10836), (0x20000000, 40)])
    p = rig.run("flash-boot-test", str(elf), "--dry-run")
    assert p.returncode == 0, p.stdout
    assert dry(p, "row flash-boot-test: ") == [
        "init", "reset halt",
        "flash write_image erase {<tmp>/write-0.bin} 0x08020000 bin",
        "verify_image {<tmp>/write-0.bin} 0x08020000 bin",
        "dump_image {<tmp>/readback-0.bin} 0x08020000 0x2a54",
        "reset run", "shutdown"]
    assert rig.calls() == []


def test_read_rows_never_halt_or_write(rig):
    rig.flash.write_bytes(pattern(0))
    rig.mem["bytes"]["0x2405d5ee"] = 0xAA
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
    cmds = rig.calls()[1]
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
    writes = [c for c in rig.calls()[1] if c.startswith("flash write_image")]
    assert len(writes) == 1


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
                             "0x58020414": 0x1202, "0x58020410": 0x1003})
    p = rig.run("gpio", "--label", "tx")
    assert p.returncode == 0, p.stdout
    assert "PB fffffff7 00000000 00000000 1202 1003" in p.stdout
    assert "PJ 00000000 00000000 00000000 0000 0000 (clock off)" in p.stdout
    rec = [n for n in rig.records() if n.endswith("-gpio-tx.txt")]
    assert len(rec) == 1
    text = (rig.runs / rec[0]).read_text()
    assert "PB1: out af0 odr 1 idr 1" in text and "PB12: analog af0 odr 1 idr 1" in text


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
    assert "only flash-boot-test takes a file" in rig.run("probe", "x.elf").stdout
    assert "needs an ELF file" in rig.run("flash-boot-test", "--write").stdout


# eeprom-cache

STORE = "0x2405d5ee"


def cache_bytes(rig, seed):
    for i in range(0x49A):
        rig.mem["bytes"]["0x%08x" % (0x2405D994 + i)] = (seed + 7 * i) & 0xFF


def test_eeprom_cache_saved(rig):
    rig.mem["bytes"][STORE] = 0xAA
    cache_bytes(rig, 0x3C)
    want = bytes((0x3C + 7 * i) & 0xFF for i in range(0x49A))
    p = rig.run("eeprom-cache")
    assert p.returncode == 0, p.stdout
    h = hashlib.sha256(want).hexdigest()
    assert "store byte (0x2405d5ee): aa before, aa after" in p.stdout
    assert "eeprom-cache: 1178 bytes from 0x2405d994, sha256 %s" % h in p.stdout
    bins = list(rig.runs.glob("*-eeprom-cache.bin"))
    assert len(bins) == 1 and bins[0].read_bytes() == want
    assert oct(bins[0].stat().st_mode & 0o777) == "0o600"
    # the values stay in the binary: neither the summary nor the record shows them
    rec = (rig.runs / rig.records()[0]).read_text()
    for text in (p.stdout, rec):
        assert want[:8].hex() not in text.replace(" ", "")
    for cmds in rig.calls():
        for c in cmds:
            assert not any(f in c.split(" {")[0] for f in FORBIDDEN), c


@pytest.mark.parametrize("store,line,code", [
    (0x00, "refused: the store byte isn't 0xaa", 2),
    (0xFF, "refused: the store byte isn't 0xaa", 2),
    ([0xAA, 0x00], "refused: the store byte isn't 0xaa", 2),
])
def test_eeprom_cache_refused_on_store_byte(rig, store, line, code):
    rig.mem["bytes"][STORE] = store
    cache_bytes(rig, 1)
    p = rig.run("eeprom-cache")
    assert p.returncode == code and line in p.stdout, p.stdout
    assert not list(rig.runs.glob("*.bin"))


def test_eeprom_cache_changed_between_reads(rig):
    rig.mem["bytes"][STORE] = 0xAA
    rig.mem["bytes"]["0x2405d994"] = [0x11, 0x22]
    p = rig.run("eeprom-cache")
    assert p.returncode == 3 and "changed between its two reads; nothing saved" in p.stdout
    assert not list(rig.runs.glob("*.bin"))

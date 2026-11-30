"""Tests for tools/swd/run.py against the stand-in openocd: no probe, no device."""

import hashlib
import importlib.util
import json
import os
import shlex
import struct
import subprocess
import sys
import types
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
        args = types.SimpleNamespace(row=row, label=label, write=False, elf=None, backup=None)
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

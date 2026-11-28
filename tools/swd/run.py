#!/usr/bin/env python3
"""SWD test rows for the PMR-171 (STM32H743) through openocd and an ST-Link V2.

One row per call: python3 -I tools/swd/run.py <row> [options]. The guards run
first, in their own openocd session; then the row runs in a second one. Read
rows never halt the core. Write rows need --write and touch only flash sectors
1-13. A summary of at most 20 lines goes to stdout, the full record to
~/Work/pmr171-re/swd/runs/<UTC time>-<row>.txt. See docs/device-runs.md.
eeprom-cache saves the stock's RAM copy of its serial EEPROM next to its record
(<UTC time>-eeprom-cache.bin) and prints only its size, its SHA-256 and the store byte.

Exit codes: 0 done and checked, 1 openocd or run error, 2 refused (a guard or
an argument), 3 the row ran and a check failed.
"""

import argparse
import datetime
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

FLASH_BASE = 0x08000000
SECTOR = 0x20000                       # 128 KiB, 16 sectors, two banks of 8
BANK2 = 0x08100000
FLASH_END = FLASH_BASE + 16 * SECTOR
WRITE_LO = FLASH_BASE + 1 * SECTOR     # sector 1: the first we may write
WRITE_HI = FLASH_BASE + 14 * SECTOR    # end of sector 13 (exclusive)
APP_LO = WRITE_LO                      # the stock app: sectors 1-9
APP_HI = FLASH_BASE + 10 * SECTOR
BACKUP_SIZE = 16 * SECTOR

# Target voltage at P6 pin 3V3 (sense only): the board's own 3.3 V rail, fed
# from the battery. This unit read 3.19-3.21 V on 27 Nov 2026. Below 3.0 V the
# radio is off, the battery flat or the sense pin not on the board; above 3.4 V
# it is not this board's rail. The window can't prove the probe isn't powering
# the board: that is the wiring check in docs/device-runs.md.
V_MIN, V_MAX = 3.0, 3.4

CPUID = 0xE000ED00
IDCODE = 0x5C001000                    # DBGMCU_IDC
OPTSR_CUR = 0x5200201C                 # FLASH_OPTSR_CUR, RDP in bits 15:8
DEV_IDS = {0x450: "STM32H742/743/753/750"}

HB_ADDR, HB_WORDS = 0x20000000, 10
HB_MAGIC, HB_FAULT = 0x31373150, 0xFA17FA17
STAGES = {1: "power hold", 2: "clocks", 3: "pins", 4: "SPI2",
          5: "panel started", 6: "looping"}

GPIO_BASE, PORTS = 0x58020000, "ABCDEFGHIJK"
RCC_AHB4ENR = 0x580244E0
EXTI_CPUPR1 = 0x58000088
MODES = ("in", "out", "af", "analog")

EXP_CACHE, EXP_WORDS = 0x24000B20, 8
SPI4_TABLE, SPI4_ENTRIES = 0x24000CA4, 8      # 24-byte entries, 6 words each
SPI2_REGS = 0x40003800                        # CR1, CR2, CFG1, CFG2
STOCK_BYTES = [0x2405D3A0 + 0x5CF, 0x2405D3A0 + 0x5A2, 0x2405D3A0 + 0x5BD,
               0x2405E1EC, 0x24016F8C]
# the stock's config store (UHSDR's, on its serial EEPROM): the store byte reads 0xAA
# while it runs from its RAM copy of the chip's first 0x49A bytes (calib-format report)
STORE_BYTE, STORE_EXPECT = 0x2405D3A0 + 0x24E, 0xAA
EEPROM_CACHE, EEPROM_CACHE_SIZE = 0x2405D994, 0x49A

READ_ROWS = ("probe", "gpio", "stock-ram", "eeprom-cache", "heartbeat", "verify-app")
WRITE_ROWS = ("restore-app", "flash-boot-test")
FLASH_ROWS = ("verify-app",) + WRITE_ROWS     # need RDP level 0
READ_OPS = ("init", "mdw ", "mdb ", "sleep ", "echo ", "dump_image ", "shutdown")
WRITE_OPS = READ_OPS + ("reset halt", "reset run", "flash write_image erase ",
                        "verify_image ")
OPENOCD_CFG = ["-f", "interface/stlink.cfg", "-f", "target/stm32h7x.cfg",
               "-c", "gdb_port disabled", "-c", "tcl_port disabled",
               "-c", "telnet_port disabled"]
GUARD_CMDS = ["init", "mdw 0x%08x" % CPUID, "mdw 0x%08x" % IDCODE,
              "mdw 0x%08x" % OPTSR_CUR, "shutdown"]
SUMMARY_MAX = 20
DEFAULT_RUNS = "~/Work/pmr171-re/swd/runs"
DEFAULT_BACKUP = "~/Work/pmr171-re/swd/dump-*/flash_2M.bin"


class Refused(Exception):
    """A guard or an argument check said no; nothing more is sent."""


class RunError(Exception):
    """openocd could not be run or its output made no sense."""


def utc(fmt):
    return datetime.datetime.now(datetime.timezone.utc).strftime(fmt)


def sectors(addr, length):
    return list(range((addr - FLASH_BASE) // SECTOR,
                      (addr + length - 1 - FLASH_BASE) // SECTOR + 1))


def check_bound(addr, length):
    """Refuse any write that is not wholly inside sectors 1-13."""
    if length <= 0 or addr < WRITE_LO or addr + length > WRITE_HI:
        raise Refused("0x%08x-0x%08x is outside sectors 1-13 (0x%08x-0x%08x)"
                      % (addr, addr + max(length, 1) - 1, WRITE_LO, WRITE_HI - 1))


def split_banks(addr, data):
    """Split a span at the bank 2 boundary: one write per bank."""
    out = []
    while data:
        end = BANK2 if addr < BANK2 else FLASH_END
        n = min(len(data), end - addr)
        out.append((addr, data[:n]))
        addr, data = addr + n, data[n:]
    return out


def elf_image(path):
    """The loadable bytes of a 32-bit ARM ELF as one span padded with 0xFF."""
    import struct
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError as e:
        raise Refused("can't read %s: %s" % (path, e.strerror))
    if data[:4] != b"\x7fELF" or len(data) < 52 or data[4] != 1 or data[5] != 1:
        raise Refused("%s is not a 32-bit little-endian ELF" % path)
    if struct.unpack_from("<H", data, 18)[0] != 40:
        raise Refused("%s is not an ARM ELF" % path)
    phoff = struct.unpack_from("<I", data, 28)[0]
    phentsize, phnum = struct.unpack_from("<HH", data, 42)
    segs = []
    for i in range(phnum):
        p = struct.unpack_from("<8I", data, phoff + i * phentsize)
        p_type, p_offset, p_paddr, p_filesz = p[0], p[1], p[3], p[4]
        if p_type == 1 and p_filesz:
            segs.append((p_paddr, data[p_offset:p_offset + p_filesz]))
    if not segs:
        raise Refused("%s has no loadable bytes" % path)
    for a, b in segs:
        check_bound(a, len(b))
    lo = min(a for a, _ in segs)
    hi = max(a + len(b) for a, b in segs)
    if lo != APP_LO:
        raise Refused("image starts at 0x%08x, not 0x%08x where the stock "
                      "bootloader jumps" % (lo, APP_LO))
    img = bytearray(b"\xff" * (hi - lo))
    used = bytearray(hi - lo)
    for a, b in segs:
        if any(used[a - lo:a - lo + len(b)]):
            raise Refused("%s has overlapping segments" % path)
        img[a - lo:a - lo + len(b)] = b
        used[a - lo:a - lo + len(b)] = b"\x01" * len(b)
    return lo, bytes(img), segs


def tcl_path(path):
    if any(c in path for c in "{}\n\r;[]$\\"):
        raise Refused("path not safe to pass to openocd: %r" % path)
    return "{%s}" % path


class Record:
    def __init__(self, runs_dir, name):
        self.dir = runs_dir
        stamp = utc("%Y%m%dT%H%M%SZ")
        self.path, n = os.path.join(runs_dir, "%s-%s.txt" % (stamp, name)), 2
        while os.path.exists(self.path):     # a second run in the same second
            self.path = os.path.join(runs_dir, "%s.%d-%s.txt" % (stamp, n, name))
            n += 1
        self.lines = []

    def add(self, *lines):
        self.lines.extend(lines)

    def session(self, title, argv, rc, out):
        self.add("== %s: exit %s" % (title, rc), "argv: %r" % argv, out.rstrip(), "")

    def write(self, summary):
        os.makedirs(self.dir, exist_ok=True)
        with open(self.path, "w") as f:
            f.write("\n".join(self.lines + ["== summary"] + summary) + "\n")


def other_openocd():
    root = os.environ.get("PMR171_SWD_PROC", "/proc")
    found = []
    for d in os.listdir(root):
        if not d.isdigit() or int(d) == os.getpid():
            continue
        try:
            with open(os.path.join(root, d, "comm")) as f:
                if f.read().strip() == "openocd":
                    found.append(d)
        except OSError:
            continue
    return found


def openocd(cmds, timeout, rec, title):
    exe = shutil.which("openocd")
    if not exe:
        raise RunError("openocd not found on PATH")
    argv = [exe] + OPENOCD_CFG
    for c in cmds:
        argv += ["-c", c]
    try:
        p = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=timeout)
    except subprocess.TimeoutExpired as e:
        out = e.output or ""
        rec.session(title, argv, "timeout", out if isinstance(out, str) else out.decode())
        raise RunError("openocd took longer than %d s and was stopped" % timeout)
    rec.session(title, argv, p.returncode, p.stdout)
    return p.returncode, p.stdout


LINE = re.compile(r"^0x([0-9a-fA-F]+):((?: [0-9a-fA-F]+)+)$")


def parse_reads(out):
    """openocd md* lines in order: (addr, width in bytes, values)."""
    reads = []
    for line in out.splitlines():
        m = LINE.match(line.strip())
        if m:
            vals = m.group(2).split()
            reads.append((int(m.group(1), 16), len(vals[0]) // 2,
                          [int(v, 16) for v in vals]))
    return reads


def words_at(reads, addr, n, nth=0):
    """n words of the nth read that starts at addr, joining the lines after it."""
    hits = [i for i, (a, w, _) in enumerate(reads) if a == addr and w == 4]
    if len(hits) <= nth:
        return None
    i, vals, nxt = hits[nth], [], addr
    while i < len(reads) and len(vals) < n:
        a, w, v = reads[i]
        if a != nxt or w != 4:
            break
        vals += v
        nxt, i = a + 4 * len(v), i + 1
    return vals[:n] if len(vals) >= n else None


def byte_at(reads, addr):
    for a, w, v in reads:
        if a == addr and w == 1:
            return v[0]
    return None


def first_error(out):
    for line in out.splitlines():
        if line.startswith("Error"):
            return line.strip()[:120]
    return "no error line from openocd"


def run_guards(rec):
    pids = other_openocd()
    if pids:
        raise Refused("another openocd is running (pid %s)" % ", ".join(pids))
    rc, out = openocd(GUARD_CMDS, 60, rec, "guards")
    if "open failed" in out or not re.search(r"Target voltage|STLINK", out):
        raise Refused("probe not answering: %s" % first_error(out))
    m = re.search(r"Target voltage: ([0-9.]+)", out)
    if not m:
        raise Refused("probe gave no target voltage")
    v = float(m.group(1))
    if not V_MIN <= v <= V_MAX:
        raise Refused("target voltage %.2f V outside %.1f-%.1f V: radio off, battery "
                      "flat, or the 3V3 sense pin not on the board" % (v, V_MIN, V_MAX))
    reads = parse_reads(out)
    cpuid = words_at(reads, CPUID, 1)
    if rc != 0 or cpuid is None:
        raise Refused("target not answering: %s" % first_error(out))
    cpuid = cpuid[0]
    if cpuid >> 24 != 0x41 or (cpuid >> 4) & 0xFFF != 0xC27:
        raise Refused("core is not a Cortex-M7 (CPUID 0x%08x)" % cpuid)
    idc = words_at(reads, IDCODE, 1)
    if idc is None or idc[0] & 0xFFF not in DEV_IDS:
        raise Refused("device ID is not an STM32H74x/75x (DBGMCU_IDC %s)"
                      % ("unread" if idc is None else "0x%08x" % idc[0]))
    optsr = words_at(reads, OPTSR_CUR, 1)
    if optsr is None:
        raise Refused("readout protection level not readable")
    rdp = (optsr[0] >> 8) & 0xFF
    level = 0 if rdp == 0xAA else 2 if rdp == 0xCC else 1
    g = {"voltage": v, "rdp": rdp, "level": level}
    line = ("guards ok: %.2f V, Cortex-M7 r%dp%d, dev 0x%03x rev 0x%04x (%s), "
            "RDP level %d (0x%02x)" % (v, (cpuid >> 20) & 0xF, cpuid & 0xF,
                                       idc[0] & 0xFFF, idc[0] >> 16,
                                       DEV_IDS[idc[0] & 0xFFF], level, rdp))
    return g, line


def load_backup(args, need_record, dry_run):
    """The stock backup, its hash checked against the one recorded at first read."""
    if args.backup:
        path = args.backup
    else:
        found = glob.glob(os.path.expanduser(DEFAULT_BACKUP))
        if len(found) != 1:
            raise Refused("found %d stock backups; name one with --backup" % len(found))
        path = found[0]
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError as e:
        raise Refused("can't read the backup %s: %s" % (path, e.strerror))
    if len(data) != BACKUP_SIZE:
        raise Refused("backup is %d bytes, not %d" % (len(data), BACKUP_SIZE))
    h = hashlib.sha256(data).hexdigest()
    recf = os.path.join(args.runs_dir, "backup.sha256")
    if os.path.exists(recf):
        with open(recf) as f:
            stored = f.read().split()[0]
        if stored != h:
            raise Refused("backup hash %s… differs from %s… recorded at its first "
                          "read (%s)" % (h[:12], stored[:12], recf))
    elif need_record:
        raise Refused("no recorded backup hash (%s): run verify-app first, which "
                      "records it" % recf)
    elif not dry_run:
        os.makedirs(args.runs_dir, exist_ok=True)
        with open(recf, "w") as f:
            f.write("%s  %d  %s  first read %s\n" % (h, len(data), path,
                                                       utc("%Y-%m-%d %H:%M:%S UTC")))
    return data, h


def write_cmds(chunks):
    """chunks: (addr, data, file, readback file). Halt, write, verify, read back, run."""
    cmds = ["init", "reset halt"]
    for addr, data, path, _ in chunks:
        check_bound(addr, len(data))
        cmds += ["flash write_image erase %s 0x%08x bin" % (tcl_path(path), addr),
                 "verify_image %s 0x%08x bin" % (tcl_path(path), addr)]
    for addr, data, _, rb in chunks:
        cmds.append("dump_image %s 0x%08x 0x%x" % (tcl_path(rb), addr, len(data)))
    return cmds + ["reset run", "shutdown"]


def check_ops(row, cmds):
    """Last check before sending: only the row's own kind of command, writes in bounds."""
    ops = WRITE_OPS if row in WRITE_ROWS else READ_OPS
    for c in cmds:
        if not c.startswith(ops):
            raise Refused("internal: %r is not allowed in row %s" % (c, row))
        m = re.match(r"flash write_image erase \{(.+)\} (0x[0-9a-f]+) bin$", c)
        if c.startswith("flash write_image"):
            if not m:
                raise Refused("internal: can't check %r" % c)
            check_bound(int(m.group(2), 16), os.path.getsize(m.group(1)))


def prepare(args, tmp, dry_run):
    """Local checks and the row's command list; nothing touches the probe."""
    row, ctx = args.row, {}
    if row in WRITE_ROWS and not args.write and not dry_run:
        raise Refused("%s writes flash: it needs --write" % row)
    if row == "flash-boot-test":
        if not args.elf:
            raise Refused("flash-boot-test needs an ELF file")
    elif args.elf:
        raise Refused("only flash-boot-test takes a file")
    if row == "gpio" and not args.label:
        raise Refused("gpio needs --label (rx, tx or a key name)")
    if args.label and not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,31}", args.label):
        raise Refused("label must be lower-case letters, digits and dashes")

    if row == "probe":
        return [], ctx
    if row == "gpio":
        return (["init", "mdw 0x%08x" % RCC_AHB4ENR, "mdw 0x%08x" % EXTI_CPUPR1]
                + ["mdw 0x%08x 10" % (GPIO_BASE + 0x400 * i) for i in range(len(PORTS))]
                + ["shutdown"]), ctx
    if row == "stock-ram":
        return (["init", "mdw 0x%08x %d" % (EXP_CACHE, EXP_WORDS),
                 "mdw 0x%08x %d" % (SPI4_TABLE, SPI4_ENTRIES * 6),
                 "mdw 0x%08x 4" % SPI2_REGS]
                + ["mdb 0x%08x 1" % a for a in STOCK_BYTES] + ["shutdown"]), ctx
    if row == "eeprom-cache":
        # the store byte before and after, and the cache read twice: it must not change
        ctx["dumps"] = [os.path.join(tmp, "eeprom-cache-%d.bin" % i) for i in (1, 2)]
        rd = "mdb 0x%08x 1" % STORE_BYTE
        return (["init", rd]
                + ["dump_image %s 0x%08x 0x%x" % (tcl_path(d), EEPROM_CACHE, EEPROM_CACHE_SIZE)
                   for d in ctx["dumps"]]
                + [rd, "shutdown"]), ctx
    if row == "heartbeat":
        rd = "mdw 0x%08x %d" % (HB_ADDR, HB_WORDS)
        return ["init", rd, "sleep 1000", rd, "shutdown"], ctx

    backup, h = load_backup(args, row in WRITE_ROWS, dry_run)
    ctx["backup"], ctx["hash"] = backup, h
    if row == "verify-app":
        ctx["dump"] = os.path.join(tmp, "app-readback.bin")
        return ["init", "dump_image %s 0x%08x 0x%x" % (tcl_path(ctx["dump"]), APP_LO,
                                                       APP_HI - APP_LO), "shutdown"], ctx
    if row == "restore-app":
        lo, img = APP_LO, backup[APP_LO - FLASH_BASE:APP_HI - FLASH_BASE]
    else:
        lo, img, segs = elf_image(args.elf)
        ctx["segs"] = segs
    chunks = []
    for i, (addr, data) in enumerate(split_banks(lo, img)):
        check_bound(addr, len(data))
        f = os.path.join(tmp, "write-%d.bin" % i)
        rb = os.path.join(tmp, "readback-%d.bin" % i)
        if not dry_run:
            with open(f, "wb") as fh:
                fh.write(data)
        chunks.append((addr, data, f, rb))
    ctx["chunks"] = chunks
    return write_cmds(chunks), ctx


def decode_gpio(reads, rec, label):
    en = words_at(reads, RCC_AHB4ENR, 1)
    pr = words_at(reads, EXTI_CPUPR1, 1)
    if en is None or pr is None:
        raise RunError("gpio reads missing from openocd output")
    s = ["gpio %s: RCC_AHB4ENR 0x%08x, EXTI CPUPR1 0x%08x (MODER AFRL AFRH ODR IDR)"
         % (label, en[0], pr[0])]
    for i, p in enumerate(PORTS):
        w = words_at(reads, GPIO_BASE + 0x400 * i, 10)
        if w is None:
            raise RunError("GPIO%s reads missing from openocd output" % p)
        moder, idr, odr, afrl, afrh = w[0], w[4], w[5], w[8], w[9]
        s.append("P%s %08x %08x %08x %04x %04x%s" % (p, moder, afrl, afrh, odr & 0xFFFF,
                                                    idr & 0xFFFF,
                                                    "" if en[0] >> i & 1 else " (clock off)"))
        for pin in range(16):
            af = ((afrl if pin < 8 else afrh) >> (4 * (pin % 8))) & 0xF
            rec.add("P%s%d: %s af%d odr %d idr %d" % (p, pin, MODES[moder >> (2 * pin) & 3],
                                                     af, odr >> pin & 1, idr >> pin & 1))
    return 0, s


def decode_stock(reads, rec):
    exp = words_at(reads, EXP_CACHE, EXP_WORDS)
    tab = words_at(reads, SPI4_TABLE, SPI4_ENTRIES * 6)
    spi = words_at(reads, SPI2_REGS, 4)
    if exp is None or tab is None or spi is None:
        raise RunError("stock-ram reads missing from openocd output")
    s = ["expanders 0-7 (0x%08x): %s" % (EXP_CACHE, " ".join("%08x" % w for w in exp)),
         "SPI4 table (0x%08x), %d entries of 6 words:" % (SPI4_TABLE, SPI4_ENTRIES)]
    for e in range(SPI4_ENTRIES):
        s.append("  %d: %s" % (e, " ".join("%08x" % w for w in tab[6 * e:6 * e + 6])))
    cfg1 = spi[2]
    s.append("SPI2 CR1 %08x CR2 %08x CFG1 %08x (clock /%d, %d-bit) CFG2 %08x"
             % (spi[0], spi[1], cfg1, 2 ** ((cfg1 >> 28 & 7) + 1), (cfg1 & 0x1F) + 1, spi[3]))
    bs = []
    for a in STOCK_BYTES:
        b = byte_at(reads, a)
        bs.append("%08x=%s" % (a, "??" if b is None else "%02x" % b))
    s.append("bytes: " + " ".join(bs))
    rec.add(*s)
    return 0, s


def stage_text(st):
    if st in STAGES:
        return "stage %d %s" % (st, STAGES[st])
    if st & 0xFFFFFF00 == 0xEE000000:
        return "failed at stage %d (%s)" % (st & 0xFF, STAGES.get(st & 0xFF, "?"))
    return "stage unknown 0x%08x" % st


def decode_heartbeat(reads, rec):
    a = words_at(reads, HB_ADDR, HB_WORDS, 0)
    b = words_at(reads, HB_ADDR, HB_WORDS, 1)
    if a is None or b is None:
        raise RunError("heartbeat reads missing from openocd output")
    rec.add("first  " + " ".join("%08x" % w for w in a),
            "second " + " ".join("%08x" % w for w in b))
    if b[0] != HB_MAGIC:
        return 3, ["heartbeat: no magic (0x%08x): our image is not running, or main "
                   "not reached" % b[0], "verdict: not running"]
    moving = b[2] != a[2]
    s = ["heartbeat: magic ok, %s" % stage_text(b[1]),
         "loop counter %d -> %d (%s), tick %d -> %d ms"
         % (a[2], b[2], "moving" if moving else "stopped", a[3], b[3])]
    fault = b[4] == HB_FAULT
    if fault:
        s.append("fault: PC 0x%08x LR 0x%08x CFSR 0x%08x HFSR 0x%08x BFAR 0x%08x"
                 % tuple(b[5:10]))
    else:
        s.append("fault record: none (0x%08x)" % b[4])
    ok = b[1] == 6 and moving and not fault
    s.append("verdict: %s" % ("running" if ok else "not running as expected"))
    return (0 if ok else 3), s


def read_file(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError:
        return None


def decode_eeprom(reads, ctx, rec):
    """Save the cache only if the store byte reads 0xAA both times and both reads agree."""
    store = [v[0] for a, w, v in reads if a == STORE_BYTE and w == 1]
    dumps = [read_file(d) for d in ctx["dumps"]]
    if len(store) != 2 or any(d is None or len(d) != EEPROM_CACHE_SIZE for d in dumps):
        raise RunError("eeprom-cache reads missing or short in openocd output")
    s = ["store byte (0x%08x): %02x before, %02x after" % (STORE_BYTE, store[0], store[1])]
    rec.add(*s)
    if store != [STORE_EXPECT, STORE_EXPECT]:
        return 2, s + ["refused: the store byte isn't 0x%02x, so the cache isn't the stock's "
                       "EEPROM copy; nothing saved" % STORE_EXPECT]
    if dumps[0] != dumps[1]:
        return 3, s + ["the cache changed between its two reads; nothing saved"]
    path = rec.path[:-len(".txt")] + ".bin"
    os.makedirs(rec.dir, exist_ok=True)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "wb") as f:
        f.write(dumps[0])
    h = hashlib.sha256(dumps[0]).hexdigest()
    s += ["eeprom-cache: %d bytes from 0x%08x, sha256 %s" % (len(dumps[0]), EEPROM_CACHE, h),
          "saved: %s" % path]
    rec.add(*s[1:])
    return 0, s


def decode_verify(ctx, rec):
    got = read_file(ctx["dump"])
    want = ctx["backup"][APP_LO - FLASH_BASE:APP_HI - FLASH_BASE]
    if got is None or len(got) != len(want):
        raise RunError("readback of sectors 1-9 missing or short")
    bad = []
    for i in range(len(want) // SECTOR):
        g = hashlib.sha256(got[i * SECTOR:(i + 1) * SECTOR]).hexdigest()
        w = hashlib.sha256(want[i * SECTOR:(i + 1) * SECTOR]).hexdigest()
        rec.add("sector %d: device %s backup %s %s" % (i + 1, g, w, "ok" if g == w else "DIFFERS"))
        if g != w:
            bad.append(str(i + 1))
    h = hashlib.sha256(got).hexdigest()
    if bad:
        return 3, ["verify-app: sectors %s differ from the backup" % ", ".join(bad),
                   "device sectors 1-9 sha256 %s" % h]
    return 0, ["verify-app: sectors 1-9 match the backup", "sha256 %s" % h]


def decode_write(row, ctx, rc, out, rec):
    if rc != 0:
        return 3, ["%s: openocd failed: %s" % (row, first_error(out)),
                   "the core may be left halted with a part-written image: "
                   "run restore-app --write"]
    s = []
    for addr, data, _, rb in ctx["chunks"]:
        got = read_file(rb)
        ok = got == data
        s.append("0x%08x +0x%x (sectors %s): %s" % (addr, len(data),
                                                    ",".join(map(str, sectors(addr, len(data)))),
                                                    "read back ok" if ok else "READBACK DIFFERS"))
        if not ok:
            return 3, s + ["%s: readback differs; run restore-app --write" % row]
    rec.add(*s)
    what = "stock app restored" if row == "restore-app" else "boot-test image written"
    return 0, s + ["%s: %s and verified; core reset and running" % (row, what)]


def main(argv=None):
    ap = argparse.ArgumentParser(description="One SWD test row per call.")
    ap.add_argument("row", choices=READ_ROWS + WRITE_ROWS)
    ap.add_argument("elf", nargs="?", help="flash-boot-test: the ELF to write")
    ap.add_argument("--label", help="a name for this read, such as rx, tx or a key")
    ap.add_argument("--write", action="store_true", help="allow a write row to write")
    ap.add_argument("--dry-run", action="store_true",
                    help="print the openocd commands and send nothing")
    ap.add_argument("--backup", help="the stock flash backup (default %s)" % DEFAULT_BACKUP)
    ap.add_argument("--runs-dir", default=os.path.expanduser(DEFAULT_RUNS),
                    help="where records go (default %s)" % DEFAULT_RUNS)
    args = ap.parse_args(argv)
    args.runs_dir = os.path.expanduser(args.runs_dir)
    name = args.row + ("-" + args.label if args.label else "")
    rec = Record(args.runs_dir, name)
    rec.add("row %s, args %r, started %s" % (args.row, sys.argv[1:] if argv is None else argv,
                                             utc("%Y-%m-%d %H:%M:%S UTC")))
    tmp = "<tmp>" if args.dry_run else tempfile.mkdtemp(prefix="pmr171-swd-")
    summary, code = [], 0
    try:
        cmds, ctx = prepare(args, tmp, args.dry_run)
        if args.dry_run:
            print("dry run, nothing sent")
            print("openocd " + " ".join(OPENOCD_CFG))
            print("guards: " + "; ".join(GUARD_CMDS))
            print("row %s: %s" % (args.row, "; ".join(cmds) if cmds else "(guards only)"))
            return 0
        g, line = run_guards(rec)
        summary.append(line)
        if cmds:
            if args.row in FLASH_ROWS and g["level"] != 0:
                raise Refused("readout protection level %d: flash rows need level 0, and "
                              "nothing here lowers it (that erases all flash)" % g["level"])
            pids = other_openocd()
            if pids:
                raise Refused("another openocd started (pid %s)" % ", ".join(pids))
            check_ops(args.row, cmds)
            rc, out = openocd(cmds, 600 if args.row in WRITE_ROWS else 180, rec, args.row)
            if args.row in WRITE_ROWS:
                code, s = decode_write(args.row, ctx, rc, out, rec)
            elif rc != 0:
                raise RunError("openocd failed: %s" % first_error(out))
            elif args.row == "gpio":
                code, s = decode_gpio(parse_reads(out), rec, args.label)
            elif args.row == "stock-ram":
                code, s = decode_stock(parse_reads(out), rec)
            elif args.row == "eeprom-cache":
                code, s = decode_eeprom(parse_reads(out), ctx, rec)
            elif args.row == "heartbeat":
                code, s = decode_heartbeat(parse_reads(out), rec)
            else:
                code, s = decode_verify(ctx, rec)
            summary += s
    except Refused as e:
        summary.append("refused: %s" % e)
        code = 2
    except RunError as e:
        summary.append("error: %s" % e)
        code = 1
    finally:
        if not args.dry_run:
            shutil.rmtree(tmp, ignore_errors=True)
    if len(summary) > SUMMARY_MAX - 1:
        summary = summary[:SUMMARY_MAX - 2] + ["... (more in the record)"]
    rec.write(summary)
    summary.append("record: %s" % rec.path)
    print("\n".join(summary))
    return code


if __name__ == "__main__":
    sys.exit(main())

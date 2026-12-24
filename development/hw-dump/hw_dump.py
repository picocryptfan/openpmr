#!/usr/bin/env python3
"""OpenPMR hardware dump: one read-only look at a PMR-171, TBR-119 or Q900 over SWD.

    python3 hw_dump.py --model TBR-119 --board "<silkscreen text>" --radio-on-receive

It reads the radio's chip, flash, RAM and some register blocks through openocd and an
ST-Link V2 (or a SEGGER J-Link, with --probe-type jlink) while the radio runs. It never
halts the core, never runs code on it and never writes to it: every command passes an allowlist of reads just before it is sent, and
--plan prints them all without a probe. Two outputs, in ~/openpmr-hw-dump/<UTC stamp>/:
- the private dump (flash.bin, ram-*.bin, regs.txt, manifest.json): the radio's firmware,
  calibration and owner's settings. Keep it as your backup; never post it.
- summary.md: the fields to paste into a hardware dump issue, and nothing else.
Python 3 standard library only; see development/hw-dump/README.md. Exit codes: 0 done, 1 openocd
or run error, 2 refused, 3 a check failed (the core was halted).
"""

import argparse
import datetime
import hashlib
import hmac
import json
import os
import re
import secrets
import shutil
import struct
import subprocess
import sys
import time

_TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools")
testguard = None                    # the script copied out of the repository
if os.path.isfile(os.path.join(_TOOLS, "testguard.py")):
    sys.path.insert(0, _TOOLS)
    import testguard  # noqa: E402

FORMAT = "openpmr-hw-dump 1"

# Shared with tools/swd/run.py: test_hw_dump.py holds them equal.
FLASH_BASE, SECTOR = 0x08000000, 0x20000
CPUID, IDCODE, OPTSR_CUR = 0xE000ED00, 0x5C001000, 0x5200201C
DEV_IDS = {0x450: "STM32H742/743/753/750"}
V_MIN, V_MAX = 3.0, 3.4
IWDG1_SW_BIT, SWAP_BANK_BIT = 4, 31
DHCSR = 0xE000EDF0
DEMCR = 0xE000EDFC                  # openocd writes TRCENA here on connect
FLASH_REGS, FLASH_REG_WORDS = 0x52002000, 0x164 // 4 + 1     # ACR to ECC_FA2
EXP_CACHE, EXP_WORDS = 0x24000B20, 8
EEPROM_CACHE, EEPROM_CACHE_SIZE = 0x2405D994, 0x49A
STORE_BYTE = 0x2405D3A0 + 0x24E
BANK_CFG = "set DUAL_BANK 1"
OPENOCD_CFG = ["-f", "interface/stlink.cfg", "-c", BANK_CFG, "-f", "target/stm32h7x.cfg",
               "-c", "gdb_port disabled", "-c", "tcl_port disabled",
               "-c", "telnet_port disabled"]
PROBE_CFG = {"stlink": ["-f", "interface/stlink.cfg"],
             "jlink": ["-f", "interface/jlink.cfg", "-c", "transport select swd"]}
# This script's own: the probe's line for the summary (never a serial number), the text that
# shows it answered, its target voltage field and its open failure, as openocd 0.12 prints them.
# For a J-Link, the model from its firmware line only: letters, digits, spaces, dots, hyphens.
PROBE_ID = {"stlink": (r"STLINK (V[0-9A-Za-z]+) \(API (v[0-9]+)\) VID:PID ([0-9A-Fa-f]{4}:[0-9A-Fa-f]{4})",
                       "STLINK %s (API %s) VID:PID %s"),
            "jlink": (r"(J-Link [0-9A-Za-z .-]{1,40}?) compiled", "%s")}
PROBE_ANSWER = {"stlink": (r"Target voltage|STLINK", r"Target voltage: (\S*)", "open failed"),
                "jlink": (r"J-Link|VTarget", r"VTarget = (\S*) V", "No J-Link device found")}


def openocd_cfg(probe):
    """OPENOCD_CFG with the probe's interface arguments in place of the ST-Link's."""
    return PROBE_CFG[probe] + OPENOCD_CFG[2:]

# RM0433 rev 9
REV_IDS = {0x1001: "Z", 0x1003: "Y", 0x2001: "X", 0x2003: "V"}   # DBGMCU_IDC REV_ID
F_SIZE, UID = 0x1FF1E880, 0x1FF1E800                           # flash size (KiB), 96-bit id
SYSMEM, SYSMEM_SIZE = 0x1FF00000, 0x20000                      # bank 1 system memory: ST's ROM
SYSCFG_PKGR = 0x58000400 + 0x124
PKG = {0x0: "LQFP100", 0x2: "TQFP144", 0x5: "TQFP176/UFBGA176", 0x8: "LQFP208/TFBGA240"}
RCC, RCC_WORDS = 0x58024400, 0x100                             # 0x58024400-0x580247FF
RCC_ONE = (("rcc_cr", 0x000), ("rcc_bdcr", 0x070), ("rcc_rsr", 0x0D0))
RCC_ENR = (("rcc_ahb3enr", 0x0D4), ("rcc_ahb1enr", 0x0D8), ("rcc_ahb2enr", 0x0DC),
           ("rcc_ahb4enr", 0x0E0), ("rcc_apb3enr", 0x0E4), ("rcc_apb1lenr", 0x0E8),
           ("rcc_apb1henr", 0x0EC), ("rcc_apb2enr", 0x0F0), ("rcc_apb4enr", 0x0F4))
AHB2ENR, AHB4ENR, APB4ENR = RCC + 0x0DC, RCC + 0x0E0, RCC + 0x0F4
RCC_RSR = RCC + 0x0D0                 # reset flags: a read doesn't clear them
SYSCFG_EN = (APB4ENR, 1)
GPIO, GPIO_STEP, PORTS = 0x58020000, 0x400, "abcdefghijk"      # GPIOx enable: AHB4ENR bit x
GPIO_READS = ((0x00, 6), (0x1C, 3))       # MODER to ODR, LCKR to AFRH: never BSRR (0x18)
CORE = (("vtor", 0xE000ED08), ("ccr", 0xE000ED14), ("cfsr", 0xE000ED28),
        ("hfsr", 0xE000ED2C), ("bfar", 0xE000ED38))
S_HALT, S_RESET_ST = 1 << 17, 1 << 25
FLASH_SR = ((1, FLASH_REGS + 0x010), (2, FLASH_REGS + 0x110))
SR_FLAGS = ((0, "BSY"), (2, "QW"), (25, "SNECCERR"), (26, "DBECCERR"))
# name, address, bytes, clock (enable register, bit) or None
RAM = (("itcm", 0x00000000, 0x10000, None), ("dtcm", 0x20000000, 0x20000, None),
       ("axi", 0x24000000, 0x80000, None), ("sram1", 0x30000000, 0x20000, (AHB2ENR, 29)),
       ("sram2", 0x30020000, 0x20000, (AHB2ENR, 30)), ("sram3", 0x30040000, 0x8000, (AHB2ENR, 31)),
       ("sram4", 0x38000000, 0x10000, None), ("backup", 0x38800000, 0x1000, (AHB4ENR, 28)))
AXI = 0x24000000
TIMEOUTS = {"guards": 60, "registers": 180, "flash": 900, "ram": 900}
PROC = "/proc"
SUMMARY_MAX = 100
BRANDS = (b"Q900", b"HS2", b"QR20", b"TBR-119", b"PMR-119", b"SJR-188", b"PMR-171", b"MX-1000")
VERSION_RE = re.compile(rb"(?<![0-9A-Za-z.])V[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}(?![0-9.])")
BRAND_RE = re.compile(rb"(?<![0-9A-Za-z-])(?:" + b"|".join(re.escape(b) for b in BRANDS)
                      + rb")(?![0-9A-Za-z-])")
STRINGS_MAX = 8
STORE_STATES = {0x00: "settings go to the chip", 0xAA: "a save is using the copy",
                0x05: "the store's error state", 0xFF: "the flash store, no EEPROM in use"}

# Known builds: SHA-256 of sectors 1-9 (the stock app), and where that build keeps its
# RAM fields. Addresses never carry over between builds: each entry is traced on its own.
STOCK_A = {"variant_a": 0x2405D3A0 + 0x5CF, "model_id": 0x2405D3A0 + 0x5A2,
           "region": 0x2405D3A0 + 0x5BD, "expanders": EXP_CACHE,
           "eeprom_cache": EEPROM_CACHE, "store_byte": STORE_BYTE}
BUILDS = {
    "d8361fb18ad36a91434e46e113c8bdcadac1ffbefc4cbece6c8322d420811648":
        dict(STOCK_A, name="stock A (the project's PMR-171, board V4.2)"),
}

CHECKLIST = """Before you connect the probe, check each of these with the radio in front of you:
  1. The radio runs on its own battery, switched on and in receive.
  2. VOX is off, beacons are off, and every timed or automatic transmit is off.
  3. Only SWDIO, SWCLK and GND go from the probe to the radio, plus a genuine ST-Link
     V2's voltage sense wire, or a J-Link's VTref, on 3V3. The probe's NRST and power pins
     stay unconnected: on a small clone dongle, its 3.3V and 5V pins too, as they power the
     radio.
  4. If the radio's flash is read-protected (RDP level 1), connecting the probe may stop
     the radio's own program until you turn it off and on. If the TX light comes on or
     the screen freezes, turn the radio off at once.
The script writes nothing to the radio. openocd itself, on connect, turns on the chip's
debug logic and clears its breakpoint and watchpoint units; that stays until you turn the
radio off and on. When all four are true, run the same command again
with --radio-on-receive added."""


class Refused(Exception):
    pass


class RunError(Exception):
    pass


MD_RE = re.compile(r"md([wb]) 0x([0-9a-f]{8})(?: ([0-9]{1,4}))?")
DUMP_RE = re.compile(r'dump_image \{([^{}\[\]$;\\"\r\n]+)\} 0x([0-9a-f]{8}) 0x([0-9a-f]{1,8})')
ECHO_RE = re.compile(r"echo [A-Za-z0-9 ._:-]{1,80}")
READ_SPANS = ([(CPUID, 4), (IDCODE, 4), (F_SIZE, 4), (UID, 12), (SYSCFG_PKGR, 4), (DHCSR, 4), (DEMCR, 4),
               (FLASH_REGS, 4 * FLASH_REG_WORDS), (RCC, 4 * RCC_WORDS)]
              + [(a, 4) for _, a in CORE]
              + [(GPIO + GPIO_STEP * i + o, 4 * n) for i in range(len(PORTS))
                 for o, n in GPIO_READS])
CONNECT_WRITES = ("openocd's own writes on connect (0.12.0, the Cortex-M examine and the "
                  "examine-end handler of target/stm32h7x.cfg): DHCSR.C_DEBUGEN set, "
                  "DEMCR = TRCENA, every FPB comparator and DWT function zeroed, DBGMCU debug "
                  "clock, low-power and watchdog freeze bits, trace clock and trace funnel; "
                  "they stay until the radio is turned off")
# F_SIZE (KiB) to the bytes read from FLASH_BASE: only the 2 MiB map is known (16 sectors of
# 128 KiB, bank 2 at 0x08100000); any other size is refused by the guards, never assumed
FLASH_SIZES = {2048: 16 * SECTOR}
DUMP_AREAS = {(FLASH_BASE, n) for n in FLASH_SIZES.values()} | {(SYSMEM, SYSMEM_SIZE)} | {(a, n) for _, a, n, _ in RAM}


def allowed(c):
    """The read-only allowlist: init, shutdown, plain echo, mdw or mdb inside READ_SPANS,
    dump_image of exactly one DUMP_AREAS area."""
    if c in ("init", "shutdown") or ECHO_RE.fullmatch(c):
        return True
    m = MD_RE.fullmatch(c)
    if m:
        w = 4 if m.group(1) == "w" else 1
        a, n = int(m.group(2), 16), int(m.group(3) or 1)
        return a % w == 0 and n >= 1 and any(lo <= a and a + w * n <= lo + size
                                              for lo, size in READ_SPANS)
    m = DUMP_RE.fullmatch(c)
    return bool(m) and (int(m.group(2), 16), int(m.group(3), 16)) in DUMP_AREAS


def tcl(path):
    p = os.path.abspath(path).replace("\\", "/")
    if re.search(r'[{}\[\]$;"\r\n]', p):
        raise Refused("the output folder's path holds a character openocd can't take "
                      "({ } [ ] $ ; or a quote): pick another with --out")
    return "{%s}" % p


def other_openocd():
    if not os.path.isdir(PROC):
        return []
    found = []
    for d in os.listdir(PROC):
        if not d.isdigit() or int(d) == os.getpid():
            continue
        try:
            with open(os.path.join(PROC, d, "comm")) as f:
                if f.read().strip() == "openocd":
                    found.append(d)
        except OSError:
            continue
    return found


def openocd_exe():
    """The first openocd on PATH; in a test only its stand-in (tools/testguard.py)."""
    if testguard:
        try:
            exe = testguard.exe("openocd")
        except testguard.Refused as e:
            raise Refused(str(e))
    elif "pytest" in sys.modules or any(os.environ.get(m) for m in ("PYTEST_CURRENT_TEST", "PYTEST_VERSION", "OPENPMR_TEST")):
        raise Refused("in a test, and tools/testguard.py is not there: the real openocd is never run")
    elif os.environ.get("OPENPMR_REAL") != "1":
        raise Refused("tools/testguard.py is not there to tell a test from a real run: run it from the whole "
                      "repository, or set OPENPMR_REAL=1 on this command for the real radio")
    else:
        exe = shutil.which("openocd")
    if not exe:
        raise RunError("openocd isn't on PATH: install it as development/hw-dump/README.md says")
    return exe


def openocd(cmds, title, st):
    for c in cmds:
        if not allowed(c):
            raise Refused("not sent: %r isn't on the read-only allowlist" % c)
    argv = [openocd_exe()] + openocd_cfg(st.args.probe_type)
    for c in cmds:
        argv += ["-c", c]
    t0 = time.monotonic()
    try:
        p = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, errors="replace",
                           timeout=TIMEOUTS[title])
    except subprocess.TimeoutExpired:
        st.sessions[title] = {"result": "stopped at its %d s timeout" % TIMEOUTS[title]}
        raise RunError("%s: openocd took longer than %d s and was stopped"
                       % (title, TIMEOUTS[title]))
    st.sessions[title] = {"exit": p.returncode, "seconds": round(time.monotonic() - t0, 1),
                          "error": first_error(p.stdout) if p.returncode else None}
    return p.returncode, p.stdout


LINE = re.compile(r"^0x([0-9a-fA-F]+):((?: [0-9a-fA-F]+)+)$")


def parse_reads(out):
    """openocd md* lines in order: (addr, width in bytes, values)."""
    reads = []
    for line in out.splitlines():
        m = LINE.match(line.strip())
        if m:
            vals = m.group(2).split()
            reads.append((int(m.group(1), 16), len(vals[0]) // 2, [int(v, 16) for v in vals]))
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


def word(reads, addr, nth=0):
    w = words_at(reads, addr, 1, nth)
    return None if w is None else w[0]


def first_error(out):
    for line in out.splitlines():
        if line.startswith("Error"):
            return scrub(line.strip())[:120]
    return "no error line from openocd"


def scrub(text):
    """The home folder as ~, so pasted output carries no user name."""
    h = os.path.expanduser("~").rstrip("/\\")
    if len(h) > 3:
        # either slash, doubled or not (Python's repr in OSError messages), in any case
        pat = r"[\\/]+".join(re.escape(p) for p in re.split(r"[\\/]+", h))
        text = re.sub(pat, lambda m: "~", text, flags=re.I)
    return text


def say(text):
    print(scrub(text))


def one_line(e):
    """An unexpected exception as one line: its type and first line, the home folder as ~,
    and every other path cut to its base name."""
    text = scrub("%s: %s" % (type(e).__name__, e)).splitlines()[0] if str(e) else type(e).__name__
    return re.sub(r"[^\s'\"]*[\\/]", "", text)[:160]


TURN_OFF = "Turn the radio off and on now: openocd's debug settings stay until then."


def mark_incomplete(st, why):
    """A run cut short: a note in the private folder that it isn't a whole dump."""
    if st is None:
        return
    try:
        write(st.path("INCOMPLETE.txt"), ("This dump stopped before the end (%s): it isn't whole. "
                                          "Run the script again into a new folder.\n" % why).encode())
    except OSError:
        pass


def clean(text, n=60):
    return re.sub(r"[^A-Za-z0-9 ._/+()-]", "?", text.strip())[:n] or "not given"


class State:
    def __init__(self, out, args):
        self.out, self.args = out, args
        self.t0, self.utc = time.monotonic(), datetime.datetime.now(datetime.timezone.utc)
        self.sessions, self.reads, self.done, self.files = {}, {}, [], {}
        self.g, self.stop, self.bytes, self.secs = {}, None, {}, {}
        self.sysmem_sha = self.flash = self.axi = None
        self.enr = {AHB2ENR: 0, AHB4ENR: 0, APB4ENR: 0}

    def on(self, clock):
        return clock is None or bool(self.enr[clock[0]] >> clock[1] & 1)

    def path(self, name):
        return os.path.join(self.out, name)


def guard_cmds():
    return (["init"] + ["mdw 0x%08x" % a for a in (CPUID, IDCODE, OPTSR_CUR, DHCSR, DEMCR,
                                                   RCC_RSR, AHB2ENR, AHB4ENR, APB4ENR, F_SIZE)]
            + ["shutdown"])


def run_guards(st):
    pids = other_openocd()
    if pids:
        raise Refused("another openocd is running (pid %s): close it first" % ", ".join(pids))
    rc, out = openocd(guard_cmds(), "guards", st)
    m = re.search(r"^.*(Open On-Chip Debugger [^\r\n]*)", out, re.M)
    st.g["openocd"] = clean(m.group(1), 70) if m else "no version line"
    probe = st.args.probe_type
    m = re.search(PROBE_ID[probe][0], out)
    st.g["probe"] = PROBE_ID[probe][1] % m.groups() if m else "no probe line"
    alive, volt, failed = PROBE_ANSWER[probe]
    if failed in out or not re.search(alive, out):
        raise Refused("the probe isn't answering (%s): check its USB cable and driver"
                      % first_error(out))
    m = re.search(volt, out)
    if not m:
        raise Refused("the probe gave no target voltage")
    if not re.fullmatch(r"[0-9]+\.[0-9]+", m.group(1)):
        raise Refused("the probe gave a target voltage this script can't read (%s)"
                      % clean(m.group(1), 20))
    v = float(m.group(1))
    st.g["voltage"] = v
    if not V_MIN <= v <= V_MAX:
        raise Refused("target voltage %.2f V is outside %.1f-%.1f V: the radio is off, its "
                      "battery is flat, or the sense wire isn't on 3V3" % (v, V_MIN, V_MAX))
    reads = st.reads["guards"] = parse_reads(out)
    cpuid = word(reads, CPUID)
    if cpuid is None:
        raise Refused("the chip isn't answering (%s): check SWDIO, SWCLK and GND"
                      % first_error(out))
    if cpuid >> 24 != 0x41 or (cpuid >> 4) & 0xFFF != 0xC27:
        raise Refused("the core isn't a Cortex-M7 (CPUID 0x%08x)" % cpuid)
    idc = word(reads, IDCODE)
    if idc is None or idc & 0xFFF not in DEV_IDS:
        raise Refused("the device id isn't an STM32H74x/75x (DBGMCU_IDC %s)"
                      % ("unread" if idc is None else "0x%08x" % idc))
    if idc >> 16 not in REV_IDS:
        raise Refused("revision 0x%04x isn't one RM0433 lists" % (idc >> 16))
    optsr = word(reads, OPTSR_CUR)
    if optsr is None:
        raise Refused("the readout protection level isn't readable")
    rdp = optsr >> 8 & 0xFF
    st.g.update(cpuid=cpuid, idc=idc, optsr=optsr, rdp=rdp, level=0 if rdp == 0xAA else 1)
    fs, dh = word(reads, F_SIZE), word(reads, DHCSR)
    st.g["flash_kib"] = None if fs is None else fs & 0xFFFF
    st.g["dhcsr0"] = dh
    st.g["demcr"], st.g["rsr0"] = word(reads, DEMCR), word(reads, RCC_RSR)
    line = ("guards ok: %.2f V, Cortex-M7 r%dp%d, dev 0x%03x rev 0x%04x (%s), RDP level %d "
            "(0x%02x)" % (v, cpuid >> 20 & 0xF, cpuid & 0xF, idc & 0xFFF, idc >> 16,
                          REV_IDS[idc >> 16], st.g["level"], rdp))
    if st.g["level"]:
        st.stop = "level1"
        return line.replace("guards ok", "guards stopped")
    enr = [word(reads, a) for a in (AHB2ENR, AHB4ENR, APB4ENR)]
    if rc != 0 or dh is None or fs is None or None in enr:
        raise Refused("the chip stopped answering during the guards: %s" % first_error(out))
    if fs & 0xFFFF not in FLASH_SIZES:
        raise Refused("flash size %d KiB, not %s: another sector map, so nothing is read"
                      % (fs & 0xFFFF, " or ".join(str(k) for k in sorted(FLASH_SIZES))))
    st.enr = dict(zip((AHB2ENR, AHB4ENR, APB4ENR), enr))
    if dh & S_HALT:
        st.stop = "halted"
        return line.replace("guards ok", "guards stopped")
    return line + ", flash %d KiB" % (fs & 0xFFFF)


def reg_cmds(st):
    c = ["init", "mdw 0x%08x 3" % UID, "mdw 0x%08x %d" % (FLASH_REGS, FLASH_REG_WORDS)]
    c += ["mdw 0x%08x" % a for _, a in CORE] + ["mdw 0x%08x %d" % (RCC, RCC_WORDS)]
    if st.on(SYSCFG_EN):
        c.append("mdw 0x%08x" % SYSCFG_PKGR)
    for i in range(len(PORTS)):
        if st.on((AHB4ENR, i)):
            c += ["mdw 0x%08x %d" % (GPIO + GPIO_STEP * i + o, n) for o, n in GPIO_READS]
    return c + ["dump_image %s 0x%08x 0x%x" % (tcl(st.path("sysmem.tmp")), SYSMEM, SYSMEM_SIZE),
                "shutdown"]


def flash_cmds(st):
    sr = ["mdw 0x%08x" % a for _, a in FLASH_SR]
    return (["init"] + sr + ["dump_image %s 0x%08x 0x%x" % (tcl(st.path("flash.bin")),
                                                            FLASH_BASE,
                                                            FLASH_SIZES[st.g["flash_kib"]])]
            + sr + ["shutdown"])


def ram_cmds(st):
    return (["init"] + ["dump_image %s 0x%08x 0x%x" % (tcl(st.path("ram-%s.bin" % n)), a, size)
                        for n, a, size, clk in RAM if st.on(clk)]
            + ["mdw 0x%08x" % DHCSR, "mdw 0x%08x" % RCC_RSR, "shutdown"])


GROUPS = (("registers", reg_cmds), ("flash", flash_cmds), ("ram", ram_cmds))


def group_files(cmds):
    return [DUMP_RE.fullmatch(c).group(1) for c in cmds if c.startswith("dump_image ")]


def run_group(st, name, cmds):
    files = group_files(cmds)
    t0 = time.monotonic()
    try:
        rc, out = openocd(cmds, name, st)
        if rc != 0:
            raise RunError("%s: openocd stopped: %s" % (name, first_error(out)))
        reads = parse_reads(out)
        for c in cmds:
            m = MD_RE.fullmatch(c)
            if m and words_at(reads, int(m.group(2), 16), int(m.group(3) or 1)) is None:
                raise RunError("%s: the read at 0x%s is missing from openocd's output"
                               % (name, m.group(2)))
            m = DUMP_RE.fullmatch(c)
            if m and (not os.path.isfile(m.group(1))
                      or os.path.getsize(m.group(1)) != int(m.group(3), 16)):
                raise RunError("%s: %s is missing or short" % (name, os.path.basename(m.group(1))))
    except BaseException:      # Ctrl-C and any other error too: no part-read file stays
        for f in files:
            if os.path.exists(f):
                os.remove(f)
        raise
    st.reads[name], st.secs[name] = reads, time.monotonic() - t0
    st.bytes[name] = sum(4 * len(v) if w == 4 else len(v) for _, w, v in reads)
    for f in files:
        os.chmod(f, 0o600)
        st.bytes[name] += os.path.getsize(f)
        if f.endswith("sysmem.tmp"):   # ST's code: its hash only, never kept
            with open(f, "rb") as fh:
                st.sysmem_sha = hashlib.sha256(fh.read()).hexdigest()
            os.remove(f)
        else:
            st.files[os.path.basename(f)] = f
    st.done.append(name)


def in_git(path):
    p = os.path.abspath(path)
    while True:
        if os.path.exists(os.path.join(p, ".git")):
            return p
        parent = os.path.dirname(p)
        if parent == p:
            return None
        p = parent


def home():
    return os.path.join(os.path.expanduser("~"), "openpmr-hw-dump")


def out_folder(args, utc):
    out = os.path.abspath(args.out or os.path.join(home(), utc.strftime("%Y%m%dT%H%M%SZ")))
    repo = in_git(out)
    if repo:
        raise Refused("the output folder %s is inside the git work tree %s: the dump holds "
                      "the radio's firmware and settings, so pick a folder outside it" % (out, repo))
    if os.path.lexists(out):
        raise Refused("the output folder %s already exists: nothing is written over" % out)
    tcl(out)
    return out


def make_folder(st):
    parent = os.path.dirname(st.out)
    if not os.path.isdir(parent):
        os.makedirs(parent, 0o700)
    os.mkdir(st.out, 0o700)
    write(st.path(".gitignore"), b"*\n")


def write(path, data):
    """A new file, whole or not at all: written in binary mode under a .part name, then
    renamed after a good close. Never writes over a file."""
    part = "%s.%s.part" % (path, secrets.token_hex(4))
    fd = os.open(part, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        if os.path.lexists(path):
            raise FileExistsError("%s exists: nothing is written over" % os.path.basename(path))
        os.rename(part, path)
    except BaseException:
        if os.path.lexists(part):
            os.remove(part)
        raise


KEY_BAD = "not made: the unit key in ~/openpmr-hw-dump isn't 32 bytes"


def unit_key():
    """This computer's key for the keyed hashes, made on first use; None if it's damaged."""
    os.makedirs(home(), 0o700, exist_ok=True)
    path = os.path.join(home(), "unit-key")
    if not os.path.exists(path):
        write(path, secrets.token_bytes(32))
    with open(path, "rb") as f:
        key = f.read()
    return key if len(key) == 32 else None


def unit_tag(uid):
    key = unit_key()
    if key is None:
        return KEY_BAD
    return hmac.new(key, struct.pack("<3I", *uid), hashlib.sha256).hexdigest()[:12]


def script_id():
    here = os.path.abspath(__file__)
    with open(here, "rb") as f:
        h = hashlib.sha256(f.read()).hexdigest()[:12]
    return "file sha256 %s" % h     # never a commit: a copy may sit in the tester's own repository


def hx(v, n=8):
    return "not read" if v is None else "0x%0*x" % (n, v)


def bits(v, names):
    return [n for b, n in names if v >> b & 1]


def area(v, base):
    lo, hi = v & 0xFFF, v >> 16 & 0xFFF
    if lo > hi:
        return "none"
    return "0x%08x-0x%08x" % (base + 256 * lo, base + 256 * hi + 255)


def guard_fields(st):
    g = st.g
    idc = g["idc"]
    missing = [n for n, _ in GROUPS if n not in st.done]
    f = [("format", FORMAT), ("script", script_id()),
         ("utc", st.utc.strftime("%Y-%m-%d %H:%M:%S")),
         ("seconds", "%.1f" % (time.monotonic() - st.t0)), ("openocd", g["openocd"]),
         ("probe", g["probe"]), ("voltage", "%.2f V" % g["voltage"]),
         ("complete", "yes" if not missing else "no: %s not read" % ", ".join(missing)),
         ("tester_model", clean(st.args.model, 20)), ("tester_board", clean(st.args.board))]
    chip = [("cpuid", hx(g["cpuid"])), ("dev_id", "0x%03x (%s)" % (idc & 0xFFF, DEV_IDS[idc & 0xFFF])),
            ("rev_id", "0x%04x (%s)" % (idc >> 16, REV_IDS[idc >> 16])),
            ("flash_kib", "not read" if g["flash_kib"] is None else str(g["flash_kib"])),
            ("rdp", "level %d (0x%02x)" % (g["level"], g["rdp"])),
            ("iwdg1_sw", str(g["optsr"] >> IWDG1_SW_BIT & 1)),
            ("swap_bank", str(g["optsr"] >> SWAP_BANK_BIT & 1)),
            ("demcr", "not read" if g.get("demcr") is None else "0x%08x" % g["demcr"])]
    return f, chip


def summary_fields(st):
    run, chip = guard_fields(st)
    halt0 = st.g["dhcsr0"] is not None and st.g["dhcsr0"] & S_HALT
    if st.stop:
        why = {"level1": "stopped after the guards: RDP level 1",
               "halted": "stopped after the guards: the core was halted"}[st.stop]
        run[7] = ("complete", "no: " + why)
        return run + chip + [("halted", "yes (at the start)" if halt0 else "no")]
    rr = st.reads.get("registers", [])
    uid = words_at(rr, UID, 3)
    run.append(("unit_tag", unit_tag(uid) if uid else "not read"))
    fr = words_at(rr, FLASH_REGS, FLASH_REG_WORDS)
    r = (lambda off: fr[off // 4]) if fr else (lambda off: None)
    boot = r(0x040)
    chip.insert(4, ("package", ("not read" if "registers" not in st.done else
                                "skipped (not clocked)" if not st.on(SYSCFG_EN) else
                                "%d (%s)" % (word(rr, SYSCFG_PKGR) & 0xF, PKG.get(
                                    word(rr, SYSCFG_PKGR) & 0xF, "all pads enabled")))))
    chip += [("boot_add0", "not read" if boot is None else "0x%08x" % ((boot & 0xFFFF) << 16)),
             ("boot_add1", "not read" if boot is None else "0x%08x" % (boot >> 16 << 16))]
    for b, base in ((1, FLASH_BASE), (2, FLASH_BASE + 8 * SECTOR)):
        o = 0x100 * (b - 1)
        wp = r(0x038 + o)
        chip.append(("wrp_bank%d" % b, "not read" if wp is None else " ".join(
            "sector %d" % (8 * (b - 1) + i) for i in range(8) if not wp >> i & 1) or "none"))
    for name, off in (("pcrop", 0x028), ("secure", 0x030)):
        for b, base in ((1, FLASH_BASE), (2, FLASH_BASE + 8 * SECTOR)):
            v = r(off + 0x100 * (b - 1))
            chip.append(("%s_bank%d" % (name, b), "not read" if v is None else area(v, base)))
    chip.append(("sysmem_sha256", st.sysmem_sha or "not read"))
    return run + chip + flash_fields(st) + stock_fields(st) + core_fields(st) + clock_fields(st) + ram_fields(st)


def flash_fields(st):
    fl = st.flash
    f = []
    for n in range(16):
        if fl is None:
            f.append(("sector_%02d" % n, "not read"))
            continue
        s = fl[n * SECTOR:(n + 1) * SECTOR]
        state = "erased" if s.count(0xFF) == SECTOR else "used"
        f.append(("sector_%02d" % n, state + (" sha256 " + hashlib.sha256(s).hexdigest() if n < 10 else "")))
    if fl is None:
        f += [(k, "not read") for k in ("app_vectors", "strings", "known_build")]
    else:
        vec = lambda o: "0x%08x: sp 0x%08x, reset 0x%08x" % ((FLASH_BASE + o,) + struct.unpack_from("<2I", fl, o))
        f.append(("app_vectors", vec(0) + "; " + vec(SECTOR)))
        f.append(("strings", find_strings(fl[:10 * SECTOR]) or "none"))
        b = BUILDS.get(app_hash(fl))
        f.append(("known_build", b["name"] if b else "unknown"))
    fr = st.reads.get("flash")
    busy, ecc = [], []
    for nth, when in ((0, "before"), (1, "after")):
        for b, a in FLASH_SR:
            v = word(fr, a, nth) if fr else None
            if v is None:
                continue
            fl_ = bits(v, SR_FLAGS)
            if fl_:
                busy.append("bank %d %s %s" % (b, when, " ".join(fl_)))
            e = [n for n in fl_ if n.endswith("ECCERR")]
            if e:
                ecc.append("bank %d %s %s" % (b, when, " ".join(e)))
    f.append(("flash_busy", "not read" if not fr else "yes: " + "; ".join(busy) if busy else "no"))
    f.append(("ecc_flags", "not read" if not fr else "; ".join(ecc) or "none"))
    return f


def app_hash(fl):
    return hashlib.sha256(fl[SECTOR:10 * SECTOR]).hexdigest()


def find_strings(data):
    hits = [(m.start(), m.group().decode()) for m in VERSION_RE.finditer(data)]
    hits += [(m.start(), m.group().decode()) for m in BRAND_RE.finditer(data)]
    return " ".join("%s@0x%06x" % (s, o) for o, s in hits[:STRINGS_MAX])


def stock_fields(st):
    b = BUILDS.get(app_hash(st.flash)) if st.flash is not None else None
    if b is None:
        return [("stock", "unknown build" if st.flash is not None else "not read")]
    ax = st.axi
    if ax is None:
        return [("stock", "%s, RAM not read" % b["name"])]
    at = lambda a, n=1: ax[a - AXI:a - AXI + n]
    exp = struct.unpack("<%dI" % EXP_WORDS, at(b["expanders"], 4 * EXP_WORDS))
    cache = at(b["eeprom_cache"], EEPROM_CACHE_SIZE)
    store = at(b["store_byte"])[0]
    return [("variant_a", str(at(b["variant_a"])[0])), ("model_id", str(at(b["model_id"])[0])),
            ("region", str(at(b["region"])[0])),
            ("expanders", " ".join("%d:%08x" % (i, w) for i, w in enumerate(exp))),
            ("eeprom_type", str(cache[0])),
            ("eeprom_in_use", "0x%02x (%s)" % (store, STORE_STATES.get(store, "not a state the stock sets"))),
            ("eeprom_cache_tag", eeprom_tag(cache))]


def eeprom_tag(cache):
    """Keyed like unit_tag, so it can't link one radio across computers."""
    key = unit_key()
    if key is None:
        return KEY_BAD
    return hmac.new(key, b"eeprom-cache\0" + cache, hashlib.sha256).hexdigest()[:12]


def core_fields(st):
    rr = st.reads.get("registers", [])
    f = [(n, hx(word(rr, a))) for n, a in CORE]
    d1 = word(st.reads.get("ram", []), DHCSR)
    halt = [w for w, v in (("at the start", st.g["dhcsr0"]), ("at the end", d1))
            if v is not None and v & S_HALT]
    f.append(("halted", "yes (%s)" % ", ".join(halt) if halt else "no" if d1 is not None
              else "no at the start; the end not read"))
    r0, r1 = st.g.get("rsr0"), word(st.reads.get("ram", []), RCC_RSR)
    why = (["DHCSR.S_RESET_ST"] if d1 is not None and d1 & S_RESET_ST else []) + (
        ["rcc_rsr 0x%08x at the start, 0x%08x at the end" % (r0, r1)]
        if None not in (r0, r1) and r0 != r1 else [])
    f.append(("reset_during", "yes (%s)" % "; ".join(why) if why else
              "not read" if d1 is None and r1 is None else "no"))
    return f


def clock_fields(st):
    rr = st.reads.get("registers", [])
    rcc = words_at(rr, RCC, RCC_WORDS)
    w = (lambda o: rcc[o // 4]) if rcc else (lambda o: None)
    f = [("rcc_cr", hx(w(0)))] + [(n, hx(w(o))) for n, o in RCC_ENR]
    bd = w(0x070)
    f.append(("rcc_bdcr", "not read" if bd is None else "0x%08x (LSE %sready)" % (bd, "" if bd & 2 else "not ")))
    f.append(("rcc_rsr", hx(w(0x0D0))))
    for i, p in enumerate(PORTS):
        base = GPIO + GPIO_STEP * i
        if "registers" in st.done and not st.on((AHB4ENR, i)):
            f.append(("gpio_" + p, "off"))
            continue
        ws = [words_at(rr, base + o, n) for o, n in GPIO_READS]
        f.append(("gpio_" + p, "not read" if None in ws else " ".join("%08x" % v for v in ws[0] + ws[1])))
    return f


def ram_fields(st):
    def one(names):
        parts = []
        for n, a, size, clk in RAM:
            if n in names:
                parts.append((n, str(size) if "ram-%s.bin" % n in st.files else
                              "skipped (not clocked)" if not st.on(clk) else "not read"))
        vals = [x for _, x in parts]
        if all(x.isdigit() for x in vals):
            return str(sum(int(x) for x in vals))
        if len(set(vals)) == 1:
            return vals[0]
        return ", ".join("%s %s" % p for p in parts)
    return [("ram_itcm", one(("itcm",))), ("ram_dtcm", one(("dtcm",))), ("ram_axi", one(("axi",))),
            ("ram_sram123", one(("sram1", "sram2", "sram3"))), ("ram_sram4", one(("sram4",))),
            ("ram_backup", one(("backup",)))]


def regs_text(st):
    lines = ["# register reads, address: value (private: holds the chip's unique id)"]
    for g in ("guards",) + tuple(n for n, _ in GROUPS):
        for a, w, vals in st.reads.get(g, []):
            lines.append("%s 0x%08x: %s" % (g, a, " ".join("%0*x" % (2 * w, v) for v in vals)))
    return "\n".join(lines) + "\n"


def write_outputs(st):
    if st.flash is None and "flash.bin" in st.files:
        with open(st.files["flash.bin"], "rb") as f:
            st.flash = f.read()
    if st.axi is None and "ram-axi.bin" in st.files:
        with open(st.files["ram-axi.bin"], "rb") as f:
            st.axi = f.read()
    fields = summary_fields(st)
    write(st.path("regs.txt"), regs_text(st).encode())
    man = {"format": FORMAT, "utc": st.utc.strftime("%Y-%m-%dT%H:%M:%SZ"),
           "groups_done": ["guards"] + st.done, "sessions": st.sessions, "files": {}}
    for name in sorted(st.files) + ["regs.txt"]:
        with open(st.path(name), "rb") as f:
            d = f.read()
        man["files"][name] = {"bytes": len(d), "sha256": hashlib.sha256(d).hexdigest()}
    write(st.path("manifest.json"), (json.dumps(man, indent=1, sort_keys=True) + "\n").encode())
    text = ["OpenPMR hardware dump summary: paste all of it into a new issue from the hardware "
            "dump template.",
            "It holds only the fields below: no firmware, calibration, settings or unique id.",
            "```"] + ["%s: %s" % kv for kv in fields] + ["```"]
    if len(text) > SUMMARY_MAX:
        raise RunError("the summary came to %d lines, over %d" % (len(text), SUMMARY_MAX))
    write(st.path("summary.md"), ("\n".join(text) + "\n").encode())
    return fields


def print_plan(args):
    class All(State):
        def on(self, clock):
            return True
    st = All(out_folder(args, datetime.datetime.now(datetime.timezone.utc)), args)
    st.g["flash_kib"] = max(FLASH_SIZES)      # the plan shows the largest known read
    say("openocd arguments: %s" % " ".join(openocd_cfg(args.probe_type)))
    for name, fn in (("guards", lambda s: guard_cmds()),) + GROUPS:
        cmds = fn(st)
        bad = [c for c in cmds if not allowed(c)]
        say("%s session (%d commands%s):" % (name, len(cmds), ", NOT ALLOWED: %s" % bad if bad else ""))
        for c in cmds:
            say("  " + c)
    say("GPIO ports, the package and SRAM1-3 and backup SRAM are read only when their clock "
          "is on. Nothing above writes to the radio. %s. Nothing was sent." % CONNECT_WRITES)
    return 0


def parse(argv):
    ap = argparse.ArgumentParser(description="Read-only hardware dump of a PMR-171, TBR-119 or Q900.")
    ap.add_argument("--model", required=True, choices=("PMR-171", "TBR-119", "Q900", "other"))
    ap.add_argument("--board", required=True, help="the text printed on the board near the MCU")
    ap.add_argument("--radio-on-receive", action="store_true",
                    help="you have checked the list this script prints without it")
    ap.add_argument("--plan", action="store_true", help="print every openocd command; send nothing")
    ap.add_argument("--out", help="the output folder (default ~/openpmr-hw-dump/<UTC stamp>)")
    ap.add_argument("--probe-type", dest="probe_type", choices=tuple(PROBE_CFG), default="stlink",
                    help="the SWD probe: stlink (default) or jlink (a SEGGER J-Link, its VTref on 3V3)")
    return ap.parse_args(argv)


def main(argv=None):
    """Ctrl-C and any unexpected exception end with one plain line, never a traceback."""
    ctx = {}
    try:
        return run_main(argv, ctx)
    except KeyboardInterrupt:
        mark_incomplete(ctx.get("st"), "stopped by Ctrl-C")
        say("stopped: nothing more was read.")
        rc = 130
    except Exception as e:     # noqa: BLE001 -- a traceback would print the script's full path
        mark_incomplete(ctx.get("st"), "stopped by an unexpected error")
        say("error: %s" % one_line(e))
        rc = 1
    if ctx.get("connected"):
        say(TURN_OFF)
    return rc


def run_main(argv, ctx):
    args = parse(argv)
    os.umask(0o077)
    try:
        if args.plan:
            return print_plan(args)
        if not args.radio_on_receive:
            say(CHECKLIST)
            return 2
        st = State(None, args)
        st.out = out_folder(args, st.utc)
        ctx["connected"] = True
        say(run_guards(st))
    except Refused as e:
        say("refused: %s" % e)
        return 2
    except (RunError, OSError) as e:
        say("error: %s" % e)
        return 1
    rc = 0
    try:
        make_folder(st)
        ctx["st"] = st
        if st.stop == "level1":
            say("The flash is read-protected (RDP level 1): only the guard fields were read. "
                  "If the TX light is on or the screen is frozen, turn the radio off now.")
            rc = 2
        elif st.stop == "halted":
            say("check failed: the core was already halted when we connected. Turn the "
                  "radio off now; nothing more was read.")
            rc = 3
        else:
            for name, fn in GROUPS:
                try:
                    run_group(st, name, fn(st))
                except RunError as e:
                    say("error: %s. Nothing more was read; check the wires before one more try."
                          % e)
                    rc = 1
                    break
                say("%s: %d bytes in %.1f s" % (name, st.bytes[name], st.secs[name]))
        fields = dict(write_outputs(st))
        ctx.pop("st")
    except Refused as e:
        say("refused: %s" % e)
        return 2
    except (RunError, OSError) as e:
        say("error: %s" % e)
        return 1
    if not rc and fields.get("halted", "no").startswith("yes"):
        say("check failed: the core was halted at the end of the read. Turn the radio off now.")
        rc = 3
    if fields.get("reset_during", "").startswith("yes"):
        say("The radio reset during the read: the dumps may not match one another.")
    say("private dump (your backup; never post it): %s" % st.out)
    say("summary to post: %s" % st.path("summary.md"))
    say(TURN_OFF)
    return rc


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""SWD test rows for the PMR-171 (STM32H743) through openocd and an ST-Link V2
(the default) or, with --probe-type jlink, a SEGGER J-Link.

One row per call: python3 -I tools/swd/run.py <row> [options]. The guards run
first, in their own openocd session; then the row runs in a second one. Read
rows never halt the core. Write rows need --write and touch only flash sectors
1-13. Reset rows (dtcm-reset, iwdg-reset, fault-ignore, core-state) need --reset: they halt and
restart the core and write only the RAM and core and peripheral registers that
chanstore-reread's device checks 3-5 name, never flash, option bytes or the EEPROM. A summary of at most 20 lines goes to stdout, the full record to
$STOCK_RE_DIR/swd/runs/<UTC time>-<row>.txt (STOCK_RE_DIR default ~/Work/pmr171-re). See docs/device-runs.md.
eeprom-cache saves the stock's RAM copy of its serial EEPROM next to its record
(<UTC time>-eeprom-cache.bin) and prints only its size, its SHA-256, the store byte and
the header's type.
core-state reads the core, SysTick, SPI2, three RCC registers and the heartbeat, then
halts only to read pc, lr, xPSR and primask, and resumes; given the image's ELF it reads
uwTick at its symbol and names the PC's function and line.

Exit codes: 0 done and checked, 1 openocd or run error, 2 refused (a guard or
an argument), 3 the row ran and a check failed.
"""

import argparse
import atexit
import contextlib
import datetime
import glob
import hashlib
import os
import random
import re
import shutil
import signal
import struct
import subprocess
import importlib.util
import sys
import tempfile
import threading
import time
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import stockaddrs  # noqa: E402
import testguard  # noqa: E402

FLASH_BASE = 0x08000000
SECTOR = 0x20000                       # 128 KiB, 16 sectors, two banks of 8
BANK2 = 0x08100000
FLASH_END = FLASH_BASE + 16 * SECTOR
WRITE_LO = FLASH_BASE + 1 * SECTOR     # sector 1: the first we may write
WRITE_HI = FLASH_BASE + 14 * SECTOR    # end of sector 13 (exclusive)
APP_LO = WRITE_LO                      # the stock app: sectors 1-9
APP_HI = FLASH_BASE + 10 * SECTOR
STORE_LO, STORE_HI = APP_HI, FLASH_END # sectors 10-15: the stock's stores and calibration
IMG_HI = FLASH_BASE + 12 * SECTOR      # layout-11: our image (and stock V3.7.7's) may reach sector 11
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
UID_ADDR = 0x1FF1E800                 # RM0433: the 96-bit unique device ID; fix-6-1 3: which radio a store file is from
IWDG1_SW_BIT, SWAP_BANK_BIT = 4, 31    # in FLASH_OPTSR_CUR; write and reset rows need 1, 0

# reset rows: chanstore-reread's device checks 3 (DTCM over a reset), 4 (a system reset
# stops the IWDG) and 5 (BFHFNMIGN ignores a bus fault at FAULTMASK, CFSR records it)
# the fourth word is a test value at the mark's address, never WDG_MARK ("WDG1"): write rows
# would then say power off, and a normal boot would stretch a stopped IWDG
DTCM_REC, DTCM_VALS = 0x2001FF00, (0x464C5431, 0x00000001, 0xFFFFFFFE, 0x5AA5C33C)
APP_VECTOR = APP_LO + 4                # the stock app's reset vector
RCC_RSR, RMVF, SFTRSTF, IWDG1RSTF = 0x580244D0, 1 << 16, 1 << 24, 1 << 26
IWDG1_KR, AIRCR, SYSRESET = 0x58004800, 0xE000ED0C, 0x05FA0004
IWDG_KICK = "mww 0x%08x 0x0000aaaa" % IWDG1_KR  # the refresh key: a register write, never flash
RCC_CSR, LSIRDY = 0x58024474, 1 << 1
WDG_MARK = 0x31474457     # "WDG1" at 0x2001FF0C: the fault path started the IWDG (pmr171_fault.c)
CCR, CFSR, BFAR = 0xE000ED14, 0xE000ED28, 0xE000ED38
TEST_CODE, TEST_LOAD, LOCKUP_PC = 0x24070000, 0x00200000, 0xEFFFFFFE

HB_ADDR, HB_WORDS = 0x20000000, 11
DHCSR, DWT_PCSR = 0xE000EDF0, 0xE000101C   # read only, never halting: the core's state, a PC sample
HB_CORE = (["mdw 0x%08x" % DHCSR] + ["mdw 0x%08x" % DWT_PCSR] * 3)
EXCEPTIONS = {2: "NMI", 3: "HardFault", 4: "MemManage", 5: "BusFault", 6: "UsageFault",
              15: "SysTick: the stall guard, a keyed main loop held up (issue #152)"}
HB_MAGIC, HB_FAULT = 0x31373150, 0xFA17FA17
STAGES = {1: "power hold", 2: "clocks", 3: "pins", 4: "SPI2",
          5: "panel started", 6: "looping",
          # the full image (drivers/pmr171/pmr171_fault.h): the step under way
          0x10: "HAL start-up", 0x16: "clocks", 0x17: "peripherals",
          0x11: "bus and expanders", 0x12: "panel", 0x13: "PLL and receive",
          0x18: "config and channel stores", 0x14: "audio", 0x15: "main loop running"}
HB_LOOPING = (6, 0x15)  # the boot test's last stage, the full image's
# diag only (issue #153): the system exceptions EXCEPTIONS doesn't name; EXCEPTIONS wins
SYS_EXCEPTIONS = {11: "SVCall", 12: "DebugMonitor", 14: "PendSV", 15: "SysTick"}
# the boot-fault count at DTCM_REC: magic, n, ~n (pmr171_fault.c count_get: n past 99 is no count;
# PMR171_FAULTS_CLOSE in pmr171_fault.h: 2 in a row keep the store closed)
BF_MAGIC, BF_MAX, BF_CLOSE = DTCM_VALS[0], 99, 2

GPIO_BASE, PORTS = 0x58020000, "ABCDEFGHIJK"
RCC_AHB4ENR = 0x580244E0
EXTI_CPUPR1 = 0x58000088
MODES = ("in", "out", "af", "analog")

# the stock addresses here are V3.7.2's; stock_select() sets the build's (tools/stockaddrs.py)
EXP_CACHE, EXP_WORDS = 0x24000B20, 8
SPI4_TABLE, SPI4_ENTRIES = 0x24000CA4, 8      # 24-byte entries, 6 words each
SPI2_REGS = 0x40003800                        # CR1, CR2, CFG1, CFG2
STOCK_BYTES = [0x2405D3A0 + 0x5CF, 0x2405D3A0 + 0x5A2, 0x2405D3A0 + 0x5BD,
               0x2405E1EC, 0x24016F8C]
# the stock's config store (UHSDR's, on its serial EEPROM; eeprom-guard-2 report). The
# store byte is 0x00 while settings go straight to the chip (the steady state after boot,
# 0x0806e1a0) and 0xAA while a save (0x0804a440) works in the RAM copy of the chip's first
# 0x49A bytes; 0x05 is an error, 0xFF the flash store. The copy (0x0806e200) is made only
# at a save, from the 0x00 state, and sets byte 0 to the EEPROM type and byte 1 to 0x00.
STORE_BYTE = 0x2405D3A0 + 0x24E
STORE_OK = {0x00: "settings go to the chip", 0xAA: "a save is using the copy"}
STORE_BAD = {0x05: "the store's error state", 0xFF: "the flash store, no EEPROM in use"}
# the types the probe table at 0x080eb2a4 marks usable: the only ones that reach 0x00
EEPROM_TYPES, HEADER_STORE = (13, 15, 16, 17, 18, 19), 0x00
EEPROM_CACHE, EEPROM_CACHE_SIZE = 0x2405D994, 0x49A
# save-poll: one openocd session polls the store byte and the copy's header on the running
# core (read_memory, no halt) until a save is seen (0xAA, then 0x00), then reads the copy
# twice, the store byte after (it must still be 0x00). With --power-off it keeps taking
# pairs until the target goes away or POLL_PAIRS are taken. The loop is checked against
# this text with only the folder, the cap and the pair count free (check_ops).
POLL_MS, POLL_PAIRS, POLL_CAP = 20, 100, 120
POLL_RAW = (
    "set d @D@; set t0 [clock milliseconds]; set seen 0; set n 0; "
    "while {[clock milliseconds] - $t0 < @CAP@} {"
    " if {[catch {set s [read_memory 0x%(sb)08x 8 1]; set h [read_memory 0x%(c)08x 8 2]} e]}"
    " {echo \"sp-fail [clock milliseconds] $e\"; break};"
    " echo \"sp-poll [clock milliseconds] $s $h\";"
    " if {$s != 0 && $s != 170} {break};"
    " if {$s == 170} {set seen 1};"
    " if {$seen && $s == 0} {incr n;"
    " if {[catch {dump_image \"$d/poll-$n-a.bin\" 0x%(c)08x 0x%(n)x;"
    " dump_image \"$d/poll-$n-b.bin\" 0x%(c)08x 0x%(n)x;"
    " set s2 [read_memory 0x%(sb)08x 8 1]} e]} {echo \"sp-fail [clock milliseconds] $e\"; break};"
    " echo \"sp-pair [clock milliseconds] $n $s2\";"
    " if {$n >= @PAIRS@} {break}};"
    " sleep %(ms)d}; echo \"sp-end [clock milliseconds]\""
)


def poll_forms():
    """The save-poll loop for the current store byte and copy, and the form it is checked against."""
    t = POLL_RAW % {"sb": STORE_BYTE, "c": EEPROM_CACHE, "n": EEPROM_CACHE_SIZE, "ms": POLL_MS}
    return t, re.compile(re.escape(t).replace("@D@", r"\{[^{}\[\]$;\\\n\r]+\}")
                         .replace("@CAP@", "[0-9]{1,6}").replace("@PAIRS@", "[0-9]{1,3}"))


POLL_TMPL, POLL_FORM = poll_forms()
POLL_LINE = re.compile(r"^sp-(poll|pair|fail|end) ([0-9]+)(?: (.*))?$")
PRESS = {False: "press now: long-press MENU, then long-press MENU again",
         True: "power off now: press the power key as usual"}

# receive-state reads the reports ask for (swd-reads report has the table)
SETTINGS = 0x2405D3A0                         # the stock's settings block
TUNE_BYTES = [(0x1D, "gain"), (0x1F, "A/B"), (0xB3, "mode"), (0x1E6, "+1e6"),
              (0x5CF, "var A"), (0x5A2, "var B"), (0x5BD, "+5bd")]
TUNE_WORDS = [(0x4C, "TX IF"), (0x1F8, "mode offset")]
PLL_OBJ, PLL_WORDS = 0x2405D208, 9            # words +0x04-+0x1c, bytes +0x20, +0x23
FLAG_BYTES = [0x2405E1EC, 0x2405E1ED, 0x24016F8C, 0x2400DD04, 0x2400DD0C, 0x2400DD18]
AB_SAVED = 0x30000FDD                         # the A/B setting's saved copy
SPI4_REGS = 0x40013400                        # CR1, CR2, CFG1, CFG2
KEYMAP = 0x2405D988                           # the stock's key map word, bit = key code
KEY_PORTS = "BCDEGHI"
KEY_NAMES = dict([(0, "rf"), (1, "pa"), (3, "band"), (4, "bw"), (6, "pad"), (7, "pad"),
                  (8, "af"), (10, "menu"), (15, "mode"), (17, "pad"), (18, "pad")]
                 + [(19 + d, "digit %d" % d) for d in range(10)])
ENC_SAMPLES = 1500                            # back-to-back reads of GPIOD IDR
SAI2, SAI_BLOCKS = 0x40015C00, (("A", 0x04), ("B", 0x24))   # CR1 CR2 FRCR SLOTR, no DR
DMA2_STREAMS = ((2, 0x40020440), (6, 0x400204A0))           # CR NDTR PAR M0AR
DMAMUX1_CH = ((2, 0x40020828), (6, 0x40020838))             # DMA2 streams are channels 8-15
DMAMUX_IDS = {87: "SAI1_A", 88: "SAI1_B", 89: "SAI2_A", 90: "SAI2_B"}
# what the owner sets on the radio before each row (printed first, kept in the record)
SET = {
    "tune": "stock firmware in receive, tuned to the label's frequency (7-1, 70, 145, 435, "
            "1296; add -b with the A/B setting on B)",
    "keys": "hold the key the label names (none: nothing held) through the read, 2 s",
    "encoder": "turn the encoder one detent the label's way (cw or ccw) as soon as this "
               "shows; sampling lasts about 2 s",
    "save-poll": "stock firmware running, settings as they are, probe on P6; touch nothing "
                 "until the press line shows",
    "audio": "stock firmware in receive with audio playing (label rx; tx only in the "
             "dummy-load session)",
}
# watch: one openocd session polls a set of words on the running core (read_memory, no
# halt) until --cap, or until run.py leaves a stop file after --events events; each pass
# that differs from the last is echoed with openocd's clock, with a tick every 250 ms. The
# first --settle s are the baseline: bits that change then are noisy and left out. The loop
# is checked against its set's text with only the folder, the cap and the settle free.
# keys: an event is a key map change; GPIO and EXTI bits only annotate it. keys and encoder:
# activity shorter than --min-ms is a blip, never an event. A bit changed for longer than
# --stuck-s moves to the baseline. The record keeps passes that differ in bits that aren't
# noisy, plus one a second.
WATCH_CAP, WATCH_SETTLE, WATCH_TICK_MS = 120, 5, 250
WATCH_RETRY, WATCH_RETRY_MS = 5, 20      # a failed read is tried again this often, this far apart
WATCH_MIN_MS, WATCH_STUCK_S, WATCH_LOG_MS = 100, 5, 1000
WATCH_MIN_MS_SET = {"encoder": 10}   # a detent can take under 100 ms
# the encoder's states in cycle order from rest, as (A, B): A falls first one way
ENC_CYCLE = {(1, 1): 0, (0, 1): 1, (0, 0): 2, (1, 0): 3}
WATCH_GAP_MS = {"keys": 300, "encoder": 700, "bt": 300}   # closer activity is one event
BT_BUF, BT_BUF_LEN = 0x30007420, 64                        # USART1's receive buffer
WATCH_WORDS = {                                            # (name, address, bits, mask)
    "keys": [("map", KEYMAP, 32, 0xFFFFFFFF), ("EXTI", EXTI_CPUPR1, 32, 0xFFFFFFFF)]
            + [("P" + p, GPIO_BASE + 0x400 * PORTS.index(p) + 0x10, 32, 0xFFFF)
               for p in KEY_PORTS],
    "encoder": [("PD", GPIO_BASE + 0x400 * PORTS.index("D") + 0x10, 32, 0xFFFF)],
    "bt": [("setup", 0x2405D7FA, 8, 0xFF), ("bt-audio", 0x2405D404, 8, 0x40),
           ("model", 0x2405D942, 8, 0xFF), ("exp20", 0x24000B20, 32, 0xFFFFFFFF),
           ("exp28", 0x24000B28, 32, 0xFFFFFFFF)],
}
WATCH_ACT = {
    "keys": "tap each key once (about half a second, never a hold), 2 s between, in the "
            "order sent",
    "encoder": "each knob a few steps one way, a 2 s pause, the same steps back; 2 s "
               "between knobs, in the order sent",
    "bt": "the phone steps, in the order sent",
}
BT_KNOWN = ("QV", "BAUD", "NAMA", "MICVL", "OK", "CONNECTED", "DISCONNECT")
BT_WORD = re.compile(rb"(?<![A-Za-z0-9])[A-Z]{2,12}(?![A-Za-z0-9])")


def watch_tmpl(s):
    rd = " ".join("[read_memory 0x%08x %d 1]" % (a, w) for _, a, w, _ in WATCH_WORDS[s])
    if s == "bt":
        rd += " [read_memory 0x%08x 8 %d]" % (BT_BUF, BT_BUF_LEN)
    return (
        "set w @D@; set t0 [clock milliseconds]; set last {}; set n 0; set go 0; set hb $t0; set f 0; "
        "echo \"wr-start $t0\"; "
        "while {[clock milliseconds] - $t0 < @CAP@} {"
        " if {[catch {set v [concat %s]} e]} {incr f; if {$f < %d} {"
        "echo \"wr-retry [clock milliseconds] $e\"; sleep %d; continue};"
        " echo \"wr-fail [clock milliseconds] $e\"; break}; set f 0;"
        " incr n; set t [clock milliseconds];"
        " if {$v ne $last} {echo \"wr-pass $t $n $v\"; set last $v};"
        " if {!$go && $t - $t0 >= @SETTLE@} {set go 1; echo \"wr-go $t $n\"};"
        " if {$t - $hb >= %d} {set hb $t; echo \"wr-tick $t $n\";"
        " if {[catch {file exists \"$w/stop\"} x] == 0 && $x} {break}}};"
        " echo \"wr-end [clock milliseconds] $n\"") % (rd, WATCH_RETRY, WATCH_RETRY_MS, WATCH_TICK_MS)


def watch_forms():
    return {s: re.compile(re.escape(watch_tmpl(s)).replace("@D@", r"\{[^{}\[\]$;\\\n\r]+\}")
                          .replace("@CAP@", "[0-9]{1,6}").replace("@SETTLE@", "[0-9]{1,6}"))
            for s in WATCH_WORDS}


WATCH_FORMS = watch_forms()
WATCH_LINE = re.compile(r"^wr-(start|pass|go|tick|retry|fail|end) ([0-9]+)(?: (.*))?$")

READ_FORMS = re.compile(r"init|shutdown|md[wb] 0x[0-9a-f]{8}( [0-9]{1,4})?|sleep [0-9]{1,5}"
                        r"|echo \{[^{}\[\]$;\\\n\r]*\}"
                        r"|dump_image \{[^{}\[\]$;\\\n\r]+\} 0x[0-9a-f]{8} 0x[0-9a-f]+")

READ_ROWS = ("probe", "gpio", "stock-ram", "eeprom-cache", "heartbeat", "verify-app",
             "tune", "keys", "encoder", "audio", "verify-store", "save-store", "save-poll",
             "watch", "diag", "key-code", "flash-state", "symbol", "rom-check",
             "verify-protected", "store-check", "settings-read", "relay-start")
LABEL_ROWS = ("gpio", "tune", "keys", "encoder", "audio")
WRITE_ROWS = ("restore-app", "restore-store", "restore-all", "flash-boot-test")
STORE_W_HI = FLASH_BASE + 14 * SECTOR  # restore-store: sectors 10-13, never 14 or 15
FLASH_ROWS = ("verify-app", "verify-store", "save-store", "flash-state",
              "verify-protected", "store-check", "settings-read") + WRITE_ROWS     # need RDP level 0
RESET_ROWS = ("dtcm-reset", "iwdg-reset", "fault-ignore", "core-state",
              "store-fault", "reset-run")  # need --reset, level 0
# save-store --span: (start, length, file, words, temporary name)
SPANS = {"14": (0x08000000 + 14 * 0x20000, 0x20000, "sector14.bin", "sector 14", "s14"),
         "10-13": (STORE_LO, STORE_W_HI - STORE_LO, "sectors10-13.bin", "sectors 10-13", "s10-13")}
# restore-store: what it writes, and the command a failure names (--from sets both)
_STORE_RESTORE = {"cmd": "restore-store --write", "what": "stock stores (sectors 10-13) restored"}
_APP_RESTORE = {"cmd": "restore-app --write"}   # with --keep-10-11: names the flag
_BOOT_AGAIN = {"cmd": "flash-boot-test ELF --write"}   # with --from: names the file
READ_OPS = ("init", "mdw ", "mdb ", "sleep ", "echo ", "dump_image ", "shutdown")
WRITE_OPS = READ_OPS + ("reset halt", "reset run", "flash write_image erase ",
                        "verify_image ", IWDG_KICK)
# DUAL_BANK 1: without it openocd 0.12 declares only bank 1 and every write or verify past
# 0x08100000 (sectors 8-13) does nothing ("no flash bank found", "wrote 0 bytes")
BANK_CFG = "set DUAL_BANK 1"
OPENOCD_CFG = ["-f", "interface/stlink.cfg", "-c", BANK_CFG, "-f", "target/stm32h7x.cfg",
               "-c", "gdb_port disabled", "-c", "tcl_port disabled",
               "-c", "telnet_port disabled"]
# --probe: each probe's interface arguments (the first two of OPENOCD_CFG), the line that shows
# it answered at init, its target voltage line and its open-failure text, as openocd 0.12's
# drivers print them (hla for the ST-Link; jlink.c "VTarget = %u.%03u V", "No J-Link device
# found"). The J-Link driver lists JTAG first, so it needs "transport select swd"; P6 is SWD only.
PROBE_CFG = {"stlink": ["-f", "interface/stlink.cfg"],
             "jlink": ["-f", "interface/jlink.cfg", "-c", "transport select swd"]}
PROBE_LINES = {"stlink": (r"Target voltage|STLINK", r"Target voltage: ([0-9.]+)", "open failed"),
               "jlink": (r"J-Link|VTarget", r"VTarget = ([0-9.]+) V", "No J-Link device found")}
PROBE = "stlink"
SERIAL_FORM = re.compile(r"[0-9A-Za-z]{1,40}")


def set_probe(name, serial=None):
    """Put the probe's interface arguments, and "adapter serial" if one is named, in place of the
    ST-Link's at the front of OPENOCD_CFG. stlink with no serial leaves it exactly as it was."""
    global PROBE
    PROBE = name
    OPENOCD_CFG[0:2] = PROBE_CFG[name] + (["-c", "adapter serial %s" % serial] if serial else [])


def set_swd_khz(khz):
    """Put OpenOCD's "adapter speed" right after the target file, so it overrides the file's
    clock. Keyed reads at 1000 kHz: docs/reports/fw-re-intake.md (a collaborator's unit lost
    SWD at key-up at 4 MHz and read cleanly at 1 MHz). Without it, the target file's clock."""
    i = OPENOCD_CFG.index("target/stm32h7x.cfg") + 1
    OPENOCD_CFG[i:i] = ["-c", "adapter speed %d" % khz]
GUARD_CMDS = ["init", "mdw 0x%08x" % CPUID, "mdw 0x%08x" % IDCODE,
              "mdw 0x%08x" % OPTSR_CUR, "shutdown"]
# a write row's first session: the heartbeat, fault record and DTCM words (the loader's work
# area at 0x20000000 overwrites the first two) and RCC_RSR, before the write session
WRITE_READS = ["init", "mdw 0x%08x %d" % (HB_ADDR, HB_WORDS), "mdw 0x%08x 4" % DTCM_REC,
               "mdw 0x%08x" % RCC_RSR, "shutdown"]
SUMMARY_MAX = 20
STOCK_RE = os.environ.get("STOCK_RE_DIR") or "~/Work/pmr171-re"   # the local stock-material folder
DEFAULT_RUNS = STOCK_RE + "/swd/runs"
DEFAULT_STORES = STOCK_RE + "/swd"    # holds store-<UTC stamp>/sector14.bin
S14_LO = 0x08000000 + 14 * 0x20000
PROTECTED = (0, 14, 15)   # verify-protected: the sectors no row ever writes (bootloader, store, calibration)
DEFAULT_BACKUP = STOCK_RE + "/swd/dump-*/flash_2M.bin"


def dtcm_cmds(bp=None):
    """Check 3. Pass 1: write the record, reset, 3 s of the stock, read it. Pass 2 (only if
    pass 1 differs): the same with a hardware breakpoint at the app's reset vector."""
    w = ["mww 0x%08x 0x%08x" % (DTCM_REC + 4 * i, v) for i, v in enumerate(DTCM_VALS)]
    rd, mark = "mdw 0x%08x 4" % DTCM_REC, "mdw 0x%08x" % (DTCM_REC + 12)
    if bp is None:
        return (["init", "mdw 0x%08x" % APP_VECTOR, "halt", mark] + w
                + ["reset run", "sleep 3000", "halt", rd, "resume", "shutdown"])
    return (["init", "halt", mark, "bp 0x%08x 2 hw" % bp] + w
            + ["reset run", "sleep 3000", "halt", "reg pc", rd, "rbp 0x%08x" % bp,
               "resume", "shutdown"])


def iwdg_cmds(kr):
    """Check 4: clear the reset flags (RMVF set then clear), start the IWDG only if kr,
    a system reset through AIRCR, 3 s, read RCC_RSR, then make sure the core runs."""
    return (["init", "halt", "mww 0x%08x 0x%08x" % (RCC_RSR, RMVF),
             "mww 0x%08x 0x00000000" % RCC_RSR]
            + (["mww 0x%08x 0x0000cccc" % IWDG1_KR, "mdw 0x%08x" % RCC_CSR] if kr else [])
            + ["mww 0x%08x 0x%08x" % (AIRCR, SYSRESET), "sleep 3000",
               "mdw 0x%08x" % RCC_RSR] + (["mdw 0x%08x" % RCC_CSR] if kr else [])
            + ["halt", "resume", "shutdown"])


# check 5: ldr r0,[r1] then b . in AXI SRAM, r1 at a reserved address, FAULTMASK set,
# CCR.BFHFNMIGN set, one step; CFSR read before and after; a reset puts all of it back
FAULT_CMDS = ["init", "halt", "mdw 0x%08x" % CFSR, "mwh 0x%08x 0x6808" % TEST_CODE,
              "mwh 0x%08x 0xe7fe" % (TEST_CODE + 2), "reg r1 0x%08x" % TEST_LOAD,
              "reg faultmask 1", "mmw 0x%08x 0x00000100 0" % CCR,
              "reg pc 0x%08x" % TEST_CODE, "step", "reg pc", "mdw 0x%08x" % CFSR,
              "mdw 0x%08x" % BFAR, "reset run", "shutdown"]
# store-fault (store-v2-review-2 finding 4): pmr171_fault.c's DTCM words. [0]-[2] the fault count
# (magic, n, ~n), [4] the store's mark, [5]-[6] the store's fault count (n, ~n)
STORE_MARK, FAULT_MAGIC = 0x53544F52, 0x464C5431
SF_SYM = "Pmr171Chan_Init"   # a stop in the boot's store step (stage 0x18): thread mode, boot not done
SF_WAIT_MS, SF_SETTLE_MS = 30000, 3000


def store_fault_cmds(stop, entry):
    """Stop at `stop` from a reset, set the store's mark, fetch from a reserved address (a bus
    fault in thread mode, which the fault path counts as the store's), then stop at the app's
    reset vector `entry` after the fault path's restart and read the words the restart left."""
    rd = "mdw 0x%08x 8" % DTCM_REC
    return ["init", "halt", "bp 0x%08x 2 hw" % stop, "reset run", "wait_halt %d" % SF_WAIT_MS,
            "reg pc", rd, "rbp 0x%08x" % stop, "mww 0x%08x 0x%08x" % (DTCM_REC + 16, STORE_MARK),
            rd, "bp 0x%08x 2 hw" % entry, "reg pc 0x%08x" % TEST_LOAD, "resume",
            "sleep %d" % SF_SETTLE_MS, "halt", "reg pc", rd, "mdw 0x%08x" % RCC_RSR,
            "rbp 0x%08x" % entry, "resume", "shutdown"]


RESET_RUN_CMDS = ["init", "reset run", "shutdown"]   # reset-run: tools/usbctl's L5 and its last TX backstop
RESET_ALLOWED = {
    "store-fault": {c for c in store_fault_cmds(APP_LO, APP_LO) if not c.startswith(("bp ", "rbp "))},
    "reset-run": set(RESET_RUN_CMDS),
    "dtcm-reset": set(dtcm_cmds()) | {c for c in dtcm_cmds(APP_LO)
                                      if not c.startswith(("bp ", "rbp "))},
    "iwdg-reset": set(iwdg_cmds(False)) | set(iwdg_cmds(True)),
    "fault-ignore": set(FAULT_CMDS),
}
# rom-check and rom-dfu (usb-cable's device test 1): the chip's ROM updater (DFU, 0483:df11)
# over USB-C. On 0x99 at SRAM4's start the stock bootloader clears the mark and jumps to the ROM
# at 0x1FF09800, only when the ROM's first word (its stack pointer) is in 0x24000000-0x24100000.
ROM_BASE, ROM_END, ROM_ENTRY = 0x1FF00000, 0x1FF20000, 0x1FF09800
ROM_SP_LO, ROM_SP_HI = 0x24000000, 0x24100000
ROM_MARK, ROM_GO = 0x38000000, 0x99     # SRAM4 (RAM): rom-dfu writes nothing else
GPIOA = 0x58020000
PA9_REGS = ((0x00, "MODER"), (0x10, "IDR"), (0x14, "ODR"), (0x24, "AFRH"))
PA9_READS = ["mdw 0x%08x" % (GPIOA + o) for o, _ in PA9_REGS]
ROM_CHECK_CMDS = (["init", "mdw 0x%08x 2" % ROM_ENTRY, "mdw 0x%08x" % ROM_MARK] + PA9_READS
                  + ["shutdown"])
ROM_SETTLE_MS = 300     # after the reset: the bootloader's check and the ROM's own start
ROM_WAIT_S = 10         # the host watches for 0483:df11 this long, then leaves at once
DFU_ID = ("0483", "df11")
USB_DEVICES = "/sys/bus/usb/devices"
RAM_ROWS = ("rom-dfu", "key", "ft8-mode")   # need --write: a RAM word (rom-dfu resets too), never flash
# key: the SWD key word (the fork's pmr171_keys_glue.c, firmware/keys keys_swd_step), one word in
# SRAM4 the firmware reads once a key scan and clears once taken; its key goes in as the panel's own.
KEY_ADDR, KEY_MAGIC, KEY_WAIT_MS = 0x38000020, 0x4B59, 500
KEY_OPS = re.compile(r"init|shutdown|sleep %d|mdw 0x%08x" % (KEY_WAIT_MS, KEY_ADDR))
# ft8-mode (rx-trials-2): pmr171_ft8_mode alone (fork pmr171_ft8_glue.h: 0 off, 1 FT8, 2 FT4, 3-6 JS8, 7 WSPR,
# 8 Olivia), one byte of RAM at the ELF's address, the core running: read; with --value and --write, write,
# 500 ms, read. Without --value it only reads.
FT8_SYM, FT8_MODE_MAX, FT8_WAIT_MS = "pmr171_ft8_mode", 8, 500
FT8_OPS = re.compile(r"init|shutdown|sleep %d|mdb 0x([0-9a-f]{8}) 1|mwb 0x([0-9a-f]{8}) 0x0([0-8])" % FT8_WAIT_MS)


# nor-read (nor-flash): the SPI NOR's probe result and a dump of the whole chip, the chip read only.
# The fork's pmr171_nor_glue.c keeps pmr171_nor (its address from the running image's ELF): a 48-byte
# header (magic, probe result, JEDEC ID, sizes, the request words) and a 4 KB buffer. The row writes
# only the two request words (+24 the chip address, +28 the sequence); the firmware's main loop reads
# that chunk with 03 reads into the buffer and raises done_seq (+32). Nothing goes to the NOR or to
# flash. The dump goes under $STOCK_RE_DIR/swd/, never into a repository.
NOR_ROWS = ("nor-read",)
NOR_SYM, NOR_MAGIC, NOR_HDR, NOR_BUF = "pmr171_nor", 0x314F524E, 48, 4096
NOR_REQ_ADDR, NOR_REQ_SEQ, NOR_DONE, NOR_BUF_OFF = 24, 28, 32, 48
NOR_DIAG, NOR_DIAG_WORDS = 48 + 4096, 8   # nor-flash-2: the last failed transfer's SPI2 state
NOR_SNAP, NOR_SNAP_WORDS = 48 + 4096 + 32, 26   # nor-flash-3: the raw replies at every probe attempt
NOR_SNAP_FRAMES = (("9F", 1, 3), ("AB", 4, 1), ("90", 4, 2), ("05", 1, 1), ("03 @0", 4, 8))
NOR_SNAP_RATES = ("/4 (stock)", "/256")
NOR_SNAP_PINS = ("PG3", "PI1", "PI2", "PI3", "PD7", "PB13", "PD6", "PG7")
NOR_PULL = ("no pull", "pull-up", "pull-down", "pull ?")
NOR_FAIL = {-21: "from an interrupt", -22: "hspi2 not ready", -23: "display select PD7 low",
            -24: "HAL_SPI_Transmit failed", -25: "HAL_SPI_TransmitReceive failed"}
NOR_PIN_MODE = ("input", "output", "alternate", "analog")
NOR_BATCH, NOR_WAIT_MS, NOR_RETRY_WAIT_MS = 64, 30, 300
DEFAULT_NOR = STOCK_RE + "/swd"
NOR_FROM = {0: "no size", 1: "SFDP", 2: "JEDEC capacity code"}
REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# screen (screen-read): the panel read back over SWD with the core halted, in screen.py; RDDID
# alone with --probe; a region of at most 1024 pixels bit-banged; larger ones and the whole
# screen (no --region) through SPI2 as a half-duplex receiver on PI3.
SCREEN_ROWS = ("screen",)


def load_screen():
    spec = importlib.util.spec_from_file_location(
        "pmr171_screen", os.path.join(os.path.dirname(os.path.abspath(__file__)), "screen.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    m.PASS_FDS = RL.fds()           # its openocd holds the radio's lock too
    return m


def screen_hold(elf, sym):
    """(address, line) of the firmware's screen hold (firmware/scrhold) in elf; address None
    when no ELF is named or it lacks sym (an image before the hold): the halts as before."""
    if not elf:
        return None, "hold: none, no ELF named: halts until SPI2 is idle"
    addr, _, rc = nm_symbol(elf, sym)
    if addr is None:
        return None, "hold: %s has no %s (nm exit %s): halts until SPI2 is idle" % (elf, sym, rc)
    return addr, "hold: %s at 0x%08x, refreshed each band, ended after" % (sym, addr)


def screen_tx(elf, sym):
    """sym's address (screen.TX_SYM, or MODEL_SYM for the key lines' row) in elf: screen halts the
    core, so it reads the TX state first and at every halt, and refuses while keyed (#342).
    Refused when no ELF is named or it lacks sym: a key-up couldn't be seen."""
    if not elf:
        raise Refused("screen halts the core, so it reads the TX state (%s) first: name the running "
                      "image's ELF" % sym)
    addr, _, rc = nm_symbol(elf, sym)
    if addr is None:
        raise Refused("%s has no %s (nm exit %s): screen halts the core only when it can read the TX "
                      "state" % (elf, sym, rc))
    return addr


# the compiler's date and time in an image: the boot screen's, and uhsdr_version.h's with " - " between them
BUILD_TIME = re.compile(rb"[A-Z][a-z]{2} [ 0-9][0-9] [0-9]{4}(?: - | )[0-9]{2}:[0-9]{2}:[0-9]{2}")


def image_differs(bus, sc, elf, n=16):
    """None when the radio runs elf: the first and the last n words of its image (the vector table,
    and the end, which moves when the length does) and every build date-time string read back from
    flash as the ELF has them. Else why not: the TX record's, the model's and the hold's addresses are
    the ELF's, so another image is refused, and so is an ELF with no date-time string to tell by."""
    try:
        lo, img, _ = elf_image(elf)
    except Refused as e:
        return "can't check the radio's image against %s (%s)" % (elf, e)
    end = max(0, (len(img) - 4 * n) & ~3)
    times = {o for m in BUILD_TIME.finditer(img) for o in range(m.start() & ~3, m.end(), 4)}
    if not times:
        return "can't check the radio's image against %s (no build date-time string in it)" % elf
    offs = sorted(o for o in times | {o + 4 * k for o in (0, end) for k in range(n)} if o + 4 <= len(img))
    got = bus.exec([sc.R(lo + o) for o in offs])
    for o, v in zip(offs, got):
        want = struct.unpack_from("<I", img, o)[0]
        if v & 0xFFFFFFFF != want:
            return "the radio's image differs from %s at 0x%08x%s (0x%08x, the ELF 0x%08x)" % (
                elf, lo + o, ", its build date-time" if o in times else "", v & 0xFFFFFFFF, want)
    if len(got) != len(offs):
        return "read %d of %d words of the radio's image" % (len(got), len(offs))
    return None


def load_usbpeek():
    """tools/swd/usbpeek.py: --usb, the reads over the radio's own USB cable."""
    spec = importlib.util.spec_from_file_location(
        "pmr171_usbpeek", os.path.join(os.path.dirname(os.path.abspath(__file__)), "usbpeek.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def load_usbscreen():
    """tools/swd/usbscreen.py: screen --usb, the panel's pixels over the radio's own USB cable."""
    spec = importlib.util.spec_from_file_location(
        "pmr171_usbscreen", os.path.join(os.path.dirname(os.path.abspath(__file__)), "usbscreen.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def usb_row(args, cmds, ctx, rec):
    """symbol or diag over USB: the same commands, read by PEEK, decoded as the probe's."""
    m = load_usbpeek()
    lo, _, segs = elf_image(args.elf)
    try:
        out, line = m.read(cmds, args.port, lo, segs)
    except m.Refused as e:
        raise Refused(str(e))
    except m.Failed as e:
        raise RunError(str(e))
    rec.session(args.row + " over USB", [args.port] + cmds, 0, out)
    code, s = (decode_symbol if args.row == "symbol" else decode_diag)(parse_reads(out), ctx, rec)
    return code, [line] + s


def load_radiolock():
    """tools/radiolock.py: the one lock every program that talks to the radio holds."""
    if "openpmr_radiolock" not in sys.modules:
        spec = importlib.util.spec_from_file_location("openpmr_radiolock", os.path.join(
            os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "radiolock.py"))
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        sys.modules["openpmr_radiolock"] = m
    return sys.modules["openpmr_radiolock"]


RL = load_radiolock()


def screen_usb(args, rec):
    """screen --usb: the same picture file, read by a development image itself, the core running."""
    sc = load_screen()
    for name, off in (("probe", False), ("band", None), ("dummy", None)):
        if getattr(args, name) is not off:                   # --dummy 0 is given too
            raise Refused("--%s is the probe's read; --usb has none" % name)
    if args.out and not args.out.endswith(".png"):
        raise Refused("--out names a .png file")
    try:
        region = sc.parse_region(args.region) if args.region else (0, 0, sc.WIDTH, sc.HEIGHT)
    except sc.Refused as e:
        raise Refused(str(e))
    m = load_usbscreen()
    parts = m.strips(region)
    if args.dry_run:
        print("dry run, nothing sent\nusb %s: screen %d,%d,%d,%d in %d strip(s) of at most %d rows, %d asks"
              % ((args.port,) + region + (len(parts), m.ROWS, sum(len(m.asks(s, (1024 - m.HEAD) // 2)) for s in parts))))
        return 0, []
    t0 = time.monotonic()
    try:
        rows, again, torn = m.read(args.port, region)
    except m.Refused as e:
        raise Refused(str(e))
    except m.Failed as e:
        raise RunError(str(e))
    png = args.out
    if not png:
        os.makedirs(args.runs_dir, exist_ok=True)
        png = os.path.join(args.runs_dir, "screen-%s.png" % utc("%Y%m%dT%H%M%SZ"))
    with open(png, "wb") as f:
        f.write(sc.png_bytes(region[2], region[3], rows))
    lines = ["usb: %s, %d,%d,%d,%d in %.1f s, the core never halted" % ((args.port,) + region + (time.monotonic() - t0,)),
             "wrote %s" % png]
    if again:
        lines.append("drawn on while read, then read whole: rows %s" % m.rows_text(again))
    if torn:
        lines.append("NOT whole: drawn on in each of %d tries: rows %s (the picture has the last try)"
                     % (m.TRIES, m.rows_text(torn)))
    for ln in lines:
        rec.add(ln)
    return (1 if torn else 0), lines


def screen_row(args, rec, tmp):
    """screen's one session: guards, then screen.session through openocd's Tcl port."""
    if getattr(args, "usb", False):
        return screen_usb(args, rec)
    sc = load_screen()
    try:
        if getattr(args, "probe", False):
            region, kind = None, "probe"
        else:
            region = sc.parse_region(args.region) if args.region else (0, 0, sc.WIDTH, sc.HEIGHT)
            kind = sc.kind_of(region)
        if args.out and not args.out.endswith(".png"):
            raise Refused("--out names a .png file")
        frames = sc.plan(kind, region)
        rows = getattr(args, "band", None) or sc.BAND_ROWS
        regions = sc.band_regions(region, rows) if kind == "frame" else [region]
        n = sum(sc.op_count(kind, r) for r in regions)
        hold, hold_line, tx = None, "hold: off (--no-hold): halts until SPI2 is idle", None
        if kind != "frame":
            hold_line = None
        elif not getattr(args, "no_hold", False):
            hold, hold_line = screen_hold(getattr(args, "elf", None), sc.HOLD_SYM)
        if hold_line:
            print(hold_line)
        if args.dry_run:
            print("dry run, nothing sent")
            print("screen %s: the radio's image is the ELF's; TX off at the start, before each band and first in each halt (the "
                  "model's TX key lines low, PB1 and PA9 on the PMR-171, and %s not keyed), else refused, a halt resumed at once; "
                  "halt; guard (panel DMA off, SPI2 off or idle, PB13, PG3, PD6, PG7 "
                  "high, pin modes; PD7 held low if the firmware left it low; a frame band only on an idle bus: SPE 0, a stale receive FIFO drained, PD7 high; else resume, a random wait, retry, up to %d tries); frames %s, %d register accesses; "
                  "restore and read back; resume; %d halt(s). A PTT press held during a halt keys the radio when the halt ends, "
                  "up to 4 s late" % (kind, sc.TX_SYM, sc.IDLE_TRIES if kind == "frame" else sc.GUARD_TRIES, ", ".join(
                      "0x%02x" % c for c, _, _ in frames), n, len(regions)))
            return 0, []
        if not args.write:
            raise Refused("screen drives PI1, PI3, PI8 and PD7 with the core halted: it needs --write")
        exe = openocd_exe()
        tx_at = screen_tx(getattr(args, "elf", None), sc.TX_SYM)
        model_at = screen_tx(args.elf, sc.MODEL_SYM)
        g, line = run_guards(rec)
        pids = other_openocd()
        if pids:
            raise Refused("another openocd started (pid %s)" % ", ".join(pids))
        bus = sc.OcdTcl(exe, OPENOCD_CFG, os.path.join(tmp, "sr-openocd.log"))
        t0 = time.monotonic()
        bands = []
        seq = random.randint(1, 0x7FFF0000)            # a request the idle word can't hold from before
        try:
            why = image_differs(bus, sc, args.elf)
            if why:
                raise Refused("%s: screen reads the TX state at the ELF's addresses, so it needs the running "
                              "image's ELF; nothing halted or written" % why)
            tx = sc.TxCheck(tx_at, sc.model_pins(bus, model_at))
            bands = sc.read_bands(bus, kind, regions, hold=hold, seq=seq, tx=tx)   # a frame: one halt a band, the core runs between
        finally:
            rc, log = bus.close()
            rec.session("screen", bus.argv, rc, log)
            if tx is not None:
                rec.add(tx.field())
            if bus.unresumed is not None:
                raise bus.unresumed
        png = None
        if region:
            png = args.out or os.path.join(os.path.expanduser(args.runs_dir),
                                           "screen-%s.png" % utc("%Y%m%dT%H%M%SZ"))
        if kind == "frame":
            ok = all(b[3] for b in bands)                  # #342: every band's restore read back as saved
            lines = sc.frame_summary(bands, args.dummy, png)
            if hold is not None:
                lines.append("hold: %d of %d bands held before the halt" % (
                    sum(1 for b in bands if b[4].get("held")), len(bands)))
        else:
            _, st, out, ok, info = bands[0]                # a region or the probe: its one session
            lines = sc.summary(kind, st, out, ok, region, args.dummy, png)
            lines.append("halt %.2f s" % info.get("halt_s", 0.0))
    except sc.Refused as e:
        raise Refused(str(e))
    except sc.ResumeFailed as e:
        if bus.late:
            raise RunError("%d resumes failed, then one at the close worked: the core runs, the read was given up"
                           % sc.RESUME_TRIES)
        with contextlib.suppress(OSError):             # a closed terminal: the record still gets it
            print("\n*** %s ***\n" % e, file=sys.stderr, flush=True)
        raise RunError(str(e))
    except sc.RunError as e:
        raise RunError(str(e))
    lines.insert(0, tx.line())                             # first: a long read's last lines are only in the record
    lines.append("%d register accesses in %.1f s" % (n, time.monotonic() - t0))
    for ln in lines:
        rec.add(ln)
    return (0 if ok else 1), [line] + lines


USB_ROWS = ("symbol", "diag")       # --usb: what a development image answers over its own cable (usbpeek.py)


class RowDone(Exception):
    """A row that ran its own sessions (nor-read): the generic flow has nothing left to do."""


def nor_header_cmds(base, snap=False):
    return ["init", "mdw 0x%08x 12" % base, "mdw 0x%08x %d" % (base + NOR_DIAG, NOR_DIAG_WORDS)] + \
        (["mdw 0x%08x %d" % (base + NOR_SNAP, NOR_SNAP_WORDS)] if snap else []) + ["shutdown"]


def decode_nor_snap(w):
    """The 26 words from 4176 (nor-flash-3): the last probe attempt's raw replies, SPI2 and the pins."""
    b = b"".join((x & M32).to_bytes(4, "little") for x in w)
    rates = []
    for r in range(2):
        rx, o, frames = b[40 + 32 * r:72 + 32 * r], 0, []
        for name, ntx, nrx in NOR_SNAP_FRAMES:
            frames.append((name, list(rx[o:o + ntx]), list(rx[o + ntx:o + ntx + nrx])))
            o += ntx + nrx
        rc = w[1 + r]
        rates.append({"rc": rc - (1 << 32) if rc >> 31 else rc, "frames": frames})
    pins = [int.from_bytes(b[24 + 2 * i:26 + 2 * i], "little") for i in range(8)]
    return {"seq": w[0], "cfg1": w[3], "cfg2": w[4], "sr": w[5], "rates": rates,
            "pins": [{"mode": p & 3, "pull": p >> 2 & 3, "af": p >> 4 & 0xF, "level": p >> 8 & 1} for p in pins]}


def nor_snap_lines(d):
    if d["seq"] == 0:
        return ["NOR raw: no snapshot taken"]
    out = ["NOR raw: %d snapshots; SPI2 before them CFG1 0x%08x, CFG2 0x%08x, SR 0x%08x" % (d["seq"], d["cfg1"], d["cfg2"], d["sr"])]
    for name, r in zip(NOR_SNAP_RATES, d["rates"]):
        fr = "; ".join("%s: %s | %s" % (n, " ".join("%02X" % x for x in c), " ".join("%02X" % x for x in a))
                       for n, c, a in r["frames"])
        out.append("NOR raw %s, rc %d%s: %s" % (name, r["rc"], " (%s)" % NOR_FAIL.get(r["rc"], "?") if r["rc"] else "", fr))
    out.append("NOR pins: " + "; ".join("%s %s %s AF%d level %d" % (n, NOR_PIN_MODE[p["mode"]], NOR_PULL[p["pull"]], p["af"], p["level"])
                                        for n, p in zip(NOR_SNAP_PINS, d["pins"])))
    return out


def decode_nor_header(w):
    """The 12 header words: a dict of the probe's result."""
    return {"magic": w[0], "probe_rc": w[1] - (1 << 32) if w[1] >> 31 else w[1],
            "jedec": [w[2] & 0xFF, w[2] >> 8 & 0xFF, w[2] >> 16 & 0xFF], "size_from": w[2] >> 24,
            "sfdp": w[3], "jedec_bytes": w[4], "size": w[5], "req_seq": w[7], "done_seq": w[8],
            "probes": w[11]}


def decode_nor_diag(w):
    """The 8 words after the buffer: the last failed transfer, as it found SPI2."""
    p = w[6]
    return {"fail": w[0] - (1 << 32) if w[0] >> 31 else w[0], "fails": w[1], "state": w[2], "err": w[3],
            "cfg1": w[4], "cfg2": w[5], "sr": w[7], "pg3_mode": p & 3, "pi2_mode": p >> 2 & 3,
            "pi2_af": p >> 4 & 0xF, "pd7": p >> 8 & 1, "pg3": p >> 9 & 1, "ipsr": p >> 16 & 0x1FF}


def nor_diag_line(d):
    if d["fails"] == 0:
        return "NOR bus: no failed transfer"
    return ("NOR bus: %d failed transfers, last %d (%s); hspi2 state %d, error 0x%x; SPI2 CFG1 0x%08x, CFG2 0x%08x, "
            "SR 0x%08x; PG3 %s, level %d; PI2 %s AF%d; PD7 level %d; IPSR %d"
            % (d["fails"], d["fail"], NOR_FAIL.get(d["fail"], "?"), d["state"], d["err"], d["cfg1"], d["cfg2"],
               d["sr"], NOR_PIN_MODE[d["pg3_mode"]], d["pg3"], NOR_PIN_MODE[d["pi2_mode"]], d["pi2_af"],
               d["pd7"], d["ipsr"]))


def nor_header_line(h):
    return ("NOR: JEDEC ID %s, size %d bytes (%s; SFDP %d, JEDEC %d), probe rc %d after %d tries"
            % (" ".join("%02X" % b for b in h["jedec"]), h["size"], NOR_FROM.get(h["size_from"], "?"),
               h["sfdp"], h["jedec_bytes"], h["probe_rc"], h["probes"]))


def nor_chunk_cmds(base, addrs, seq0, path_of, wait_ms):
    """One session: per chunk, the address, the sequence, a wait, the status words, the buffer."""
    cmds = ["init"]
    for i, a in enumerate(addrs):
        cmds += ["mww 0x%08x 0x%08x" % (base + NOR_REQ_ADDR, a),
                 "mww 0x%08x 0x%08x" % (base + NOR_REQ_SEQ, (seq0 + i + 1) & M32),
                 "sleep %d" % wait_ms, "mdw 0x%08x 4" % (base + NOR_REQ_SEQ),
                 "dump_image %s 0x%08x 0x%x" % (tcl_path(path_of(i)), base + NOR_BUF_OFF, NOR_BUF)]
    return cmds + ["shutdown"]


M32 = 0xFFFFFFFF
NOR_DUMP_FORM = re.compile(r"dump_image \{[^{}\[\]$;\\\n\r]+\} 0x([0-9a-f]{8}) 0x([0-9a-f]+)")


def check_nor_ops(base, cmds):
    """nor-read's last check: reads inside pmr171_nor, writes only to its two request words."""
    for c in cmds:
        if c in ("init", "shutdown") or re.fullmatch(r"sleep [0-9]{1,4}", c):
            continue
        m = re.fullmatch(r"mdw 0x([0-9a-f]{8})( [0-9]{1,2})?", c)
        if m:
            a, n = int(m.group(1), 16), int(m.group(2) or 1)
            if base <= a and a + 4 * n <= base + NOR_HDR:
                continue
            if (a == base + NOR_DIAG and n <= NOR_DIAG_WORDS) or (a == base + NOR_SNAP and n <= NOR_SNAP_WORDS):
                continue
        m = re.fullmatch(r"mww 0x([0-9a-f]{8}) 0x[0-9a-f]{8}", c)
        if m and int(m.group(1), 16) in (base + NOR_REQ_ADDR, base + NOR_REQ_SEQ):
            continue
        m = NOR_DUMP_FORM.fullmatch(c)
        if m and int(m.group(1), 16) == base + NOR_BUF_OFF and int(m.group(2), 16) == NOR_BUF:
            continue
        raise Refused("internal: %r: row nor-read reads pmr171_nor and writes only its request words"
                      % c[:80])


def nor_chunk_status(reads, base, n, seq0):
    """Per chunk of a session: (done, read rc, length) and whether it holds its data."""
    out = []
    for i in range(n):
        w = words_at(reads, base + NOR_REQ_SEQ, 4, nth=i)
        seq = (seq0 + i + 1) & M32
        ok = w is not None and w[0] == seq and w[1] == seq and w[2] == 0
        out.append((ok, w[3] if ok else 0))
    return out


def nor_out_path(nor_dir, jedec):
    d = os.path.realpath(os.path.expanduser(nor_dir))
    if d == REPO_ROOT or d.startswith(REPO_ROOT + os.sep):
        raise Refused("the NOR dump goes outside the repository (%s is in it)" % d)
    return os.path.join(d, "nor-%s-%s.bin" % (utc("%Y%m%dT%H%M%SZ"), "".join("%02x" % b for b in jedec)))


def nor_read(args, rec, tmp):
    """nor-read's sessions: the header, then the chip in batches of 4 KB chunks, a failed chunk once more."""
    if not args.write and not args.dry_run:
        raise Refused("nor-read writes pmr171_nor's two request words in RAM: it needs --write")
    if not args.elf:
        raise Refused("nor-read needs the running image's ELF, for pmr171_nor's address")
    base, size, _ = nm_symbol(args.elf, NOR_SYM)
    if base is None or size < NOR_DIAG + 4 * NOR_DIAG_WORDS or not any(lo <= base and base + size <= hi for lo, hi in RAM_SPANS):
        raise Refused("%s has no pmr171_nor of %d bytes in RAM (built before nor-flash?)"
                      % (args.elf, NOR_HDR + NOR_BUF))
    nor_out_path(args.nor_dir, [0, 0, 0])         # refuses a folder in the repository before any session
    snap = size >= NOR_SNAP + 4 * NOR_SNAP_WORDS  # nor-flash-3's images: the raw snapshot
    if args.dry_run:
        return 0, ["dry run, nothing sent", "header: " + "; ".join(nor_header_cmds(base, snap)),
                   "chunk: " + "; ".join(nor_chunk_cmds(base, [0], 0, lambda i: "<tmp>/c.bin", NOR_WAIT_MS))]
    g, line = run_guards(rec)
    s = [line]
    if g["level"] != 0:
        raise Refused("readout protection level %d: nor-read needs level 0" % g["level"])
    cmds = nor_header_cmds(base, snap)
    check_nor_ops(base, cmds)
    _, out = openocd(cmds, 60, rec, "nor header")
    w = words_at(parse_reads(out), base, 12)
    if w is None:
        raise RunError("no read of pmr171_nor at 0x%08x: %s" % (base, first_error(out)))
    h = decode_nor_header(w)
    dw = words_at(parse_reads(out), base + NOR_DIAG, NOR_DIAG_WORDS)
    if h["magic"] != NOR_MAGIC:
        return 3, s + ["NOR probe not run (magic 0x%08x): is our firmware with the NOR glue running?" % h["magic"]]
    s.append(nor_header_line(h))
    s.append(nor_diag_line(decode_nor_diag(dw)) if dw is not None else "NOR bus: no read of the failure words")
    if snap:
        sw = words_at(parse_reads(out), base + NOR_SNAP, NOR_SNAP_WORDS)
        s += nor_snap_lines(decode_nor_snap(sw)) if sw is not None else ["NOR raw: no read of the snapshot words"]
    else:
        s.append("NOR raw: not in this image (built before nor-flash-3)")
    if h["size"] == 0:
        return 3, s + ["no size known: nothing dumped"]
    addrs = list(range(0, h["size"], NOR_BUF))
    data, seq = {}, h["done_seq"]
    for wait in (NOR_WAIT_MS, NOR_RETRY_WAIT_MS):
        todo = [a for a in addrs if a not in data]
        for k in range(0, len(todo), NOR_BATCH):
            part = todo[k:k + NOR_BATCH]
            path_of = lambda i, k=k: os.path.join(tmp, "nor-%d.bin" % (k + i))
            cmds = nor_chunk_cmds(base, part, seq, path_of, wait)
            check_nor_ops(base, cmds)
            _, out = openocd(cmds, 120 + len(part) * wait // 1000, rec, "nor chunks 0x%06x" % part[0])
            for i, (ok, n) in enumerate(nor_chunk_status(parse_reads(out), base, len(part), seq)):
                p = path_of(i)
                if ok and os.path.exists(p):
                    b = open(p, "rb").read()
                    if len(b) == NOR_BUF and n == min(NOR_BUF, h["size"] - part[i]):
                        data[part[i]] = b[:n]
            seq = (seq + len(part)) & M32
    missing = [a for a in addrs if a not in data]
    if missing:
        return 1, s + ["%d of %d chunks not read (first at 0x%06x): no dump written" % (len(missing), len(addrs), missing[0])]
    dump = b"".join(data[a] for a in addrs)
    path = nor_out_path(args.nor_dir, h["jedec"])
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(dump)
    used = sum(1 for a in range(0, len(dump), 4096) if dump[a:a + 4096].count(0xFF) != len(dump[a:a + 4096]))
    s += ["dump: %s, %d bytes, sha256 %s" % (path, len(dump), hashlib.sha256(dump).hexdigest()),
          "4 KB sectors not blank: %d of %d" % (used, (len(dump) + 4095) // 4096)]
    return 0, s


def key_word(code, long_press):
    return KEY_MAGIC << 16 | (2 if long_press else 1) << 8 | code


def key_cmds(word):
    """key: the word before, the write, a wait, the word (0: taken), then always withdrawn."""
    return ["init", "mdw 0x%08x" % KEY_ADDR, "mww 0x%08x 0x%08x" % (KEY_ADDR, word),
            "sleep %d" % KEY_WAIT_MS, "mdw 0x%08x" % KEY_ADDR, "mww 0x%08x 0x00000000" % KEY_ADDR,
            "mdw 0x%08x" % KEY_ADDR, "shutdown"]


def ft8_mode_addr(elf):
    addr, size, rc = nm_symbol(elf, FT8_SYM)
    if addr is None:
        raise Refused("%s has no %s symbol (nm exit %s)" % (elf, FT8_SYM, rc))
    if size != 1 or not any(lo <= addr < hi for lo, hi in RAM_SPANS):
        raise Refused("%s at 0x%08x, size %d: not one byte of RAM" % (FT8_SYM, addr, size))
    return addr


def ft8_mode_cmds(addr, value=None):
    rd = "mdb 0x%08x 1" % addr
    if value is None:
        return ["init", rd, "shutdown"]
    return ["init", rd, "mwb 0x%08x 0x%02x" % (addr, value), "sleep %d" % FT8_WAIT_MS, rd, "shutdown"]


def decode_ft8_mode(reads, ctx):
    a, v = ctx["ft8_addr"], ctx["value"]
    vals = [r[2][0] for r in reads if r[0] == a and r[1] == 1]
    if len(vals) != (1 if v is None else 2):
        raise RunError("ft8-mode: %d reads of 0x%08x" % (len(vals), a))
    if v is None:
        s = ["ft8-mode: %s at 0x%08x reads %d" % (FT8_SYM, a, vals[0])]
    else:
        s = ["ft8-mode: %s at 0x%08x was %d, wrote %d, reads %d" % (FT8_SYM, a, vals[0], v, vals[1])]
    if vals[0] > FT8_MODE_MAX:
        s.append("the value before is no mode (0-%d): is the running image the ELF's?" % FT8_MODE_MAX)
        return 3, s
    return (0, s) if v is None or vals[1] == v else (3, s + ["the read-back differs from the value written"])


def decode_key(reads, word):
    vals = [r[2][0] for r in reads if r[0] == KEY_ADDR]
    if len(vals) != 3:
        raise RunError("key: %d reads of 0x%08x, want 3" % (len(vals), KEY_ADDR))
    s = ["key: code %d, %s, word 0x%08x at 0x%08x" % (word & 0xFF, "long press" if word >> 8 & 0xFF == 2
                                                       else "press", word, KEY_ADDR)]
    if vals[0]:
        s.append("a word was waiting before (0x%08x): an earlier key not taken" % vals[0])
    if vals[1] == 0:
        s.append("taken: the firmware read the word and cleared it")
        return 0, s
    s.append("not taken in %d ms: withdrawn (now 0x%08x); is our firmware running?" % (KEY_WAIT_MS, vals[2]))
    return 3, s
ROM_LEAVE_CMDS = ["init", "halt", "mww 0x%08x 0x00000000" % ROM_MARK, "mdw 0x%08x" % ROM_MARK,
                  "reset run", "shutdown"]
ROM_WRITES = {"mww 0x%08x 0x%08x" % (ROM_MARK, v) for v in (ROM_GO, 0)}
ROM_OPS = re.compile(r"init|halt|reset run|shutdown|sleep [0-9]{1,5}"
                     r"|mdw 0x[0-9a-f]{8}( [0-9]{1,4})?")


def rom_enter_cmds():
    """rom-dfu's first session: halt, the mark, reset into the ROM, then at once (no 30 s:
    these reads are inside the ROM, not our app) PA9, three PC samples and the mark."""
    return (["init", "mdw 0x%08x 2" % ROM_ENTRY, "halt", "mdw 0x%08x" % ROM_MARK,
             "mww 0x%08x 0x%08x" % (ROM_MARK, ROM_GO), "mdw 0x%08x" % ROM_MARK,
             "reset run", "sleep %d" % ROM_SETTLE_MS] + PA9_READS
            + ["mdw 0x%08x" % DWT_PCSR] * 3 + ["mdw 0x%08x" % ROM_MARK, "shutdown"])


SYSTICK, ICSR, VTOR, SPI2_BASE = 0xE000E010, 0xE000ED04, 0xE000ED08, 0x40003800
RCC_CR, RCC_APB1LENR, RCC_D2CCIP1R = 0x58024400, 0x580244E8, 0x58024450
CORE_REGS = ("pc", "lr", "xPSR", "primask")
RAM_SPANS = ((0x20000000, 0x20020000), (0x24000000, 0x24080000), (0x30000000, 0x30048000),
             (0x38000000, 0x38010000))
SPI_SR_BITS = ((0, "RXP"), (1, "TXP"), (2, "DXP"), (3, "EOT"), (4, "TXTF"), (5, "UDR"),
               (6, "OVR"), (7, "CRCE"), (8, "TIFRE"), (9, "MODF"), (10, "TSERF"),
               (11, "SUSP"), (12, "TXC"), (15, "RXWNE"))
SPI123SEL = {0: "pll1_q", 1: "pll2_p", 2: "pll3_p", 3: "I2S_CKIN", 4: "per_ck"}


def core_cmds(tick=None):
    """core-state: reads only, then a halt for the core registers and a resume."""
    return (["init"] + (["mdw 0x%08x" % tick] if tick is not None else [])
            + ["mdw 0x%08x 3" % SYSTICK, "mdw 0x%08x" % ICSR, "mdw 0x%08x" % VTOR,
               "mdw 0x%08x 6" % SPI2_BASE, "mdw 0x%08x" % RCC_CR, "mdw 0x%08x" % RCC_APB1LENR,
               "mdw 0x%08x" % RCC_D2CCIP1R, "mdw 0x%08x %d" % (HB_ADDR, HB_WORDS), "halt"]
            + ["reg %s" % r for r in CORE_REGS] + ["resume", "shutdown"])


BP_FORM = re.compile(r"(?:bp (0x[0-9a-f]{8}) 2 hw|rbp (0x[0-9a-f]{8}))")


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


def check_vectors(lo, img, what):
    """An app image starts with its vector table: a stack pointer where the stock bootloader takes
    one, and a reset vector (Thumb) inside the image. Anything else is refused before an erase."""
    sp, rv = struct.unpack_from("<2I", img) if len(img) >= 8 else (0, 0)
    if not ROM_SP_LO <= sp < ROM_SP_HI:
        raise Refused("%s has no valid vector table: stack pointer 0x%08x is outside "
                      "0x%08x-0x%08x" % (what, sp, ROM_SP_LO, ROM_SP_HI))
    if not rv & 1 or not lo + 8 <= rv - 1 < lo + len(img):
        raise Refused("%s has no valid vector table: reset vector 0x%08x is not Thumb code inside "
                      "the image (0x%08x-0x%08x)" % (what, rv, lo, lo + len(img) - 1))


# store-next-3: pmr171_flash_layout (uhsdr_flash.c) in an image, just after its vectors: the store's start and end, the
# flash guard's start and end. The store starts at 0x08180000 since it moved to sectors 12-13 (CHS2), at 0x08140000 before.
STORE_NEW_LO = FLASH_BASE + 12 * SECTOR


def image_store(img):
    """Where the image keeps its settings, from its layout table; None without one (stock, a boot test)."""
    import struct
    end = struct.pack("<I", STORE_W_HI)
    at = img.find(end)
    while at >= 0:
        if at >= 12 and at % 4 == 0:
            a, b, lo = struct.unpack_from("<3I", img, at - 12)
            if lo in (STORE_LO, STORE_NEW_LO) and lo <= a < b <= STORE_W_HI and not (a | b) % SECTOR:
                return a
        at = img.find(end, at + 1)
    return None


def new_store_in(heads):
    """The sectors (12, 13) whose first 32 bytes, in order, are the header of a store newer than layout 3."""
    import struct
    return [12 + i for i, h in enumerate(heads)
            if h[:4] == struct.pack("<I", CHS_MAGIC) and struct.unpack_from("<I", h, 28)[0] == zlib.crc32(h[:28])
            and h[14] not in CHS_LAYOUTS]


OLDER = ("%s is an image from before the settings moved to sectors 12-13, and %s the new store (sector %s): it would start with "
         "the settings and keys of the day of the move, and channels it can't save; what is changed on it is dropped at the next "
         "newer image. ")
OLDER_SO = ("Nothing written. Give it its own stores (--from the sectors10-13.bin saved before the move), or name "
            "--allow-older-image")


# layout-11: an image past sector 9 goes over the settings pages of an older build (uhsdr_flash.c's receive mark opens one)
OLD_MARK = b"".join(w.to_bytes(4, "little") for w in (0x31373150, 0x726F7473, 0x76636572, 1, 0xCEC8CEAF, 0x8D908B8C, 0x899C9A8D,
                                                       0xFFFFFFFE))
OLD_KEPT = ("%s reaches sector %d, and %s settings in sectors 10-11 that never moved to the new store: it would erase the "
            "only copy. Nothing written. ")
OLD_FLASH = "Flash an image that ends in sector 9 first, and start it once"
OLD_SAVE = "Save them first (save-store --span 10-13), then run restore-app --write again"
OLD_LEFT = ("sectors 10-11 still hold the settings and keys of the day the settings moved to 12-13, all that %s or older reads, and "
            "the backup has nothing for them: left as they are, sectors 1-9 written only") % "1.0-beta1-test.13"
OLD_MOVED = ("%s reaches sector %d, and sectors 10-11 still hold the settings and keys of the day the settings moved to 12-13, all "
             "that 1.0-beta1-test.13 or older reads. Nothing written. ")
OLD_GONE = ("the settings and keys of the day of the move, in sectors 10-11, are saved in %s: going on. 1.0-beta1-test.13 or "
            "older starts on default settings after this, until restore-store --from that file")
OLD_KEEP = ". Or restore-app --keep-10-11 --write, which leaves sectors 10-11 as they are"


def unmoved(secs):
    """Sectors 10-13 whole: an older build's settings page is there and no new store that can be used: a good header over a
    damaged copy (a power cut in an erase leaves one) is not a move."""
    return any(s[:32] == OLD_MARK for s in secs[:2]) and not any(chs_header(s)[0] == 3 for s in secs[2:])


def page_there(secs):
    return any(s[:32] == OLD_MARK for s in secs[:2])


def leave_10_11(ctx):
    """restore-app planned again over sectors 1-9 only; its write session is then ctx["cmds"]."""
    img = b"".join(d for _, d, _, _ in ctx["chunks"])[:APP_HI - APP_LO]
    ctx["chunks"] = plan_chunks([(APP_LO, img)], os.path.dirname(ctx["chunks"][0][2]))
    ctx["cmds"] = write_cmds(ctx["chunks"])
    _APP_RESTORE["cmd"] = "restore-app --keep-10-11 --write"


def room_reads(files):
    return ["init"] + ["dump_image %s 0x%08x 0x%x" % (tcl_path(f), STORE_LO + i * SECTOR, SECTOR) for i, f in enumerate(files)] + ["shutdown"]


def saved_copy(store_dir, old):
    """The save-store --span 10-13 copy, whole by its .sha256, that holds exactly these sectors 10-11; or None."""
    for p in sorted(glob.glob(os.path.join(store_dir, "store-*", "sectors10-13.bin")), reverse=True):
        d = read_file(p)
        try:
            with open(p + ".sha256") as f:
                want = f.read().split()[:1]
        except OSError:
            continue
        if d is not None and len(d) == 4 * SECTOR and d[:2 * SECTOR] == old and [hashlib.sha256(d).hexdigest()] == want:
            return p
    return None


def read_heads(row, cmds, files, rec, what, size=32):
    """(the files' first size bytes each, why they couldn't be read or None)"""
    check_ops(row, cmds)
    heads = []
    try:
        rc, out = openocd(cmds, 60, rec, what)
        err = first_error(out) if rc != 0 else None
        for f in files if rc == 0 else ():
            with open(f, "rb") as fh:
                heads.append(fh.read())
        if not err and [len(h) for h in heads] != [size] * len(files):
            err = "short read"
    except (OSError, RunError) as e:
        err = str(e)
    return heads, err


def check_room(ctx, rec):
    """Before sectors 10-11 are written, by an image or by restore-app: stops when the radio's settings never moved, or
    that can't be read. restore-app goes on once save-store has a copy of the very same sectors 10-11. A page left there after
    the move is an older build's only settings: restore-app leaves it, or, when the backup's app needs the room, wants the copy."""
    secs, err = read_heads("store-check", room_reads(ctx["room"]), ctx["room"], rec, "sectors 10-13", SECTOR)
    keep = OLD_KEEP if ctx.get("keep") else ""
    if err:
        raise Refused("%s reaches sector %d, and whether the radio still has settings there couldn't be read (%s). Nothing written%s"
                      % (ctx["elf"], ctx["last"], err, keep))
    if unmoved(secs):
        if "keep" not in ctx:
            raise Refused(OLD_KEPT % (ctx["elf"], ctx["last"], "the radio has") + OLD_FLASH)
        copy = saved_copy(ctx["store_dir"], secs[0] + secs[1])
        if not copy:
            raise Refused(OLD_KEPT % (ctx["elf"], ctx["last"], "the radio has") + OLD_SAVE + keep)
        return "the settings in sectors 10-11 never moved; saved in %s: going on" % copy
    if "keep" in ctx and page_there(secs):
        if ctx["keep"]:
            leave_10_11(ctx)
            return OLD_LEFT
        copy = saved_copy(ctx["store_dir"], secs[0] + secs[1])
        if not copy:
            raise Refused(OLD_MOVED % (ctx["elf"], ctx["last"]) + OLD_SAVE)
        return OLD_GONE % copy
    return "the image reaches sector %d: no settings left to move in sectors 10-11; going on" % ctx["last"]


def older_reads(heads):
    return ["init"] + ["dump_image %s 0x%08x 0x20" % (tcl_path(f), STORE_NEW_LO + i * SECTOR)
                       for i, f in enumerate(heads)] + ["shutdown"]


def check_older(ctx, rec):
    """Before an older image is written: stops when the radio has the new store, or when that can't be read."""
    heads, err = read_heads("store-check", older_reads(ctx["heads"]), ctx["heads"], rec, "the store's headers")
    if err:
        raise Refused("%s is an image from before the settings moved to sectors 12-13, and whether the radio has the new "
                      "store couldn't be read (%s). %s" % (ctx["elf"], err, OLDER_SO))
    found = new_store_in(heads)
    if found:
        raise Refused(OLDER % (ctx["elf"], "the radio holds", " and ".join(map(str, found))) + OLDER_SO)
    return "older image: the radio has no new store in sectors 12-13; going on"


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
    if hi > IMG_HI:                            # layout-11: 12-13 are the store's, never an image's
        raise Refused("%s reaches 0x%08x: an image ends in sector 11 at most (0x%08x); 12-13 hold the settings, keys and channels"
                      % (path, hi - 1, IMG_HI - 1))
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
    check_vectors(lo, bytes(img), path)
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


STOP_SIGNALS = (signal.SIGTERM, signal.SIGINT, signal.SIGHUP)


@contextlib.contextmanager
def stop_after(title, timeout):
    """A stop signal in the block is kept until the block ends, then unwinds as on_stop does. It is kept
    before anything is said: with the terminal or pipe closed the message fails, and an error raised here
    would end openocd with the core halted (review-342-5 medium 1)."""
    got = []

    def keep(signum, frame):
        got.append(signum)
        if len(got) == 1:
            with contextlib.suppress(OSError):
                os.write(2, ("stop asked during %s: it halts the core, so run.py ends once openocd's session has "
                             "(%d s at most)\n" % (title, timeout)).encode())
    held = [s for s in STOP_SIGNALS if signal.getsignal(s) is on_stop]
    for s in held:
        signal.signal(s, keep)
    try:
        yield
    finally:
        for s in held:
            signal.signal(s, on_stop)
        if got:
            on_stop(got[0], None)


def probe_exe(name):
    """A probe program's full path, or None; in a test only its stand-in (tools/testguard.py)."""
    try:
        return testguard.exe(name)
    except testguard.Refused as e:
        raise Refused(str(e))


def hide_words(out, addr, n):
    """fix-6-5 2: out with each read line inside addr..addr+4n replaced, for the run record."""
    keep = []
    for line in out.splitlines():
        m = LINE.match(line.strip())
        keep.append("0x%s: (not recorded)" % m.group(1) if m and addr <= int(m.group(1), 16) < addr + 4 * n else line)
    return "\n".join(keep)


def openocd_exe():
    exe = probe_exe("openocd")
    if not exe:
        raise RunError("openocd not found on PATH")
    return exe


def openocd(cmds, timeout, rec, title, hide=None):
    """hide: (addr, n words) whose read is kept out of the run record (fix-6-5 2). One openocd session. One that halts the core resumes or resets it by its own last commands, so a
    stop never cuts it short (review-342-4 medium 1): openocd is in a session of its own, out of
    reach of a signal to the run's process group, and the run waits for it, then ends."""
    exe = openocd_exe()
    argv = [exe] + OPENOCD_CFG
    for c in cmds:
        argv += ["-c", c]
    halts = "halt" in cmds or "reset halt" in cmds
    try:
        with stop_after(title, timeout) if halts else contextlib.nullcontext():
            p = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True, timeout=timeout, pass_fds=RL.fds(), start_new_session=halts)
    except subprocess.TimeoutExpired as e:
        out = e.output or ""
        out = out if isinstance(out, str) else out.decode()
        rec.session(title, argv, "timeout", hide_words(out, *hide) if hide else out)
        err = RunError("openocd took longer than %d s and was stopped" % timeout)
        err.out = out
        raise err
    rec.session(title, argv, p.returncode, hide_words(p.stdout, *hide) if hide else p.stdout)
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


def unit_hash(words):
    """fix-6-1 3: the chip's unique ID as a short hash (the ID itself is never written out)."""
    return hashlib.sha256(b"".join(w.to_bytes(4, "little") for w in words)).hexdigest()[:16]


def run_guards(rec, unit=False):
    pids = other_openocd()
    if pids:
        raise Refused("another openocd is running (pid %s)" % ", ".join(pids))
    rc, out = openocd(GUARD_CMDS[:-1] + ["mdw 0x%08x 3" % UID_ADDR, "shutdown"] if unit else GUARD_CMDS,
                      60, rec, "guards", hide=(UID_ADDR, 3) if unit else None)
    v, by = None, "over the shared USB cable"
    if not os.environ.get("OPENPMR_SHARE"):                  # usbshare.py run: the radio itself answers, and there is no probe to ask
        alive, volt, failed = PROBE_LINES[PROBE]
        if failed in out or not re.search(alive, out):
            raise Refused("probe not answering: %s" % first_error(out))
        m = re.search(volt, out)
        if not m:
            raise Refused("probe gave no target voltage")
        v = float(m.group(1))
        by = "%.2f V" % v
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
    sw, swap = (optsr[0] >> IWDG1_SW_BIT) & 1, (optsr[0] >> SWAP_BANK_BIT) & 1
    g = {"voltage": v, "rdp": rdp, "level": level, "iwdg1_sw": sw, "swap_bank": swap}
    line = ("guards ok: %s, Cortex-M7 r%dp%d, dev 0x%03x rev 0x%04x (%s), "
            "RDP level %d (0x%02x), IWDG1_SW %d, SWAP_BANK %d"
            % (by, (cpuid >> 20) & 0xF, cpuid & 0xF, idc[0] & 0xFFF, idc[0] >> 16,
               DEV_IDS[idc[0] & 0xFFF], level, rdp, sw, swap))
    if unit:
        u = words_at(reads, UID_ADDR, 3)
        if u is None:
            raise Refused("the chip's unique ID (0x%08x) not readable: can't tell which radio this is" % UID_ADDR)
        g["unit"] = unit_hash(u)
    return g, line


def check_unit(path, unit, allow, rec):
    """fix-6-1 3: a store file goes back only to the radio it was saved from. save-store keeps a hash
    of the chip's unique ID beside it (FILE.unit, local only): another radio's file would bring its PA
    bias, its meter trims and its mark that the calibration is imported."""
    try:
        with open(path + ".unit") as f:
            was = f.read().split()[0]
    except (OSError, IndexError):
        was = None
    if was == unit:
        rec.add("unit %s: %s saved from this radio" % (unit, path))
        return "unit: %s was saved from this radio (chip ID hash %s)" % (os.path.basename(path), unit)
    why = ("%s.unit missing: no record of which radio it came from" % path if was is None
           else "%s was saved from another radio (chip ID hash %s, this one %s)" % (path, was, unit))
    if not allow:
        raise Refused(why + ": nothing written; --allow-other-radio writes it anyway, with that radio's calibration")
    rec.add(why + "; --allow-other-radio given")
    return why + "; --allow-other-radio given: written anyway"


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
    """chunks: (addr, data, file, readback file). Halt; then for each chunk refresh the IWDG
    (a fault may have left it running, and it counts while the loader runs), write and verify;
    read back, run. The reads come first, in a session of their own (WRITE_READS)."""
    cmds = ["init", "reset halt"]
    for addr, data, path, _ in chunks:
        check_bound(addr, len(data))
        cmds += [IWDG_KICK, "flash write_image erase %s 0x%08x bin" % (tcl_path(path), addr),
                 "verify_image %s 0x%08x bin" % (tcl_path(path), addr)]
    for addr, data, _, rb in chunks:
        cmds.append("dump_image %s 0x%08x 0x%x" % (tcl_path(rb), addr, len(data)))
    return cmds + ["reset run", "shutdown"]


DIAG_SYM, DIAG_WORDS, DIAG_MAGIC = "pmr171_diag", 16, 0x44494147   # the fork's pmr171_power_glue.h
DIAG_WORDS_RX = 18                                  # rx-sound's images: rx_set and rx_store
DIAG_WORDS_DMA = 21                                 # rx-panel-dma's: lcd_dma, lcd_dma_fb, wf_lines at +72, +76, +80
DIAG_WORDS_BK = 22                                  # nor-flash-3's: bk_seq at +84
DIAG_WORDS_SC = 23                                  # scope-blank's: scope_bad at +88
DEMOD_NAMES = {0: "USB", 1: "LSB", 2: "CW", 3: "AM", 4: "SAM", 5: "FM", 6: "DIGI", 7: "SSB stereo", 8: "IQ"}
AGC_NAMES = ("very long", "long", "slow", "medium", "fast", "off")
STORE_NAMES = {0x00: "serial EEPROM", 0x05: "error, no store", 0xAA: "RAM cache", 0xFF: "flash"}
# RCC_RSR bits by name, from the fork's CMSIS header stm32h743xx.h (RCC_RSR_*_Pos); RM0433 names
RSR_BITS = ((17, "CPURSTF"), (19, "D1RSTF"), (20, "D2RSTF"), (21, "BORRSTF"), (22, "PINRSTF"),
            (23, "PORRSTF"), (24, "SFTRSTF"), (26, "IWDG1RSTF"), (28, "WWDG1RSTF"),
            (30, "LPWRRSTF"))
MODER_NAMES = ("input", "output", "alternate", "analog")


def nm_symbol(elf, sym):
    """(address, size, nm's exit code) of sym in elf from the toolchain's nm; address None
    when the ELF has no such symbol."""
    hits, rc = nm_symbols(elf, sym)
    return (hits[0][0], hits[0][1], rc) if hits else (None, 0, rc)


def nm_symbols(elf, sym, lto=False):
    """Every (address, size) the toolchain's nm lists for sym (statics can share a name), and
    nm's exit code; lto: also sym.lto_priv.N, the name the link-time optimizer gives a static."""
    nm = shutil.which("arm-none-eabi-nm")
    if not nm:
        raise Refused("arm-none-eabi-nm not found on PATH")
    elf_symbols(elf)                                        # refuses a file that is no ARM ELF
    try:
        p = subprocess.run([nm, "-S", "--defined-only", elf], stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                           timeout=60)
    except subprocess.TimeoutExpired:
        raise Refused("arm-none-eabi-nm took longer than 60 s")
    hits = [(int(f[0], 16), int(f[1], 16)) for f in (line.split() for line in p.stdout.splitlines())
            if len(f) == 4 and (f[3] == sym or lto and re.fullmatch(re.escape(sym) + r"\.lto_priv\.[0-9]+", f[3]))]
    return hits, p.returncode


def diag_symbol(elf, sym=DIAG_SYM, words=DIAG_WORDS, need=True):
    """pmr171_diag's address (or sym's) from the toolchain's nm; refused without the symbol,
    or None when need is false."""
    addr, size, rc = nm_symbol(elf, sym)
    if addr is not None:
        if size < 4 * words:
            raise Refused("%s is %d bytes in %s, not %d" % (sym, size, elf, 4 * words))
        if addr % 4 or not any(lo <= addr and addr + 4 * words <= hi
                               for lo, hi in RAM_SPANS):
            raise Refused("%s at 0x%08x is not word-aligned RAM" % (sym, addr))
        return addr
    if not need:
        return None
    raise Refused("%s has no %s symbol (nm exit %s): not an image with the diag block"
                  % (elf, sym, rc))


# symbol: one named variable of the running image, read twice 1 s apart, no halt
SYM_DEFAULT, SYM_MAX_WORDS = "pmr171_wspr_time", 64          # 64 words unless --words asks
SYM_CAP_WORDS = 1024                                            # link-keys: 4 KiB at most, a read stays short
WSPR_TIME_MAGIC = 0x52505357                                    # pmr171_wspr_glue.h, "WSPR"
WSPR_TIME_FIELDS = ("magic", "slots", "last_ms", "worst_ms", "wall_ms", "wall_worst_ms",
                    "slice_us", "slice_worst_us", "hits", "cand", "bytes")


def symbol_span(elf, sym, offset=0, words=None, nbytes=None):
    """(address, words, first byte, bytes) of sym in elf from byte offset on: word-aligned RAM
    inside the symbol, SYM_MAX_WORDS unless words asks for more (link-keys), never past
    SYM_CAP_WORDS; bytes None. With nbytes, a byte range: the aligned words that cover it, the
    range's first byte in them and its length (any offset, any length, inside the symbol). A
    symbol under 4 bytes or not word-aligned reads whole as such a range, and one whose size
    isn't a multiple of 4 from offset on, when nothing is asked in words."""
    elf_symbols(elf)                                        # refuses a file that is no ARM ELF
    if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_.]*", sym):
        raise Refused("%r is not a symbol name" % sym)
    addr, size, rc = nm_symbol(elf, sym)
    if addr is None:
        raise Refused("%s has no %s symbol (nm exit %s)" % (elf, sym, rc))
    if nbytes is not None and words is not None:
        raise Refused("--bytes or --words, not both")
    if size <= 0:
        raise Refused("%s has size 0 in %s: nothing of its own to read" % (sym, elf))
    if nbytes is None and (addr % 4 or size < 4):         # a byte symbol: read whole
        if offset or words is not None:
            raise Refused("%s at 0x%08x is %d bytes, not a word symbol: no --offset or --words "
                          "(--bytes reads any byte range)" % (sym, addr, size))
        n = ((addr + size + 3 & ~3) - (addr & ~3)) // 4
        if n > SYM_MAX_WORDS:
            raise Refused("%s at 0x%08x, %d bytes: %d words, past the %d a byte or unaligned symbol can read "
                          "whole (--bytes reads any byte range)" % (sym, addr, size, n, SYM_MAX_WORDS))
        return symbol_bytes(sym, addr, size, 0, size)
    if nbytes is not None or words is None and size % 4:
        return symbol_bytes(sym, addr, size, offset, nbytes)
    total = max(size // 4, 1)
    if offset < 0 or offset % 4 or offset // 4 >= total:
        raise Refused("--offset 0x%x: a multiple of 4 inside %s's %d words (--bytes reads any byte range)"
                      % (offset, sym, total))
    left = total - offset // 4
    if words is None:
        n = min(left, SYM_MAX_WORDS)
    elif not 1 <= words <= min(left, SYM_CAP_WORDS):
        raise Refused("--words %d: 1 to %d (at most %d, and not past %s's end)"
                      % (words, min(left, SYM_CAP_WORDS), SYM_CAP_WORDS, sym))
    else:
        n = words
    a = addr + offset
    if addr % 4 or not any(lo <= a and a + 4 * n <= hi for lo, hi in RAM_SPANS):
        raise Refused("%s at 0x%08x is not word-aligned RAM" % (sym, addr))
    return a, n, 0, None


def symbol_bytes(sym, addr, size, offset, nbytes):
    """A byte range of sym (symbol_span): the aligned words that cover it."""
    if not 0 <= offset < size:
        raise Refused("--offset 0x%x: inside %s's %d bytes" % (offset, sym, size))
    left = size - offset
    n_b = min(left, 4 * SYM_MAX_WORDS) if nbytes is None else nbytes
    if not 1 <= n_b <= left:
        raise Refused("--bytes %d: 1 to %d (not past %s's end)" % (n_b, left, sym))
    a = addr + offset
    lo_w, hi_w = a & ~3, (a + n_b + 3) & ~3
    n = (hi_w - lo_w) // 4
    if n > SYM_CAP_WORDS:
        raise Refused("--bytes %d: %d words cover it, at most %d" % (n_b, n, SYM_CAP_WORDS))
    if not any(lo <= lo_w and hi_w <= hi for lo, hi in RAM_SPANS):
        raise Refused("%s at 0x%08x is not RAM" % (sym, addr))
    return lo_w, n, a - lo_w, n_b


def word_bytes(ws):
    """Words as read (little-endian) to their bytes in address order."""
    return b"".join(w.to_bytes(4, "little") for w in ws)


def decode_symbol(reads, ctx, rec):
    """The symbol's two reads: pmr171_wspr_time field by field, any other as words."""
    a, n, sym, off = ctx["sym_a"], ctx["sym_n"], ctx["sym"], ctx.get("sym_off", 0)
    w0, w = words_at(reads, a, n, 0), words_at(reads, a, n, 1)
    if w0 is None or w is None:
        raise RunError("the reads of %s missing in openocd output" % sym)
    rec.add("%s 0x%08x, %d words, first read: %s" % (sym, a, n, hexes(w0)))
    rec.add("%s 0x%08x, %d words, 1 s later: %s" % (sym, a, n, hexes(w)))
    if ctx.get("sym_len") is not None:
        b0, nb = ctx["sym_b0"], ctx["sym_len"]

        def pick(ws):
            return word_bytes(ws)[b0:b0 + nb]
        name = "%s%s" % (sym, "+0x%x" % off if off else "")
        if nb <= 4:                                     # a flag or a short value: both reads, and as a number
            return 0, ["symbol: %s at 0x%08x, %d byte%s (in %d word%s from 0x%08x)" % (
                name, a + b0, nb, "s" * (nb > 1), n, "s" * (n > 1), a)] + [
                "%s: %s (%d)" % (when, " ".join("%02x" % c for c in pick(ws)), int.from_bytes(pick(ws), "little"))
                for when, ws in (("first read", w0), ("1 s later", w))]
        bs = pick(w)
        head = "symbol: %s at 0x%08x, %d bytes (read as %d words from 0x%08x)" % (name, a + b0, nb, n, a)
        return 0, [head] + ["+%03x: %s" % (off + i, " ".join("%02x" % c for c in bs[i:i + 16]))
                            for i in range(0, nb, 16)]
    head = "symbol: %s%s at 0x%08x, %d words" % (sym, "+0x%x" % off if off else "", a, n)
    if sym != SYM_DEFAULT or off:
        return 0, [head] + ["+%03x: %s" % (off + 4 * i, hexes(w[i:i + 8])) for i in range(0, n, 8)]
    if n < len(WSPR_TIME_FIELDS):
        return 3, [head, "%s is %d words, not %d: an older layout" % (sym, n, len(WSPR_TIME_FIELDS))]
    f = dict(zip(WSPR_TIME_FIELDS, w))
    if f["magic"] != WSPR_TIME_MAGIC:
        return 3, [head, "no magic (0x%08x; want 0x%08x): WSPR has not been on since start, or the "
                   "ELF is not the one in flash" % (f["magic"], WSPR_TIME_MAGIC)]
    out = [head, "decodes since start: %d (%s in the 1 s between reads)"
           % (f["slots"], "one ended" if w[1] != w0[1] else "none ended")]
    out += ["%s: %d" % (k, f[k]) for k in WSPR_TIME_FIELDS[2:]]
    if f["wall_worst_ms"] > 6000:
        out.append("wall_worst_ms over 6000: a decode ran into the next slot's start")
    return 0, out


KEYLOG_SYM, KEYLOG_WORDS, KEYLOG_MAGIC = "pmr171_keylog", 4, 0x4B455953   # pmr171_keys_glue.h
KEYS_MAP_C = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                          "firmware", "keys", "keys_map.c")
KEY_CONF = {"U": "unknown", "G": "guess", "L": "likely", "S": "sure"}


def key_names(path=KEYS_MAP_C):
    """Code -> [(name, conf)] from keys_map.c's panel tables (matrix and direct inputs; the
    mic's table repeats panel codes). A name starting "?" has no name yet."""
    try:
        with open(path) as f:
            src = f.read()
    except OSError as e:
        raise Refused("can't read %s: %s" % (path, e))
    names = {}
    for m in re.finditer(r'\{\s*\d+\s*,\s*\d+\s*,\s*(\d+)\s*,\s*([A-Z])\s*,\s*"([^"]*)"\s*\}'
                         r'|\{\s*\d+\s*,\s*(\d+)\s*,\s*([A-Z])\s*,\s*"([^"]*)"\s*\}', src):
        code, conf, name = m.group(1, 2, 3) if m.group(1) else m.group(4, 5, 6)
        names.setdefault(int(code), []).append((name, conf))
    if not names:
        raise Refused("no panel keys found in %s" % path)
    return names


def key_label(code, names):
    entries = names.get(code)
    if not entries:
        return "not in the key table"
    named = [(n, c) for n, c in entries if not n.startswith("?")]
    if named:
        return " / ".join('"%s" (%s)' % (n, KEY_CONF.get(c, c)) for n, c in named)
    note = entries[0][0][1:].strip()
    return "unnamed" + (" " + note if note else "")


def decode_keylog(reads, ctx, rec):
    """pmr171_keylog read once: the last key event's code and its name, or "unnamed"."""
    a = ctx["keylog"]
    w = words_at(reads, a, ctx.get("keylog_n", KEYLOG_WORDS), 0)
    if w is None:
        raise RunError("the read of %s missing in openocd output" % KEYLOG_SYM)
    rec.add("%s 0x%08x: %s" % (KEYLOG_SYM, a, hexes(w)))
    if w[0] != KEYLOG_MAGIC:
        return 3, ["key-code: no magic (0x%08x; want 0x%08x): main has not run this image, or the "
                   "ELF is not the one in flash" % (w[0], KEYLOG_MAGIC)]
    head = "key-code: magic ok at 0x%08x" % a
    last, count, seen, names = w[1], w[2], w[3], ctx["names"]
    if not count:
        return 0, [head, "no key event since start"]
    code, kind = last & 0xFF, last >> 8 & 0xFF
    return 0, [head,
               "last key: code %d, %s press, from the %s: %s"
               % (code, {1: "short", 2: "long"}.get(kind, "kind %d" % kind),
                  "panel or mic" if last >> 16 & 1 else "link", key_label(code, names)),
               "key events since start: %d" % count,
               "codes seen: " + ", ".join("%d %s" % (c, key_label(c, names))
                                          for c in range(32) if seen >> c & 1)] + (
        ["last key timing: held %d ms, %d ms after the event before (a long about 1520 ms after its"
         " short: the line read held again at once; much later: a second press)"
         % (w[4] & 0xFFFF, w[4] >> 16)] if len(w) > 4 else [])


# relay-start: the normal image (firmware-pmr171, built with PMR171_TUNER_RELAYS) in receive: did the tuner relay
# start-up run to its end, and has the relay planner given up? Two symbols read twice 1 s apart, no halt, no write.
# pmr171_expanders is expander_t (firmware/expander/expander.h, 32 bytes since fix-26-7): byte 20 started (bit n:
# expander n took its start-up), byte 28 relays_set. expander_relays_set (expander.c) wants relays_set and rows 5
# and 6 (EXP_ROW_STROBE, EXP_ROW_LATCH) started. rly is the tuner glue's static tun_rly_t (firmware/tuner/tuner.h,
# 40 bytes): word 2 known, byte 32 tries, byte 33 failed (TUN_RLY_OK 0, _FALLBACK 1, _DEAD 2).
RSTART_EXP_WORDS, RSTART_RLY_SYM, RSTART_RLY_WORDS = 8, "rly", 10
RSTART_ROWS = 1 << 5 | 1 << 6
RSTART_FAILED = {0: "TUN_RLY_OK", 1: "TUN_RLY_FALLBACK, fell back to bypass", 2: "TUN_RLY_DEAD, stopped for good"}


def rstart_symbol(elf, sym, words, lto):
    """sym's address: listed once by nm (lto: or as sym.lto_priv.N), at least words words, word-aligned RAM."""
    hits, rc = nm_symbols(elf, sym, lto)
    if not hits:
        raise Refused("%s has no %s symbol (nm exit %s): not the normal image (firmware-pmr171) with the "
                      "tuner relays" % (elf, sym, rc))
    if len(hits) != 1:
        raise Refused("%s lists %s %d times, not once: can't tell which to read" % (elf, sym, len(hits)))
    a, n = hits[0]
    if n < 4 * words:
        raise Refused("%s is %d bytes in %s, not %d: an image before fix-26-7" % (sym, n, elf, 4 * words))
    if a % 4 or not any(lo <= a and a + 4 * words <= hi for lo, hi in RAM_SPANS):
        raise Refused("%s at 0x%08x is not word-aligned RAM" % (sym, a))
    return a


def rstart_state(e, r):
    """(started, relays_set, known, tries, failed) from one read of each symbol."""
    return e[5] & 0xFF, e[7] & 0xFF, r[2], r[8] & 0xFF, r[8] >> 8 & 0xFF


def rstart_bad(st):
    started, rset, _, _, failed = st
    bad = []
    if not rset or started & RSTART_ROWS != RSTART_ROWS:
        bad.append("the relay start-up did not run to its end (relays_set %d, rows 5 and 6 %s): no relay "
                   "position is known" % (rset, "started" if started & RSTART_ROWS == RSTART_ROWS else "not both started"))
    if failed:
        bad.append("rly.failed is %d (%s): the planner gave up on a relay write"
                   % (failed, RSTART_FAILED.get(failed, "not a TUN_RLY_ value")))
    return bad


def decode_relay_start(reads, ctx, rec):
    """Both reads must show the start-up ran to its end (expander_relays_set's test) and rly.failed clear."""
    got = []
    for nth in (0, 1):
        e = words_at(reads, ctx["exps"], RSTART_EXP_WORDS, nth)
        r = words_at(reads, ctx["rly"], RSTART_RLY_WORDS, nth)
        if e is None or r is None:
            raise RunError("the reads of %s or %s missing in openocd output" % (EXPS_SYM, RSTART_RLY_SYM))
        rec.add("%s 0x%08x, read %d: %s" % (EXPS_SYM, ctx["exps"], nth + 1, hexes(e)))
        rec.add("%s 0x%08x, read %d: %s" % (RSTART_RLY_SYM, ctx["rly"], nth + 1, hexes(r)))
        got.append(rstart_state(e, r))
    started, rset, known, tries, failed = got[1]
    out = ["relay-start: expanders started 0x%02x, relays_set %d" % (started, rset),
           "relays: known 0x%08x, rly.tries %d, rly.failed %d (%s)"
           % (known, tries, failed, RSTART_FAILED.get(failed, "not a TUN_RLY_ value"))]
    if got[0] != got[1]:
        out.append("1 s earlier: started 0x%02x, relays_set %d, known 0x%08x, rly.tries %d, rly.failed %d" % got[0])
    bad = rstart_bad(got[0]) + [b for b in rstart_bad(got[1]) if b not in rstart_bad(got[0])]
    if bad:
        return 3, out + bad
    return 0, out + ["the relay start-up ran to its end and rly.failed is clear: as expected"]


def rsr_names(v):
    names = [n for b, n in RSR_BITS if v >> b & 1]
    known = sum(1 << b for b, _ in RSR_BITS) | (1 << 16)
    if v & ~known:
        names.append("unnamed bits 0x%08x" % (v & ~known))
    return ", ".join(names) or "no reset flag set"


def decode_diag(reads, ctx, rec):
    """The diag block read twice 1 s apart: one line per item."""
    a, nw = ctx["diag"], ctx.get("diag_n", DIAG_WORDS)
    w1, w2 = words_at(reads, a, nw, 0), words_at(reads, a, nw, 1)
    if w1 is None or w2 is None:
        raise RunError("the two reads of %s missing in openocd output" % DIAG_SYM)
    rec.add("%s 0x%08x read 1: %s" % (DIAG_SYM, a, hexes(w1)),
            "%s 0x%08x read 2: %s" % (DIAG_SYM, a, hexes(w2)))
    bad = [i + 1 for i, w in enumerate((w1, w2)) if w[0] != DIAG_MAGIC]
    if bad:
        return 3, ["diag: no magic in read %s (0x%08x, 0x%08x; want 0x%08x): main has not run "
                   "this image, or the ELF is not the one in flash"
                   % (" and ".join(map(str, bad)), w1[0], w2[0], DIAG_MAGIC), hb_diag_line(reads, rec)]
    log = []
    if ctx.get("lcdlog") is not None:
        lw = words_at(reads, ctx["lcdlog"], LCDLOG_WORDS, 0)
        if lw is None:
            raise RunError("the read of %s missing in openocd output" % LCDLOG_SYM)
        rec.add("%s 0x%08x: %s" % (LCDLOG_SYM, ctx["lcdlog"], hexes(lw)))
        log = lcdlog_lines(lw)
    band = []
    for key, sym, n in (("exps", EXPS_SYM, EXPS_WORDS),
                        ("rfpd", RFPD_SYM, ctx.get("rfpd_n", RFPD_WORDS))):
        w = None
        if ctx.get(key) is not None:
            w = words_at(reads, ctx[key], n, 0)
            if w is None:
                raise RunError("the read of %s missing in openocd output" % sym)
            rec.add("%s 0x%08x: %s" % (sym, ctx[key], hexes(w)))
        band.append(w)
    rsr, bl, disp, pk = w2[1], w2[3], w2[4], (w1[5], w2[5])
    d = (w2[2] - w1[2]) & 0xFFFFFFFF
    code = disp >> 16
    return 0, [
        "diag: magic ok at 0x%08x" % a,
        # issue #153: on the reset cause's line, since the summary's 20 lines are full
        "reset cause RCC_RSR 0x%08x at main: %s; %s" % (rsr, rsr_names(rsr), hb_diag_line(reads, rec)),
        # 1500 a second: 48 kHz SAI2 frames, a DMA interrupt at each half of a 2 x 32-frame buffer
        "dim_ticks %d -> %d: %s" % (w1[2], w2[2], "went down: the image restarted between the reads"
                                    if d >= 0x80000000 else
                                    "started between the reads: %d ticks in under 1 s, not a rate; read again"
                                    % d if d and w1[2] == 0 else
                                    "moving, %d in 1 s (about 1500 expected)" % d
                                    if d else "not moving: the audio interrupt is not running"),
        "backlight 0x%08x: level %d, blanked %d, PD2 %s, PD2 mode %s"
        % (bl, bl & 0xFF, bl >> 8 & 1, "high" if bl >> 16 & 1 else "low",
           MODER_NAMES[bl >> 24 & 3]),
        "display 0x%08x: type %d, device code 0x%04x%s" % (disp, disp & 0xFFFF, code,
                                                          " (ST7789V)" if code == 0x7789 else ""),
        "power key: pressed %d -> %d, seen released %d -> %d, held %d -> %d ms; polls %d -> %d"
        % (pk[0] & 1, pk[1] & 1, pk[0] >> 8 & 1, pk[1] >> 8 & 1, (pk[0] >> 16) * 10,
           (pk[1] >> 16) * 10, w1[6], w2[6]),
        "leds 0x%08x: green PB9 %d, key light setting %d, LED level %d"
        % (w2[7], w2[7] & 1, w2[7] >> 8 & 0xFF, w2[7] >> 16 & 0xFF)] + (dma_lines(w2, rec, ctx, nw) if nw >= DIAG_WORDS_DMA else []) + bk_lines(w2, nw) + scope_lines(w2, nw) + screen_lines(w1, w2) + \
        (rx_lines(w2) if nw >= DIAG_WORDS_RX else []) + log + band_lines(*band) + store_lines(reads, ctx) + mpu_lines(reads, ctx) + dial_lines(reads, ctx) + knob_lines(reads, ctx) + js8_lines(reads, ctx) + txlast_lines(reads, ctx) + cpu_lines(reads, ctx)   # an older image: no panel DMA line


STORE_SYM, STORE_WORDS = "pmr171_store_state", 4   # misc/v_eprom/uhsdr_flash.c (rx-store; rx-keys' had 2)
STORE_STEPS = {1: "bank 2 locked", 2: "refused by the guard", 3: "erase failed", 4: "erase still busy",
               5: "word not blank", 6: "program failed", 7: "program still busy", 8: "read back differs",
               9: "read back blank, issued again", 10: "read back blank though the program ended"}
STORE_SR2 = ((17, "WRPERR"), (18, "PGSERR"), (19, "STRBERR"), (21, "INCERR"), (22, "OPERR"),
             (23, "RDPERR"), (24, "RDSERR"), (25, "SNECCERR"), (26, "DBECCERR"), (28, "CRCRDERR"))
STORE_HAL = ("WRP", "PGS", "STRB", "INC", "OPE", "RDP", "RDS", "SNECC", "DBECC")   # bank 2's codes >> 12


def store_fail_line(f, e):
    """Words 2-3: the last failed flash step, where, and bank 2's error bits then."""
    if f == 0:
        return "store failure: none since start"
    step, where = f & 0xFF, f >> 8 & 0x3FFF
    at = ("sector %d" % where if step in (3, 4) else
          "flash word %d of sector %d (0x%08x)" % (where % 4096, 10 + where // 4096,
                                                   0x08140000 + 32 * where) if step >= 5 else
          "at %d" % where)
    sr = [n for b, n in STORE_SR2 if e >> b & 1]
    if step in (8, 9, 10) and f >> 22:   # rx-readback, store-13: the first bad read, the reads made, a late end
        first = ("unreadable, SR2 %s, bus fault status 0x%02x" % (" ".join(sr) or "clear", e >> 8 & 0xFF)
                 if f >> 22 & 1 else "word %d read 0x%08x" % (f >> 23 & 7, e))
        n = f >> 26 & 0xF   # the reads made, as their bit length
        reads = ("%d read%s" % (n, "" if n == 1 else "s") if n < 2 else "16384 or more reads" if n == 15
                 else "%d-%d reads" % (1 << n - 1, (1 << n) - 1))
        how = ("passed within %s" % reads if f >> 30 & 1 else "differs after %s" % reads)
        if step == 9:   # store-13: erased on every read, no late end: issued once more
            how = "blank after %s, %s after a second issue" % (reads, "passed" if f >> 30 & 1 else "still wrong")
        if step == 10:   # store-14: the HAL's wait saw EOP, every read erased: not issued again
            how = "blank after %s though the HAL saw the program end (EOP), not issued again" % reads
        if f >> 31:
            how += ", the program ended after the HAL's wait (EOP seen late)"
        return ("store %s 0x%08x 0x%08x: read back %s, %s; first read %s"
                % ("note" if f >> 30 & 1 else "failure", f, e, how, at, first))
    hal = [n for b, n in enumerate(STORE_HAL) if e >> b & 1]
    return ("store failure 0x%08x 0x%08x: %s, %s; SR2 %s; HAL code %s"
            % (f, e, STORE_STEPS.get(step, "step %d" % step), at,
               " ".join(sr) or "clear", " ".join(hal) or "none"))


MPU_SYM, MPU_WORDS, MPU_MAGIC = "pmr171_mpu_left", 27, 0x4D   # basesw/ovi40-h7/Src/main.c MPU_Config (store-review-3)
MPU_BANK2 = (0x08100000, 0x08200000)


def mpu_region_line(r, rbar, rasr):
    """One MPU region left on by an earlier stage: base, size, memory type, and whether it covers bank 2."""
    base, size = rbar & ~0x1F & 0xFFFFFFFF, 1 << ((rasr >> 1 & 0x1F) + 1)
    tex, c, b, s = rasr >> 19 & 7, rasr >> 17 & 1, rasr >> 16 & 1, rasr >> 18 & 1
    cached = (c if tex < 2 else 0) if not tex & 4 else (c or b)
    sz = "%d MB" % (size >> 20) if size >= 1 << 20 else "%d KB" % (size >> 10) if size >= 1 << 10 else "%d B" % size
    over = base < MPU_BANK2[1] and base + size > MPU_BANK2[0]
    return ("mpu left region %d: RBAR 0x%08x RASR 0x%08x: base 0x%08x, %s, TEX %d C %d B %d S %d, %s,"
            " AP %d, XN %d, subregions off 0x%02x%s"
            % (r, rbar, rasr, base, sz, tex, c, b, s, "cached" if cached else "not cached",
               rasr >> 24 & 7, rasr >> 28 & 1, rasr >> 8 & 0xFF, "; covers bank 2" if over else ""))


LKD_SYM, LKD_WORDS, LKD_MAGIC = "pmr171_linkdiag", 48, 0x4C4B4431   # the fork's pmr171_keys_glue.h (linked-off-3: dial words 43-47)
LKD_WORDS_OLD = 35                                     # dial-own before linked-off-3: dial words 30-34
KNOB_SYM, KNOB_WORDS, KNOB_MAGIC = "pmr171_knobdiag", 16, 0x4B4E4232   # the fork's pmr171_keys_glue.h (enc-step, KNB2 from part 2)

JS8D_SYM, JS8D_WORDS, JS8D_MAGIC = "pmr171_js8diag", 12, 0x4A533831   # pmr171_js8_glue.h (fix-370)
JS8D_WORDS_ALL = 33                                    # js8-all-speeds: each speed's slots, longest slice and decode
JS8D_SPEEDS = ("Normal", "Fast", "Turbo", "Slow")


def js8_lines(reads, ctx):
    """fix-370: the JS8 slots since the submode was turned on, and every one that gave no list, by its cause."""
    if ctx.get("js8d") is None:
        return []
    n = ctx.get("js8d_n") or JS8D_WORDS
    w = words_at(reads, ctx["js8d"], n, 0)
    if w is None:
        return ["js8: the read of %s missing" % JS8D_SYM]
    if w[0] != JS8D_MAGIC:
        return ["js8: %s magic 0x%08x, not 0x%08x" % (JS8D_SYM, w[0], JS8D_MAGIC)]
    sub, slots, decoded, lost, late, dropped, cut, short, missed, hurried, cyc = w[1:12]
    if not slots:
        return ["js8: no slot yet"]
    more = []
    if n >= JS8D_WORDS_ALL:                                 # the chosen speed's own slots are in the lines above these
        read, short_, gone, one, whole = (w[i:i + 4] for i in (13, 17, 21, 25, 29))
        more = ["js8 speeds: %s heard" % ("all" if w[12] else "the chosen one alone")]
        more += ["js8 %s: %slongest slice %d cycles, longest decode %d"
                 % (JS8D_SPEEDS[i], "" if i == sub else "%d slots read, %d of them cut short, %d lost (by TX too); "
                    % (read[i], short_[i], gone[i]), one[i], whole[i]) for i in range(4) if w[12] or i == sub]
    return ["js8 %s: %d slots, %d decoded, %d lost, %d in hand; longest slice %d cycles"
            % (JS8D_SPEEDS[sub] if sub < 4 else "submode %d" % sub, slots, decoded, lost,
               max(0, slots - decoded - lost), cyc),
            "js8 lost: %d by TX, %d late (one: it was turned on in that slot), %d dropped, %d short, %d with no sample"
            ", %d with no reason; %d decodes hurried"
            % (cut, late, dropped, short, missed, max(0, lost - cut - late - dropped - short - missed), hurried)] + more


def knob_lines(reads, ctx):
    """enc-step: the knob press from the pin to a screen, and what dropped any."""
    if ctx.get("knob") is None:
        return []
    w = words_at(reads, ctx["knob"], KNOB_WORDS, 0)
    if w is None:
        return ["knob: the read of %s missing" % KNOB_SYM]
    if w[0] != KNOB_MAGIC:
        return ["knob: %s magic 0x%08x, not 0x%08x" % (KNOB_SYM, w[0], KNOB_MAGIC)]
    edges, events, held, acted, busy, full, stop, fast, chan, other, link, stepped, woke, act, hz = w[1:16]
    return ["knob: %d presses at the pin, %d events from the scan (%d held for it), %d acted on"
            % (edges, events, held, acted),
            "knob dropped: %d with another key held, %d queue full, %d too fast, %d with no reason"
            "; %d stopped a TX, %d to channel mode, %d routed nowhere; %d from the link"
            % (busy, full, fast, max(0, edges - events - busy - fast), stop, chan, other, link),
            "knob acts: %d stepped, %d woke the screen, %d other; last act %s, step %d Hz"
            % (stepped, woke, max(0, acted - stepped - woke), "none" if act == 0xff else act, hz)]


def dial_lines(reads, ctx):
    """dial-own: the radio's own knob, detent to LO write, and the main loop's longest pass."""
    if ctx.get("lkd") is None:
        return []
    n = ctx.get("lkd_n", LKD_WORDS)
    w = words_at(reads, ctx["lkd"], n, 0)
    if w is None:
        return ["dial: the read of %s missing" % LKD_SYM]
    if w[0] != LKD_MAGIC:
        return ["dial: %s magic 0x%08x, not 0x%08x" % (LKD_SYM, w[0], LKD_MAGIC)]
    d = n - 5                                                  # the dial's 5 words end the struct
    return ["dial: %d detents read, %d timed to their LO write: last %d ms, longest %d ms" % tuple(w[d:d + 4]),
            "main loop: longest pass %d ms since boot, %d ms since the link's last clear" % (w[d + 4], w[25])]


# cpu-idle: the processor's load in 1 s windows, the fork's pmr171_cpuload (firmware/cpuload/cpuload.h cpuload_t)
CPU_SYM, CPU_WORDS, CPU_MAGIC = "pmr171_cpuload", 19, 0x43505531
CPU_WORDS_BLK = 23      # audio-late (issue #153): words 19-22, the audio blocks' period, late, missed, longest gap
CPU_OVER = 0xFFFFFFFF   # pass_max: a pass longer than the counter can time (8 s)


def cpu_time(cyc, hz):
    """Cycles as time at hz: us under 10 ms, ms above; cycles when hz is not known."""
    if not hz:
        return "%d cycles" % cyc
    us = cyc * 1e6 / hz
    return "%.1f us" % us if us < 10000 else "%.1f ms" % (us / 1000.0)


def cpu_lines(reads, ctx):
    """cpu-idle: free time and the audio handler's and PendSV's shares of the last window, and the peaks."""
    if ctx.get("cpu") is None:
        return []
    w = words_at(reads, ctx["cpu"], ctx.get("cpu_n", CPU_WORDS), 0)
    if w is None:
        return ["cpu: the read of %s missing" % CPU_SYM]
    if w[0] != CPU_MAGIC:
        return ["cpu: %s magic 0x%08x, not 0x%08x: the main loop has not run a pass" % (CPU_SYM, w[0], CPU_MAGIC)]
    hz, wins, win, a, p, an, pn, passes, ash, psh, free, apk, ppk, bpk, amax, pmax, pass_max, dropped = w[1:19]
    pc = lambda v: "%.2f %%" % (v / 100.0)
    drop = "; %d windows over 8 s dropped" % dropped if dropped else ""
    if wins == 0:
        now = "cpu: %d MHz, the first window still open%s" % (hz // 1000000, drop)
    else:
        now = ("cpu: free %s in the last %s (window %d): audio handler %s in %d blocks, PendSV %s in %d entries; "
               "%d main-loop passes%s" % (pc(free), cpu_time(win, hz), wins, pc(ash), an, pc(psh), pn, passes, drop))
    out = [now,
           "cpu peaks since boot: audio %s, PendSV %s, both %s; longest audio block %s, longest PendSV %s, "
           "longest main-loop pass %s" % (pc(apk), pc(ppk), pc(bpk), cpu_time(amax, hz), cpu_time(pmax, hz),
                                          "over 8 s" if pass_max == CPU_OVER else cpu_time(pass_max, hz))]
    if len(w) >= CPU_WORDS_BLK:                                # an image before audio-late has 19 words: no line
        per, late, missed, gap = w[19:23]
        sat = lambda v: "%d or more" % v if v == CPU_OVER else "%d" % v   # the counts saturate
        out.append("cpu audio blocks since boot: not timed yet" if not per else
                   "cpu audio blocks since boot: %s late (a gap over 1.5 periods of %s), %s missed; longest gap %s"
                   % (sat(late), cpu_time(per, hz), sat(missed), cpu_time(gap, hz)))
    return out


# tx-meter: the last key-up's record, the fork's pmr171_txlast (firmware/meters/meters.h meters_txlast_t)
TXL_SYM, TXL_WORDS, TXL_MAGIC = "pmr171_txlast", 15, 0x54584C34   # 15: the words every image since TXL2 has
TXL_WORDS_RAW = 20          # "TXL3", txlast-raw (issue #15): words 15-19, the detectors' counts at rest, first, steady, now
TXL_WORDS_SUPPLY = 22       # "TXL4", pa-record-2: words 20-21, the supply before and while keyed
TXL_MAGIC_20 = 0x54584C33   # "TXL3": an image before pa-record-2's supply words, 20 words
TXL_MAGIC_15 = 0x54584C32   # "TXL2": an image before txlast-raw, 15 words
TXL_MAGIC_14 = 0x54584C31   # "TXL1": an image before meter-users' counts word, 14 words
TXL_TRIPS = {1: "SWR trip", 2: "TX timer", 3: "PA too hot", 4: "battery low", 5: "battery high", 11: "audio clock stopped",
             12: "no SWR result"}


def txlast_lines(reads, ctx):
    """The last key-up: peak forward, reflected and SWR, the drive at the forward peak, and the trips."""
    if ctx.get("txl") is None:
        return []
    w = words_at(reads, ctx["txl"], ctx.get("txl_n", TXL_WORDS), 0)
    if w is None:
        return ["last key-up: the read of %s missing" % TXL_SYM]
    if w[0] not in (TXL_MAGIC, TXL_MAGIC_20, TXL_MAGIC_15, TXL_MAGIC_14):
        return ["last key-up: %s magic 0x%08x, not 0x%08x" % (TXL_SYM, w[0], TXL_MAGIC)]
    if w[0] == TXL_MAGIC and len(w) < TXL_WORDS_SUPPLY:   # a TXL4 record in a smaller symbol: the ELF is not the image's
        return ["last key-up: %s magic 0x%08x in a %d-word symbol, not %d: the ELF is not the running image's"
                % (TXL_SYM, w[0], len(w), TXL_WORDS_SUPPLY)]
    raw = w[0] in (TXL_MAGIC, TXL_MAGIC_20) and len(w) >= TXL_WORDS_RAW
    if w[1] == 0:
        return ["last key-up: none since start" + ("; detector counts now: forward %d, reflected %d"
                                                    % (w[19] & 0xFFFF, w[19] >> 16) if raw else "")]
    fl, reason = w[11], w[11] >> 8 & 0xFF
    acted = [n for b, n in ((2, "the watt limit acted"), (4, "the SWR trip acted"), (16, "the heat guard acted")) if fl & b]
    if reason and not acted:
        acted.append("tripped: %s (%d)" % (TXL_TRIPS.get(reason, "reason"), reason))
    counts = ("" if w[0] == TXL_MAGIC_14 else      # meter-users: the counts tell a dead forward path from a weak one
              "; raw counts at the forward peak: forward %d, reflected %d" % (w[14] & 0xFFFF, w[14] >> 16))
    return ["last key-up (%d since start, %s): %d Hz, %d ms; peak forward %.2f W, reflected %.2f W, SWR %.2f%s%s"
            % (w[1], "keyed now" if fl & 1 else "ended", w[2], w[3], w[4] / 1000.0, w[5] / 1000.0, w[6] / 100.0,
               ", an invalid SWR read" if fl & 8 else "", counts),
            "last key-up drive at the forward peak: step %d, DAC1 %d and %d, factor %.3f; forward trim %d, meter scale %d %%; %s"
            % (w[7], w[8] & 0xFFFF, w[8] >> 16, w[9] / 1000.0, w[10] & 0xFFFF, w[10] >> 16,
               ", ".join(acted) if acted else "no trip"),
            "last key-up PA temperature: at key-up %s, peak while keyed %s, at unkey %s"
            % tuple(txl_temp(v) for v in (w[12] & 0xFFFF, w[12] >> 16, w[13] & 0xFFFF))] + ([
            "last key-up detector counts (5-read averages, forward/reflected): rest before the key-up %s, first %d/%d, "
            "steady %d/%d (the last %d of %d results), now %d/%d; step %d at the first result"
            % ("%d/%d" % (w[15] & 0xFFFF, w[15] >> 16) if w[15] else "not read", w[16] & 0xFFFF, w[16] >> 16,
               w[17] & 0xFFFF, w[17] >> 16, w[18] >> 8 & 0xFF, w[18] >> 16, w[19] & 0xFFFF, w[19] >> 16, w[18] & 0xFF)]
            if raw else []) + txl_supply(w)


def txl_supply(w):
    """pa-record: the supply before and while keyed, in volts, from a TXL4 record; none from an older one."""
    if w[0] != TXL_MAGIC:
        return []
    rx, kd, lo, k = w[20] & 0xFFFF, w[20] >> 16, w[21] & 0xFFFF, w[21] >> 16
    before = "%.2f V" % (rx / 100.0) if rx else "not read"
    if not k:
        return ["last key-up supply: receive before the key-up %s; no keyed read" % before]
    return ["last key-up supply: receive before the key-up %s, keyed mean %.2f V, keyed low %.2f V (%d reads)%s"
            % (before, kd / 100.0, lo / 100.0, k,
               "; drop %.2f V mean, %.2f V at the low" % ((rx - kd) / 100.0, (rx - lo) / 100.0) if rx else "")]


def txl_temp(v):
    """One int16 of pmr171_txlast's temperature words, in degC; 0x8000 is not known."""
    return "not known" if v == 0x8000 else "%d degC" % (v - 0x10000 if v & 0x8000 else v)


def mpu_lines(reads, ctx):
    """MPU_Config's record of regions 3-15 left on before it, when the image has the symbol."""
    if ctx.get("mpu") is None:
        return []
    w = words_at(reads, ctx["mpu"], MPU_WORDS, 0)
    if w is None:
        return ["mpu left: the read of %s missing" % MPU_SYM]
    if w[0] >> 24 != MPU_MAGIC:
        return ["mpu left 0x%08x: not recorded, MPU_Config has not run this image" % w[0]]
    on = [r for r in range(3, 16) if w[0] >> r & 1]
    return ["mpu left 0x%08x: %d regions in MPU_TYPE; %s" % (
        w[0], w[0] >> 16 & 0xFF, "on before MPU_Config, now off: %s" % ", ".join(map(str, on))
        if on else "none of 3-15 on before MPU_Config")] + [
        mpu_region_line(r, w[1 + 2 * (r - 3)], w[2 + 2 * (r - 3)]) for r in on]


def store_lines(reads, ctx):
    """The config store's start and its last save, when the image has the symbol."""
    if ctx.get("store") is None:
        return []
    w = words_at(reads, ctx["store"], ctx.get("store_n", 2), 0)
    if w is None:
        return ["store state: the read of %s missing" % STORE_SYM]
    i, s, lk = w[0], w[1], w[0] >> 16
    lock = lambda b: "locked" if lk >> b & 1 else "unlocked"
    init = "not run" if i & 0xFFFF == 0xFFFF else "ok" if not i & 0xFFFF else "failed, code 0x%04x" % (i & 0xFFFF)
    save = "none yet" if s >> 16 == 0 else "ok" if not s & 0xFFFF else "failed, code 0x%04x" % (s & 0xFFFF)
    return ["store state 0x%08x 0x%08x: flash start %s; before the unlock bank 1 %s, bank 2 %s;"
            " bank 2 %s after; last save %s, saves since start %d"
            % (i, s, init, lock(0), lock(1), lock(2), save, s >> 16)] + (
        [store_fail_line(w[2], w[3])] if len(w) >= 4 else [])


# issue #153: the stack's high-water mark. Reset_Handler (basesw/ovi40-h7/Src/startup_stm32h743xx.S) fills
# _end to _estack with the pattern that pmr171_stackfill holds (an absolute symbol, absent from an image built
# without the fill). The heap (newlib's malloc over libnosys _sbrk, from _end up, its break in the static
# heap_end) and the stack (from _estack down) share that gap, so the first word above the break that is not
# the pattern is the deepest the stack has reached since the reset.
STACK_FILL_SYM = "pmr171_stackfill"
STACK_BRK = re.compile(r"heap_end(\.\d+)?$")
STACK_RAM = (0x24000000, 0x24080000)                   # AXI SRAM, the linker's ram


def stack_span(elf):
    """From one nm pass: fill (the pattern, None in an image without the fill), end and estack, brk (the
    address of _sbrk's break, None when the C library's static isn't found), and why, when the gap can't
    be read."""
    nm = shutil.which("arm-none-eabi-nm")
    if not nm:
        raise Refused("arm-none-eabi-nm not found on PATH")
    elf_symbols(elf)                                        # refuses a file that is no ARM ELF
    try:
        p = subprocess.run([nm, "--defined-only", elf], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        raise Refused("arm-none-eabi-nm took longer than 60 s")
    got = {}
    for line in p.stdout.splitlines():
        f = line.split()
        if len(f) == 3 and re.fullmatch(r"[0-9a-fA-F]{8}", f[0]):
            got.setdefault("brk" if STACK_BRK.match(f[2]) and f[1] in "bBdD" else f[2], int(f[0], 16))
    s = {"fill": got.get(STACK_FILL_SYM), "end": got.get("_end"), "estack": got.get("_estack"),
         "brk": got.get("brk"), "why": None}
    e, t, b = s["end"], s["estack"], s["brk"]
    if s["fill"] is None:
        return s
    if e is None or t is None:
        s["why"] = "_end or _estack not in the ELF"
    elif e % 4 or t % 4 or not STACK_RAM[0] <= e < t <= STACK_RAM[1]:
        s["why"] = "_end 0x%08x to _estack 0x%08x is not a word-aligned span of AXI SRAM" % (e, t)
    if b is not None and (b % 4 or not any(lo <= b < hi for lo, hi in RAM_SPANS)):
        s["brk"] = None
    return s


def stack_scan(data, end, estack, fill, brk, brk_known=True):
    """The stack figure from the gap's bytes (end to estack) and the heap's break as read (None: not read).
    The scan starts at the break, so a block the heap has handed out, written or not, never counts as stack."""
    import struct
    words = struct.unpack("<%dI" % (len(data) // 4), data)
    gap = estack - end
    if not brk_known:
        top, heap = end, "heap's top not known (no heap_end in the ELF): scanned from _end, so heap use reads as stack"
    elif brk is None:
        top, heap = end, "heap break not read: scanned from _end, so heap use reads as stack"
    elif brk == 0:
        top, heap = end, "heap unused"
    elif end <= brk <= estack:
        top, heap = (brk + 3) & ~3, "heap %d B" % (brk - end)
    else:
        top, heap = end, "heap break 0x%08x outside the gap: scanned from _end" % brk
    k0 = (top - end) // 4
    if fill not in words[k0:]:
        return ("stack: no fill pattern 0x%08x above 0x%08x in the %d B from _end to _estack: the image running "
                "is not this ELF, or the stack and heap used all of it (%s)" % (fill, top, gap, heap))
    k = k0
    while k < len(words) and words[k] == fill:
        k += 1
    deep = end + 4 * k
    return ("stack: %s%d B used at most (deepest word 0x%08x), %d B left above the heap's top 0x%08x (%s); "
            "%d B from _end 0x%08x to _estack 0x%08x"
            % ("no margin left, the first word above the heap's top is not the pattern: " if k == k0 else "",
               estack - deep, deep, deep - top, top, heap, gap, end, estack))


def stack_text(reads, ctx, rec):
    """diag's stack figure (issue #153), on its first line: empty when prepare didn't look."""
    s = ctx.get("stk")
    if s is None:
        return ""
    if s["fill"] is None:
        return "; stack: no stack fill in this image"
    if s["why"]:
        return "; stack: not read (%s)" % s["why"]
    data = read_file(ctx["stk_dump"])
    if data is None or len(data) != s["estack"] - s["end"]:
        return "; stack: the read of the gap from _end to _estack missing or short"
    w = words_at(reads, s["brk"], 1) if s["brk"] is not None else None
    brk = w[0] if w else None
    rec.add("stack gap: _end 0x%08x, _estack 0x%08x, pattern 0x%08x, heap break %s, sha256 %s"
            % (s["end"], s["estack"], s["fill"], "0x%08x" % brk if brk is not None else "not read",
               hashlib.sha256(data).hexdigest()))
    return "; " + stack_scan(data, s["end"], s["estack"], s["fill"], brk, s["brk"] is not None)


def diag_with_stack(reads, ctx, rec):
    """decode_diag, with the stack figure (issue #153) on its first line: the summary's 20 lines are full."""
    code, s = decode_diag(reads, ctx, rec)
    if code == 0:
        s[0] += stack_text(reads, ctx, rec)
    return code, s


def stamp_epoch(path):
    """The time in a record's file name (YYYYmmddTHHMMSSZ-...), as seconds, or None."""
    m = re.match(r"(\d{8}T\d{6}Z)(?:\.\d+)?-", os.path.basename(path or ""))
    if not m:
        return None
    return datetime.datetime.strptime(m.group(1), "%Y%m%dT%H%M%SZ").replace(
        tzinfo=datetime.timezone.utc).timestamp()


DMA_RX = r"^panel DMA: runs \d+, fallbacks \d+, timed out \d+, waterfall lines (\d+)$"


def bk_lines(w, nw):
    """The BK4819 glue's write sequences (nor-flash-3): run, and skipped with a write not sent."""
    if nw < DIAG_WORDS_BK:
        return []   # an older image: no line, so the capped summary keeps the lines it had
    return ["BK4819 writes: %d sequences run, %d skipped (a write not sent)" % (w[21] >> 16, w[21] & 0xFFFF)]


def scope_lines(w, nw):
    """The scope's FFT frames dropped for a magnitude not finite (scope-blank): a NaN or infinite
    sample, codec gain or window word. Not zero is a problem."""
    if nw < DIAG_WORDS_SC:
        return []   # an older image: no line
    return ["scope: %d FFT frames dropped (a magnitude not finite: NaN or infinite)" % w[22]]


def dma_lines(w, rec, ctx, nw):
    """The panel DMA's counters (rx-panel-dma), and with --since the waterfall's lines a second."""
    if nw < DIAG_WORDS_DMA:
        return ["panel DMA: not in this image (an older build), nothing to read"]
    runs, fb, wf = w[18], w[19] & 0xFFFF, w[20]
    out = ["panel DMA: runs %d, fallbacks %d, timed out %d, waterfall lines %d" % (runs, fb, w[19] >> 16, wf)]
    sw = ctx.get("since_wf")
    if sw is not None:
        t1, t2 = sw[1], stamp_epoch(getattr(rec, "path", None))
        if t1 is None or t2 is None or t2 <= t1:
            out.append("waterfall: lines a second not worked out (the two reads' times are not in the file names)")
        elif wf < sw[0]:
            out.append("waterfall lines %d -> %d: went down, the image restarted since the earlier read" % (sw[0], wf))
        else:
            out.append("waterfall: %.1f lines a second (%d -> %d in %d s)" % ((wf - sw[0]) / (t2 - t1), sw[0], wf, t2 - t1))
    return out


def since_wf(path):
    """(waterfall lines, the file's time) from an earlier diag record's panel DMA line, or None."""
    with open(path) as f:
        for ln in reversed(f.read().splitlines()):
            m = re.match(DMA_RX, ln)
            if m:
                return int(m.group(1)), stamp_epoch(path)
    return None


def rx_lines(w):
    """rx-sound's words 16-17: what the receiver runs with, and where its settings came from."""
    s, f = w[16], w[17]
    m, dsp, agc, st = s & 0xFF, s >> 8 & 0xFF, s >> 16 & 0xFF, f >> 24
    return [
        "rx settings 0x%08x: mode %s, DSP active 0x%02x (NR %d, NB %d), AGC %s, NB setting %d"
        % (s, DEMOD_NAMES.get(m, "%d" % m), dsp, dsp & 1, dsp >> 3 & 1,
           AGC_NAMES[agc] if agc < len(AGC_NAMES) else "%d" % agc, s >> 24),
        "rx store 0x%08x: filter %d Hz, store %s, %s" % (
            f, f & 0xFFFF, STORE_NAMES.get(st, "0x%02x" % st),
            "not loaded yet" if not f >> 17 & 1 else "our record: settings loaded"
            if f >> 16 & 1 else "no record of ours: every setting at its default")]


# expander-rx: the band path, read with the diag row when the image has the symbols. expander_t
# (firmware/expander/expander.h): the bus pointer, output[8] (16-bit), started, fm_audio, then
# fm_refused; pmr171_rfpath_diag (pmr171_rfpath_glue.c): calls, variant fails, rfp_apply's last
# result (-1 none yet), its frequency, then (from rx-fix's images) the variant: the row 0 read's
# state, A, the saved model, the model used
EXPS_SYM, EXPS_WORDS, RFPD_SYM, RFPD_WORDS = "pmr171_expanders", 7, "pmr171_rfpath_diag", 8
RFPD_WORDS_VARIANT = 5                                      # before bandpath-fix: no applied and LO words
RFPD_WORDS_LO = 7                                           # bandpath-fix part 1 images: no signal word
RFPD_WORDS_OLD = 4                                          # images F and G: no variant word
RFP_READY = {0: "not read yet", 1: "read", 2: "not in the tables"}
RFP_RESULTS = {-1: "none yet", 0: "OK", 1: "bad variant", 2: "expander I/O failed", 3: "refused",
               4: "bad argument"}


def band_lines(ew, rw):
    """One line for our expander shadows, one for the band path's calls, each when read."""
    out = []
    if ew is not None:
        rows = [ew[1 + i // 2] >> 16 * (i % 2) & 0xFFFF for i in range(8)]
        out.append("expanders: started 0x%02x, FM audio %d, FM moves refused %d; outputs %s"
                   % (ew[5] & 0xFF, ew[5] >> 8 & 0xFF, ew[6],
                      " ".join("%d:0x%04x" % (i, r) for i, r in enumerate(rows))))
    if rw is not None:
        la = rw[2] - (1 << 32) if rw[2] & 0x80000000 else rw[2]
        out.append("band path: %d calls, %d variant reads failed, last apply %d (%s) at %d Hz"
                   % (rw[0], rw[1], la, RFP_RESULTS.get(la, "unknown"), rw[3]))
        if len(rw) > RFPD_WORDS_OLD:
            v = rw[4]
            used = v >> 24 & 0xFF
            out.append("band path variant: row 0 %s, A %d, model setting 0x%02x, model used %s"
                       % (RFP_READY.get(v & 0xFF, "unknown %d" % (v & 0xFF)), v >> 8 & 0xFF,
                          v >> 16 & 0xFF, "none (nothing switched)" if used == 0xFF else used))
        if len(rw) >= RFPD_WORDS:
            out.append(bandfollow_line(rw[5], rw[6], rw[7]))
    return out


def bandfollow_line(applied, lo, signal):
    """bandpath-fix: the band path's last applied frequency beside the signal's (the dial in use, RIT in
    receive; the TX dial keyed), the LO shown too. Part 2: the filters are chosen by the signal, never the
    LO (dial less 12 kHz). Apart is a problem, except while Hop runs or a change is under way."""
    state = ("signal not set yet" if signal == 0 else "matches" if applied == signal
             else "apart (expected only while Hop runs)")
    return "band path for the signal: applied %d Hz, signal %d Hz, LO %d Hz, %s" % (applied, signal, lo, state)


# panel-diag: the fork's pmr171_lcdlog_t (pmr171_power_glue.h): 8 header words, 48 commands of
# two words, then a 16-bit count per command byte value
LCDLOG_SYM, LCDLOG_MAGIC, LCDLOG_N = "pmr171_lcdlog", 0x4C434C47, 48
LCDLOG_WORDS = 8 + 2 * LCDLOG_N + 128
LCD_PATHS = ("bus", "index", "read", "path 3?")
ST7789_CMDS = {0x00: "NOP", 0x01: "SWRESET", 0x04: "RDDID", 0x09: "RDDST", 0x0A: "RDDPM",
               0x10: "SLPIN", 0x11: "SLPOUT", 0x12: "PTLON", 0x13: "NORON", 0x20: "INVOFF",
               0x21: "INVON", 0x26: "GAMSET", 0x28: "DISPOFF", 0x29: "DISPON", 0x2A: "CASET",
               0x2B: "RASET", 0x2C: "RAMWR", 0x2E: "RAMRD", 0x30: "PTLAR", 0x33: "VSCRDEF",
               0x34: "TEOFF", 0x35: "TEON", 0x36: "MADCTL", 0x37: "VSCSAD", 0x38: "IDMOFF",
               0x39: "IDMON", 0x3A: "COLMOD", 0x3C: "RAMWRC", 0x51: "WRDISBV", 0x53: "WRCTRLD",
               0xB0: "RAMCTRL", 0xB2: "PORCTRL", 0xB7: "GCTRL", 0xBB: "VCOMS", 0xC0: "LCMCTRL",
               0xC2: "VDVVRHEN", 0xC3: "VRHS", 0xC4: "VDVS", 0xC6: "FRCTRL2", 0xD0: "PWCTRL1",
               0xE0: "PVGAMCTRL", 0xE1: "NVGAMCTRL"}


def cmd_name(c):
    return "0x%02x %s" % (c, ST7789_CMDS.get(c, "")) if c in ST7789_CMDS else "0x%02x" % c


def be(bs):
    return sum(b << 8 * (len(bs) - 1 - i) for i, b in enumerate(bs))


def lcdlog_lines(w):
    """The panel's command log, counts, read-back and re-start (panel-diag)."""
    if w[0] != LCDLOG_MAGIC:
        return ["lcdlog: no magic (0x%08x; want 0x%08x): the panel start-up has not run"
                % (w[0], LCDLOG_MAGIC)]
    n, rd = w[1], w[5]
    ids = [w[3] >> 8 * i & 0xFF for i in range(4)]
    st = [w[4] >> 8 * i & 0xFF for i in range(4)] + [rd & 0xFF]
    pm = [rd >> 8 & 0xFF, rd >> 16 & 0xFF]
    out, log = [], ["lcdlog: %d commands, %d through WriteIndexSpi; first %d:"
                    % (n, w[2], min(n, LCDLOG_N))]
    for i in range(min(n, LCDLOG_N)):
        e, t = w[8 + 2 * i], w[9 + 2 * i]
        ln = e >> 10
        log.append("  %2d %6d ms %-14s %-5s data %d%s" % (i, t, cmd_name(e & 0xFF),
                                                        LCD_PATHS[e >> 8 & 3], ln,
                                                        "+" if ln == 0x3FFFFF else ""))
    cnt = [w[104 + v // 2] >> 16 * (v % 2) & 0xFFFF for v in range(256)]
    out.append("command counts: " + (", ".join(
        "%s %d%s" % (cmd_name(v), c, "+" if c == 0xFFFF else "") for v, c in enumerate(cnt) if c)
        or "none"))
    if not rd >> 24 & 1:
        out.append("panel read-back: not run")
    else:
        fail = [n for b, n in ((25, "RDDID"), (26, "RDDST"), (27, "RDDPM")) if rd >> b & 1]
        raw = ids + st + pm
        idle = (" all 0x%02x: the line's idle level, so MISO (PI2) may not reach the panel"
                % raw[0]) if len(set(raw)) == 1 else ""
        out += ["panel read-back raw: RDDID %s, RDDST %s, RDDPM %s%s%s"
                % (" ".join("%02x" % b for b in ids), " ".join("%02x" % b for b in st),
                   " ".join("%02x" % b for b in pm), idle,
                   "; SPI2 failed on " + ", ".join(fail) if fail else ""),
                "after the one-clock dummy (24- and 32-bit reads): RDDID 0x%06x (ST7789V 0x858552), "
                "RDDST 0x%08x; RDDPM 0x%02x, no dummy (0x9c: booster, awake, normal, display on)"
                % (be(ids) >> 7 & 0xFFFFFF, be(st) >> 7 & 0xFFFFFFFF, pm[0])]
    out.append("re-start at %d ms, after command %d" % (w[6], w[7]) if w[6] else "re-start: not run")
    return out + log      # the log last: past the summary's cap it is in the record


SPI2_KERNEL_CLOCK = ("pll1_q", "pll2_p", "pll3_p", "I2S_CKIN", "per_ck", "5?", "6?", "7?")


def screen_lines(w1, w2):
    """rx-screen's words 8-13 and panel-fix's 14-15: the panel reset through expander 0, the
    reset line's level read back, the panel traffic, SPI2."""
    ex, pr, sp, err, ein, cfg2 = w2[8], w2[9], w2[13], w2[12], w2[14], w2[15]
    return [
        "expanders 0x%08x: failed mask 0x%02x, started 0x%02x, exp 0 output 0x%04x (bit 5, the panel reset, %s)"
        % (ex, ex & 0xFF, ex >> 8 & 0xFF, ex >> 16, "high" if ex >> 21 & 1 else "low"),
        "panel reset 0x%08x: %s, writes %d %d %d (0 ok, 1 bus error, 3 not started), I2C stalls %d"
        % (pr, "done" if pr >> 12 & 1 else "not run", pr & 15, pr >> 4 & 15, pr >> 8 & 15, pr >> 16),
        "panel commands %d -> %d, last 0x%02x" % (w1[10] >> 8, w2[10] >> 8, w2[10] & 0xFF),
        "panel bytes %d -> %d" % (w1[11], w2[11]),
        "SPI2 failures %d, last status %d, error code 0x%02x" % (err & 0xFFFF, err >> 16 & 0xFF, err >> 24),
        "SPI2 0x%08x: prescaler /%d, %d-bit, mode %d, master %d, soft select %d, kernel clock %s"
        % (sp, 2 << (sp >> 28 & 7), (sp & 0x1F) + 1, (sp >> 25 & 1) * 2 + (sp >> 24 & 1), sp >> 22 & 1,
           sp >> 26 & 1, SPI2_KERNEL_CLOCK[sp >> 8 & 7]),
        "exp 0 inputs 0x%04x after the panel reset, read status %d (0 ok): bit 5, the panel reset, reads %s"
        % (ein & 0xFFFF, ein >> 16 & 0xFF, "high" if ein >> 5 & 1 else "low")
        if ein >> 24 & 1 else "exp 0 inputs: not read (the panel reset did not run)",
        "SPI2 CFG2 0x%08x after the start-up: %s" % (cfg2, spi2_cfg2_text(cfg2))]


# The diag row ends with one "problems:" line. PROBLEM_FIELDS is the one place that says which
# decoded lines count: (name, regex on a summary line, value of the match). A value that is not
# zero is a problem, shown "name value"; a value of None is a state, shown with its detail.
# A new counter or error state is added here once.
def _n(g=1, base=10):
    return lambda m: int(m.group(g), base)


PROBLEM_FIELDS = (
    ("SPI2 failures", r"^SPI2 failures (\d+),", _n()),
    ("SPI2 error code", r"^SPI2 failures .*error code 0x([0-9a-f]+)$", _n(1, 16)),
    ("expander failed mask", r"^expanders 0x\w+: failed mask 0x([0-9a-f]+)", _n(1, 16)),
    ("panel reset I2C stalls", r"^panel reset .*I2C stalls (\d+)$", _n()),
    ("panel reset failed writes", r"^panel reset 0x\w+: .*writes (\d+) (\d+) (\d+)",
     lambda m: sum(1 for g in m.groups() if g != "0")),
    ("panel read-back SPI2 failure", r"; SPI2 failed on (.+)$", lambda m: None),
    ("band path variant reads failed", r"^band path: .* (\d+) variant reads failed", _n()),
    ("panel DMA fallbacks", r"^panel DMA: runs \d+, fallbacks (\d+),", _n()),
    ("panel DMA timed out", r"^panel DMA: .*timed out (\d+),", _n()),
    ("js8 slots lost, not by TX", r"^js8 lost: \d+ by TX, (\d+) late .*?, (\d+) dropped, (\d+) short, .* (\d+) with no reason;",
     lambda m: max(0, int(m.group(1)) - 1) + sum(int(m.group(i)) for i in (2, 3, 4))),
    ("scope FFT frames dropped", r"^scope: (\d+) FFT frames dropped", _n()),
    ("band path FM moves refused", r"^expanders: .*FM moves refused (\d+)", _n()),
    ("band path not the signal's", r"^band path for the signal: (applied \d+ Hz, signal \d+ Hz), .*apart",
     lambda m: None),
    ("band path last apply", r"^band path: .*last apply -?\d+ \((?!OK\)|none yet\))([^)]*)\)",
     lambda m: None),
    ("store error state 0x05", r"^rx store 0x\w+: .*store error, no store", lambda m: None),
    ("Flash_Init failed", r"^store state .*flash start failed, code (0x[0-9a-f]+)", lambda m: None),
    ("last save failed", r"^store state .*last save failed, code (0x[0-9a-f]+)", lambda m: None),
    ("store failure", r"^store failure (0x\w+ 0x\w+: .*)$", lambda m: None),
    ("store read missing", r"^(store state: the read of .* missing)$", lambda m: None),
    ("stack no margin", r"; stack: (no margin left)", lambda m: None),
    ("stack fill not found", r"; stack: (no fill pattern 0x[0-9a-f]+ above 0x[0-9a-f]+)", lambda m: None),
    ("stack read missing", r"; stack: (the read of the gap .* missing or short)", lambda m: None),
    ("no magic", r"^diag: (no magic in read .*?) \(", lambda m: None),
    ("fault since power-on", r"; last fault since power-on: (PC .*?)(?:;|$)", lambda m: None),
    ("boot faults", r"; boot faults: (\d+) in a row", _n()),
    ("a read failed", r"^error: (.*)$", lambda m: None),
    ("refused", r"^refused: (.*)$", lambda m: None),
)
OPTIONAL_SYMS = (("lcdlog", LCDLOG_SYM), ("exps", EXPS_SYM), ("rfpd", RFPD_SYM), ("store", STORE_SYM))


def problems_of(lines, ctx=None):
    """{name: (value, text)} for every counter not zero and every error state in the diag lines."""
    found = {}
    for ln in lines:
        for name, rx, val in PROBLEM_FIELDS:
            m = re.search(rx, ln)
            v = val(m) if m else 0
            if m and v != 0:
                found[name] = (v if v is not None else 1,
                               "%s %d" % (name, v) if v is not None else
                               "%s%s" % (name, "".join(": " + g for g in m.groups() if g)[:1000]))
    for key, sym in OPTIONAL_SYMS:
        if ctx and key in ctx and ctx[key] is None and ctx.get("diag") is not None:
            found["symbol %s missing" % sym] = (1, "symbol %s missing from the ELF" % sym)
    return found


def read_since(path):
    """The problems in an earlier diag record's summary (the lines after its last "== summary")."""
    try:
        with open(path) as f:
            text = f.read().splitlines()
    except OSError as e:
        raise Refused("can't read %s: %s" % (path, e.strerror))
    idx = [i for i, ln in enumerate(text) if ln == "== summary"]
    if not idx:
        raise Refused("%s has no '== summary' section: not a diag record" % path)
    return {k: v[0] for k, v in problems_of(text[idx[-1] + 1:]).items()}


def problems_line(lines, ctx, since=None, since_name=""):
    """The row's last line: each problem by name and value, then, with --since, what changed."""
    now = problems_of(lines, ctx)
    out = "problems: " + ("; ".join(t for _, t in now.values()) if now else "none")
    if since is not None:
        ch = ["%s %s" % (k, "rose %d -> %d" % (since[k], v) if k in since else "new")
              for k, (v, _) in now.items()
              if not k.startswith("symbol ") and (k not in since or v > since[k])]   # an ELF's, not a change
        out += " | since %s: %s" % (os.path.basename(since_name), "; ".join(ch) if ch else "nothing new")
    return out


def check_ops(row, cmds):
    """Last check before sending: only the row's own kind of command, writes in bounds."""
    if row == "write-reads":
        if cmds != WRITE_READS:
            raise Refused("internal: the commands are not the write rows' read session")
        return
    if row == "core-state":
        tick = None
        if len(cmds) == len(core_cmds()) + 1:
            m = re.fullmatch(r"mdw (0x[0-9a-f]{8})", cmds[1])
            tick = int(m.group(1), 16) if m else -1
            if tick % 4 or not any(lo <= tick < hi for lo, hi in RAM_SPANS):
                raise Refused("internal: %r is not a RAM read in row core-state" % cmds[1])
        if cmds != core_cmds(tick):
            raise Refused("internal: the commands are not row core-state's list")
        return
    if row == "watch":
        for c in cmds:
            if c not in ("init", "shutdown") and not any(f.fullmatch(c)
                                                         for f in WATCH_FORMS.values()):
                raise Refused("internal: %r is not a watch loop in row %s" % (c[:80], row))
        return
    if row == "save-poll":
        for c in cmds:
            if c not in ("init", "shutdown") and not POLL_FORM.fullmatch(c):
                raise Refused("internal: %r is not the poll loop in row %s" % (c[:80], row))
        return
    if row == "key":
        for c in cmds:
            m = re.fullmatch(r"mww 0x%08x 0x([0-9a-f]{8})" % KEY_ADDR, c)
            v = int(m.group(1), 16) if m else None
            if m and not (v == 0 or (v >> 16 == KEY_MAGIC and v >> 8 & 0xFF in (1, 2) and v & 0xFF < 32)):
                raise Refused("internal: %r: row key writes only a key word or 0" % c)
            if not m and not KEY_OPS.fullmatch(c):
                raise Refused("internal: %r is not allowed in row key" % c)
        return
    if row == "ft8-mode":
        addrs, writes = set(), 0
        for c in cmds:
            m = FT8_OPS.fullmatch(c)
            if not m:
                raise Refused("internal: %r is not allowed in row ft8-mode" % c)
            a = m.group(1) or m.group(2)
            if a:
                addrs.add(int(a, 16))
            writes += bool(m.group(2))
        if len(addrs) != 1 or writes > 1 or not any(lo <= min(addrs) < hi for lo, hi in RAM_SPANS):
            raise Refused("internal: row ft8-mode reads and writes one byte of RAM, at most once written")
        return
    if row in RAM_ROWS:
        for c in cmds:
            if c.startswith("mww ") and c not in ROM_WRITES:
                raise Refused("internal: %r: row %s writes only 0x%02x or 0 at 0x%08x "
                              "(RAM)" % (c, row, ROM_GO, ROM_MARK))
            if c not in ROM_WRITES and not ROM_OPS.fullmatch(c):
                raise Refused("internal: %r is not allowed in row %s" % (c, row))
        return
    if row in RESET_ROWS:
        for c in cmds:
            if c in RESET_ALLOWED[row]:
                continue
            m = BP_FORM.fullmatch(c) if row in ("dtcm-reset", "store-fault") else None
            a = int(m.group(1) or m.group(2), 16) if m else None
            if a is None or not (APP_LO <= a < IMG_HI and a % 2 == 0):
                raise Refused("internal: %r is not one of row %s's commands" % (c, row))
        return
    ops = WRITE_OPS if row in WRITE_ROWS else READ_OPS
    for c in cmds:
        if not c.startswith(ops) or (c.startswith("mww") and c != IWDG_KICK):
            raise Refused("internal: %r is not allowed in row %s" % (c, row))
        if row in READ_ROWS and not READ_FORMS.fullmatch(c):
            raise Refused("internal: %r is not a plain read in row %s" % (c, row))
        m = re.match(r"flash write_image erase \{(.+)\} (0x[0-9a-f]+) bin$", c)
        if c.startswith("flash write_image"):
            if not m:
                raise Refused("internal: can't check %r" % c)
            check_bound(int(m.group(2), 16), os.path.getsize(m.group(1)))


# What each row reads of the stock's RAM, by tools/stockaddrs.py name; "ts" stands for every
# V3.7.2 settings-block offset in this file (each mapped by stockaddrs.ts_field). A row not listed
# reads none and needs no --stock.
STOCK_NEEDS = {"stock-ram": ("exp", "spi4", "ts", "flags"), "eeprom-cache": ("ts", "eeprom"),
               "tune": ("exp", "pll", "ts", "flags", "ab_saved"), "keys": ("keymap", "exp"),
               "save-poll": ("ts", "eeprom")}
STOCK_VER = "V3.7.2"                          # the build the stock addresses above are for


def ts_addr(off):
    """The current build's address of the ts field at V3.7.2's offset `off`."""
    return stockaddrs.ts_field(STOCK_VER, off)
STOCK_WATCH_NEEDS = {"keys": ("keymap",), "bt": ("ts", "exp")}


def stock_select(args):
    """Set the stock build's addresses for a row that reads the stock's RAM, or refuse."""
    needs = STOCK_NEEDS.get(args.row, ())
    if args.row == "watch":
        needs = STOCK_WATCH_NEEDS.get(args.wset, ())
    if not needs:
        return
    if not getattr(args, "stock", None):
        raise Refused("%s reads the stock's RAM, which moved between builds: name the build with "
                      "--stock (%s)" % (args.row, stockaddrs.versions()))
    global EXP_CACHE, KEYMAP, SPI4_TABLE, PLL_OBJ, EEPROM_CACHE, FLAG_BYTES, AB_SAVED, STOCK_VER
    global STOCK_BYTES, STORE_BYTE, POLL_TMPL, POLL_FORM, WATCH_FORMS
    try:
        t = stockaddrs.pick(args.stock, *needs)
        f = t["flags"]
        if t["ts"] is not None:
            ts = [stockaddrs.ts_field(args.stock, o) for o in (0x5CF, 0x5A2, 0x5BD, 0x24E, 0x45A, 0x64)]
            for o, _ in TUNE_BYTES + TUNE_WORDS:
                stockaddrs.ts_field(args.stock, o)
    except ValueError as e:
        raise Refused(str(e))
    STOCK_VER = args.stock
    EXP_CACHE, KEYMAP, SPI4_TABLE, PLL_OBJ = t["exp"], t["keymap"], t["spi4"], t["pll"]
    EEPROM_CACHE, AB_SAVED, FLAG_BYTES = t["eeprom"], t["ab_saved"], list(f) if f else None
    if t["exp"] is not None:
        WATCH_WORDS["bt"][3:] = [("exp20", EXP_CACHE, 32, 0xFFFFFFFF), ("exp28", EXP_CACHE + 8, 32, 0xFFFFFFFF)]
    if t["keymap"] is not None:
        WATCH_WORDS["keys"][0] = ("map", KEYMAP, 32, 0xFFFFFFFF)
    if t["ts"] is not None:
        STOCK_BYTES = ts[:3] + ([f[0], f[2]] if f else [])
        STORE_BYTE = ts[3]
        WATCH_WORDS["bt"][:3] = [("setup", ts[4], 8, 0xFF), ("bt-audio", ts[5], 8, 0x40),
                                 ("model", ts[1], 8, 0xFF)]
        if EEPROM_CACHE is not None:
            POLL_TMPL, POLL_FORM = poll_forms()
    WATCH_FORMS = watch_forms()


def prepare(args, tmp, dry_run):
    """Local checks and the row's command list; nothing touches the probe."""
    row, ctx = args.row, {}
    stock_select(args)
    if getattr(args, "since", None) and row != "diag":
        raise Refused("only diag takes --since")
    if getattr(args, "span", "14") != "14" and row != "save-store":
        raise Refused("only save-store takes --span")
    if getattr(args, "allow_other_radio", False) and not getattr(args, "from_file", None):
        raise Refused("--allow-other-radio goes only with --from")
    if getattr(args, "keep_10_11", False) and row != "restore-app":
        raise Refused("only restore-app takes --keep-10-11")
    if getattr(args, "allow_older_image", False) and row != "flash-boot-test":
        raise Refused("only flash-boot-test takes --allow-older-image")
    if getattr(args, "from_file", None) and row not in ("restore-store", "flash-boot-test"):
        raise Refused("only restore-store takes --from (and flash-boot-test: the stores, then its ELF)")
    if row in WRITE_ROWS and not args.write and not dry_run:
        raise Refused("%s writes flash: it needs --write" % row)
    value = getattr(args, "value", None)
    if value is not None and (row != "ft8-mode" or not 0 <= value <= FT8_MODE_MAX):
        raise Refused("only ft8-mode takes --value, 0-%d" % FT8_MODE_MAX)
    if row in RAM_ROWS and not args.write and not dry_run and not (row == "ft8-mode" and value is None):
        raise Refused("%s writes a RAM word: it needs --write" % row if row in ("key", "ft8-mode") else
                      "%s halts, writes a RAM word and resets into the ROM: it needs --write" % row)
    if row == "key":
        k = getattr(args, "key", None)
        if k is None or not 0 <= k < 32:
            raise Refused("key needs --key 0-31 (key-code's codes; --long for a long press)")
    if row in RESET_ROWS and not getattr(args, "reset", False) and not dry_run:
        raise Refused("%s halts and restarts the radio: it needs --reset" % row)
    if getattr(args, "reset", False) and row not in RESET_ROWS:
        raise Refused("only %s take --reset" % ", ".join(RESET_ROWS))
    if args.write and row in RESET_ROWS:
        raise Refused("%s writes no flash: it takes --reset, not --write" % row)
    if row in ("flash-boot-test", "diag", "key-code", "symbol", "ft8-mode", "store-fault", "relay-start"):
        if not args.elf:
            raise Refused("%s needs an ELF file" % row)
    elif args.elf and row not in ("core-state", "store-fault"):
        raise Refused("only flash-boot-test, diag, key-code and core-state take a file")
    if row == "gpio" and not args.label:
        raise Refused("gpio needs --label (rx, tx or a key name)")
    if row in LABEL_ROWS and row != "gpio" and not args.label:
        raise Refused("%s needs --label (%s)" % (row, SET[row]))
    if row == "encoder" and args.label not in ("cw", "ccw"):
        raise Refused("encoder needs --label cw or --label ccw")
    cap, power_off = getattr(args, "cap", None), getattr(args, "power_off", False)
    if row not in ("save-poll", "watch") and (cap is not None or power_off):
        raise Refused("only save-poll takes --cap and --power-off")
    if row == "watch" and power_off:
        raise Refused("only save-poll takes --power-off")
    wset, settle, events, min_ms, stuck_s = (getattr(args, k, None) for k in
                                             ("wset", "settle", "events", "min_ms", "stuck_s"))
    if row != "watch" and (wset or any(x is not None for x in (settle, events, min_ms, stuck_s))):
        raise Refused("only watch takes --set, --settle, --events, --min-ms and --stuck-s")
    if args.label and not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,31}", args.label):
        raise Refused("label must be lower-case letters, digits and dashes")

    if row == "probe":
        return [], ctx
    if row == "gpio":
        return (["init", "mdw 0x%08x" % RCC_AHB4ENR, "mdw 0x%08x" % EXTI_CPUPR1]
                + ["mdw 0x%08x 10" % (GPIO_BASE + 0x400 * i) for i in range(len(PORTS))]
                + ["mdw 0x%08x 4" % SPI2_REGS, "shutdown"]), ctx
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
    if row == "save-poll":
        cap = POLL_CAP if cap is None else cap
        if not 1 <= cap <= 600:
            raise Refused("--cap must be 1-600 s")
        stamp = utc("%Y%m%dT%H%M%SZ")
        ctx.update(cap=cap, power_off=power_off, tmp=tmp,
                   folder=os.path.join(args.store_dir, "calib-" + stamp))
        if os.path.exists(ctx["folder"]):
            raise Refused("%s exists: not overwriting it" % ctx["folder"])
        loop = (POLL_TMPL.replace("@D@", tcl_path(tmp)).replace("@CAP@", str(cap * 1000))
                .replace("@PAIRS@", str(POLL_PAIRS if power_off else 1)))
        return ["init", loop, "shutdown"], ctx
    if row == "watch":
        if wset not in WATCH_WORDS:
            raise Refused("watch needs --set keys, --set encoder or --set bt")
        cap = WATCH_CAP if cap is None else cap
        settle = WATCH_SETTLE if settle is None else settle
        if not 1 <= cap <= 600:
            raise Refused("--cap must be 1-600 s")
        if not 1 <= settle < cap:
            raise Refused("--settle must be at least 1 s and less than --cap")
        if events is not None and not 1 <= events <= 99:
            raise Refused("--events must be 1-99")
        min_ms = WATCH_MIN_MS_SET.get(wset, WATCH_MIN_MS) if min_ms is None else min_ms
        stuck_s = WATCH_STUCK_S if stuck_s is None else stuck_s
        if not 1 <= min_ms <= 5000:
            raise Refused("--min-ms must be 1-5000")
        if not 1 <= stuck_s <= 600:
            raise Refused("--stuck-s must be 1-600")
        ctx.update(set=wset, cap=cap, settle=settle, events=events, tmp=tmp, min_ms=min_ms,
                   stuck_s=stuck_s)
        loop = (watch_tmpl(wset).replace("@D@", tcl_path(tmp)).replace("@CAP@", str(cap * 1000))
                .replace("@SETTLE@", str(settle * 1000)))
        return ["init", loop, "shutdown"], ctx
    if row == "tune":
        return (["init", "mdw 0x%08x %d" % (EXP_CACHE, EXP_WORDS),
                 "mdw 0x%08x %d" % (PLL_OBJ, PLL_WORDS), "mdw 0x%08x 4" % SPI4_REGS]
                + ["mdw 0x%08x" % ts_addr(o) for o, _ in TUNE_WORDS]
                + ["mdb 0x%08x 1" % ts_addr(o) for o, _ in TUNE_BYTES]
                + ["mdb 0x%08x 1" % a for a in FLAG_BYTES + [AB_SAVED]] + ["shutdown"]), ctx
    if row == "keys":
        rd = (["mdw 0x%08x" % KEYMAP, "mdw 0x%08x" % EXTI_CPUPR1]
              + ["mdw 0x%08x" % (GPIO_BASE + 0x400 * PORTS.index(p) + 0x10) for p in KEY_PORTS]
              + ["mdw 0x%08x %d" % (EXP_CACHE, EXP_WORDS)])
        return ["init"] + rd + ["sleep 500"] + rd + ["shutdown"], ctx
    if row == "encoder":
        rd = "mdw 0x%08x" % (GPIO_BASE + 0x400 * PORTS.index("D") + 0x10)
        return ["init"] + [rd] * ENC_SAMPLES + ["shutdown"], ctx
    if row == "audio":
        rd = (["mdw 0x%08x 4" % a for _, a in DMA2_STREAMS])
        return (["init", "mdw 0x%08x" % SAI2]
                + ["mdw 0x%08x 4" % (SAI2 + o) for _, o in SAI_BLOCKS]
                + ["mdw 0x%08x" % a for _, a in DMAMUX1_CH]
                + rd + ["sleep 100"] + rd + ["shutdown"]), ctx
    if row == "flash-state":
        return (["init", "mdw 0x%08x %d" % (FLASH_REGS, FLASH_REG_WORDS)]
                + ["mdw 0x%08x %d" % (FLASH_BASE + n * SECTOR, FS_WORDS) for n in FS_SECTORS]
                + ["shutdown"]), ctx
    if row == "heartbeat":
        rd = "mdw 0x%08x %d" % (HB_ADDR, HB_WORDS)
        return ["init", rd, "sleep 1000", rd] + HB_CORE + ["shutdown"], ctx
    if row == "symbol":
        ctx["sym"] = args.sym or SYM_DEFAULT
        ctx["sym_off"] = args.offset or 0
        ctx["sym_a"], ctx["sym_n"], ctx["sym_b0"], ctx["sym_len"] = symbol_span(
            args.elf, ctx["sym"], ctx["sym_off"], args.words, getattr(args, "bytes", None))
        rd = "mdw 0x%08x %d" % (ctx["sym_a"], ctx["sym_n"])
        return ["init", rd, "sleep 1000", rd, "shutdown"], ctx
    if row == "diag":
        if getattr(args, "since", None):
            ctx["since"] = read_since(args.since)
            ctx["since_wf"] = since_wf(args.since)
        for n in (DIAG_WORDS_SC, DIAG_WORDS_BK, DIAG_WORDS_DMA, DIAG_WORDS_RX, DIAG_WORDS):    # the newest layout the symbol's size holds
            ctx["diag_n"] = n
            try:
                a = diag_symbol(args.elf, words=n)
                break
            except Refused as ex:
                if " bytes in " not in str(ex) or n == DIAG_WORDS:
                    raise
        ctx["diag"] = a
        ctx["lcdlog"] = g = diag_symbol(args.elf, LCDLOG_SYM, LCDLOG_WORDS, need=False)
        rd = "mdw 0x%08x %d" % (a, ctx["diag_n"])
        log = ["mdw 0x%08x %d" % (g, LCDLOG_WORDS)] if g is not None else []
        ctx["stk"] = stk = stack_span(args.elf)                  # issue #153: the stack fill's gap, read whole
        if stk["fill"] is not None and not stk["why"]:
            ctx["stk_dump"] = os.path.join(tmp, "stack-gap.bin")
            log += (["mdw 0x%08x" % stk["brk"]] if stk["brk"] is not None else []) + [
                "dump_image %s 0x%08x 0x%x" % (tcl_path(ctx["stk_dump"]), stk["end"], stk["estack"] - stk["end"])]
        ctx["exps"] = e = diag_symbol(args.elf, EXPS_SYM, EXPS_WORDS, need=False)
        for n in (RFPD_WORDS, RFPD_WORDS_LO, RFPD_WORDS_VARIANT, RFPD_WORDS_OLD):   # an older image's 7, 5 or 4 words
            ctx["rfpd_n"] = n
            try:
                r = diag_symbol(args.elf, RFPD_SYM, n, need=False)
                break
            except Refused as ex:
                if " bytes in " not in str(ex) or n == RFPD_WORDS_OLD:
                    raise
        ctx["rfpd"] = r
        try:
            ctx["store_n"] = STORE_WORDS
            ctx["store"] = diag_symbol(args.elf, STORE_SYM, STORE_WORDS, need=False)
        except Refused:
            ctx["store_n"] = 2                                  # an image before rx-store
            ctx["store"] = diag_symbol(args.elf, STORE_SYM, 2, need=False)
        ctx["mpu"] = diag_symbol(args.elf, MPU_SYM, MPU_WORDS, need=False)
        ctx["lkd"], ctx["lkd_n"] = None, LKD_WORDS
        for n in (LKD_WORDS, LKD_WORDS_OLD):
            try:
                ctx["lkd"], ctx["lkd_n"] = diag_symbol(args.elf, LKD_SYM, n, need=False), n
                break
            except Refused as ex:
                if " bytes in " not in str(ex):
                    raise                                       # neither size: an image before dial-own, no dial line
        ctx["knob"] = diag_symbol(args.elf, KNOB_SYM, KNOB_WORDS, need=False)   # an image before enc-step: none
        for n in (JS8D_WORDS_ALL, JS8D_WORDS):                            # js8-all-speeds: 33 words; before it 12
            try:
                ctx["js8d"], ctx["js8d_n"] = diag_symbol(args.elf, JS8D_SYM, n, need=False), n   # an image before fix-370: none
                break
            except Refused as ex:
                if " bytes in " not in str(ex) or n == JS8D_WORDS:
                    raise
        for n in (TXL_WORDS_SUPPLY, TXL_WORDS_RAW, TXL_WORDS):            # pa-record-2: 22 words; txlast-raw 20; before 15
            try:
                ctx["txl"], ctx["txl_n"] = diag_symbol(args.elf, TXL_SYM, n, need=False), n   # tx-meter; None before it
                break
            except Refused as ex:
                if " bytes in " not in str(ex) or n == TXL_WORDS:
                    raise
        for n in (CPU_WORDS_BLK, CPU_WORDS):                              # audio-late: 23 words; before it 19
            try:
                ctx["cpu"], ctx["cpu_n"] = diag_symbol(args.elf, CPU_SYM, n, need=False), n   # cpu-idle; None before it or built out
                break
            except Refused as ex:
                if " bytes in " not in str(ex) or n == CPU_WORDS:
                    raise
        log += ["mdw 0x%08x %d" % (x, n) for x, n in ((e, EXPS_WORDS), (r, ctx["rfpd_n"]), (ctx["store"], ctx["store_n"]),
                                                      (ctx["mpu"], MPU_WORDS), (ctx["lkd"], ctx["lkd_n"]),
                                                      (ctx["knob"], KNOB_WORDS), (ctx["js8d"], ctx["js8d_n"]), (ctx["txl"], ctx["txl_n"]),
                                                      (ctx["cpu"], ctx["cpu_n"]))
                if x is not None]
        log += ["mdw 0x%08x %d" % (HB_ADDR, HB_WORDS), "mdw 0x%08x 3" % DTCM_REC]   # issue #153
        return ["init", rd, "sleep 1000", rd] + log + ["shutdown"], ctx
    if row == "relay-start":
        ctx["exps"] = rstart_symbol(args.elf, EXPS_SYM, RSTART_EXP_WORDS, False)
        ctx["rly"] = rstart_symbol(args.elf, RSTART_RLY_SYM, RSTART_RLY_WORDS, True)
        rd = ["mdw 0x%08x %d" % (ctx["exps"], RSTART_EXP_WORDS), "mdw 0x%08x %d" % (ctx["rly"], RSTART_RLY_WORDS)]
        return ["init"] + rd + ["sleep 1000"] + rd + ["shutdown"], ctx
    if row == "key-code":
        ctx["keylog"] = a = diag_symbol(args.elf, KEYLOG_SYM, KEYLOG_WORDS)
        ctx["keylog_n"] = KEYLOG_WORDS
        try:                                                 # rx-keys added the timing word
            diag_symbol(args.elf, KEYLOG_SYM, KEYLOG_WORDS + 1)
            ctx["keylog_n"] = KEYLOG_WORDS + 1
        except Refused as ex:
            if " bytes in " not in str(ex):
                raise
        ctx["names"] = key_names()
        return ["init", "mdw 0x%08x %d" % (a, ctx["keylog_n"]), "shutdown"], ctx
    if row == "rom-check":
        return list(ROM_CHECK_CMDS), ctx
    if row == "rom-dfu":
        return rom_enter_cmds(), ctx
    if row == "key":
        ctx["word"] = key_word(args.key, args.long)
        return key_cmds(ctx["word"]), ctx
    if row == "ft8-mode":
        ctx["ft8_addr"], ctx["value"] = ft8_mode_addr(args.elf), value
        return ft8_mode_cmds(ctx["ft8_addr"], value), ctx
    if row == "dtcm-reset":
        return dtcm_cmds(), ctx
    if row == "iwdg-reset":
        return iwdg_cmds(False), ctx
    if row == "fault-ignore":
        return list(FAULT_CMDS), ctx
    if row == "store-fault":
        syms, name = elf_symbols(args.elf), args.sym or SF_SYM
        for n in (name, "Reset_Handler"):
            if n not in syms:
                raise Refused("%s: no %s in its symbols" % (args.elf, n))
        stop, entry = syms[name][0] & ~1, syms["Reset_Handler"][0] & ~1
        for n, a in ((name, stop), ("Reset_Handler", entry)):
            if not APP_LO <= a < IMG_HI:
                raise Refused("%s at 0x%08x is not in sectors 1-11" % (n, a))
        ctx.update(sf_sym=name, stop=stop, entry=entry)
        return store_fault_cmds(stop, entry), ctx
    if row == "reset-run":
        return list(RESET_RUN_CMDS), ctx
    if row == "core-state":
        ctx["syms"] = elf_symbols(args.elf) if args.elf else None
        ctx["tick"] = ctx["syms"].get("uwTick", (None,))[0] if ctx["syms"] else None
        ctx["elf"] = args.elf
        return core_cmds(ctx["tick"]), ctx

    if row == "save-store":
        ctx["stamp"] = utc("%Y%m%dT%H%M%SZ")
        ctx["folder"] = os.path.join(args.store_dir, "store-" + ctx["stamp"])
        if os.path.exists(ctx["folder"]):
            raise Refused("%s exists: not overwriting it" % ctx["folder"])
        ctx["span"] = lo, n, _, _, tag = SPANS[getattr(args, "span", "14")]
        ctx["dumps"] = [os.path.join(tmp, "%s-%d.bin" % (tag, i)) for i in (1, 2)]
        return (["init"] + ["dump_image %s 0x%08x 0x%x" % (tcl_path(d), lo, n)
                            for d in ctx["dumps"]] + ["shutdown"]), ctx
    if row == "store-check":  # keyslot-fix: read only, judged on its own, no backup needed
        ctx["dump"] = os.path.join(tmp, "chanstore-readback.bin")
        return ["init", "dump_image %s 0x%08x 0x%x" % (tcl_path(ctx["dump"]), CHS_LO,
                                                       len(CHS_SECTORS) * SECTOR), "shutdown"], ctx
    if row == "settings-read":  # settings-check: read only, no backup; key slots never print their bytes
        ctx.update(dump=os.path.join(tmp, "settings-readback.bin"), ids=args.ids or [], dials=args.dials)
        return ["init", "dump_image %s 0x%08x 0x%x" % (tcl_path(ctx["dump"]), SET_LO,
                                                       (len(SET_SECTORS) + len(CHS_SECTORS)) * SECTOR), "shutdown"], ctx
    backup, h = load_backup(args, row in WRITE_ROWS, dry_run)
    ctx["backup"], ctx["hash"] = backup, h
    if row == "verify-app":
        ctx["dump"] = os.path.join(tmp, "app-readback.bin")
        return ["init", "dump_image %s 0x%08x 0x%x" % (tcl_path(ctx["dump"]), APP_LO,
                                                       IMG_HI - APP_LO), "shutdown"], ctx
    if row == "verify-store":
        ctx["dump"] = os.path.join(tmp, "store-readback.bin")
        ctx["store_dir"] = args.store_dir
        return ["init", "dump_image %s 0x%08x 0x%x" % (tcl_path(ctx["dump"]), STORE_LO,
                                                       STORE_HI - STORE_LO), "shutdown"], ctx
    if row == "verify-protected":
        ctx["dumps"] = [(n, os.path.join(tmp, "sector%d-readback.bin" % n)) for n in PROTECTED]
        ctx["store_dir"] = args.store_dir
        return (["init"] + ["dump_image %s 0x%08x 0x%x" % (tcl_path(d), FLASH_BASE + n * SECTOR,
                                                           SECTOR) for n, d in ctx["dumps"]]
                + ["shutdown"]), ctx
    if row == "restore-app":
        lo, img = APP_LO, backup[APP_LO - FLASH_BASE:IMG_HI - FLASH_BASE]   # layout-11-2: 1-11, stock V3.7.7's too
        ctx.update(elf="the stock app", last=11, keep=app_in_9(backup), store_dir=args.store_dir)
        if getattr(args, "keep_10_11", False):
            if not ctx["keep"]:
                raise Refused("the backup's app goes on into sectors 10-11: --keep-10-11 would leave only part of it")
            img = img[:APP_HI - APP_LO]
            _APP_RESTORE["cmd"] = "restore-app --keep-10-11 --write"
        else:                                  # layout-11: 10-11 may hold the only copy of an older build's settings
            ctx["room"] = [os.path.join(tmp, "room-%d.bin" % n) for n in range(10, 14)]
    elif row == "restore-store":  # the config and channel stores our image writes
        lo, img = STORE_LO, (store_file(args.from_file) if getattr(args, "from_file", None)
                             else backup[STORE_LO - FLASH_BASE:STORE_W_HI - FLASH_BASE])
    elif row == "restore-all":    # one halted session: the stores, then the app
        parts = [(STORE_LO, backup[STORE_LO - FLASH_BASE:STORE_W_HI - FLASH_BASE]),
                 (APP_LO, backup[APP_LO - FLASH_BASE:APP_HI - FLASH_BASE])]
    else:
        lo, img, segs = elf_image(args.elf)
        ctx["segs"] = segs
        at, allow = image_store(img), getattr(args, "allow_older_image", False)
        ctx["elf"], ctx["older"] = os.path.basename(args.elf), at is not None and at < STORE_NEW_LO
        if ctx["older"] and not allow:         # store-next-3: over the new store only with the flag
            if getattr(args, "from_file", None):
                st = store_file(args.from_file)
                found = new_store_in([st[n * SECTOR:n * SECTOR + 32] for n in (2, 3)])
                if found:
                    raise Refused(OLDER % (ctx["elf"], "the --from file holds", " and ".join(map(str, found))) + OLDER_SO)
            else:
                ctx["heads"] = [os.path.join(tmp, "head-%d.bin" % n) for n in (12, 13)]
        if lo + len(img) > APP_HI and not getattr(args, "from_file", None):
            ctx["room"] = [os.path.join(tmp, "room-%d.bin" % n) for n in range(10, 14)]
            ctx["last"] = (lo + len(img) - 1 - FLASH_BASE) // SECTOR
        if allow:
            _BOOT_AGAIN["cmd"] = "flash-boot-test %s --allow-older-image --write" % args.elf
        if getattr(args, "from_file", None):   # one halted session: the saved stores, then the app
            st = store_file(args.from_file)
            if lo + len(img) > APP_HI:         # layout-11: the image is in 10-11 too: only the new store of the file is written
                if unmoved([st[n * SECTOR:(n + 1) * SECTOR] for n in range(4)]):
                    raise Refused(OLD_KEPT % (ctx["elf"], (lo + len(img) - 1 - FLASH_BASE) // SECTOR, "the --from file has") + OLD_FLASH)
                parts = [(STORE_NEW_LO, st[2 * SECTOR:]), (lo, img)]
            else:
                parts = [(STORE_LO, st), (lo, img)]
            ctx["stores"] = os.path.basename(args.from_file)
            _BOOT_AGAIN["cmd"] = "flash-boot-test %s --from %s%s --write" % (args.elf, args.from_file,
                                                                              " --allow-older-image" if allow else "")
    if row != "restore-all" and not ctx.get("stores"):
        parts = [(lo, img)]
    if row in ("restore-app", "restore-all"):
        check_vectors(APP_LO, dict(parts)[APP_LO], "the backup's app")
    ctx["chunks"] = plan_chunks(parts, tmp, dry_run)
    return write_cmds(ctx["chunks"]), ctx


def plan_chunks(parts, tmp, dry_run=False):
    """One (address, data, file to write, file read back) per part and flash bank, the files to write made."""
    chunks = []
    for i, (addr, data) in enumerate(x for a, b in parts for x in split_banks(a, b)):
        check_bound(addr, len(data))
        f = os.path.join(tmp, "write-%d.bin" % i)
        rb = os.path.join(tmp, "readback-%d.bin" % i)
        if not dry_run:
            with open(f, "wb") as fh:
                fh.write(data)
        chunks.append((addr, data, f, rb))
    return chunks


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
    spi = words_at(reads, SPI2_REGS, 4)
    if spi is None:
        raise RunError("SPI2 reads missing from openocd output")
    line = spi2_regs_line(spi[0], spi[2], spi[3])
    s.append(line)
    rec.add(line)
    return 0, s


def spi2_cfg2_text(c):
    """CFG2's fields that decide what the panel sees: AFCNTR 1 keeps SCK and MOSI driven."""
    return "AFCNTR %d, SSM %d, MASTER %d, mode %d" % (c >> 31 & 1, c >> 26 & 1, c >> 22 & 1,
                                                     (c >> 25 & 1) * 2 + (c >> 24 & 1))


def spi2_regs_line(cr1, cfg1, cfg2):
    return ("SPI2 CR1 %08x CFG1 %08x CFG2 %08x: SPE %d, %s, MBR /%d"
            % (cr1, cfg1, cfg2, cr1 & 1, spi2_cfg2_text(cfg2), 2 << (cfg1 >> 28 & 7)))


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


def exp_out(w, n):
    """An expander object's output half: the half that isn't its address byte (a guess)."""
    if w & 0xFF == 0x40 + 2 * n:
        return w >> 16, "hi"
    if w >> 16 & 0xFF == 0x40 + 2 * n:
        return w & 0xFFFF, "lo"
    return w & 0xFFFF, "lo?"


def decode_tune(reads, rec, label):
    exp = words_at(reads, EXP_CACHE, EXP_WORDS)
    obj = words_at(reads, PLL_OBJ, PLL_WORDS)
    spi = words_at(reads, SPI4_REGS, 4)
    tw = [words_at(reads, ts_addr(o), 1) for o, _ in TUNE_WORDS]
    if exp is None or obj is None or spi is None or None in tw:
        raise RunError("tune reads missing from openocd output")
    b = lambda a: "??" if byte_at(reads, a) is None else "%02x" % byte_at(reads, a)
    o3, h3 = exp_out(exp[3], 3)
    o4, h4 = exp_out(exp[4], 4)
    bit = lambda v, n: v >> n & 1
    s = ["tune %s: expanders 0-7: %s" % (label, " ".join("%08x" % w for w in exp)),
         "exp 3 (%s): bit 2 %d, bit 3 %d, bit 10 %d, strobe 11 %d, relay %d"
         % (h3, bit(o3, 2), bit(o3, 3), bit(o3, 10), bit(o3, 11), o3 >> 12 & 0xF),
         "exp 4 (%s): pins 15 7 8 = %d %d %d, pins 9-12 = 0x%x"
         % (h4, bit(o4, 15), bit(o4, 7), bit(o4, 8), o4 >> 9 & 0xF),
         "SPI4 obj +04-+1c: %s" % " ".join("%08x" % w for w in obj[1:8]),
         "SPI4 obj +20 %02x, +23 %02x; SPI4 CR1 %08x CFG1 %08x (clock /%d, %d-bit)"
         % (obj[8] & 0xFF, obj[8] >> 24, spi[0], spi[2], 2 ** ((spi[2] >> 28 & 7) + 1),
            (spi[2] & 0x1F) + 1),
         "settings: " + ", ".join("%s %s" % (n, b(ts_addr(o))) for o, n in TUNE_BYTES),
         "A/B saved copy %s; TX IF %d Hz; mode offset %08x" % (b(AB_SAVED), tw[0][0], tw[1][0]),
         "flags: " + " ".join("%08x=%s" % (a, b(a)) for a in FLAG_BYTES)]
    rec.add(*s)
    return 0, s


def decode_keys(reads, rec, label):
    km = [words_at(reads, KEYMAP, 1, i) for i in (0, 1)]
    pr = [words_at(reads, EXTI_CPUPR1, 1, i) for i in (0, 1)]
    idr = [[words_at(reads, GPIO_BASE + 0x400 * PORTS.index(p) + 0x10, 1, i) for p in KEY_PORTS]
           for i in (0, 1)]
    exp = [words_at(reads, EXP_CACHE, EXP_WORDS, i) for i in (0, 1)]
    if None in km + pr + exp or None in idr[0] + idr[1]:
        raise RunError("keys reads missing from openocd output")
    bits = [n for n in range(32) if km[0][0] >> n & 1]
    named = ", ".join("%d %s" % (n, KEY_NAMES.get(n, "(unnamed)")) for n in bits) or "none"
    s = ["keys %s: key map %08x then %08x: bits %s" % (label, km[0][0], km[1][0], named),
         "EXTI CPUPR1 %08x then %08x" % (pr[0][0], pr[1][0]),
         "IDR " + " ".join("P%s %04x" % (p, v[0] & 0xFFFF) for p, v in zip(KEY_PORTS, idr[0])),
         "exp 0 %08x, exp 3 %08x (the stock's copies)" % (exp[0][0], exp[0][3])]
    steady = km[0] == km[1] and idr[0] == idr[1]
    if not steady:
        s.append("FAIL: the reads 0.5 s apart differ: hold the key through the read")
        s.append("a word that changes with nothing held: use watch --set keys")
    rec.add(*s)
    return (0 if steady else 3), s


def decode_encoder(reads, rec, label):
    a = GPIO_BASE + 0x400 * PORTS.index("D") + 0x10
    smp = [(v[0] >> 4 & 1, v[0] >> 5 & 1) for ad, w, v in reads if ad == a and w == 4]
    if len(smp) != ENC_SAMPLES:
        raise RunError("encoder: %d of %d samples in openocd output" % (len(smp), ENC_SAMPLES))
    a_edges = b_edges = skipped = count = 0
    for (pa, pb), (na, nb) in zip(smp, smp[1:]):
        if pa != na and pb != nb:
            skipped += 1
        elif pa != na:
            a_edges += 1
            count += 1 if na == nb else -1    # the stock's rule at each A edge
        elif pb != nb:
            b_edges += 1
    s = ["encoder %s: %d samples, A (PD4) %d%d first, %d%d last (A B)"
         % (label, len(smp), smp[0][0], smp[0][1], smp[-1][0], smp[-1][1]),
         "A edges %d, B edges %d, the stock's count %+d, skipped states %d"
         % (a_edges, b_edges, count, skipped)]
    ok = skipped == 0 and a_edges > 0
    if not ok:
        s.append("FAIL: %s: run it again, turning slower" % (
            "states skipped between samples" if skipped else "no A edge seen"))
    rec.add(*s, "samples (A B): " + " ".join("%d%d" % x for x in smp))
    return (0 if ok else 3), s


SAI_DS = {2: 8, 3: 10, 4: 16, 5: 20, 6: 24, 7: 32}
SAI_MODE = ("master tx", "master rx", "slave tx", "slave rx")


def decode_audio(reads, rec, label):
    gcr = words_at(reads, SAI2, 1)
    blk = [words_at(reads, SAI2 + o, 4) for _, o in SAI_BLOCKS]
    mux = [words_at(reads, a, 1) for _, a in DMAMUX1_CH]
    st = [[words_at(reads, a, 4, i) for _, a in DMA2_STREAMS] for i in (0, 1)]
    if None in [gcr] + blk + mux + st[0] + st[1]:
        raise RunError("audio reads missing from openocd output")
    s = ["audio %s: SAI2 GCR %08x" % (label, gcr[0])]
    for (n, _), (cr1, cr2, frcr, slotr) in zip(SAI_BLOCKS, blk):
        s.append("SAI2 %s CR1 %08x CR2 %08x FRCR %08x SLOTR %08x: %s, %s-bit, %s%s, "
                 "frame %d, %d slots, enabled %04x"
                 % (n, cr1, cr2, frcr, slotr, SAI_MODE[cr1 & 3], SAI_DS.get(cr1 >> 5 & 7, "?"),
                    "on" if cr1 >> 16 & 1 else "off", ", DMA" if cr1 >> 17 & 1 else "",
                    (frcr & 0xFF) + 1, (slotr >> 8 & 0xF) + 1, slotr >> 16))
    for i, ((n, _), (cr, ndtr, par, m0ar)) in enumerate(zip(DMA2_STREAMS, st[0])):
        req = mux[i][0] & 0xFF
        s.append("DMA2 S%d CR %08x (%s, %s, %s%s) NDTR %d then %d, PAR %08x M0AR %08x, "
                 "request %d %s"
                 % (n, cr, "on" if cr & 1 else "off", ("p2m", "m2p", "m2m", "?")[cr >> 6 & 3],
                    "circular" if cr >> 8 & 1 else "normal", ", double" if cr >> 18 & 1 else "",
                    ndtr & 0xFFFF, st[1][i][1] & 0xFFFF, par, m0ar, req,
                    DMAMUX_IDS.get(req, "")))
    rec.add(*s)
    return 0, s


def sr_text(sr):
    return "+".join(n for b, n in SPI_SR_BITS if sr >> b & 1) or "none"


def stage_text(st):
    if st in STAGES:
        return ("stage %d %s" if st < 0x10 else "stage 0x%02x %s") % (st, STAGES[st])
    if st & 0xFFFF0000 in (0xEE040000, 0xEE050000):
        n, sr = st >> 16 & 0xFF, st & 0xFFFF
        return ("failed at stage %d (%s): SPI2 SR 0x%04x (%s)"
                % (n, "SPI2" if n == 4 else "panel", sr, sr_text(sr)))
    if st & 0xFFFFFF00 == 0xEE000000:
        return "failed at stage %d (%s)" % (st & 0xFF, STAGES.get(st & 0xFF, "?"))
    return "stage unknown 0x%08x" % st


def exc_text(n):
    n &= 0x1FF
    return "%d %s" % (n, EXCEPTIONS.get(n) or ("IRQ %d" % (n - 16) if n >= 16 else "unknown"))


def fault_text(b, exc=exc_text):
    """The heartbeat's fault record (words 5-10): stacked PC and LR, CFSR, HFSR, BFAR, IPSR."""
    return ("PC 0x%08x LR 0x%08x CFSR 0x%08x HFSR 0x%08x BFAR 0x%08x" % tuple(b[5:10])
            + ", exception %s" % exc(b[10]))


def diag_exc_text(n):
    n &= 0x1FF
    return (exc_text(n) if n in EXCEPTIONS or n >= 16
            else "%d %s" % (n, SYS_EXCEPTIONS.get(n, "unknown")))


def uptime_text(ms):
    return "%d h %02d min %02d s" % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60)


def hb_diag_line(reads, rec):
    """diag (issue #153), one line: the heartbeat once, its fault record (kept until power-off)
    and the boot-fault count. A missing read or block is said, never an error: older images."""
    b, c = words_at(reads, HB_ADDR, HB_WORDS), words_at(reads, DTCM_REC, 3)
    for name, a, w in (("heartbeat", HB_ADDR, b), ("boot-fault count", DTCM_REC, c)):
        if w is not None:
            rec.add("%s 0x%08x: %s" % (name, a, hexes(w)))
    if b is None:
        s = ["heartbeat: not read"]
    elif b[0] != HB_MAGIC:
        s = ["heartbeat: no magic (0x%08x), no uptime or fault record" % b[0]]
    else:
        s = ["heartbeat: %s, loops %d, %s"
             % (stage_text(b[1]), b[2], "uptime %s (tick %d ms at the last loop pass)"
                % (uptime_text(b[3]), b[3]) if b[2] else "no main loop pass yet"),
             "last fault since power-on: %s"
             % (fault_text(b, diag_exc_text) if b[4] == HB_FAULT else "none")]
    if c is None:
        s.append("boot faults: not read")
    elif c[0] == BF_MAGIC and c[1] == ~c[2] & 0xFFFFFFFF and c[1] <= BF_MAX:
        s.append("boot faults: %d in a row (count valid%s)"
                 % (c[1], ", the store stays closed" if c[1] >= BF_CLOSE else ""))
    else:
        s.append("boot faults: no valid count (magic 0x%08x, n 0x%08x, ~n 0x%08x), the image reads 0"
                 % tuple(c))
    return "; ".join(s)


def core_text(reads):
    d = words_at(reads, DHCSR, 1)
    if d is None:
        return "core: DHCSR not read"
    st = [n for bit, n in ((17, "halted"), (18, "sleeping"), (19, "locked up")) if d[0] >> bit & 1]
    pcs = [words_at(reads, DWT_PCSR, 1, i) for i in range(3)]
    pc = ["0x%08x" % p[0] for p in pcs if p is not None and p[0] not in (0, 0xFFFFFFFF)]
    return "core: DHCSR 0x%08x (%s), PC samples %s" % (
        d[0], ", ".join(st) or "running", " ".join(pc) or "none (DWT off, halted or locked up)")


# flash-state (store-12): bank 2's registers and the first four flash words of the config
# store's page 0 (sector 10) and of the channel store (sector 12), read on the running core
FLASH_REGS, FLASH_REG_WORDS = 0x52002000, 0x164 // 4 + 1     # ACR to ECC_FA2
FLASH_REG_NAMES = (("OPTSR_CUR", 0x01C), ("CR1", 0x00C), ("SR1", 0x010), ("CR2", 0x10C),
                   ("SR2", 0x110), ("PRAR_CUR2", 0x128), ("SCAR_CUR2", 0x130),
                   ("WPSN_CUR2", 0x138), ("ECC_FA2", 0x160))
FS_SECTORS, FS_WORDS = (10, 12), 32
FLASH_SR_LOW = ((0, "BSY"), (1, "WBNE"), (2, "QW"), (3, "CRC_BUSY"), (16, "EOP"), (27, "CRCEND"))
FLASH_CR_BITS = ((0, "LOCK"), (1, "PG"), (2, "SER"), (3, "BER"), (6, "FW"), (7, "START"))


def flash_area(v):
    """PRAR or SCAR: the area's start and end in bank 2, or none (start past end)."""
    lo, hi = v & 0xFFF, v >> 16 & 0xFFF
    if lo > hi:
        return "none"
    return "0x%08x-0x%08x" % (0x08100000 + 256 * lo, 0x08100000 + 256 * hi + 255)


def decode_flash_state(reads, rec):
    regs = words_at(reads, FLASH_REGS, FLASH_REG_WORDS)
    secs = [words_at(reads, FLASH_BASE + n * SECTOR, FS_WORDS) for n in FS_SECTORS]
    if regs is None or any(w is None for w in secs):
        raise RunError("flash-state reads missing from openocd output")
    r = {n: regs[o // 4] for n, o in FLASH_REG_NAMES}
    rec.add(*("%s 0x%08x" % (n, r[n]) for n, _ in FLASH_REG_NAMES))
    bits = lambda v, names: " ".join(n for b, n in names if v >> b & 1) or "clear"
    sr = lambda v: bits(v, tuple(sorted(FLASH_SR_LOW + STORE_SR2)))
    wp = [8 + i for i in range(8) if not r["WPSN_CUR2"] >> i & 1]
    s = ["flash regs: OPTSR_CUR 0x%08x (SWAP_BANK %d); CR1 0x%08x (%s); SR1 0x%08x (%s)"
         % (r["OPTSR_CUR"], r["OPTSR_CUR"] >> 31, r["CR1"], bits(r["CR1"], FLASH_CR_BITS),
            r["SR1"], sr(r["SR1"])),
         "bank 2: CR2 0x%08x (%s); SR2 0x%08x (%s); ECC_FA2 0x%08x"
         % (r["CR2"], bits(r["CR2"], FLASH_CR_BITS), r["SR2"], sr(r["SR2"]), r["ECC_FA2"]),
         "bank 2 protection: WPSN_CUR2 0x%08x (write-protected: %s); PCROP %s; secure %s"
         % (r["WPSN_CUR2"], " ".join("sector %d" % n for n in wp) or "none",
            flash_area(r["PRAR_CUR2"]), flash_area(r["SCAR_CUR2"]))]
    for n, w in zip(FS_SECTORS, secs):
        for f in range(FS_WORDS // 8):
            fw = w[8 * f:8 * f + 8]
            rec.add("sector %d word %d: %s" % (n, f, " ".join("%08x" % x for x in fw)))
            s.append("sector %d word %d (0x%08x): %s"
                     % (n, f, FLASH_BASE + n * SECTOR + 32 * f,
                        "blank" if all(x == 0xFFFFFFFF for x in fw)
                        else " ".join("%08x" % x for x in fw)))
    return 0, s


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
        s.append("fault: " + fault_text(b))
    else:
        s.append("fault record: none (0x%08x)" % b[4])
    if not moving:
        s.append(core_text(reads))
    ok = b[1] in HB_LOOPING and moving and not fault
    s.append("verdict: %s" % ("running" if ok else "not running as expected"))
    return (0 if ok else 3), s


def read_file(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError:
        return None


def decode_eeprom(reads, ctx, rec):
    """Save the cache only if the store byte reads 0x00 or 0xAA, the same both times, the
    two reads agree, and the header is one the stock's copy writes."""
    store = [v[0] for a, w, v in reads if a == STORE_BYTE and w == 1]
    dumps = [read_file(d) for d in ctx["dumps"]]
    if len(store) != 2 or any(d is None or len(d) != EEPROM_CACHE_SIZE for d in dumps):
        raise RunError("eeprom-cache reads missing or short in openocd output")
    s = ["store byte (0x%08x): %02x before, %02x after" % (STORE_BYTE, store[0], store[1])]
    rec.add(*s)
    if store[0] != store[1]:
        return 2, s + ["refused: the store byte changed between its reads; nothing saved"]
    if store[0] not in STORE_OK:
        why = STORE_BAD.get(store[0], "not a state the stock sets")
        return 2, s + ["refused: the store byte is %s, so the cache isn't the stock's EEPROM "
                       "copy; nothing saved" % why]
    s.append("store state: %s" % STORE_OK[store[0]])
    rec.add(s[-1])
    if dumps[0] != dumps[1]:
        return 3, s + ["the cache changed between its two reads; nothing saved"]
    kind, at_copy = dumps[0][0], dumps[0][1]
    if kind not in EEPROM_TYPES:
        s.append("refused: the cache header's type isn't a usable EEPROM type, so the stock "
                 "hasn't copied the chip since boot; nothing saved")
        rec.add(s[-1])
        return 2, s
    s.append("cache header type: %d" % kind)
    rec.add(s[-1])
    if at_copy != HEADER_STORE:
        s.append("refused: the cache header's store byte isn't 0x%02x; nothing saved"
                 % HEADER_STORE)
        rec.add(s[-1])
        return 2, s
    path = rec.path[:-len(".txt")] + ".bin"
    os.makedirs(rec.dir, exist_ok=True)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "wb") as f:
        f.write(dumps[0])
    h = hashlib.sha256(dumps[0]).hexdigest()
    s += ["eeprom-cache: %d bytes from 0x%08x, sha256 %s" % (len(dumps[0]), EEPROM_CACHE, h),
          "saved: %s" % path]
    rec.add(*s[-2:])
    return 0, s


def ms_utc(ms):
    t = datetime.datetime.fromtimestamp(ms / 1000, datetime.timezone.utc)
    return t.strftime("%H:%M:%S.") + "%03d UTC" % (ms % 1000)


def openocd_poll(cmds, timeout, rec, title, press):
    """openocd with its output read as it comes: the press line shows at the first poll."""
    exe = openocd_exe()
    argv = [exe] + OPENOCD_CFG
    for c in cmds:
        argv += ["-c", c]
    p = subprocess.Popen(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, text=True, pass_fds=RL.fds())
    killed = []
    timer = threading.Timer(timeout, lambda: (killed.append(1), p.kill()))
    timer.start()
    lines, shown = [], False
    try:
        for line in p.stdout:
            lines.append(line)
            if not shown and line.startswith("sp-poll "):
                print(press, flush=True)
                shown = True
        rc = p.wait()
    finally:
        timer.cancel()
    out = "".join(lines)
    rec.session(title, argv, "timeout" if killed else rc, out)
    if killed:
        raise RunError("openocd took longer than %d s and was stopped" % timeout)
    return rc, out, shown


def decode_poll(out, ctx, rec):
    """A save is the store byte at 0xAA, then 0x00; the copy is kept from a pair of reads
    taken after it that match, with the store byte still 0x00 after them."""
    polls, pairs, fail, end = [], [], None, None
    for line in out.splitlines():
        m = POLL_LINE.match(line.strip())
        if not m:
            continue
        kind, t, rest = m.group(1), int(m.group(2)), (m.group(3) or "").split()
        try:
            if kind == "poll":
                polls.append((t, int(rest[0], 0), int(rest[1], 0)))
            elif kind == "pair":
                pairs.append((t, int(rest[0]), int(rest[1], 0)))
            elif kind == "fail" and fail is None:
                fail = (t, " ".join(rest)[:80])
            elif kind == "end":
                end = t
        except (IndexError, ValueError):
            raise RunError("can't read the poll line %r" % line.strip()[:80])
    if end is None:
        raise RunError("the poll loop didn't finish: %s" % first_error(out))
    prev = None
    for t, s, kind in polls:
        if s != prev:
            rec.add("%s store byte %02x, header type %d" % (ms_utc(t), s, kind))
            prev = s
    if polls:
        rec.add("%d polls, %s to %s" % (len(polls), ms_utc(polls[0][0]), ms_utc(polls[-1][0])))
    if fail:
        rec.add("%s read failed: %s" % (ms_utc(fail[0]), fail[1]))
    po, cap = ctx["power_off"], ctx["cap"]
    for _, s, _ in polls:
        if s not in STORE_OK:
            return 2, ["refused: the store byte read 0x%02x, %s; nothing saved"
                       % (s, STORE_BAD.get(s, "not a state the stock sets"))]
    if not any(s == 0xAA for _, s, _ in polls):
        if fail:
            raise RunError("lost the target before a save was seen: %s" % fail[1])
        return 4, ["no save seen within %d s (the store byte stayed 0x00); nothing saved" % cap]
    if not pairs:
        if fail and po:
            return 5, ["the target went away before the copy was read after the save; "
                       "nothing saved"]
        if fail:
            raise RunError("lost the target after the save, before the copy was read: %s"
                           % fail[1])
        return 4, ["the store byte reached 0xaa but didn't return to 0x00 within %d s; "
                   "nothing saved" % cap]
    good, why = None, ""
    for t, n, s2 in pairs:
        a, b = (read_file(os.path.join(ctx["tmp"], "poll-%d-%s.bin" % (n, x))) for x in "ab")
        if s2 != 0x00:
            why = "the store byte read 0x%02x after the two reads" % s2
        elif a is None or b is None or EEPROM_CACHE_SIZE != len(a) or len(a) != len(b):
            why = "a read of the copy is missing or short"
        elif a != b:
            why = "the two reads of the copy differ"
        else:
            why, good = "", a
        rec.add("%s pair %d: %s" % (ms_utc(t), n, why or "the two reads match"))
    if good is None:
        if po:
            return 5, ["no matching pair of reads after the save (last: %s); nothing saved"
                       % why]
        return 3, ["%s; nothing saved" % why]
    kind = good[0]
    if kind not in EEPROM_TYPES or good[1] != HEADER_STORE:
        return 2, ["refused: the copy's header isn't one the stock's copy writes (type %d); "
                   "nothing saved" % kind]
    h = hashlib.sha256(good).hexdigest()
    try:
        os.makedirs(ctx["folder"])
        p = os.path.join(ctx["folder"], "eeprom-cache.bin")
        fd = os.open(p, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "wb") as f:
            f.write(good)
        with open(p + ".sha256", "w") as f:
            f.write("%s  eeprom-cache.bin\n" % h)
    except OSError as e:
        raise RunError("can't save to %s: %s" % (ctx["folder"], e.strerror))
    rec.add("saved %s sha256 %s" % (p, h[:16]))
    return 0, ["saved: %s" % p, "sha256 %s" % h[:16],
               "store byte 0x00 (%s)" % STORE_OK[0x00], "header type %d" % kind]


def bt_tokens(buf):
    """The module's upper-case words in the buffer, in order, and how many were withheld.
    A known word counts unless it follows ':' or '='. Any other word counts only at the
    start of a message (after CR, LF, NUL, '+' or the buffer's start) and when not made
    of hex letters alone, so names, PINs and address pieces after a separator never do."""
    toks, held = [], 0
    for m in BT_WORD.finditer(buf):
        w, prev = m.group().decode(), buf[m.start() - 1:m.start()]
        if w in BT_KNOWN and prev not in (b":", b"="):
            toks.append(w)
        elif (w not in BT_KNOWN and prev in (b"", b"\r", b"\n", b"\0", b"+")
              and not re.fullmatch("[A-F]+", w)):
            toks.append(w)
        else:
            held += 1
    return toks, held


class Watch:
    """The watch loop's lines, read as they come: the baseline, then events."""

    def __init__(self, s, gap, raw_path, min_ms=0, stuck_ms=0):
        self.s, self.gap, self.ws, self.raw_path = s, gap, WATCH_WORDS[s], raw_path
        self.min_ms, self.stuck = min_ms, stuck_ms
        self.trig = [s != "keys" or name == "map" for name, _, _, _ in self.ws]
        self.blips, self.rebased, self.since, self.loose = [], [], {}, [0] * len(self.ws)
        self.prev, self.logged, self.keep, self.left = None, None, True, 0
        self.base = self.ab = self.buf = self.raw = None
        self.noisy = [0] * len(self.ws)
        self.t0 = self.go = self.end = self.fail = self.last = None
        self.n, self.passes, self.events, self.cur = 0, 0, [], None
        self.start_tok, self.tok, self.btok, self.held, self.bheld = [], [], [], 0, 0
        self.stopped, self.retries = False, []

    def feed(self, kind, t, rest):
        """One loop line; returns it as the record keeps it (no buffer bytes)."""
        self.last = t
        if kind == "start":
            self.t0 = t
        elif kind == "go":
            self.go = t
        elif kind == "retry":
            self.retries.append(t)
        elif kind == "fail":
            self.fail = (t, rest[:80])
        elif kind in ("tick", "end"):
            self.n = int(rest.split()[0]) if rest.split() else self.n
            self.end = t if kind == "end" else None
            if self.go is not None and self.prev is not None and self.stuck:
                n0 = len(self.rebased)     # passes come only on a change: ticks check too
                self.rebase(t, self.prev)
                if len(self.rebased) > n0:
                    self.step(t, [(v ^ b) & ~z for v, b, z in
                                  zip(self.prev, self.base, self.noisy)], None)
            self.close(t)
        elif kind == "pass":
            return self.take(t, rest)
        return ("wr-%s %d %s" % (kind, t, rest)).rstrip()

    def take(self, t, rest):
        f, nw = rest.split(), len(self.ws)
        try:
            n, vals = int(f[0]), [int(x, 16) if x.startswith("0x") else int(x) for x in f[1:]]
        except (IndexError, ValueError):
            raise RunError("can't read the watch line at %d" % t)
        if len(vals) != nw + (BT_BUF_LEN if self.s == "bt" else 0):
            raise RunError("the watch line at %d has %d values" % (t, len(vals)))
        self.n, self.passes = n, self.passes + 1
        sc = [v & m for v, (_, _, _, m) in zip(vals, self.ws)]
        if self.base is None:
            self.base = list(sc)
        buf = bytes(v & 0xFF for v in vals[nw:]) if self.s == "bt" else None
        self.keep = (self.prev is None or t - self.logged >= WATCH_LOG_MS or buf != self.buf
                     or any((a ^ b) & ~z for a, b, z in zip(sc, self.prev, self.noisy)))
        if self.keep:
            self.logged = t
        else:
            self.left += 1
        self.prev = sc
        if self.go is None:
            self.noisy = [z | (v ^ b) for z, v, b in zip(self.noisy, sc, self.base)]
        else:
            self.rebase(t, sc)
            self.step(t, [(v ^ b) & ~z for v, b, z in zip(sc, self.base, self.noisy)], vals[0])
        if self.s == "encoder":
            self.ab = (vals[0] >> 4 & 1, vals[0] >> 5 & 1)
        line = "wr-pass %d %s" % (t, " ".join(f[:1 + nw]))
        if self.s == "bt":
            if buf != self.buf:
                self.bt_pass(t, buf)
            line += " (buffer withheld)"
        return line

    def rebase(self, t, sc):
        """A bit changed for longer than --stuck-s moves to the baseline, and out of the
        open event, so it holds nothing open."""
        if not self.stuck:
            return
        for i, (v, b, z) in enumerate(zip(sc, self.base, self.noisy)):
            d, live = (v ^ b) & ~z, self.since.setdefault(i, {})
            for k in [k for k in live if not d >> k & 1]:
                del live[k]
            for k in (k for k in range(32) if d >> k & 1) if d else ():
                if t - live.setdefault(k, t) > self.stuck:
                    del live[k]
                    self.base[i] ^= 1 << k
                    self.rebased.append((t, i, k))
                    if self.cur is not None:
                        self.cur["bits"][i] &= ~(1 << k)

    def step(self, t, off, raw):
        c = self.cur
        if any(o for o, g in zip(off, self.trig) if g):
            if c is None or (c["end"] is not None and t - c["end"] > self.gap):
                self.close(t, True)
                c = self.cur = {"start": t, "end": None, "bits": [0] * len(off), "count": 0,
                                "skip": 0}
            c["end"] = None
        elif c is not None and c["end"] is None:
            c["end"] = t
        if c is not None and (c["end"] is None or t - c["end"] <= self.gap):
            c["bits"] = [x | y for x, y in zip(c["bits"], off)]
        else:
            self.loose = [x | y for x, y in zip(self.loose, off)]
        if self.s == "encoder" and raw is not None and c is not None and c["end"] in (None, t):
            (pa, pb), na, nb = self.ab, raw >> 4 & 1, raw >> 5 & 1
            if pa != na and pb != nb:
                c["skip"] += 1
            elif pa != na:
                c["count"] += 1 if na == nb else -1    # the stock's rule at each A edge
            d = (ENC_CYCLE[(na, nb)] - ENC_CYCLE[(pa, pb)]) & 3
            if d in (1, 3):                            # whole cycles, as our decoder counts
                c["pos"] = c.get("pos", 0) + (1 if d == 1 else -1)
                if (na, nb) == (1, 1):
                    key = {4: "afirst", -4: "bfirst"}.get(c["pos"])
                    if key:
                        c[key] = c.get(key, 0) + 1
                    c["pos"] = 0

    def close(self, t, force=False):
        c = self.cur
        if c is not None and c["end"] is not None and (force or t - c["end"] > self.gap):
            if not any(x for x, g in zip(c["bits"], self.trig) if g):
                pass                     # only bits moved to the baseline: listed with those
            elif c["end"] - c["start"] < self.min_ms:
                self.blips.append(c)
            else:
                self.events.append(c)
            self.cur = None

    def finish(self):
        c = self.cur
        if c is not None and c["end"] is None:
            c["end"], c["open"] = self.last, True
            self.events.append(c)
            self.cur = None
        elif c is not None:
            self.close(c["end"], True)

    def bit(self, i, k):
        return self.names([1 << k if j == i else 0 for j in range(len(self.ws))])

    def bt_pass(self, t, buf):
        changed = (sum(a != b for a, b in zip(buf, self.buf)) if self.buf is not None
                   else BT_BUF_LEN - buf.count(0))
        toks, held = bt_tokens(buf)
        if self.buf is None:
            self.start_tok = toks
        else:
            for w in dict.fromkeys(toks):
                if toks.count(w) > self.btok.count(w):
                    self.tok.append((t, w, changed))
            self.held += max(0, held - self.bheld)
        self.buf, self.btok, self.bheld = buf, toks, held
        if self.raw is None:
            fd = os.open(self.raw_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            self.raw = os.fdopen(fd, "wb")
        self.raw.write(t.to_bytes(8, "little") + buf)

    def names(self, bits, most=99):
        out = []
        for (name, _, _, _), v in zip(self.ws, bits):
            for b in range(32):
                if v >> b & 1:
                    out.append("map.%d %s" % (b, KEY_NAMES.get(b, "?")) if name == "map"
                               else "bt-audio" if name == "bt-audio"
                               else "%s%d" % (name, b) if re.fullmatch("P[A-K]", name)
                               else "%s.%d" % (name, b))
        more = " +%d more" % (len(out) - most) if len(out) > most else ""
        return ", ".join(out[:most]) + more


def pack(head, parts, width=100):
    lines, cur = [], head
    for p in parts:
        if cur.strip() and len(cur) + len(p) + 2 > width:
            lines.append(cur.rstrip("; "))
            cur = "  "
        cur += p + "; "
    return lines + [cur.rstrip("; ")]


def watch_summary(w, ctx, rec):
    w.finish()
    go = w.go if w.go is not None else w.t0 + ctx["settle"] * 1000
    rel = lambda t: (t - go) / 1000.0
    dur = ((w.end or w.last) - w.t0) / 1000.0
    s = ["watch %s: %d passes in %.1f s (about %.0f a second), %d differed; baseline %d s"
         % (w.s, w.n, dur, w.n / dur if dur else 0, w.passes, ctx["settle"]),
         "noisy in the baseline, left out: %s" % (w.names(w.noisy, 8) or "none")]
    rec.add(s[1].replace(w.names(w.noisy, 8), w.names(w.noisy)) if any(w.noisy) else s[1])
    evs = w.events[:ctx["events"]] if ctx["events"] else w.events
    parts = []
    for k, e in enumerate(evs, 1):
        p = "%d +%.1f %.1fs %s" % (k, rel(e["start"]), (e["end"] - e["start"]) / 1000.0,
                                   w.names(e["bits"], 3))
        if w.s == "encoder":
            p += " count %+d detents A-first %d B-first %d%s" % (
                e["count"], e.get("afirst", 0), e.get("bfirst", 0),
                " skip %d" % e["skip"] if e["skip"] else "")
        if e.get("open"):
            p += " (still on at the end)"
        parts.append(p)
        rec.add("event %d: %s to %s: %s%s" % (k, ms_utc(e["start"]), ms_utc(e["end"]),
                                               w.names(e["bits"]), p[p.find(" count"):]
                                               if w.s == "encoder" else ""))
    if parts:
        s += pack("events (n +start length bits): ", parts)
    if w.blips:
        s += pack("blips under %d ms, not counted (%d): " % (w.min_ms, len(w.blips)),
                  ["+%.1f %d ms %s" % (rel(e["start"]), e["end"] - e["start"],
                                       w.names(e["bits"], 2)) for e in w.blips[:12]]
                  + (["+%d more" % (len(w.blips) - 12)] if len(w.blips) > 12 else []))
        for e in w.blips:
            rec.add("blip: %s, %d ms: %s" % (ms_utc(e["start"]), e["end"] - e["start"],
                                             w.names(e["bits"])))
    if w.rebased:
        s += pack("changed for more than %d s, moved to the baseline: " % (w.stuck // 1000),
                  ["%s +%.1f" % (w.bit(i, k), rel(t)) for t, i, k in w.rebased[:12]]
                  + (["+%d more" % (len(w.rebased) - 12)] if len(w.rebased) > 12 else []))
        for t, i, k in w.rebased:
            rec.add("moved to the baseline at %s: %s" % (ms_utc(t), w.bit(i, k)))
    if any(w.loose):
        s.append("changed outside events, not counted: %s" % w.names(w.loose, 8))
    if w.retries:
        s.append("%d reads failed once and were tried again (the link held), first at +%.1f s"
                 % (len(w.retries), rel(w.retries[0])))
    if w.left:
        s.append("%d passes left out of the record (they differed only in noisy bits; one a "
                 "second is kept)" % w.left)
    after = [x for x in w.tok if x[0] >= go]
    if w.s == "bt":
        s.append("buffer at the start: %s" % (", ".join(dict.fromkeys(w.start_tok))
                                              or "no words"))
        tp = ["%s +%.1f (%d bytes)" % (x[1], rel(x[0]), x[2]) for x in w.tok]
        for x in w.tok:
            rec.add("%s word %s (%d bytes changed)" % (ms_utc(x[0]), x[1], x[2]))
        if tp:
            s += pack("words (+time from the act line): ", tp)
        if w.held:
            s.append("%d other words withheld (after ':' or '=', or hex letters only)" % w.held)
        if w.raw_path and os.path.exists(w.raw_path):
            s.append("raw buffer: %s" % w.raw_path)
    if w.fail or (w.end is None and not w.stopped):
        why = w.fail[1] if w.fail else "openocd stopped without the loop's end line"
        s.append("the link dropped at +%.1f s: %s; the log so far is kept"
                 % (rel(w.fail[0] if w.fail else w.last), why))
        return 3, s
    if not evs and not after:
        s.append("no event seen in %d s after the baseline" % (ctx["cap"] - ctx["settle"]))
        return 4, s
    s.append("%s" % ("stopped after %d events" % ctx["events"]
                     if ctx["events"] and len(w.events) >= ctx["events"] else "ran to the cap"))
    return 0, s


def run_watch(cmds, ctx, rec):
    """The watch loop, its output read as it comes: the act line shows when the baseline
    ends, and a stop file ends the loop after --events events."""
    exe = openocd_exe()
    argv = [exe] + OPENOCD_CFG
    for c in cmds:
        argv += ["-c", c]
    os.makedirs(rec.dir, exist_ok=True)
    w = Watch(ctx["set"], WATCH_GAP_MS[ctx["set"]], rec.path[:-4] + "-bt-raw.bin",
              ctx.get("min_ms", WATCH_MIN_MS) if ctx["set"] in ("keys", "encoder") else 0,
              ctx.get("stuck_s", WATCH_STUCK_S) * 1000)
    timeout = ctx["cap"] + 60
    p = subprocess.Popen(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, text=True, pass_fds=RL.fds())
    killed = []
    timer = threading.Timer(timeout, lambda: (killed.append(1), p.kill()))
    timer.start()
    kept, stop_at = [], None
    try:
        for line in p.stdout:
            m = WATCH_LINE.match(line.strip())
            if not m:
                kept.append(line.rstrip("\n"))
                continue
            kind, t = m.group(1), int(m.group(2))
            text = w.feed(kind, t, m.group(3) or "")
            if kind == "go":
                print("act now (%s): %s" % (ms_utc(t), WATCH_ACT[ctx["set"]]), flush=True)
            if kind != "pass" or w.keep:
                kept.append(text)         # passes left out are counted in the summary
            if ctx["events"] and stop_at is None and len(w.events) >= ctx["events"]:
                open(os.path.join(ctx["tmp"], "stop"), "w").close()
                stop_at = time.monotonic()
            elif stop_at is not None and not w.stopped and time.monotonic() - stop_at > 5:
                w.stopped = True                  # the loop didn't see the stop file
                p.kill()
        rc = p.wait()
    finally:
        timer.cancel()
        if w.raw:
            w.raw.close()
    rec.session("watch %s" % ctx["set"], argv, "timeout" if killed else rc, "\n".join(kept))
    if killed and not w.fail:
        w.fail = (w.last or 0, "openocd took longer than %d s and was stopped" % timeout)
    if w.t0 is None:
        raise RunError("the watch loop didn't start: %s" % first_error("\n".join(kept)))
    return watch_summary(w, ctx, rec)


def decode_verify(ctx, rec):
    got = read_file(ctx["dump"])
    want = ctx["backup"][APP_LO - FLASH_BASE:IMG_HI - FLASH_BASE]
    if got is None or len(got) != len(want):
        raise RunError("readback of sectors 1-11 missing or short")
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
                   "device sectors 1-11 sha256 %s" % h]
    return 0, ["verify-app: sectors 1-11 match the backup", "sha256 %s" % h]


def newest_copy(store_dir):
    """The newest store-*/sector14.bin (stamps sort as time): (name, bytes) or None."""
    found = sorted(glob.glob(os.path.join(store_dir, "store-*", "sector14.bin")))
    if not found:
        return None
    data = read_file(found[-1])
    if data is None or len(data) != SECTOR:
        return None
    return os.path.basename(os.path.dirname(found[-1])), data


def decode_protected(ctx, rec):
    """Sectors 0, 14, 15 against the backup (14 may equal the newest save-store copy)."""
    s, bad = [], []
    for n, path in ctx["dumps"]:
        got = read_file(path)
        if got is None or len(got) != SECTOR:
            raise RunError("readback of sector %d missing or short" % n)
        want = ctx["backup"][n * SECTOR:(n + 1) * SECTOR]
        g, w = hashlib.sha256(got).hexdigest(), hashlib.sha256(want).hexdigest()
        rec.add("sector %d: device %s backup %s %s" % (n, g, w, "ok" if g == w else "DIFFERS"))
        s.append("sector %d: %s" % (n, "match" if g == w else "differs"))
        if g != w and n == 14:
            cp = newest_copy(ctx["store_dir"])
            if cp and cp[1] == got:
                s[-1] = "sector 14: differs from the backup, matches the saved copy %s" % cp[0]
                rec.add("sector 14 matches saved copy %s" % cp[0])
                continue
        if g != w:
            bad.append(str(n))
    if bad:
        return 3, s + ["verify-protected: sectors %s differ from the backup: stop, the install "
                       "touched a protected sector" % ", ".join(bad)]
    return 0, s + ["verify-protected: sectors 0, 14, 15 match the backup"]


def store_file(path):
    """restore-store --from: a save-store --span 10-13 file, checked against its .sha256. Exactly
    sectors 10-13 long, so no byte of it can reach sector 14 or 15."""
    data, n = read_file(path), STORE_W_HI - STORE_LO
    if data is None:
        raise Refused("can't read %s" % path)
    if len(data) != n:
        raise Refused("%s is %d bytes, not 0x%x (sectors 10-13): one longer would reach sector 14;"
                      " nothing written" % (path, len(data), n))
    try:
        with open(path + ".sha256") as f:
            want = f.read().split()[0]
    except (OSError, IndexError):
        raise Refused("%s.sha256 missing or empty: nothing written" % path)
    if hashlib.sha256(data).hexdigest() != want:
        raise Refused("%s doesn't match its .sha256: nothing written" % path)
    _STORE_RESTORE.update(cmd="restore-store --from %s --write" % path,
                          what="stores (sectors 10-13) restored from %s" % os.path.basename(path))
    return data


def decode_save(ctx, rec):
    lo, n, name, what, _ = ctx.get("span", SPANS["14"])
    a, b = read_file(ctx["dumps"][0]), read_file(ctx["dumps"][1])
    if a is None or b is None or len(a) != n or len(b) != n:
        raise RunError("readback of %s missing or short" % what)
    ha, hb = hashlib.sha256(a).hexdigest(), hashlib.sha256(b).hexdigest()
    rec.add("%s read 1 sha256 %s, read 2 %s" % (what, ha[:16], hb[:16]))
    if a != b:
        return 3, ["save-store: the two reads of %s differ (%s, %s): nothing saved"
                   % (what, ha[:16], hb[:16])]
    try:
        os.makedirs(ctx["folder"])
        p = os.path.join(ctx["folder"], name)
        with open(p, "wb") as f:
            f.write(a)
        with open(p + ".sha256", "w") as f:
            f.write("%s  %s\n" % (ha, name))
        if ctx.get("unit"):   # fix-6-1 3: which radio it came from
            with open(p + ".unit", "w") as f:
                f.write("%s  chip unique ID, sha256 first 16 hex\n" % ctx["unit"])
    except OSError as e:
        raise RunError("can't save to %s: %s" % (ctx["folder"], e.strerror))
    rec.add("saved %s sha256 %s" % (p, ha[:16]))
    return 0, ["save-store: %s read twice, identical; sha256 %s" % (what, ha[:16]),
               "saved: %s" % p]


# store-check (keyslot-fix): ours' channel store in sectors 12-13, judged by the checks the
# firmware's own store code makes (firmware/chanstore/chanstore.c: header_kind, chanstore_open's
# pick of the active sector, scan_active; store-v3-2: the CHS2 store, firmware/chanstore/chs2.c
# header_kind, chs2_open's pick and scan_log). Read only. A word the flash's ECC can't read faults the
# firmware's read and is skipped there; here it fails the dump instead.
CHS_SECTORS = (12, 13)
CHS_LO = FLASH_BASE + CHS_SECTORS[0] * SECTOR
CHS_MAGIC, CHS_FW, CHS_EXT, CHS_TAG = 0x31534843, 32, 16, 0xA5   # "CHS1"
CHS_LAYOUTS = (2, 3)   # CHANSTORE_REC_LAYOUT_2, CHANSTORE_REC_LAYOUT; any other is read only
CHS_LAYOUT_CHANX = 3   # the layout that allows a chan+ext entry
CHS_CHAN, CHS_EXTE, CHS_CHANX = 1, 2, 3   # entry types T_CHAN, T_EXT, T_CHANX
CHS_MODELS = {1: (1000, 0x74)}  # chanstore.c models[], by model id: (channels, record bytes)
CHS_MODEL = 1                   # CHANSTORE_MODEL_PMR171


def chs_header(sec, model=CHS_MODEL):
    """header_kind: (0, None, None) no header (blank or torn), (1, generation, layout) ours, layout
    2 or 3, (2, None, None) ours, magic and CRC good, of another layout or model (the firmware
    opens it read only), (3, generation, 0x83) CHS2 with a base that checks (store-v3-2)."""
    if sec[:4] != struct.pack("<I", CHS_MAGIC):
        return 0, None, None
    if struct.unpack_from("<I", sec, 28)[0] != zlib.crc32(sec[:28]):
        return 0, None, None
    n, size = CHS_MODELS[model]
    same = struct.unpack_from("<HH", sec, 8) == (n, size) and tuple(sec[12:14]) == (model, CHS_EXT)
    if same and sec[14] in CHS_LAYOUTS:
        return 1, struct.unpack_from("<I", sec, 4)[0], sec[14]
    if not same or sec[14] != CHS2_LAYOUT or struct.unpack_from("<H", sec, 22)[0] != CHS2_SETTINGS:
        return 2, None, None
    if chs2_header(sec, model) is None:   # store-v3-2: a CHS2 header over a base that doesn't check
        return 0, None, None
    return 3, struct.unpack_from("<I", sec, 4)[0], CHS2_LAYOUT


def chs_scan(sec, model=CHS_MODEL, layout=CHS_LAYOUT_CHANX):
    """scan_active: channels and exts with a good entry (a chan+ext entry is both, and only in
    layout 3), entries skipped, words free at the end, chan+ext entries good."""
    n_ch, words = CHS_MODELS[model][0], len(sec) // CHS_FW
    chan, ext, chanx, bad, w, nxt = set(), set(), set(), 0, 1, 1
    while w < words:
        e = sec[w * CHS_FW:(w + 1) * CHS_FW]
        if e == b"\xff" * CHS_FW:
            w += 1
            continue
        words_of = 4 if e[1] in (CHS_CHAN, CHS_CHANX) else 1   # entry_words: unknown type 1
        n = min(words_of if e[0] == CHS_TAG else 1, words - w)
        e, k = sec[w * CHS_FW:(w + n) * CHS_FW], n * CHS_FW - 4
        types = (CHS_CHAN, CHS_EXTE) + ((CHS_CHANX,) if layout == CHS_LAYOUT_CHANX
                                        and CHS_MODELS[model][1] + 4 <= 4 * CHS_FW - 8 else ())
        if (e[0] == CHS_TAG and e[1] in types
                and struct.unpack_from("<H", e, 2)[0] < n_ch
                and n == words_of
                and struct.unpack_from("<I", e, k)[0] == zlib.crc32(e[:k])):
            c = struct.unpack_from("<H", e, 2)[0]
            if e[1] != CHS_EXTE:
                chan.add(c)
            if e[1] != CHS_CHAN:
                ext.add(c)
            if e[1] == CHS_CHANX:
                chanx.add(c)
        else:
            bad += 1
        w += n
        nxt = w
    return len(chan), len(ext), bad, words - nxt, len(chanx)


# store-v3-2: CHS2 (chs2.h): header byte 14 0x83, a base after the header (setting map and values, the
# key slots, the channel, ext and inline maps, the records, the exts), then a log of entries.
CHS2_LAYOUT, CHS2_V2BASE = 0x83, 0x82   # 0x82: store-v2's base, never released: another layout, read only
CHS2_SETTINGS, CHS2_KEYS, CHS2_KEY, CHS2_PAIRS, CHS2_MAPB = 1024, 4, 48, 6, 128
CHS2_SETVAL = CHS2_SETTINGS // 8
CHS2_KEYS_AT = CHS2_SETVAL + 2 * CHS2_SETTINGS
CHS2_CHMAP = CHS2_KEYS_AT + CHS2_KEYS * CHS2_KEY
CHS2_EXMAP, CHS2_INMAP, CHS2_RECS = CHS2_CHMAP + CHS2_MAPB, CHS2_CHMAP + 2 * CHS2_MAPB, CHS2_CHMAP + 3 * CHS2_MAPB
CHS2_CHAN, CHS2_EXT, CHS2_KEYE, CHS2_SET, CHS2_CHANX, CHS2_CHANI = 1, 2, 3, 4, 5, 6
CHS2_GAP = 7   # T_GAP: marks the bad words before it as a cut's, not a fault
CHS2_GEN = 8   # T_GEN: the copy's generation, its log's first word (store-next-5)
CHS_INLINE, CHS_MAX_REC = 4, 4 * CHS_FW - 8   # CHANSTORE_EXT_INLINE, CHANSTORE_MAX_REC


def chs_bits(m, n):
    return [i for i in range(n) if m[i >> 3] >> (i & 7) & 1]


def chs2_base_bytes(model, nch, nx, nin):
    return CHS2_RECS + nch * CHS_MODELS[model][1] + nin * CHS_INLINE + (nx - nin) * CHS_EXT


def chs2_header(sec, model=CHS_MODEL):
    """chs2.c header_kind for a header of layout 0x83: (bw, nch, nx, nin) when its base checks,
    None when it doesn't (a torn copy, never read)."""
    n_ch, words = CHS_MODELS[model][0], len(sec) // CHS_FW
    bw, nch, nx = struct.unpack_from("<HHH", sec, 16)
    if nch > n_ch or nx > n_ch or bw < -(-chs2_base_bytes(model, 0, 0, 0) // CHS_FW) or 1 + bw > words:
        return None
    b = sec[CHS_FW:CHS_FW * (1 + bw)]
    m = lambda off: b[off:off + CHS2_MAPB]
    nin = len(chs_bits(m(CHS2_INMAP), n_ch))
    if any(i & ~x & 0xFF for i, x in zip(m(CHS2_INMAP), m(CHS2_EXMAP))):
        return None   # an inline bit with no ext
    size = chs2_base_bytes(model, nch, nx, nin)
    if (nin > nx or bw != -(-size // CHS_FW) or zlib.crc32(b[:size]) != struct.unpack_from("<I", sec, 24)[0]
            or len(chs_bits(m(CHS2_CHMAP), n_ch)) != nch or len(chs_bits(m(CHS2_EXMAP), n_ch)) != nx):
        return None
    return bw, nch, nx, nin


def chs2_scan(sec, model=CHS_MODEL):
    """chs2.c index_store and scan_log: the live settings, key slots, channels and exts, the log's
    entries by kind, entries skipped, words free at the end. Key slots are counted, never shown."""
    n_ch, rec = CHS_MODELS[model]
    words = len(sec) // CHS_FW
    bw = chs2_header(sec, model)[0]
    b = sec[CHS_FW:]
    sets = set(chs_bits(b[:CHS2_SETVAL], CHS2_SETTINGS))
    keys = {k for k in range(CHS2_KEYS) if b[CHS2_KEYS_AT + k * CHS2_KEY]}   # byte 0 zero: empty
    chan = set(chs_bits(b[CHS2_CHMAP:], n_ch))
    inl = set(chs_bits(b[CHS2_INMAP:], n_ch))
    ext = {c: c in inl for c in chs_bits(b[CHS2_EXMAP:], n_ch)}   # channel: its ext is inline
    room = rec + CHS_INLINE <= CHS_MAX_REC

    def words_of(t):
        if t == CHS2_CHAN:
            return 4
        if t in (CHS2_CHANI, CHS2_CHANX):
            return (8 + rec + (CHS_INLINE if t == CHS2_CHANI else CHS_EXT) + CHS_FW - 1) // CHS_FW
        return 2 if t == CHS2_KEYE else 1
    kinds = dict.fromkeys((CHS2_CHAN, CHS2_EXT, CHS2_KEYE, CHS2_SET, CHS2_CHANX, CHS2_CHANI), 0)
    vals = {i: struct.unpack_from("<H", b, CHS2_SETVAL + 2 * i)[0] for i in sets}
    bad, w, nxt, gap, lost = 0, 1 + bw, 1 + bw, -1, 0
    while w < words:
        e = sec[w * CHS_FW:(w + 1) * CHS_FW]
        if e == b"\xff" * CHS_FW:
            w += 1
            continue
        n = min(words_of(e[1]) if e[0] == CHS_TAG else 1, words - w)
        e, k = sec[w * CHS_FW:(w + n) * CHS_FW], n * CHS_FW - 4
        t, a = e[1], struct.unpack_from("<H", e, 2)[0]
        both = t == CHS2_CHANX or (t == CHS2_CHANI and room)
        ok = (e[0] == CHS_TAG and (both or CHS2_CHAN <= t <= CHS2_SET or t in (CHS2_GAP, CHS2_GEN)) and n == words_of(t)
              and struct.unpack_from("<I", e, k)[0] == zlib.crc32(e[:k]))
        if not ok and w == 1 + bw and e[0] == CHS_TAG and t == CHS2_GEN:
            pass                    # store-next-7: the generation word holds no save: none is lost with it
        elif not ok and gap < 0:    # fix-6-2 2: scan_log's run of words that didn't check
            gap = w
        elif ok and gap >= 0:       # a cut tears only the last write, which the next save marks with a T_GAP
            lost += not (t == CHS2_GAP and w - gap <= a)
            gap = -1
        used = True
        if ok and t == CHS2_CHAN and a < n_ch:
            chan.add(a)
        elif ok and t == CHS2_EXT and a < n_ch:
            ext[a] = False
        elif ok and both and a < n_ch:
            chan.add(a)
            ext[a] = t == CHS2_CHANI
        elif ok and t == CHS2_KEYE and a < CHS2_KEYS:
            (keys.add if e[4] else keys.discard)(a)
        elif ok and t == CHS2_SET and 1 <= e[2] <= CHS2_PAIRS and e[3] == 0:
            for j in range(e[2]):
                i = struct.unpack_from("<H", e, 4 + 4 * j)[0]
                if i < CHS2_SETTINGS:
                    sets.add(i)
                    vals[i] = struct.unpack_from("<H", e, 6 + 4 * j)[0]
        elif ok and t in (CHS2_GAP, CHS2_GEN):
            used = False
            bad -= 1
        else:
            used = False
        if used:
            kinds[t] += 1
        else:
            bad += 1
        w += n
        nxt = w
    return {"settings": len(sets), "keys": len(keys), "channels": len(chan), "exts": len(ext),
            "inline": sum(ext.values()), "kinds": kinds, "bad": bad, "free": words - nxt,
            "lost": lost, "vals": vals, "keyset": sorted(keys)}


def chs_newer(kinds, good):
    """chs2_open and chanstore_open's pick: the newer generation, as (int32_t)(gen[1] - gen[0]) > 0."""
    if all(good):
        d = (kinds[1][1] - kinds[0][1]) & 0xFFFFFFFF
        return 1 if 0 < d < 0x80000000 else 0
    return 0 if good[0] else 1


def store_verdict(secs, model=CHS_MODEL):
    """(code, lines) for sectors 12 and 13's bytes: 0 valid, 3 not."""
    kinds = [chs_header(s, model) for s in secs]
    blank = [s == b"\xff" * len(s) for s in secs]
    lines = []
    for i, n in enumerate(CHS_SECTORS):
        k, g, lay = kinds[i]
        lines.append("sector %d: %s" % (n, "blank" if blank[i]
                     else "header good, generation %d, layout %d" % (g, lay) if k == 1
                     else "header good, CHS2 (layout 0x83), generation %d" % g if k == 3
                     else "header good, layout byte 0x82: store-v2's base, never released, read only"
                     if k == 2 and secs[i][14] == CHS2_V2BASE
                     else "header good, another layout or model (layout byte %d)" % secs[i][14] if k == 2
                     else "CHS2 header good, base doesn't check (a torn copy: never read)"
                     if secs[i][:4] == struct.pack("<I", CHS_MAGIC) and secs[i][14] == CHS2_LAYOUT
                     and struct.unpack_from("<I", secs[i], 28)[0] == zlib.crc32(secs[i][:28])
                     else "our magic, header torn (CRC fails)" if secs[i][:4] == struct.pack("<I", CHS_MAGIC)
                     else "no header, not blank"))
    if any(k == 2 for k, _, _ in kinds):
        return 3, lines + ["store-check: not valid for this firmware: another layout or model, "
                           "which it opens read only"]
    v2 = [k == 3 for k, _, _ in kinds]
    if any(v2):   # chs2_open: a CHS2 copy first; a v1 sector beside it is kept for a downgrade
        a = chs_newer(kinds, v2)
        r = chs2_scan(secs[a], model)
        lines.append("active: sector %d, CHS2, %d settings, %d key slots in use, %d channels, %d exts (%d inline), "
                     "%d entries skipped (bad tag or CRC), %d words free"
                     % (CHS_SECTORS[a], r["settings"], r["keys"], r["channels"], r["exts"], r["inline"], r["bad"],
                        r["free"]))
        n = r["kinds"]
        lines.append("log: %d channel, %d ext, %d key, %d settings, %d chan+ext 5-word, %d chan+ext 4-word entries"
                     % tuple(n[t] for t in (CHS2_CHAN, CHS2_EXT, CHS2_KEYE, CHS2_SET, CHS2_CHANX, CHS2_CHANI)))
        if kinds[1 - a][0] == 1:
            lines.append("sector %d: layout %d store kept for a downgrade" % (CHS_SECTORS[1 - a], kinds[1 - a][2]))
        elif not blank[1 - a]:
            lines.append("sector %d: not active and not blank: the firmware erases it later" % CHS_SECTORS[1 - a])
        return 0, lines + ["store-check: valid (CHS2)"]
    good = [k == 1 for k, _, _ in kinds]
    if not any(good):
        return 3, lines + ["store-check: not valid: %s" % ("both sectors blank, no store yet"
                           if all(blank) else "no sector with a good header")]
    a = chs_newer(kinds, good)
    ch, ex, bad, free, cx = chs_scan(secs[a], model, kinds[a][2])
    lines.append("active: sector %d, %d channels, %d exts, %d entries skipped (bad tag or CRC), "
                 "%d words free" % (CHS_SECTORS[a], ch, ex, bad, free))
    lines.append("layout %d, %d chan+ext entries" % (kinds[a][2], cx))
    if not blank[1 - a]:
        lines.append("sector %d: not active and not blank: the firmware erases it later"
                     % CHS_SECTORS[1 - a])
    return 0, lines + ["store-check: valid (layout %d)" % kinds[a][2]]


def decode_store_check(ctx, rec):
    got = read_file(ctx["dump"])
    if got is None or len(got) != len(CHS_SECTORS) * SECTOR:
        raise RunError("readback of sectors 12-13 missing or short")
    secs = [got[i * SECTOR:(i + 1) * SECTOR] for i in range(len(CHS_SECTORS))]
    for n, s in zip(CHS_SECTORS, secs):
        rec.add("sector %d: sha256 %s" % (n, hashlib.sha256(s).hexdigest()))
    code, lines = store_verdict(secs)
    for line in lines:
        rec.add(line)
    return code, lines


# settings-read (settings-check; fix-6-4: the live CHS2 store in sectors 12-13 first, settings_v3; this is the
# old copy in sectors 10-11, read only when 12-13 hold no CHS2 store): judged by the fork's own
# store code (misc/v_eprom/uhsdr_flash.c, the PMR171_BOARD part: pmr171_page_state,
# pmr171_valid_page, Flash_InitA, pmr171_next_free_slot, pmr171_find, pmr171_key_find) and
# keyslot.c's load. Read only. The sectors hold the key slots' masters: a slot prints only its
# number, empty or in use, and the integrity verdict. No key byte, net name, length, id, check word
# or hash of the sectors reaches the summary or the record, and the dump is deleted once read.
SET_SECTORS = (10, 11)
SET_LO = FLASH_BASE + SET_SECTORS[0] * SECTOR
SET_FW = 32                       # PMR171_FW_BYTES
SET_SLOT_FIRST = 2                # PMR171_SLOT_FIRST: flash words 0 and 1 hold the marks
SET_SLOTS = SECTOR // SET_FW      # PMR171_SLOTS
SET_MARK_RECV = struct.pack("<8I", 0x31373150, 0x726F7473, 0x76636572, 0x00000001,
                            0xCEC8CEAF, 0x8D908B8C, 0x899C9A8D, 0xFFFFFFFE)
SET_MARK_VALID = struct.pack("<8I", 0x31373150, 0x726F7473, 0x64696C61, 0x00000001,
                             0xCEC8CEAF, 0x8D908B8C, 0x9B96939E, 0xFFFFFFFE)
SET_VAR0 = 0xAA01                 # VAR_ADDR_START: id N is virtual address 0xAA01 + N
SET_ID_MAX = 0xFFFF - SET_VAR0    # the virtual address is 16 bits
SET_ERASED, SET_OTHER, SET_RECEIVE, SET_DONE, SET_VALID = range(5)   # pmr171_page_state_t
SET_STATES = ("blank", "not ours", "receiving a copy", "copied, its valid mark torn", "valid")
KEY_TAG, KEY_SLOTS, KEY_NET_MAX = 0x4B590000, 4, 12   # PMR171_KEY_TAG, PMR171_KEY_SLOTS, CRYPT_NET_MAX
DIAL_IDS = (("A", 183, 201, 219), ("B", 237, 255, 273))   # ui_configuration.h EEPROM_BAND0_MODE_x,
DIAL_BANDS = 17                   # _FREQ_HIGH_x, _FREQ_LOW_x; bands 0 to MAX_BANDS - 1 (uhsdr_board.h)
SET_DEMODS = ("USB", "LSB", "CW", "AM", "SAM", "FM", "DIGI")   # uhsdr_board.h DemodModes_t 0-6


def set_blank(sec, slot):
    return sec[slot * SET_FW:(slot + 1) * SET_FW] == b"\xff" * SET_FW


def set_words(sec, slot, n=8):
    return struct.unpack_from("<%dI" % n, sec, slot * SET_FW)


def set_page_state(sec):
    """pmr171_page_state: receiving only with the receive mark exact and flash word 1 blank,
    valid only with both marks exact."""
    if set_blank(sec, 0) and set_blank(sec, 1):
        return SET_ERASED
    if sec[:SET_FW] != SET_MARK_RECV:
        return SET_OTHER
    if set_blank(sec, 1):
        return SET_RECEIVE
    return SET_VALID if sec[SET_FW:2 * SET_FW] == SET_MARK_VALID else SET_DONE


def set_next_free(sec):
    """pmr171_next_free_slot: slots fill in order, so a binary search finds the first blank one."""
    lo, hi = SET_SLOT_FIRST, SET_SLOTS
    while lo < hi:
        mid = lo + (hi - lo) // 2
        if set_blank(sec, mid):
            hi = mid
        else:
            lo = mid + 1
    return lo


def set_find(sec, var_id, end):
    """pmr171_find: the last good copy below the first free slot; a torn slot never matches."""
    virt = SET_VAR0 + var_id
    for s in range(end - 1, SET_SLOT_FIRST - 1, -1):
        w0, w1 = set_words(sec, s, 2)
        if w0 >> 16 == virt and w1 == w0 ^ 0xFFFFFFFF:
            return w0 & 0xFFFF
    return None


def slot_check(w):
    """pmr171_key_check: FNV-1a over words 0 and 2-7, low byte first."""
    h = 0x811C9DC5
    for i, x in enumerate(w):
        if i != 1:
            for b in (0, 8, 16, 24):
                h = ((h ^ (x >> b & 0xFF)) * 0x01000193) & 0xFFFFFFFF
    return h


def slot_word(w, slot, part):
    return w[0] == KEY_TAG | slot << 8 | part and w[1] == slot_check(w)


def key_verdict(sec, slot, end):
    """pmr171_key_find then keyslot.c's load, as words only: the verdict and the slot's torn parts.
    Only these leave: never the record's bytes."""
    torn = sum(1 for s in range(SET_SLOT_FIRST, end) for w in [set_words(sec, s)]
               if w[0] in (KEY_TAG | slot << 8, KEY_TAG | slot << 8 | 1) and w[1] != slot_check(w))
    for s in range(end, SET_SLOT_FIRST, -1):
        w = set_words(sec, s - 1)
        if not slot_word(w, slot, 0):
            continue
        if w[2] & 0xFF == 0:
            return "empty (cleared)", torn
        if s < SET_SLOTS and slot_word(set_words(sec, s), slot, 1):
            net_len, off = w[2] >> 8 & 0xFF, (s - 1) * SET_FW + 8 + 4
            ok = (w[2] & 0xFF == 1 and net_len <= KEY_NET_MAX
                  and all(0x20 <= c <= 0x7E for c in sec[off:off + net_len]))
            return ("in use" if ok else "empty (a whole record keyslot refuses)"), torn
    return "empty (never set)", torn


def set_boot_action(states):
    """Flash_InitA: what the next start does to the pages, or None when it leaves them."""
    best = 0 if states[0] >= states[1] else 1
    sb, so = states[best], states[1 - best]
    b, o = SET_SECTORS[best], SET_SECTORS[1 - best]
    if sb < SET_RECEIVE or sb == so:
        return "the next start formats the store: every setting and key slot back to its default"
    if sb == SET_VALID:
        if so == SET_RECEIVE:
            return "the next start finishes the copy from sector %d into sector %d" % (b, o)
        return None if so == SET_ERASED else "the next start erases sector %d (not blank)" % o
    if sb == SET_DONE:
        return "the next start copies sector %d again into sector %d and marks that valid" % (b, o)
    return "the next start erases sector %d if needed and marks sector %d valid" % (o, b)


def store_dial_lines(find):
    """the --dials lines, from a finder: id -> the latest value or None."""
    lines = []
    lines.append("dials, per band: VFO, the stored 32-bit dial value, mode (digital mode); "
                 "- nothing stored, the firmware loads its default")
    bands = []
    for b in range(DIAL_BANDS):
        vfo = []
        for name, mode_id, hi_id, lo_id in DIAL_IDS:
            m, hi, lo = (find(x + b) for x in (mode_id, hi_id, lo_id))
            dial = "-" if hi is None or lo is None else "%d" % (hi << 16 | lo)
            mode = "-" if m is None else "%s (%d)" % (
                SET_DEMODS[m >> 8] if m >> 8 < len(SET_DEMODS) else "mode %d" % (m >> 8), m & 0xFF)
            vfo.append("%s %s %s" % (name, dial, mode))
        bands.append("band %d: %s" % (b, ", ".join(vfo)))
    lines += ["; ".join(bands[k:k + 2]) for k in range(0, len(bands), 2)]
    return lines


def settings_verdict(secs, ids=(), dials=False):
    """(code, lines) for sectors 10 and 11's bytes: 0 a valid page, 3 none."""
    states = [set_page_state(s) for s in secs]
    lines = ["; ".join("sector %d: %s" % (n, SET_STATES[st]) for n, st in zip(SET_SECTORS, states))]
    act = set_boot_action(states)
    if act:
        lines.append(act)
    live = 0 if states[0] == SET_VALID else 1 if states[1] == SET_VALID else None
    if live is None:
        return 3, lines + ["settings-read: not valid: no valid page, so every setting read and key "
                           "slot read fails until the next start"]
    sec = secs[live]
    end = set_next_free(sec)
    used = [set_words(sec, s, 2) for s in range(SET_SLOT_FIRST, end)]
    nvar = sum(1 for w0, w1 in used if w0 >> 16 >= SET_VAR0 and w1 == w0 ^ 0xFFFFFFFF)
    nkey = sum(1 for s in range(SET_SLOT_FIRST, end) for w in [set_words(sec, s)]
               if w[0] >> 16 == KEY_TAG >> 16 and w[1] == slot_check(w))
    lines.append("live: sector %d, %d of %d slots used: %d values, %d key words, %d skipped "
                 "(torn or not ours)" % (SET_SECTORS[live], end - SET_SLOT_FIRST,
                                         SET_SLOTS - SET_SLOT_FIRST, nvar, nkey, len(used) - nvar - nkey))
    for i in ids:
        v = set_find(sec, i, end)
        lines.append("id %d: %s" % (i, "nothing stored (the firmware loads its default)" if v is None
                                    else "%d (0x%04x)" % (v, v)))
    if dials:
        lines += store_dial_lines(lambda i: set_find(sec, i, end))
    keys = []
    for k in range(KEY_SLOTS):
        v, torn = key_verdict(sec, k, end)
        keys.append("%d %s%s" % (k + 1, v, " (%d torn parts skipped)" % torn if torn else ""))
    lines.append("key slots (1-4, as the Keys screen names them): " + ", ".join(keys))
    return 0, lines + ["settings-read: valid, live sector %d" % SET_SECTORS[live]]


H_NONE, H_NOHDR, H_OTHER, H_V1, H_V2, H_DAMAGED = range(6)   # chs2.c header_kind's results
H_NAMES = ("no store", "our magic, header torn (CRC fails)", "another layout or model", "CHS1",
           "CHS2", "CHS2 header good, base doesn't check")
CHS_T_V1CHANX = 3   # chs2.c T_V1_CHANX


def chs2_has_entry(sec, model=CHS_MODEL):
    """chs2.c has_entry: an entry of ours (CHS2 or CHS1 sizes) that checks, anywhere past word 0."""
    rec, words = CHS_MODELS[model][1], len(sec) // CHS_FW
    room = rec + CHS_INLINE <= CHS_MAX_REC
    for w in range(1, words):
        e = sec[w * CHS_FW:(w + 1) * CHS_FW]
        if e[0] != CHS_TAG:
            continue
        for v1 in (False, True):
            t = e[1]
            both = t == CHS_T_V1CHANX if v1 else t == CHS2_CHANX or (t == CHS2_CHANI and room)
            if not both and not (CHS2_CHAN <= t <= (CHS2_EXT if v1 else CHS2_SET)) and (v1 or t not in (CHS2_GAP, CHS2_GEN)):
                continue
            n = 4 if t == CHS2_CHAN or (v1 and t == CHS_T_V1CHANX) else 1 if v1 else \
                (8 + rec + (CHS_INLINE if t == CHS2_CHANI else CHS_EXT) + CHS_FW - 1) // CHS_FW \
                if t in (CHS2_CHANI, CHS2_CHANX) else 2 if t == CHS2_KEYE else 1
            if w + n <= words:
                k = n * CHS_FW - 4
                f = sec[w * CHS_FW:(w + n) * CHS_FW]
                if struct.unpack_from("<I", f, k)[0] == zlib.crc32(f[:k]):
                    return True
    return False


def chs2_gen_word(sec):
    """chs2.c gen_word: the generation the copy's own log word gives, whatever became of its header; None without one."""
    for w in range(1, len(sec) // CHS_FW):
        e = sec[w * CHS_FW:(w + 1) * CHS_FW]
        if e[0] == CHS_TAG and e[1] == CHS2_GEN and struct.unpack_from("<I", e, CHS_FW - 4)[0] == zlib.crc32(e[:CHS_FW - 4]):
            return struct.unpack_from("<I", e, 4)[0]
    return None


def chs2_kind(sec, model=CHS_MODEL):
    """chs2.c header_kind: (kind, generation)."""
    def none():
        return (H_NOHDR if chs2_has_entry(sec, model) else H_NONE), 0
    if sec[:4] != struct.pack("<I", CHS_MAGIC):
        return (H_NONE, 0) if sec[:CHS_FW] == b"\xff" * CHS_FW else none()
    if struct.unpack_from("<I", sec, 28)[0] != zlib.crc32(sec[:28]):
        return none()
    k, g, _ = chs_header(sec, model)
    gen = struct.unpack_from("<I", sec, 4)[0]
    if k == 1:
        return H_V1, gen
    if k == 3:
        return H_V2, gen
    if k == 2:
        return H_OTHER, gen
    return H_DAMAGED, gen   # chs_header 0 with a good CRC: a CHS2 header over a base that doesn't check


def settings_v3(secs, ids=(), dials=False, model=CHS_MODEL):
    """settings-read for sectors 12 and 13's bytes: None when they hold no CHS2 store (the settings
    are then the old copy in sectors 10-11), else (code, lines) as chs2_open picks and the glue shows:
    STORE DAMAGED (no values), SAVE LOST (the older values), CH STORE READ ONLY."""
    kg = [chs2_kind(s, model) for s in secs]
    k = [x[0] for x in kg]
    lines = ["; ".join("sector %d: %s" % (n, H_NAMES[x] + (", generation %d" % g if x in (H_V1, H_V2, H_DAMAGED) else ""))
                       for n, (x, g) in zip(CHS_SECTORS, kg))]
    for i in (0, 1):   # chs2_open: a copy with no good header beside our good one is the older one when its generation word says so
        g = chs2_gen_word(secs[i]) if k[i] == H_NOHDR and k[1 - i] == H_V2 else None
        if g is not None and not 0 < ((g - kg[1 - i][1]) & 0xFFFFFFFF) < 0x80000000:
            k[i] = H_NONE
            lines.append("sector %d: passed over, an older copy (generation %d), its header gone" % (CHS_SECTORS[i], g))
        elif k[i] == H_NOHDR and k[1 - i] == H_V2 and g is None:
            lines.append("sector %d: no generation word: the firmware compares the two copies there, not done here, and may "
                         "pass it over" % CHS_SECTORS[i])
    damaged = H_NOHDR in k
    for i in (0, 1):
        if k[i] == H_DAMAGED:
            if k[1 - i] == H_V2 and 0 < ((kg[1 - i][1] - kg[i][1]) & 0xFFFFFFFF) < 0x80000000:
                k[i] = H_NONE   # an older damaged copy beside a good newer one: an old copy
            else:
                damaged = True
    if damaged:
        return 3, lines + ["STORE DAMAGED, TX OFF: no copy is read (a damaged newest copy; the firmware "
                           "reads no setting until the user picks Reset store)",
                           "settings-read: not valid: store damaged, no value to show"]
    if H_V2 not in k:
        if H_OTHER in k:
            return 3, lines + ["STORE READ ONLY, TX OFF: another layout, no CHS2 copy, so no settings load",
                               "settings-read: not valid: store read only, no value to show"]
        return None
    a = chs_newer([(0, g) for _, g in kg], [x == H_V2 for x in k])
    r = chs2_scan(secs[a], model)
    if H_OTHER in k:
        lines.append("CH STORE READ ONLY: another layout beside the CHS2 copy; saves are refused")
    if r["lost"]:
        lines.append("SAVE LOST: OLDER VALUE USED (%d save%s in the log failed its check; the values "
                     "below are the older ones)" % (r["lost"], "" if r["lost"] == 1 else "s"))
    lines.append("live: sector %d, CHS2 copy, generation %d (the newest good copy), %d settings stored, "
                 "%d key slots in use, %d log entries skipped" % (CHS_SECTORS[a], kg[a][1], r["settings"], r["keys"], r["bad"]))
    for i in ids:
        v = r["vals"].get(i)
        lines.append("id %d: %s" % (i, "nothing stored (the firmware loads its default)" if v is None
                                    else "%d (0x%04x)" % (v, v)))
    if dials:
        lines += store_dial_lines(r["vals"].get)
    lines.append("key slots (1-4, as the Keys screen names them): " + ", ".join(
        "%d %s" % (j + 1, "in use" if j in r["keyset"] else "empty") for j in range(KEY_SLOTS)))
    return 0, lines + ["settings-read: valid, live sector %d (CHS2 store, generation %d)" % (CHS_SECTORS[a], kg[a][1])]


def decode_settings(ctx, rec):
    try:
        got = read_file(ctx["dump"])
    finally:
        try:
            os.remove(ctx["dump"])      # it holds the key slots' masters
        except OSError:
            pass
    if got is None or len(got) != (len(SET_SECTORS) + len(CHS_SECTORS)) * SECTOR:
        raise RunError("readback of sectors 10-13 missing or short")
    sec = [got[i * SECTOR:(i + 1) * SECTOR] for i in range(len(SET_SECTORS) + len(CHS_SECTORS))]
    v3 = settings_v3(sec[2:], ctx["ids"], ctx["dials"])
    if v3 is not None:
        code, lines = v3
    else:
        code, lines = settings_verdict(sec[:2], ctx["ids"], ctx["dials"])
        lines.insert(0, "sectors 12-13 hold no CHS2 store: reading sectors 10-11, the old copy (a firmware "
                        "with the CHS2 store keeps its live settings in sectors 12-13)")
    del got
    for line in lines:
        rec.add(line)
    return code, lines


def decode_store(ctx, rec):
    """Sectors 10-15 against the backup: per sector match or differs; hashes in the record."""
    got = read_file(ctx["dump"])
    want = ctx["backup"][STORE_LO - FLASH_BASE:STORE_HI - FLASH_BASE]
    if got is None or len(got) != len(want):
        raise RunError("readback of sectors 10-15 missing or short")
    s, bad = [], []
    for i in range(len(want) // SECTOR):
        n = STORE_LO // SECTOR - FLASH_BASE // SECTOR + i
        g = hashlib.sha256(got[i * SECTOR:(i + 1) * SECTOR]).hexdigest()
        w = hashlib.sha256(want[i * SECTOR:(i + 1) * SECTOR]).hexdigest()
        rec.add("sector %d: device %s backup %s %s" % (n, g, w, "ok" if g == w else "DIFFERS"))
        s.append("sector %d: %s" % (n, "match" if g == w else "differs"))
        if g != w and n == 14:
            cp = newest_copy(ctx["store_dir"])
            if cp and cp[1] == got[i * SECTOR:(i + 1) * SECTOR]:
                s[-1] = "sector 14: differs from the backup, matches the saved copy %s" % cp[0]
                rec.add("sector 14 matches saved copy %s" % cp[0])
                continue
        if g != w:
            bad.append(str(n))
    if bad:
        return 3, s + ["verify-store: sectors %s differ from the backup: stop the flash"
                       % ", ".join(bad)]
    return 0, s + ["verify-store: sectors 10-15 match the backup"]


def reg_value(out, name):
    """The last value openocd printed for a register, as in "pc (/32): 0x24070002"."""
    vals = re.findall(r"^\s*%s \(/\d+\): (0x[0-9a-fA-F]+)" % name, out, re.M)
    return int(vals[-1], 16) if vals else None


def reset_pass(row, cmds, rec, title, left):
    check_ops(row, cmds)
    rc, out = openocd(cmds, 120, rec, "%s %s" % (row, title))
    if rc != 0:
        raise RunError("openocd failed in %s: %s; the core may be left %s: run probe, and "
                       "power-cycle the radio if the stock isn't running"
                       % (title, first_error(out), left))
    return out


def hexes(ws):
    return " ".join("%08x" % w for w in ws)


def mark_line(before):
    return ("0x%08x (the fault path's mark word) before the test: 0x%08x, %s"
            % (DTCM_REC + 12, before, "the mark WDG1, now overwritten" if before == WDG_MARK
               else "no mark"))


def run_dtcm(rec):
    out = reset_pass("dtcm-reset", dtcm_cmds(), rec, "pass 1", "halted")
    reads = parse_reads(out)
    vec, got, want = words_at(reads, APP_VECTOR, 1), words_at(reads, DTCM_REC, 4), list(DTCM_VALS)
    pre = words_at(reads, DTCM_REC + 12, 1)
    if vec is None or got is None or pre is None:
        raise RunError("dtcm-reset pass 1 reads missing in openocd output")
    s = ["pass 1: 0x%08x after a reset and 3 s of the stock: %s (wrote %s)"
         % (DTCM_REC, hexes(got), hexes(want)), mark_line(pre[0])]
    if got == want:
        rec.add(*s)
        return 0, s + ["dtcm-reset: DTCM kept over a reset; stock running"]
    v = vec[0]
    if not (v & 1 and APP_LO <= v - 1 < IMG_HI):
        s.append("the app's reset vector 0x%08x isn't a Thumb address in sectors 1-11: "
                 "pass 2 not run" % v)
        rec.add(*s)
        return 3, s + ["dtcm-reset: DTCM not kept by the time the stock ran; stock running"]
    bp = v - 1
    out = reset_pass("dtcm-reset", dtcm_cmds(bp), rec, "pass 2",
                     "halted, with a breakpoint at 0x%08x" % bp)
    reads2 = parse_reads(out)
    got2, pc = words_at(reads2, DTCM_REC, 4), reg_value(out, "pc")
    pre2 = words_at(reads2, DTCM_REC + 12, 1)
    if got2 is None or pc is None or pre2 is None:
        raise RunError("dtcm-reset pass 2 reads missing in openocd output")
    s += ["pass 2, breakpoint at the app's reset vector 0x%08x: pc 0x%08x, %s"
          % (bp, pc, hexes(got2))]
    rec.add(*s)
    if pc != bp:
        return 3, s + ["dtcm-reset: the core didn't stop at the app's reset vector; "
                       "not settled; stock running"]
    if got2 == want:
        return 0, s + ["dtcm-reset: kept up to the app's entry (the stock app changes it, "
                       "not the reset or the bootloader); stock running"]
    return 3, s + ["dtcm-reset: changed before the app's entry (by the reset or the "
                   "bootloader); stock running"]


def run_iwdg(rec):
    s = []
    for n, kr in ((1, False), (2, True)):
        out = reset_pass("iwdg-reset", iwdg_cmds(kr), rec, "pass %d" % n, "halted")
        rsr = words_at(parse_reads(out), RCC_RSR, 1)
        if rsr is None:
            raise RunError("iwdg-reset pass %d: RCC_RSR read missing in openocd output" % n)
        r = rsr[0]
        s.append("pass %d (%s): RCC_RSR 0x%08x, SFTRSTF %d, IWDG1RSTF %d"
                 % (n, "IWDG started" if kr else "IWDG not started", r,
                    (r >> 24) & 1, (r >> 26) & 1))
        if kr:
            csr = [words_at(parse_reads(out), RCC_CSR, 1, i) for i in (0, 1)]
            if None in csr:
                raise RunError("iwdg-reset pass 2: RCC_CSR reads missing in openocd output")
            s[-1] += ("; RCC_CSR 0x%08x after the start (LSIRDY %d), 0x%08x after the reset "
                      "(LSIRDY %d)" % (csr[0][0], csr[0][0] >> 1 & 1, csr[1][0], csr[1][0] >> 1 & 1))
        rec.add(s[-1])
        if r & IWDG1RSTF:
            if not kr:
                return 3, s + ["iwdg-reset: IWDG1RSTF set with the IWDG not started: "
                               "stopped before pass 2"]
            return 3, s + ["iwdg-reset: a system reset doesn't stop the IWDG; if the radio "
                           "keeps restarting, power-cycle it"]
        if not r & SFTRSTF:
            return 3, s + ["iwdg-reset: no software reset recorded in pass %d: stopped" % n]
    return 0, s + ["iwdg-reset: a system reset stops the IWDG; stock running"]


def run_fault(rec):
    out = reset_pass("fault-ignore", FAULT_CMDS, rec, "pass 1", "halted with FAULTMASK set")
    reads = parse_reads(out)
    c0, c1 = words_at(reads, CFSR, 1, 0), words_at(reads, CFSR, 1, 1)
    bfar, pc = words_at(reads, BFAR, 1), reg_value(out, "pc")
    if None in (c0, c1, bfar, pc):
        raise RunError("fault-ignore reads missing in openocd output")
    s = ["pc after the step 0x%08x (want 0x%08x); CFSR 0x%08x before, 0x%08x after; "
         "BFAR 0x%08x" % (pc, TEST_CODE + 2, c0[0], c1[0], bfar[0])]
    rec.add(*s)
    if pc != TEST_CODE + 2:
        return 3, s + ["fault-ignore: the load wasn't ignored (%s): a fault at priority -1 "
                       "would hang the radio at boot; core reset, stock running"
                       % ("lockup" if pc == LOCKUP_PC else "pc elsewhere")]
    rec_bits = c1[0] & ~c0[0] & 0xFF00
    return 0, s + ["fault-ignore: BFHFNMIGN ignores it; %s; core reset, stock running"
                   % ("CFSR records it" if rec_bits else "CFSR doesn't record it: SR2's "
                      "flag decides alone")]


def sf_words(w):
    """Words [4]-[6] of the fault record, decoded as pmr171_fault.c reads them."""
    mark = {STORE_MARK: "the store's mark", 0: "0", 0x5354524C: "the late mark"}.get(w[4], "0x%08x" % w[4])
    ok = w[0] == FAULT_MAGIC and w[5] == ~w[6] & 0xFFFFFFFF and w[5] <= 99
    return "[4] %s, [5]-[6] %08x %08x (%s)" % (mark, w[5], w[6], "store faults %d" % w[5] if ok
                                               else "no store count: store_get reads 0")


def run_store_fault(rec, cmds, ctx):
    check_ops("store-fault", cmds)
    stop, entry, name = ctx["stop"], ctx["entry"], ctx["sf_sym"]
    rc, out = openocd(cmds, 120, rec, "store-fault")
    if rc != 0:
        raise RunError("openocd failed: %s; the core may be left halted, or running with a "
                       "breakpoint set: run probe, and power-cycle the radio if it isn't running"
                       % first_error(out))
    reads = parse_reads(out)
    pcs = [int(v, 16) for v in re.findall(r"^\s*pc \(/\d+\): (0x[0-9a-fA-F]+)", out, re.M)]
    w = [words_at(reads, DTCM_REC, 8, i) for i in (0, 1, 2)]
    rsr = words_at(reads, RCC_RSR, 1)
    if len(pcs) < 3 or None in w or rsr is None:
        raise RunError("store-fault reads missing in openocd output")
    s = ["stop at %s 0x%08x: pc 0x%08x; 0x%08x-1f: %s" % (name, stop, pcs[0], DTCM_REC, hexes(w[0])),
         "mark set: %s" % sf_words(w[1]),
         "after the restart, stop at the app's reset vector 0x%08x: pc 0x%08x; %s; RCC_RSR 0x%08x"
         % (entry, pcs[2], hexes(w[2]), rsr[0]), "words at the app's entry: " + sf_words(w[2])]
    rec.add(*s)
    if pcs[0] != stop:
        return 3, s + ["store-fault: the core didn't stop at %s: the fault was forced elsewhere; "
                       "not settled" % name]
    if pcs[2] != entry:
        return 3, s + ["store-fault: the core didn't stop at the app's reset vector after the "
                       "restart: the words are as the boot left them; not settled"]
    kept = w[2][5] == w[1][5] + 1 and w[2][6] == ~w[2][5] & 0xFFFFFFFF and w[2][0] == FAULT_MAGIC
    return 0, s + ["store-fault: %s; run diag for the count the boot reads"
                   % ("[5]-[6] kept over the restart and the bootloader, the store fault counted"
                      if kept else "[5]-[6] not as the fault path left them: changed by the "
                      "restart or the bootloader, or the fault not counted")]


def elf_symbols(path):
    """{name: (value, size, type)} from a 32-bit ARM ELF's symbol table ({} with none)."""
    import struct
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError as e:
        raise Refused("can't read %s: %s" % (path, e.strerror))
    if (data[:4] != b"\x7fELF" or len(data) < 52 or data[4] != 1 or data[5] != 1
            or struct.unpack_from("<H", data, 18)[0] != 40):
        raise Refused("%s is not a 32-bit little-endian ARM ELF" % path)
    shoff = struct.unpack_from("<I", data, 32)[0]
    shentsize, shnum = struct.unpack_from("<HH", data, 46)
    secs = []
    for i in range(shnum if shoff else 0):
        if shoff + (i + 1) * shentsize > len(data):
            raise Refused("%s: section table out of the file" % path)
        secs.append(struct.unpack_from("<10I", data, shoff + i * shentsize))
    syms = {}
    for sh in secs:
        if sh[1] != 2 or sh[6] >= len(secs):            # SHT_SYMTAB, its string table
            continue
        st = secs[sh[6]]
        strs = data[st[4]:st[4] + st[5]]
        for o in range(sh[4], sh[4] + sh[5] - 15, 16):
            name, value, size, info = struct.unpack_from("<IIIB", data, o)
            end = strs.find(b"\0", name)
            nm = strs[name:end if end >= 0 else None].decode("ascii", "replace")
            if nm:
                syms[nm] = (value, size, info & 0xF)
    return syms


def pc_place(pc, ctx):
    """The PC's function, from the symbols, and its line, from addr2line if installed."""
    if not ctx.get("syms"):
        return "pc 0x%08x (no ELF: no function or line)" % pc
    fn = [n for n, (v, sz, t) in ctx["syms"].items()
          if t == 2 and (v & ~1) <= pc < (v & ~1) + max(sz, 1)]
    where = fn[0] if fn else "no function"
    tool = shutil.which("arm-none-eabi-addr2line")
    line = "line: addr2line not found"
    if tool:
        try:
            p = subprocess.run([tool, "-e", ctx["elf"], "0x%08x" % pc], capture_output=True,
                               text=True, stdin=subprocess.DEVNULL, timeout=20)
            out = p.stdout.strip().splitlines()
            line = out[0].split("mchf-eclipse/")[-1] if out else "line: none"
        except (OSError, subprocess.TimeoutExpired):
            line = "line: addr2line failed"
    return "pc 0x%08x in %s, %s" % (pc, where, line)


def run_core(rec, cmds, ctx):
    out = reset_pass("core-state", cmds, rec, "pass 1", "halted")
    reads = parse_reads(out)
    regs = {r: reg_value(out, r) for r in CORE_REGS}
    one = {a: words_at(reads, a, 1) for a in (ICSR, VTOR, RCC_CR, RCC_APB1LENR, RCC_D2CCIP1R)}
    st, spi = words_at(reads, SYSTICK, 3), words_at(reads, SPI2_BASE, 6)
    hb = words_at(reads, HB_ADDR, HB_WORDS)
    tick = words_at(reads, ctx["tick"], 1) if ctx.get("tick") is not None else None
    if (None in regs.values() or None in one.values() or None in (st, spi, hb)
            or (ctx.get("tick") is not None and tick is None)):
        raise RunError("core-state reads missing in openocd output")
    icsr, cr, d2 = one[ICSR], one[RCC_CR][0], one[RCC_D2CCIP1R][0]
    sel = d2 >> 12 & 7
    s = ["uwTick %s" % ("%d ms" % tick[0] if tick else
                        "skipped (%s)" % ("no ELF" if not ctx.get("syms") else "not in the ELF")),
         "SysTick CTRL 0x%08x LOAD 0x%08x VAL 0x%08x (%s)"
         % (st[0], st[1], st[2], "counting" if st[0] & 1 else "off"),
         "ICSR 0x%08x (%s), VTOR 0x%08x"
         % (icsr[0], "exception %d" % (icsr[0] & 0x1FF) if icsr[0] & 0x1FF else "thread mode",
            one[VTOR][0]),
         "SPI2 CR1 0x%08x CR2 0x%08x CFG1 0x%08x CFG2 0x%08x IER 0x%08x SR 0x%08x" % tuple(spi),
         "SPI2: SPE %d, MASTER %d, SSM %d, SSI %d; SR %s"
         % (spi[0] & 1, spi[3] >> 22 & 1, spi[3] >> 26 & 1, spi[0] >> 12 & 1, sr_text(spi[5])),
         "RCC_CR 0x%08x: HSI %s /%d, HSE %s, PLL1 %s, PLL2 %s, PLL3 %s"
         % (cr, "ready" if cr >> 2 & 1 else "off", 1 << (cr >> 3 & 3),
            *("ready" if cr >> b & 1 else "off" for b in (17, 25, 27, 29))),
         "RCC_APB1LENR 0x%08x (SPI2EN %d), RCC_D2CCIP1R 0x%08x (SPI123SEL %d %s)"
         % (one[RCC_APB1LENR][0], one[RCC_APB1LENR][0] >> 14 & 1, d2, sel,
            SPI123SEL.get(sel, "reserved")),
         ("heartbeat: magic ok, %s, loops %d, tick %d ms" % (stage_text(hb[1]), hb[2], hb[3])
          if hb[0] == HB_MAGIC else "heartbeat: no magic (0x%08x)" % hb[0]),
         "halted: pc 0x%08x lr 0x%08x xPSR 0x%08x primask %d"
         % (regs["pc"], regs["lr"], regs["xPSR"], regs["primask"]),
         pc_place(regs["pc"], ctx),
         "core-state: read, core resumed"]
    rec.add(*s)
    return 0, s


def run_reset_run(rec):
    """`reset run` and nothing else: the core restarts from flash as at power-on."""
    reset_pass("reset-run", RESET_RUN_CMDS, rec, "pass 1", "reset")
    return 0, ["reset-run: reset run sent; the radio restarts"]


RESET_RUNS = {"dtcm-reset": run_dtcm, "iwdg-reset": run_iwdg, "fault-ignore": run_fault, "reset-run": run_reset_run}


def write_before(row, rec):
    """The read session before the write: the heartbeat, fault record and DTCM words, saved in
    the run's record, and RCC_RSR. For a restore its failure only adds a line; flash-boot-test
    then writes nothing (run_write). Returns the lines, whether the fault path's watchdog mark
    is set, whether IWDG1RSTF is set (None: not read), and the session's error (None: ok)."""
    check_ops("write-reads", WRITE_READS)
    try:
        rc, out = openocd(WRITE_READS, 60, rec, "reads before the write")
        err = first_error(out)
    except RunError as e:
        rc, out, err = "failed", getattr(e, "out", ""), str(e)
    reads = parse_reads(out)
    hb, dt = words_at(reads, HB_ADDR, HB_WORDS), words_at(reads, DTCM_REC, 4)
    rsr = words_at(reads, RCC_RSR, 1)
    go = "nothing written" if row == "flash-boot-test" else "going on to the write"
    s = (["the read session before the write failed (%s); %s" % (err, go)]
         if rc != 0 else [])
    if hb is None or dt is None:
        s.append("heartbeat and DTCM reads before the write missing in openocd output")
    else:
        s += ["before the write: heartbeat and fault record 0x%08x: %s" % (HB_ADDR, hexes(hb)),
              "before the write: DTCM 0x%08x: %s" % (DTCM_REC, hexes(dt))]
    mark = dt is not None and dt[3] == WDG_MARK
    if mark:
        s.append("watchdog mark WDG1 set: a fault started the IWDG; refreshed before each "
                 "program step")
    wdg = None if rsr is None else bool(rsr[0] & IWDG1RSTF)
    if rsr is None:
        s.append("RCC_RSR not read: whether the IWDG reset the radio since power-on is "
                 "unknown; %s" % ("nothing written" if row == "flash-boot-test" else "going on"))
    elif not wdg:
        s.append("RCC_RSR 0x%08x: IWDG1RSTF clear" % rsr[0])
    rec.add(*s)
    return s, mark, wdg, (err or "failed") if rc != 0 else None


POWER_CYCLE = ("power the radio off and on now: the IWDG a fault started keeps running, "
               "and the image now in flash may not refresh it")


def again(row):
    return (_BOOT_AGAIN["cmd"] if row == "flash-boot-test" else
            _STORE_RESTORE["cmd"] if row == "restore-store" else
            _APP_RESTORE["cmd"] if row == "restore-app" else row + " --write")


def app_in_9(backup):
    """The backup's app ends in sector 9: sectors 10-11 are blank, so nothing of it goes there."""
    return not backup[APP_HI - FLASH_BASE:IMG_HI - FLASH_BASE].strip(b"\xff")


def restores(chunks, backup=None):
    """The restores for the sectors these parts reach, in the plan's order: the stores first. Parts that end in sector 9
    left 10-11 alone, and so does their restore when the backup has nothing there."""
    secs = sorted({x for addr, data, _, _ in chunks for x in sectors(addr, len(data))})
    # layout-11: restore-app covers 1-11 and restore-store 10-13, so 10 and 11 beside 12 or 13 need no restore-app of their own
    store = any(x >= 12 for x in secs)
    app = any(x <= (9 if store else 11) for x in secs)
    keep = backup is not None and app_in_9(backup) and not any(x in (10, 11) for a, d, _, _ in chunks
                                                              if a < APP_HI for x in sectors(a, len(d)))
    keep = keep and (store or not any(x in (10, 11) for x in secs))
    return secs, ([_STORE_RESTORE["cmd"]] if store else []) + (["restore-app %s--write" % ("--keep-10-11 " if keep else "")] if app else [])


def todo(row, chunks, backup=None):
    """The restores to name after a failure: restore-all and restore-app redo themselves."""
    secs, t = restores(chunks, backup)
    return secs, ([again(row)] if row in ("restore-all", "restore-app") else t)


def landed(ctx, out):
    """Each chunk's "wrote N bytes from file F" line, N its size: the failures, by sectors."""
    got = {}
    for m in re.finditer(r"^wrote ([0-9]+) bytes from file (.+?)(?: in [0-9.]+s.*)?$", out, re.M):
        got.setdefault(m.group(2), []).append(int(m.group(1)))
    bad = []
    for addr, data, path, _ in ctx["chunks"]:
        n = got.get(path, [None]).pop(0) if got.get(path) else None
        # openocd counts the last 32-byte flash word whole: that size, or the exact one
        if n not in (len(data), -(-len(data) // 32) * 32):
            bad.append("sectors %s (0x%08x +0x%x): %s"
                       % (",".join(map(str, sectors(addr, len(data)))), addr, len(data),
                          "no \"wrote\" line" if n is None else "openocd wrote %d bytes" % n))
    return bad


def next_after_failure(row, ctx, out):
    """What a failed write session may have started. openocd prints "wrote N bytes" (after
    "auto erase enabled") only once a part is written; nothing in its output marks when the
    erase begins, so with none confirmed any of the row's
    parts may be half-erased; after n, the parts up to the next one (openocd stops at the
    first failure). The restores in the plan's order: the stores first."""
    n = len(re.findall(r"^wrote [0-9]+ bytes from file", out, re.M))
    chunks = ctx["chunks"] if n == 0 else ctx["chunks"][:n + 1]
    secs, todo_ = todo(row, chunks, ctx.get("backup"))
    what = ("no write confirmed; an erase of sectors %s may have begun" if n == 0
            else "an erase or write of sectors %s began")
    return ((what + ": the core may be left halted with a part-written image; run %s")
            % (",".join(map(str, secs)), " then ".join(todo_)))


def run_write(row, cmds, ctx, rec):
    check_ops(row, cmds)
    s, mark, wdg, failed = write_before(row, rec)
    tail = [POWER_CYCLE] if mark else []
    if row == "flash-boot-test" and (failed or wdg is None):
        why = ("the read session before the write failed (%s)" % failed if failed
               else "RCC_RSR not read, so a watchdog reset since power-on can't be ruled out")
        rec.add("stopped before the write: nothing written")
        return 3, s + ["%s: %s: nothing written; check the link with probe, then run %s again"
                       % (row, why, again(row))]
    if wdg:
        rec.add("IWDG1RSTF set: nothing written")
        return 3, s + ["%s: RCC_RSR shows a watchdog reset (IWDG1RSTF) since power-on: nothing "
                       "written; power the radio off and on, then run %s again"
                       % (row, again(row))]
    try:
        rc, out = openocd(cmds, 600, rec, row)
        err = first_error(out)
    except RunError as e:
        if not hasattr(e, "out"):
            raise
        rc, out, err = "timeout", e.out, str(e)
    if rc != 0:
        return 3, s + ["%s: openocd failed: %s" % (row, err),
                       next_after_failure(row, ctx, out)] + tail
    bad = landed(ctx, out)
    if bad:
        rec.add("write did not land: " + "; ".join(bad))
        return 3, s + ["%s: write did not land: %s" % (row, b) for b in bad] + [
            "%s: the flash may hold old or erased data; check the bank setup (DUAL_BANK), "
            "then run %s" % (row, " then ".join(todo(row, ctx["chunks"], ctx.get("backup"))[1]))] + tail
    for addr, data, _, rb in ctx["chunks"]:
        got = read_file(rb)
        ok = got == data
        s.append("0x%08x +0x%x (sectors %s): %s" % (addr, len(data),
                                                    ",".join(map(str, sectors(addr, len(data)))),
                                                    "read back ok" if ok else "READBACK DIFFERS"))
        if not ok:
            return 3, s + ["%s: readback differs; run %s"
                           % (row, " then ".join(todo(row, ctx["chunks"], ctx.get("backup"))[1]))] + tail
    rec.add(*s[-len(ctx["chunks"]):])
    what = {"restore-app": "stock app restored", "restore-store": _STORE_RESTORE["what"],
            "restore-all": "stock stores (sectors 10-13) then app (sectors 1-9) restored in "
                           "one halted session"}.get(row, "stores (sectors 10-13) from %s, then the image, "
                           "written in one halted session" % ctx["stores"] if ctx.get("stores") else "image written" if len(ctx["chunks"]) > 1 else "boot-test image written")
    return 0, s + ["%s: %s and verified; core reset and running" % (row, what)] + tail


def rom_sp_line(sp, rv):
    ok = ROM_SP_LO <= sp < ROM_SP_HI
    return ok, ("ROM 0x%08x: stack pointer 0x%08x, reset vector 0x%08x: %s" % (
        ROM_ENTRY, sp, rv, "SP in 0x24000000-0x24100000, so the stock bootloader jumps to the "
        "ROM on the mark" if ok else "SP outside 0x24000000-0x24100000, so the stock "
        "bootloader skips the jump (the fallback: our app jumps to the ROM itself)"))


def pa9_text(moder, idr, odr, afrh):
    """PA9's fields, and whether the chip drives it high (it may key VHF/UHF TX)."""
    mode, af, i, o = MODES[moder >> 18 & 3], afrh >> 4 & 0xF, idr >> 9 & 1, odr >> 9 & 1
    high = (mode == "out" and o == 1) or (mode == "af" and i == 1)
    what = ("driven high (%s): may key VHF/UHF TX" % ("output, ODR 1" if mode == "out"
                                                      else "af%d" % af) if high
            else "driven low" if mode in ("out", "af")
            else "not driven (%s), level %d" % (mode, i))
    return high, ("PA9: mode %s, af%d%s, odr %d, idr %d: %s (GPIOA MODER 0x%08x, IDR 0x%08x, "
                  "ODR 0x%08x, AFRH 0x%08x%s)"
                  % (mode, af, " USART1_TX" if af == 7 else "", o, i, what, moder, idr, odr,
                     afrh, "; all 0: GPIOA's clock may be off" if moder == 0 else ""))


def pa9_words(reads, nth=0):
    ws = [words_at(reads, GPIOA + o, 1, nth) for o, _ in PA9_REGS]
    return None if None in ws else [w[0] for w in ws]


def mark_text(v):
    return "missing" if v is None else "0x%08x" % v[0]


def decode_rom_check(reads, rec):
    rom, mark, pa9 = words_at(reads, ROM_ENTRY, 2), words_at(reads, ROM_MARK, 1), pa9_words(reads)
    if rom is None or mark is None or pa9 is None:
        raise RunError("rom-check reads missing in openocd output")
    ok, line = rom_sp_line(*rom)
    s = [line, "mark 0x%08x: 0x%08x%s" % (ROM_MARK, mark[0], ", 0x99: the next reset goes to "
                                          "the ROM" if mark[0] == ROM_GO else ""),
         pa9_text(*pa9)[1]]
    rec.add(*s)
    return (0 if ok else 3), s + ["rom-check: %s; no halt, nothing written"
                                  % ("the ROM route can be tried (rom-dfu)" if ok
                                     else "the stock bootloader won't jump: rom-dfu would boot "
                                     "the app; the fallback route")]


def usb_dfu(root):
    """The 0483:df11 devices under root (sysfs, no root needed)."""
    found = []
    for f in sorted(glob.glob(os.path.join(glob.escape(root), "*", "idVendor"))):
        dev = os.path.dirname(f)
        try:
            ids = tuple(open(os.path.join(dev, n)).read().strip().lower()
                        for n in ("idVendor", "idProduct"))
        except OSError:
            continue
        if ids == DFU_ID:
            found.append(dev)
    return found


def usb_strings(dev):
    """The DFU device's names and its interface strings (the flash layout) from sysfs."""
    out = []
    for n in ("manufacturer", "product"):
        try:
            out.append("%s: %s" % (n, open(os.path.join(dev, n)).read().strip()[:80]))
        except OSError:
            out.append("%s: not readable" % n)
    for f in sorted(glob.glob(os.path.join(glob.escape(dev), glob.escape(os.path.basename(dev)) + ":*",
                                      "interface"))):
        try:
            v = open(f).read().strip()[:120]
        except OSError:
            v = "not readable"
        out.append("interface %s: %s" % (os.path.basename(os.path.dirname(f)), v))
    return out if len(out) > 2 else out + ["no interface string in sysfs"]


def rom_enter(rec, cmds, root, s, st):
    check_ops("rom-dfu", cmds)
    rc, out = openocd(cmds, 60, rec, "rom-dfu enter")
    reads = parse_reads(out)
    rom, pa9 = words_at(reads, ROM_ENTRY, 2), pa9_words(reads)
    m = [words_at(reads, ROM_MARK, 1, i) for i in range(3)]
    pcs = [w[0] for w in (words_at(reads, DWT_PCSR, 1, i) for i in range(3)) if w]
    lines = ([rom_sp_line(*rom)[1]] if rom else ["ROM's first words not read"])
    lines.append("mark 0x%08x: %s before, %s after the write, %s %d ms after the reset (0: the "
                 "bootloader took it)" % (ROM_MARK, mark_text(m[0]), mark_text(m[1]),
                                         mark_text(m[2]), ROM_SETTLE_MS))
    if pa9:
        st["pa9_high"], line = pa9_text(*pa9)
        lines.append("in the ROM, " + line)
    else:
        lines.append("PA9 not read")
    if pcs:
        lines.append("PC samples %s: %s" % (hexes(pcs), "in the ROM" if any(
            ROM_BASE <= p < ROM_END for p in pcs) else "none in the ROM (0x1FF00000-0x1FF1FFFF)"))
    rec.add(*lines)
    s += lines
    if rc != 0:
        raise RunError("rom-dfu enter session failed: %s" % first_error(out))
    t, hits = time.monotonic(), []
    while True:
        hits = usb_dfu(root)
        if hits or time.monotonic() - t >= ROM_WAIT_S:
            break
        time.sleep(0.1)
    if hits:
        st["seen"] = time.monotonic() - t
        lines = (["0483:df11 seen %.1f s after the enter session (%s)"
                  % (st["seen"], os.path.basename(hits[0]))] + usb_strings(hits[0]))
    else:
        lines = ["no 0483:df11 on this PC within %d s of the enter session" % ROM_WAIT_S]
    rec.add(*lines)
    s += lines


def rom_leave(rec, s):
    """Always run: the mark back to 0, reset and run, so our app starts."""
    try:
        check_ops("rom-dfu", ROM_LEAVE_CMDS)
        rc, out = openocd(ROM_LEAVE_CMDS, 60, rec, "rom-dfu leave")
    except RunError as e:
        rc, out = 1, getattr(e, "out", "") or ""
        out += "\nError: %s" % e
    reads = parse_reads(out)
    mark = words_at(reads, ROM_MARK, 1)
    if rc == 0 and mark == [0]:
        line = "leave: mark 0x%08x back to 0, reset and run: our app is starting" % ROM_MARK
    elif not reads:
        line = ("leave: SWD could not attach (%s): the ROM may still be running; recovery: the "
                "owner turns the radio off and on (the RAM mark does not survive it)"
                % first_error(out))
    else:
        line = ("leave failed (%s; mark %s): recovery: the owner turns the radio off and on "
                "(the RAM mark does not survive it)" % (first_error(out), mark_text(mark)))
    rec.add(line)
    s.append(line)
    return line.startswith("leave: mark")


def run_rom_dfu(rec, cmds):
    root = os.environ.get("PMR171_USB_DEVICES", USB_DEVICES)
    if usb_dfu(root):
        raise Refused("a 0483:df11 device is on this PC already: unplug it, so the row can "
                      "tell the radio's apart")
    note = ("enter: halt, mark 0x99, reset into the ROM; PA9 read at once, with no 30 s wait: "
            "those reads are inside the ROM, not our app")
    rec.add(note)
    s, st, t0 = [note], {"seen": None, "pa9_high": False}, time.monotonic()
    err, left = None, False
    try:
        rom_enter(rec, cmds, root, s, st)
    except RunError as e:
        err = str(e)
    finally:
        left = rom_leave(rec, s)
        line = ("time from the enter session's start to the leave session's end (the ROM ran "
                "inside it): %.1f s" % (time.monotonic() - t0))
        rec.add(line)
        s.append(line)
    if err:
        s.append("error: %s" % err)
    ans = ("0483:df11 seen" if st["seen"] is not None else "no 0483:df11") + (
        ", PA9 driven high in the ROM" if st["pa9_high"] else "")
    if not left:
        return 1, s + ["rom-dfu: %s; turn the radio off and on, then wait 30 s and run diag"
                       % ans]
    return ((1 if err else 0 if st["seen"] is not None else 3),
            s + ["rom-dfu: %s; wait 30 s, then run diag" % ans])


TMP_PREFIX = "pmr171-swd-"     # + pid + "-": a folder whose run is gone is removed at the next start


def tmp_sweep():
    """review-fixes (night-review finding 1): folders of runs stopped where nothing could run
    (SIGKILL, power loss) hold sector dumps (10-13: key slots); removed when their pid is gone."""
    base = tempfile.gettempdir()
    for d in glob.glob(os.path.join(base, TMP_PREFIX + "*-*")):
        pid = os.path.basename(d)[len(TMP_PREFIX):].split("-", 1)[0]
        if not pid.isdigit() or not os.path.isdir(d) or os.stat(d).st_uid != os.getuid():
            continue
        try:
            os.kill(int(pid), 0)
        except ProcessLookupError:
            shutil.rmtree(d, ignore_errors=True)
        except OSError:
            pass


class Stopped(SystemExit):
    pass


def on_stop(signum, frame):
    """SIGTERM, SIGINT, SIGHUP (timeout, Ctrl-C, a closed terminal): unwind, so subprocess.run
    kills and waits for openocd and every finally removes its dump before the process ends."""
    for s in STOP_SIGNALS:
        signal.signal(s, signal.SIG_IGN)     # one unwind; a second signal, of any kind, can't cut the cleanup
    raise Stopped(128 + signum)


def main(argv=None):
    """The row under the radio's lock (tools/radiolock.py) for the whole run, openocd included;
    a dry run or a help request sends nothing, so it takes no lock."""
    av = sys.argv[1:] if argv is None else argv
    if "--dry-run" in av or "-h" in av or "--help" in av:
        return row_main(av)
    try:
        with RL.hold("run.py " + " ".join(av)):
            return row_main(av)
    except RL.Busy as e:
        print("refused: %s" % e)
        return 2


def row_main(argv):
    av = argv
    if av[:1] in (["tx-row"], ["tune-compare"]):        # one call per TX radio row (docs/device-runs.md, TX rows): tools/swd/txrows.py; tune-compare: tunecompare.py
        spec = importlib.util.spec_from_file_location("pmr171_txrows", os.path.join(os.path.dirname(
            os.path.abspath(__file__)), "txrows.py" if av[0] == "tx-row" else "tunecompare.py"))
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        return m.main(av[1:])
    ap = argparse.ArgumentParser(description="One SWD test row per call; docs/device-runs.md "
                                 "has each row.")
    ap.add_argument("row", choices=READ_ROWS + WRITE_ROWS + RESET_ROWS + RAM_ROWS + NOR_ROWS + SCREEN_ROWS)
    ap.add_argument("--region", help="screen: x,y,w,h of the pixels to read; without it, the whole screen. "
                    "Refused while the radio is keyed. The core is halted for up to 4 s at a time: a PTT press held "
                    "during a halt keys the radio when the halt ends, up to 4 s late")
    ap.add_argument("--probe", action="store_true", help="screen: RDDID only")
    ap.add_argument("--out", help="screen: the PNG to write (default in --runs-dir)")
    ap.add_argument("--dummy", type=int, choices=range(9), help="screen: dummy clocks before the pixels "
                    "(default: 8 for a frame read, the best guess from the data for a small region)")
    ap.add_argument("--band", type=int, help="screen: rows a halt for a frame read (default 8)")
    ap.add_argument("--no-hold", action="store_true", help="screen: no screen hold, even when the ELF "
                    "has pmr171_scrhold: only halts until SPI2 is idle")
    ap.add_argument("--nor-dir", default=DEFAULT_NOR, help="nor-read: the folder for the dump (outside the repository)")
    ap.add_argument("elf", nargs="?", help="flash-boot-test: the ELF to write; diag: the running image's ELF, "
                    "for pmr171_diag's address; core-state: "
                    "the running image's ELF, for uwTick and the PC's function and line")
    ap.add_argument("--stock", help="the stock build whose RAM addresses to read (%s), for the rows "
                    "that read stock RAM; no default" % stockaddrs.versions())
    ap.add_argument("--label", help="a name for this read, such as rx, tx or a key")
    ap.add_argument("--write", action="store_true", help="allow a write row to write, and rom-dfu its RAM mark")
    ap.add_argument("--reset", action="store_true",
                    help="allow a reset row (dtcm-reset, iwdg-reset, fault-ignore, "
                         "core-state) to halt "
                         "and restart the radio")
    ap.add_argument("--key", type=int, help="key: the key code to press (0-31, as key-code names them)")
    ap.add_argument("--long", action="store_true", help="key: a long press")
    ap.add_argument("--dry-run", action="store_true",
                    help="print the openocd commands and send nothing")
    ap.add_argument("--backup", help="the stock flash backup (default %s)" % DEFAULT_BACKUP)
    ap.add_argument("--store-dir", default=os.path.expanduser(DEFAULT_STORES),
                    help="where save-store makes store-<UTC stamp>/ and save-poll "
                         "calib-<UTC stamp>/ (default %s)" % DEFAULT_STORES)
    ap.add_argument("--cap", type=int,
                    help="save-poll and watch: how long to poll, in seconds (default %d and %d)"
                         % (POLL_CAP, WATCH_CAP))
    ap.add_argument("--power-off", action="store_true",
                    help="save-poll: the owner powers off; keep the last good copy")
    ap.add_argument("--set", dest="wset", choices=tuple(WATCH_WORDS),
                    help="watch: the words to poll (keys, encoder or bt)")
    ap.add_argument("--settle", type=int,
                    help="watch: the baseline, in seconds, with nothing touched (default %d)"
                         % WATCH_SETTLE)
    ap.add_argument("--events", type=int, help="watch: end the run after this many events")
    ap.add_argument("--min-ms", type=int,
                    help="watch: keys and encoder activity shorter than this is a blip, never "
                         "an event (default %d; %d for encoder)" % (WATCH_MIN_MS, WATCH_MIN_MS_SET["encoder"]))
    ap.add_argument("--stuck-s", type=int,
                    help="watch: a bit changed for longer than this moves to the baseline "
                         "(default %d)" % WATCH_STUCK_S)
    ap.add_argument("--value", type=int, help="ft8-mode: the value to write (0-%d), with --write" % FT8_MODE_MAX)
    ap.add_argument("--span", choices=tuple(SPANS), default="14",
                    help="save-store: the sectors to save (default 14; 10-13 the stores our image writes)")
    ap.add_argument("--from", dest="from_file",
                    help="restore-store: write sectors 10-13 from this save-store --span 10-13 file "
                         "(checked against its .sha256) instead of the backup; flash-boot-test: write "
                         "them first, then the ELF, in one halted session with one reset")
    ap.add_argument("--allow-other-radio", action="store_true",
                    help="restore-store, flash-boot-test --from: write a file saved from another radio, or "
                         "one with no FILE.unit record; it brings that radio's PA bias and meter trims")
    ap.add_argument("--keep-10-11", action="store_true",
                    help="restore-app: write sectors 1-9 only; refused when the backup's app goes on into sectors 10-11")
    ap.add_argument("--allow-older-image", action="store_true",
                    help="flash-boot-test: write an image from before the settings moved to sectors 12-13 over the new "
                         "store: it starts with the settings of the day of the move and can't save channels")
    ap.add_argument("--sym", help="symbol: the variable to read by name (default %s, decoded "
                    "field by field); address and size from the ELF. A word-aligned symbol reads as its words in hex; "
                    "a byte or unaligned one (at most %d words; more with --bytes) as the aligned words holding it, then its "
                    "bytes and, up to 4 bytes, its value" % (SYM_DEFAULT, SYM_MAX_WORDS))
    ap.add_argument("--offset", type=lambda v: int(v, 0), help="symbol: the byte offset into it to start "
                    "at (a multiple of 4, e.g. 0x190; any byte with --bytes)")
    ap.add_argument("--bytes", type=int, help="symbol: bytes to read from --offset, any start and "
                    "length inside the symbol (read as the words that cover them)")
    ap.add_argument("--words", type=int, help="symbol: words to read (default up to %d; at most %d, "
                    "never past the symbol's end)" % (SYM_MAX_WORDS, SYM_CAP_WORDS))
    ap.add_argument("--usb", action="store_true", help="symbol, diag and screen: read over the radio's own USB cable, no probe; "
                    "the radio must run a development image (PMR171_DEV_PEEK=1), for symbol and diag the ELF's own")
    ap.add_argument("--port", default=os.environ.get("OPENPMR_SHARE") or "/dev/ttyACM0", help="--usb: the radio's port "
                    "(default /dev/ttyACM0, or the socket of usbshare.py run)")
    ap.add_argument("--since", help="diag: an earlier diag record; the problems line adds what is new or rose")
    ap.add_argument("--id", dest="ids", type=int, action="append",
                    help="settings-read: a setting's id (0-%d) whose latest value to print; more than one allowed" % SET_ID_MAX)
    ap.add_argument("--dials", action="store_true",
                    help="settings-read: print the band dials and modes for VFO A and B")
    ap.add_argument("--swd-khz", type=int,
                    help="the SWD clock in kHz (OpenOCD's adapter speed, set after the target "
                    "file), e.g. 1000 for keyed reads; default: the target file's")
    ap.add_argument("--probe-type", dest="probe_type", choices=tuple(PROBE_CFG), default="stlink",
                    help="the SWD probe: stlink (default, interface/stlink.cfg) or jlink "
                    "(interface/jlink.cfg, transport select swd, its VTref on P6's 3V3)")
    ap.add_argument("--probe-serial", help="the probe's serial number (openocd's adapter serial), "
                    "when more than one is plugged in")
    ap.add_argument("--runs-dir", default=os.path.expanduser(DEFAULT_RUNS),
                    help="where records go (default %s)" % DEFAULT_RUNS)
    args = ap.parse_args(argv)
    if args.probe_serial is not None and not SERIAL_FORM.fullmatch(args.probe_serial):
        ap.error("--probe-serial: 1-40 letters and digits")
    set_probe(args.probe_type, args.probe_serial)
    if args.swd_khz is not None:
        if args.swd_khz <= 0:
            ap.error("--swd-khz: a positive number of kHz")
        set_swd_khz(args.swd_khz)
    if (args.ids or args.dials) and args.row != "settings-read":
        ap.error("--id and --dials are for settings-read")
    if any(not 0 <= i <= SET_ID_MAX for i in args.ids or []):
        ap.error("--id: 0-%d" % SET_ID_MAX)
    args.runs_dir = os.path.expanduser(args.runs_dir)
    args.store_dir = os.path.expanduser(args.store_dir)
    name = (args.row + ("-" + args.wset if args.row == "watch" and args.wset else "")
            + ("-" + args.label if args.label else ""))
    rec = Record(args.runs_dir, name)
    rec.add("row %s, args %r, started %s" % (args.row, sys.argv[1:] if argv is None else argv,
                                             utc("%Y-%m-%d %H:%M:%S UTC")))
    if not args.dry_run:
        tmp_sweep()
        for sig in STOP_SIGNALS:
            signal.signal(sig, on_stop)
    tmp = "<tmp>" if args.dry_run else tempfile.mkdtemp(prefix="%s%d-" % (TMP_PREFIX, os.getpid()))   # 0700
    if not args.dry_run:
        atexit.register(shutil.rmtree, tmp, True)
    summary, code = [], 0
    cap = SUMMARY_MAX - (2 if args.row in SET or args.row == "watch" else 1)
    if args.row in SET:
        print("set: " + SET[args.row], flush=True)
        rec.add("set: " + SET[args.row])
    if args.row == "watch" and args.wset:
        line = ("set: stock firmware running, probe on P6; touch nothing for the %d s baseline, "
                "until the act line shows" % (args.settle or WATCH_SETTLE))
        print(line, flush=True)
        rec.add(line)
    ctx = {}
    try:
        if args.row == "nor-read":
            code, s = nor_read(args, rec, tmp)
            summary += s
            raise RowDone
        if args.row == "screen":
            code, s = screen_row(args, rec, tmp)
            summary += s
            raise RowDone
        if args.usb and args.row not in USB_ROWS:
            raise Refused("only %s and screen take --usb; %s needs the probe" % (", ".join(USB_ROWS), args.row))
        cmds, ctx = prepare(args, tmp, args.dry_run)
        if args.usb:
            if args.dry_run:
                print("dry run, nothing sent\nusb %s: the image against the ELF, then %s" % (args.port, "; ".join(cmds[1:-1])))
                return 0
            code, s = usb_row(args, cmds, ctx, rec)
            summary += s
            raise RowDone
        if args.dry_run:
            print("dry run, nothing sent")
            print("openocd " + " ".join(OPENOCD_CFG))
            print("guards: " + "; ".join(GUARD_CMDS))
            if args.row in WRITE_ROWS:
                if ctx.get("heads"):
                    print("an older image: refused if these find the new store: " + "; ".join(older_reads(ctx["heads"])))
                if ctx.get("room"):
                    print("sectors 10-11 written: refused if these find settings that never moved: " + "; ".join(room_reads(ctx["room"])))
                    if ctx.get("keep"):
                        print("sectors 10-11 left as they are if these find an older build's settings that did move")
                print("reads before the write: " + "; ".join(WRITE_READS))
            print("row %s: %s" % (args.row, "; ".join(cmds) if cmds else "(guards only)"))
            if args.row == "iwdg-reset":
                print("pass 2 (if pass 1 passes): " + "; ".join(iwdg_cmds(True)))
            if args.row == "dtcm-reset":
                print("pass 2 (if pass 1 differs; V the app's reset vector, less 1): "
                      + "; ".join(dtcm_cmds(0)).replace("0x00000000", "V"))
            if args.row == "rom-dfu":
                print("then on the host: watch %s/*/idVendor, idProduct for 0483:df11 up "
                      "to %d s, record its interface strings" % (USB_DEVICES, ROM_WAIT_S))
                print("leave (always, whatever happened): " + "; ".join(ROM_LEAVE_CMDS))
            return 0
        from_file = getattr(args, "from_file", None)
        g, line = run_guards(rec, unit=args.row == "save-store" or bool(from_file))
        summary.append(line)
        if cmds:
            if args.row in FLASH_ROWS + RESET_ROWS + RAM_ROWS and g["level"] != 0:
                raise Refused("readout protection level %d: flash and reset rows need level "
                              "0, and nothing here lowers it (that erases all flash)"
                              % g["level"])
            if args.row in WRITE_ROWS + RESET_ROWS + RAM_ROWS and (g["iwdg1_sw"], g["swap_bank"]) != (1, 0):
                raise Refused("IWDG1_SW %d, SWAP_BANK %d: write and reset rows need IWDG1_SW "
                              "1 (IWDG started by software) and SWAP_BANK 0 (banks not swapped)"
                              % (g["iwdg1_sw"], g["swap_bank"]))
            ctx["unit"] = g.get("unit")
            if from_file:   # fix-6-1 3: before any write
                summary.append(check_unit(from_file, g["unit"], args.allow_other_radio, rec))
            pids = other_openocd()
            if pids:
                raise Refused("another openocd started (pid %s)" % ", ".join(pids))
            if args.row == "core-state":
                code, s = run_core(rec, cmds, ctx)
            elif args.row == "rom-dfu":
                code, s = run_rom_dfu(rec, cmds)
            elif args.row == "store-fault":
                code, s = run_store_fault(rec, cmds, ctx)
            elif args.row in RESET_ROWS:
                code, s = RESET_RUNS[args.row](rec)
            elif args.row == "watch":
                check_ops(args.row, cmds)
                code, s = run_watch(cmds, ctx, rec)
            elif args.row in WRITE_ROWS:
                if ctx.get("room"):
                    summary.append(check_room(ctx, rec))
                    cmds = ctx.get("cmds", cmds)
                if ctx.get("heads"):
                    summary.append(check_older(ctx, rec))
                elif ctx.get("older") and args.allow_older_image:
                    summary.append("older image: written over whatever store the radio has (--allow-older-image)")
                code, s = run_write(args.row, cmds, ctx, rec)
            else:
                check_ops(args.row, cmds)
                if args.row == "encoder":
                    print("turn now: one detent %s" % args.label, flush=True)
                if args.row == "save-poll":
                    rc, out, shown = openocd_poll(cmds, ctx["cap"] + 60, rec, args.row,
                                                  PRESS[ctx["power_off"]])
                else:
                    rc, out = openocd(cmds, 180, rec, args.row)
                if args.row == "save-poll":
                    code, s = decode_poll(out, ctx, rec)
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
                elif args.row == "flash-state":
                    code, s = decode_flash_state(parse_reads(out), rec)
                elif args.row == "diag":
                    code, s = diag_with_stack(parse_reads(out), ctx, rec)
                elif args.row == "key-code":
                    code, s = decode_keylog(parse_reads(out), ctx, rec)
                elif args.row == "rom-check":
                    code, s = decode_rom_check(parse_reads(out), rec)
                elif args.row == "key":
                    code, s = decode_key(parse_reads(out), ctx["word"])
                elif args.row == "relay-start":
                    code, s = decode_relay_start(parse_reads(out), ctx, rec)
                elif args.row == "symbol":
                    code, s = decode_symbol(parse_reads(out), ctx, rec)
                elif args.row == "ft8-mode":
                    code, s = decode_ft8_mode(parse_reads(out), ctx)
                elif args.row in ("tune", "keys", "encoder", "audio"):
                    dec = {"tune": decode_tune, "keys": decode_keys, "encoder": decode_encoder,
                           "audio": decode_audio}[args.row]
                    code, s = dec(parse_reads(out), rec, args.label)
                elif args.row == "save-store":
                    code, s = decode_save(ctx, rec)
                elif args.row == "verify-store":
                    code, s = decode_store(ctx, rec)
                elif args.row == "settings-read":
                    code, s = decode_settings(ctx, rec)
                elif args.row == "store-check":
                    code, s = decode_store_check(ctx, rec)
                elif args.row == "verify-protected":
                    code, s = decode_protected(ctx, rec)
                else:
                    code, s = decode_verify(ctx, rec)
            summary += s
    except RowDone:
        pass
    except Refused as e:
        summary.append("refused: %s" % e)
        code = 2
    except RunError as e:
        summary.append("error: %s" % e)
        code = 1
    finally:
        if not args.dry_run:
            shutil.rmtree(tmp, ignore_errors=True)
    lim = cap - (1 if args.row in ("encoder", "save-poll", "watch") else 0)    # the "now" line
    tail = []
    if args.row == "diag" and not args.dry_run:      # the problems line is never cut by the cap
        tail = [problems_line(summary, ctx, ctx.get("since"), args.since or "")]
    rec.write(summary + tail)       # every line: the capped ones are only in the record
    lim -= len(tail)
    if len(summary) > lim:
        summary = summary[:lim - 1] + ["... (more in the record)"]
    summary += tail
    summary.append("record: %s" % rec.path)
    print("\n".join(summary))
    return code


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Stand-in for openocd in the tools/swd tests: no probe, no device.

The tests put a wrapper named openocd on PATH that runs this file. It answers
the commands run.py sends, the way openocd 0.12 with an ST-Link prints them
(with -f interface/jlink.cfg, as its J-Link driver prints them), from these settings:

STANDIN_LOG      file: each call's argv is appended as one JSON line
STANDIN_MODE     ok (default), noprobe or notarget
STANDIN_VOLTAGE  the target voltage it reports (default 3.208471)
STANDIN_MEM      JSON {"words": {"0x...": int or [int, ...]}, "bytes": {...}};
                 a list gives one value per read, the last one repeating
STANDIN_FLASH    a 2 MiB file standing in for the flash
STANDIN_BAD_WRITE  set to 1 to corrupt the first byte of each flash write
STANDIN_WROTE    zero, short or none: a flash write leaves the flash as it was (zero, none)
                 or writes it whole (short), and prints "wrote 0 bytes", half the count,
                 or no "wrote" line (the bank 2 writes before DUAL_BANK)
STANDIN_FAIL_AT  a command prefix: the first command starting with it fails
STANDIN_STEP_FAULT  set to 1: a step locks up (pc 0xeffffffe)
STANDIN_MEM "poll": {"store": [int, ...], "copies": [hex, ...], "fail_after": int} for
                 save-poll's loop, run in jimsh (OpenOCD's Tcl) with read_memory,
                 dump_image, echo, sleep and clock stubbed: one store byte per read and one
                 copy per dump (the last of each repeating; the header read gives the next
                 dump's first two bytes), every read failing once fail_after dumps are done
STANDIN_MEM "watch": {"words": {"0x...": [[ms, value], ...]}, "fail_ms": int, "ms": int} for
                 watch's loop, in jimsh as well: each read_memory moves the clock on by
                 "ms" (default 1) and returns the value its address holds at that time from
                 the start (a list of bytes for the buffer, 0 before the first entry);
                 every read fails from fail_ms on; "toggle": {"0x...": [period_ms, mask]}
                 flips mask in that word's value every period_ms
STANDIN_MEM "on": {"reset" | "at_entry" | "step" | "aircr" | "aircr_kr": {"0x...": int}},
                 words set by reset run (at_entry: with a breakpoint set, which pc then
                 holds), by a step, and by a system reset through AIRCR (aircr_kr: after
                 the IWDG key 0xCCCC as well)
STANDIN_MEM "on": {"rom": {...}} words set by a reset run with 0x99 at 0x38000000 (the stock
                 bootloader's jump to the ROM): the mark goes to 0
STANDIN_MEM "files": {"0x...": path}  dump_image at that address reads the file (zeros past
                 its end), for RAM areas and the system memory (development/hw-dump)
STANDIN_HANG     a command prefix: the stand-in hangs at the first command starting with it
STANDIN_BANNER   a line printed first, as openocd's version banner
STANDIN_USB      a folder: a reset run into the ROM makes a 0483:df11 device there (sysfs
                 style), and the next reset run removes it
"""

import json
import os
import re
import subprocess
import sys
import tempfile
import time

FLASH_BASE, SECTOR = 0x08000000, 0x20000
NEVER = (0, 14, 15)
DEFAULT_WORDS = {0xE000ED00: 0x411FC271, 0x5C001000: 0x20036450, 0x5200201C: 0x0BC6AAF0,
                 0x1FF1E800: 0x00360035,
                 0x1FF1E804: 0x3532510B, 0x1FF1E808: 0x30383934}   # fix-6-1: a made-up chip ID
PORT_CMDS = ("gdb_port disabled", "tcl_port disabled", "telnet_port disabled")


def say(text):
    print(text, file=sys.stderr)


POLL_STUBS = """set _t 1796000000000; set _si 0; set _di 0
set _store {%s}; set _heads {%s}; set _faild %d
proc clock {args} {global _t; return $_t}
proc sleep {ms} {global _t; incr _t $ms}
proc echo {s} {puts $s}
proc _at {l i} {if {$i >= [llength $l]} {set i [expr {[llength $l] - 1}]}; return [lindex $l $i]}
proc _dead {} {global _di _faild
  if {$_faild >= 0 && $_di >= $_faild} {error "unable to connect to the target"}}
proc read_memory {a w n} {global _store _si _heads _di _t; _dead; incr _t
  if {$n == 1} {set v [_at $_store $_si]; incr _si; return [format 0x%%02x $v]}
  set h [_at $_heads $_di]; return [format "0x%%02x 0x%%02x" [lindex $h 0] [lindex $h 1]]}
proc dump_image {f a n} {global _di _t; _dead; incr _t 5; puts "@dump $f $_di"; incr _di}
"""


WATCH_STUBS = """set _t 1796000000000; set _t0 $_t; set _faild %d; set _failn %d; set _failc 0; set _ms %d
array set _w {%s}; array set _p {%s}
proc clock {args} {global _t; return $_t}
proc echo {s} {puts $s}
proc sleep {ms} {global _t; incr _t $ms}
proc read_memory {a w n} {global _w _p _t _t0 _faild _failn _failc _ms; incr _t $_ms
  if {$_faild >= 0 && $_t - $_t0 >= $_faild && ($_failn < 0 || $_failc < $_failn)} {
    incr _failc; error "unable to read memory at $a"}
  set k [format 0x%%08x $a]; set v 0
  if {[info exists _w($k)]} {foreach {tt vv} $_w($k) {if {$_t - $_t0 >= $tt} {set v $vv}}}
  if {[info exists _p($k)]} {set per [lindex $_p($k) 0]
    if {(($_t - $_t0) / $per) %% 2} {set v [expr {$v ^ [lindex $_p($k) 1]}]}}
  if {$n == 1} {return [format 0x%%x $v]}
  if {[llength $v] < $n} {set v [lrepeat $n 0]}
  set out {}; foreach b $v {lappend out [format 0x%%02x $b]}; return $out}
"""


def watch(c, mem):
    """watch's loop: the real Tcl, run by jimsh against the stubs above."""
    p = mem.get("watch", {})
    sched = []
    for a, steps in p.get("words", {}).items():
        sched.append("0x%08x {%s}" % (int(a, 16), " ".join(
            "%d {%s}" % (t, " ".join(str(x) for x in v) if isinstance(v, list) else v)
            for t, v in steps)))
    tog = " ".join("0x%08x {%d %d}" % (int(a, 16), per, m)
                   for a, (per, m) in p.get("toggle", {}).items())
    stubs = WATCH_STUBS % (p.get("fail_ms", -1), p.get("fail_n", -1), p.get("ms", 1), " ".join(sched), tog)
    with tempfile.NamedTemporaryFile("w", suffix=".tcl", delete=False) as f:
        f.write(stubs + c + "\n")
    try:
        r = subprocess.run(["jimsh", f.name], capture_output=True, text=True, timeout=60,
                           stdin=subprocess.DEVNULL)
    finally:
        os.unlink(f.name)
    for line in r.stdout.splitlines():
        say(line)
    if r.returncode:
        say("Error: jimsh: %s" % r.stderr.strip()[:200])
        return 1
    return 0


def poll(c, mem):
    """save-poll's loop: the real Tcl, run by jimsh against the stubs above."""
    p = mem.get("poll", {})
    copies = [bytes.fromhex(h) for h in p.get("copies", ["0000"])]
    stubs = POLL_STUBS % (" ".join(str(v) for v in p.get("store", [0])),
                          " ".join("{%d %d}" % (d[0], d[1]) for d in copies),
                          p.get("fail_after", -1))
    with tempfile.NamedTemporaryFile("w", suffix=".tcl", delete=False) as f:
        f.write(stubs + c + "\n")
    try:
        r = subprocess.run(["jimsh", f.name], capture_output=True, text=True, timeout=60,
                           stdin=subprocess.DEVNULL)
    finally:
        os.unlink(f.name)
    for line in r.stdout.splitlines():
        if line.startswith("@dump "):
            _, path, i = line.split(" ")
            with open(path, "wb") as fh:
                fh.write(copies[min(int(i), len(copies) - 1)])
        else:
            say(line)
    if r.returncode:
        say("Error: jimsh: %s" % r.stderr.strip()[:200])
        return 1
    return 0


def rom(folder, enter):
    """The ROM's DFU device in a sysfs-style folder while the ROM runs."""
    dev = os.path.join(folder, "1-2")
    if not enter:
        if os.path.isdir(dev):
            for root, dirs, files in os.walk(dev, topdown=False):
                for f in files:
                    os.remove(os.path.join(root, f))
                os.rmdir(root)
        return
    os.makedirs(os.path.join(dev, "1-2:1.0"), exist_ok=True)
    for name, v in (("idVendor", "0483"), ("idProduct", "df11"),
                    ("manufacturer", "STMicroelectronics"), ("product", "DFU in FS Mode"),
                    ("1-2:1.0/interface", "@Internal Flash   /0x08000000/16*128Kg")):
        with open(os.path.join(dev, name), "w") as f:
            f.write(v + "\n")


def main():
    argv = sys.argv[1:]
    log = os.environ.get("STANDIN_LOG")
    if log:
        with open(log, "a") as f:
            f.write(json.dumps(argv) + "\n")
    cmds = [argv[i + 1] for i in range(len(argv) - 1) if argv[i] == "-c"
            and argv[i + 1] != "set DUAL_BANK 1"]
    mode = os.environ.get("STANDIN_MODE", "ok")
    mem = {}
    if os.environ.get("STANDIN_MEM"):
        with open(os.environ["STANDIN_MEM"]) as f:
            mem = json.load(f)
    words = dict(DEFAULT_WORDS)
    words.update({int(k, 16): v for k, v in mem.get("words", {}).items()})
    bytes_ = {int(k, 16): v for k, v in mem.get("bytes", {}).items()}
    seen = {}
    on = {k: {int(a, 16): v for a, v in d.items()} for k, d in mem.get("on", {}).items()}
    regs, bps, iwdg = {"pc": 0x08000000}, set(), []
    fail_at = os.environ.get("STANDIN_FAIL_AT")
    flash_path = os.environ.get("STANDIN_FLASH")
    flash = bytearray(open(flash_path, "rb").read()) if flash_path else None
    files = {int(k, 16): v for k, v in mem.get("files", {}).items()}
    hang = os.environ.get("STANDIN_HANG")
    hang_after, hang_next = os.environ.get("STANDIN_HANG_AFTER"), False   # hangs on the command after it
    if os.environ.get("STANDIN_BANNER"):
        say(os.environ["STANDIN_BANNER"])

    persist = {int(k, 16): v for k, v in mem.get("persist", {}).items()}   # lists read across sessions
    pfile = (os.environ.get("STANDIN_MEM") or "mem") + ".persist"

    def word(a):
        if a in persist:
            n = json.load(open(pfile)) if os.path.exists(pfile) else {}
            k = n.get("%x" % a, 0)
            n["%x" % a] = k + 1
            with open(pfile, "w") as f:
                json.dump(n, f)
            return persist[a][min(k, len(persist[a]) - 1)]
        v = words.get(a, 0)
        if isinstance(v, list):
            n = seen.get(a, 0)
            seen[a] = n + 1
            v = v[min(n, len(v) - 1)]
        return v

    seenb = {}

    def byte(a):
        if a in persist:
            return word(a) & 0xFF
        v = bytes_.get(a, 0)
        if isinstance(v, list):
            n = seenb.get(a, 0)
            seenb[a] = n + 1
            v = v[min(n, len(v) - 1)]
        return v

    def save():
        with open(flash_path, "wb") as f:
            f.write(flash)

    for c in cmds:
        parts = c.split()
        if c in PORT_CMDS:
            continue
        if parts[:2] == ["adapter", "speed"] and len(parts) == 3 and parts[2].isdigit():
            continue   # run.py --swd-khz; the real one only sets the clock
        if c == "transport select swd" or (parts[:2] == ["adapter", "serial"] and len(parts) == 3):
            continue   # run.py --probe-type jlink, --probe-serial: set-up only
        if (hang and c.startswith(hang)) or hang_next:
            time.sleep(3600)
        hang_next = bool(hang_after and c.startswith(hang_after))
        if fail_at and c.startswith(fail_at):
            say("Error: stand-in failure at %s" % c)
            return 1
        if c == "init":
            jlink = "interface/jlink.cfg" in argv
            if mode == "noprobe":
                say("Error: No J-Link device found" if jlink else "Error: open failed")
                return 1
            if jlink:
                say("Info : J-Link EDU Mini V1 compiled Jan  1 2026 00:00:00")
                say("Info : Hardware version: 1.00")
                say("Info : VTarget = %s V" % os.environ.get("STANDIN_VOLTAGE", "3.208"))
            else:
                say("Info : STLINK V2J37S7 (API v2) VID:PID 0483:3748")
                say("Info : Target voltage: %s" % os.environ.get("STANDIN_VOLTAGE", "3.208471"))
            if mode == "notarget":
                say("Error: init mode failed (unable to connect to the target)")
                return 1
            say("Info : [stm32h7x.cpu0] Cortex-M7 r1p1 processor detected")
        elif parts[0] == "mdw":
            a = int(parts[1], 16)
            n = int(parts[2]) if len(parts) > 2 else 1
            for i in range(0, n, 8):
                say("0x%08x: " % (a + 4 * i)
                    + "".join("%08x " % word(a + 4 * j) for j in range(i, min(n, i + 8))))
        elif parts[0] == "mdb":
            a = int(parts[1], 16)
            n = int(parts[2]) if len(parts) > 2 else 1
            say("0x%08x: %s " % (a, " ".join("%02x" % byte(a + i) for i in range(n))))
        elif c.startswith("set w {"):
            if watch(c, mem):
                return 1
        elif c.startswith("set d {"):
            if poll(c, mem):
                return 1
        elif parts[0] in ("sleep", "echo"):
            words.update(on.get("sleep", {}) if parts[0] == "sleep" else {})   # the firmware's side
            continue
        elif c in ("reset halt", "reset run"):
            usb = os.environ.get("STANDIN_USB")
            if c == "reset run" and usb:
                rom(usb, words.get(0x38000000) == 0x99)
            if c == "reset run" and words.get(0x38000000) == 0x99:
                words[0x38000000] = 0
                words.update(on.get("rom", {}))
                say("[stm32h7x.cpu0] %s" % c)
                continue
            if c == "reset run":
                if bps:
                    words.update(on.get("at_entry", {}))
                    regs["pc"] = min(bps)
                else:
                    words.update(on.get("reset", {}))
            say("[stm32h7x.cpu0] %s" % c)
        elif parts[0] == "mww":
            a, v = int(parts[1], 16), int(parts[2], 16)
            words[a] = v
            if (a, v) == (0x58004800, 0xCCCC):
                iwdg.append(a)
            if (a, v) == (0xE000ED0C, 0x05FA0004):
                words.update(on.get("aircr", {}))
                if iwdg:
                    words.update(on.get("aircr_kr", {}))
        elif parts[0] == "mmw":
            a, st, cl = (int(x, 16) for x in parts[1:4])
            words[a] = (word(a) | st) & ~cl
        elif c == "resume" and regs.get("pc") == 0x00200000 and bps:
            regs["pc"] = min(bps)          # store-fault: the forced fault's restart, to the breakpoint
            words.update(on.get("fault", {}))
        elif parts[0] == "wait_halt":
            continue
        elif parts[0] == "mwb":
            bytes_[int(parts[1], 16)] = int(parts[2], 16) & 0xFF
        elif parts[0] == "mwh" or c in ("halt", "resume"):
            continue
        elif c == "step":
            regs["pc"] = 0xEFFFFFFE if os.environ.get("STANDIN_STEP_FAULT") == "1" else regs["pc"] + 2
            words.update(on.get("step", {}))
        elif parts[0] == "reg":
            if len(parts) > 2:
                regs[parts[1]] = int(parts[2], 0)
            say("%s (/32): 0x%08x" % (parts[1], regs.get(parts[1], 0)))
        elif parts[0] == "bp":
            bps.add(int(parts[1], 16))
            say("breakpoint set at 0x%08x" % int(parts[1], 16))
        elif parts[0] == "rbp":
            bps.discard(int(parts[1], 16))
        elif c.startswith("flash write_image erase "):
            m = re.match(r"flash write_image erase \{(.+)\} (0x[0-9a-f]+) bin$", c)
            data = open(m.group(1), "rb").read()
            a = int(m.group(2), 16)
            off = a - FLASH_BASE
            first, last = off // SECTOR, (off + len(data) - 1) // SECTOR
            if off < 0 or last > 15 or any(s in NEVER for s in range(first, last + 1)):
                say("Error: stand-in: sectors %d-%d include one never to be erased" % (first, last))
                return 1
            wrote = os.environ.get("STANDIN_WROTE")
            if wrote in ("zero", "none"):
                if wrote == "zero":
                    say("wrote 0 bytes from file %s in 0.001s (0.000 KiB/s)" % m.group(1))
                continue
            flash[first * SECTOR:(last + 1) * SECTOR] = b"\xff" * ((last - first + 1) * SECTOR)
            if os.environ.get("STANDIN_BAD_WRITE") == "1":
                data = bytes([data[0] ^ 0xFF]) + data[1:]
            flash[off:off + len(data)] = data
            save()
            say("auto erase enabled")   # the real openocd: just before each "wrote" line
            n = len(data) // 2 if wrote == "short" else len(data)
            say("wrote %d bytes from file %s in 1.000s (1.000 KiB/s)" % (n, m.group(1)))
        elif parts[0] == "verify_image":
            m = re.match(r"verify_image \{(.+)\} (0x[0-9a-f]+) bin$", c)
            data = open(m.group(1), "rb").read()
            off = int(m.group(2), 16) - FLASH_BASE
            if bytes(flash[off:off + len(data)]) != data:
                say("Error: checksum mismatch - attempting binary compare")
                return 1
            say("verified %d bytes" % len(data))
        elif parts[0] == "dump_image":
            m = re.match(r"dump_image \{(.+)\} (0x[0-9a-f]+) (0x[0-9a-f]+)$", c)
            off, n = int(m.group(2), 16) - FLASH_BASE, int(m.group(3), 16)
            if off + FLASH_BASE in files:
                with open(files[off + FLASH_BASE], "rb") as f:
                    data = f.read(n)
                data += bytes(n - len(data))
            elif flash is not None and 0 <= off < len(flash):
                data = bytes(flash[off:off + n])
            else:                       # RAM: from "bytes", 0 where unset
                data = bytes(byte(off + FLASH_BASE + i) for i in range(n))
            with open(m.group(1), "wb") as f:
                f.write(data)
            say("dumped %d bytes" % n)
        elif c == "shutdown":
            say("shutdown command invoked")
            return 0
        else:
            say('invalid command name "%s"' % parts[0])
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Stand-in for openocd in the tools/swd tests: no probe, no device.

The tests put a wrapper named openocd on PATH that runs this file. It answers
the commands run.py sends, the way openocd 0.12 with an ST-Link prints them,
from these settings:

STANDIN_LOG      file: each call's argv is appended as one JSON line
STANDIN_MODE     ok (default), noprobe or notarget
STANDIN_VOLTAGE  the target voltage it reports (default 3.208471)
STANDIN_MEM      JSON {"words": {"0x...": int or [int, ...]}, "bytes": {...}};
                 a list gives one value per read, the last one repeating
STANDIN_FLASH    a 2 MiB file standing in for the flash
STANDIN_BAD_WRITE  set to 1 to corrupt the first byte of each flash write
STANDIN_FAIL_AT  a command prefix: the first command starting with it fails
STANDIN_STEP_FAULT  set to 1: a step locks up (pc 0xeffffffe)
STANDIN_MEM "on": {"reset" | "at_entry" | "step" | "aircr" | "aircr_kr": {"0x...": int}},
                 words set by reset run (at_entry: with a breakpoint set, which pc then
                 holds), by a step, and by a system reset through AIRCR (aircr_kr: after
                 the IWDG key 0xCCCC as well)
"""

import json
import os
import re
import sys

FLASH_BASE, SECTOR = 0x08000000, 0x20000
NEVER = (0, 14, 15)
DEFAULT_WORDS = {0xE000ED00: 0x411FC271, 0x5C001000: 0x20036450, 0x5200201C: 0x0BC6AAF0}
PORT_CMDS = ("gdb_port disabled", "tcl_port disabled", "telnet_port disabled")


def say(text):
    print(text, file=sys.stderr)


def main():
    argv = sys.argv[1:]
    log = os.environ.get("STANDIN_LOG")
    if log:
        with open(log, "a") as f:
            f.write(json.dumps(argv) + "\n")
    cmds = [argv[i + 1] for i in range(len(argv) - 1) if argv[i] == "-c"]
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

    def word(a):
        v = words.get(a, 0)
        if isinstance(v, list):
            n = seen.get(a, 0)
            seen[a] = n + 1
            v = v[min(n, len(v) - 1)]
        return v

    seenb = {}

    def byte(a):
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
        if fail_at and c.startswith(fail_at):
            say("Error: stand-in failure at %s" % c)
            return 1
        if c == "init":
            if mode == "noprobe":
                say("Error: open failed")
                return 1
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
            say("0x%08x: %02x " % (a, byte(a)))
        elif parts[0] in ("sleep", "echo"):
            continue
        elif c in ("reset halt", "reset run"):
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
            flash[first * SECTOR:(last + 1) * SECTOR] = b"\xff" * ((last - first + 1) * SECTOR)
            if os.environ.get("STANDIN_BAD_WRITE") == "1":
                data = bytes([data[0] ^ 0xFF]) + data[1:]
            flash[off:off + len(data)] = data
            save()
            say("wrote %d bytes from file %s" % (len(data), m.group(1)))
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
            if flash is not None and 0 <= off < len(flash):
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

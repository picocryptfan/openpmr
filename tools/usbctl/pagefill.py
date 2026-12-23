#!/usr/bin/env python3
"""Fills a settings page of the radio for the page-roll radio steps, by the radio's own saves only (receive only).

Over USB with Hamlib's rigctl it moves the dial inside 20 m, then waits for the autosave (10 s after the last change),
again and again until --saves is reached, and puts the start frequency back. It writes nothing to flash itself and never
keys: the only commands it can send are in ALLOWED. A change takes 2 of the page's 4,094 slots: Hamlib's driver for the
PMR-171 has no levels, so the dial is all it can move.

Before it: the radio on 20 m (it refuses elsewhere: 20 m's own stored dial would be lost) and "CAT in sandbox" off (with it
on the radio saves nothing at all; this program can't see that setting). How full the page is, and that saves land:
tools/swd/run.py settings-read, "slots used", before and after.

  tools/usbctl/pagefill.py /dev/ttyACM0 --saves 1040       (12 s a save, 3.5 hours)
  tools/usbctl/pagefill.py --dry-run x --saves 3           (prints the commands, opens nothing)
"""
import argparse
import signal
import subprocess
import sys
import time

ALLOWED = {"f", "F"}          # read and set the dial
BAND = (14_000_000, 14_350_000)


def rigctl(a, *cmd):
    if cmd[0] not in ALLOWED:
        raise SystemExit(f"not allowed: {cmd[0]}")
    line = ["rigctl", "-m", str(a.model), "-r", a.path, *cmd]
    if a.dry_run:
        print(" ".join(line))
        return "14074000"
    r = subprocess.run(line, capture_output=True, text=True, timeout=20, stdin=subprocess.DEVNULL)
    if r.returncode or "RPRT -" in r.stdout + r.stderr:
        raise RuntimeError(f"{' '.join(cmd)}: {(r.stdout + r.stderr).strip()[:120]}")
    return r.stdout.strip()


def put_back(a, hz):
    """The start frequency, tried up to 30 times: a turn-over holds CAT for a few seconds."""
    for _ in range(1 if a.dry_run else 30):
        try:
            rigctl(a, "F", hz)
            if a.dry_run or rigctl(a, "f") == hz:
                return True
        except (RuntimeError, subprocess.TimeoutExpired, OSError):
            pass
        time.sleep(3)
    return False


def stop(_sig, _frame):
    raise SystemExit("stopped")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("path")
    p.add_argument("--saves", type=int, default=100)
    p.add_argument("--model", type=int, default=40001, help="Hamlib's number for the PMR-171 driver")
    p.add_argument("--dry-run", action="store_true")
    a = p.parse_args()
    start = rigctl(a, "f")
    if not start.isdigit() or not BAND[0] <= int(start) <= BAND[1]:
        print(f"refused: the radio is on {start} Hz; put it on 20 m first")
        return 2
    print(f"start frequency {start} Hz; by hand: rigctl -m {a.model} -r {a.path} F {start}", flush=True)
    for s in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(s, stop)
    done = failed = 0
    back = False
    try:
        for n in range(a.saves):
            try:
                # 14.010 to 14.139 MHz, then 131,072 Hz up: both halves of the stored frequency change
                rigctl(a, "F", str(14_010_000 + n * 97 % 129_000 + 131_072 * (n % 2)))
                done += 1
                failed = 0
            except (RuntimeError, subprocess.TimeoutExpired) as e:
                failed += 1                 # a turn-over holds CAT for a few seconds: noted, tried again, 5 in a row at most
                print(f"{time.strftime('%H:%M:%SZ', time.gmtime())} no answer at change {n}: {e}", flush=True)
                if failed == 5:
                    print("gave up: 5 changes in a row unanswered")
                    break
            if not a.dry_run:
                time.sleep(12)
    finally:
        back = put_back(a, start)
        print(f"{done} changes left for the autosave; "
              + (f"back on {start} Hz" if back else f"NOT put back: set the dial to {start} Hz by hand"), flush=True)
    return 0 if back and failed < 5 else 1


if __name__ == "__main__":
    sys.exit(main())

# device-run-1: the first device session's read-only steps, no hands needed

Agent: pmr171-dev, Sonnet medium (a scripted device run). Call budget 14, hard: 2 for the set-up check, 5 for the rows (one call each), 2 for one retry of a row that ended with exit 1, the last 5 for the report, the commit and the process check. Written 29 Nov 2026 19:42 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/device-runs.md` § Order for the first session, steps 1-5.

## When

The coordinator starts this only after the owner says in the thread that the radio is set up (`STATUS.md` Waiting on me 1). Device hours are 24/7 (`CLAUDE.md`).

## Why

Steps 1-5 run on the radio as found, with no one at it. They check the guards and the MCU's revision, read the stock's RAM at start-up (the expander outputs, the SPI4 table, the SPI2 clock, the variant bytes), save the stock's RAM copy of the serial EEPROM (the only copy of the calibration we can take without code on the target; the flash backup doesn't hold it), check the backup's hash against the app, and read the TX-side pins' set-up in receive, which `docs/pin-map.md` waits on.

## Read only

- `docs/device-runs.md` § Before the first session, § Guards, § Rows (the five rows below only), § Order for the first session (steps 1-5), § Known limits.
- `python3 -I tools/swd/run.py --help` (its output, not the source).
- `docs/reports/pin-map.md` § Device steps (what step 5 settles), `docs/pin-map.md` (search the pins step 5 prints).

## What to do

Worktree `~/Work/pmr171-wt/device-run-1`, branch `device-run-1` here (the coordinator makes it and sets the commit identity). Run from the worktree's root.

1. Set-up check, one call: `pgrep -x openocd` prints nothing, and `lsusb` (filtered to the line with `0483:3748` or `0483:374b`, the ST-Link V2) shows the probe. If either fails, write it in the report and hand back.
2. The rows, one call each, in this order, each under `timeout` (300 s; 600 s for `verify-app`, about 3 minutes):
   `python3 -I tools/swd/run.py probe`, then `stock-ram`, `eeprom-cache`, `verify-app`, `gpio --label rx`.
   Exit 0: go on. Exit 1 (an `openocd` or run error): check no `openocd` of yours is left, retry that row once, then go on or stop. Exit 2 (a guard or argument refused) or 3 (a check failed): stop there and report what it printed; don't retry.
3. Report `docs/reports/device-run-1.md`: per step, the row, its exit code, its summary lines (with the masking below), the record file's name in `~/Work/pmr171-re/swd/runs/`, and what it settles. Compare: step 5's pin modes against `docs/pin-map.md`'s TX-side rows; step 2's expander outputs against `docs/reports/expander-bus.md`; step 1's revision and RDP level; step 4's hash result. Put each new board fact in a "Facts for docs" section (the coordinator moves them into `docs/pin-map.md` and `docs/hardware-reference.md`).

## Leave alone

- No write rows, no `--write`, no rows other than the five, no halt, no flash write, no `openocd` session of your own outside the runner.
- No USB serial port: opening the radio's port raises RTS, and the stock keeps RTS for PTT (`docs/device-runs.md`). The CAT read waits for the owner.
- No keys, no tuning: nobody is at the radio.
- The records and the `.bin` stay in `~/Work/pmr171-re/swd/runs/`, never copied, never committed, never printed beyond the runner's summary. Nothing from `vendor/` or `swd/` in a commit.
- No values from this unit in the report or the hand-back: no calibration bytes, no EEPROM hash, no MCU unique id, no serial numbers. Pin modes, expander bits, the voltage, the CPU and device ids, the revision, the RDP level and whether the app's hash matched are board facts and go in.

## Checks

- Nothing is built or changed outside `docs/reports/device-run-1.md`.
- Before handing back: `pgrep -x openocd` prints nothing; if one of yours is left, stop it by pid.
- One commit, docs-only, plain one-line message, no trailers; `git push -u origin device-run-1`.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

The five rows have run, or the report says where and why they stopped; the report (at most 40 lines) is pushed; no `openocd` is left. Hand back at most 15 lines: each step's exit code, the facts found, anything that needs the owner, Next.

## After

The coordinator merges `device-run-1`, moves its facts into the docs, and asks the owner for a time for steps 6-39, with the CAT 0x0B length read first in that session.

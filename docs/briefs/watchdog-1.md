# watchdog-1: a stalled radio restarts itself

Agent: pmr171-dev, Opus high (a reset path in the image that goes to testers). Call budget 30, hard: 6 for reading, 12 for the code and its tests, 12 for the checks and the report. Build `firmware-pmr171` only (the merge check builds the other two); it takes 3-6 min and queues on a lock behind other jobs. `make check test` takes 5-15 min, panelsim about 5 min. Run each long one detached and wait in calls of at most 280 s. Written 5 Dec 2026 05:35 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

On 5 Dec 2026 a USB interrupt storm froze the radio's main loop. The Power key goes through that loop, so only pulling the power cord brought it back (the owner: "Unplugging the USB cord and holding power doesn't fix it. Only power cord pulled."). The storm is fixed; this job makes any future stall recover by itself.

## Start

Worktree `/home/user/Work/pmr171-wt/watchdog`, branch `watchdog` in both repositories (main a946cc15, fork 4e1701e7). Read by grepping and reading ranges only: the main loop (`pmr171_cat_glue.c` about line 875, UHSDR's main), the flash write and erase paths and their longest times (the settings and channel stores, the flash guard), the jump to the ROM updater (`pmr171_fwupdate_glue.c`), `tools/swd/run.py`'s `iwdg-reset` row and `docs/device-runs.md` on it, and the option bytes (IWDG1_SW is 1: the watchdog is started by software).

## What to do

1. **IWDG1**, started early, refreshed only from the main loop's pass, never from an interrupt (a storm must not keep it fed). Pick the time-out longer than the longest normal pass and every flash erase. A sector erase on this chip can take seconds: refresh around each erase or write step, or pick a time-out that covers it, and say which with the numbers.
2. **The ROM updater**: confirm from the reference manual and the code that the reset into the ROM updater stops the software-started IWDG (a system reset does with IWDG1_SW = 1), so a cable update can't be cut off. Give the RM section.
3. **After a watchdog reset**: the radio starts normally. Keep a reset-cause note in RAM or RCC_RSR so `diag` can read it. Show nothing alarming; at most a short line on the next start.
4. **Tests**: a host test of the refresh rule (no refresh from the interrupt path, refresh around long flash steps). A panelsim scene only if the start-up line shows. List the device check the coordinator should run (an SWD row that halts the main loop and sees the reset).

Don't touch the option bytes. Don't change the release name, TX Lock's default or the TX range's default.

## Leave alone

`web/` (unless the brief says), the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15, the option bytes and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going. Another job (txrange) is changing the TX policy. Scratch goes under `$CLAUDE_JOB_DIR/tmp/wd-*`, never `/tmp`.

## Checks

- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing;
- `tools/build-uhsdr.sh firmware-pmr171`: warnings 37, no bool order FAIL, flash guard passing; `tools/check-pmr171-layout.sh` on its ELF, with bank 1 free;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`, if a scene or the panel's files changed.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/watchdog.md`, at most 20 lines: the time-out and why, the refresh points, the ROM updater answer with its RM section, the reset-cause note, the tests and checks with their results, the device check, Next. Commit it alone. Push both repositories. Hand back at most 4 lines.

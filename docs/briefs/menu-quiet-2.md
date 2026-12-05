# menu-quiet-2: the checks and the render-only test for menu-quiet-1's fix

Agent: pmr171-dev, Opus high (code in the image that goes to testers). Call budget 25, hard: 3 for reading, 10 for the test, 12 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; another job may be building), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Read every build's summary line before you write the report, and keep calls for it. Written 5 Dec 2026 04:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Same worktree and branch as menu-quiet-1: `/home/user/Work/pmr171-wt/menu-quiet`, branch `menu-quiet` (main b5626413, fork 10502ed6). Read `docs/reports/menu-quiet.md` (what was fixed, and Next) and `git -C uhsdr diff e013b29d..10502ed6` (one file, 46 lines). The coordinator reviewed that diff and found no fault.

## What to do

1. **The test** (Next item 2 of the report): a host test or panelsim scene that renders every menu row with `MENU_RENDER_ONLY`, as `Pmr171Menu_PushPoll` does, and counts calls to `UiSpectrum_Init`, `UiSpectrum_ResetSpectrum`, `UiDriver_CreateTemperatureDisplay` and `AudioManagement_LoadToneBurstMode` (stubs or counters, whatever the harness allows). It must find none. Run it on the fork's e013b29d (it should fail) and on 10502ed6 (it should pass), and say what each gave. If the harness can't reach `UiMenu_UpdateItem` within the budget, say why and what it would take.
2. **The checks** (Next item 1).

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Another job (fan-quiet) is changing `pmr171_lights_glue.c` and the fan rule: don't touch them. Scratch goes under `$CLAUDE_JOB_DIR/tmp/mq2-*`, never `/tmp`. Every test, simulator and runner goes through `tools/capped.sh`. Stop every run you start; never hand back with one going.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171-rx`, then `both` (firmware-pmr171 passed on 10502ed6; build it again only if the fork changes), once each and never two at a time: warnings 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count;
- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing.

Commit and push after each step, in both repositories where both change.

## Report

Add a section "menu-quiet-2" to `docs/reports/menu-quiet.md`, at most 10 lines: the test, where it lives, and what it gave before and after; the checks with their results; Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

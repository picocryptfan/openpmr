# update-confirm-3: the last failing scene, then the checks

Agent: pmr171-dev, Opus high (code in the image that goes to testers; it guards the jump to the updater). Call budget 25, hard: 7 for the fix, 14 for the checks, 4 for the report. Run times: panelsim about 5 min, each build 3-6 min (builds queue on a lock; other jobs build too), `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count. Written 5 Dec 2026 05:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Carries on from update-confirm-1 and -2 (read `docs/reports/update-confirm.md` first; briefs -1 and -2 hold the aim and the rules). Branch `update-confirm` in both repositories, main 3c792cf8, fork f012bfe6. panelsim gave 56/57: `fuappsout` fails. After the question times out on an Apps page, the key line cuts "app." at y 224. update-confirm-2 guessed, unchecked, that the SET help is one line taller after the time-out, probably a leftover `s.msg`.

## What to do

1. Find what makes the page behind taller after the time-out: read the scene's frame, `Pmr171UiApps_ShowBox`, Restore(), and what the Apps page draws from. Fix the cause, not the scene. The main view and the Apps page must come back exactly as they were before the question.
2. The checks, in this order, once each, never two at a time: panelsim (57/57), `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx`, `both` (warnings 37, 37 and 38, no bool order FAIL), `tools/check-pmr171-layout.sh` on each pmr171 ELF (bank 1 free), and `make -s -C firmware check test` (rc 0). `$CLAUDE_JOB_DIR/tmp/uc-2/chain.sh` runs them; check it still matches before you use it.

## Leave alone

As in brief -1: `web/`, the store's format, `tools/swd/`, the expander's band select, the clocks, the guards, the 30 s time-out and the jump. Sectors 0, 14 and 15, the option bytes and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Scratch goes under `$CLAUDE_JOB_DIR/tmp/uc-3/`, never `/tmp`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run and every waiter you start; never hand back with one going.

## Report

Update `docs/reports/update-confirm.md` (at most 20 lines in all): the cause and fix of `fuappsout`, every check with its result. Commit it alone. Push both repositories. Hand back at most 4 lines.

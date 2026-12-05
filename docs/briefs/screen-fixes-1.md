# screen-fixes-1: the decoder text that stays on screen, and a boot screen long enough to read

Agent: pmr171-dev, Opus high (code in the image that goes to testers). Call budget 35, hard: 6 for reading, 14 for item 1, 3 for item 2, 12 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; another job or a merge check may be building), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Read every build's summary line before you write the report, and keep calls for it. Written 5 Dec 2026 04:58 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What the owner saw (tester build 1.0-beta1-test.1, 5 Dec 2026, photos in the session)

- After FreeDV is picked, its status text (yellow and green) draws over the mode list.
- After leaving FreeDV, a yellow decoded-text line keeps drawing: over the info line in RTTY and PSK31, and moving across the left of the AM spectrum with a thin black bar and a yellow dot.
- The yellow text is still there after a power-off and on (so something saved brings it back).
- The boot screen goes by too fast to read ("Boot screen goes fast").

## Start

Worktree `/home/user/Work/pmr171-wt/screen-fixes`, branch `screen-fixes` in both repositories (main 5a9c1062, fork 4e1701e7). Find, by grepping and reading ranges only: where the FreeDV status and the decoded text are drawn (UHSDR's FreeDV and digital-mode text paths, and our decoder text glue), what decides whether they draw (mode, a saved setting or flag), what draws over the mode list, and how long the boot screen stays (`pmr171_release.h`, the boot screen code).

## What to do

1. **Decoder text only where it belongs**: the FreeDV status and decoded text draw only while FreeDV (or the mode that owns them) is the current mode and its screen is up. Never over the mode list or another overlay. Leaving the mode clears what it drew. A saved setting must not bring it back in a mode that doesn't own it: find what is saved and fix where it is read or written, without changing the store's format. Add panelsim scenes: FreeDV picked then the mode list opened (nothing over the list); FreeDV then RTTY, PSK31 and AM (no yellow text, the info line and spectrum clean); the same after a simulated power cycle if the simulator can restart. Say whether each fails before the fix.
2. **The boot screen**: stays at least 2 s, or until start-up is done if that's longer, without slowing start-up itself. The time goes in one named constant.

Don't change the release name, TX Lock's default or the TX range's default.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Another job (update-confirm) is changing the firmware-update question page and `Pmr171UiApps_ShowBox`: don't touch them, or the Apps grid's tiles. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Scratch goes under `$CLAUDE_JOB_DIR/tmp/sf-*`, never `/tmp`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `make -s -C firmware check test` through `tools/capped.sh`, if a file it compiles changed: rc 0, with the names of any failing.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/screen-fixes.md`, at most 20 lines: the cause of each, the fixes, the scenes and whether each failed before, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

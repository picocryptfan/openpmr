# wspr-exit-6: the S-meter ticks clear of the label digits, panelsim 46/46

Agent: pmr171-dev, Opus high. Call budget 20, hard: 3 for reading, 6 for the fix, 8 for the checks, 3 for the report. Panelsim takes about 5 min, a build 3-6 min (builds queue on a lock): run each detached and wait in calls of at most 280 s; the waits count in the budget. If a run will wait more than about 10 minutes in the build queue, hand back with its pid and summary file. Written 4 Dec 2026 02:32 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-exit`, branch `wspr-exit` (main 01011205, fork `uhsdr/` 402d5df1). Read only the "wspr-exit-5" section of `docs/reports/wspr-exit.md`: it names the cause. Panelsim is 41/46; wsprexit, wsprback, ft8exit, js8exit and textexit fail on the S-meter scale's ticks (`y + 12`, rows 39-40) covering the bottom row of the label digits, whose top is clamped to `smeter.y` 27 by `text_top`.

## What to do

1. Read `P171_FONT_14`'s ascent and height. Move the ticks below the digits, or place the labels from the real ascent, whichever keeps the bar and the scale apart: say which rows the digits, ticks and bar use after the change. Change only the PMR-171 S-meter scale's drawing, never panelsim's check (`check.py` stays as it is).
2. Fix the "baseline 38" comment to match what the code does.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/w6-*`, never `/tmp`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

Only these; the full suite and the other builds run in the merge check:
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, 46/46. Look at the wsprexit PNG in `build/panelsim/` with Read once, to see the scale whole;
- `tools/build-uhsdr.sh firmware-pmr171` once: 37 warnings, no bool order FAIL, flash guard passing.

Commit and push the fix in the fork, then the report in main.

## Report

Add a section "wspr-exit-6" to `docs/reports/wspr-exit.md`, at most 6 lines: the change with its rows, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

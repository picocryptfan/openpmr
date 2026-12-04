# wspr-exit-7: the modes list highlight and the text strip overlaps, panelsim 46/46

Agent: pmr171-dev, Opus high. Call budget 20, hard: 3 for reading, 7 for the two fixes, 7 for the checks, 3 for the report. Panelsim takes about 5 min, a build 3-6 min (builds queue on a lock): run each detached and wait in calls of at most 280 s; the waits count in the budget. If a run will wait more than about 10 minutes in the build queue, hand back with its pid and summary file. Written 4 Dec 2026 02:50 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-exit`, branch `wspr-exit` (main and fork `uhsdr/` at their pushed heads; the fork is a03966d9 or later). Don't read the report: what you need is here. Panelsim is 42/46; the last run's log is `$CLAUDE_JOB_DIR/tmp/w6-logs/panelsim-a03966d9.log` (grep it, don't read it whole). wsprexit, ft8exit, js8exit and textexit fail:
- **The modes list's highlight is two rows too tall.** Rows are 14 px apart (text at y 144, 158, 172, each 15 tall), but the highlight (colour 0x6A42, x 26-293) fills 16 rows, e.g. y 158-173 for the row at 158, so it covers the top of the next row's text.
- **textexit's strip:** '500' is drawn under 'USB' and 'AGC-S' under '3.2k'.

## What to do

1. Make the highlight fit its row (or the rows fit the highlight), so no row's text is covered. Change the list's drawing, never panelsim's check (`check.py` stays as it is). Say whether other lists share this code and whether they change.
2. Find why textexit's strip items land on each other and fix the code that places them. If a scene's presses are wrong instead, fix the scene and say exactly why.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/w7-*`, never `/tmp`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start.

## Checks

Only these; the full suite and the other builds run in the merge check:
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, 46/46. Look at the textexit PNG in `build/panelsim/` with Read once;
- `tools/build-uhsdr.sh firmware-pmr171` once: its rc, its warning count (37 wanted), the bool order and flash guard lines. Keep a call for reading them.

Commit and push each fix in the fork, then the report in main.

## Report

Add a section "wspr-exit-7" to `docs/reports/wspr-exit.md`, at most 6 lines: each fix and where, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

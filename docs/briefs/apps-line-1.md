# apps-line-1: the line over the Apps grid and the cut-off help line, before the tester build is rebuilt

Agent: pmr171-dev, Opus high (code in the image that goes to testers). Call budget 30, hard: 4 for reading, 12 for item 1, 4 for item 2, 10 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Read every build's summary line (rc, warnings, flash guard, bool order) before you write the report, and keep calls for it: the last two jobs ran out before reading theirs. Written 4 Dec 2026 05:10 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/apps-line`, branch `apps-line` in both repositories, on master 1f0fc1ef and the fork's pmr171 b7e1a214 (merge check 38 passed on them). Read line 12 of `docs/reports/wspr-exit.md` (a guess at the cause), item 3 of `docs/briefs/wspr-exit-2.md`, and the owner's photo `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/df370700-image.jpg` with Read (the Apps grid opened from WSPR: a tick-marked line through tiles 3 and 4, and the help line cut off).

## What to do

1. **The line over the Apps grid.** Open the grid from the WSPR screen (hold MENU) in a panelsim scene that checks tiles 3 and 4 are clean; say whether it fails before the fix. Find what draws the line (the guess: the spectrum's or the S-meter's scale, drawn by a pass after the grid) and fix the code so nothing behind the grid draws while it is up. Check the same from the FT8 and JS8 screens if the scene makes that cheap.
2. **The cut-off help line.** "FT8: The FT8 screen. Sets the mode to FT8." (`uiapps.c` about line 22) runs past the edge. Make every tile's help line fit the width, in our own short words, and add a check (host test or panelsim) that each one fits.
3. Don't change the release name or TX Lock's default; the coordinator rebuilds the tester build after the merge.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/al-*`, never `/tmp`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start; never hand back with one going.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count (this job touches the panel's files, so it always runs);
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `make -s -C firmware check test` through `tools/capped.sh`, only if a file it compiles changed: rc 0, with the names of any failing.

Commit and push after each fix, in both repositories where both change.

## Report

Add a section "apps-line-1" to `docs/reports/apps-line.md`, at most 10 lines: what drew the line and the fix, the help lines changed, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

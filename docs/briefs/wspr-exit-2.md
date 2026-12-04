# wspr-exit-2: prove the WSPR way out on the owner's exact key presses, fix the line over the Apps grid, finish the checks

Agent: pmr171-dev, Opus high (the owner's radio is stuck in this state now). Call budget 26, hard: 3 for reading, 3 for the chain's results and the layout checks, 9 for the tests in item 2, 4 for item 3, 1 for item 4, 6 for the checks and report. Run times: each build 3-6 min (builds queue on a lock), `make check test` 5-15 min, panelsim about 5 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 4 Dec 2026 00:32 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-exit`, branch `wspr-exit` in main (report d0230de1) and the fork (`uhsdr/`, 10e5fb15). Read the wspr-exit section of `docs/reports/wspr-exit.md`. The last job left a detached chain on these commits; its results are in `$CLAUDE_JOB_DIR/tmp/we-run/sum.txt`, one line per step. If the chain is still running, wait for it (never start a second); don't edit sources while it runs.

The owner's photos, read with Read when you need them: `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/0bce86fd-image.jpg` (MODE once over the WSPR screen: the main view with an empty spectrum, WSPR's strip still at the bottom, no list), `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/c2d38b0f-image.jpg` (MODE, then the dial: the list closes, WSPR's decode row drawn over the dial digits), `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/df370700-image.jpg` (the Apps grid opened from WSPR: a tick-marked line through tiles 3 and 4, and the help line cut off).

## What to do

1. **The chain's results**: warnings 37, 37 and 38 with no bool order FAIL, `make check test` rc 0, panelsim rc 0 with its count. Run `tools/check-pmr171-layout.sh` on both pmr171 ELFs; quote the result lines and bank 1 free. If any step failed, fix that first.
2. **Tests for the owner's exact presses**, where the routing lives (`pmr171_uikeys_glue.c` about line 646): a host test, or panelsim scenes if the glue can't be reached from a host test. Cover:
   - WSPR screen up, MODE once: the mode list shows;
   - then the dial: the list moves and nothing behind it redraws;
   - then pick USB: WSPR is off (`pmr171_ft8_mode` 0), the spectrum is back and WSPR's strip is gone;
   - WSPR screen up, MODE, then close the list without a pick: the WSPR screen comes back whole;
   - the same MODE, dial and pick for the FT8, JS8 and text screens.
3. **The line over the Apps grid.** Find what draws it (likely a screen behind still drawing over the grid). Fix it with a test or scene. Then the help line: say whether it scrolls. If it is simply cut, make it fit the way the grid's other help lines do.
4. **The settings group with the wrong name.** The FT8 row (and GPS, tuner, APRS, crypt, hop: 49 rows) sits in the group "PMR-171 Lights and Fan" (`ui_menu_structure.c` 68), so the owner could not find it. Rename the group to "PMR-171 Settings" and give its description what it holds. Name the panelsim scenes this changes.
5. Correct the report's line about the full check running capped, to what really ran.

## Leave alone

`web/`, the store's format, `tools/swd/`, the waterfall and spectrum code (another job owns it), the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/w2-*`, never `/tmp`. Stop every run you start. If a build or the full check would wait in the build queue more than about 10 minutes, don't spend calls waiting: start it detached with a summary file of one line per step, and hand back with its pid and that file (GUIDE §4).

## Checks

Every test, simulator and runner goes through the memory cap; a run it kills is a failure to report, not a cap to raise:
- `/home/user/Work/pmr171-open-source/tools/capped.sh make -s -C firmware check test`: rc 0, with the names of any failing;
- `/home/user/Work/pmr171-open-source/tools/capped.sh ~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0 and its count. Name each scene that changed and say it was meant to;
- if a fork source changed after the chain: `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, one at a time: warnings 37, 37 and 38, and the layout check again.

Commit and push after each item, in both repositories where both change.

## Report

Add a section "wspr-exit-2" to `docs/reports/wspr-exit.md`, at most 10 lines:
- each item, done or not;
- the checks, each with its result;
- Next.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

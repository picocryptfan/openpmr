# wspr-exit-3: picking USB from the mode list must leave WSPR, and panelsim 46/46

Agent: pmr171-dev, Opus high (the owner's radio is stuck in WSPR now, and this is the fix that goes on it). Call budget 30, hard: 3 for reading, 12 for item 1, 3 for item 2, 2 for item 3, 10 for the checks and the report. Item 4 only if budget is left. Run times: each build 3-6 min (builds queue on a lock), `make check test` 5-15 min, panelsim about 5 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. If a run will wait more than about 10 minutes in the build queue, hand back with its pid and summary file (GUIDE §4). Written 4 Dec 2026 01:50 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-exit`, branch `wspr-exit` (main f2690ddc, fork `uhsdr/` 6ef8acf8). Read the "wspr-exit-2" section of `docs/reports/wspr-exit.md`, and `tools/panelsim/main/sim_main.c` around line 314. The checks from wspr-exit-2 ran to the end: summary `$CLAUDE_JOB_DIR/tmp/w2-run/sum.txt`, logs beside it (`panelsim.log`). `make check test` passed (rc 0, no test failing; the summary's "fails=70" counts lines that say "0 failures"). Panelsim: rc 1, 39/46:
- `wsprexit`, `ft8exit`, `js8exit`: "sim failed: USB picked: the decoder still on";
- `wsprback`, `textexit`: FAIL on their boxes;
- `startup`, `startfail`: FAIL, expected (the boot screen changed in item 6).

## What to do

1. **USB picked, the decoder still on.** These scenes are the owner's own presses, and the owner's radio shows the same thing: with WSPR on, MODE, the dial, then a pick, and WSPR stays. Find whether the scene presses what the owner pressed and whether the code really leaves the decoder on. Fix the code if it does, so picking any mode from the list over a decoder screen sets `pmr171_ft8_mode` to 0, closes the decoder screen and brings the spectrum back. Fix the scene instead only if the scene is wrong, and say exactly why. Look at the scenes' PNGs in `build/panelsim/` with Read.
2. **`wsprback` and `textexit`.** Say what each box shows against what it expects, and fix the code or the expectation. Closing the list without a pick must bring the decoder screen back whole.
3. **`startup` and `startfail`.** Update their expectations to the new boot screen. Say which lines changed.
4. **Only with budget left:** the line drawn over the Apps grid (through the GPS and HFSS tiles) and the cut-off help line, item 3 of wspr-exit-2's brief. Otherwise list it under Next.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/w3-*`, never `/tmp`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, 46/46;
- if fork code changed: `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `make -s -C firmware check test` through `tools/capped.sh`, only if a file it compiles changed: rc 0, with the names of any failing.

Commit and push after each fix, in both repositories where both change.

## Report

Add a section "wspr-exit-3" to `docs/reports/wspr-exit.md`, at most 10 lines: the cause of item 1 and its fix, items 2 to 4 done or not, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

# wspr-exit-4: the exit scenes' covered digits, the boot link's width, panelsim 46/46 and the builds

Agent: pmr171-dev, Opus high (this fix goes on the owner's radio, stuck in WSPR now). Call budget 28, hard: 2 for reading, 8 for item 1, 3 for item 2, 13 for the checks and report, item 3 only with budget left. Run times: each build 3-6 min (builds queue on a lock), `make check test` 5-15 min, panelsim about 5 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. If a run will wait more than about 10 minutes in the build queue, hand back with its pid and summary file (GUIDE §4). Written 4 Dec 2026 02:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-exit`, branch `wspr-exit` (main b31f37e9 or later, fork 778ef352). Read only the "wspr-exit-3" section of `docs/reports/wspr-exit.md`. Panelsim's last run, `$CLAUDE_JOB_DIR/tmp/w3-run/ps2.log`, is 39/46. The coordinator read its errors:
- `wsprexit`, `ft8exit`, `js8exit`, `textexit` (20 to 25 errors each) and likely `wsprback`: after the exit, the top line's digits at y 27 (8x16, at x 190, 206, 223 and on) are "covered in part" at y 39-40 by one-pixel draws in colour 0x3185, at x 194, 210, 227 and on. The main view's own scenes pass, so it's the way back that draws these. `grep -A8 '<scene>:' ps2.log` gives each scene's errors;
- `startup` and `startfail`: "text lost: 4 prints refused, cut or past the panel's edge": the boot link `github.com/picocryptfan/pmr171-open-source` (`ui_driver.c` about line 6291) doesn't fit.

## What to do

1. **The covered digits.** Find what draws at y 39-40 under the digits on the way back from a decoder screen (compare the draw order with a passing main-view scene) and fix the code so the way back draws the same screen as a normal start. Don't loosen the covered-text check.
2. **The boot link.** Make it fit: a smaller font, or two lines split after `github.com/picocryptfan/`, keeping the text exact so a tester can type it. It must also fit a name up to 16 characters longer than now, since the repository may be renamed.
3. **Only with budget left:** the line over the Apps grid (GPS and HFSS tiles) and the cut-off help line, item 3 of wspr-exit-2's brief. Otherwise list it under Next.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/w4-*`, never `/tmp`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

All of these, in this order, once each, never two at a time:
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, 46/46;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing.

Commit and push after each fix, in both repositories where both change.

## Report

Add a section "wspr-exit-4" to `docs/reports/wspr-exit.md`, at most 10 lines: the cause of item 1 and its fix, items 2 and 3 done or not, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

# wspr-exit-5: the S-meter scale drawn twice on the way back, the link to openpmr, then the full checks handed back running

Agent: pmr171-dev, Opus high (this fix goes on the owner's radio, stuck in WSPR now). Call budget 30, hard: 3 for reading, 12 for item 1, 2 for item 2, 2 for item 3, 6 for panelsim, 5 for the chain and the report. Panelsim takes about 5 min: run it detached and wait in calls of at most 280 s. Written 4 Dec 2026 02:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-exit`, branch `wspr-exit` (main 2b4327ef or later, fork 2ee608cb). The main repository was renamed today: its remote is now `https://github.com/picocryptfan/openpmr.git` (set in the shared config; the old address redirects). Read only the "wspr-exit-4" section of `docs/reports/wspr-exit.md`. A panelsim run on fork f10d5bee may still be going (pid 2560177, log `$CLAUDE_JOB_DIR/tmp/w4-run/ps.log`): wait for it with `timeout 280 tail --pid=2560177 -f /dev/null` before you start a run of your own, then read its errors with `grep -A8 '<scene>:'`.

## What to do

1. **The covered digits.** `wsprexit`, `ft8exit`, `js8exit`, `textexit` (and likely `wsprback`) fail panelsim's covered-text check: the S-meter scale's ticks (`pmr171_mainview_glue.c` about line 248) draw over the top line's digits, because `uncover()` draws the scale twice on the way back from a decoder screen. Make the way back draw what a normal start draws, once. Don't loosen the check.
2. **The link.** `PMR171_PROJECT_URL` in `pmr171_release.h` becomes `github.com/picocryptfan/openpmr`; keep the two-line split only if it still needs it. `ui_driver.c` calls `strrchr`: include `<string.h>` there if it isn't already, after the UHSDR headers (`docs/working.md`, the bool order rule).
3. **The start-up expectations.** `startup` and `startfail` fail on the boot screen's changed text. `tools/panelsim/check.py`'s `check_startup` reads its expectations from a doc ("start-up 20 commands from the doc"): find it and update it to the title OpenPMR, the version line and the link.
4. **Panelsim**: rc 0, 46/46, through `tools/capped.sh`.
5. **The full checks, handed back running.** Write a chain script in `$CLAUDE_JOB_DIR/tmp/w5-run/` that runs, in order and one at a time, `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx`, `both`, `tools/check-pmr171-layout.sh` on each pmr171 ELF, and `make -s -C firmware check test` through `tools/capped.sh`, and appends one line per step to `sum.txt` (rc, warnings, bool order failing count, layout's bank 1 free), then `done`. Start it with `setsid -w nohup`, in a process group of its own, and hand back with its pid. Don't wait for it.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/w5-*`, never `/tmp`. Every test, simulator and runner through `tools/capped.sh`.

Commit and push after each fix, in both repositories where both change.

## Report

Add a section "wspr-exit-5" to `docs/reports/wspr-exit.md`, at most 8 lines: item 1's cause and fix, items 2 and 3, panelsim's result, the chain's pid and summary file. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.

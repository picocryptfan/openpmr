# covers: no text covered by a later draw, then the covered-text check fails scenes again

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard: about 3 for reading, 17 for the code, tests and pictures, 5 for the checks, the last 5 for the report. Items in priority order; stop an item that grows past 6 calls and put it in Next. Written 2 Dec 2026 10:44 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/covers`, branch `covers` in both repositories (main and fork from the trunks with `set-fix` and `web-settings` merged; merge check 8 may be running on them in `~/Work/pmr171-open-source`). Read `docs/reports/set-fix.md` (37 lines: the covers it lists and its Next) and `COVERED_FAILS` in `tools/panelsim/check.py`. Run panelsim once first (as below) and keep its "text later covered" list: that is the work.

## What to do

1. **Start-up rows** (report Next 2): the rects in the start-up screen code (`ui_driver.c` near `Pmr171_StartupLine`) at the font's 16 rows; the "firmware changed" line clear of the GPLv3 line.
2. **Main view step text** (Next 3): "STEP 500 Hz" at 148,55 runs under the S label at 249 on every main-view scene. Keep the mockup's places (`docs/screen-mockup.html`, search `STEP`): shorten the box to its text, or end the S label's window at the step's edge; nothing moves on screen.
3. **The rest of the list** (Next 4): the apps grid tile, key bar fills, vswr and linked covers, each fixed where it is drawn.
4. **JS8 clipped row** (Next 5): read `js8sel.png`; the selection must sit on a row ending in "…" with the full text on the bottom line; change the turn count if not.
5. When the list is empty: `COVERED_FAILS = True` in `check.py`, so a cover fails its scene again.

## Leave alone

As `docs/briefs/set-fix.md`'s Leave alone (the keys and every press and hold, the fonts, the store, start-up code beyond the start-up screen's draws, the TX path). The settings pages and the fork's menu table (`settings-ids` is working there). No PNGs or photos committed. Scratch files under `$CLAUDE_JOB_DIR/tmp/cv-*`.

## Checks

Before panelsim, the host suite or the ARM build, wait for any merge check in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` (repeat once if it times out). Then: panelsim `check.py` all scenes pass with no new fork warning and, after item 5, no cover; the mockup render passes; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, with the free bytes from `tools/check-pmr171-layout.sh`; `make -s -C firmware check test` once. Run each in the foreground with a `timeout` under 590 s per call, or detached and waited with `timeout 590 tail --pid` in later calls; never hand back with one still running. Write each checks line only from a finished log.

## Report

`docs/reports/covers.md`, at most 25 lines: each item with commits, the covers before and after (counts and names), the pictures compared, free bytes, Next. Branch pushed in both repositories. Hand back at most 5 lines.

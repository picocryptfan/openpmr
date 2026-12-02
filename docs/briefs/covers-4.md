# covers-4: the links strip's width, the vswr marker on 2 m, the picture check

Agent: pmr171-dev, Sonnet (small text and scene edits, a picture check). Call budget 22, hard: about 3 for reading, 10 for the edits, 5 for the checks, the last 4 for the report. Written 2 Dec 2026 17:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/covers-4`, branch `covers-4` in main and in the fork (`uhsdr/`). Read `docs/reports/covers-3.md` (40 lines). Search the fork and `docs/screen-mockup.html` for the strings you change; don't read whole files.

## What to do

1. **Links strip:** its second line runs past the screen's right edge. Shorten it to fit 320 px at its font (covers-3 suggests "One tunes at a time; radio keys work."), the same text in the fork and in the mockup's `vLinks`.
2. **vswr on 2 m:** add a panelsim scene for the vswr view on a 144 MHz band and check the "marker 144.xxx.xxx" text doesn't run into "no sweep run" (covers-3 says it may start at x 172). Move or shorten it if it does, in both.
3. **Pictures:** compare panelsim's main, linked and FT8 pictures with `node tools/mockup-shot.js`'s for the same scenes, by eye (Read the PNGs). List each difference you see in a line; fix only text position or wording differences, and list the rest for the coordinator.

## Leave alone

`firmware/`, the store (`misc/v_eprom/`), the keys, the TX path, `tools/swd/`. No device. Scratch files under `$CLAUDE_JOB_DIR/tmp/c4-*`. PNGs are never committed.

## Checks

By-name host tests any time. Panelsim, the mockup render and the ARM build wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those checks listed as not run. Then panelsim `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh` on its ELF for the free bytes. No `make check test` (the coordinator's merge check runs it). Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/covers-4.md`, at most 20 lines: each item with commits, the picture differences, free bytes, Next. Branches pushed in both repositories. Hand back at most 5 lines.

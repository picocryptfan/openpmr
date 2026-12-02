# covers-3: the key bar at the mockup's rows, the links lines at 16 px, the last covers, the check failing again

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard: about 3 for reading, 16 for the code, tests and pictures, 5 for the checks, the last 6 for the report. Stop an item that grows past 6 calls and put it in Next. Written 2 Dec 2026 11:47 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/covers-3`, branch `covers-3` in both repositories (main c3b138c, fork d5bf217c: the trunks with `covers` and `settings-ids` merged; merge check 9 is running on them from 11:46 UTC). Read `docs/reports/covers.md` (its Next is your list) and the mockup's `drawBar`, `vLinks` and `vLinked` in `docs/screen-mockup.html` (search, don't read whole).

## The coordinator's layout call (from the mockup, which the owner wants built exactly)

- **Key bar:** the mockup draws it at rows 224-239, 16 rows, text baseline 237 (`drawBar`: `R(0,224,W,16,...)`). The radio's bar moves there from 228-239, and every view's bottom lines end at row 223. Nothing else moves unless it overlapped row 224-227.
- **Links and linked bottom lines:** the mockup puts two lines in a 24-row strip at 204, which the 16-row font can't fit. On the radio they become two 16-row lines at 192-223; change the mockup's `vLinks` and `vLinked` the same way (strip at 192, 32 rows) so the two match, and check nothing of theirs above 192 is then covered. Keep the font: no new font sizes.

## What to do

1. The key bar as above (Next 1); then the links and linked lines (Next 2).
2. "B 14.003.000" under the popup's fill and "Starting up" under the main strip (Next 3), each at its draw.
3. The vswr marker for a VHF/UHF band (Next 4): add a vswr scene on 144 MHz to panelsim if one is cheap, else read the draw's widths and say.
4. When the list is empty: `COVERED_FAILS = True` in `tools/panelsim/check.py`. If covers remain, leave it False and name them in Next.

## Leave alone

As `docs/briefs/set-fix.md`'s Leave alone (the keys and every press and hold, the fonts, the store, start-up code beyond the start-up screen's draws, the TX path). The settings pages and the fork's menu table. No PNGs or photos committed. Scratch files under `$CLAUDE_JOB_DIR/tmp/c3-*`.

## Checks

By-name host tests run any time. Panelsim, the mockup render, the ARM build and `make check test` wait for merge check 9's lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those checks listed as not run. Then panelsim `check.py` all scenes pass with no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, with the free bytes from `tools/check-pmr171-layout.sh`; `make -s -C firmware check test` once. Run each in the foreground with a `timeout` under 590 s per call, or detached and waited with `timeout 590 tail --pid` in later calls; never hand back with one still running. Write each checks line only from a finished log.

## Report

`docs/reports/covers-3.md`, at most 25 lines: each item with commits, the covers before and after (counts and names), the pictures compared with the mockup's (main, links, linked, one decoder view), free bytes, Next. Branch pushed in both repositories. Hand back at most 5 lines.

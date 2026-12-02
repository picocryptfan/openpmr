# layouts-2: the 2/5 and 1/2 layouts crash in panelsim

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 22, hard: about 4 for reading, 12 to find, fix and test, 2 for panelsim, the last 4 for the report. Written 2 Dec 2026 05:29 UTC by the coordinator. Both repositories, no ARM builds (the coordinator's merge check builds), no device calls. `mockup-chan` works beside you on `docs/screen-mockup.html` only: leave the mockup alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/layouts-2`, branch `layouts-2` in both repositories, from the trunks with layouts and chan-list-2 merged (main e2d851c, fork c933a68a; not yet pushed to master or pmr171, which is fine). Read `docs/reports/layouts.md` first.

## The fault

panelsim `check.py` on this merge (05:27 UTC): 23/25 scenes pass; `l25` and `l12` (the 2/5 and 1/2 layouts, new with layouts) fail with "qemu: uncaught target signal 11 (Segmentation fault)". The layouts job never ran panelsim, so the crash is most likely in its fork change (99c697a3: the geometry table, buffers, the waterfall line repeat) and could crash the radio too. 1/3 (`main`), `wf` and `spec` pass.

## What to do

1. Find the cause (a core or gdb backtrace on the sim build, or reading the layout code against the scene): say the function, the buffer and the index. Fix it so every buffer and line index stays in bounds for all five layouts, by the geometry table, not a special case for two rows.
2. A host or panelsim check that would have caught it, if cheap (for example an assert of the rows against the buffer sizes for each layout).
3. panelsim `check.py` once at the end, all 25 scenes (detached, waited with `timeout 590 tail --pid`, allow two waits). Look at `l25` and `l12` pictures against the mockup's 2/5 and 1/2 steps and list what differs. By-name host tests for what you touch; no full suite.

## Leave alone

The keys, the channels list, the scan, SET rows, the web app, the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path, the mockup. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers. Scratch files under `$CLAUDE_JOB_DIR/tmp/lay2-*`.

## Report

`docs/reports/layouts-2.md`, at most 25 lines: the cause, the fix with commits, the check, panelsim's count, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.

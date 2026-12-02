# freedv-screen-2: build and check the FreeDV screen; keep stored mode ticks where they were; the JS8 loose ends

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 4 for reading, 22 for the fixes, tests, builds and pictures, 7 for the checks, the last 7 for the report. Items in priority order. Written 2 Dec 2026 09:16 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/freedv-screen`, branch `freedv-screen` in both repositories (main f3c8615, fork 6eff3da5: the first job's code, written but never compiled for the ARM or run in panelsim). Read `docs/reports/freedv-screen.md` (all of it, 20 lines: what's written, what UHSDR gives, Next) and `docs/briefs/freedv-screen.md` lines 15-20 (the spec). Then go straight to item 1; read code only where an error or a check points.

## What to do

1. **The stored mode ticks keep their meaning.** The first job put FreeDV's bit at 5 in the MODE mask (store id 553), so a mask an older image stored reads shifted (RTTY's tick lands on FreeDV, and so on). Keep every older mode's bit where it was and give FreeDV the next unused bit; the list's order (FreeDV after FM) is a separate table from the bit numbers. Host test: the masks 0x1FF and one with RTTY off, stored by the older image, give the same modes on as before; say what FreeDV's tick is after such a mask (and why that is right for the owner, who has a stored mask).
2. **panelsim**: wait for the merge check in the same command first (`flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`; one call, then go on; do not wait twice). Then `python3 -I tools/panelsim/check.py`: fix what doesn't compile or fails, all scenes pass. Look at the fdv, fdvns, fdvtx and modes scenes against the mockup's (`timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/fs2-mock`: mockup_fdv, _fdvns, _fdvtx, _fdvset, _modes) and name, for each scene, what in it shows its state (SYNC green, "no sync" dim, TX red; ten rows in the Modes list).
3. **The ARM builds**: `tools/build-uhsdr.sh firmware-pmr171-rx` and `firmware-pmr171` (they wait on the build lock), each with its layout line and free bytes; fix what doesn't compile, minimally. Then `make -s -C firmware check test` once (detached, waited with `timeout 590 tail --pid`).
4. **JS8 loose ends** (mode-screens Next 1 and 3): a panelsim scene with the selection on a clipped JS8 row (the bottom line shows its full text); check whether a list redraw replaces a glue message on the bottom line, and fix it if so.

## Leave alone

As `docs/briefs/freedv-screen.md` says: every other press and hold; the main view; `tools/fonts/` and `pmr171_font_tables.*`; the store's layout (ids and sizes; item 1 changes only which bit means which mode) and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT (FreeDV's sending state is drawn, never started). Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Headers with `<stdbool.h>` after UHSDR's. New glue calls panelsim links get stubs in `tools/panelsim/main/stubs.c`. Scratch files under `$CLAUDE_JOB_DIR/tmp/fs2-*`.

## Report

Rewrite `docs/reports/freedv-screen.md`, at most 30 lines: each item with commits and tests (by name, with counts), what each FreeDV scene shows, the values UHSDR doesn't give, settings rows with nothing behind them, both images' free bytes, what still differs from the mockup, Next. Write each checks line only from a finished log. Branch pushed in both repositories. Leave no process running. Hand back at most 5 lines.

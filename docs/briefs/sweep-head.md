# sweep-head: the SWR sweep screen's head text overlaps, and its 1.5 axis label is cut

Agent: pmr171-dev, Opus high (fork screen code). Call budget 18, hard: about 4 for reading, 8 for the fix and the mockup, 3 for the checks, the last 3 for the report. Written 3 Dec 2026 02:12 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/sweep-head`, branch `sweep-head` in main and in the fork (`uhsdr/`), from master 62c232d (local commits not yet on origin's master; your branch push carries them) and fork c71d7f17. Read `swr_graph` and `swr_bottom` in the fork's `mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c` (about lines 415-535), the mockup's `vSwr` (`docs/screen-mockup.html` lines 478-484), and how `Pmr171Font_Width` and the F10, F11 and F11B fonts are sized (`pmr171_font.h`, `pmr171_font_tables.h`). Search, don't read whole files.

## Why

Merge check 14 failed on panelsim: scenes `vswrdone` and `vswrlive` fail with `text 'at 14.175.000' at 72,29 (109x16) covered in part at 175,31 by a draw in x 174-319 y 16-51`. The panel's F11 is wider than the mockup's 14 px font, so the left "at <frequency>" line (from x 72) runs into the right-hand "marker <frequency>" / "SWR <value>" block, whose clear starts at x 173. Also the y-axis label 1.5 shows as "1." (right-aligned at x 20 in F10, cut at the panel's left edge).

## What to do

1. **Head:** both head rows fit with no overlap on every band the sweep can run, 160 m to 70 cm (3-digit MHz included: "at 432.175.000" and "marker 432.290.000"), keeping the mockup's words where they fit. Your choice of the least change (for example the marker line in F10, or the clear split by row and clamped to the left text's end): say which and why. The mockup's `vSwr` follows the fork, so they say the same. Add or extend a scene so a 2 m or 70 cm finished sweep is drawn (the `vswr2m` scene shows no sweep today).
2. **Axis label:** 1.5 reads in full, as the mockup shows, without moving the grid.

## Leave alone

The sweep engine, the policy, txprotect and their glue's keying (`pmr171_swrsweep_glue.c`: read only), the TX path and PTT, the store, sectors 0, 14, 15, the serial EEPROM, `tools/swd/`. No device. Another job, tuner, works in `firmware/tuner/` and `firmware/oproto/`. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/sh-*`. PNGs are never committed.

## Checks

Panelsim, the mockup render and the ARM build each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Panelsim `check.py` (a `timeout` of 590 s): every scene passes, no covers, no new fork warning; Read `vswrdone` and the new 2 m or 70 cm scene by eye against `node tools/mockup-shot.js`'s `mockup_vswr.png`. Then `tools/build-uhsdr.sh firmware-pmr171-rx` with `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file). Each in the foreground with a `timeout` above its length. Commit and push, the fork first.

## Report

`docs/reports/sweep-head.md`, at most 12 lines: the fix chosen and why, commits, scenes passing (count), what still differs from the mockup. Branches pushed. Hand back at most 4 lines.

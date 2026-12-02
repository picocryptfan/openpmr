# labels-over: the spectrum's labels typed over the grid with no box; the scan alert's frequency

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 24, hard: about 4 for reading, 12 for the code, tests and pictures, 3 for the checks, the last 5 for the report. Items in priority order. Written 2 Dec 2026 06:49 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/labels-over`, branch `labels-over` in both repositories (main 310e7a3, fork 9e98889b: the layouts-3 trunks with `scan-fix` and `modes-set` merged). Read `docs/reports/layouts-3.md` (lines 10-27: the alert drawn with `Pmr171Font_PrintOver()` after each scope update, the repaint of its box, Next 2) and item 3 of `docs/reports/scan-fix.md` first.

## Why

The owner (2 Dec 2026 05:51 UTC, on image U): "It would also look nicer if the overlay text I showed you didn't lay a black box. Just typed over the gridspace of the spectrum." layouts-3 did that for the alerts; the edge labels (14.054, 14.102) and the dB label still sit on a box that cuts the trace. Their photo of the main view in AM, local only (look, never copy or commit it): `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/2c272050-image.jpg`: "3.504" on a dark box over the trace at the spectrum's lower left, a small amber mark beside it.

## What to do

1. **The edge labels and the dB label** typed over the grid as the alerts are (`Pmr171Font_PrintOver()`), redrawn after each scope update so the trace doesn't wipe them, and an old label's pixels cleared when its text changes (the alert's repaint path, if it fits). Pictures: main, split, spec, l25, l12 against the mockup's `vMain`. Say what the small amber mark is; change it only if it's a leftover.
2. **The frequency in the scan alert** (scan-fix item 3), as the mockup's scan alert shows it, if the mockup has one; else the scan's current frequency after its direction. Host test in test_chanui if chanui gains the value.

## Leave alone

The mode screens (`pmr171_uimodes_glue.c`, `pmr171_js8_ui.c`: `mode-screens` is re-laying them), the keys and their map, every press and hold; `tools/fonts/` and `pmr171_font_tables.*` (`fonts-bank2`); the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Any header with `<stdbool.h>` goes after UHSDR's headers. If a new glue call is linked by panelsim, add its stub to `tools/panelsim/main/stubs.c`. Scratch files under `$CLAUDE_JOB_DIR/tmp/lo-*`.

## Checks

A merge check may be running on this machine: before panelsim, wait for it in the same command (`p=$(pgrep -f merge-check.sh | head -1); [ -n "$p" ] && timeout 590 tail --pid=$p -f /dev/null`). panelsim `check.py` all scenes pass; host tests by name (test_chanui, test_mainview if touched). No ARM build, no full suite: the coordinator runs them in the merge check. Write each checks line only from a finished log. Leave no process running.

## Report

`docs/reports/labels-over.md`, at most 25 lines: each item with commits and tests (by name, with counts), what the amber mark is, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.

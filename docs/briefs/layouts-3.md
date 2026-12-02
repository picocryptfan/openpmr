# layouts-3: the top panel a third of the screen, 2/5 by default, alerts in the top panel

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 32, hard: about 5 for reading, 16 for the code, tests and mockup, 5 for panelsim and pictures, the last 6 for the report. Items in priority order. Written 2 Dec 2026 05:48 UTC by the coordinator. Both repositories, no ARM builds, no device calls. A merge check runs on this machine until about 06:16 UTC: until its log `~/Work/pmr171-open-source/build/merge-check.txt` ends with `DONE`, run only host tests by name (no panelsim, no full suite); panelsim once after. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/layouts-3`, branch `layouts-3` in both repositories, from the trunks with layouts, layouts-2, chan-list-2 and mockup-chan merged (main cc6105d, fork e1435cd7; not yet pushed to master or pmr171, which is fine). Read `docs/reports/layouts.md` and `docs/reports/layouts-2.md` first.

## The owner (2 Dec 2026 about 05:46 UTC, looking at image U)

"The lettering alert needs to stick in the empty space above the spectrum. So it doesn't get cut off. And for the radio to be really comfortable to read I think the top information panel needs to be 33% of the screen, and the spectrum waterfall likely needs to be 2/5ths. But with the option for 1/2."

Their photo, local only (look, never copy or commit it): `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/918e632c-image.jpg`. The coordinator sees: the yellow scan alert "SCAN band down" drawn at the spectrum's top left, where the trace crosses it and cuts letters out; the top panel (status line, frequency, B line with STEP and the S reading) ends about a third of the way down already, judged by eye.

## What to do

1. **The top panel is a third of the screen** (80 of 240 rows) on the main view in every layout; the spectrum and waterfall share the rest. Lay the panel's lines out to fill it evenly at today's sizes (the frequency stays its size; nothing cut or overlapping).
2. **Alerts in the top panel:** the channels and scan line (`pmr171_chanui_glue.c`, `CUI_C_SCAN` yellow, and the other kinds it draws on the main view) and the short notes such as "Muted: hold AF" go on a line inside the top panel, below the B line, that the spectrum never draws over. Keep each alert's colour. If nothing shows, the line is blank.
3. **2/5 by default:** the spectrum takes 2/5 of the area below the panel, the waterfall the rest; the display key (NR hold) still steps through all five layouts, with 1/2 next after 2/5. Config id 561's default becomes 2/5; no new config ids. Say what a stored value from an older image reads as.
4. **The mockup** (`docs/screen-mockup.html`): the same panel height, alert line and default, so it matches the radio.
5. panelsim `check.py` after `DONE`: all scenes pass; look at `main`, `l12` and a scanning scene (add one if cheap) against the mockup; list what differs.

## Leave alone

The keys and their map, every press and hold (the owner, 2 Dec 2026: no more changes to holds), the channels list's own screen, the scan engine, SET rows except 561's default, the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Any header with `<stdbool.h>` goes after UHSDR's headers. Scratch files under `$CLAUDE_JOB_DIR/tmp/lay3-*`.

## Report

`docs/reports/layouts-3.md`, at most 30 lines: each item with commits and tests (by name, with counts), the panel's rows and line positions, where alerts go, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.

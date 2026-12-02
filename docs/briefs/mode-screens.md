# mode-screens: the mode screens' top strip back, nothing cut or overlapping

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 5 for reading, 20 for the code, tests and pictures, 7 for the checks, the last 8 for the report. Items in priority order. Written 2 Dec 2026 06:42 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop. The owner is walking through the modes on the radio now: more notes may come to you as messages; fold them in as items.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-screens`, branch `mode-screens` in both repositories (main 310e7a3, fork 9e98889b: the layouts-3 trunks with `scan-fix` and `modes-set` merged, whose glue no ARM build has compiled yet). Read the mockup's `vDec`, `vFt8`, `vJs8` and `strip()` in `docs/screen-mockup.html` (about lines 340-420) and `text()`, `bar_draw()`, `dec_strip()` and the decoder screen's rows in `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uimodes_glue.c`, and `strip()` in `pmr171_js8_ui.c`, first.

## The owner (2 Dec 2026 about 06:35-06:45 UTC, image U)

"in the modes like cw, ft8,etc we lose the top information bar with the font increase. so you can't tell what mode your in or time or bandwidth etc. and the other details you had before on the artifact display" and "Yeah those pages need to be worked."

Their photos, local only (look, never copy or commit them), in `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/`: `2c579732-image.jpg` CW, `2c272050-image.jpg` the main view in AM (their reference for a good top bar), `7446ba4b-image.jpg` RTTY, `ee3a4b08-image.jpg` BPSK31, `657ac417-image.jpg` FT8, `f651c937-image.jpg` JS8. The coordinator sees: on every mode screen the strip is an empty band; the stats line ("No CW heard", "45.45 Bd 170 Hz shift", "BPSK31") lies over the bottom of the waterfall band; the decoded lines overlap each other; the key bar is one row of coloured dots at the bottom; FT8 and JS8 have no strip, an orange line at the top, an amber smear under "(none yet)" in the QSO pane, and JS8's bottom line is cut ("no replie").

## The cause found so far

`text()` (`pmr171_uimodes_glue.c` about line 77, and the same function in `pmr171_js8_ui.c`) returns without drawing when the text's top is above row 0. The strips print at baseline 11 in `P171_FONT_14`, whose ascent is more than 11 since fork c72f24a9 raised these screens' text from 10/11 px to 13/14 px, so the strip is filled and its text dropped. The other rows were placed for the old sizes, hence the overlaps and the covered key bar. Confirm, then:

## What to do

1. **A check that catches dropped or clipped text:** panelsim (or the host build of `text()`) counts prints refused or cut, and `tools/panelsim/check.py` fails a scene that has any, and fails if a scene's key bar is not drawn in full. Run it on every scene before the fixes and say which scenes it catches.
2. **The decoder screen (CW, RTTY, PSK; the mockup's `vDec`)**, laid out for 14 px text as the mockup shows it: the strip (VFO, mode, width, AFC, NR/NB, the clock on the right), the big frequency, the S label, the waterfall band, the stats line, the decoded lines at the 14 px line height, the key bar in full. Nothing overlapping. If the mockup's own rows don't fit 14 px, change the mockup's rows to the radio's so the two stay the same.
3. **FT8 and JS8 (`vFt8`, `vJs8`)**: the mockup's strip (FT8: mode, frequency, RX/TX, even/odd, seconds left, sort; JS8 as `vJs8`), the slot progress line under it (say what the orange line at the top is now), the list header and panes, the bottom line not cut, the key bar in full; the smear in the QSO pane gone.
4. **Every other scene** item 1's check flags: fix it, or list it in Next if it's large.
5. If calls remain: the decoder screen's waterfall band looks blocky on the radio; say whether that matches the mockup's zoomed band, change nothing there.

## Leave alone

The keys and their map, every press and hold (the owner: no more hold changes); `modes-set`'s settings panels except their placement if item 1 flags them; the main view and `firmware/mainview/`; `tools/fonts/` and `pmr171_font_tables.*` (`fonts-bank2` is moving the font tables); the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Any header with `<stdbool.h>` goes after UHSDR's headers. If a new glue call is linked by panelsim, add its stub to `tools/panelsim/main/stubs.c`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ms-*`.

## Checks

A merge check may be running on this machine: before panelsim, the full host tests or the ARM build, wait for it in the same command (`p=$(pgrep -f merge-check.sh | head -1); [ -n "$p" ] && timeout 590 tail --pid=$p -f /dev/null`). Then: panelsim `check.py` all scenes pass; host tests by name while you work, `make -s -C firmware check test` once at the end (detached, waited with `timeout 590 tail --pid`); one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx` (it waits on the build lock), which compiles `scan-fix`'s and `modes-set`'s glue for the first time: if they fail to compile, fix it minimally and say so. Write each checks line only from a finished log. Leave no process running.

## Report

`docs/reports/mode-screens.md`, at most 30 lines: the cause, each item with commits and tests (by name, with counts), what item 1's check caught, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.

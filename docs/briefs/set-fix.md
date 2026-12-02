# set-fix: the SET page's rows whole, no main-view redraw over a popup, a check for both

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 34, hard: about 4 for reading, 18 for the code, tests and pictures, 6 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 09:41 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/set-fix`, branch `set-fix` in both repositories (main 95292e9, fork f124df22: the trunks with `freedv-screen` merged; merge check 7 is running on them in `~/Work/pmr171-open-source`). Read `docs/reports/mode-screens.md` (its item 1: the check for prints refused or cut, and how check.py runs it) first, then `pop_frame()` and `panel_row()` in `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uikeys_glue.c` and the mockup's SET page and `drawPop` in `docs/screen-mockup.html` (search `SET` and `function drawPop`).

## What the coordinator saw (panelsim `set.png` and `modes.png`, the same on master before freedv-screen)

- **SET page:** the rows sit closer than the 14 px font's line height, so each row's background cuts the one above ("Key" reads "Kev"), and the list runs past its area: Region and a cut "Cl..." row lie over the help line. The mockup shows 11 rows (Brightness to TX range) with nothing cut.
- **Modes list (and likely every popup over the main view):** the S label's redraw paints its black box over the popup's right side, from about x 248 to the edge, so the title's hint reads "MODE" instead of "MODE ticks" and the amber title bar stops short.

## What to do

1. **A check for text later covered:** panelsim records each print's box; at a scene's end, a text box partly painted over by a later draw (not wholly cleared, which is a redraw) fails the scene, naming the text and the drawing that covered it. Run it on all scenes before the fixes and list what it catches.
2. **The SET page:** rows at the font's line height, the list scrolling inside its area above the help line (the selected row kept in view), nothing cut, as many rows as fit. If the radio has rows the mockup lacks (Region, Clock), add them to the mockup's SET page so the two match; `node tools/mockup-shot.js` must still draw every scene with no script error.
3. **Popups over the main view:** while a popup is up, no main-view part (S label, meter, clock, strip) draws inside the popup's box; when it closes, what it covered is redrawn. Check modes, apps, set, links and any popup scene.
4. **Every other scene** item 1 flags: fix it, or list it in Next if large.
5. **The JS8 scene with the selection on a clipped row** (freedv-screen's Next 4): add it to panelsim, passing.

## Leave alone

The keys and their map, every press and hold (the owner: no more hold changes); the FreeDV screen's layout; `tools/fonts/` and `pmr171_font_tables.*`; the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Any header with `<stdbool.h>` goes after UHSDR's headers. If a new glue call is linked by panelsim, add its stub to `tools/panelsim/main/stubs.c`. Scratch files under `$CLAUDE_JOB_DIR/tmp/sf-*`.

## Checks

Before panelsim, the host suite or the ARM build, wait for merge check 7 in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` (repeat once if it times out). Then: panelsim `check.py` all scenes pass with no new fork warning (a new warning fails the main build); host tests by name while you work; at the end one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx` (it waits on the build lock), with the free bytes from `tools/check-pmr171-layout.sh`, and `make -s -C firmware check test` once, detached and waited with `timeout 590 tail --pid`. Write each checks line only from a finished log. Leave no process running.

## Report

`docs/reports/set-fix.md`, at most 25 lines: each item with commits and tests (by name, with counts), what item 1's check caught, what still differs from the mockup (with the pictures compared), free bytes, Next. Branch pushed in both repositories. Hand back at most 5 lines.

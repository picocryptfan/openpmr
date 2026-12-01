# ui-fix-apps: the apps grid, linked view, SET, Links and VSWR as the mockup shows them

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 36, hard: about 5 for reading, 20 for code, tests and pictures, 5 for the checks, the last 6 for the report. Items in priority order. Written 1 Dec 2026 21:45 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image). `ui-fix-modes` runs beside you on `pmr171_uimodes_glue.c` and UHSDR's spectrum code: leave those alone.

## Why

`docs/reports/ui-pictures.md` (pictures `build/panelsim/cmp_<scene>.png`; the mockup is `docs/screen-mockup.html`, the owner's: "exactly as you showed me in the artifact"). Also: the SET and Links scenes still show the apps grid with "No app with that number on this page" after that job's knob-then-press fix (the coordinator looked at both pictures), so neither screen has been seen.

## Read only

The report's items 1, 2, 5 and 6. `docs/reports/ui-apps.md`. In the fork: `drivers/pmr171/pmr171_uiapps_glue.c`, `pmr171_font.h` (fonts-2's sizes, P171 Mono). `tools/panelsim/main/sim_main.c` (`ui_scene`) and `scene.c`.

## What to do

1. **SET and Links scenes:** enter each screen the way the radio does (find why the knob and press didn't), look at both pictures, list their differences.
2. **Linked view:** the big frequency at the mockup's size (fonts-2's large P171 Mono), the S-meter and AF bars under it, the mode at the strip's right, the key line.
3. **Apps grid:** the tile code at the mockup's size and weight, the tile number's size, the key line for the first 5 s after opening, the page text right-aligned beside the clock.
4. **The clock:** whether our screens draw the strip's clock on the radio (the sim has no RTC); if they don't, draw it the way the main view does.
5. **VSWR:** the slots line under the graph.
6. **SET:** TX range Regional with no region picked shows "no region: TX refused" on the Region row (the code refuses every TX then: `txpolicy.c` 115-117, kept so).
7. **SET and Links differences** from item 1, as calls allow.
8. **Pictures again:** `check.py` then `compare.py`; look at each of your screens' pictures yourself and list what still differs.

## Leave alone

`pmr171_uimodes_glue.c`, `ui_spectrum.c`, `ui_lcd_hy28.c`, the panel DMA, `firmware/txpolicy/`. No TX path beyond item 6's text. No device calls. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Checks

On the final commits: panelsim `check.py` all scenes pass; and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/fixapps-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/fixapps-checks.log` (only if you changed `firmware/`).

## Report

`docs/reports/ui-fix-apps.md`, at most 25 lines: each item with commits, what still differs, Next. Branch `ui-fix-apps` pushed in both repositories. Hand back at most 5 lines.

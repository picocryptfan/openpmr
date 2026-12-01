# ui-fix-modes: the text and FT8 screens as the mockup shows them

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 36, hard: about 5 for reading, 20 for code, tests and pictures, 5 for the checks, the last 6 for the report. Items in priority order. Written 1 Dec 2026 21:45 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image). `ui-fix-apps` runs beside you on `pmr171_uiapps_glue.c` and the panelsim SET and Links scenes: leave those alone.

## Why

`docs/reports/ui-pictures.md` (pictures `build/panelsim/cmp_text.png`, `cmp_ft8.png`; the mockup is `docs/screen-mockup.html`, the owner's: "exactly as you showed me in the artifact"): UHSDR's scope and waterfall draw over both screens, and parts of each are missing.

## Read only

The report's items 3 and 4. `docs/reports/ui-modes.md`. In the fork: `drivers/pmr171/pmr171_uimodes_glue.c`, and in `drivers/ui/ui_spectrum.c` how the main view already keeps UHSDR off its own areas (search `Pmr171`); the panel DMA's wait (`PMR171_SPI_WAIT`) before any area is cleared.

## What to do

1. **No UHSDR draws over our screens:** while the text or FT8 screen is up, UHSDR's scope and waterfall don't draw (one check in UHSDR's spectrum code, the same way the main view keeps UHSDR off its areas), and the screen is cleared once on entry, after any panel DMA run ends. Back on the main view they draw again.
2. **FT8:** the "TX even: off" line, the key line at the bottom, the QSO column as the mockup's ("(none yet)" alone).
3. **Text screen:** the VFO line's S-meter figure; AFC only if a decoder reports one (else leave it out and say so); 10 rows as the mockup if they fit at fonts-2's sizes.
4. **The small spectrum** on the text screen from UHSDR's FFT data, if calls are left.
5. **Pictures again:** `~/Work/.venv/bin/python -I tools/panelsim/check.py` then `compare.py`; look at `cmp_text.png` and `cmp_ft8.png` yourself and list what still differs.

## Leave alone

`pmr171_uiapps_glue.c`, `ui_lcd_hy28.c`, the panel DMA. No TX path. No device calls. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Checks

On the final commits: panelsim `check.py` all scenes pass; and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/fixmodes-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/fixmodes-checks.log` (only if you changed `firmware/`).

## Report

`docs/reports/ui-fix-modes.md`, at most 20 lines: each item with commits, what still differs, Next. Branch `ui-fix-modes` pushed in both repositories. Hand back at most 5 lines.

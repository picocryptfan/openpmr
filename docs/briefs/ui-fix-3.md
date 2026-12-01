# ui-fix-3: the text and FT8 screens' last differences from the mockup, the small spectrum, the early boot screen

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 36, hard: about 5 for reading, 20 for code, tests and pictures, 5 for the checks, the last 6 for the report. Items in priority order. Written 1 Dec 2026 23:00 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image). `js8-rx` runs beside you and adds a JS8 screen in its own file, with a small hook in `pmr171_uimodes_glue.c`: keep your changes there to the text and FT8 screens' own functions.

## Why

`docs/reports/ui-fix-modes.md` (Still differs, Next), `ui-fix-apps.md` (item 13), `boot-screen.md` (What still differs). The mockup is `docs/screen-mockup.html`, the owner's: "exactly as you showed me in the artifact".

## Read only

Those three reports' named parts. In the fork: `drivers/pmr171/pmr171_uimodes_glue.c` (the text and FT8 screens), `drivers/ui/ui_spectrum.c` (`UiSpectrum_RedrawSpectrum`, `Pmr171UiModes_Up()`'s check), `pmr171_boot_screen.h`, the model table the start-up screen uses (`boot-screen`'s commit 79c71c21). `tools/panelsim/` (`check.py`, `compare.py`).

## What to do

1. **The small spectrum on the text screen:** split `UiSpectrum_RedrawSpectrum` into its data work (the FFT and the waterfall lines, kept running) and its draws (skipped while `Pmr171UiModes_Up()`); then draw the centre eighth of `sd.waterfall`'s lines into the mockup's strip (0-320 by 40-80) with the passband edges in amber, in place of "Spectrum: in a later image". The main screen's spectrum and waterfall stay exactly as they are: no extra time per frame on it (say how you checked).
2. **Text screen's strip:** the filter width ("800"), AFC and the clock, as the mockup and the main view draw them; the S-label at 15 px; the key line shows the keys, with any message on its own line.
3. **FT8 screen:** the strip clock; the key line as the mockup's ("press answer", "MENU CQ") only for what this image does; anything it can't do yet stays off the line.
4. **Linked view:** the first note line wraps inside the screen.
5. **The early boot screen** (`pmr171_boot_screen.h`, about line 36): the model from the same table as the start-up screen, never "PMR-171" hard-coded.
6. **Pictures again:** `check.py` then `compare.py`; look at the text, FT8, linked and startup pictures yourself and list what still differs.

## Leave alone

`pmr171_uiapps_glue.c` beyond item 4, `ui_lcd_hy28.c`, the panel DMA, the store, `firmware/txpolicy/`, any JS8 file. No TX path. No device calls. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Checks

On the final commits: panelsim `check.py` all scenes pass; the changed fork files with `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` as `boot-screen` did; and, only if you changed `firmware/`, detached: `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/uifix3-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/uifix3-checks.log`.

## Report

`docs/reports/ui-fix-3.md`, at most 25 lines: each item with commits, what still differs, Next. Branch `ui-fix-3` pushed in both repositories. Hand back at most 5 lines.

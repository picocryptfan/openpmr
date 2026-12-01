# boot-screen: our own start-up screen, in the mockup and on the radio

Agent: pmr171-dev, Opus xhigh (a design, and code that runs on the radio). Call budget 34, hard: about 6 for reading, 6 for the mockup, 14 for the code and pictures, 3 for the checks, the last 5 for the report. Written 1 Dec 2026 21:58 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image).

## Why

The owner, 1 Dec 2026: "when will we fix the boot screen? Make it our own". Today it's UHSDR's: `UiDriver_StartUpScreenInit` (fork `drivers/ui/ui_driver.c`, about line 6199), centred cyan and white text on black, and `Pmr171_StartupExpected`'s red warning lines. The mockup (`docs/screen-mockup.html`, the owner's: "exactly as you showed me in the artifact") has no start-up screen.

## Read only

`STYLE.md` in `~/claude-guides/claude-style-guide` (in full: this is a design). The mockup's palette, fonts and strip (by name, not the whole file). `pmr171_font.h` (P171 Mono, fonts-2's sizes). `UiDriver_StartUpScreenInit` and what calls it, and how long the start-up screen stays up. The panelsim `startup` scene (`tools/panelsim/check.py`, `scene.c`).

## What to do

1. **Design, in the mockup first:** a start-up view in `docs/screen-mockup.html`, in the mockup's own palette and fonts: the firmware's name and version (and the build's fork commit), the model from the model table (never "PMR-171" hard-coded: the TBR-119 and Q900 come later), a short self-check list (temperature sensor, serial EEPROM, PA bias, flash store, panel) each with ok or a plain warning, and one line "based on UHSDR, GPLv3". No stock images or text; no logo copied from anyone. Simple shapes drawn with the panel's primitives if you add a mark.
2. **On the radio:** draw it in `UiDriver_StartUpScreenInit` under `PMR171_BOARD` in P171 Mono, the mockup's colours, the same checks `Pmr171_StartupExpected` makes (keep each one; a failed check stays red and on screen as long as today). The other boards keep UHSDR's screen. The start-up takes no longer than today.
3. **Pictures:** the panelsim `startup` scene beside the mockup's view (`tools/mockup-shot.js`, `compare.py`), one with every check ok and one with a failed check. Look at both yourself and list what differs.

## Leave alone

`pmr171_uimodes_glue.c`, `pmr171_uiapps_glue.c`, `ui_spectrum.c` (other jobs may be on them), `ui_lcd_hy28.c`, the panel DMA, the store. No device calls. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Checks

On the final commits: panelsim `check.py` all scenes pass; the changed fork files with `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra`.

## Report

`docs/reports/boot-screen.md`, at most 25 lines: the design in a few lines, each item's commits, what still differs, Next. Branch `boot-screen` pushed in both repositories. Hand back at most 5 lines.

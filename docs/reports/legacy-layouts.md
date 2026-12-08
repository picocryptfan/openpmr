# legacy-layouts: purge job 4 part 2 (D1), UHSDR's layout table out

Fork `legacy-layouts` from 13e71032: D1 252f2c12. Main from b9c0cb63: guard list, panelsim and the scene 0b21568b.

- Left the build: `LcdLayouts` (`ui_lcd_layouts.c`, 576 B), now `#ifndef PMR171_BOARD`, and its `extern` with it, so any PMR-171 read of it fails to compile. Also gone under `PMR171_BOARD`: the main tasks' AGC box (`AGC_MASK`; the strip shows AGC), the GPS clock fallback's print at `RTC_IND` (now `Pmr171MainView_Clock`, local time as with an RTC), and the dead layout writes the main view made for fields nothing reads now (`SM_IND`, `PWR_IND`, `BOTTOM_BAR`, `TUNE_SPLIT_MARKER_X`).
- What reads our layout now: `ts.Layout` starts at `pmr171_base_layout` (`pmr171_mainview_glue.c`): panel size; the menu's geometry until N1; the channel line and label (`pmr171_chanui_glue.c`, label at the same spot as before); the text buffer length. `Pmr171MainView_ApplyLayout` adds the frequency, VFO B and spectrum window from `mv_layout`, as before, so the scope and waterfall draw where they did. Reads still in source but unreachable on the PMR-171 (after an early `return`, or in a static function whose only call is in an `#else`): `StartUpScreen_START`, `PW_IND`, `DIGMODE`.
- Guard: `LcdLayouts` on `tools/legacy-symbols.txt` (100 listed).
- Scene: `cwdec`, the main screen at 7.030 MHz CW with the decoder on: no old text line, snap marks, or the old white " --wpm" box at 0,108. Panelsim's own LCD sim and main build use `pmr171_base_layout`; the snap box check names its old spot, no longer a layout field.
- Bank 1: 830,040 B used, 87,464 B free before; 829,460 B used, 88,044 B free after (580 B).
- Checks: running.

Next: wait for the chain's summary, fill in the checks and the ELF.

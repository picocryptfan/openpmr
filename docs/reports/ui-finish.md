# ui-finish report

Brief: `docs/briefs/ui-finish.md`, plus the coordinator's item 0 and changes (2 Dec 2026). Branch `ui-finish` in both repositories. Budget 60, used to the end: items 2's triangle and fill-count scene and item 3 not reached.

## Item 0: bigger text (fork c72f24a9, main 26a685d)
- Measured before, at 320x240, cap height of the strip's "VFO A" and the frequency digits (with the step underline): mockup 8 and 23 rows, panelsim 8 and 23 rows. The radio's small text already stood to the frequency as the mockup's does.
- Sizes: mockup `T()` and `tw()` 11 px to 14 (73 `T` calls with a `C.` colour, 7 `tw`), 10 px to 13; P171 Mono tables `P171_FONT_10/11/11B` became `P171_FONT_13/14/14B` (13 px cell 14 rows asc 11; 14 px 16 rows asc 13; 14B 15 rows asc 12). The frequencies (28B, 53B) and the apps' 17B unchanged. Every view using the shared ids grew with them (js8, apps, keys, modes glue, `ui_driver.c`, `ui_spectrum.c`).
- Top area now rows 0-66 (owner's OK to grow): strip 0-19 (baseline 14), frequency cell 20-49 (baseline 44), S-meter box 24-45 (labels baseline +10, ticks +12, bar +14, "S" +19), VFO line 50-65 (baseline 63), key line 224-239 (16 rows, baseline 13). Spectrum 67-124 (58 rows), waterfall 125-239 (115). Mockup `vMain`, `strip`, `sMeter` moved to the same rows.
- Spectrum share one constant: `MV_SPEC_SHARE` in `mainview.c` (the glue now takes `spec.h` from the table, no own /3) and `SPEC_SHARE=1/3` in `vMain`. Not done: a runtime share value (1/3, 2/5, 1/2, 0, 1) for the display key.
- Tests changed with the geometry: `test_mainview` lines 19-24 (strip 20, spec 67/58, waterfall 125/115, key line 224/16, baselines 44 and 63) and the thirds check now `spec.h == (spec.h + wfall.h + 1) / 3`, the glue's rounding (3 x 58 is not 173). panelsim's `volt` region moved to rows 50-66, 90 wide.
- Not checked against the new sizes: the mockup's `drawBar` (still 12 rows at 228 in the mockup), `MV_CW` (8 px; a 14 px cell is about 8.4) used for split marks and the volts' x, strip items that no longer fit (they stop short of the clock as before; none dropped by rule).

## Item 1: boundary and scale
- Divider: drawn (93fa8fcc fork, mockup in its own commit) then taken out at the owner's word (c72f24a9, 26a685d).
- Scope scale (93fa8fcc): PMR-171 default `DB_DIV_20` (UHSDR's 15.8 px per 20 dB; drawSpec is 58 px per 80 dB, 14.5 per 20). uikeys Range default index 4; `test_uikeys` wants 5 and 4 (wanted 3 and 2). The scope AGC still slides the lowest bin to the bottom row; the mockup's floor sits about 5 rows up (-123 dBm on a -130 bottom): a floor target in the AGC line (`display_offset -= agc_rate*(min1 - floor)/5`) is the next step, after looking at the new pictures.
- Top height one value: `MV_TOP` in `mainview.c`.

## Item 2 (part)
- Background: the radio clears black everywhere (UHSDR), so the mockup's `C.bg` is now `#000000` (in 26a685d). `MV_BG` in `mainview.h` is still 0x0a0a09 (used by the keys glue's bar): left.

## Checks
On main 26a685d, fork c72f24a9: panelsim `check.py` rc 0, "host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 23/23 scenes pass"; `make -s -C firmware check test` rc 0, no non-zero failure count (last lines "js8run: 88 checks, 0 failed", "si5351: ok (0 failures)").
After, at 320x240: strip caps mockup 10 rows (4-13), panelsim 11 (3-13); digits 23 in both (24-46). `compare.py` main: differs only in rows 225-236 (the key line: the mockup's `drawBar` not resized). Pictures in `build/panelsim/` of the worktree.

## Next
1. Look at `build/panelsim/cmp_main.png` and `cmp_all.png` for the new sizes; fix overlaps; the mockup's `drawBar` to 16 rows; `MV_CW` from the 14 px advance.
2. The scope floor target above; then the red TX triangle and the fill-count scene (fonts-2 item 3); ui-diffs part 2 Next 1 (`spec`, `wf` pictures). S-meter top mark: both already "+20 +60".
3. Runtime spectrum share for the display key (a keys job).

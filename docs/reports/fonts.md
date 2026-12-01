# fonts report

Branch `fonts` in both repositories. Base master 12f9835, fork 08f63704; `origin/ui-fix` merged first (main 5f183fb; fork fast-forward to 70e434f5).

## Done
1. Font tables: `tools/fonts/make_font_tables.py` (main 74767c4), IBM Plex Mono 1.1.0 (`@ibm/plex-mono@1.1.0`, SHA-256 pinned), FreeType 2.13.2 via freetype-py 2.5.1 in `build/fonts/venv`, light hinting. Named P171 Mono; OFL text and IBM's line in `pmr171_font_OFL.txt`. Sizes: 8, 9, 9 semibold, 10, 10 semibold, 26 semibold; ASCII 32-126 and — … › ▲ ▶ ▼ ◀ (the triangles aren't in Plex Mono: drawn by the script). Flash 22,988 bytes.
2. Drawing: `pmr171_font.c/.h` (fork 422c3c59): one window per glyph cell, 16-entry RGB565 blend palette, no clear, no read-back; fractional advance kept, cells abut.
3. panelsim: test scene draws each size, box kind `blend` (only fg/bg blends, written again in Python). 9/9 scenes pass.

4. Main view (fork 0e32e2b7, 0eae2e9b): the strip (9 px), S-meter scale (8 px, now "+20/+40/+60" as the mockup), key line (keys 9 semibold, words 9) and band list (rows 10, chosen row and title 10 semibold, tip 9) use P171 Mono, baselines as the mockup's.
   compare.py (main eb9ca2f) lists, per scene, the row bands where the mockup and panelsim differ past a tolerance.

## Pictures
`build/panelsim/test.png` (each size), `build/panelsim/cmp_main.png` and the other `cmp_*.png` (mockup left, ours right).

## Left
- Big frequency (26 semibold, tables ready) and the typed frequency: drawn by `ui_driver.c` digit by digit and by `draw_entry` in `pmr171_uikeys_glue.c`, still UHSDR's FONT_BIG.
- VFO line (10 / 10 semibold): its frequency comes from `ui_driver.c`'s secondary display, so the labels stay UHSDR's until both move together.
- Spectrum labels (8 px): drawn in `ui_spectrum.c`.
- Sizes outside the main view (14, 16, 52) not generated.

## Next
Switch the big frequency (a hook in `ui_driver.c`'s frequency display calling `Pmr171Font_Print` with P171_FONT_26B, step mark drawn after), then the VFO line and spectrum labels.

## Checks
Run on main e231238 / fork 0eae2e9b, started 14:30Z (pid 2536360, `build/job-checks.txt`): firmware check test rc=0, panelsim 9/9 rc=0; the firmware builds were still running at 14:44Z, so warnings, layout, EEPROM, pin and bool-order results are not in yet. Next step: read `build/job-checks.txt` once that pid exits.

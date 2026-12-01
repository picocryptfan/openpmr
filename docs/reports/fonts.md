# fonts report

Branch `fonts` in both repositories. Base master 12f9835, fork 08f63704; `origin/ui-fix` merged first (main 5f183fb; fork fast-forward to 70e434f5).

## Done
1. Font tables: `tools/fonts/make_font_tables.py` (main 74767c4), IBM Plex Mono 1.1.0 (`@ibm/plex-mono@1.1.0`, SHA-256 pinned), FreeType 2.13.2 via freetype-py 2.5.1 in `build/fonts/venv`, light hinting. Named P171 Mono; OFL text and IBM's line in `pmr171_font_OFL.txt`. Sizes: 8, 9, 9 semibold, 10, 10 semibold, 26 semibold; ASCII 32-126 and — … › ▲ ▶ ▼ ◀ (the triangles aren't in Plex Mono: drawn by the script). Flash 22,988 bytes.
2. Drawing: `pmr171_font.c/.h` (fork 422c3c59): one window per glyph cell, 16-entry RGB565 blend palette, no clear, no read-back; fractional advance kept, cells abut.
3. panelsim: test scene draws each size, box kind `blend` (only fg/bg blends, written again in Python). 9/9 scenes pass.

## Next
Item 3's compare edges, then item 4 (switch the main view).

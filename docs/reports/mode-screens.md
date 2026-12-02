# mode-screens report

Brief: `docs/briefs/mode-screens.md`. Branch `mode-screens` in both repositories.

## Cause

Confirmed: `P171_FONT_14` is 16 rows with ascent 13 (14B: 15, 12), so the strips' baseline 11 puts the text's top at -2 and `text()` returns without drawing. The other rows were spaced 12 px for the old 10/11 px text.

## Items

1. Lost-text check: `pmr171_text_lost` (fork `pmr171_font.c`) counts glyphs Print cuts at the panel's edge, prints the mode screens' and apps' `text()` refuse or cut, and key bar items left out; `sim_main.c` writes it to the manifest and `check.py` fails a scene with any. In progress.

## Next

Run check.py on every scene before the fixes; then items 2-4.

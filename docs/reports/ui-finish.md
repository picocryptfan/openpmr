# ui-finish report

Brief: `docs/briefs/ui-finish.md`. Branch `ui-finish` in both repositories.

## Done
1. Boundary and scale (in progress): mockup `vMain` draws `R(0,top-1,W,1,C.faint)`; the glue's `Pmr171MainView_DrawFrame` draws the same line at `spec.y - 1` in the layout's faint colour. Top area one value: `MV_TOP` in `mainview.c` sets `spec` and `wfall` by the glue's thirds rule. Scope scale: PMR-171 default `DB_DIV_20` (UHSDR's 15.8 px per 20 dB; drawSpec is 58 px per 80 dB, 14.5 per 20), so uikeys' Range default is index 4 and `test_uikeys` wants 5 and 4 (it wanted 3 and 2).

## Next
Pictures (`mockup-shot.js`, panelsim, `compare.py`) for main, spec, wf, split; then item 2.

# fonts-2 report

Branch `fonts-2` in both repositories. Base main 73a14b0, fork 3d8b92de.

## Done
1. Sizes up (owner, 1 Dec 2026): 8 to 10, 9 to 11, 10 to 11, 14 to 15, 16 to 17, 26 to 28, 52 to 53, in the mockup's 74 `T(`/`tw(` sizes and `T`'s default, and in our tables. The 9 and 10 px tables merge into one 11 px pair, so the ids are now P171_FONT_10, _11, _11B, _28B. Tables 21,426 bytes (were 22,988), under the 64 KB limit. Cells: 10 px 10 rows (ascent 8), 11 px 12 (10), 11 semibold 13 (10), 28 semibold 30 (24).
   Moves: bigFreq's baseline 41 to 40 (mockup and ours; `.freq` {4,16,170,30}, cell rows 16-45) so its cell ends above the VFO line's (`.vfo` {4,46,312,13}, baseline 56, rows 46-58). The strip, S-meter scale, key line, panels' rows and band list fit at the new sizes without moving.
2. The rest in P171 Mono: a hook in `UiDriver_UpdateLcdFreq` (`Pmr171MainView_Freq`) draws bigFreq whole in 28 px semibold and the VFO line whole ("TX B 7.074.000" amber semibold in split, else dim), over in place; the step underline at the new advance; STEP and the VFO line's right in 11 px; `draw_entry` as the mockup (digits and "_" 28 px amber, "kHz" 11 px dim); the spectrum's edge labels 10 px.

## Next
Commit, then panelsim and job-checks.

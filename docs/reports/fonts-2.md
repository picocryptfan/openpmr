# fonts-2 report

Branch `fonts-2` in both repositories. Base main 73a14b0, fork 3d8b92de.

## Done
1. Sizes up (owner, 1 Dec 2026): 8 to 10, 9 to 11, 10 to 11, 14 to 15, 16 to 17, 26 to 28, 52 to 53, in the mockup's 74 `T(`/`tw(` sizes and `T`'s default, and in our tables. The 9 and 10 px tables merge into one 11 px pair, so the ids are now P171_FONT_10, _11, _11B, _28B. Tables 21,426 bytes (were 22,988), under the 64 KB limit. Cells: 10 px 10 rows (ascent 8), 11 px 12 (10), 11 semibold 13 (10), 28 semibold 30 (24).
   Moves: bigFreq's baseline 41 to 40 (mockup and ours; `.freq` {4,16,170,30}, cell rows 16-45) so its cell ends above the VFO line's (`.vfo` {4,46,312,13}, baseline 56, rows 46-58). The strip, S-meter scale, key line, panels' rows and band list fit at the new sizes without moving.
2. The rest in P171 Mono: a hook in `UiDriver_UpdateLcdFreq` (`Pmr171MainView_Freq`) draws bigFreq whole in 28 px semibold and the VFO line whole ("TX B 7.074.000" amber semibold in split, else dim), over in place; the step underline at the new advance; STEP and the VFO line's right in 11 px; `draw_entry` as the mockup (digits and "_" 28 px amber, "kHz" 11 px dim); the spectrum's edge labels 10 px.

   Test: `test_mainview` asserted the old baselines (41, VFO band at 47) and failed on the move; updated to 40 and 46 (main 9db6a73), as strict as before.
   Commits: main c5a84ff (generator, layout, panelsim's test strings), de09440 (mockup); fork bdf3a009. panelsim 9/9 before the checks run.
3. Not done (calls): the TX triangle needs the scope's redraw path, which `rx-panel-dma` is changing; the background as `C.bg` is RGB565 0x0841 against today's 0x0000, and every UHSDR clear still uses Black, so a partial change would leave patches. The fill-count scene is not written.
4. Pictures (`node tools/mockup-shot.js build/panelsim`, then `compare.py`): `build/panelsim/cmp_{main,lsb,battery,fm,strong,split}.png`. In every scene the scenes' own state differs (frequency, clock, the waterfall), as before. Differences from this job: the mockup's S-meter scale at 10 px runs "+20", "+40", "+60" into each other, and ours drops "+40" where it would touch; the mockup's step underline at 500 Hz is absent in ours because `mv_step_char` knows only the decade steps (unchanged). Panels not compared: compare.py covers only main scenes.

## Warnings
The spectrum's edge labels still clear the graticule first (`ui_spectrum.c`, left as it was: the brief allows only the font calls there).

## Next
Item 3 (triangle, background, fill-count scene), then panel pictures. 
## Checks
By hand on main 9db6a73 and fork bdf3a009 (the coordinator's change: no job-checks run): `make -s -C firmware check test` rc 0; panelsim rc 0, "panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 9/9 scenes pass". A first job-checks run (pid 3128351) found the test failure, and was stopped before any firmware build; builds, warnings, layout, EEPROM, pin and bool-order checks are the coordinator's on the merge.

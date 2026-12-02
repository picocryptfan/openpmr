# ui-finish-2 report

Branch `ui-finish-2` in both repositories. Main 531b1b1 (radio table) and 6cb718f (mockup); fork 74d47317. Budget 40 reached with items 3, 4 and 1b's code left.

The brief has the pictures' sides swapped: `compare.py` puts the mockup on the left. The cut key line ("press step BA") and the edge labels on the trace were the mockup's; "EP 500 Hz" and the labels on a band under the spectrum were the radio's. Fixed where each one was.

## Item 1: nothing cut (fork 74d47317, main 531b1b1, 6cb718f)
- Radio VFO line: `vfo_left` padded to 17 cells (140 px) and wiped "ST" of the step at 128. It now prints the text and clears only up to `step_x`; `step_x` is 136, clear of "TX B 14.205.000" in semibold (124 px) and of the mockup's 130.
- Mockup VFO line: step at 136 as the radio. Meter choice 2 is now "13.1V 0.4A" (was "13.1 V  0.4 A", which ran under the step). It still touches "STEP 100 kHz" at 136 px plus 101 px: left.
- `MV_CW` is `Pmr171Font_Width("0", MV_F_VFO)`, the 14 px advance (was 8, the 8x8 font). It sets UHSDR's split marks and `PWR_IND`. Not seen in a picture yet.
- Mockup `drawBar`: 16 rows at 224, baseline 237, and fitted as the radio: gap 10 down to 4 until all fit, else gap 10 and only the items that fit. Nothing is cut now. The radio's key line already dropped what doesn't fit. No key table changed (keys-1 has them). At 320 px these lines lose their last item in both: main and linked (BAND bands), apps (MENU hold: back), swr (MENU hold: back), typing (MENU hold: cancel). Shorter words would keep them; that's for keys-1, since it changes the uses.
- Spectrum edge labels and the dB label: not moved (see 1b).

## Item 1b (the owner, about 04:05 UTC): findings only, no code
- (a) The break between spectrum and waterfall is UHSDR's graticule band: `slayout.graticule.h = 16` (`ui_spectrum.c` `UiSpectrum_CalculateLayout`). The scope ends where it starts and the waterfall starts 16 rows lower. The PMR-171 branch of `UiSpectrum_DrawFrequencyBar` clears that band to `SCOPE_BG` and prints the two edge frequencies in it. The mockup's vMain has no band, and drawSpec prints the labels in the spectrum's bottom row (`y+h-3`) and "ref dBm" at `y+9`.
- (b) The orange line: not found for sure. `UiSpectrum_DisplayFilterBW`, UHSDR's filter-width line, is a 2-row line in the filter colour. It already returns while the main view is up. The boundary line from 93fa8fcc was `faint`, not orange, and c72f24a9 took it out. If R3 came from a build before c72f24a9, or the main view was not active, it is most likely `DisplayFilterBW`, which draws at the graticule's bottom. The mockup has no such line.

## Item 2: scope floor (fork 74d47317)
`display_offset -= agc_rate*(min1 - PMR171_SCOPE_FLOOR)/5` under `PMR171_BOARD`, with a floor of 5.0 rows. The AGC now settles the lowest bin 5 rows up, not on the bottom row. Not in a picture yet. No host test: the step sits inside `UiSpectrum` state 4 with `sd` static, so testing it needs a seam.

## Items 3, 4: not started

## Checks
On main 6cb718f, fork 74d47317: panelsim `check.py` gave "host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 23/23 scenes pass". In the pictures (`cmp_main`, `cmp_split`, `cmp_spec`, `cmp_wf`), "STEP 500 Hz" is whole, the split TX frequency clears the step, and the mockup's key line is 16 rows and ends at "press step". `make -s -C firmware check test` was not run (out of calls): a gap. The other scenes' pictures weren't looked at.

## Next
1. `make -s -C firmware check test` on 6cb718f + 74d47317; look at the other scenes' `cmp_*.png`.
2. 1b(a): under `PMR171_BOARD`, with the main view, `graticule.h = 0`. Move the PMR-171 branch of `DrawFrequencyBar` to `scope.y + scope.h - 11` and add "ref dBm" at the scope's top left. Redraw both after `UiSpectrum_DrawScope` in state 5, so the trace doesn't wipe them. Check the glue's split, which it works out from `spec.y`.
3. 1b(b): find the orange line in an R3 picture or on the device.
4. Items 3 and 4 of the brief.

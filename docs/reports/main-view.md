# main-view report (main-view and main-view-2)

Branch `main-view` in both repositories. Main repo `42273ce` (code), fork `0d7a97f7`.

## Done
1. main-view (main `298bf24`, fork `4701f2d8`): the layout table `firmware/mainview/` keyed by model id and variant A, the glue `drivers/pmr171/pmr171_mainview_glue.c` (strip, S-meter, VFO line labels, key line), UHSDR's other boxes left off, the start-up screen, `tools/mockup-shot.js`, panelsim scenes fm, strong, split, startup.
2. panelsim ran no main scene: `sim_main.c` lacked `<stdlib.h>` (`42273ce` area), and the full-width scope (320 px) hit UHSDR's assert `from_len >= to_len` (FFT 256 < 320, a real fault on the radio too). Fix: 512 FFT when the scope is wider than 256 (fork `edce8f22`, `ui_spectrum.c`, under `PMR171_BOARD`). Then two drawings left of the panel: the frequency box clear at x -36 (`edce8f22`) and the voltage at x 313-333 (`0d7a97f7`, not yet confirmed by a check run).
3. Colours in the layout table (`mv_colours_t`, main `ad0fd7c`-`05226a5`): background, strip, panel, amber, the trace fill (fg 12 % over panel), passband (ambD 55 %), and PAL's five stops; `mv_wf_palette` fills UHSDR's 64 waterfall colours. Spectrum: panel background, filled trace with a fg top line, passband shade, faint grid, amber centre (fork `edce8f22`). Host test `test_mainview` 0 failed (new checks: blends, palette, S-label from count, step character, key gap).
4. Strip: VFO, mode, width, AGC (`AGC-vL/L/S/M/F/off` from `agc_wdsp_conf.mode`), NR/NB, `PA <UHSDR's power string>`; at the right the volts (dim; UHSDR's warning colours kept) and, only while `ts.rtc_present`, the RTC's HH:MM left of them. Items that would run into them are left off. VFO line right: the S-label from UHSDR's meter count (`mv_s_label_count`). Step underline under its digit in amber at y 38-39, redrawn after each frequency redraw; none for steps not a power of ten, none in split.
5. Pictures: `tools/panelsim/compare.py` writes `build/panelsim/cmp_{main,lsb,fm,strong,split}.png` (mockup left, ours right) and `cmp_all.png`.

## Defaults chosen
Volts moved to the strip's right (the battery warning stays on screen; panelsim's `volt` and `mode` regions follow, `42273ce`). Over-S9 scale labels drawn as `20 40 60` in red. Key line gap shrinks from 10 to 6 px so all four pairs fit.

## Text sizes (UHSDR's smallest font is 8x8; none smaller exists)
| Text | Mockup | Ours | Fits |
|---|---|---|---|
| Strip items | 9 px mono, about 5.4 px a character | 8x8 | yes with volts; with a clock too the last items drop |
| Key line, four pairs | 9 px, gaps 4 and 10 | 8x8, gaps 4 and 6 | yes |
| S-meter labels | 8 px, `+20 +40 +60` | 8x8 | no with the plus; fits as `20 40 60` |
| Big frequency | 26 px semibold | 16x24 | yes |
| VFO line | 10 px | 8x12 (frequency, S-label bold), 8x8 (STEP) | yes |

## Differences left (cmp pictures, before `0d7a97f7`)
1. UHSDR's encoder boxes (AGC 05, SQL/STL 50) still draw over the frequency's left half in every scene.
2. Split: UHSDR's two small RX/TX lines replace the big RX frequency; the TX mark is UHSDR's amber line, not the red triangle and `TX`.
3. Spectrum: no `-30 dBm` reference label; UHSDR's kHz labels sit in a row under the trace, not the two edge frequencies inside it; UHSDR's blue bandwidth bar under the trace.
4. Waterfall: near black; UHSDR's level scaling puts the noise at PAL's dark end, and its centre line shows white.
5. Scene settings differ from the mockup's (filter 300 Hz, step 500 Hz so no underline, S1 against S9), so bars and labels don't line up.
6. Background black, not #0a0a09 (one step apart in RGB565).

## Checks
`tools/job-checks.sh` started 03:28Z on `42273ce` / fork `0d7a97f7`, pid 2276036 (log `build/job-checks.txt`, `build/jc-*.log`): still in `make test` at hand-back. Last panelsim run before `0d7a97f7`: 3/9 scenes, the six main scenes failing only on the voltage drawn at x 313-333.

## Next
1. Read `build/job-checks.txt`: panelsim 9/9 expected after `0d7a97f7`; warnings, layout, EEPROM, pin and bool-order checks.
2. Leave off the encoder boxes in the main view; the split as the mockup; the waterfall's level and centre colour; the reference and edge labels; the red TX mark.
3. A fonts job for 5-6 px text (table above).

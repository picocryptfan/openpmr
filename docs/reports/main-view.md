# main-view report (main-view to main-view-4)

Branch `main-view` in both repositories. Main repo `592667f` (code), fork `54578c6a`.

## Done
1. main-view (main `298bf24`, fork `4701f2d8`): layout table `firmware/mainview/` keyed by model id and variant A; glue `drivers/pmr171/pmr171_mainview_glue.c` (strip, S-meter, VFO line, key line); start-up screen; panelsim scenes fm, strong, split, startup.
2. main-view-2 (main `4c84f59`, `42273ce`; fork `edce8f22`, `0d7a97f7`): 512 FFT for the 320 px scope (UHSDR's assert `from_len >= to_len`); colours and PAL in the table (`mv_colours_t`, host test `test_mainview`); strip items; S-label; step underline; `compare.py`.
3. main-view-3, panelsim 3/9 to 9/9 (fork `9213fa5e`): UHSDR's 1 GHz dot and digit fell at x -11 and -20 (window `(65525, 4, 16, 39)`, 4664 errors); digits and dots left of the panel are skipped. Then the passband redraw loop ran to x 320 and wrote `old_pos[320]`, one past the scope (48 errors, `ui_spectrum.c`): clamped to the scope's last column. panelsim (main `592667f`): region `volt` is the VFO line's right, `mode` the whole strip.
4. Encoder boxes off (fork `9213fa5e`): `UiDriver_EncoderDisplay` hands its values to `Pmr171MainView_Encoder` and draws nothing in the main view; `Pmr171MainView_EncoderValue(row, column, &label, &active)` is the hook for `ui-keys`' panels.
5. Meter choice (fork `9213fa5e`): the VFO line's right shows the S-label (default), `-73 dBm` or the supply, stepped by `Pmr171MainView_NextMeter()` (for `ui-keys` to put on PWR short); `Pmr171MainView_Meter()` reads it. Volts left the strip. The strip's right is the clock only while `ts.rtc_present`, else blank.
6. Split (fork `9213fa5e`, `4a8c635b`): the big frequency is RX; the VFO line reads `TX B 14.205.000` in amber; UHSDR's RX/TX lines are off. The VFO line now shows the other VFO (before, it showed the RX frequency again).

7. main-view-4 (fork `54578c6a`): waterfall colour is the trace's height in the scope over the mockup's PAL (bottom 0, top the last colour; UHSDR's contrast factor off in the main view); edge frequencies (`14.176`, `14.224`, the RX dial +- half the span) in the spectrum's bottom row in dim, UHSDR's kHz row gone; `UiSpectrum_DisplayFilterBW` off in the main view; VFO line `B 14.003.000` / `TX B 14.205.000` from x 4, one space, no blank cells (`Pmr171MainView_VfoFreqAt` moves `TUNE_SFREQ.x` per frequency; `VfoFreqMin` keeps digits right of the label).

## Defaults chosen
- No current sensor is read yet: the supply choice shows volts only (`13.8 V`), not "13.1 V  0.4 A".
- A supply warning (UHSDR's warning colours, blinking below the threshold) shows the supply in the VFO line whatever the meter choice, so the battery warning stays on screen.
- The step underline now shows in split too (the mockup's `bigFreq` draws it always).
- `check.py`: the fm scene may now differ from main in `volt` (its meter reads S8 against S1); the battery scene still must differ there.

## Text sizes (UHSDR's smallest font is 8x8; none smaller exists)
| Text | Mockup | Ours | Fits |
|---|---|---|---|
| Strip items | 9 px mono, about 5.4 px a character | 8x8 | yes (the right is free without a clock) |
| Key line, four pairs | 9 px, gaps 4 and 10 | 8x8, gaps 4 and 6 | yes |
| S-meter labels | 8 px, `+20 +40 +60` | 8x8 | as `20 40 60` |
| Big frequency | 26 px semibold | 16x24 | yes |
| VFO line | 10 px | 8x12, STEP 8x8 | yes |

## Differences left (`build/panelsim/cmp_{main,lsb,fm,strong,split}.png`, fork `54578c6a`)
1. Waterfall: only its top 5 rows are drawn in panelsim's 2000 ticks (wfall 1616 px lit), so it still looks black; the noise rows map to PAL 0.1-0.2 (dark brown), as the mockup's do. A longer sim run is needed to judge it.
2. Waterfall centre line still white in `main.png`: the amber set after the palette (`ui_spectrum.c` near line 1078) is overwritten or set before the layout; not traced. The commit message claims it; it is not done.
3. A blue box (about x 72-105, y 78-90) still sits in the spectrum. It is not `UiSpectrum_DisplayFilterBW` (now off) nor `UiDriver_DisplayModulationType` (tried, no change, reverted); source not found.
4. No `-30 dBm` reference label: the scope's level has no dBm calibration yet (`UiSpectrum_Pmr171Scale` is dB of FFT units).
5. Split TX mark: UHSDR's amber line, not the red triangle and `TX` (not started).
6. Background black, not #0a0a09 (not started); scene settings differ (filter 300 Hz, step 500 Hz, S1 against S9).

## Checks
panelsim `check.py` 9/9 and `compare.py` rc 0 on fork `54578c6a` (0 new fork warnings); the fm scene's `volt` region is the VFO line's right, still compared. `tools/job-checks.sh` is not on branch `main-view`: run from master's copy on this worktree, pid 2333107, result in `build/job-checks.txt`.

## Next
1. Read `build/job-checks.txt` (pid 2333107). Trace the waterfall centre colour and the blue box (break on `UiLcdHy28_DrawFullRect` with colour Blue in panelsim).
2. Split TX triangle and `TX` (`drawSpec`), redrawn after each scope pass; background #0a0a09; a longer panelsim run for the waterfall.
3. A fonts job for 5-6 px text (table above).

# main-view report (main-view, main-view-2, main-view-3)

Branch `main-view` in both repositories. Main repo `592667f` (code), fork `4a8c635b`.

## Done
1. main-view (main `298bf24`, fork `4701f2d8`): layout table `firmware/mainview/` keyed by model id and variant A; glue `drivers/pmr171/pmr171_mainview_glue.c` (strip, S-meter, VFO line, key line); start-up screen; panelsim scenes fm, strong, split, startup.
2. main-view-2 (main `4c84f59`, `42273ce`; fork `edce8f22`, `0d7a97f7`): 512 FFT for the 320 px scope (UHSDR's assert `from_len >= to_len`); colours and PAL in the table (`mv_colours_t`, host test `test_mainview`); strip items; S-label; step underline; `compare.py`.
3. main-view-3, panelsim 3/9 to 9/9 (fork `9213fa5e`): UHSDR's 1 GHz dot and digit fell at x -11 and -20 (window `(65525, 4, 16, 39)`, 4664 errors); digits and dots left of the panel are skipped. Then the passband redraw loop ran to x 320 and wrote `old_pos[320]`, one past the scope (48 errors, `ui_spectrum.c`): clamped to the scope's last column. panelsim (main `592667f`): region `volt` is the VFO line's right, `mode` the whole strip.
4. Encoder boxes off (fork `9213fa5e`): `UiDriver_EncoderDisplay` hands its values to `Pmr171MainView_Encoder` and draws nothing in the main view; `Pmr171MainView_EncoderValue(row, column, &label, &active)` is the hook for `ui-keys`' panels.
5. Meter choice (fork `9213fa5e`): the VFO line's right shows the S-label (default), `-73 dBm` or the supply, stepped by `Pmr171MainView_NextMeter()` (for `ui-keys` to put on PWR short); `Pmr171MainView_Meter()` reads it. Volts left the strip. The strip's right is the clock only while `ts.rtc_present`, else blank.
6. Split (fork `9213fa5e`, `4a8c635b`): the big frequency is RX; the VFO line reads `TX B 14.205.000` in amber; UHSDR's RX/TX lines are off. The VFO line now shows the other VFO (before, it showed the RX frequency again).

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

## Differences left (`build/panelsim/cmp_{main,lsb,fm,strong,split,all}.png`, mockup left, ours right, fork `4a8c635b`)
1. Waterfall near black, its centre line white (brief item 4, not done).
2. Spectrum: no `-30 dBm` label; UHSDR's kHz row under the trace, not the edge frequencies inside it; UHSDR's blue bandwidth bar (item 5, not done).
3. Split TX mark: UHSDR's amber line, not the red triangle and `TX`.
4. VFO line: `B` / `TX B` sits right-aligned at x 36 with a blank 100 MHz cell after it; the mockup starts at x 4 with one space.
5. Scene settings differ (filter 300 Hz, step 500 Hz so no underline, S1 against S9); background black, not #0a0a09.

## Checks
panelsim `check.py` 9/9 on main `592667f` / fork `4a8c635b` (0 new fork warnings). `tools/job-checks.sh` on main `c24ff47` / fork `4a8c635b`: firmware check and test rc 0, panelsim rc 0, SWD tests 168 passed; the two firmware builds were still running at hand-back (pid 2299410, `build/job-checks.txt`).

## Next
1. Read `build/job-checks.txt` for both builds, warnings, layout, EEPROM, pin and bool-order checks. Then the waterfall: PAL level mapping and centre colour; spectrum labels and the red TX mark (`drawSpec`).
2. VFO line label at x 4. A fonts job for 5-6 px text (table above).

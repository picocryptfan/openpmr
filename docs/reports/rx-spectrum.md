# rx-spectrum report

Branch `rx-spectrum` in both repositories: main from master 3f2b6ea, fork from pmr171 d388ab53. 1 Dec 2026. Ran short of calls: items 1 and 2 in part, 3 and 4 not done (Next).

## 1. Layout (fork a8db2d93, main 3dc28be)
- `mainview.c`'s PMR-171 row: frequency cell y 20 (baseline 41), meter y 22, VFO line y 47 (baseline 56), spectrum 60-119, waterfall 120-239, key line 228-239 over the waterfall.
- The glue computes the split from the row: the spectrum is a third of spec.y to the waterfall's end, the rest waterfall (`Pmr171MainView_ApplyLayout`), so later moves keep it.
- The waterfall writes only the rows above the key line while it shows (`Pmr171MainView_WaterfallRows`); when the key line goes, there is no clear, the next waterfall line gives the rows back. `UiSpectrum_Clear` redraws the key line, which the spectrum's full clear now covers.
- The spectrum's drawing (`drawSpec` colours, fill, passband shade, centre line) was already in from `main-view`; not changed or checked against `drawSpec` pixel by pixel. The smooth-edged trace (coverage blend) is not done.
- Tests: `test_mainview` 0 failed; its layout checks now hold the new rows, the thirds and the baselines (they fail on the old row). Panelsim 9/9; its `volt` region moved to y 47 with the VFO line (`freq` follows UHSDR's layout by itself; `DIFFER` and `SIGNAL` unchanged).
- Picture: `build/panelsim/main.png` (gitignored), beside the mockup's `vMain`: same rows; the trace is still the 1 px line.

## 2. The photo's faults (fork a8db2d93)
- Light blue box: UHSDR's AGC box (`AGC_MASK`, x 75 y 79, 35x13, blue on the hang setting), drawn at UHSDR's own 320x240 place, inside our spectrum. Found in panelsim's `main` (blue at 75-109, 79-90); off on the main view (`ui_driver.c`, the strip shows AGC). Gone in the scene after the fix.
- Waterfall's black on tuning: a shifted line's uncovered side now takes the palette colour of the line's mean level (`ui_spectrum.c`), not black. Chose fill over no shift: the lines must still line up with the frequency. Not seen in panelsim (no tuning scene yet).
- Amber block after VFO B, amber box near STEP and the meter: not reproduced in the existing scenes; the tuning scene (several steps, a step change, the band list open and shut) is not written. Device plan step 6 asks the owner to look.
- Centre line: amber at x 160 in panelsim; not checked against the tuned frequency.

## 3. Mode by band, 4. waterfall resolution and Spectrum panel binding: not done.
Known from the code only: 320 columns use a 512-bin FFT (`spec_len` 512); each waterfall update rewrites the whole area (one bulk write, 120 rows), not a scroll; a data line repeats on `repeatWaterfallLine` rows when `sd.waterfall` can't hold 120 lines of 320. Not measured: bins per column mapping, lines per second, the palette's steps.

## 5. Plan
`docs/device-runs.md`, rx-sound's plan, steps 4-6.

## Warnings
Panelsim: 0 new fork warnings. Firmware build: see Checks.

## Checks
`tools/job-checks.sh .` started 16:27Z on b397210 (fork a8db2d93), pid 2704299, still running at hand-back (summary `build/job-checks.txt`): firmware check test rc=0, panelsim rc=0 (9/9); swd tests, the firmware build's warnings and the EEPROM, pin and bool-order checks not yet read: the coordinator reads them.

## Image I's leads (coordinator, 16:31Z)
- "The blue rectangle is still there": image I is d388ab53, before a8db2d93, which takes the AGC box off.
- `dim_ticks` 332 in 1 s against about 1500: a guess, from the code read here, not checked: the scope's samples come from the audio interrupt's blocks, so at under a quarter of the expected rate the FFT ring fills under a quarter as fast, and the spectrum and waterfall can't update faster than that, whatever their timers say. That would explain part of "laggy". Next: confirm the block size and the interrupt's expected rate, then count scope frames per second in a `diag` read.

## Next
1. A panelsim scene that tunes several steps, changes the step and opens and closes the band list; find the two amber blocks there and fix.
2. The trace's smooth edges as `drawSpec`; the centre line against the tuned frequency.
3. Item 3 (mode by band) and item 4 (waterfall measurements, cheap fixes, Spectrum panel binding) of `docs/briefs/rx-spectrum.md`.

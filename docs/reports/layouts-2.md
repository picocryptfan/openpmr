# layouts-2 report

Branch `layouts-2` in both repositories: fork 735fffe6 and 59293d02, main (this report). Budget 22, then 14 more (addendum, 05:36 UTC): used 19 and 14.

## Cause
- A NULL pointer, not a buffer. `disp_apply()` (`pmr171_mainview_glue.c`) called `UiSpectrum_ResetSpectrum()` before `UiSpectrum_Init()`. With the scope and the waterfall both on (1/3, 2/5, 1/2), the reset calls `UiSprectrum_CheckNewGraticulePos()`, which reads `sd.Slayout->draw.y`. Only `UiSpectrum_CalculateLayout()`, inside Init, sets `sd.Slayout`.
- Backtrace from the core (`l25`): `CheckNewGraticulePos` line 119 <- `ResetSpectrum` <- `disp_apply` <- `Pmr171MainView_DrawFrame` <- `UiDriver_CreateDesktop`. panelsim calls `SetDisplay()` before `UiDriver_StartUpScreenFinish()`, so the desktop's first frame applied the layout before its own `UiSpectrum_Init()` had run.
- NR hold on the radio would not have reached the NULL read. `UiDriver_CreateDesktop()` always calls `UiSpectrum_Init()` at start-up, and NR hold comes later (`NextDisplay` -> `SetDisplay` -> `disp_apply`), when `sd.Slayout` is already set. The config load writes `pmr171_mv_disp` directly, with nothing pending. Only a `SetDisplay` before the desktop's Init reaches it, and only panelsim's start order does that.
- The waterfall buffer and its line indices are in bounds for all five layouts (120 lines of 320); no change there.

## Fixes
- 735fffe6: `disp_apply()` no longer calls the reset. Init lays the area out and then runs the same reset itself, with the new area.
- 59293d02: the stray blue "DSP" box in `l12` came from `UiDriver_DisplayDSPMode()` -> `UiDriver_LeftBoxDisplay()`, drawn at UHSDR's left-box spot (`R320240_LEFTBOXES_IND`, y 130, 28-row boxes). The waterfall covers that spot in 1/3, 2/5 and waterfall only; the scope covers it in 1/2 and spectrum only, and the scope keeps whatever it doesn't redraw. `LeftBoxDisplay` now returns on the PMR-171 main view (as the RX/TX marks already do), so no layout gets the DSP or filter left box. The strip already shows NR/NB and the filter width.

## Check
- panelsim `check.py`, main d9b84d4 + fork 59293d02: 25/25 scenes pass, 0 new fork warnings (before: 23/25, with `l25` and `l12` segfaulting). The `l25`/`l12` scenes catch the crash; no host test was added, since the host tests stub the spectrum. Host tests not run: they don't cover the code changed. I didn't re-open the `l12` picture after 59293d02.

## Against the mockup (`drawSpec`, `vMain`, read only)
- The rows match: spectrum `floor(174*n/dn)` (69, 87), waterfall to row 240, key line over it.
- Differences, not fixed: the mockup puts the reference level ("-NN dBm") at the scope's top left, but the radio has none. The radio's edge labels sit on a background box (mockup: plain text). The mockup shades the passband (amber, 55 %) and draws a 4 by 4 faint grid and a filled trace; the radio's grid and fill were not checked closely here. In panelsim the waterfall is mostly empty (few frames), while the mockup's is full.

## Next
1. The owner or coordinator decides on the reference-level label and on the edge labels' box (ui-finish-3).
2. Open `build/panelsim/l12.png` to confirm the "DSP" box is gone.

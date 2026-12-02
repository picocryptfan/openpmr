# layouts-2 report

Branch `layouts-2` in both repositories: main (this report), fork 735fffe6. Budget 22, used 19.

## Cause
- Not a buffer: a NULL pointer. `disp_apply()` (`pmr171_mainview_glue.c`) called `UiSpectrum_ResetSpectrum()` before `UiSpectrum_Init()`. In DUAL mode (scope and waterfall both on: 1/3, 2/5, 1/2) the reset calls `UiSprectrum_CheckNewGraticulePos()`, which reads `sd.Slayout->draw.y`; `sd.Slayout` is set only by `UiSpectrum_CalculateLayout()`, inside `UiSpectrum_Init()`.
- Core backtrace (sim build, scene `l25`): `CheckNewGraticulePos(new_y=136)` line 119 <- `ResetSpectrum` <- `disp_apply` <- `Pmr171MainView_DrawFrame` <- `UiDriver_CreateDesktop` <- `StartUpScreenFinish`. panelsim sets the layout with `Pmr171MainView_SetDisplay()` after the settings load, so the first frame applied it before the spectrum had ever been laid out. `wf` and `spec` take the reset's other branches (no pointer read); `main` sets no pending layout.
- On the radio: the config load writes `pmr171_mv_disp` directly (no pending apply), and NR hold or the menu run after the first `UiSpectrum_Init()`, so today's paths don't reach it. Any `SetDisplay` before the first spectrum init would have read near address 0 (ITCM on the H7: garbage, not a fault).
- The waterfall buffer and line indices were checked against all five layouts on the way (`InitSpectrumDisplayData`, 120 lines of 320): in bounds, as the layouts report says. No change there.

## Fix
- Fork 735fffe6: `disp_apply()` drops the reset; `UiSpectrum_Init()` already lays the area out (`CalculateLayout` sets `sd.Slayout`, then calls `ResetSpectrum` itself with the new area and `ts.graticulePowerupYpos`).

## Check
- panelsim `check.py` on main d9b84d4 + fork 735fffe6: 25/25 scenes pass, 0 new fork warnings (before: 23/25, `l25` and `l12` segfault, seen again here on the same base before the fix). The `l25` and `l12` scenes are the check that catches it; no host test added (the host tests stub the spectrum, so they can't see this order).
- Host tests: not run; the fork change touches no host-tested code.

## Pictures against the mockup (not opened: the mockup was left to mockup-chan)
- `l25`: scope 67-135, waterfall below, key line over it: rows match the layouts table.
- `l12`: a stray blue "DSP" box at the left edge, about rows 128-142, over the scope's lower left, above the edge label. Likely a UHSDR desktop box drawn before the layout's clear or after it; not cleared by `disp_apply`. Not fixed (not this job's fault).
- Both: the edge labels still sit on a background box (ui-finish-3); the waterfall shows only a few lines (the sim runs few frames).

## Next
1. Find what draws the "DSP" box in `l12` (likely the DSP indicator of UHSDR's desktop at its old row) and keep it off the scope, or clear it in `disp_apply`.
2. Compare `l25` and `l12` with the mockup's 2/5 and 1/2 steps once mockup-chan is merged.

# ui-finish-3 report

Branch `ui-finish-3` in both repositories. Fork 99ef1e57 on 74d47317; main has this report only. Budget 32: items 3 (other scenes' pictures) and 4 not reached.

## Item 1: the orange line, not found (low confidence on the cause)
- In a crop of R3 it is a 2 to 3 row line from about x 30 to 305 in rows about 62 to 66: under the VFO B line and "STEP 100 Hz", above the scope's first row (67), in the top area's last rows. It has two raised, thicker stretches: about x 128-139 and x 224-258, the second centred on the RX centre line. Its colour matches the amber centre line.
- It is not the live trace: the live peak is at x 40, with nothing under the first bump. Its shape (flat, with raised bumps) looks like a scope trace or a filter-width line drawn earlier, in a different layout, and never cleared: nothing on the main view redraws rows 63-66 after the frame.
- Not UHSDR's filter-width line in this layout: `UiSpectrum_DisplayFilterBW` returns while the main view is up, and in this layout it would draw at the spectrum's bottom, not its top. Its full-width part is Black, which would not show. Also not the S-meter scale (x 196 on, white and green), the lower meter (x 196 on, row 65, 62 px white + 105 px red) or the step underline.
- panelsim's `main` scene doesn't show it: rows 63-66 are all black there. So the line comes from a path the scene doesn't run: start-up with the device's stored settings, an apps screen or menu and back, or a layout switch.
- First pass changed nothing for it. Then the addendum (fork 9523be48): each full redraw of the main view (`Pmr171MainView_DrawFrame`, which runs on entry and after the menu, SET or apps) first fills every top-area row that no item draws with the background. That is rows 50-66 at full width (the VFO line's box down to the scope), the left margin and the gaps around the S-meter in rows 20-49. The frequency's own cell is left alone. In panelsim `main` the VFO line still shows in rows 50-62, and rows 63-66 are background. No amber pre-fill scene (out of calls). On the radio, a split TX frequency in the VFO line shows only once UHSDR redraws it: not checked.

## Item 2: no band between spectrum and waterfall (fork 99ef1e57)
- `UiSpectrum_CalculateLayout`: `graticule.h = 0` while the main view is up. The glue sets `graticulePowerupYpos` to `spec.y + spec.h`. The scope gets the 16 rows back, and the waterfall starts right under it. The share constant is unchanged.
- The PMR-171 branch of `UiSpectrum_DrawFrequencyBar` prints the edge frequencies at `scope.y + scope.h - 11`, inside the scope's bottom rows, and no longer clears a band. State 5 calls it again after `UiSpectrum_DrawScope`, so the trace doesn't wipe the labels. The clear under the scope is skipped when the band is 0 rows.
- Not done: the mockup's dB label at the scope's top left. The labels print on `SCOPE_BG`, so each one sits on its own background box over the trace. The mockup prints them over the trace with no box.

## Checks
- panelsim `check.py` on fork 99ef1e57: host build 0 warnings, main build 0 new fork warnings, 23/23 scenes pass. In `main.png` the scope now fills rows 67-124 and the waterfall starts at 125, with no band; the edge labels are in rows 116-124. On the base 74d47317 it also passed 23/23, with rows 63-66 black. The other scenes' `cmp_*.png` were not looked at.
- `make -s -C firmware check test` on main cfa9aa3 + fork 99ef1e57: stopped unfinished after the brief's waits (about 9 min); every suite it reached passed (rxpanel, cwpanel, calib, keys, spipll, eepromcal, 0 failures), the rest were not run.

## Next
1. The orange line: on the device, after start-up and again after a menu or apps screen and back, read rows 60-66, or photograph them. Then run `ts.graticulePowerupYpos`, `ts.spectrum_size` and the flags as the device has them, through a panelsim scene. Find which draw puts pixels there.
2. The dB label at the scope's top left, and labels without a background box: a print with no background, redrawn after the scope.
3. Look at every scene's `cmp_*.png` for anything cut or overlapping; the split picture against the mockup.
4. ui-finish-2's items 3 and 4: the TX triangle, the fill-count scene, and the `spec` and `wf` pictures.

## Addendum (2 Dec 04:45 UTC): results on main (this commit) + fork 9523be48
- Edge labels with no background box: not done. `Pmr171Font_Print` always blends with its background colour and has no transparent mode, so this needs a new print call that reads or skips the background.
- `make -s -C firmware check test`: finished, 152 lines, no failure and no make error (the last suite was test_send_glue_rx: 7 checks, 0 failed).
- panelsim `check.py`: host build 0 warnings, main build 0 new fork warnings, 23/23 scenes pass.


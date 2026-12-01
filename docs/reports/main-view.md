# main-view report

Branch `main-view` in both repositories. Main repo `298bf24` (code), fork `4701f2d8`. Budget ran out before the checks finished: see Next.

## Done
1. Main view (fork `4701f2d8`, main `298bf24`): `firmware/mainview/` holds the layout table keyed by model id and board variant A (`mv_layout_for`; PMR-171 = model 6, any variant; no row: the build's default model's), the mockup's colours as RGB565, its frequency, width and S-label formats, its S-meter scale (`frac`), and the key labels per view. Host test `test_mainview` (27 checks) passes. `drivers/pmr171/pmr171_mainview_glue.c` copies UHSDR's 320x240 layout, moves the frequency to 4,16, the second frequency to the VFO line (y 40), the S-meter box to 178,18 132x17, volts to the VFO line's right, and the spectrum window to 0,52 320x176 with no title row and the labels row ending the 60 px spectrum (graticule at 96), so the waterfall is 112-228. It draws the status strip (VFO, mode, filter width, NR/NB), the S-meter (scale and amber/red bar from UHSDR's count), the VFO line's labels (B, or TX B in split; STEP) and the key line. In `ui_driver.c` under `PMR171_BOARD`: F1-F5 buttons, the TCXO/temperature box, the encoder boxes, band, memory label and UHSDR's own mode, step, filter and power boxes are left off; the ones that change state redraw our strip instead.
2. Pictures: `tools/mockup-shot.js` renders the mockup's main view at 320x240 (IBM Plex loaded in headless Chromium, so no fallback was needed): `build/panelsim/mockup_{main,lsb,fm,strong,split}.png`. panelsim scenes added: `fm` (29.600 FM), `strong` (the centre carrier at full level), `split` (VFO B 5 kHz up), `startup` (stops at the start-up hold): `build/panelsim/{main,lsb,fm,strong,split,startup}.png` once the check runs clean. The difference list was not made (see Next).
3. Start-up screen: "PMR-171 open firmware" and "Version ..." in place of the OVI40's name and UHSDR's line; no hardware licence or creator lines. No EEPROM, no temp sensor and (in the RX image, `PMR171_RX_ONLY`) PA bias 0 are gathered into one grey line "As expected: ..." with no boot delay; everything else still logs and delays.
4. panelsim fixes for the fork base `bd15abe0` (broken before this job): the stub lacked `HAL_GetTick` (panel-diag's command log), and the decoder refused panel-diag's read-back command 0x04; reads 0x04, 0x09, 0x0A, 0x0C, 0xDA-0xDC are now taken with their clocked bytes as parameters.

## Checks (on `298bf24` / `4701f2d8`)
- `make -C firmware check test`: cores compile clean; the full suite was still running at hand-back (log `build/main-view-logs/fwtest.log`).
- `tools/panelsim/check.py`: exit 1 on the first full run; cause not read yet (`build/main-view-logs/panelsim3.log`).
- `firmware-pmr171`: 0 warning lines in its log so far; `firmware-pmr171-rx` queued. Both in `build/main-view-logs/`, run by `run.sh`, pid 2245754 (detached).

## Known differences from the mockup (by design or UHSDR's limits)
- Text is UHSDR's 8x8 and 8x12 fonts, not 9-10 px Plex Mono: the key line fits three of four pairs ("BAND bands" cut), and S-meter labels that would overlap are skipped. A 5-6 px font would fix both.
- Background is black, not #0a0a09; the spectrum and waterfall keep UHSDR's colours, grid and passband marking, not the mockup's amber palette, filled trace and TX marker.
- No clock, AGC or PA power in the strip yet; the VFO line's right shows volts, not the S-label (the meter choice is `ui-keys`'s).
- No step underline under the digit; UHSDR's split frequency layout not checked against the mockup.

## Hooks for ui-keys
`Pmr171MainView_SetKeyBar(bool)` and `_KeyBarOn()` (5 s after a key press, always on in SET), `Pmr171MainView_Refresh()`, `mv_keys(view)` with `MV_VIEW_*` for other views' label sets, `pmr171_mainview_variant_a` for the expander's variant A.

## Next
1. Read `panelsim3.log` and fix what fails; then read `fwtest.log` and the two build logs (warnings 37/37, layout, EEPROM, pin and bool-order checks).
2. Compare `build/panelsim/*.png` with `mockup_*.png` and list each difference here.
3. Then the other views in screen-plan order: `ui-keys`, `ui-apps`, `ui-modes`.

## main-view-2 (in progress)
Next: glue colours, strip, VFO line, step underline, spectrum hooks; then pictures and checks.

# rx-waterfall-3: the trace's edges and centre line, the Spectrum panel's rows

Brief `docs/briefs/rx-waterfall-3.md`. Branch `rx-waterfall-3` in both repositories: main fd6ace2 (code), fork 4e3c3132 and c40dddda.

## 1. The trace (fork 4e3c3132)
- `ui_spectrum.c`, PMR-171 only: each column's top colour now runs up to one row under the higher of its two neighbours' tops, so steep sides join as `drawSpec`'s polyline does, in place of the old stair of 1-pixel tops. A new 480-entry array keeps the top of the line drawn above each column's fill (`old_pos` still holds the fill's top), so the next frame erases only that part, with the grid put back by UHSDR's own erase path; every place that resets `old_pos` resets it too.
- The centre line: the marker's column is no longer drawn by the trace, so the amber line stays whole over the trace and fill, as `drawSpec`'s `R(160,y,1,h,C.amb)`. Its position is unchanged: UHSDR's carrier marker (`rx_carrier_pos` plus the CW or digital mode's marker offset).
- Write time, by estimate at 32 MHz (0.25 us a byte): a vertical run costs a window set (11 bytes, about 3 us, plus chip select and CPU, guess 2 us) and 0.5 us a pixel. On a band with noise, about half the columns get a 2-4 pixel join and about as many an erase: near 160 x 2 x 6.5 us, so about 2 ms a frame. Worst case (every column swinging the full height each frame) is two extra full rewrites of the scope area. Not measured: Next 2.
- Test: none on the host (the drawing runs only in panelsim and on the radio); panelsim builds it and all 19 scenes pass.

## 2. The Spectrum panel (main fd6ace2, fork 4e3c3132, c40dddda)
- `firmware/uikeys`: a new row source `UK_SRC_SPEC` and `uk_spec_to_uhsdr` / `uk_spec_from_uhsdr`. The panel has three rows, all bound, no ` *`:
  - Span: 48, 24, 12, 6, 3, 1.5 kHz, UHSDR's magnify 0-5 (as CAT 0x22 sets it), default 48 kHz.
  - Range: 5, 7.5, 10, 15, 20 dB a division, 1, 2, 3 S-units a division: `ts.spectrum_db_scale` (DB_DIV_5 to S_3_DIV), default 10 dB.
  - Waterfall speed: slow, medium, fast = UHSDR speed 20, 10 (its default), 5 (7.5, 15, 30 lines a second before the bus cap). Speed 0 (off) shows as slow; the panel never writes 0.
- Defaults I chose: the Reference row is gone (UHSDR's scope sets its own level; there is no fixed reference to drive), and the mockup's 96 kHz span is gone (the IQ rate is 48 kHz). Range is per division, not the mockup's 60/80/100 dB total.
- Glue `pmr171_uikeys_glue.c`: the panel reads the three on opening and sets them as UHSDR's menu does (`UiDriver_SpectrumChangeLayoutParameters` after span or range).
- Test `test_uikeys`: every panel value round-trips through UHSDR's value and stays in UHSDR's range, every UHSDR value (and out-of-range ones) maps into the panel's range, defaults equal UHSDR's. Failed before the change (the rows were `UK_SRC_NONE`, four rows). 7193 checks, 0 failed.

## 3. Pictures
- panelsim `check.py`: 19/19 scenes pass on main fd6ace2, fork c40dddda.
- `compare.py`: not done. It found no mockup shots (`mockup_main.png` and others missing): `mockup-shot.js` was not run, out of calls. I did not look at the pictures.

## Still differs from the mockup (from the code, not from pictures)
- The mockup's line is anti-aliased and 0.7 px wide; ours is 1 px, solid.
- No reference level label or fixed reference; range per division.
- The centre line sits on UHSDR's carrier marker, which is x 160 only when the carrier is centred (my guess: not at magnify 0 with the IF translated).

## Checks
make check test on main fd6ace2: ran to the end (checked by the coordinator 01:35 UTC), no failure lines, last line "test_aprs_glue: 4 checks, 0 failed". The FAILED that stood here came from a filter that took "0 failed" lines for failures.

## Next
1. Run `mockup-shot.js`, then `compare.py`; look at the main, spectrum and waterfall scenes and list what differs.
2. On the radio: the trace's added write time (the `diag` frame time before and after), and how the joins look.
3. If the owner wants a fixed reference, it needs UHSDR's scope AGC off and a level offset: a job of its own.

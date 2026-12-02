# web-spectrum: report

Fork `web-spectrum` 5fe3181e (from 62a9ddd6), main `web-spectrum` (from 1aec79d).

1. **The frame's centre.** `Pmr171Spectrum_Read` (`pmr171_cat_glue.c:430-433`) shifts the 512 bins by the translate at magnify 0, so the points' middle is the LO minus the translate; above magnify 0 the zoom is already centred there (`ui_spectrum.c:2409`, `bin_offset` 0). The LO is the dial plus the CW dial offset plus the translate (`radio_management.c:655-669`), so the middle is the dial, or in CW the dial plus the CW dial offset (minus the sidetone in USB CW, plus in LSB CW). Before: `centre_hz` = `rx_hz` = `df.tune_new` (+ `freq_delta()`), `pmr171_oproto_glue.c:953`, 248. Outside CW they agree with the points at every magnify: no 12 kHz error reaches the web app. In CW they did not: the web app put its line and passband on the zero-beat point, a sidetone (e.g. 600 Hz) away from the carrier the dial shows, and its edge labels were off by the same. In the DIGIQ case (`ts.xlat` 0, DIGIQ source) `centre_hz` and `rx_hz` both carry the translate while the points are centred on the dial: the labels read in `rx_hz`'s terms (the LO, as the CAT and the frequency box do), and the line and click-to-tune still land on the signal, so it is left as it is.
   Fix (fork 5fe3181e): `centre_hz = df.tune_new + freq_delta() + CW dial offset`, as the radio's labels count it (`ui_spectrum.c:1938`). Re-centring the points instead would have moved the stock CAT spectrum too. The glue has no host seam (it reads `ts`, `df`); the check is: in CW with a steady carrier tuned to the sidetone pitch, the web app's line sits on the carrier's peak and the edge labels match the radio's. Not checked: a half-bin (47 Hz) offset from the even point count.
2. **Tuning line** (main, commit below): token `--tune`, the trace mixed 60 % with the page, as the radio's #996c24 is its amber at 60 % on black: light #b88e61 (trace #8f4c06 on #f5f1ea), dark #996d30 (trace #f0a845 on #171411). The waterfall draws no line (`addWaterfallRow`), unchanged; the passband stays.
3. `docs/protocol.md`: the SPECTRUM row says what `centre_hz` is.

Tests: `test_oproto` 80 good, 62 bad vectors, 0 failed; `node --test web/test/` 79 of 79 passed. ARM build `firmware-pmr171-rx` on fork 5fe3181e: passed, bank 1 106828 B free, layout, EEPROM and pin checks ok.

Owner: in CW, check the line and passband sit on a carrier you hear at the sidetone pitch; in both themes, the line reads dimmer than the trace.

Next: merge both branches, then the owner's look in the web app.

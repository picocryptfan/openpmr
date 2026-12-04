# wf-white: image AB's waterfall shows only white

Job wf-white, 4 Dec 2026. Reads of the diffs only; no device, no build, panelsim not run (budget). Fork lines are at f049ff69.
Brief vs code: AA to AB is not five branches. The fork diff 96ead058..f049ff69 holds 163 commits (44 merges, also NB, LMS NR, notch, SSTV, WeFax, Olivia and flash-trim).

## How the waterfall is coloured (unchanged from AA to AB)
- PMR-171 builds colour a column by its trace height (`ui_spectrum.c` ~1264, `PMR171_BOARD`): index = height x 63 / (scope_size - 2). Index 63 is the palette top, 0xfff2d2, near white (`firmware/mainview/mainview.c:14`).
- The scope is 64 rows (`MV_SPEC_H`, mainview.c:20) at DB_DIV_20, 80 dB (`ui_spectrum.h:72`): about 1.25 dB a row. `diag` says every setting is at its default: WFALL_GRAY (overridden by the PAL), the default AGC rate, DB_DIV_20.
- The scope's AGC moves `sd.display_offset` until the lowest bin sits 5 rows up (`ui_spectrum.c:1752`). It takes `min1` over all `spec_len` bins in `UiSpectrum_ScaleFFT` (1736). That happens before `UiSpectrum_Pmr171MaxBins` keeps each column's highest bin (1745).
- A near-white column (index 52 or more) is 51 rows up, about 57 dB above the lowest bin.

## Suspects, ranked
1. **Levels: the floor is set by a stop-band bin, and RF in lifts the rest (likely, about 65%).** On AA the RF path was off, so the in-band floor was the codec's own and close to the edge bins. On AB, expander 2 at 0x1848 switches RF in. The in-band noise rises, but the bins past the codec's decimator edge (the outer ~10% of +-24 kHz) stay at the digital floor. The AGC pins those few bins at row 5. Max-binning lifts every column, so the whole width sits 50 to 60 dB higher, at the top colour. Nothing in the diff touches this code (`ui_spectrum.c` gained 4 lines, the SSTV cover check). Only the input changed. This predicts the spectrum line is pinned at or near the top too.
2. **Levels: the codec input clips (possible, 20%).** If RF in drives the ADC to full scale, splatter covers the whole band, with the same result as 1 if the edge bins stay low. `ads.adc_clip` is set at `audio_driver.c:2646`.
3. **Draw path, panel-speed's RAM band (unlikely, 5%).** The waterfall draws through `UiLcdHy28_BulkPixel_*` (`ui_spectrum.c:1329-1437`). Only `pmr171_uiapps_glue.c:115,340` open a band, and both close it. The waterfall is affected only if `pmr171_band.on` stays 1. Then its rows go to RAM and never reach the panel, which shows a frozen picture, not white.
4. **Clocks (ruled out by the numbers).** SAI1/2 run from PLL2P before and after: HSE 16 / M10 x N192 = 307.2 MHz, / P25 = 12.288 MHz (`basesw/ovi40-h7/Src/main.c` ~318-336). parity-fix changed only the VCO range, wide to medium; medium is the in-spec range for a 1.6 MHz input. SPI1-3 went from 96 to 64 MHz (PLL3P 2 to 3), which only slows the panel. The ADC (PLL3R, 96 MHz) and USB (PLL3Q, 48 MHz) are unchanged. The sample rate the spectrum assumes did not move.
5. **NaN in the FFT from the new DSP (unlikely).** NaN would set `display_offset` to NaN, and the conversion to uint8 gives index 0, which is black, not white.
6. **SSTV/WeFax cover (`Pmr171Dec_Covers`, dec_glue.c:75).** It stops the redraw only while that decoder is open, which leaves a frozen window, not white.

## SWD reads that settle it (row `symbol`, reads only, radio in receive, antenna on and then off)
- `sd.display_offset`: 1 and 2 predict a large negative value that moves by tens of dB when the antenna comes off. 5 predicts NaN (0x7FC00000).
- `sd.FFT_AVGData`, first 8 and middle 8 entries: 1 predicts the edges 1e5 or more below the middle (50 dB or more). 2 predicts a flat high middle.
- `sd.waterfall`, one row (`slayout.wfall.w` bytes at `sd.wfall_line`): 1 and 2 predict nearly all 50-63. 3 predicts values that change while the panel stays the same. 5 predicts 0.
- `ads.adc_clip`, `ads.adc_half_clip`: 2 predicts 1. 1 predicts 0.
- `pmr171_band` (first byte, `.on`): 3 predicts 1. All the others predict 0.
- Clocks: no read needed. The values are fixed in code and the same on both images.
- The owner's answer settles most of it: a spectrum line pinned at the top that drops with the antenna off means 1 or 2.

## Fix I'd make (not made; small)
In `UiSpectrum_Redraw` case 4 (PMR171 only), take `min1` after `UiSpectrum_Pmr171MaxBins` from the displayed columns (`arm_min_f32` over `sd.FFT_Samples[0..slayout.scope.w)`), not over every raw bin. The floor then follows the in-band noise the owner sees. If 2 is confirmed, the input gain or attenuator also needs a step down when `ads.adc_half_clip` is set.

## Next
Run row `symbol` for the five reads above (antenna on, then off). If suspect 1 is confirmed, a fix job makes the change above with a host test (`ui_spectrum` scaling with low edge bins), then panelsim AB vs AA through `tools/capped.sh`.

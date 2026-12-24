# freqcal-hide: the Freq. calibration row hidden, and how a frequency calibration could work

Job freqcal-hide, 20 Dec 2026 (UTC), branch `freqcal-hide` from master `dfd90147`. Owner's question 86: hide the row until it works, and study how the stock applies its frequency calibration and how ours could. Read only: no radio.

## Done

- `d477137d`: Settings › System "Freq. calibration" (id 75) moved to `ST_M_NONE`, as the CW threshold was. Store id, stored value, range, `ST_F_TX` flag, help and the glue's setter (`pmr171_uiapps_glue.c`, case `ST_R_FREQ_CAL`) are unchanged. `test_settings` now expects five hidden rows and allows key 75 among them.
- `196228b2`: `test_menuwalk` expects `ST_ROWS - 5` rows on the pages. Before it, on `d477137d`, `test_menuwalk` failed at `test_menuwalk.c:331` (`rows == ST_ROWS - 4u`). That failure is the hide taking effect.
- `bd83e8d6`: `development/hidden-settings.md`, new section "Frequency calibration row hidden".
- The link and CAT: the row stays in the table under its id, so the link's settings commands, which go by the row's id, still reach the setter. Whether the link's menu read lists hidden rows was not traced. Our CAT's 0x55-0x64 are the stock's per-band calibration values (`docs/reports/bw-cat-trace.md`), not id 75. No CAT command reads or sets id 75.

## Study: what sets the frequency on this board

- Receive LO: the SPI4 PLL (part unknown), a fractional-N synthesizer with an 88 MHz comparison frequency. LO = dial + 132 MHz below 64 MHz, + the IQ offset. Ours: `firmware/spipll` (`docs/hardware-reference.md`, "SPI4 PLL: the receive LO").
- Its reference: not known. 88 MHz is 4 x 22 MHz, and the Si5351's CLK1 is set to 22 MHz on every receive. The board layout also shows a 22 MHz crystal in the LO section. Whether CLK1 or that crystal feeds the PLL is open (`hardware-reference.md`, "CLK1's 22 MHz"). It would be settled by a continuity trace from the CLK1 pin, or by a test build that moves CLK1 by a few ppm while a known carrier is watched.
- Transmit (outside FM, and FM up to 17 MHz): the Si5351's CLK2 at 4 x the TX IF, mixed with the BK4819's carrier at dial + IF. FM above 17 MHz: the BK4819 alone at the dial. A vendor page (not checked on the board) puts CLK0's 26 MHz on the BK4819 as its reference. The Si5351's own reference is reportedly a TCXO of +-0.5 ppm (not checked).
- If CLK0, CLK1 and CLK2 all come from the one Si5351 reference, one ppm figure scales the receive LO and both transmit terms alike. That is not known while CLK1's destination and the BK4819's reference are unconfirmed.

## Study: what the stock does

- Id 75 (UHSDR's FREQ_CAL, +-1499 tenths of a ppm, `ts+0x48`) is in the stock's descriptor table and in its menu as "Freq. Calibrate" (`docs/reports/calib-format.md`, `start-trace.md`). Where the stock reads `ts+0x48` is not traced. In UHSDR, setPPM scales the Si5351 crystal figure used on a retune. The stock keeps a RAM copy of 26 MHz for that arithmetic and rewrites CLK1 on every receive. So the value could move CLK1 and CLK2 in the stock, if its setPPM writes that copy. Not traced. A static read of the stock's Si5351 frequency routine, for a load of `ts+0x48` or a write of the RAM crystal copy, would settle it.
- A second calibration, id 546 (`+0x5dc`, tenths of a ppm), scales the BK4819 frequency word: value x (1 + c / 10^7). It applies only on transmit, since the stock never tunes the BK4819 on receive. The stock shows it only on its setup screen. Ours imports it read only and applies it in `firmware/txcarrier` (`bk_cal`) through `bk4819_freq_words`.

## Ways ours could apply it

1. Reference correction in the Si5351 plan. `Pmr171Osc_SetPPM` keeps the figure and rewrites the receive state from `si5351_rx_plan(26 MHz x (1 + ppm))`, and the TX plan uses the same crystal figure. Files: `pmr171_osc_glue.c`, `firmware/si5351` (PLL B becomes fractional; `si5351_frac` exists), `test_osc_own`, the si5351 plan test. This corrects CLK0 and CLK2, and the receive LO only if CLK1 is the PLL's reference (not known). The rewrite runs on the soft bus, from the main loop only. Radio check: the CLK1 test above first. Then a known carrier on receive, for example CHU or WWV in CW or USB: read the beat note's offset, set the ppm, and see the offset move by the arithmetic's amount.
2. Tuning-word offset. Scale the frequency passed to `spipll_tune` by (1 - ppm) in the tune glue (`pmr171_tune_glue.c` or `firmware/rfpath`). On transmit, fold the same figure into the BK4819 word beside `bk_cal` and into CLK2's IF (`si5351_tx_plan`'s offset). Files: the tune glue, `firmware/spipll` callers, `firmware/txcarrier`, their tests. This works whatever the reference is, because it corrects each output. It needs the error to be one ppm figure for all three paths, or a figure per path. The PLL's step is finer than 10 kHz through its second fraction. Its exact step after the DEN scaling was not worked out here. Radio check: the same known-carrier receive check. A transmit check needs a calibrated receiver on the far end and the owner's OK for the key-up.
3. Split: id 75 for receive only (way 2's receive half), with transmit left to the imported id 546 as now. This is the smallest change, and it touches only the tune glue and its test. It leaves two figures the user must keep in step, and the help would have to say that id 75 is receive only. Radio check: the receive check only.

Not known, and what settles it: CLK1's destination and the BK4819's reference (a trace or the CLK1 test build), whether the stock applies id 75 at all (the static read above), and this unit's actual error (the receive check with a known carrier).

## Checks

- Host: `test_settings`, `test_menuwalk` and `tools/settings-rows-check.py`. The counts on the final commit are in the pull request. No full suite and no panelsim: the merge check runs them.
- Firmware build owed: a merge check was running (in `merge-keep`), so `tools/build-uhsdr.sh` was not started.
- Docs made out of date: `docs/settings-app.md` lines 114 and 130 still place Frequency calibration in System. That is left to the coordinator, to keep this change small.

## Carry-up (carry-tx-e, 22 Dec 2026)
- Merge line (batch terms, merge commits): base 3155ab50 (e08c7937), then #66's approved head 145b00eb (f5271341); merges clean on the chain (batches 2-3, 260 277 208 214 66). With the base's fix-130-2 (173, CW offset) six rows are hidden: `ST_ROWS - 6u` in test_menuwalk, `hidden == 6u` in test_settings, 75 beside 173 in the every-model check (also beside #66's ctl-rx label check), and both sections kept in `development/hidden-settings.md`. On f5271341: test_settings 6435533 checks 0 failed, test_menuwalk ok.

## Fix (fix-188-uiapps, 22 Dec 2026)
- test_uiapps.c:235 still counted five rows on no page; 75 is hidden by `ST_M_NONE` as 173 is, by design, so the test was the side to change: `ST_ROWS - 6u`, 75 named in the message (7ddae2dd). Failed before: test_uiapps 67821 checks, 1 failed (on 4923beb0). On 7ddae2dd: test_uiapps 67821 checks, 0 failed; test_settings 6435533, 0 failed; test_menuwalk ok. No firmware change, so no build.

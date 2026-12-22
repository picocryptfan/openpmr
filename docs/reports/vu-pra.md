# vu-pra: V/UHF transmit, PR A (the DAC drive from the stock's keyed values)

Brief: `vu-pra` (22 Dec 2026), step 3 of the V/UHF TX plan. No radio, no key-up. The stock figures are Aram's run of 19 Dec, recorded in `docs/reports/vuhf-stock-readings.md` (#330). DAC values here are DHR8, the read DOR >> 4.

## Done
- `830c480ec`: `txsw_vu_ref` (txswitch.c), the stock's keyed DACs keyed by model, variant, band index and the setting as reported: 2 m (index 12) 100 / 140 at every setting; 70 cm (index 13) low 24 / 100, high 28 / 100. `txsw_vu_ref_match` compares a check block (`txsw_cal_check_fill`) with them. PMR-171 rows only: the TBR-119 and Q900 have none.
- `830c480ec`: gate g, `eepromcal_vup_factor` (eepromcal.c), a model, variant and band index table of the stock's keyed I/Q factor `ts+0x44`. Step 1 is the lowest read, step 25 the highest, straight between. 2 m: 0.0005 at every step (the reads span 0.0005-0.0100, and which value went with which setting is not reported). 70 cm: 0.020 to 0.400. Any other band or model: no drive. `Pmr171EepromCal_VuFactor` (glue) feeds it to `RadioManagement_SetBandPowerFactor` ahead of UHSDR's factor. `94da7fc39` fixes that function's comment.
- `PMR171_DAC_VU` is unchanged: filling it fails the build's roles assert (VHF/UHF drive on channel 1) and sets `TXSW_K_DAC_VU` known. The new table holds the figures instead.

## Our computed fill against the stock
- Agree in form. Every ch1 read is 4 x n (ours: 4 x (id 59 + power table - 100), less 4 off index 12). Every ch2 read is even (ours: 2 x TX level). Neither moves with the power setting, on 2 m or between 70 cm high 1 and high 20 (ours takes no step input: vu-trace §4 items 1 and 2 hold). On 70 cm, ch2 is the same at low and high and ch1 is 4 apart, one power-table unit.
- Values: not compared on one unit. Aram's EEPROM inputs were not read with the run, and our firmware fills check blocks only at 14.2 and 7.1 MHz. The reads imply, on his unit, id 59 + table[12] - 100 = 25 and level[12] = 70 (2 m), id 59 - 4 + table[13] - 100 = 6 (low) or 7 (high) and level[13] = 50 (70 cm). With made-up inputs that fit, `vu_cal` gives all three pairs exactly (test_txswitch).
- What settles it: on the same unit, id 59, the range (id 12 and the live `ts+0x128`), the power-table entries at index 12 and 13 in both ranges, and TX level ids 559 and 560. Or a V/UHF check block in our build, read on his unit.
- Confirmed by Aram's calibration check on Aram's unit (#333 comment, 22 Dec 2026 17:00 UTC: host code from f8808e7e over the stock's EEPROM cache, both bands at both ranges matched): "low" is range 1 and "high" range 0. Before that check it was inferred from the fit: The three 70 cm factors fit the stock's S/10 on range 1 and S/20 on range 0 with one base of 0.4 (0.4 x 1/10 = 0.040, 0.4 x 1/20 = 0.020, 0.4 x 20/20 = 0.400). The table keys by the setting as reported, not by range.

## ch2's 200 cap
Not settled by the data: the ch2 reads are 140 and 100, both under 200, and the same at low and high. In our code the cap can't act: `vu_cal` refuses a level above `TXSW_LEVEL_MAX` (100), so 2 x level is at most 200. Left as it is. Only a keyed DOR2 on range 1 at a band whose stored level is over 100 would show the stock's rule, and our loader refuses such a level anyway.

## PMR171_VU_CONFIRM: left at 0
The plan sets it once our computed check matches on the same unit, and that hasn't happened (above). Gate i doesn't refuse a key-up either: it trips after 25 meter results, with RF already out, so gate e would be the one refusal left. test_txswitch checks that the row's confirm is 0 and that 146.52 and 446 MHz are refused.

## For PR B
On the stock, 2 m FM put out 11.31-11.34 W at every setting, and 70 cm high 20 put out 6.72 W. Both are above the 6 W cap from 100 MHz (txprotect.c:30), and on 2 m no stock setting lowers the output. Whether `ts.tx_power_factor` changes RF on our V/UHF FM path (BK4819 from 28 MHz) is not known.

## Tests
On `830c480ec`: test_txswitch, test_txswitch_fill, test_tuner, test_eepromcal, test_txchain, test_pwrtab and test_vupower each exit 0 with no FAIL line; test_vupower again on `94da7fc39`. The new checks are new functions, so none failed before. Not run: the firmware build (queued with the coordinator's build queue), panelsim, the full suite.

## fix-333: review-333's findings (22 Dec 2026), all in `d340ec507`
- 1 (medium): `txsw_vu_ref_t` gains `range`, the stock range its setting implies (low 1, high 0, confirmed by the 22 Dec calibration check above; 2 m `TXSW_VU_RANGE_ANY`). `txsw_vu_ref_match` returns 0 when the check block's range differs. test_txswitch: low's values at range 0 now give 0 (the old code gave 1), high's at range 1 give 0, 2 m matches at either range. If the inference is wrong, the confirm step gets 0, never a false 1 at the other range.
- 2 (medium): `vup_rows` carry the mode read in (`EEPROMCAL_VUP_FM`); `eepromcal_vup_factor` takes the mode and gives no row for any other. `Pmr171EepromCal_VuFactor` passes `ts.dmod_mode == DEMOD_FM`, so USB, CW and digital on V/UHF get -1 (no drive), and `Pmr171TxSwitch_KeyUpRefused` now also refuses when `VuFactor` is -1: the existing reason, `TXPR_TX_NOT_KNOWN`. No new refusal code.
- 3 (low): `VuFactor` follows `HfFactor`: `eepromcal_hfp_path` (board not known on the PMR-171's row: -1), `pmr171_txcal.ok`, the board's own model and variant, and the range (not 0 or 1: no row).
- 4 (low): rows use `EEPROMCAL_ANY_VARIANT` (0); `VUP_ANY` removed. test_eepromcal: variants 0 and 7 both match.
- 5 (low): each step is now held at or under the stock rule this report infers: the highest read x S / sdiv, with S = step x sdiv / 25 rounded down (1 at least) and never under the lowest read. On 70 cm, range 0: step 2 gives 0.020 (was 0.036), step 13 gives 0.20 on both ranges (was 0.21). Steps 1 and 25 are unchanged. Range 1, step 1: 0.020, under the stock's inferred 0.040. 2 m: 0.0005 at every step, as before.
- 6 (low): test_vupower prints its line after every check. 7 (comment): radio_management.c names the bands with no path (74-118 MHz, 225-300 MHz, above 520 MHz), where UHSDR's factor applies and the key-up is refused.
- Tests: on `d340ec507`, test_txswitch, test_txswitch_fill, test_tuner, test_eepromcal, test_txchain, test_pwrtab and test_vupower each exit 0 with no FAIL line. Not run before the fix: the new checks went in with it. No host test builds the glue (review-333), so `VuFactor` and `KeyUpRefused` changes get only the firmware build. The coordinator's queued `fw vu-pra` line had not started when `d340ec507` was pushed. The runner logs the head it builds.

## fix-333-2: review-333-2's findings (22 Dec 2026), in `2b1198d15`
- M1 (medium): nothing blocked a mode set while keyed, on this branch or on the batch head `6fb4a25b` (traced): its keyed guards (#311, #260) defer a channel recall's mode, but CAT's `Pmr171Cat_ModeApply`, `cat_driver.c`'s mode set, the Mode key and a VFO swap reach `RadioManagement_SetDemodMode` keyed. Chosen: unkey, in `RadioManagement_SetDemodMode` itself, so every source is covered by one check. Keyed on the V/UHF path and the new mode not FM: the factor goes to 0 first (no block of the new mode at FM's factor, even when the unkey waits for the main loop), PTT and CAT's PTT drop, the reason is noted, then TUNE ends or `SwitchTxRx` goes to RX (else `tx_stop_req`), as a keyed move off the TX band does. Refusing the mode set was not chosen: callers (CAT's reply, the channel glue) take the set as done, so they would show a mode the radio isn't in. HF: the check is 0 off the V/UHF path, so nothing changes there.
- L1 (low): the confirm step reads 2 m output at both ranges (high and low), not one, before `PMR171_VU_CONFIRM` is set. The 22 Dec calibration check matched 2 m's DAC values at both ranges; whether the 19 Dec output readings keyed 2 m at both ranges is not known.
- L2 (low): kept. Range 1 reaching 0.400 at step 25 is the same choice as HF, within the highest read; no change.
- L3 (low): its own reason, `TXR_VU_MODE` (wire 70 by `TXR_AT(70)`, fix-333-3: master's relay-gate holds 63 and open pull requests hold 64-69; "TX off: V/UHF FM only", on the screen), from `txsw_vu_mode_refused` through `Pmr171TxSwitch_VuModeRefused`: a chain check after the V/UHF confirm check at key-up, and the mode-set unkey. `KeyUpRefused`'s `VuFactor` check stays behind it. The web names 70; `docs/protocol.md` lists it.
- Tests on `2b1198d15`: test_txswitch, test_txrefuse, test_txchain (16 checks alone, 117 pairs, 0 failed), test_vupower, test_txswitch_fill exit 0; web oproto.test.js 22 pass, 0 fail. The new checks went in with the fix, so none failed before it. The mode-set unkey in radio_management.c has no host test (not cut out): only the firmware build checks it, queued as `fw vu-pra`. Not run: panelsim (stub added), the full suite.

## Docs out of date
The plan's gate g row (no V/UHF rule) is out of date on this branch.

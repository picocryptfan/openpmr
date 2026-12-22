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
- Inferred, not read: "low" is range 1 and "high" range 0. The three 70 cm factors fit the stock's S/10 on range 1 and S/20 on range 0 with one base of 0.4 (0.4 x 1/10 = 0.040, 0.4 x 1/20 = 0.020, 0.4 x 20/20 = 0.400). The table keys by the setting as reported, not by range.

## ch2's 200 cap
Not settled by the data: the ch2 reads are 140 and 100, both under 200, and the same at low and high. In our code the cap can't act: `vu_cal` refuses a level above `TXSW_LEVEL_MAX` (100), so 2 x level is at most 200. Left as it is. Only a keyed DOR2 on range 1 at a band whose stored level is over 100 would show the stock's rule, and our loader refuses such a level anyway.

## PMR171_VU_CONFIRM: left at 0
The plan sets it once our computed check matches on the same unit, and that hasn't happened (above). Gate i doesn't refuse a key-up either: it trips after 25 meter results, with RF already out, so gate e would be the one refusal left. test_txswitch checks that the row's confirm is 0 and that 146.52 and 446 MHz are refused.

## For PR B
On the stock, 2 m FM put out 11.31-11.34 W at every setting, and 70 cm high 20 put out 6.72 W. Both are above the 6 W cap from 100 MHz (txprotect.c:30), and on 2 m no stock setting lowers the output. Whether `ts.tx_power_factor` changes RF on our V/UHF FM path (BK4819 from 28 MHz) is not known.

## Tests
On `830c480ec`: test_txswitch, test_txswitch_fill, test_tuner, test_eepromcal, test_txchain, test_pwrtab and test_vupower each exit 0 with no FAIL line; test_vupower again on `94da7fc39`. The new checks are new functions, so none failed before. Not run: the firmware build (queued with the coordinator's build queue), panelsim, the full suite.

## Docs out of date
The plan's gate g row (no V/UHF rule) is out of date on this branch.

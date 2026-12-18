# meter-curve: the forward meter's correction curve

Brief `meter-curve` (17 Dec 2026). Branch `meter-curve` from master `07961821`. No radio, no key-up. Code `b00e8465`.

## What F is
- F is the forward watts in brackets in `power-steps-16dec.md`: `pmr171_txlast.fwd_mw / 1000`, the meter's forward at the key-up's peak. That is the stock's curve (`meters.c` `power_from_adc`) on the average of 5 reads of ADC3 input 1 (PC3_C), x the band's forward trim, x the Power meter scale (setting 876). In code: `meters_power_t.fwd_x1_w` when the scale is 100.
- The scale and trims in force on 16 Dec are not in the readings (`steptable-readings.txt` has no `scales` word). The default is 100. If another scale was set, F was that scale x `fwd_x1_w` and the curve's k is off by that factor to the power 1.14. A `run.py diag` read of the record's `scales` word settles it, if the radio's settings haven't changed since.
- The curve takes `fwd_x1_w`, so it doesn't move with the scale.

## The curve (`b00e8465`)
- `meters_board_t` gains `curve_k[2]`, `curve_e[2]` ([0] HF, [1] V/UHF, picked by `meters_t.vu` as `limit_x100` is). PMR-171 row: HF 17.6 and 1.14 (`METERS_CURVE_K`, `METERS_CURVE_E`), V/UHF 0: not measured, so it reads as today. Another model's row with 0 reads as today.
- `meters_curve_w(b, vu, F)`: 17.6 x F^1.14; F itself under the 0.05 W no-carrier floor, for NaN, or with no curve.
- `meters_feed_pwr_trip`: the shown forward (`m->pwr.fwd_w`, its dBm too) becomes the curve x the meter scale. The figure that changes is what's shown. Reflected keeps today's (scale x the stock's watts): the curve was fit on forward only. SWR, the SWR trip, the floors and the FM loop's F (`loop_fwd_w`) are unchanged.
- The watt limit (`trip_fwd_w`) is the larger of today's figure (14.12 x F, and the scale on the stock's watts, at both trims) and the curve's shown watts. NaN in any of them stays NaN (counted as over). A wrong curve can make it act sooner, never later.
- Effect at the default HF limit of 21 W: on 40 m at step 25 (23 W on your meter, F 1.30) the limit read 18.4 W before and now reads about 23.7 W. It now acts there. That is the limit doing its job, but those steps will stop with "TX OFF" until the limit is raised.

## Per-radio correction
- The existing Power meter scale does it (setting 876, 50-5000 %, default 100, Settings › Transmit). On a board with a curve its percent now applies to the curve's forward watts: the tester's radio that reads about 20 % high at 1 to 1.5 W on 40 m sets about 83. No new store id. Its help text now reads "100: none".
- A saved scale other than 100 now multiplies the curve. Aram's radio had 5000 % on test.11 (16 Dec): it will read about 50 times high, and the watt limit will act at once. Set the scale back to 100 after flashing this.
- Privacy: 17.6 and 1.14 are a fit of the table in `power-steps-16dec.md`, public since `7d3c3c41`. They hold nothing that table doesn't. Neither holds ADC counts or trims, and F mixes the two, so neither gives the unit's EEPROM trims. Checked against the files named here; high confidence.

## Raw counts (condition 3)
- TXL2 (master) keeps `counts` (forward low 16, reflected high 16, the averages at the forward peak, before any floor) and `scales` (trim low 16, meter scale high 16). TXL3 in `origin/pa-record` keeps both and adds the supply words. Nothing changed there.
- `fwd_mw` now records the shown (curve) watts. A refit takes F from `counts` and the trim through the stock's curve, not from `fwd_mw`.

## Tests (`b00e8465`)
- New `test_curve` in `test_meters`: the PMR-171 curve values; the shown forward and its dBm; the limit = max(today's, curve's); a curve reading low (0.5 x F) leaves the limit on today's figure; one reading high is taken; V/UHF stays today's with its limit NaN; the FM loop keeps F; no carrier still reads 0.01 W. Each runs at 5 counts x 6 scales (50, 83, 100, 2300, 5000, 5001 out of range).
- Before the fix: master's `meters.c` doesn't build with the test (no curve fields, 15 errors). With `curve_shown` emptied: 3 failures (shown, limit, high curve).
- Passed on `b00e8465`: test_meters 0 failures, test_txprotect 0, test_pwrtab 0, test_settings 0 of 6433129, test_uiapps 0 of 68257. A first help text ran to 4 lines and failed test_settings 11 times; shortened.
- For the coordinator: `test_meter_scale`, `test_meter_floors` and `test_followup` check today's figure (the scale on the stock's watts, 14.12 x F). They now run on the PMR-171 row with its HF curve set to 0 (`today_init`, 6 `meters_init` calls swapped). Every assertion is unchanged. On the curved row, 10 of them failed, by design.
- Not run: panelsim (the help text changed), the full host suite, hamlib.
- Build owed: `tools/build-uhsdr.sh firmware-pmr171` was not started. Two merge checks were running (17 Dec, 08:35 UTC), and the brief holds heavy runs while one does.

## Next
- The build above once no merge check runs; then the radio rows below.

## Docs made out of date
- `tx-meter.md` § Fix and `power-watts.md` (the scale as % of the stock's watts), `meters.h`'s scale comment (updated here).

## Radio rows (each key-up needs your OK; FM, your antenna through the ATU)
1. Note Settings › Transmit › Power meter scale, then set it to 100.
2. 40 m 7.165 MHz: steps 9, 11, 15 and 20, 5 s each. For each: your meter's watts, ours, and `run.py diag` (counts, scales). Expected: within -8..+7 % from 5 W.
3. 80 m 3.6 MHz: the same steps.
4. 40 m step 25 with the HF watt limit at 21 W (`TXPR_WATT_HF_DEFAULT`): expect "TX OFF" within about 25 readings. Then at a limit of 30 W, expect no trip, and compare the readings.
5. If a band reads off by a steady percent, set the scale to your meter / ours x 100 and repeat one row.

## Fix round 1 (Aram's review of #107, 17 Dec 2026)
- Merge of origin/master (79 commits): 973af435. Two conflicts, both settled by keeping master's field and adding the curve's after it: `meters.h` `meters_board_t` keeps watt-protect's `limit_measured`, then `curve_k[2], curve_e[2]`; `meters.c` the PMR-171 row keeps `{ METERS_LIMIT_X100, 0 }, 0` and adds `{ METERS_CURVE_K, 0.0f }, { METERS_CURVE_E, 0.0f }` after it, in the struct's order. The other `meters.h` hunk (watt-protect's comment) merged by itself.
- Item 1, the pair (72325ccb): `meters_power_t` gains `rev_x1_w`, the stock's reflected (after its floors and its share of forward, no scale, no curve), and `meters_ratio_pair()` gives `fwd_x1_w, rev_x1_w`; the glue passes that pair to `Pmr171SwrSweep_Reading` and `Pmr171Tuner_Reading`, so the tuner's `TUN_MIN_CALC_W` floor, its SWR and its auto trigger (all from `rd_fwd, rd_rev`) take it too. Test `test_pair`: forward count nearest 1 W, reflected counts for a true SWR of 3 and 10; with the old pair it failed twice (3 read 1.27, 10 read 1.48), with the fix 0 failures.
- Other places checked: the SWR trip (`trip_swr`) and the meter's SWR (`pwr.swr`) were already worked out before the curve, from the stock's pair; TX_STATE's `swr_x100` is the trip's; the app shows TX_STATE's numbers and forms no ratio; the key-up record's SWR is `pwr.swr`.
- Default chosen: the pair is at x1 (no meter scale). Before the curve the sweep and tuner got both watts x the scale, the same ratio; at the scale's default of 100 the floor reads the same watts as before.
- Item 2, the scale (3105543a): a new store id, 988, rather than a one-time reset. The store reads a missing id as the default (`UiReadSettingEEPROM_UInt16`), so no migration code runs and the old value at 876 is left unread, not erased. A reset would need a marker id of its own and code that runs once on every radio. 879 and 964-987 are taken on open tuner branches (tuner-memory-build and five more), so 988; `EEPROM_FIRST_UNUSED` 989, 964-987 left for the tuner memory (48 B of RAM cache until it merges). `test_settings` takes 988 as a store id, `test_fmapp` expects 989. Help text: "The power readings x this, after the curve. 100: none. Test.11's value is not kept."
- Docs (e3594096): README's power meter known issue and the test.11 notes (known issue and step 2) say the next test build starts the scale from 100 and to leave it there; `docs/stock-firmware.md` names 988.
- Build: `tools/build-uhsdr.sh firmware-pmr171` on 3105543a (e3594096 changes only docs): rc 0, 36 warnings, 0 errors, bank 1 108,720 B free, every check after it ok.
- Tests on e3594096: test_meters 0 failures, test_txprotect 0, test_tune 0, test_tuner 942 checks 0 failed, test_swrsweep 65 checks 0 failed, test_txcarrier ok, test_settings 6,433,141 checks 0 failed, test_fmapp ok. No full suite, no radio.

### Follow-ups (no code)
- TX_STATE and the app: `fwd_dw` is the curved forward x the scale, `rev_dw` the stock's reflected x the scale, side by side (`pmr171_oproto_glue.c` TX_STATE, `web/oproto.js` Forward and Reflected rows), so reflected looks far too small next to forward; the SWR beside them is right. The radio's own milliwatt pair (`ui_driver.c`) and the key-up record (`fwd_mw` curved, `rev_mw` not) are the same.
- `steptable.py` (#94, `link-ptt-log`) divides the record's forward by the scale and tests it against the 0.08 W floor; it now gets the curve's watts (17.6 x F^1.14, about 1 W at F = 0.08 W), so the floor test passes far below the real floor, and its reflected-against-forward check is weaker. #70's `txrows.py` `unscaled_w()` does the same. Both need F: from the record's raw counts on the stock's curve, or a `fwd_x1` peak added to the record.
- Bands on the curve with no measurement: 60, 30, 15, 12, 10 and 6 m (the curve is the HF row's, used below `vu_from_hz`). Aram's two 40 m readings are about 20 % under the curve: a per-radio correction is still owed.
- `firmware/txcarrier/txcarrier.h` still says "setting 876" in a comment about the meter scale (fm-10m's history); left as is.

### Next
Coordinator: review #107 again with Aram's two items; the merge check.

## Fix round 2 (review of #107 at e16cc110: M1, M2, L2, the pair's size)
- M1 (`da871e06`): `ui_configuration.h`, right after `EEPROM_FIRST_UNUSED`, fails the build when the meter scale (988), PA temp limit, tuner search or the power table's last id is at or above `EEPROM_FIRST_UNUSED`; when `EEPROM_PMR171_TUNER_MEM` or `_TUNER_SWR` is defined, also when 879 or 964-987 is, or when the meter scale falls inside 964-987. Whoever merges a tuner branch after this keeps, in order: `TUNER_SEARCH 877`, `PA_TEMP_LIMIT 878`, `TUNER_MEM 879`, `PWRTAB 880`, `TUNER_SWR 964` (in place of the "964-987: left for the tuner memory" comment), `METER_SCALE 988`, `EEPROM_FIRST_UNUSED 989`, then the check block unchanged; test_fmapp expects 989.
- M2 (`272af3b4`): the key-up record's factor word now carries, in its high 16 bits, forward before the curve and the scale (`fwd_x1_w`, mW, to 65535) at the forward peak; 0 in images before this. Same 15 words and magic. `run.py diag` masks the factor to its low 16. `txrows.py` writes "raw forward W" in each row file, adds "ratio owner / raw forward" to the owner's notes, and rows 5-8 now give `limit_x100` (the mean x 100, to the nearest 10) from those ratios, never from the peak forward. An image without the raw forward gives no factor. "ratio owner / peak forward" stays, as the curve's error. Lines #70 will meet in `txrows.py`: `owner_notes` 274-276, `ratio_lines` 296-308, `checks` 446-447.
- Tests: test_txlast checks the high 16 bits (1.6004 W read as 1600). test_run: `test_tx_row_owner_watts_and_ratios` now feeds 5.6 W over a raw 0.4 W (14.000, `limit_x100` 1400); its old "scale ... 2300" line tested the behaviour M2 removes, so it changed with it. New `test_tx_row_ratios_need_the_raw_forward`.
- Pair's size (in `272af3b4`): `test_pair` also runs at meter scale 2300 and checks the pair is the same as at 100, and at 100 equal to the stock's watts.
- L2 (`004f8bc2`): Watt protection help: "Always on: over this, TX stops. It acts at the shown watts or sooner. VHF/UHF: 6 W at most."
- Not done (not in this round): L4 (oproto_glue.c:1372 cast), the retired id 876 in test_settings, the glue and the two-trim curve cases.

### Next
Build `firmware-pmr171` and run test_meters, test_settings, test_fmapp and the txrows tests once the merge check of e16cc110 ends.

## Fix round 3 (review of #107 at 3e83decc: L1, L2, L4; 876 in test_settings)
- L1 (`f0a02578`): `ui_configuration.h` now also stops the build when `EEPROM_PMR171_METER_SCALE` is 879, inside the power table (880-963), on the tuner search (877), the PA temp limit (878) or the tuner's settings (566-618), or on `EEPROM_PMR171_TUNER_MEM` when a tuner branch defines it. Proof (throwaway, not committed): the header's PMR-171 id block run through `gcc -E -DPMR171_BOARD` with the scale moved: 879, 880, 900, 963, 877, 878, 566, 570, 571, 618 and 989 fail; 988 and 619 pass; with `-DEEPROM_PMR171_TUNER_SWR=964`, 970 fails. The guard checks the meter scale against these ids only, not against every id below 989.
- L2 (`f0a02578`): the guard's comment lists, in plain words, what each block checks.
- L4 (`f0a02578`): the METERS message's forward goes through `oproto_x10` (clamped, NaN and negatives 0), as TX_STATE's does, instead of a straight cast.
- 876 (`f0a02578`): test_settings refuses a row on the retired id 876.
- Tests at `f0a02578`: test_settings 6433141 checks, 0 failed; test_meters ok, 0 failures.
- Not built: `tools/build-uhsdr.sh firmware-pmr171` at `f0a02578` waited on the build lock behind the merge check running in `cw-fix`, and was stopped (process group checked empty) so nothing waits on the lock.
- Still open: the glue and the two-trim curve cases.

### Next
Build `firmware-pmr171` at `f0a02578` or later once no merge check runs (the guard's own pass on the real header is owed with it).

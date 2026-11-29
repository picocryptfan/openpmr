# tx-cal-import: the stock's per-band forward and SWR trims and TX level, read from the serial EEPROM

Job of 29 Nov 2026, brief `docs/briefs/tx-cal-import.md`, branch `tx-cal-import` in both repositories. No device, no flashing, no DAC, PB1 or PA9 writes; the EEPROM is read only through the import's existing path.

## Commits
- Here: `af52264` (eepromcal and meters cores, tests), `8e2f538` (panelsim: `firmware/eepromcal` and `softi2c` on the main build's include path, header only), `60a1273` (`docs/stock-firmware.md`), reports.
- Fork: `0d420e15` (ids, import, meters glue), `18442e25` (the bands variable moved to `ui_configuration.c`, so panelsim's main build links).

## Items
1. `eepromcal_extract_bands` fills `eepromcal_bands_t`: 16 forward (499-509, 527-531), 14 SWR (45-55, 496-498), 16 TX level (547-562) slots, slot k = band index k (setup-trace-4 § 2). Trims 0-200, level 0-100; a value past its range keeps the default and counts in the flagged count (the glue adds it to `pmr171_eepromcal_flagged`); a failed check gives every default, 46 flagged. 563-578 not read. Test `test_bands` (slots in order, 0 and 200 / 100 kept, 201 / 101 / 0xFFFF flagged, 563-578 ignored, bad in-use byte, short image).
2. `eepromcal_band_index(model, variant, plan, Hz)`: source setup-trace-4 § 1 (the stock's start-up band lists ALL, ITU 1-3; AIR not traced, so not offered), not UHSDR's bands. First match from index 0, both edges inclusive, 17 for none. One row, PMR-171 any variant; TBR-119, Q900 and any other model id give 17, so x1 and no level. The fork's `Pmr171EepromCal_Plan`: region none -> ALL, ITU 1 and 3 as they are, ITU 2, Canada, US -> ITU 2; an unset model id counts as the PMR-171 (as `meters_board` falls back). Test `test_band_index` (a frequency in each ALL index, edges in ALL and ITU 1-3, first match at 28 MHz, none, other model, any variant, bad plan, x1 for no band).
3. Storage: config ids, not a RAM table (486 ids fit `NB_OF_VAR` 511). `EEPROM_PMR171_FWD_TRIM` 440-455, `EEPROM_PMR171_SWR_TRIM` 456-469, `EEPROM_PMR171_TX_LEVEL` 470-485, `EEPROM_FIRST_UNUSED` 486; all `Calib_Val`. Written by `Pmr171EepromCal_Import` in the same pass and under the same once-only flag (435); a failed write leaves the flag unset as before. A slot at its default is not written. No existing id or default changed. Menu entries: not done (calls).
4. Meters: `fwd_scale` = the band's forward trim; `meters_power` already gives W x (1 + (v - 100)/100) = W x v/100, the stock's rule. SWR: setup-trace-4 § 3 answers, so its rule, not the brief's fallback: `eepromcal_swr_trimmed` takes swr x v/100 only when smaller, above SWR 8 only on index 0-1, floor 1, NaN passed on. The meter (`swrm.vswr`) shows the trimmed SWR; the trip (`Pmr171TxProtect_SwrResult`) keeps the untrimmed one, the larger, until the gate flag `ts+0x143` is traced. Our SWR has no cap of 14 (the stock's), unchanged. Tests `test_swr_trim` (50, 100, 200 on SWR 3; floor; above 8; NaN), `test_meters` (forward trim 50, 100, 200).
5. `eepromcal_bias_dac(model, variant, plan, bands, index, &ch, &value)`: channel 2 on index 11-15 (ALL) or 12-13 (ITU), else channel 1; value 2 x level, capped at 250; returns 0 for an unset level, index 16-17, another model, a bad plan. Nothing in the fork calls it. Test `test_bias`.
6. `docs/stock-firmware.md`: the trims' bullet and the TX level bullet say what ours does.

Before-fix tests: all new tests use the new API, so none build at the base.

## Defaults: stock against ours
- Forward trim: stock 40; ours 100 (x1, today's behaviour) when never imported or out of range. SWR trim: stock 100; ours 100. TX level: stock 70; ours unset (101) and the getter returns nothing.

## Choices to check
- A unit whose import already ran (flag 435 set) never reads these ids, as the brief has it: its trims stay x1 until the flag is cleared. A second flag would fill them once on such units; the coordinator's call.
- The meter's trim is applied in every state the meter runs in, not only in TX, and without the `ts+0x143` gate.

## Checks (here `60a1273`, fork `18442e25`; firmware cores unchanged since `af52264`)
- `make -C firmware check test`: exit 0, every suite ok. `make -C firmware hamlib`: 33/33. pytest in `pmr171/`: 18 passed. panelsim: 5/5 scenes, 0 new fork warnings (it failed at `0d420e15`: `eepromcal.h` not on its path, fixed in `8e2f538`/`18442e25`).
- `both`: 5 and 38 warnings. `firmware-pmr171`: 37 warnings (as the base, none new), layout, EEPROM (both checks, import read path 28 functions, tail test, tool test), pins and saicheck ok. negtest: fails on 5 pin problems. boot: 4 warnings, layout and pins ok. pinmap: 84/85 (98.8%), IDR 4/4, pass.

## Device run would confirm
1. First start on a fresh store: `pmr171_eepromcal_result` 1, ids 440-485 hold the chip's values (read over SWD), flag 435 set; the next start gives 2 and nothing is read.
2. Forward reading on a known dummy load, per band, matches the stock's within its display step.
3. The SWR trip on a known mismatch fires as before (untrimmed SWR); the meter shows the trimmed SWR.
4. The EEPROM's 0x49A bytes are unchanged before and after (two SWD reads compared).

Next: the coordinator merges `tx-cal-import` (fork first); the TX drive job takes `eepromcal_bias_dac` with `pmr171_cal_bands` and `Pmr171EepromCal_Plan`.

# tx-cal-import: the stock's per-band forward and SWR trims and TX level, read from the serial EEPROM

Job of 29 Nov 2026, brief `docs/briefs/tx-cal-import.md`, branch `tx-cal-import` in both repositories. No device, no flashing, no DAC writes.

## Items
1. `firmware/eepromcal`: `eepromcal_extract_bands` fills `eepromcal_bands_t` (16 forward, 14 SWR, 16 TX level slots, setup-trace-4's order: forward 499-509 then 527-531, SWR 45-55 then 496-498, level 547-562); trims 0-200, level 0-100; a value past its range keeps the default and counts in the flagged count; a failed check gives every default and 46 flagged. 563-578 not read. Test `test_bands`.
2. Band lookup `eepromcal_band_index(model, variant, plan, Hz)`: setup-trace-4 § 1's start-up band lists (ALL, ITU 1-3; AIR not traced, so none), first match from index 0, both edges inclusive, 17 for none. Keyed by model id and variant: one PMR-171 any-variant row; any other model gives 17, so x1 and no level. Test `test_band_index`.
4. (core) `eepromcal_swr_trimmed`: the stock's rule, swr x trim/100 only when smaller, above SWR 8 only on index 0-1, floor 1, NaN passed on. Forward: `meters_power`'s `fwd_scale` already gives W x v/100. Tests `test_swr_trim` (50, 100, 200), `test_meters` (forward 50, 100, 200).
5. (core) `eepromcal_bias_dac`: channel 2 on index 11-15 (ALL) or 12-13 (ITU), else channel 1, value 2 x level capped at 250; 0 for an unset level, no slot, another model. Test `test_bias`.

## Defaults chosen
- Ours when never imported: trims 100 (x1), level unset (101). The stock's defaults: forward 40, SWR 100, level 70.

## Next
- Fork: config ids from 440, the import, the meters glue.

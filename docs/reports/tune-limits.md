# tune-limits: the whole receive range on the dial, TX still bounded

Running record. Brief `docs/briefs/tune-limits.md`.

## Commits

- Here: `ba19493` module and tests, `6748042` any-A lookup, Si5351 test and panelsim link, `b00a0b0` panelsim known-warning line, docs below.
- Fork (`tune-limits`): `06917259` limits from the table, dial clamp, encoder, general coverage.

## Limits per model and their source

| Model id (variant A) | Receive | Source |
|---|---|---|
| 0-7 (any A) | 100 kHz-2 GHz, both inclusive | stock dial clamp (below); manual p. 3 |
| unset or unknown | 100 kHz-2 GHz (the range every row covers) | the table |

- Stock clamp (static, `tools/stock-ana.sh` on the SWD backup): `0x0804d6d2` is an unsigned clamp (value, lo, hi). Its four sites (in `0x08051f50`, `0x08055262` twice, `0x08055812`) pass lo 100000 and hi 2000000000; they are the only loads of 2000000000. No model byte read beside them. High for the range; medium for "same on every model".
- The PLL plan runs to 2400 MHz (refuses from there), the receive filter tables from 0 Hz: `test_tune` tunes both limits (with the 12 kHz IQ offset) and gets a filter target at both for every model and A 1-3.

## Item 1: where a frequency broke outside 1.8-72.5 MHz on this board

| Place | Problem | Here |
|---|---|---|
| `osc_si5351a.c` `getMin/MaxFrequency` | 4x Johnson-counter limits, 1.8-72.5 MHz | fixed: the table's limits under `PMR171_BOARD` |
| `UiDriver_InitBandSet` | bands enabled from those limits; Gen (tune 0, size 0) never enabled | fixed: 2200 m, 630 m, 4 m, 2 m, 70 cm, 23 cm now in range; Gen forced on |
| encoder step (`df.tune_new -=`, `ulong`) | wraps below 0 to about 4.29 GHz | fixed: `rfp_tune_step` saturates at the limits |
| dial value (`df.tune_new`) | nothing clamped it on this board: `prepareNextFrequency` always returns OK, so the dial ran past any limit | fixed: clamp in `UiDriver_UpdateFrequency` (dial, band keys, CAT, memories, touch tune all land there) and in `RadioManagement_ChangeFrequency` |
| encoder rounding `div()` (int) | breaks at 2^31 (2147 MHz) | holds: the top is 2 GHz plus at most one step |
| frequency display | 10 digits (`MAX_DIGITS` 11) | holds to 9999 MHz |
| Si5351 asked for 4x the dial | not on this board: it keeps its receive state, nothing written | holds; `test_si5351` checks 2 GHz tunes with no write |
| band look-ups (`FreqIsInBand`, `uint32_t`) | none | holds |
| spectrum centre, touch tune (`int32_t` offset of at most half the span) | none above 100 kHz | holds; the clamp catches the rest |
| UHSDR's FT-817 CAT (`cat_driver.c`) | 8 BCD digits of 10 Hz: 999.99999 MHz at most | left: the protocol's own limit; the PMR-171 CAT (`pmr171_cat_glue.c`, 32-bit Hz) reaches 2 GHz |
| PMR-171 CAT `act - freq_delta()` | could wrap if a request is below the transverter offset | left: the clamp sends it to a limit, not past one |
| saved dial values (`UiConfiguration_LimitFrequency`) | UHSDR resets a saved value outside its band; Gen (size 0) likely resets at start-up | left: upstream behaviour, the clamp keeps the reset value inside the limits; not checked on a device |
| variant A in the lookup | the filter glue keeps A to itself | left: the fork asks for the model's any-A row; every row is the same today |

## How TX stays bounded

- `RadioManagement_ValidateFrequencyForTX` and `RadioManagement_SwitchTxRx` unchanged: both still call `txp_check` on each TX request (grep below).
- `test_tune` sweeps 100 kHz-2 GHz (1 kHz steps to 60 MHz, 25 kHz above) in every mode: TX allowed only where the whole span sits in a hardware row, refused as "Outside TX range" everywhere else, and at 100 kHz, 1.8 MHz less 1 Hz, 72.5 MHz plus 1 Hz, 136 MHz, 1296 MHz and 2 GHz.

## Checks (fork `06917259`, here `b00a0b0`; firmware/ unchanged since `6748042`)

- `make -C firmware check test`: cores clean, all 11 suites ok, `tune` and `si5351` 0 failures (`test_tune` is new: fails without the module).
- `tools/build-uhsdr.sh`: bootloader 5 and firmware 40 warnings; firmware-pmr171 37, layout, EEPROM, full pins and SAI checks ok; -boot 4, layout and pins ok; -negtest 37, pin check fails as it should (5 problems).
- panelsim 5/5 scenes, 0 new fork warnings (its known warning moved 14 lines, `b00a0b0`); pinmap 84/85 and IDR 4/4 pass on the new ELF.

## Defaults I chose

- Unknown or unset model gets the range every row covers (today the same 100 kHz-2 GHz), so a unit with no model saved still tunes.
- Gen band forced on under `PMR171_BOARD`; the bootloader-"a" all-bands path unchanged.

## Docs now out of date

- `docs/reports/spi4-pll.md` § The LO plan: "UHSDR's tuning limits are unchanged" no longer holds.
- `docs/roadmap.md` item 19 (the coordinator's).

## Next

Done. The coordinator merges `tune-limits` in both repositories. `build/uhsdr/` holds this branch's ELFs.

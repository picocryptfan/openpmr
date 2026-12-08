# menu-out-review-3: report

Reviewed fork b79413a6..e93ef829 and main f3f9732c..d9cc7edc. Review only: no code changed, nothing built; one read of `build/flash/menu-out-e93ef829.elf`'s line table.

Verdict: fix first (finding 1). The rest can follow the merge.

## Findings, ranked by harm

1. Fix-7's "Low band scale" and "High band scale" rows let one toggle drive past calibration. Off, a band's calibration value is divided by 100, not 400 (`radio_management.c:489-490`, `:1513-1516`): 4 times the drive amplitude, bounded only by `TX_POWER_FACTOR_MAX_INTERNAL` (`:506-508`, its value not checked). Steps: in RX, set "Low band scale" off (panel or link; `ST_F_TX` refuses it only during TX), key up on 40 m: the factor is 4 times the calibrated one. Fix: put both bits on HELD (they say how the calibration values are read, not a user choice), or rescale the stored values by 4 when one is toggled so the output stays the same.
2. Fix-6's factor outside every band finds its neighbours from `df.tune_old` (`radio_management.c:432`), not from the frequency the band came from. At key-up, `RadioManagement_ChangeFrequency` skips the LO change within 5 ticks of the last one (`:845`), leaving `tune_old` at the RX frequency, and `SetPowerLevel(GetBand(tune_new))` (`:1302`) or `pmr171_txprotect_glue.c:134` (TX frequency) then runs. Steps: split, RX 21.2 MHz, TX 27.185 MHz: the factor is the lower of 15 m and 12 m, not of 12 m and 10 m. `UiDriver_DisplayBandForFreq` reruns it for a generic band (`ui_driver.c:2566-2571`); whether it runs with the TX frequency during TX: not checked. Fix: pass the frequency into `RadioManagement_SetBandPowerFactor`.
3. Below 2200 m (135.7 kHz) and above 23 cm (1240 MHz), the factor is that one band's value; between 2200 m and 630 m, the lower of the two. Whether the stock import sets those three bands' values, and whether "wide open" allows TX there: not checked. If neither, they are UHSDR's defaults; before fix-6 these frequencies got 5 mW. Fix: skip a band with no imported value as a neighbour, or cap at the lowest calibrated band.
4. Touch mirror X and Y on NOT_READ: both are read (`ui_driver.c:1013`, `:1021`: 2 line-table rows each), so NOT_READ's claim is false for them. Fix: a list of their own (read, no hardware), so NOT_READ stays "no line in the image".
5. Rows check (`tools/settings-rows-check.py`, hunk at the bit loop): it finds bits only when defined as `0x...`, and an entry for a bit no longer defined isn't reported. Menuwalk: the cap of 320 ends the walk without a failure; whether anything after the loop fails a cut-short walk: not checked. Fix: `CHECK(!mw_all_next(...))` after the loop. Neither weakens a check: before, no bit was checked and the walk stopped at 256.

## Checked, no fault

- Fix-6: zero calibration on a neighbour gives zero drive; no band at all gives 0 (`:462-465`). `TXP_REFUSED_NO_CALIB` (`pmr171_txpolicy_glue.c:72-73`) doesn't depend on the band, so it refuses as before. Fix-6 changes only the inside of `SetPowerLevel`, so the policy and SWR trip run in the same order as before on every path: key-up `:1302`, tune `:652`, SWR `:2093`, txprotect `:134`, band change `ui_driver.c:2571`, chanui, CAT, link. Neighbour loop stays within the set (`MAX_BANDS` 17 < 18 entries).
- Fix-7 rows: each of the 11 writes only its own bit, with its mask. The 5 TX rows are `ST_F_TX`. Defaults match a fresh store's: `FLAGS1_CONFIG_DEFAULT` (`uhsdr_board.h:525`, `:530`) has none of the 7 FLAGS1 row bits; `FLAGS2_CONFIG_DEFAULT` (`:544`) has both scales, not FM; EXPFLAGS1 is 0. `ui_configuration.c:145` has a second FLAGS2 entry (default 0, max 0xff): which default a fresh store ends with was not traced. Turning FM or SAM off while in that mode: not checked.
- NOT_READ spot-check (line table): `ui_driver.c:890` (band button swap) and `radio_management.c:2043` (FWD/REV swap) have 0 rows. `ui_spectrum.c:805`: not checked (not at `drivers/ui/`). Having no row doesn't prove a read is gone if its function is in the image; the symbols were not checked.

Next: fix-8 for finding 1 (and 2 if cheap), then the coordinator's merge checks.

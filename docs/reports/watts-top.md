# watts-top: the stock's top power per band, for watts mode (16 Dec 2026)

A study, read only (brief `watts-top`). Sources: this repository at master 310e570b and PR #66 at `origin/pwr-watts` ab9ebaa3. No radio, no build. Searched: `docs/stock-firmware.md`, `docs/hardware-reference.md`, `docs/reports/` (stock-meter, settings-trace-3, setup-trace-4, vu-trace, power-run-16dec, pa-safety).

## 1. The stock's top power per band

The stock has one power figure for all HF bands, not one per band. Its two settings are 0-20 with a 20 W top and 0-10 with a 5 W top, and a range flag picks one (`docs/reports/settings-trace-3.md:28`; `docs/stock-firmware.md:301`, medium). The drive is the setting over its top, times the band's calibration percentages, under a 0.55 ceiling; no other per-band cap was found (`settings-trace-3.md:29`, low). So the watts the stock gives at its top differ by band only through the unit's calibration rows. Those rows sit in the serial EEPROM, and their values aren't in the repository (`docs/hardware-reference.md:48-56`).

| Band | The stock's top | Source, confidence |
|---|---|---|
| 160 m to 10 m (index 0-9) | 20 W set; the watts made depend on the unit's per-band calibration | settings-trace-3:28-29 (medium, low) |
| 10 m FM | the FM loop's target is step x 20/25 W, 20 W at the top step | `power-run-16dec.md:24` |
| HF, any band | over-power cut: in the 20 W range, above 30 W shown it lowers a drive-related value by 3 | `stock-meter.md:10` (high for the code; what the value drives isn't traced) |
| 6 m (index 10, 50-54 MHz) | 20 W set, but the same cut also acts above 12 W (by 1). This hints at a lower top on 6 m but doesn't prove it | `stock-meter.md:10`; index 10 = 50-54 MHz in `setup-trace-4.md:9` |
| 2 m, 70 cm | not known in watts: on this board variant the setting reaches neither DAC1 nor the BK4819 PA level; both are fixed per band, and only the I/Q factor scales | `stock-firmware.md:266-270` (medium) |
| 5 W range | 5 W set, every band | settings-trace-3:28 |

Not from the stock: the 21 W HF and 6 W VHF/UHF watt limits are the owner's figures (`stock-firmware.md:127`). The 19-27 W at step 25 are our firmware's readings, not the stock's (`power-run-16dec.md`). No record of a stock key-up at full power was found.

To settle the stock's top in watts on each band, the owner would be there for a key-up on the stock (stock backup flashed), setting 20 in the 20 W range, FM, 5 s, read on the owner's meter, one band at a time (each key-up needs the owner's OK). For 6 m, the same read shows whether the 12 W cut holds the output there. For 2 m and 70 cm, a keyed read at the stock's top on each band (`stock-firmware.md:270`).

## 2. How #66 sets the top in watts mode now

Mostly one figure, with three per-band limits on top of it:
- The setting: `pmr171_pwr_w`, 10-500 (0.1 W), 0 for steps mode (`uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c:720`). The model row's set range is 1-50 W (`firmware/pwrtab/pwrtab.c:25`).
- The hold: 20 W on every band and mode (`hold_dw` 200, `pwrtab.c:28`). It comes from the 5 A supply fuse (pwr-hold-20), not from the stock, and lifts once a supply current reading exists (`pwrtab_hold_dw`, `pwrtab.c:429-434`). A setting over it is clamped (`pwrtab_tx_factor_held`, `:446-468`) and refused with "20 W MAX UNTIL SUPPLY CURRENT IS READ" (`:435-445`).
- Per band, measured: each slot's top is the step below the first two points in a row that rise less than 7.2 % (0.3 dB), using this unit's measured points (`pwrtab.c:198-228`). Past it the result is PWRTAB_MAX with the top's watts (`:281-283`), and the factor never exceeds the top step's (`:308-314`). This top is the PA's own on this unit, not the stock's.
- Per band, drive cap: only 80 m has one (`firmware/eepromcal/eepromcal.c:611-612`, `EEPROMCAL_CAP_80M` 0.7262, `eepromcal.h:323`). It is applied with the 0.55 ceiling at `eepromcal.c:649`.
- 10 m FM loop: the target is capped at `max_w`, the stock's 20 W at step 25 (`pwrtab.c:417-426`, called from `pmr171_txcarrier_glue.c:247`).

So on HF, #66's top is already 20 W on every band, the same as the stock's 20 W setting top. Three things differ or aren't known: 6 m (the stock's 12 W cut), 2 m and 70 cm (the stock's top unknown), and the 5 W range (no counterpart in watts mode).

## 3. The change it needs (plan only)

1. A table in the repository keyed by model id, board variant and drive band index, as `drive_caps[]` (`eepromcal.c:611`) and the receive filters are: `{ model, variant, band_index, top_dw }`, the stock's top per band in 0.1 W. The PMR-171 row (any variant) has 200 on index 0-9 from settings-trace-3. Index 10 (6 m), 11-15 and V/UHF stay empty until measured.
2. In `pwrtab_tx_factor_held`, the figure used becomes the lowest of the setting, the hold and the band's stock top. `pwrtab_hold_refused` gets a per-band text ("N W MAX ON THIS BAND"), and the Transmit row and the web app's note show it.
3. A band with no row: the owner decides whether watts mode refuses it, or falls back to the hold (20 W) or to steps. Not decided here.
4. Host tests in `firmware/test/test_pwrtab.c`: a band at its stock top, a band with no row, the setting over the top on one band and under it on another, and a second model with a different row.

To measure before the table is filled: 6 m, 2 m and 70 cm at the stock's top (§1). Open question for the owner: does "the stock's top" mean the stock's set figure (20 W on HF, which needs no measuring), or the watts the stock actually makes on each band of this unit? The second depends on each unit's calibration, so per CLAUDE.md it would live in the unit's store, as #66's measured points do, not in the repository.

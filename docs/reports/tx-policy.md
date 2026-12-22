# tx-policy: report

Written 28 Nov 2026 00:31 UTC by pmr171-dev (Opus high). Brief: `docs/briefs/tx-policy.md`.

## Result

TX lock, region lock and region select are settings, all off (or none) by default, and every TX goes through one check inside a fixed hardware bound. Portable module with host tests here; wired into the fork's TX path and config menu under `-DPMR171_BOARD`. Nothing transmits yet; no device, no flashing.

## Commits

- Here, branch `tx-policy`: `0582d39` module, tables, host tests, `make` wiring; `5b01a5b` header uses `_Bool` (see Defaults).
- Fork, branch `tx-policy`: `1124611e` glue, TX path, menu, config store; `321deeef` glue uses `_Bool`.
- No test failed before a fix: the module is new. The first fork build failed (7 errors in `ui_menu.c`): `<stdbool.h>` from the header redefined UHSDR's `typedef int bool`; fixed by `5b01a5b` and `321deeef`.

## The check, `txp_check(settings, frequency, mode)`, in this order

0. Mode out of range: refused, "Unknown mode".
1. Hardware bound, always: the whole occupied span must sit inside one row, else "Outside TX range".
2. TX lock on: "TX locked".
3. Region lock on: no valid region stored gives "Pick region 1st"; span outside every allocation of the region gives "Outside region".

Setters: region lock on with no region, and region set to none while region lock is on, are refused with "Pick region 1st"; a region out of range gives "Unknown region". A refused setter changes nothing.

## Hardware bound (`firmware/txpolicy/txpolicy_plans.c`), const, no setter, all rows provisional

Superseded 30 Nov 2026 by `docs/reports/tx-bound.md`: the rows below were replaced by ten narrower rows tied to the TX filter bank.

| Range | Manual's TX coverage (`docs/stock-firmware.md`, p. 3) | Filter edges (`docs/reports/rf-switch.md`) |
|---|---|---|
| 1.8-54 MHz | 160 m to 6 m | low-pass relays 2.7, 4.6, 8, 15, 22, 30, 70 MHz; band-pass to 45 MHz |
| 144-148 MHz | 2 m | band-pass 108-219 MHz |
| 300-400 MHz | 2024 addition | band-pass 230-330, 330-480 MHz |
| 420-450 MHz | 70 cm | band-pass 330-480 MHz |

Mode spans chosen (Hz below/above the dial frequency): CW 200/200, LSB 3000/0, USB 0/3000, AM and SAM 5000/5000, FM 8000/8000, DIGI 3000/3000 (sideband unknown, so both).

## Regions (whole bands, no licence-class sub-bands)

- None (default), ITU Region 1, 2 and 3 (ITU Radio Regulations Article 5, 2024 edition; Region 1 160 m edges from the IARU Region 1 band plan; Region 1 6 m 50-52 MHz from WRC-19), Canada (ISED RBR-4), United States (47 CFR 97.301 and 97.303).
- 160 m to 70 cm in each; 1.25 m where allocated (Region 2, Canada, US 219-220 and 222-225 MHz). 60 m: the WRC-15 band 5351.5-5366.5 kHz for the ITU regions, the five 2.8 kHz channels for Canada and the US.

## Fork, with `-DPMR171_BOARD`

- `Makefile`: `drivers/pmr171/pmr171_txpolicy_glue.c` and `firmware/txpolicy/*.c` compiled in place from `PMR171_FW`, as the CAT modules are. The boot-test image replaces `SRC`, so it links none of it (10824 bytes text, as before).
- `RadioManagement_ValidateFrequencyForTX`: the band-table and out-of-band test is replaced by the module's check; the PA range and oscillator tests stay.
- `RadioManagement_SwitchTxRx`: refuses TX whenever the module refuses, after UHSDR's own tests.
- Menu, Configuration: "TX Lock" (UHSDR's saved Transmit Disable, off), "Region Lock" (off), "Region" (None). "TX on Out-Of-Band Freq." is gone on this board. A refused change shows the reason in red in the value field.
- Config store: `EEPROM_PMR171_REGION_LOCK` 432 (0-1, default 0), `EEPROM_PMR171_REGION` 433 (0-5, default 0); `EEPROM_FIRST_UNUSED` 434 on this board only (limit 511).

## Defaults chosen, differences from the brief

- The brief says TX lock is UHSDR's "user TX disable". The saved menu setting is the `TX_DISABLE_ALWAYS` bit of `ts.tx_disable`; `TX_DISABLE_USER` is a runtime toggle that is not saved. TX lock reads the saved bit; the runtime toggle still blocks TX as before.
- Under TX lock, UHSDR's sidetone-only CW "TX" no longer happens on this board: the module refuses, so the radio stays in RX.
- `txpolicy.h` uses `_Bool` and does not include `<stdbool.h>`, because UHSDR's `uhsdr_types.h` has `typedef int bool`.
- A stored region lock with a bad or missing region refuses all TX rather than opening up.

## Waits on the PA limits (roadmap 20)

- Every bound row. Left out until the PA is read: 4 m (70 MHz relay on one variant only), 1.25 m, 400-420 MHz, anything above 450 MHz (band-pass runs to 700 MHz).
- `mchf_pa.min_freq`/`max_freq` are still UHSDR's values. `RadioManagement_SetPowerLevel` still limits UHSDR "generic" bands to 5 mW, as `FLAGS1_TX_OUTSIDE_BANDS` can no longer be set on this board: the PA job decides power outside UHSDR's band table.

## Limits

- The check uses the dial frequency; UHSDR's CW offset is not added, so a CW signal within about 1 kHz of an edge is checked at the dial frequency.
- Canada 60 m: only the five channels; whether RBR-4 now also lists the WRC-15 band was not checked.

## Tests and builds, on `5b01a5b` here and `321deeef` in the fork

- `make -C firmware check test`: cores compile clean; `test_cat` passes; `test_txpolicy` passes, 93 CHECK lines in 7 groups (defaults, bound and edges, TX lock, setters, region lock per region, bad mode, tables and reasons). Three hand mutations (TX lock check removed, region-lock setter guard removed, bound edge off by 1 Hz) each failed it (7, 2 and 6 checks).
- `tools/build-uhsdr.sh both`: bootloader rc=0, 5 warnings; firmware rc=0, 40 warnings (unchanged). `firmware-pmr171`: rc=0, 40 warnings, none in changed files, layout ok, `txp_check`, `txp_hw_bound`, `txp_plans` linked. `firmware-pmr171-boot`: rc=0, layout ok, no flash writer, pins ok (11 of 11). No dependencies added, no permission changes.
- A build rewrites the fork's tracked `mchf-eclipse/drivers/ui/menu/ui_menu.Td` (the dependency step moves it); restored with `git checkout` before the report. It should probably be untracked in the fork.

## Docs now out of date

- `docs/roadmap.md` items 23 and 24 (built, not yet on a device; band plan display still 0.4).
- `docs/stock-firmware.md` UHSDR column of `SET › OUT-BAND-EN` and `SET › TX-EN`: our entries are now Region Lock and TX Lock.

## Next

1. Merge both `tx-policy` branches.
2. Roadmap 20: read the PA limits (SWD, or the datasheets of the PA parts known from the photos we have, pa-study §3), then firm up or widen the bound rows and drop "provisional".
3. A TX-path job: power outside UHSDR's bands, the CW offset in the check, then PTT and PA.

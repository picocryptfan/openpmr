# vu-bench: a bench-only image that may key 2 m and 70 cm

Brief: `vu-bench` (25 Dec 2026). Branch `vu-bench`, from `batch-12a` at `b7e8a5950`. Bench only: never merged as it is, no pull request. No radio, no key-up. **Not finished: only step 1 is done. No bench switch exists yet, and every V/UHF key-up is still refused with 57.**

## Done
- `082fa2de5`: `vu-pra` (#333, `2bf739e2c`) merged, 27 files in conflict. Rules used: refusal codes 70 and 71 sit before 72 in `txrefuse.h`, so `TXR_COUNT` still follows the highest code; the sweep keeps "SWR over 10" and gains "Split turned on"; the TX-disabled note asks at `Pmr171UiKeys_KeyUpHz`; the red key's `carrier()` stays removed, as on batch-12a.
- The merge also needed stubs in tests with no conflict: `test_txrxswitch`, `test_tuneoff`, `tunerglue_stub/radio_management.h`, and `test_pttrefuse` (`23cca27f2`; it did not build on the merge commit).
- Host tests: the last section. ARM syntax check, plain image, files changed since batch-12a: 170 files, 0 errors, on `082fa2de5`.

## Design for steps 2 and 3 (read from the code, none of it written)
G is `uhsdr/mchf-eclipse/drivers/pmr171/`, RM is `uhsdr/mchf-eclipse/drivers/ui/radio_management.c`. Lines are at `082fa2de5`.
1. New `firmware/vubench/vubench.{c,h}`, plain C. `PMR171_VU_BENCH` is 0 by default. One table row by model and variant: the two bands (144-148 and 430-450 MHz), the coupling and the watt factor, 0 meaning not known.
2. `vub_open(model, variant, hz, check block)`: 1 only in a row's band and when `txsw_vu_ref_match` gives 1 for the unit's own computed DAC values (range 1 is `TXSW_VU_SET_LOW`, range 0 `TXSW_VU_SET_HIGH`). A unit whose calibration gives other values stays refused. Which variant number (`rfp_variant_t.a`) "board variant 1" is must be checked first.
3. Gate c: `PMR171_VU_CONFIRM` (`firmware/txswitch/txswitch.c:35`) follows the switch, which opens every V/UHF path in the table. So `Pmr171TxSwitch_VuRefused` (`G/pmr171_txswitch_glue.c:87`) must refuse with 57 whatever `vub_open` doesn't allow, and `KeyUpRefused` (:107) and `DriveOps` must ask it too (gate f).
4. A keyed move: `Pmr171TxSwitch_MoveRefused` (:168) checks the path and the band index, so 146 to 160 MHz would pass. On the bench image it must refuse a move to anything `vub_open` doesn't allow.
5. Gate e: `Pmr171EepromCal_CouplingHeld` (`G/pmr171_eepromcal_glue.c:438`) answers 1 where `vub_open` does. The row's coupling goes in at `G/pmr171_meters_glue.c:128`.
6. Gate i: the watt factor is `limit_x100[1]` of the meters row, a const table (`firmware/meters/meters.c`, `meters_vu_uncal` at :354). The bench image needs a RAM copy of the row with the bench factor. While it is 0, `txprotect.c:419` lets an unknown reading pass for 5 s from the key-up, at the lowest step, with the TX timer on and TUNE off.
7. Lowest step while not known: refuse any other step at the key-up, and clamp the step given to `Pmr171EepromCal_VuFactor` (RM:620), so a step changed while keyed can't raise the drive.
8. The 3 s cut: `SysTick_Handler` (`uhsdr/mchf-eclipse/basesw/ovi40-h7/Src/stm32h7xx_it.c:218`, beside `Pmr171Stall_Tick`) counts while `guard_keyed` is set on a V/UHF path. `KeyOps` sets the path flag before `guard_keyed` (:154). At 3,000 ms: PB1 and PA9 low and the PA bias DAC at 0, again every ms until the unkey has run, so a late key-up step can't raise them; no I2C from the interrupt. The main loop then unkeys through `Pmr171TxProtect_Unkey`.
9. The 30 s pause: a count set to 30,000 on every keyed tick and run down in SysTick once unkeyed; the key-up is refused while it isn't 0. Suggested codes, no new ones: 51 (busy) for the pause, the protection's `TXPR_BAD_SETTING` for the step.
10. The image: a new target `firmware-pmr171-vubench` in `tools/build-uhsdr.sh`, modelled on `firmware-pmr171-unknown` (:313). The unknown-board image is refused by a marker string in `check-pmr171-layout.sh`, `make-update.py`, `publish-firmware.sh`, `release-files.sh`, `tester-zip.sh`, `pmr171/pmr171/fwupdate.py` and `app/src/stick.rs`: the bench image needs its own marker in each release script. Whether the update tools must still take it for the bench is to be decided. An `#error` stops the build when the switch is set without that target, or with the receive-only, dev or other test images.

## What the stock's 11.3 W on 2 m means
The stock's keyed DAC values gave 11.31 to 11.34 W on 2 m at every setting, and 5.60 to 6.72 W on 70 cm (`docs/reports/vuhf-stock-readings.md`). If ours put out the same, the lowest step on 2 m is about 11 W, not low power, and once the watt factor is known every 2 m key-up goes over the 6 W cap and trips. No step reaches the cap from below until something that lowers the 2 m output is measured. Which control does that (the channel 1 DAC, BK4819 register 0x36 or the I/Q factor) is not known.

## Not started
Steps 2 to 6: the switch, gates c, e, f, i and j, the boot screen's text, the harmonics question, the tests with the switch on and off, the bench sheet, the firmware build. Also not run: the syntax check for dev and rx, panelsim. Aram's ADC3 counts had not reached this job.

## Next
Write `firmware/vubench/` with its host test (design 1, 2, 8 and 9), then the glue. `test_txrxswitch.c` runs the real TX switch over the whole switch glue, and `test_unknown_board.c` includes it: the bench tests can do the same, built with the switch at 0 and at 1. For "no byte changes", compare the ARM objects of each changed file with the switch off against `082fa2de5`.

## For the TX review
Nothing to review yet beyond the merge. In the key-up chain the merge brought #333's check for 70 (RM:1906) and `VuFactor` in `KeyUpRefused` (`G/pmr171_txswitch_glue.c:116`); 57 comes before both (RM:1897).

## Host tests run
Each exits 0 with no FAIL line. Run just before `082fa2de5` was committed, on the merge's tree as it stood then (later edits were only to the tuner, tune-off and TX switch tests and one stub header, each run again after its last edit): test_txswitch, test_txswitch_fill, test_tuner, test_eepromcal, test_pwrtab, test_vupower, test_vufactor, test_cwtext_glue, test_txchain (168 pairs), test_txrefuse, test_swrsweep (952 checks), test_vumode_pre, test_send_glue (4,011), test_send_glue_rx (1,010), test_pttwait, test_olivia_glue (406), test_modekey_glue, test_modeset_glue, test_chanui_keyed, test_banddrive, test_acall_glue (305), test_txrxswitch (815, 2 of 7 frequencies refused: 145 and 435 MHz), test_unknown_board (235,199), test_tuneoff (1,225), test_tuner_glue (12,106).
On `082fa2de5`: test_keyer_glue (504), test_refusal_send (313), test_txc_glue, test_ft817mode, test_linkkeys_glue, test_setstate_glue, test_usbq (419).
On `23cca27f2`'s content: test_pttrefuse (2,493) and `web/test/oproto.test.js` (23 pass, 0 fail).
Not run: test_uikeys, the full suite, any firmware build.

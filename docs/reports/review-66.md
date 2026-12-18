# review-66: PR #66, power in watts (16 Dec 2026)

Brief `review-66`. Reviewed `origin/pwr-watts` at 8a532fc4 (holds #53 and #50) against `origin/master` f8288b8e, and `origin/watt-protect` d2c21a69 where the two meet. Lines are at 8a532fc4 (files the PR doesn't touch: at master). Host checks ran on a local scratch merge, 58e53717 (master + 8a532fc4), not pushed. A probe (`pwrtab_tx_factor` called directly, square-law table at 25 W, variant A 2, 20 W set) gave the figures below. No firmware build, no radio.

## Findings

1. Blocks merging. With watts set, every lower step that a protection or a test carrier asks for is ignored on a measured band.
   - Where: `pwrtab.c:244-246` uses the step only for a band with no table; `pwrtab.c:298` passes it nowhere else. The step reaches `Pmr171EepromCal_TxFactor` (`radio_management.c:518`, step from `:703-711`).
   - PA temperature: hot while keyed sets `power_min` (`txprotect.c:164`). The glue then sets the lowest level (`pmr171_txprotect_glue.c:172-176`), but the drive stays at the setting's.
   - SWR sweep and tuner: both set the tune level to the lowest step (`pmr171_swrsweep_glue.c:55`, `pmr171_tuner_glue.c:294`). Their guards (`swrsweep.c:153,162`, `tuner.c:479`) pass because the level is the lowest, but the carrier runs at the set watts. The user's own tune power (`radio_management.c:784-787`) is ignored in the same way.
   - The 28 MHz FM loop: its target (`pmr171_txcarrier_glue.c:245`, `pwrtab_loop_target_w`) ignores the step-down too.
   - Failure: 40 m table typed in, 20 W set. Start the sweep or the tuner and it keys about 20 W into an unmatched antenna, not step 1. If the PA gets hot mid-transmission, the power stays at 20 W.
   - Probe at step 1: factor 0.3444 (drive step 22.36) against 0.0154 for step 1 alone. Loop target 20.00 W against 0.80 W.
   - `test_pwrtab.c:354` pins this ("whatever the user's step"). No test asks for the lowest power with watts set.
   - Smallest fix: give `Pmr171EepromCal_TxFactor` one input meaning "a lower level was asked for". That covers tune with its own level (`ts.tune` and `tune_power_level` not KEEP) and the protection's held step-down (`txpr_step_t.stepped`). Under it, take the lower of the table's drive and the step's, and the lower loop target. Add a host test for each path.
2. Should fix. AM's hold at step 2 (`max_am_power` 2000, `radio_management.c:402,415`, applied at `:707-708`) no longer applies on a measured band.
   - Probe, AM, 50 W set: factor 0.1925 (step 12.5; peak 25 W at the top, carrier 6.2 W) against 0.0308 at step 2.
   - Not known: whether the owner's yes to Q3 (peak, carrier a quarter) was meant to lift that hold. The PR doesn't mention it.
   - Fix: ask the owner. Until they answer, keep the hold through the same input as finding 1.
3. Should fix. The setting gives its watts on FM only. The table is measured on FM, and `pwrtab_table_dw` corrects only AM.
   - SSB, the digital modes and TUNE peak at 1.037 against FM's 0.875 at the same factor (`eepromcal.h:317`, from `tx-power-b.md`). By that figure, 20 W on SSB is about 28 W PEP, taking power as the square of the drive (not measured on this branch).
   - CW gave 9.3 W against FM's 23 W at one step on 40 m (`power-watts.md` §1), so CW gets well under the set figure.
   - `test_pwrtab.c:528` pins SSB to the FM factor. The radio rows test FM only.
   - With a 21 W watt limit, 20 W on SSB would trip once the limit reads real watts.
   - Fix: a per-kind drive ratio in the model table (SSB, digital and TUNE 0.875/1.037; CW after `cw-drive-2`). Or, until it's measured, radio rows on SSB and CW, with the report saying the watts are FM watts.
4. Should fix. Q10 isn't built: a power setting above the watt limit is accepted.
   - The row takes 1-50 W (`settings.c:176`). Its set (`pmr171_uiapps_glue.c:888-892`) never reads `pmr171_watt_w`. `origin/watt-protect` has no code for it either.
   - Failure: limit 21 W, set 30 W. It's accepted, then once the limit reads real watts every key-up on a measured band trips.
   - Fix: in `ST_R_PWR_W`, refuse a value over the limit x 10, with a message naming the limit. It goes in whichever of #61 and #66 merges second.
   - A trial merge of `origin/watt-protect` into 58e53717 conflicts in 6 files: `docs/settings-app.md`, `settings.h`, `test_fmapp.c`, `test_settings.c`, `pmr171_uiapps_glue.c` and `ui_configuration.h`.
5. Note. "Never past the slot's top" assumes the factor rises with the step. `pwrtab_check` checks that the measured watts rise, not the factors between two measured steps.
   - Probe, variant A 3, a made-up B row with a bump at step 12: highest drive 0.4106 against 0.2640 at the top step.
   - Not known: whether a real stock B row can dip.
   - The 0.55 ceiling and the 80 m cap still hold, and the drive is one the user could pick as a step.
   - Fix: after `factor_at` in `pwrtab_drive`, hold the factor to the top step's.
6. Note. A stored setting of 1-9 (0.1-0.9 W) loads, because the store's range is 0-500 (`ui_configuration.c:721`), and `pwrtab_drive` refuses it (`set_min_dw` 10).
   - Result: every HF key-up on the 14 bands with a row is refused, with no message naming the setting. Probe at 0.5 W: refused. It fails safe.
   - The link refuses 0.5 W. Whether a restore can write it is not checked.
   - Fix: read 1-9 as 0 (steps) in `TxFactor`, or name the setting in the refusal.
7. Note. Between bands, a neighbour whose table is falling or corrupt is skipped (`pwrtab.c:317-319`), so the drive is the slot's alone. Master's rule skipped only a neighbour with no factor.
   - Fix: on a refused neighbour, compare with its step factor.
8. Note. `test_keyup_after_change` (`test_pwrtab.c:485-533`) calls `pwrtab_tx_factor` with the slot and kind given. So it can't see a stale `ts.dmod_mode` or `pmr171_pwr_last` in the glue, which its claim at `:485` implies. The key-up order was checked by reading only, as the PR says.
9. Note. The loop compares the stock's `txc_fmpl_meas_w` (meter x 14.12) with a target in the outside meter's watts.
   - Not known: whether the two agree. The 20 W ceiling keeps the loop inside the stock's step-25 bound, but 28 MHz FM accuracy has no radio row.
10. Note. Channels (`pmr171_chanui_glue.c:125-128`), CAT (`pmr171_cat_glue.c:594-597`), the link and the app still set a step. With watts set, that step changes nothing on a measured band. These paths key at the setting's drive, never above it. The Q2 screen text isn't built.

## Checked and found right
- The 0.55 ceiling and the 80 m cap: every factor comes from `eepromcal_hfp_factor`, and interpolation runs between two capped factors. `test_watts` covers 80 m at 1-50 W. Range 1 still holds the step at 12 inside `eepromcal_hfp_factor`.
- The drive step stays at or under the top step. The search index stops at the top, and the points rise up to it, so there's no divide by zero. Step 1 is the floor.
- A blank point (0 or 0xFFFF) means not measured, and the user's step is used (Q2). A step over 25 is refused, and a refusal gives factor 0 and refuses the key-up (`radio_management.c:519-523`).
- No float comes from the store. A NaN loop target is lowered (`txcarrier.c`).
- V/UHF: `TxFactor` returns before the table (glue `:142-143`), and `pmr171_pwr_last` is zeroed, so the loop takes the step's target.
- The store: the table takes 880-963, the setting 964, and `EEPROM_FIRST_UNUSED` is 965, with an `#error` check. A value out of range loads as 0 (`ui_configuration.c:968-970`). Master's first unused id is 877, so no merged build wrote 877 or later. `watt-protect` uses 673 and 878, so no ids clash.
- No flash driver, linker file or serial EEPROM code is in the diff.
- The SWR trip, the TX timer and the supply trip unkey or refuse whatever the factor; `txprotect.c` isn't in the diff. Only the temperature step-down goes through the step (finding 1).
- `pwrtab_edit_set` stores a point's step and watts together.
- Tests on 58e53717: test_pwrtab 0 failures, test_eepromcal ok, test_txcarrier ok, test_txsweep 160398 checks, 0 failures. Others not run (the full suite is the merge-check queue's job).

## Not checked
- A mode change while keyed: the glue isn't built on the host.
- How many bytes the PR adds to bank 1.
- The shape of the real B rows.
- The loop's units (finding 9).

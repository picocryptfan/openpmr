# pwr-watts-top30: one step top for steps and power in watts (22 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/pwr-watts-top30.md` (the owner's yes to question 92, 22 Dec 2026 14:52 UTC). Branch `pwr-watts` (#66), from 145b00eb. Review item 2 of `tx-integration-review-3b2a3694` and the 12:40 UTC reply on #66 name the clamps.

## Done
- 5c1ebc64, tests and the interface, with #66's behaviour kept:
  - `pwrtab_set_step`, `pwrtab_edit_set`, `pwrtab_edit_save`, `pwrtab_point_save` and `pwrtab_check` take the board variant.
  - New `pwrtab_steps(m, variant)`, `pwrtab_kind_top(model, variant, kind)`, the kinds `PWRTAB_K_FM` and `PWRTAB_K_FM_TUNE`, and `pwrtab_drive_t.mode_top`.
  - The point editor glue passes `pmr171_board.a`.
  - `test_top30` added. Existing `test_pwrtab` calls pass variant 0, where the top stays 25. One existing check changed: a stored step 26 is refused on A 0, and a stored 31 on A 2. Before this change, 26 was refused on A 2 as well.
  - Fail-before: `test_pwrtab` on 5c1ebc64 fails 22 checks, all of them in `test_top30`.
- 302745de, the fix:
  - `pwrtab_steps` is `eepromcal_step_top(model, variant, 0)`: 30 on A 2, 25 on A 0, A 1 and A 3, and never past 31, the most a point can hold. The model row's fixed `steps` field (25) is gone. The point editor, `pwrtab_set_step`, `pwrtab_edit_save` and `pwrtab_check` follow it. Tables stored up to step 25 stay valid.
  - `pwrtab_kind_top` gives FM's top, `eepromcal_step_top(model, variant, 1)`, for the two FM kinds and the board's top for every other kind. `StepInEffect` reads the same function.
  - `pwrtab_drive`, measured path: a slot whose top is past the kind's top is cut at that top (`slot_top`). The watts at the new top are read between the points on either side by the root, as the drive reads them, so the drive below that top doesn't change. `s` is clamped to the top too.
  - Unmeasured and steps paths, the neighbour band's step and the cap step all go through `kind_step` (`hfp_step` held to the kind's top).
  - `pwrtab_loop_cap_step`: `c` is held to `d->mode_top` whether or not `d->lower` is set.
  - Glue `tx_kind`: FM gives `PWRTAB_K_FM`, and a tune key-up in FM gives `PWRTAB_K_FM_TUNE` (TUNE's drive ratio, FM's top). A tune key-up with tune power on keep-current passes no cap, so its kind now carries FM's top.
  - Settings, the "Point step" row: it now goes from 0 to 30, held at the board's top by the new hook `st_point_step_top` (the glue's `Pmr171EepromCal_StepTop(0)`, weak default 0, as `st_step_top` has). The help text is shorter. `test_settings` gains `test_point_step_top`.

## What `test_top30` checks (A 2 unless named)
- A table measured to step 30 is accepted: `pwrtab_check`, the editor and `pwrtab_point_save` take step 30. Step 31 is refused, and so is 26 on A 0, A 1 and A 3.
- USB (`PWRTAB_K_SSB`) drives to step 30 at 45 W set. FM at the same setting stops at step 25: PWRTAB_MAX, top 25 at 35.0 W, step 25's factor.
- Below 25 the FM drive is unchanged. A table with points at 20 and 30 only puts FM's top at 25, with the watts read by the root.
- With the band not measured, and in steps, FM's user step 30 runs at 25.
- The key-up path with the 20 W hold lifted: USB reaches 30, FM and FM's tune with no cap stop at 25, and TUNE outside FM reaches 30.
- The 28 MHz FM loop: a cap step of 25 and a 35.0 W target, with and without a lower level asked for, and with a drive handed in unheld.

## Tests on 302745de
test_pwrtab 0 failures, test_settings 0 failed (6435551 checks), test_banddrive ok, test_eepromcal 0 failures, test_rmsteps_glue ok, test_txprotect 0 failed. The settings rows check found 0 failing (run on the tree before the commit, no change since). Also rebuilt and run before the commit, after the settings change: test_acall_glue 0 failed, test_fmapp ok, test_keyer_glue 0 failed, test_menuwalk ok.

`test_settings`'s new check was not run against the code before the fix, so its fail-before is not known.

## Not done
- Firmware build: queued through the coordinator's queue after this report's commit. No result yet.
- On the radio: nothing was run. No radio and no key-up in this job.
- Aram's approval at 145b00eb was dismissed by the push of 5c1ebc64. The brief asked for this change on #66.

## Next
The build result from the queue, then Aram's review of 5c1ebc64..302745de.

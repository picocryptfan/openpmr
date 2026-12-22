# tune-fm28: a tune's key-up known as a tune before the TX checks run

Brief: `~/.local/state/openpmr/briefs/tune-fm28.md` (not in the repository). Branch `tune-fm28`, from master dfd90147. Nothing keyed, no radio.

## The fault (confirmed by reading the code and by a host test)

- Every tune keys through `RadioManagement_Tune(true)` as `ts.tune = RadioManagement_Tune(true)`: the "." hold (`pmr171_uikeys_glue.c`:827), the SWR sweep (`pmr171_swrsweep_glue.c`:95), the tuner (`pmr171_tuner_glue.c`:327) and UHSDR's own tune (`ui_driver.c`:7382).
- `RadioManagement_Tune` runs the key-up inside `RadioManagement_SwitchTxRx(TRX_MODE_TX, true)`, and `ts.tune` is only set from its return. The key-up checks (`Pmr171TxCarrier_FmHiRefused` at `radio_management.c`:1535, `Pmr171TxCarrier_Key` at :1680) read the mode through `txc_fill`, which took `in->tune` from `ts.tune`: 0 at that point.
- So a tune in FM at 28 MHz or above was keyed as plain FM at the BK4819's level, not refused as `txc_fill` means it to be. CW's tune offset (750 Hz, `txc_cw_offset`) was not used in the key-up's plan either.
- Host test ab88fa34, run before the fix: `FM 28.4 MHz tune: the key-up check knows it's a tune (0)` and `FM 28.4 MHz tune: refused ... (tune 1, mode 1, glue 1, level 1)`, so it was keyed, in TX, at the tune level. The USB row failed its "knows it's a tune" check the same way.

## Done

- ab88fa34: test. `test_txc_glue` now cuts `RadioManagement_Tune` out of `radio_management.c` (awk, as `test_vupower` does) and runs it over the real txcarrier glue, with a TX switch stub that runs the two key-up checks above. Rows: a plain FM key-up at 28.4 MHz still keys; a tune in FM at 28.4 MHz is refused, `ts.tune` off, the user's level back; a tune in USB keys at the tune level, then unkeys with `ts.tune` off; a tune under TX lock never keys. Each row also checks the glue's tune state is off after the exit. A trip's unkey (`pmr171_txprotect_glue.c`:120) is the same `RadioManagement_Tune(false)` call as the unkey row.
- faaeb5fb: fix. `Pmr171TxCarrier_TuneKeyUp(1)` just before `RadioManagement_Tune`'s `SwitchTxRx(TRX_MODE_TX)`, `(0)` right after it, under `PMR171_BOARD`. `txc_fill` takes the tune from `ts.tune` or that flag. The flag is cleared on every path out of the key-up (refused, keyed, failed), because the clear comes straight after the one call, which has no early exit around it.
- 132e7318: `test_txc_glue`'s summary line moved after all its checks. It used to print before the last three blocks, so it said "ok" above this test's failures, though the exit code was right.

## Behaviour changed (tune key-ups only)

- FM from 28 MHz: a tune is refused (it was keyed as plain FM).
- CW: a tune's key-up plans the carrier at the tune offset, as the tune's later moves already did. Before, it used the sidetone offset until `ts.tune` was set.
- Nothing else reads the flag. A plain PTT key-up is unchanged (test row 1).

## Tests (host, on faaeb5fb; test_txc_glue again on 132e7318)

test_txc_glue ok, test_txcarrier ok, test_txprotect ok, test_tuner 942/0 failed, test_txchain 0 failed, test_vupower ok, test_modeset_glue 0 failed, test_uikeys 11110/0 failed, test_swrsweep 65/0 failed. No full suite.

## Firmware builds

Owed, not run: a merge check was running at 03:15 UTC (5 processes of `tools/merge-check.sh`), and when it ended (by 03:22 UTC) the job had too few calls of its budget left to run and wait on two builds.

## Next

- `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` on the branch head, when no merge check runs; the draft pull request is open.

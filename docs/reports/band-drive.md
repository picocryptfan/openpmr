# band-drive: keyed, a call that keeps or lowers the level never raises the drive; a hot PA holds step 1

Brief: `band-drive` (review-277b, rank 2 and rank 3). Branch `band-drive`, from master 52fe72c9.

## What changed (commit 722780ee; 5bcd98e3 was a first form, replaced)
- `RadioManagement_SetPowerLevel` (radio_management.c): keyed (`ts.txrx_mode == TRX_MODE_TX`), outside the key-up's own call (`radioManagement_SwitchTxRx_running`), a call that doesn't raise the level holds the factor in use as the cap, so `SetBandPowerFactor` never writes a higher value; the caller's cap goes back after the call. A caller's own lower cap stands.
- The cap is recall-follow-3's (`pmr171_pf_cap`, #277's branch at ae735c7a): its declaration and the two writes in `SetBandPowerFactor` are copied line for line, and so is its `test_vupower.c` change, so both branches make the same change there. The capped value is worked out before the one write: no audio block (`TxProcessor_Run`) sees a higher value.
- `UiDriver_DisplayBandForFreq` itself is unchanged: it still redraws the band and still calls `HandlePowerLevelChange`; keyed, that call can now only keep or lower the factor. Unkeyed it recomputes in full, as before.
- New host test `firmware/test/test_banddrive.c` (Makefile rule at the end of the file): cuts `SetBandPowerFactor`, `SetPowerLevel`, `HandlePowerLevelChange` and `DisplayBandForFreq` from the sources and runs them over stubs.

## Keyed paths to SetBandPowerFactor (line numbers on master 52fe72c9)
All go through `RadioManagement_SetPowerLevel`; each with an equal or lower level is now capped:
1. `UiDriver_DisplayBandForFreq` -> `HandlePowerLevelChange` (ui_driver.c:2649), from `UiDriver_UpdateFrequency` (:2729).
2. CAT: pmr171_cat_glue.c:462 (as the menu), :608, :611.
3. Channel recall: pmr171_chanui_glue.c:134, :137, :182.
4. Open protocol: pmr171_oproto_glue.c:429.
5. TX protection's step: pmr171_txprotect_glue.c:211.
6. `RadioManagement_SetPowerStep` (radio_management.c:378).
7. The SWR trip's lowering (radio_management.c:2663).
8. The menu (ui_menu.c:515) and ui_driver.c:7137.
Not capped, by design: the key-up's own call in `SwitchTxRx` (radio_management.c:1756, fresh); tune off (:816) runs after the switch to RX.

## Defaults chosen
- A keyed call that raises the level (lower `power_level` index) gets the fresh value, what a key-up there would get; a lower level keeps the lower of the fresh value and the one in use.
- PMR-171 builds only (`PMR171_BOARD`); the upstream build is unchanged.

## Tests (722780ee)
- test_banddrive: 0 failed (11 rows). On master's four functions: 7 checks fail (rows 1, 4, 5, 6, 10, 11): keyed gap-to-band (0.12 rose to 0.16), keyed redraw in the strip, same level again, a lower level whose fresh value is higher, VHF/UHF same level, a caller's cap. Rows 2, 3, 7, 8, 9 (unkeyed recompute, lowering, raise, key-up) pass on both, as they should.
- test_vupower: 0 failed (with #277's cap rows); on master's function it fails (no cap).
- Firmware build `firmware-pmr171`: see Next. Full host suite, panelsim, radio: not run (the merge-check queue and the brief).

## Where it meets #277 (recall-follow, ae735c7a)
- `git merge-tree` of this branch and recall-follow: one conflict, firmware/Makefile, and master 52fe72c9 alone has the same conflict with recall-follow (its base is 68c7a0ff). radio_management.c and test_vupower.c merge cleanly.
- #277's `Pmr171ChanUi_MoveTaken` holds the cap around its lowering `SetPowerLevel`; with this change that call holds the lower of the two, so its later restore no longer has a higher value to undo.

## Docs made out of date
None known.

## Round 2: review-281's findings (22 Dec 2026)
- Rank 2, the heat hold (74b860d8): while txprotect holds the lowest level for a hot PA (`power_min`), a keyed raise
  from CAT, the open protocol (its step or level), a channel recall or the power key (whose wrap goes from step 1
  straight to 25) went to full drive until the next tick undid it. Now `Pmr171TxProtect_Tick` keeps the tick's
  `power_min` (`Pmr171TxProtect_LevelHeld`), and `RadioManagement_SetPowerLevel`, keyed, holds the level at the lowest
  while it's set: every path above goes through that one function, so none raises the level or the factor. The
  user's level from before the hold comes back at the unkeyed tick, as before (`txpr_step`); a raise asked for during
  the hold is dropped, as the tick's undo dropped it before. Panelsim's stubs gain the new function (returns 0).
- The tick's period: `UiDriver_TaskHandler_MainTasks` runs it when 10 ms or more of `HAL_GetTick()` have passed since
  the last (ui_driver.c, `prot_ms`), so at least 10 ms apart; the longest gap is one main-loop pass past that, not
  measured. The window the fix closes was that long.
- Rank 3, the calibration raised keyed (CAT `glue_cal_set` id 1, the menu's band power adjust): on VHF/UHF a raised
  `pwr_adj` now takes effect at the next key-up, not at once; a lowered one still does at once. Kept: the safe side.
- Rank 3, "one write, already capped" untested (b9db6961): the Makefile turns each write of `ts.tx_power_factor` in
  the cut-out functions into (the write, `pf_wrote()`), which counts the writes and takes the highest value seen.
  Each key-up checks one write per call (so the hook is in place); row 5 does too. Review-281's mutant A (an
  uncapped `ts.tx_power_factor = pf;` before the capped write) now fails (the key-up's write count, line 109, and
  row 11, line 200, among the last checks printed; the full count not kept).
- Rank 3, row 1's comment: now 0.12 (the strip's 0.30 at step 10) against 20 m's 0.16 (b9db6961).
### Tests (b9db6961, light runs under nice while a merge check ran)
- test_banddrive ok, test_vupower ok, test_txprotect ok (0 failed), test_tune_glue 0 failed.
- Rows 12-17 on 9d4315fd's code: rows 12-16 fail (lines 205, 207, 209, 211, 214), each the level or factor above
  the held step 1. No host test builds `pmr171_txprotect_glue.c`; its change is covered only by the firmware build.
- Not run (heavy, a merge check was running): `tools/build-uhsdr.sh firmware-pmr171` and panelsim's build
  (`tools/panelsim/mainbuild.py`), both of which compile the changed glue, radio_management.c and stubs.c.
## Round 3: review-281b's rank 3s, Aram's notes on 69f63242 (22 Dec 2026, bee939e8)
- (a) test_banddrive row 18: unkeyed, the flag up, a level set in RX is the one asked; review-281b's mutant D fails it (line 238).
- (b) Row 17's comment: a hold ends only at an unkeyed tick, never while keyed.
- (c) txprotect keeps `hot_idle` (unkeyed, at the step-down's point) and gives `hold_next`; the next key-up's first tick
  holds from it. The glue's `LevelHeld` is `power_min || hold_next`. SwitchTxRx's key-up call runs before `ts.txrx_mode`
  turns TX, so SetPowerLevel holds it by `radioManagement_SwitchTxRx_running` too, and `Pmr171TxProtect_HoldStart` keeps
  the user's level (`ts.power_temp` for a tune's key-up, via the new `Pmr171TxCarrier_TuneKeyingUp`) to give back at the unkey.
- (d) Checked, no change: the open protocol's STATE answer reads `RadioManagement_PowerStepSet()` from `ts.power_level`,
  the level in force; CAT 0x08 echoes the request, as the stock does for every level setter, and its status (0x0B)
  reads `ts.power_level`. Only that echo carries the asked value; changing it would break the stock's reply format.
- Aram (2): `key_up()` now models the real path (RX during the call, running set); the row was fixed, not removed.
  Aram (1): a keyed raise of the level, one step or more, gets the fresh factor; the PR's title and body now say so.
- Tests on bee939e8 (light, under nice): test_banddrive ok, test_txprotect ok (0 failed), test_vupower ok,
  test_tune_glue 0 failed. On 69f63242's code: test_banddrive fails line 246 (no HoldStart), test_txprotect's new rows
  fail (lines 587-588); bee939e8 without the running term fails lines 245-246. Glue changes: firmware build only.
## Next
The firmware build (`tools/build-uhsdr.sh firmware-pmr171`) and panelsim on bee939e8 or later, by the coordinator's queue.

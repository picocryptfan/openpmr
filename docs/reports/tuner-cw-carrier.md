# tuner-cw-carrier: the tune carrier in CW, the mode put back after

Brief `docs/briefs/tuner-cw-carrier.md`. No radio, no TX.

## What the stock does (`docs/stock-firmware.md`, tuner bullet)
The stock's key helper saves the mode and the power level, sets CW, steps the level down once when it is FULL, keys, runs the tune step, then unkeys and restores (high for the code). Not clear from the doc, so not built from it:
- which CW side (CW-U or CW-L) the stock sets: ours keeps the user's own CW side (`ts.cw_lsb`), USB-side by default;
- whether the stock restores the filter: the doc says "the mode and power level"; ours restores the filter as the brief asks;
- what "mode 4", where the stock refuses keying, is: SAM (V3.7.6, static, `docs/hardware-unknowns.md` row 7).
- a power-off in the middle: the stock keeps its saved mode in RAM; what it saves at power-off is not traced.

## Done
1. `firmware/tuner`: `tun_mode_take` / `tun_mode_give`, a keeper for the radio's mode, CW side, DIGI side, digital mode, filter and dial. A second take while held keeps the first (never saves CW as the user's mode); give works once. Commit: see below.
2. `test_tuner`: every mode (LSB, USB, CW, AM, FM, DIGI, each with its own sides and filter) through eleven ends: matched, failed, refused by the TX range, refused by TX lock, refused at the key-up, an SWR trip, PTT, stop, power up, unkeyed, power-off in the middle. Each comes back the same; the range and lock refusals never key.

3. Glue (`pmr171_tuner_glue.c`, commit f31e2d6b): before `tun_start` the radio's mode is taken and CW set (`mode_cw`), so the TX check and every key-up check are CW's: `Pmr171TxPolicy_CheckTx` then also checks the CW carrier offsets (sidetone, 750 Hz). The mode goes back on a refused start, in `end_tune` when in RX, else on the next RX tick, and in the new `Pmr171Tuner_PowerOff`, which `ui_driver.c` calls before the power-off save and before `UiDriver_SaveForRestart`'s save (a tune in the middle ends unkeyed, and the tune power level goes back too). The dial is put back explicitly, so UHSDR's CW offset shift on a mode change can't move it. Protections, TX checks and the power step are unchanged.

## Defaults chosen
- CW side: the user's own `ts.cw_lsb` (USB-side unless they chose CW-L). Filter during the tune: CW's own last used.
- Not covered: a band change or a menu save in the few ticks between the tune's start and its key-up (RX) would store CW for that band; not tested.

## Checks
- `test_tuner` on 6d0f6e09: 1093 checks, 0 failed (run alone). A mutation (take always saves) gave 132 failures, so the new checks bite.
- On the merge 256567ad (master merged, no conflicts): `make check test` under the build lock, detached, pid 1800167, log `build/tuner-cw-carrier-tests.log`: result not known at hand-back.
- `tools/build-uhsdr.sh firmware-pmr171`, pid 1755049, log `build/tuner-cw-carrier-build.log`: queued on the build lock since about 03:38 UTC, result not known; it builds whatever the worktree holds when it starts.
- An earlier `make check test` run beside the queued build timed out at 280 s under load 10-12 (no result); a second, unlocked, was stopped on the coordinator's note.

## Next
- Read the two logs above; then `tools/build-uhsdr.sh firmware-pmr171-rx`, `tools/panelsim/check.py` (the glue calls new UHSDR functions; panelsim links `audio_filter.c`, `radio_management.c`, `ui_driver.c`, so no stub should be needed: not checked) and `pytest tools/txtick`, all on the final commit.
- At the radio (owner): one tune from each of USB, LSB, CW, FM, AM, DIGI; check the carrier is CW and the mode, side, filter and dial come back; then a power-off in the middle of a tune.

## Fix round (review by aramder, 16 Dec 2026; brief `docs/briefs/fix-cw-carrier.md`)
- 65eb26f8 `firmware/tuner`: the mode keeper is armed at the tune's start (`tun_mode_arm`, the mode left as it is); `tun_mode_take` sets CW only when called, and returns -1 (no key-up, nothing to put back) when the dial, band, mode, sides or filter moved since the arm; `tun_mode_cw_held`; `tun_end_drops_ptt` (PTT stop). Host test `test_mode_gate` plus the reworked `keep_case`: `test_tuner` 1158 checks, 0 failed on 65eb26f8. Without the fix the test does not build (the old keeper has no arm, and its take set CW at any time).
- f31e8f27 glue: CW is set in the key-up's own tick, relays settled, right before `RadioManagement_Tune(true)`; a change since the start or a refused key-up stops the tune with the user's mode back in the same tick. The TX check is CW's (`check` passes `DEMOD_CW`). A tune ended by PTT or the paddle clears `ts.ptt_req`. `RadioManagement_HandlePttOnOff` drops a PTT request while `Pmr171Tuner_CwHeld()` (only in a possible gap between the unkey and the mode back); FT8's `ft8_back` waits while it holds.
- Not host-testable: the glue's order inside one tick; it needs a radio run (receive side) or panelsim.
- Default chosen: a dial change of any size between the start and the key-up cancels the tune; satellite tracking's Doppler steps would cancel too (not checked whether they run then).
- Merge of `origin/master`: 115 commits, no conflicts; `EEPROM_FIRST_UNUSED` is 877.
- Checks on 9a77c739: `tools/build-uhsdr.sh firmware-pmr171` then the full host suite were started detached (pid 2029502, logs `build/fix-cw-carrier-build1.log`, `build/fix-cw-carrier-tests.log`); at 06:58 UTC the build had passed the flash guard (59 checks, 0 failed) and was still compiling; results not known at hand-back.

## Next (fix round)
- Read the two logs above (the run prints "build exit N" and "tests exit N" in the tests log); a build error means the glue edits need fixing. `firmware-pmr171-rx` (the new stub) and panelsim (radio_management.c now calls `Pmr171Tuner_CwHeld` under PMR171_BOARD) not built.

## Batch carry (22 Dec 2026)
- 4e1a59fc: base 3155ab50 merged in (`test_tuner.c` keeps test_mode_gate and test_rly_rows); then #214 (6b2521f6, which holds #251 #260 #277 #208: the glue's check() keeps the channel TX-off refusal and checks the policy in DEMOD_CW; the power-off save runs Pmr171Tuner_PowerOff, then Pmr171ChanUi_PowerOff); stubs 01526ab5 (test_tuner_glue stopped building after the base merge, as the glue includes audio_driver.h and audio_filter.h); then #233 (a168638e: the key-up keeps the mode_cw() gate and #233's key_refused, and gives the mode back at once when the key-up is refused; the stub uhsdr_board.h has the real DEMOD values).
- What changes for the user: in every mode the tune keys a CW carrier, and afterwards gives back the mode, sideband, digital mode and filter. A tune in FM at 28 MHz and up is still refused, because that check reads the user's mode at the start; left as it is for now.
- Tests on 4e1a59fc: test_tuner 2014 checks, 0 failed; test_tuner_glue 102 checks, 0 failed; test_tune_glue 0 failed; test_txprotect ok. Clean against #66 at 145b00eb (merge-tree on the base, 22 Dec 2026).
- Dry run on base 3155ab50 (22 Dec 2026): batches 2 and 3, then #260 #277 #208 #214 #66 (145b00eb) #233 #102 #35 #27 #74 (b49d1b3f), each merged on the one before: 48 in, none left out (tree 3902e2bf).
- This push needs Aram's approval again.

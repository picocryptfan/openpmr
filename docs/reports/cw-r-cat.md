# Report: cw-r-cat (CW is a carrier with no sideband, from CAT too)

Brief: `~/.local/state/openpmr/briefs/cw-r-cat.md` (17 Dec 2026). Branch `cw-r-cat`, from master d0d49621. Code commit 2550ff9c.

## Paths that set `ts.cw_lsb` or pick CW-R/CW-L, and which run in firmware-pmr171
1. FT-817 CAT (`cat_driver.c`, built as `pmr171_ft817.c` with the `Ft817Cat_` prefix): runs in the image; the CAT glue sends it every USB packet that is not PMR-171 CAT. Mode set 3 (CW-R) set `ts.cw_lsb`; mode read gave 3 for CW with it set.
2. PMR-171 CAT and the operator protocol's link (`cat_dispatch.c`, `cat_rsel_from_cat` and `cat_rsel_from_link`, applied by `Pmr171Cat_ModeApply`; `pmr171_oproto_glue.c` line 413 uses the link one): run in the image. CAT's CW-L and the link's mode 3 set `ts.cw_lsb`.
3. Channels (`pmr171_chanui_glue.c`, `set_cat_mode`): a CW-L record set `ts.cw_lsb`.
4. UHSDR's alternate mode from CW (`RadioManagement_NextAlternativeDemodMode`): flipped `ts.cw_lsb`.
5. The side from the CW offset mode (`RadioManagement_CalculateCWSidebandMode`): used at settings restore (`ui_driver.c` 1052), a band change (`ui_driver.c` 3590), UHSDR's menu (`ui_menu.c` 1315, 1353) and after the menu app (`pmr171_uiapps_glue.c` 736). It gave LSB in offset modes 1, 4, 7 and, below 10 MHz, 2, 5, 8.
6. The virtual keyboard (`ui_vkeybrd.c` 780, in `files.mak`): set `ts.cw_lsb` from its button. Whether the PMR-171 UI ever opens it was not checked.
7. The mode key (`pmr171_uikeys_glue.c` 257-278): only puts back the value it read, so it sets nothing new.
8. `ts.cw_lsb` itself is not stored in settings: power-on sets it false (`uhsdr_main.c` 298), then path 5.

## What changed (2550ff9c), PMR-171 only (`PMR171_BOARD`, or PMR-171 glue)
- Path 1: CW-R is taken as CW; the mode read gives 2 (CW) for CW always. FT-817 programs accept 2 as CW. Other boards: unchanged.
- Path 2: CW-L and CW-R set CW and read back as CW (CAT `CAT_M_CWR`, link 2). These are #72's exact lines (`cat_dispatch.c`, `cat_dispatch.h`, `test_catmode.c`), so the two branches merge clean there.
- Path 3: a CW-L record tunes as CW. Path 4: no flip (#72's exact lines). Path 5: always false, so the LSB and auto offset modes act as their USB ones. Path 6: false.
- The carrier itself: `RadioManagement_GetCWDialOffset` no longer reads `ts.cw_lsb`, and the TX carrier glue (`pmr171_txcarrier_glue.c`) gives `txc_cw_offset` a `cw_lsb` of 0. So a stale `ts.cw_lsb` from any path missed here moves neither the dial offset nor the BK4819's TX offset, in any offset or SHIFT mode.
- Receive still read `ts.cw_lsb` through `RadioManagement_LSBActive`, and so did transmit (round 2 below fixes it). Still read for display only: `audio_convolution.c` 693, `ui_spectrum.c` 325 and 2417 (markers), `ui_driver.c` 1687 (mode name) and 2846 (the RX offset modes' shown frequency); no path above sets it now.

## Tests (host, on 2550ff9c)
- New `test_cwside` (with `-DPMR171_BOARD`) and `test_cwside_other` (without): the real FT-817 mode set and read, `GetCWDialOffset`, `CalculateCWSidebandMode` and `NextAlternativeDemodMode`, cut out of their text, at 7.030 MHz, offset modes 0 to 8. Both ok, 0 failed.
- Against master's `radio_management.c` and `cat_driver.c`, `test_cwside` failed 27 checks: FT-817 CW-R in modes 0-8 (the offset moved in 6-8), the alternate mode in 0-8 (offset moved in 6-8), the offset-mode side in 1, 2, 4, 5, 7, 8 (offset moved in 7, 8), a stale `cw_lsb` in 6-8. These checked the offset only. Corrected in round 2 (Aram's review): on master, `cw_lsb` swapped the CW I/Q in every mode, so in 6-8 the offset moved while the carrier stayed, and in 0-5 the carrier moved; `test_cwside_other` now checks that for other boards.
- `test_txc_glue`: new loop over modes 0-8, tune off and on, `cw_lsb` 0 and 1 gives one offset. Against master's glue: 7 fails (the input check and modes 6-8 tune off and on: 650 Hz against -650 Hz, 750 against -750 Hz). On the branch: ok.
- Changed expectations, both the brief's behaviour change, not a weakening: `test_txc_glue` line 292 now expects the glue to pass `cw_lsb` 0 when `ts.cw_lsb` is 1; `test_catmode` rows for CAT CW-L and link 3 now expect CW back (#72's rows). `test_catmode`: 64751 checks, 0 failed.
- Not covered by a host test: path 3 (the channel glue) and path 6 (the virtual keyboard). The carrier guard covers them on TX.
- No full suite run (the merge-check queue runs it).

## Firmware build
- tools/build-uhsdr.sh firmware-pmr171 on 2550ff9c: layout: bank 1 806664 B used, 110840 B free; sectors 8-9 259687 B
- Round 2, on 4d5eb363: firmware-pmr171 rc=0, errors=0; layout: bank 1 806584 B used, 110920 B free; sectors 8-9 259687 B; eeprom and nor guards ok.

## Overlap with #72 (sideband-free-3, open)
#72 clears `ts.cw_lsb` in the CAT glue and changes the same `pmr171_chanui_glue.c` area: expect a small conflict there when one merges after the other. The other shared lines are identical.

## Docs made out of date
None found by name; `docs/protocol.md` on master was not checked for CW-L wording (#72 updates it).

## Round 2 (Aram's review of 3a16f118; brief fix-97-1)
- Point 1, fixed in 4d5eb363: `RadioManagement_LSBActive` gives false (USB) for `DEMOD_CW` on the PMR-171, so `TxProcessor_CW` never swaps I/Q from `ts.cw_lsb`. Every CW TX reader checked: `TxProcessor_CW` (LSBActive), `GetCWDialOffset` (round 1), the carrier glue (round 1); `TxProcessor_Run`'s CW branch and the TUNE DDS read nothing else; `SetDemodMode`'s keep-signal shift calls LSBActive for the mode it leaves, never CW. Receive, the spectrum and the scope also follow LSBActive, so CW receive is USB too. Other boards: unchanged (`#ifdef`).
- Point 2, test in 4d5eb363: `test_cwside` now also cuts out the real `LSBActive` and `TxProcessor_CW` (`tx_processor.c`), feeds it a complex tone, and checks the LO (dial + CW offset), the tone's I/Q side and the sidetone audio are the same with `cw_lsb` true and false, keyed and in TUNE, modes 0-8. On 3a16f118's `radio_management.c`: 18 failed (modes 0-8, keyed and TUNE). On 4d5eb363: both builds ok, 0 failed. `test_cwside_other` checks master's behaviour: I/Q side flips in every mode, the LO moves 1300 Hz only in 6-8. `test_txchain` and `test_vupower` (cut from the same file): ok.
- Follow-ups not changed here: `memmap.c` 27 and 37 map the link's 2 (CW) to `CAT_M_CWL` and 3 to `CAT_M_CWR`; whether a stored `CAT_M_CWL` is listed as CW-L was not checked, so the mapping is left for a job that checks the channel list. Release notes: no unreleased section in `CHANGELOG.md`; suggested line: "CW has no side: CW-R and CW-L from CAT, the link and channels are plain CW, and the LSB and automatic CW offset modes act as their USB ones." The #72 conflict in `pmr171_chanui_glue.c` is for the coordinator's merge. Aram's radio point (mode 0 TX a sidetone below the dial, receive above) needs row 1 of `txc-cw-tone.md`'s key-up plan; not touched.

## Carry-up (carry-tx-e, 22 Dec 2026)
- Merge line (batch terms, merge commits): base 3155ab50 (e52c8d77), then #251's approved head 9032e26b (eca2e01d); merges clean on the chain (batches 2-3, 260 277 208 214 66). Conflicts: Makefile (cw-r-cat's block beside the base's pttwait and #251's txmove blocks), test_txc_glue.c (both loops kept: this PR's carrier check and fix-130-1's receive offset), txcarrier glue (the chain's `txc_tune_keyup` line with `in->cw_lsb = 0u`).
- Kept (the chain lacks them): FT-817 CAT read 3 and set 3 as CW, the virtual keyboard's CW-R, `CalculateCWSidebandMode` false, the carrier's `cw_lsb = 0u`.
- Dropped (09539c5d): the `GetCWDialOffset` guard (dead: the chain's fix-130-1 returns `Pmr171TxCarrier_CwRxOffset()` first), the `LSBActive` guard (the chain's fix-130 sets the CW receive side from `ts.cw_lsb`, Aram's review of #130), and test_cwside's TX and dial-offset checks (TxProcessor_CW is now `Pmr171TxCarrier_CwTx`, tested in test_txc_glue).
- Still open, not changed here: the band-memory jump can set `ts.cw_lsb` (uikeys glue `band_modes`), and the chain's receive offset still follows it (CW-L 650 Hz above the dial).
- On 09539c5d: test_cwside and test_cwside_other ok, test_txc_glue ok, test_cat passed.

## Band memory and channel list (fix-97-bandmem, 22 Dec 2026)
- Writes of `ts.cw_lsb` on the PMR-171 build at 60b76dc5: two could leave it set. `pmr171_uikeys_glue.c` 257 (`band_modes`: a jump put back the side from before the move, after `UiDriver_SelectBandMemory` had cleared it) and `pmr171_chanui_glue.c` 70 (`set_mode`: leaving the channel list put back the side saved on entry, line 169). The others write 0 on this build: `ui_driver.c` 1061 (settings restore, `Pmr171ModeKey_CwStart`) and 3688 (band memory, `Pmr171ModeKey_CwLsb` 0), `cat_driver.c` 1198 (CW-R as CW), `pmr171_cat_glue.c` 237, `pmr171_modekey_glue.c` 120 and 163, `ui_vkeybrd.c` 796, `ui_menu.c` 1319 and 1361 and `pmr171_uiapps_glue.c` 739 (`CwStart`), `radio_management.c` 2505 (not built on the PMR-171), `uhsdr_main.c` 298 (init). The settings store and the band memories hold no CW side (`decod_mode` only); a channel stored as CW-R or CW-L recalls as CW (`set_cat_mode`).
- Fix (ea1b779a): `band_modes` and `set_mode` clear `ts.cw_lsb` and set the mode again when they clear a side, so the CW receive offset (`RadioManagement_GetCWDialOffset`, `radio_management.c` 886) is on the normal side.
- Test (50a64f53, 5d894705): `test_modeset_glue` rows for a CW jump into a CW band and into a USB band, the band list's pick, and the channel list. With the glue of 60b76dc5: 4 failed (lines 275, 283, 296, 297). On 5d894705: ok, 0 failed; test_cwside, test_cwside_other, test_txc_glue ok, test_cat passed, test_settings 0 failed. test_chanrecall_glue, named in the brief, has no rule on this branch.
- Merge of #108's approved head 990764e5 (6e51705c, #108 goes before #97): conflicts in `pmr171_chanui_glue.c` (#98's `set_mode_sides` kept, with the `ts.cw_lsb` clear inside it, before its FM return) and `test_modeset_glue.c` (both sets of rows kept). On 6e51705c: test_modeset_glue ok (0 failed), test_chanrecall_glue ok, test_chanui_keyed 0 failed, test_cwside and test_cwside_other ok, test_cat passed, test_txc_glue ok. The batch dry run was not run: /home had 1.1 GB free, under the 1.5 GB it needs.

## Next
The firmware build of 6e51705c (queued: `fw cw-r-cat`), the batch dry run once /home has 1.5 GB free, then the coordinator's review and merge check.

# sb-digi: plain DIGI and FreeDV keep a sideband pick of their own

Brief: `sb-digi` (coordinator's brief file), round 2 from the coordinator's message. Branch `sb-digi`, from `origin/sb-poweroff` at b922b4f5 (#203), stacked on #203. Draft PR #206. 2026-12-20 UTC.

## How UHSDR sets the side today (traced)
- Plain DIGI (no codec) and FreeDV use the same flag as RTTY and PSK, `ts.digi_lsb`: the screen's DI-L/DI-U (`ui_driver.c` 1751), receive through `RadioManagement_LSBActive(DEMOD_DIGI)` (`radio_management.c` 2473, `audio_driver.c` 2767), and FreeDV's transmit, which swaps I and Q by the same call (`tx_processor.c`, `TxProcessor_FreeDV`).
- UHSDR's own side by frequency (`RadioManagement_IsApplicableDemodMode`, LSB/USB auto-select) has been compiled out on the PMR-171 since #72. So before this job, plain DIGI and FreeDV took whatever `ts.digi_lsb` held last (RTTY's or PSK's pick, or a CAT-named side).
- RTTY's and PSK's pick reaches `ts.digi_lsb` through `Pmr171ModeKey_DigiStart` -> `sb_start`, called at each way into DIGI or codec change: the DIGI toggle (`ui_driver.c` 803), the band memory (3681), the A/B swap (`radio_management.c` 2757), the settings load (`Pmr171ModeKey_SbLoad`), and the MODE key's `Set` (`sb_start(m)`).

## Done
1. Code and tests, 963ca2bd: `uk_sb_kind` gives `UK_MD_DIGI` and `UK_MD_FDV` `UK_SB_DIGI` (`firmware/uikeys/uikeys.c`). `Pmr171ModeKey_DigiStart` starts plain DIGI (`DigitalMode_None`) and FreeDV (under `USE_FREEDV`) on their own pick, USB until one. `sb_now`, `sb_set`, `Pmr171ModeKey_Now` and the MODE key's `Set` follow from the kind with no other change.
   - Store: no new id. #203's 3 ids (992-994) hold 2 bits for each of 24 modes; DIGI is mode 11 and FreeDV mode 9, both in id 992's slots, which `uk_sb_keep`/`uk_sb_restore` already cover and now keep. `EEPROM_FIRST_UNUSED` is unchanged. An old store has 0 there: USB.
   - Failed before the fix (base code with the new tests): test_uikeys 10, test_modekey_glue 15.
   - test_uikeys `test_sideband3`: DIGI and FreeDV moved from the no-side list to the side table (the old assertion held the old rule, which the brief changes); a pack/restore round trip; an empty store gives none (USB); CW, AM, FM, APRS stay none.
   - test_modekey_glue mirrors UHSDR's codec order with `USE_FREEDV`; new block: DIGI and FreeDV on USB the first time, each on its own pick, kept apart from RTTY's and PSK's, restored after a restart, USB from an empty store.
2. Docs, f6228a2e, and 3adb3872: CHANGELOG's Digital modes line (#203) names plain DIGI and FreeDV, the MODE key's LSB/USB in them, and CAT and the band change. README's known-bug sentence about plain DIGI is gone. `development/hidden-settings.md` unchanged: no setting hidden or removed.
3. Round 2, bcaf3b2a (the coordinator's decision): CAT DIGI with no side named (`Pmr171Cat_ModeApply`) and a band move that keeps DIGI (`band_to`, its mode step now `band_modes` in `pmr171_uikeys_glue.c`) call `DigiStart`: DIGI's own saved pick, USB until one, never a side another mode left, and no pick noted. test_modekey_glue's old line-87 check (a leftover LSB kept) now expects DIGI's own USB, with a comment saying why; new checks: CAT DIGI after an RTTY LSB pick stays on DIGI's pick and notes nothing; DIGI's own LSB beats a leftover USB. test_modeset_glue now cuts `band_modes` (Makefile `UKG_SRC`); new checks: a jump onto a band whose memory holds RTTY on LSB, and onto one holding USB with a stale side, both keep DIGI's pick. Failed without the two calls: test_modekey_glue 3, test_modeset_glue 2.
4. Round 3, 84550819 (Aram's review of #206 at 8bc842ed): recalling a channel stored as DIGI (`set_cat_mode`, `pmr171_chanui_glue.c`) from another mode now calls `DigiStart` after setting the codec to none and before `set_mode`, so it takes DIGI's own pick, not the side RTTY or PSK left, and the next look saves no pick the user never made. test_modeset_glue cuts `set_cat_mode` too; new checks: RTTY on LSB, then USB, then the recall gives DIGI's USB and DIGI's pick stays unset; DIGI's own LSB comes back; already in RTTY, the recall keeps RTTY and its side. Failed without the call: test_modeset_glue 3. Not done: the review's note that the MODE key's flip in DIGI and FreeDV belongs in the manual's keys chapter too (left for the coordinator).

## Which pick wins when the codec changes
The new codec's own pick, at every caller of `DigiStart`: RTTY -> none gives DIGI's pick, none -> FreeDV gives FreeDV's, back to RTTY gives RTTY's. Each codec's pick is kept for it. RTTY and PSK act as in #203 (its checks pass unchanged).

## Behaviour change (as the brief foresaw)
In plain DIGI and FreeDV, LSB or USB from the MODE key's list (or the Modes row) on the other side now flips the side and stays in the mode; on the side it has, it leaves for plain SSB. Before, both went to plain SSB.

## Notes
- FreeDV is in the PMR-171 image (the coordinator: the H7 build doesn't set `IS_SMALL_BUILD`; image S's ELF has 19 freedv symbols). CHANGELOG now names it.
- `Pmr171ModeKey_Now` notes the side on screen whenever DIGI is on, as it already did for RTTY: after a way in with no pick yet, the first look records USB (1), which reads the same as none (0).
- Plain DIGI's transmit: `tx_processor.c` has no DEMOD_DIGI branch without a codec, except the DIGIQ audio source; not traced further.
- PR Safety box ticked to be safe: FreeDV's transmit side follows the pick; two more modes' bits in #203's existing ids.

## Tests, on 84550819 (host, single binaries, no warnings)
test_uikeys 11124 checks 0 failed; test_modekey_glue ok; test_modeset_glue ok; test_settings 6433142 checks 0 failed. No full suite, no firmware build (`pmr171_uikeys_glue.c`, `pmr171_cat_glue.c` and `pmr171_chanui_glue.c` changed, so the firmware build will be their first compile), no panelsim, no radio.

## Dependencies, permissions
None added; no permission changes.

## Device steps (for the coordinator, receive only)
1. Build and flash; pick DIGI (DI-U); pick LSB from the MODE key: DI-L, still DIGI. Pick RTTY: RT-U. Pick DIGI: DI-L.
2. Power off and on in DIGI: DI-L.
3. In USB, set DIGI by CAT with no side: DI-L (DIGI's pick). Recall a channel stored as DIGI from USB: DI-L. Type a frequency on another band (keypad entry, a jump, which keeps DIGI): DI-L.

## Next
Coordinator: firmware build, merge check, flash and the device steps.

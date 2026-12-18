# ctl-rx: AF volume, RF gain and squelch in the app (A-7a)

Branch `ctl-rx` from `origin/flash-room-3` (PR #64, 2a01e8d2). Draft PR to `master`, holds #64.

## Done
- 80a58fdd: settings rows "Volume" (Sound, keyless `ST_KEY_NONE + 58`, link id 0x103A, 0-30 in 1, zero text "muted") and "RF gain" (Receive, `ST_KEY_NONE + 59`, link id 0x103B, 0-100 in 2). Squelch: the existing row "FM squelch" (store id 304, link id 0x4130, 0-20) already reads and sets `ts.fm_sql_threshold`, the field the RF and IF panel's Squelch sets, so no second row.
  - Glue (`pmr171_uiapps_glue.c`): both rows get and set through `Pmr171Cat_RxGet/RxSet(RXP_SVOL, RXP_RFG)`, the path the Audio and RF and IF panels and the mute key use, with its clamp (preamp B narrows RF gain to 0-48). No second copy of the state.
  - Radio to app: the settings push poll (`Pmr171Menu_PushPoll`) hashes every table row, so a panel or mute key change pushes SETTING.
  - App to radio screen: new `rx_follow_poll` in `pmr171_uikeys_glue.c`, beside `pwr_poll`: an open Audio or RF and IF panel redraws Volume, RF gain or Squelch when it changes elsewhere (the app, CAT). Before, an open panel kept its old figure until reopened.
  - Web: a "Receive" section at the top of the Receive view (`web/index.html`): three labelled range inputs with an `<output>` each and `aria-valuetext` (the radio's text, "muted" at 0). Set on change (SET_VALUE), the SETTING answer shown; pushes shown; read once a session (SET_GET); enabled only with control and the settings cap. Pure parts in `web/strip.js` (`RX_CTL`, `rxSet`, `rxShown`), wiring in `web/app.js`.
- 917a94be: `docs/settings-app.md` §1 rows for Volume and RF gain; `development/hidden-settings.md` notes the two keyless rows over AUDIO_GAIN and PMR171_RFG.

## Saved at power-off
Unchanged. All three were and stay in the config table (`ui_configuration.c`: AUDIO_GAIN, PMR171_RFG, FM_SQUELCH_SETTING) and are saved with it as before. The new rows have no store id, so no `EEPROM_FIRST_UNUSED` change. Keyless 58 and 59: every remote branch was checked; 50 and 54-57 are taken there.

## Defaults chosen
- Ranges from the panels (`firmware/uikeys/uikeys.c`): Volume 0-30, RF gain 0-100 in 2, Squelch 0-20. The table row's RF gain range stays 0-100 with preamp B; the radio clamps to 0-48 and the app shows the answer.
- Volume's range is the panel's 0-30, not the Volume limit, as the panel does today.

## Tests (code at 80a58fdd; the docs commit changes no code)
- Host: test_settings, test_uiapps, test_uikeys, test_menuwalk, test_fmapp built and passed (run on the tree before the commit, the same code).
- `settings-rows-check.py`: 0 failing (116 rows of §1, 276 table rows).
- `node --test web/test/`: 305 pass, 0 fail, including 3 new ctl-rx cases in `strip.test.js` (row ids and ranges match the table, SET_VALUE and SETTING handling, the labelled controls).
- Not run: `node tools/layout-check.js` (cut off by my 100 s timeout, result not known) and the firmware build `tools/build-uhsdr.sh firmware-pmr171`: out of call budget. The glue changes are compiled only by that build, so they are unchecked. Bank 1 free against #64's: not known.

## Radio rows (receive only, not run)
1. App Volume to 10, then 0: the radio's volume follows, mute shows at 0; with the Audio panel open its Volume redraws.
2. App RF gain to 60: the RF and IF panel shows 60; with preamp B, 60 comes back as 48.
3. App Squelch to 5: the panel's Squelch shows 5.
4. On the radio, change each in its panel: the app's control and figure follow within a second.

## Next
Run `tools/build-uhsdr.sh firmware-pmr171` with the lock and record bank 1 free against #64's; run `node tools/layout-check.js` with a longer timeout; then the radio rows above.

## Round 2: Aram's review (fix-78-1, 17 Dec 2026 UTC)
- Merged origin/master (71 commits, no conflicts): 329202cb.
- 1, blocking: `pmr171_uiapps_glue.c` now includes `rxpanel.h` (9b986655). Failing before: the merge check at 24b91a86 (4 errors in each image, panelsim check failed).
- 2, volume limit: `rxp_svol_limit()` in `firmware/rxpanel`, used in the shared panel path (`glue_rx_ctl`, RXP_SVOL), so the app, the Audio panel and CAT stop at the user's limit (9b986655). Host test `test_rxpanel`: ok, 0 failures; the old head has no clamp to the limit (it set 30 over a limit of 20).
- Minor, slider moved by a push while dragged: `rxHeld()` in `web/strip.js`, used by `web/app.js`; a push held during a drag shows on blur (d9c31fbc). `web/test/strip.test.js`: 20 pass, 0 fail.
- Builds on d9c31fbc: firmware-pmr171 rc=0, 36 warnings, bool order check 202 files, 0 failing, bank 1 110344 B free; firmware-pmr171-negtest rc=0.
- Next: firmware-pmr171-rx was still building at hand-back (job's run, pgid 3399006, log build/fix78/builds.log), then `tools/panelsim/check.py` chained after it (pid 3422921; its log build/fix78/panelsim.log was not there when read, cause not known). Read both results, then the merge check.

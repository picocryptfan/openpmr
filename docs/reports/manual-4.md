# manual-4: Aram's six TX statements, the unsettled defaults, the hidden-table conflict

20 Dec 2026, branch `manual-1` (pull request #65). Brief `~/.local/state/openpmr/briefs/manual-4.md`. Docs only: no build, no radio. Master merged in first (no conflicts, pushed). Code read in this worktree after the merge.

Commits (each checked with `git show --stat`): the six statements `310c233f` (README.md, chapters 4, 5, 6); chapter 4 defaults, hidden rows, `docs/settings-app.md`, `development/hidden-settings.md` `8e11e818`.

## 1. Aram's six statements (the review at 5c2f3953)

1. Supply limits: the code agrees with Aram. `firmware/txprotect/txprotect.c` `txpr_tick`: `p->low` and `p->high` only set the key-up reason (lines about 262-268); the trips that unkey (`p->latch`) come from the audio clock, PA temperature, SWR result watchdog, SWR trip, watt protection and TX timer. Chapter 6 now says so and the "Check on the radio" gap is gone.
2. Other models: agrees. `firmware/rfpath/rfp_board.c` `rfp_board_apply`: on the answers "is a PMR-171" (`RFP_ASK_IS171`) and "own risk" (`RFP_ASK_OWNRISK`) the radio takes the matched row, the PMR-171's tables. Chapter 6 says "every key-up is refused" only without that answer, and points to chapter 1.
3. Watt limit and the Power meter scale: agrees. `firmware/meters/meters.h` `METERS_LIMIT_X100` (14.12) and `meters.c` line 254: `trip_fwd_w` is the larger of the shown watts and 14.12 times the unscaled reading. The scale doesn't change the SWR (`meters.h` lines 100-102). Fixed in chapter 5 (two places), chapter 6 (two places) and README line 129. The code comment says the factor is not measured on the PMR-171; the manual says that and gives Aram's 21 W / 22 W report only as "a tester reported". The 14.12 factor itself is untested by me.
4. TX power row: agrees. `firmware/settings/settings.c` has no Power step row in Transmit (only the PA key's Power panel: `docs/manual/03-keys-and-screens.md` line 54); Tune power's last choice is "as TX power". Chapter 5 fixed in three places (the Power list, the Tune power line, the first-key-up step).
5. Low voltage cutoff: agrees. `settings.c` has the row "Low voltage cutoff" (off by default, per its own text) before "Low voltage at". Chapter 4 now lists both, and says nothing protects the battery until the cutoff is on. The default comes from the row's text, not from the store (the dump shows no default).
6. Screen texts: agrees. `pmr171_txprotect_glue.c` lines 224-232 draw `txpr_text` (VSWR-HIGH, TOT-TIMER, HIGH_TEMP, LOW_VOLTAGE, HIGH_VOLTAGE, "NO TX: ..."; the watt text is two lines) once PTT is released; a refusal is drawn at the key-up (`Pmr171TxProtect_KeyUp`). The `txrefuse.c` "TX off: ..." texts of those reasons have screen flag 0 and go to links and A-CALL only. Chapter 6's table columns, intro and the four refusal rows (PA temp, battery, frequency, setting) now give the short names first.

## 2. Defaults (chapter 4)

- Volume limit: 30 on the PMR-171 (`ui_configuration.c` line 44, `CFG_MAX_VOLUME_DEFAULT AUDIO_GAIN_MAX`; `ui_configuration.h` line 78 gives 30); the other `#else` definition is the non-PMR-171 build's. Manual had 16.
- AGC threshold: 5 (line 45; the code comment says the display adds 20, so the screen may read 25: not checked). The `#else` 20 is not this board's.
- S-meter attack 50 and decay 5: the rows' own text says so, as the manual had. Not checked in the store.
- SSB and AM TX filter: on, from the rows' text (`settings.c` lines 212-215). Not checked in the store; `EEPROM_TX_FILTER` default 0 in `ui_configuration.c` line 317 is a different field (the TX audio filter).
- On Mode: AM off (`ui_configuration.c` line 238 `AM_MODE_DISABLE` 1, and the row text); CW, Digital on; FM, SAM off. The manual had AM on: fixed.
- CW offset: TX, as `CW_OFFSET_MODE_DEFAULT` is `CW_OFFSET_USB_TX` (`radio_management.h` line 284). That "USB_TX" is the list's first choice (TX) is read from the names, not from the enum. Not checked.
- Power table rows (Power table band, Power table point, Point step, Point watts): added to chapter 4's Transmit text from `settings.c` lines 177-185. Point watts' unit is not given in the sources.
- Not settled: FM deviation (no row in the manual; the default is in `RadioManagement_FmDevIs5khz`, not read); Knobs follow TX, TX mutes line out, CW noise cut (on, by its text), FreeDV mode, Olivia pair, Dynamic tuning, Smooth tuning, Keep out-of-band, the tuner rows.
- `docs/settings-app.md` Key light fixed (on; `lights.h`).

## 3. The hidden-table conflict

What decides it, in the code: a row's model mask. `settings.c` rows with `ST_M_NONE` (0) are on no page: `st_rows` returns rows whose mask has the model's bit. Four rows have it: CW threshold, CW 3 Goertzel, Digital decoding and Text decoder (`settings.h` line 36). Another switch, `ST_F_HAND`, hides a row until a condition holds (`st_shown`, used in `uiapps.c` `ua_set_rows`).
- CW threshold, CW 3 Goertzel: hidden, as the docs said.
- CAT in sandbox (Links, `ST_KEY_NONE + 48`, line 419) and CAT IQ frequency (System, id 315, line 589) have rows on every model's page (mask `A`): not hidden. The docs were wrong: `hidden-settings.md` line 46, `settings-app.md` line 128 (which also contradicted its own table lines 103 and 124) and chapter 4 lines 150 and 195. Fixed; the manual now gives both rows. UHSDR's on-radio menu is out of the build (`pmr171_menu_glue.c` line 4), so the Settings app is the only place.
- Digital decoding and Text decoder: also on no page, but chapter 4 listed them as settings. Removed from the tables; the hidden table now names them. `hidden-settings.md` doesn't mention them: not added (a design doc, left for the next review).

## Findings 7 to 13 (second part of the job)

Commits (checked with `git show --stat`): chapter 3 `0059d7aa`, chapter 5 and the manual's README `808c6184`, chapter 6 `998d9a09`.
- 7: agrees. Chapter 5 "Ways to key up" now names VOX (`firmware/vox/vox.h` lines 1-16: USB audio source only, same TX request and check, locks after a refused or ended key-up until turned off and on), the CW beacon (`pmr171_cwtext_glue.c` lines 1-8 and 58), the APRS beacon and the frames a link or the KISS port sends (`pmr171_aprs_glue.c` lines 2-24: the TX check and every protection hold). Not read: the KISS port's own file.
- 8: agrees. #191 came after test.11, so the bullet under "On test.11" was wrong. It now says test.11 keys such a tune as plain FM and #191, merged since, refuses it.
- 9: chapter 6's example is now "27.3 W > 25 W" (format from `txprotect.c` `txpr_watt_text`).
- 10: agrees. `pmr171_uikeys_glue.c` line 949: `UK_A_AUTOCALL` acts only for `o.arg` 1 to 4 (`acall.h` has 8 slots, but the hold sends 1 to 4). Chapter 3 lines 16 and 36 fixed.
- 12: chapter 6's Supply low row says the refusal has not been seen to act, with Aram's 5.6 V / 6.0 V figures (the review; not checked by me).
- 13: chapter 5's opening and the manual's README now say two radios; the second keyed on HF on test.11 into a 50 ohm dummy load with no outside wattmeter (issue #15's first comment). The code can't confirm it: that is Aram's report. a972d84a is the merge of #162 (the CAT key-up ending), not a TX test.
- Not changed: `README.md` (the repository's) lines 25, 94 and 103 still say one radio, the owner's own; for the owner to decide.

## Next

Ask Aram to review again. Defaults still owed: FM deviation and the rest under "Not settled".

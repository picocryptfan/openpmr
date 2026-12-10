# dead-settings: the stored-only settings made to act (10 Dec 2026)

Brief: `docs/briefs/dead-settings.md`. Branch `dead-settings`, both repositories. No key-up of any kind; PTT on RTS left off.

## Items
1. **Handset volume** (HVOL, row 488): drives codec register 3 (the front handset) through `spkvol_map_hvol`: HVOL + 0x2F at the top volume step, as the stock writes it; lower steps come down with the speaker as before. Applied at once from Settings and from the link (`RXP_HVOL`). Default 64 (was 73, the stock's): 64 is the handset top spkvol measured, so a fresh store sounds as before; a store holding 73 is now 9 dB louder on the handset at the top step. Brief vs code: the stock's speaker-amp rule (amp mode 2 above HVOL 65) is not followed; `spkvol.h` records mode 2 as silent on this unit, so the amp stays in mode 1. Test: `test_spkvol` (HVOL block), `test_settings:557`.
2. **CW practice** (TRAINING, row 489): with it on, in CW, in receive, the paddles step a keyer of our own (`firmware/cwprac`; UHSDR's keyer runs only in TX) and its marks sound at the sidetone pitch (`Pmr171CwPrac_Mix`, beside the Koch sender). The paddle interrupt goes through `cwprac_paddle`, which with practice on asks for nothing; the TX check also refuses any key-up while it is on (`TXR_PRACTICE`, "TX off: CW practice", wire 60), so no path keys. Tests: `test_cwprac` (no TX request in 64 cases; UHSDR's rule otherwise; dit, dah, squeeze, modes A, B, ultimate, straight), `test_txrefuse`.
3. **dBm display** (Signal in dBm, row 359, `ts.display_dbm`): the S label shows dBm (1) or dBm per Hz (2, "-150/Hz", from `sm.dbmhz`) in the S units' place, as DBM_EN; the meter choice's volts still win. Test: `test_mainview` (`mv_meter_label`, `mv_dbm_text`).
4. **Frequency font** (row 406): ours draws the frequency in one font (`MV_F_VFO`, `pmr171_mainview_glue.c`); the row should be removed. Not done: see Next.
5. **PTT on RTS** (row 409): it already keyed through UHSDR's CAT loop (`cat_driver.c:1362`, `CatDriver_CatEnableTX`, `RadioManagement_Request_TxOn`, so every TX check, protection and refusal), with RTS as `firmware/rtsrule` keys it. Now through `rtsrule_ptt(enabled, keyed)`; off by default (`ui_configuration.c:361`). Tests: `test_rtsrule` (off never keys; RTS falling, port closed, HELLO each unkey at once). The TX lock, watt limit and SWR trip are not host-tested on this path: the fork's key-up check doesn't build on the host; each has its own suite.
6. **Apps shown** (row 551): nothing counts app use, so "used ones first" has nothing to drive; the row should be removed (also from the apps screen's menu, `UA_MENU_ROWS`). Not done: see Next.
7. **R1, R2**: see below.

## Checks
- Builds at fork 1f6333ef, main d65c6403 (firmware/ as e3d1bd33): `firmware-pmr171` rc 0, 36 warnings, bank 1 79,172 B free (floor 65,536 met); `firmware-pmr171-rx` rc 0, 36 warnings, 151,580 B free; layout, pins, legacy, EEPROM, NOR and bool order checks ok. ELF `build/flash/dead-settings-1f6333ef.elf` (main checkout).
- A fresh worktree fails the bool order check: it compiles `firmware/build/radio/js8_tables.c` before the build makes it. I made it first with the Makefile's own command (`tools/js8/gen_tables.py`).
- Host suites run one at a time at e3d1bd33: test_spkvol, test_rtsrule, test_txrefuse, test_mainview, test_cwprac, test_settings (6,411,127 checks), test_uiapps: 0 failed. `node --test web/test/`: 279 of 279 passed.
- `make -s -C firmware check test FLASH_SRC=/nonexistent` at e3d1bd33: rc 2, stopped at the known `test_fmapp.c:114`; 61 suites passed before it (test_cwprac among them: yes); the suites after test_fmapp did not run.
- Known from the base branch, not this job (coordinator): `test_fmapp.c:114` (817 vs 818), panelsim scenes `setbeacon` and `setkoch`.
- Not done: panelsim (no calls left); the radio (radio was free at 03:05 UTC, but no link readback tool found in the calls left; nothing flashed).

## R1 and R2
purge-map-2 gives R1 as a count (20), not by name. My scan (each `ConfigEntry` row's `ts.` field, named in any of the 390 compiled files of this ELF's units, glue and config excluded) finds 8 that nothing reads: AGC_CUSTOM_DECAY, WIDE_FILT_CW_DISABLE, NARROW_FILT_SSB_DISABLE, MAX_RX_GAIN, NB_AGC_TIME_CONST, SPECTRUM_SCOPE_NOSIG_ADJUST, FFT_WINDOW, Freq_Display_Font (item 4). The other 12 of purge-map-2's 20 are named in a compiled file but, by its count, in code not linked; not reproduced here. None is a duplicate of a working row by name. R2 `ts.pa_cw_bias`: named at `radio_management.c:902`; purge-map-2 found nothing linked reads it. All left in place.

## Docs made out of date
`docs/stock-firmware.md` (HVOL, TRAINING "none"), the PTT_STATE reason list (60 new) if `docs/protocol.md` lists codes (not checked), `development/hidden-settings.md` once 4 and 6 go.

## Next
1. Remove the Frequency font and Apps shown rows: `settings.c` rows 406, 551, `ST_R_FREQ_FONT`/`ST_R_APPS`, glue cases (`pmr171_uiapps_glue.c`), `UA_MENU_ROWS` and `test_uiapps.c:119-120,305`, `test_settings.c:263,314,624`; list both in `development/hidden-settings.md`.
2. Panelsim; flash the ELF (`tools/swd/run.py flash-boot-test <elf> --write`) and read 359, 488, 489, 409 back over the link, receive only.

## dead-settings-2 (10 Dec 2026)
Brief `docs/briefs/dead-settings-2.md`. Main 140af7eb (report after), fork ef416705. No key-up; nothing flashed.
1. **Handset** (done): store mark `EEPROM_PMR171_HVOL_MARK` (818; FIRST_UNUSED 819), as the power-steps mark does it. A store without the mark (every store from before) loads HVOL once as 64 (`spkvol_hvol_load`, called in `UiConfiguration_LoadEepromValues` after the power steps); the mark is saved with the next store save. Test `test_spkvol`: older 73 -> 64, new 73 stays 73; taking out the reset line fails 1, taking out the mark check fails 1. Flash cost 40 B (bank 1 free 79,172 -> 79,132). Not checked: `rxpanel.c:21` still gives RXP_HVOL a 73 in its table (which field it is was not read).
2. **Frequency font, Apps shown** (not done, call budget): neither changed, no row removed. Found: `docs/stock-firmware.md` has no frequency font (the row is UHSDR's old/modern choice; ours draws `P171_FONT_16`, with 16B already marking split and the right VFO); Apps shown is the stock's (`docs/settings-map.md`), 14 apps, and "used ones first" needs a slot-to-app map through `uiapps.c` (number keys, `s.app`) and the glue's draw, plus 7 store ids for 14 8-bit counts.
3. **PTT on RTS** (done): `test_rtsrule` `test_rts_tx` runs the fork's order on the host (rtsrule_ptt, `txp_check`, `txpr_tick` with RTS as a key request): TX lock refuses; 25 results over 21 W trip and unkey; 25 at SWR 3.5 trip and unkey; RTS still high stays refused. Taking out the TX lock line fails 1; each trip's latch line fails 2. The fork glue itself is not host built.
4. **Checks** at main 140af7eb, fork ef416705: `firmware-pmr171` rc 0, 36 warnings, bank 1 79,132 B free; `firmware-pmr171-rx` rc 0, 36 warnings, 151,548 B free; flash guard 59 of 59, layout, legacy, EEPROM, NOR, pins and bool order ok. `node --test web/test/`: rc 0, ℹ pass 279 ℹ fail 0 
- `make -k -s -C firmware check test FLASH_SRC=/nonexistent`: still running at hand-back (run pid 1599426, summary `$CLAUDE_JOB_DIR/tmp/dset2-run/summary.txt`, log `check.log` beside it); counts not known.
- Panelsim (`tools/panelsim/check.py`) and the radio: not run (call budget). Radio was free at 03:21 UTC (no openocd, ttyACM0 unused).
## Next (dead-settings-2)
1. Read the check run's summary; then panelsim.
2. Item 2: build the Apps shown use count, or remove both rows (`settings.c` 406, 551, enum, glue cases, `UA_MENU_ROWS`, `test_uiapps.c:119-120,305`, `test_settings.c:263,314,624`, `tools/settings-rows-check.py`) and list them in `development/hidden-settings.md`.
3. The radio: `tools/swd/run.py flash-boot-test build/uhsdr/fw-i40h7-pmr171.elf --write`, then read 359, 488, 489, 409, 406, 551 back.

## dead-settings-3 (10 Dec 2026)
Brief `docs/briefs/dead-settings-3.md`. Main ff683d5c, fork 53d926fb. No device.
1. **Last host run** (dset2, main 829072b6): two failures. `settings-rows-check` named `PMR171_HVOL_MARK` (this branch's, dead-settings-2) with no line in `development/hidden-settings.md`: fixed, line added (ff683d5c). `test_fmapp.c:114` (first_unused): known from the base, not fixed here.
2. **Apps shown** (works, ff683d5c, fork 53d926fb): "used ones first" orders the apps screen by a use count, more uses first, a tie in the apps' own order. Counted each time an app opens from the apps screen (`ua_use_note`, firmware/uiapps); a full count (255) halves all counts first. Kept in the store, ids 819-825 (`PMR171_APP_USE_0`-`6`, two 8-bit counts a word; FIRST_UNUSED 826), so the order survives a restart; saved with the store's own saves, no extra flash writes. The cursor stays an app index; the tiles, page, number keys and turns map through `ua_app_at` / `ua_slot_of`. The stored value now lives in `ua_apps_order` (was `pmr171_apps_order`). Host test `test_apps_used_first` (test_uiapps): taking out the count line fails 5, the rank line 17, the halving 2, the number-key map 3, the turn map 1.
3. **Frequency font** (removed, ff683d5c, fork 53d926fb): the stock has no such setting; our main view draws the frequency in `P171_FONT_28B`, the only font of that size in the image, so there is nothing to choose without new font data. Row 406, `o_ffont`, `ST_R_FREQ_FONT`, its glue cases and test rows are gone; listed in `development/hidden-settings.md` §2 and on the rows check's INTERNAL list. `docs/settings-app.md` §1 row dropped.
4. **Checks**: running (pid 1651512, summary `$CLAUDE_JOB_DIR/tmp/dset3-run/summary.txt`). Flash cost: not known yet.
- Not done: the cursor is not moved when Apps shown changes while the SET app is open (the cursor stays on the SET app, its tile may move). Code and its docs went in one commit (ff683d5c), as the rows check reads both.
## Next (dead-settings-3)
1. Read the run's summary; state flash cost, warnings, panelsim and host counts. 2. The radio: install, read 551 and the use counts back.

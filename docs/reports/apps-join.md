# apps-join: RADIO joined to A-CALL, rows past 256, A-CALL's texts settable (report)

Brief `docs/briefs/apps-join.md`. Base main ff0ea9bc, fork f1060f2d. Branch `apps-join` in both. Code: main ad8eb704, fork eea147a2.

## Joins (merge of origin/fmapp: main c3649087, fork 4084ec16; 8 conflicts, every side kept)
- Main: `firmware/Makefile` (-Iacall and -Ifmapp; test_acall and test_fmapp), `settings.c` (A-CALL's rows, then Broadcast FM's three as group 13; both group names), `settings.h` (both enums; ST_GROUPS 12 to 13), `uiapps.h` (UA_V_ACALL and UA_V_FM, UA_K_*, UA_A_*), `uiapps.c` (both opens, `acall_key` and `fm_key`, both key lines), `test_uiapps.c` (both tiles' views).
- Fork: `pmr171_uiapps_glue.c` (both draws, actions, polls: A-CALL's poll, then RADIO's leave and refresh), `ui_configuration.h`: FM presets 9-10 at 814-815, `EEPROM_FIRST_UNUSED` 816.
- Followed: `test_fmapp` (814, 815, 816), `test_menuwalk` (13 groups, 0xD00D Broadcast FM, 816 unused). The web app takes groups from the link: no change.

## Rows past 256 (main ad8eb704, fork eea147a2)
- `settings.h:147`, `settings.c:774,779` (`st_rows` fills uint16_t); `uiapps.h:75` (`ua_state_t.row`), `uiapps.c:29` (`ua_menu_rows`), `:149` (`ua_set_rows`), `:160,318` (page indices), `:329`; glue `pmr171_uiapps_glue.c:1101` (`sp_idx`). Menuwalk, the menu glue's item ids (0x4000 + store id) and the web app were 16 bits already.
- ST_ROWS now 270; Broadcast FM's rows and A-CALL's slot rows from 3 to 8 sit past 255.

## A-CALL's rows
- Group 12: per slot "Slot n on" (678 + n, on/off) and "Slot n text" (686 + 16 n, text of 32), after DELAY. Not TX rows: what they send goes through every TX check. Glue: `Pmr171Acall_RowOn`, `_RowText`, `_RowSetText` (`pmr171_acall_glue.c`); the uiapps glue's `row_get`, `row_set`, `st_text_value`, `text_set` call them; a character the store can't hold shows "Letters, digits and signs only". Removed from `development/hidden-settings.md`.

## Tests
- New `test_acall_glue` (fork glue on the host, stubs `test/acallglue_stub`): a text set by SET_TEXT's path (item id, `mw_row_text`, the glue's row set) is what the run sends (fields filled); slot 8 off sends nothing, on by its row sends 32 characters as set; 33 characters and a non-ASCII text refused; a TX policy refusal still stops the send. 55 checks, 0 failed. Before: did not build (no row functions).
- `test_uiapps` `test_rows_past_256`: FM volume (row > 255) found, shown, stepped, saved by key 514; A-CALL slot 8 rows on the page. With `st_rows`'s 8-bit store put back: 18 failed; now 0 failed of 58,990.
- `test_menuwalk`: rows past 255 by id, SET_VALUE clamps, SET_TEXT 32 ok and 33 refused, slot on not a TX row: ok. `test_settings`: slot rows pinned by base id, 0 failed of 6,410,123. `test_fmapp`: ok.
- Not covered on the host: the uiapps glue's 4 call sites (the radio build compiles them).

## Checks (main fb1ecb55 = code ad8eb704 + this report, fork eea147a2; logs `$CLAUDE_JOB_DIR/tmp/aj-chain`)
- `firmware-pmr171`: rc 0, 36 warnings, layout ok, pins ok (57), eeprom and nor ok, bank 1 81,532 B free (floor 65,536 met). ELF `/home/user/Work/pmr171-open-source/build/flash/apps-join-eea147a2.elf`, 9,437,368 B, checked to exist. `firmware-pmr171-rx`: rc 0, 36 warnings, layout ok, pins ok (53), bank 1 147,524 B free.
- `node --test web/test/`: 265 of 265. `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0, no failure lines (test_txswitch and _fill passed; test_acall_glue 55, test_uiapps 58,990, test_settings 6,410,123 checks, 0 failed).
- panelsim: rc 1, failed, no scene ran (-8/112): its main build doesn't link A-CALL's glue, 8 undefined (`Pmr171Acall_Get`, `_Set`, `_Ui`, `_Poll`, `_Line` from acall's own commits, which never ran panelsim; `_RowOn`, `_RowText`, `_RowSetText` from this job). Not fixed: out of call budget.

## Next
1. panelsim: build `pmr171_acall_glue.c` and `acall/acall.c` into its main build (or stub the 8 in `tools/panelsim/main/stubs.c`), rerun, and say which scenes changed (Settings group list: 13 groups; A-CALL's page: 19 rows). 2. t9 entry on the A-CALL screen; web presets from the slot rows; the A-CALL panelsim scene.

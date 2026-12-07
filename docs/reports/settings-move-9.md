# settings-move-9 and settings-finish: report

Branch `settings-move-9` in both repositories (settings-move-9, settings-finish, settings-finish-2; 6-7 Dec 2026).

- settings-move-9 item 1, main e09d983d, fork 09265142: mw_row_text takes the row's own length (test_menuwalk failed with `n > 32u`); SET_TEXT in protocol.md; web text box and node test "a text row"; glue refusal messages in sectors 8-9.
- Plain-build warnings 40 to 38, fork 92d8bc7a: freedv_api.c tx_bits/rx_bits cleared after allocation (a real path freed them unset).
- FM tone, fork 92d8bc7a, main e7fb1f4d: `UiDriver_FmToneSquelchOn()` is on only with a tone to detect; panelsim's CTCSS check pins it. Not shown failing with the old line taken back.
- Time zone row 669 and meter row 670, main eb93ff71, fork fc852b64; test_settings `test_tz` failed without the negative wrap. Store ids from 671 are free.
- settext (settings-finish-2), main 4c7a89fa: the row was right, the check wrong. In the edit the row keeps the dark background as a number row does (`sp_row_draw` draws text and number edits alike; setedit's Region row the same); that background is 0x0841, not 0, so the "most 2500 lit pixels" line counted the whole row (6,240). Now a `none` box over the label part (x 0-219) for the amber `mv_rgb565(MV_AMB)`: the selected row's bar fills it, an edit has none there.
- Bank 1 (settings-finish-2), fork c6245b3e: ui_menu.c's CONFIG_BEEP_VOLUME and CONFIG_LCD_AUTO_OFF_MODE cases out (about 60 lines; no menu item or other reference left, the table owns beep and sleep). Free bytes after: not measured (see Next).

## Checks (main 4c7a89fa, fork c6245b3e)

- `tools/build-uhsdr.sh both`: firmware rc 0, 38 warnings; bootloader rc 0, 5.
- Still running at hand-back, pid 1737147 (`run.sh` in the job's tmp/settings-finish-2): `make -C firmware check test`, `node --test web/test/`, panelsim all scenes; summary in its run.log. Earlier on fc852b64: test_settings 223,452/0, test_menuwalk pass, test_uiapps 22,658/0, node 253/0, panelsim only settext failing.
- Bank 1 floor 71,024 B: was 70,508 B free; after c6245b3e not measured (the `both` build doesn't print it; `firmware-pmr171` does).

## Next

1. Read run.log of pid 1737147; then `tools/build-uhsdr.sh firmware-pmr171` for bank 1 and sectors 8-9.
2. If bank 1 is still short: more dead cases with no menu item or reference, listed by grep: CONFIG_MAX_RX_GAIN, CONFIG_FREQ_LIMIT_RELAX, CONFIG_AGC_TIME_CONSTANT, CONFIG_SAM_PLL_TAUR/TAUI, MENU_AGC_MODE, MENU_RF_GAIN_ADJ, MENU_WFALL_OFFSET, the MENU_DEBUG_NR_* group (check the link never sends those ids first).
3. The app's clock in local time from row 669, with a node test; group 7's rest and groups 8 onward.

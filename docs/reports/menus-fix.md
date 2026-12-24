# menus-fix report (21 Dec 2026)

Brief: the owner's menu design and menu bugs from the 21 Dec 2026 sitting. Branch `menus-fix`, from master 55747a5f. Code commit 70084161.

## Fixes and causes
1. Menus by the knob (`firmware/uikeys/uikeys.c`, `panel_key`). Cause: `panel_key` stepped the value on every knob turn (`k == UK_TURN || k == UK_LR`) and closed the panel on a MENU or knob press. Now: a turn moves between rows; a press of the knob or MENU enters the row (`uk_state_t.edit`, new act `UK_A_PANEL_EDIT`) and a turn steps its value; another press leaves it; a hold goes back a page: to the Modes list on the row it came from (a mode's page opened with ▶ there, `back`, `back_row`), else to the main screen. ▲ ▼ still move rows, ◀ ▶ still step the value, the panel's own key still closes it. The entered row shows its value as `< value >` (glue `panel_row`); the key line says knob row, press edit, hold back (or knob value, press done).
2. MENU (`uikeys.c` `map_main[UK_MENU]`). Cause: MENU short was `UK_A_NONE`, its hold the Apps grid. Now short opens the Apps grid (read as "the menu": the map's own comment calls the Apps grid the stock's menu), hold opens a key directory (`UK_P_KEYDIR`, table `uk_keydir`, 21 rows: each key's press and hold, from the manual's key table). The knob hold still opens the Apps grid.
3. Bandwidth (Spectrum, BW hold) panel vanished after a change. Cause: `pmr171_uikeys_glue.c` `spec_set` calls `UiDriver_SpectrumChangeLayoutParameters` for Span and Range, whose `UiSpectrum_Init` clears and redraws the spectrum window (`ui_spectrum.c` 1916-1960) under the panel; `panel_set` returned false, so only the one row was drawn again. Now `panel_set` returns true for Span and Range and the `UK_A_PANEL_SET` case draws the whole panel again (`list_drawn = -1`). The same case had a second fault: when `panel_set` returned true (DSP states, NB on) it called `draw_panel(-1)`, which with the panel already drawn redraws nothing, not even the changed row; it now draws the panel whole.
4. PA panel (`uikeys.c` `panels[UK_P_PA]`): 4 rows to 10. Added SWR trip (426), TX timer (437), PA temp limit (878), Antenna tuner (566), Auto tune at SWR (567), Tuner accepts SWR (568), each a `UK_SRC_SET` row on the Settings row's own config id (`uk_set_key`), so one stored value per setting; Settings keeps them too. The glue shows every `UK_SRC_SET` row in the Settings row's own words (`st_text`: "off", 1.5). Left out: Tuner search, Tuner time limit, Tuner readings, Tuner state, Clear tuner memory: `UK_ROWS_MAX` is 10 and a panel of 12 rows runs past the key line (`pop_y`: 224 - (18 + 12 x 16 + 4) < 18).
5. DSP hold never turned DSP back on. Cause: `pmr171_uikeys_glue.c` `case UK_A_NR_OFF` (was line 919-921) always set the DSP state to off. Now, if it is off it goes back to the state it turned off, else it saves the state and turns it off; the message says "DSP on" or "DSP off".

## Defaults chosen
- DSP hold with DSP never on since start-up: turns NR on (`DSP_SWITCH_NR`).
- The new PA rows' `def` (shown only before the panel first reads the Settings value, replaced at each open): the range's low end, TX timer 61 (off), Auto tune 14 (off). The Settings rows' real defaults were not found in the source in the time this job had.

## Tests (host only; no radio)
- Run on 70084161 with the test edits: test_uikeys 11952 checks, 0 failed; test_uikeys_rxonly 11952, 0 failed; test_settings 6433173, 0 failed; test_uimodes 511, 0 failed; test_uimodes_rxonly 511, 0 failed; test_acall_glue 163, 0 failed; test_menuwalk ok.
- Before the test edits, test_uikeys failed 162 checks: each asserted the old behaviour the owner changed (the knob stepping a value, MENU short closing a panel, PA with 4 rows, MENU short doing nothing, the old key line). Those checks were rewritten to the new behaviour, none dropped; added: the six PA rows and their config ids, one row per config id, entering and leaving a row, the knob moving rows, MENU held back to the Modes list, a new `test_keydir`.
- Firmware build (`tools/build-uhsdr.sh firmware-pmr171`): see Next.
- panelsim: not run (a merge check was running; brief: heavy runs wait).

## Docs
`docs/keys-plan.md` (a 21 Dec 2026 decisions section, MENU and DSP rows), `docs/manual/03-keys-and-screens.md` (MENU, DSP, the panels' keys, the Power and Spectrum rows, the Apps grid), `docs/manual/04-settings.md` (MENU press opens the Apps grid).

## Not done, for the owner or the next job
- The key directory's text for `.`, PTT, Power and CW mode will need updating once keys-fix lands (that job changes those keys).
- Not seen on a radio or in panelsim: the `< value >` mark, the key directory's look, the Spectrum panel redraw.

## Next
- Firmware build result and panelsim checks of the Power, Spectrum and DSP panels and the key directory.
- Firmware build not run: `tools/build-uhsdr.sh firmware-pmr171` waited on the build lock behind a merge check from about 01:50 UTC and was stopped by this job before hand-back (its last line: "waiting: a merge check is running (at most 25 min)"). Owed: that build, then panelsim of the Power, Spectrum and DSP panels and the key directory.

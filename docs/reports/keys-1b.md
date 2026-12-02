# keys-1b: report

Branch `keys-1b` in both repositories, from keys-1 (main 1c3fc72, fork 0d6c9736). Code: main 9aae16f, fork e5ebdff8. No ARM build (the coordinator's), no device calls.

## Items
1. CW keyer path, done. On the radio: press MODE twice for the Modes list, turn the knob to CW, press ▶: the CW keyer panel opens (speed, keyer, pitch, break-in) and the list closes. ◀ still moves the row, and ▶ on any other row still moves it, so no other key's press or hold changed. Also SET, row "CW keyer": press the knob or MENU. Web app: in the CW section's settings, "The radio's keyer settings" goes to Settings and searches "CW" (UHSDR's CW Mode Settings, the same values the panel binds). uikeys `uk_panel_open`, `modes_key`; glue `Pmr171UiKeys_OpenPanel`, `UA_A_CW_PANEL`. Tests: test_uikeys opens the panel from the Modes list (no UK_KEYS mark left; the panel loop opens it that way) and checks ◀ and ▶ elsewhere; test_uiapps checks the SET row.
2. Scan settings, done as SET rows, UHSDR menu items (the web app's Settings list reads those) and config ids:
   - 554 range (0 the band, default; 1 between two channels; 2 the channels list)
   - 555 and 556 the two channels (1 and 1000 by default)
   - 557 on a signal (0 wait until it drops, default; 1 stay a while; 2 stop), as `scan_resume`
   - 558 wait after a signal drops, 2 s; 559 time on a signal, 5 s
   - 560 priority channel, 0 off by default (the engine checks every 3 s, its default)
   - the stop level is the existing id 491 (S5), now also a SET row.
   EEPROM_FIRST_UNUSED is 561. `UA_ID_END == UK_ID_MODE_KEYS` (553) still holds; the assert `UK_ID_MODE_KEYS + 1 == EEPROM_FIRST_UNUSED` became `UK_ID_MODE_KEYS + 1 == UA_ID_SCAN_FIRST` and `UA_ID_SCAN_END == EEPROM_FIRST_UNUSED`, with each scan id asserted against its EEPROM_ id. The scan engine now takes on-a-signal, the wait and the time from them (chanui glue `scan_begin`). Range, the two channels and the priority channel are stored only (drawn with " *"). SET now has 21 rows and scrolls 12 at a time (uiapps glue).
3. Checks: see below.

## Checks
Finished by the coordinator (04:27-04:33Z): `make -C firmware check test` on 9aae16f + e5ebdff8 passes (no failures). panelsim first failed to link (9 undefined: the scan settings and `Pmr171ChanUi_KeyEvent`, the chanui glue isn't in its build); stubs added to `tools/panelsim/main/stubs.c`, then 23/23 scenes pass. No ARM build yet (the coordinator builds after the merge).

## Next
1. Coordinator: ARM build of fork e5ebdff8 (glue unbuilt here: `Pmr171UiKeys_OpenPanel`, SET scrolling, the menu cases, the config entries).
2. Scan engine: the range between two channels (`scan_start_memory` over 555-556), the channels list in VFO mode, and the priority channel (`scan_set_priority` from 560); then drop their " *".
3. panelsim: done (see Checks).
4. Device: SET's scrolling and the CW panel drawn over the home screen from SET.

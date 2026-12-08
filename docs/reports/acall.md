# acall: the A-CALL app (report)

Brief `docs/briefs/acall.md`. Base: main 17209222, fork 09f524e1. Branch `acall` in both. Final: main see git log, fork f1060f2d.

## Built
- `firmware/acall/acall.c` (c1f3c470): the run. `acl_start` :52 (slot, enable, empty, fields), `acl_sent` :75 (a TX refusal ends the run with its reason), `acl_poll` :87 (busy holds; DELAY in receive; fields filled again at each send), `acl_stop` :103, the screen's lines :116-136.
- `firmware/uiapps/uiapps.c` (17af5132): the tile opens `UA_V_ACALL`; `acall_key`: 1-8 send, knob changes the field, press moves it, any other key `UA_ACL_KEY`, hold MENU back.
- Fork `drivers/pmr171/pmr171_acall_glue.c` (9f105442, f1060f2d): the store (ids 675-813), the run's glue. Sends only through `Pmr171CwText_Send` (target 1 CW, 2 RTTY, 3 PSK31) after `Pmr171TxPolicy_Check`; a refusal shows `txr_text`. Ends: any key on the screen, PTT line, a TX refusal note during the run (TOT: "TX timer", else a trip, with its text), TX dropped under the send (`Pmr171CwText_TakeDrop`), mode or band change, leaving the screen. Empty {CALL}/{GRID} refused ("Set your callsign first"); {UTC} with no GPS time refused. {CALL}/{GRID} from SET's FT8 station (grid from GPS when it has none); {NR} a RAM serial from 1.
- Settings group 12 "A-CALL" (main 7ee8511b): mode 675 (TX row), COUNT 676, DELAY 677. Screen in `pmr171_uiapps_glue.c` (`acall_body`, `draw_acall`).

## The stock's values (`docs/reports/settings-trace-2.md` §2, the image)
- Four slots, an enable each, "INPUT" when empty (high). Ours: 8, slots 1-4 on by default.
- COUNT stored 1, 0-99 (id 492, high); dialog 1-1000. Ours 1-99, default 1.
- DELAY stored 3 s, 1-60 (id 493, high); dialog shows 5, 1-100. Ours 1-60, default 3.

## Tests (each failing with code taken out of a copy, firmware/test/test_acall.c)
- test_acall all passed; out: busy hold 6 fails, DELAY check 2, COUNT end 2, acl_stop 129, {CALL} check 1, {GRID} check 3, refusal end 6, fill at repeat 2.
- test_uiapps (test_acall_keys) 0 failed; test_settings, test_menuwalk updated for group 12 and ids to 813 (pins, not weakened): 0 failed; cwtext glue 322 and rx-only 1, 0 failed.
- `node --test web/test/`: 265 of 265.
- Builds on fork f1060f2d (firmware-pmr171 rc=0): firmware-pmr171 rc 0, 36 warnings, layout ok, pins ok, bank 1 84,708 B free (floor 65,536 met); firmware-pmr171-rx rc 0, 36 warnings, layout ok, pins ok, bank 1 151,356 B free. ELF `build/flash/acall-f1060f2d.elf` (main checkout).
- Not run (budget): panelsim (no A-CALL scene written), the full `make check test`.

## Not done
- Slot texts and enables as settings rows and SET_TEXT: the table holds 256 rows (8-bit indices), 254 used. Listed in `development/hidden-settings.md`. Until then no text can be set: the app can't send anything yet.
- t9 text entry on the screen; the web app's presets reading the same store; PSK31 checked only by the sender's own mode check.

## Next
1. Widen settings row indices to 16 bits (settings, uiapps, menuwalk, glue), then add the 8 text rows (686 + 16 n) and 8 enables (678-685).
2. t9 entry on the A-CALL screen; web presets from the slot rows; a panelsim scene; then the full checks.

# acall-2: A-CALL finished: panelsim, texts on the keypad, web presets on the slots (report)

Brief `docs/briefs/acall-2.md`. Base main 0fa587c6, fork eea147a2. Branch `acall-2` in both. Code: main aa111b07, fork 457e5ab1.

## Built
- panelsim (main ee60a3ef, aa111b07): `tools/panelsim/mainbuild.py` builds the real `pmr171_acall_glue.c`, `acall/acall.c`, `cwtext/cwtext.c` (`cwt_expand`) and `t9`. Stubs (`tools/panelsim/main/stubs.c:554`): the TEXT sender (takes every text, never busy, so a run reaches its DELAY), `Pmr171Gps_Grid`/`_UtcMs` (no grid, no GPS time), `pmr171_txr_count`/`_last` (no refusal). Scenes (`sim_main.c:940`, areas `:1291`): `acall` (idle), `acallrun` (CW, slot 1 a made-up text, COUNT 3, key 1, a second into its DELAY), `radiopre` (RADIO, a long 1 stores the station on preset 1 too). RADIO's screen has no preset list to show; `radiopre` shows its preset line changed.
- t9 entry (main aa111b07, fork 457e5ab1). Brief and code differ: no text entry on the radio used `firmware/t9` yet (SET's text rows pick characters with the knob; KEYS has its own multi-tap), so SET's text-edit keys are kept around t9: the right arrow on a slot row opens its text (`uiapps.c:486-502`); then 0-9 type, knob or up/down t9 NEXT, right ACCEPT, left DEL, MODE t9's mode, the dot key PHRASE, press or MENU sets (refused: stays), a hold leaves it as it was (`uiapps.h:87,123`). Glue `pmr171_acall_glue.c`: `edit_open` :181 (multi-tap first, the slot's text loaded), `edit_save` :195 (trailing spaces cut, CW and RTTY upper case, over 32 refused, else `Pmr171Acall_SetText`: the slot's row), `Pmr171Acall_Ui` :209 returns 1 while the entry is open (uiapps glue :2508 clears `acl_edit`), `t9_tick` in the poll :300, the entry's line :321 and a state line (mode, characters left). Leaving the screen closes it.
- Default chosen: the radio images link t9 with radio words only (`firmware/t9/t9_noen.c`, fork `Makefile:280`): the English list is 49,201 B (t9-text-2) and bank 1 had 81,532 B free (apps-join), so with it the 65,536 B floor would fail. Multi-tap and digits are whole; predictive offers the radio words.
- Web (main df3fbf07): the CW presets are A-CALL's eight slots (`web/cw.js:158` `readSlots`, `:173` `writeSlot`; ids 0x4000 + 686 + 16 n and 0x4000 + 678 + n), read when the link opens and again at each press (`web/app.js:754`); "Save to radio" sets a slot by SET_TEXT (`:765`). The four fixed presets are no longer shown (`Cw.PRESETS` kept for its test). Demo radio: group 0xD00A "A-CALL" with the 16 rows (`web/demo.js:55`). An empty slot reads "empty" (the zero text); whether the radio's SETTING sends "empty" or "" is not checked: both read as empty.

## Tests (the new ones did not build before: no entry codes, no slot functions)
- `test_acall_glue` 83 checks, 0 failed (`:97`: multi-tap "CQ D" set on slot 5's row and read by `RowText`, cancel, 33 refused with the entry kept, leaving closes). `test_uiapps` 59,011, 0 failed (`:642`). `node --test`: 266 of 266 (`cw.test.js:92`); `pages.test.js:31` and `settings.test.js:25` pin the demo's groups and item count: updated for the new group (63 to 80 items), not weakened.

## Checks
- Running (chain `$CLAUDE_JOB_DIR/tmp/ac2-chain`, started 22:59Z on main aa111b07, fork 457e5ab1).

## Next
- The checks' results here. Then: MODE and the dot key reaching the A-CALL screen on the radio (not checked on a device); the help bar while typing still shows A-CALL's keys.

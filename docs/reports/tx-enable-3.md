# tx-enable-3: the TX review's four findings

Brief `docs/briefs/tx-enable-3.md`, review `docs/reports/tx-review.md`. Fork `18b41166`, main `f388bdf5` (7 Dec 2026). No radio, no openocd.

1. The `.` carrier (findings 1 and 4). `carrier()` (`pmr171_uikeys_glue.c:573`) refuses while a tuner tune runs or waits for its relays (`Pmr171Tuner_Busy`, `pmr171_tuner_glue.c:378`) or an SWR sweep runs. `tx_watch()` (`:605`, called at `:724` each poll and `:737` for each key, before every other screen) ends it at any key (the key is taken as the stop), a PTT press (`Pmr171Ptt_Presses`; it clears `ts.ptt_req`, so the press doesn't key up after) or 30 s whatever the TX timer says. The logic is `uk_carrier_tick` (`firmware/uikeys/uikeys.c:650`), tested by `test_carrier` (`test_uikeys.c:758`): new with the function, so before the fix it didn't build.
2. `RadioManagement_Tune(true)` refused (finding 2): `ts.power_level = ts.power_temp` (`radio_management.c:593`) when the tune level isn't keep current. No host test fits (UHSDR code); checked by reading.
3. The panel's FT8 run (finding 3), `pmr171_ft8_glue.c`: `link_up` is 1 for the panel's run (`:304`); the panel's CQ stops after 5 calls (`:207`, a constant: a settings row needs a new EEPROM slot, left out to keep this small); any key stops a panel run (`Pmr171Ft8_PanelStop` `:215`, through `tx_watch`); when it ends, the FT8 screen shows why in place of its "Calling CQ" (`Pmr171Ft8_PanelEnded` `:223`, `pmr171_uimodes_glue.c:694`). The panel now says "Calling CQ: any key stops". `test_panel_ft8` (`test_send_glue.c:131`), run on the new glue with the two lines put back: 8 of its checks failed (stop 5, link lost, 0 calls); after: 67 checks, 0 failed.

## Checks (main f388bdf5, fork 18b41166; panelsim on 89beaa66)

- Build rc 0, 42 warnings (the base's 42: none new); flash guard 59 checks, 0 failed; layout ok; EEPROM check ok with its three negative tests. No line in the build or `make` logs names the legacy check, so it isn't confirmed here.
- `make -C firmware check test` rc 0, no suite with a failure (uikeys 12334 checks, send glue 67 and 7 RX).
- panelsim failed first (link: the new functions aren't built there); stubs added in `tools/panelsim/main/scene.c` (89beaa66), then 77/77 scenes pass, 0 new warnings.
- ELF: `build/flash/tx-enable-3-18b41166.elf` in the main checkout, 9378912 B.

## First key-up (owner)

Tune power and TX power at the lowest step. PTT key-up first. Then hold `.`: the carrier should end at any key, at a PTT press (with no key-up after it) and by itself after 30 s. On the FT8 screen, MENU calls CQ: it should key up in its slot and stop at any key or after 5 calls, showing why.

## Next

Merge `tx-enable-3` in both repositories, flash after the owner's OK. A settings row for the CQ limit if wanted (needs an EEPROM slot).

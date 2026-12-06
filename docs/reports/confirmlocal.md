# confirmlocal

## confirmlocal-1 (5 Dec 2026)

- `fu_local_only` while an update question is up (main 6b3a445b, fork 52791fca): a link's KEY answers ERROR 7; its held key, turns and queued presses are dropped; the radio's own keys as before.
- SWD key word at `0x38000020` (SRAM4; `0x4B59` top half, kind bits 8-15, code 0-7) and the row `key --write --key N [--long]` in `tools/swd/run.py` (c8bbb625, 2f08c44b).

## confirmlocal-2 (6 Dec 2026, brief `docs/briefs/confirmlocal-2.md`)

- The notice (main 2c352b99, fork 66ee5ed5): `fu_notice` and `fu_notice_poll` in `firmware/fwupdate` (`FU_NOTICE_MS` 5000). A link's FW_UPDATE (`Pmr171Update_Notice`) and UPDATE_BEGIN (`Pmr171Update_SerialBegin`) put up a notice page: "Firmware update", "The <holder> asks to", what happens next, "Any key on the radio cancels.", an "Any key: cancel" box, "Goes ahead in N s". After 5 s it goes ahead as Yes did (`fu_finish`: the ROM restart, or the floor check and the writer). Any key on the radio, ▶ included, cancels: serial answers UPDATE_STATE IDLE (today's No); ROM sends nothing, as today. TX, a send waiting and the battery are checked at the request and again at the end (refused then: UPDATE_STATE REFUSED on serial); the model check (`su_begin_why`) as before. A link's keys stay refused while it is up (`fu_local_only`). SET's own row keeps the ▶ question.
- The setting is not in: the budget went to the notice and its checks, and I did not look for a spare bit in the settings store. Both paths stay in the glue (`Pmr171Update_Request` the question, `Pmr171Update_Notice` the notice), so the setting is a pick between them in the FW_UPDATE and UPDATE_BEGIN cases.
- The app's words (main 40663d26): `dfu-ui.js` restart step and the serial confirm step, `dfu-flow.js` waiting text, `serial-update.js` refusal text; tests `dfu.test.js` and `serial-update.test.js` updated. Default chosen: the "didn't restart" timer 35 s to 15 s (5 s notice, 1 s last screen, the restart).
- Host tests on 2c352b99: test_fwupdate ok (18 new checks: goes after 5 s and only once, any key cancels, link keys refused while up, TX, send and battery at the request and at the end, the tick's wrap, the question unchanged; they failed to build before, with no `fu_notice`), test_serupd PASS, test_uikeys 12302 / 0 failed, test_keys ok, test_oproto 0 failed. `node --test web/test/` on 40663d26: 235 of 235, rc 0. `pytest tools/swd -k "key or rom_dfu"` on c6bfd90a: 20 passed.
- Scenes: fulink and sulink now show the notice (compared with their ref scenes), fulinkout and sulinkout check it went ahead once, new fulinkkey and sulinkkey check a MENU press cancels it and nothing goes 6 s later. panelsim on 2c352b99 failed at the main build's link: `Pmr171Update_Up` undefined (confirmlocal-1's glue, no sim stub), so the fork's glue was not compiled there either. Stub added (c6bfd90a); its rerun was still going at hand-back (pid 296520, unit `capped-296521-623241`, log `$CLAUDE_JOB_DIR/tmp/cl-2/panelsim2.log`, over 13 min under load 8): no result yet.
- Not run (budget): `tools/build-uhsdr.sh firmware-pmr171` and `tools/check-pmr171-layout.sh`; fork 52791fca and 66ee5ed5 are not compile-checked for the target.
- Nothing under the store, the writer, `fwwriter.c`, sectors 0 and 10-15, option bytes or EEPROM touched; no device used.

## Next

1. Build fork 66ee5ed5 through `tools/build-uhsdr.sh firmware-pmr171` (warnings 37, bool order 0, flash guard), then `tools/check-pmr171-layout.sh` on its ELF.
2. Read that log (or rerun `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh` on c6bfd90a or later): rc 0 and every scene passing, fulinkkey and sulinkkey included.
3. The setting "Confirm updates on the radio" (default off): find a spare bit in the settings store; if one exists, pick `Pmr171Update_Request` or `_Notice` by it in the two link cases.

# settings-table-review-1: report

Reviewed main `e0be3610..22c126f9` (bb3fc78c skipped) and the fork `522b489a..0e64c66c`, from the diffs, on 6 Dec 2026. No build, no device. Budget 30 calls, all used: the link's ERROR 7 condition and the old Region redraw were not traced.

## Findings

1. `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c:258`: the TX-row refusal checks only `ts.txrx_mode == TRX_MODE_TX`. `docs/settings-app.md` §2 says "while TX is on or asked for". Between a PTT press (`ts.ptt_req`) and the switch to TX, a TX lock, TX range, Region or SWR trip change still goes through, so it can land after the key-up check has run. Severity: fix before the merge (one line). Fix: refuse when `ts.txrx_mode == TRX_MODE_TX || ts.ptt_req`, the test the autosave already uses for `may` (`ui_driver.c:2928`), plus whatever else the link's ERROR 7 tests.
2. `firmware/uiapps/uiapps.c:217-221` (`edit_key`): a hold clears `s->edit` before the undo is set. Settings stays open while transmitting (§2), so if you change a TX row, key up and hold, the undo is refused with "Not while transmitting", the edit is closed and `s->undo` is gone. The changed value stays (wide open, say), and the page no longer shows an edit. Severity: fix soon. Fix: clear `s->edit` only when `apply` succeeds, so the hold can be tried again after TX. Add a `test_uiapps` check with `refuse_row` set during the undo.
3. `firmware/test/test_settings.c:180-183` (`test_fork`): only 9 of the 21 store ids are checked against `ui_configuration.h`, and only the four TX rows' ranges against the descriptor. 549-552, 554-561 and their ranges are not checked, and nothing pins the old rows' `mul`, `rev` and `zero`. I compared them all by hand and they match, but a later edit to one of them would pass the tests. Severity: minor. Fix: a loop over every row with a store id, checking the define and the descriptor's lo and hi.
4. Glue `row_set` refusal (`:258`): no test covers it. `test_uiapps` uses a fake `refuse_row` and never reaches the glue. Severity: minor (it is new and makes the code stricter). Fix: once finding 1 is fixed, a fork-side test or the panelsim scene with `txrx_mode` set.
5. `pmr171_uiapps_glue.c:~1158` (`UA_A_VALUE`): only the edited row is redrawn. Switching TX range to regional with no region set leaves the Region row showing "not set" instead of "no region: TX refused" until the next full draw. It may be pre-existing: the old SET page redrew the same way (not traced). Severity: minor. Fix: on the Transmit page, also redraw the Region row when TX range changes.
6. `docs/settings-app.md` §2 (Saving) asked job 1 to count the words one save writes, using the store's host harness. `docs/reports/settings-table.md` has no such count. Severity: minor (docs). Fix: count it in the next job, or drop the line from the design.

## Checked, no finding

- The 22 old rows: the store ids (all 21 define values read from `ui_configuration.h`), lo and hi, the choices and their order, `mul`, reverse, the zero text, stored-only, and every `row_get` and `row_set` case are as at `e0be3610` and `522b489a`. `ua_menu_rows` and the UHSDR menu items now use `ST_R_*` names, and nothing still uses the old `UA_R_` order. Only some labels and help texts changed ("Resume after", "Firmware update").
- TX lock 0-1, TX range 0-2, Region 0-5 and the SWR trip 2-10: same setters (`Pmr171TxPolicy_SetTxRange` and `_SetRegion` with their refusals; `ts.vswr_protection_threshold`, which txprotect reads at `pmr171_txprotect_glue.c:108`). The descriptor defaults are unchanged. Each value is clamped in `apply` and again in `row_set`, so typed digits and the up and down keys stay in range.
- Saving: the setters write RAM only. `UiDriver_AutoSave` writes 10 s after the last change, in receive only and never with `ptt_req` set, so nothing writes flash while transmitting. An edit paused for 10 s saves its value at that point, and an undo after it saves again (acceptable).
- Sectors 8-9: `st_table` and `st_groups` are read only by the glue's draw and key paths and by `ui_menu.c` (`Pmr171UiApps_RowGet` and `RowSet` have no other caller), all from the main loop. The job's report says the layout check (rule 5) passed on both builds.
- Keys: in an edit, every key goes to `edit_key`. A key that does nothing gets the "nothing" message and is consumed. Only `UA_V_LINKED` returns `UA_A_PASS`, so no key reaches the main view.
- Tests: the edit, keep, undo, left-arrow, typing, refusal and wrap checks would fail if that behaviour broke.

## Verdict

Merge after fixes: finding 1 before the merge; findings 2-6 can follow in the next job.

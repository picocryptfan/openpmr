# settings-move-4-review

Review of `settings-move-4`, main `e63f5673..44576384`, fork `9231cba7..47b1e18a`, read from the diffs. No build, no device. 06 Dec 2026.

## Findings

1. Fix soon. `firmware/settings/settings.c:16`: `o_rxmodel` writes "6: PMR-171" into the table's choices. The fork already holds that name in its model table, keyed by model id (`Pmr171_ModelName`, `pmr171_rfpath_glue.h:27-33`, used by the start-up view and boot screen). When the TBR-119 or Q900 id is added to that table, the page won't name it, and the two copies can drift apart. The radio's behaviour is not hard-coded: the default comes from `PMR171_RFPATH_MODEL_DEFAULT` for each board. Fix: list only "0" to "7" and "not set", and have the glue's row text add `Pmr171_ModelName(v)` when it isn't NULL.
2. Minor. `pmr171_menu_glue.c:48`: `tx_ids` still lists `CONFIG_PMR171_RFPATH_MODEL`, which is in no menu now, and `test_menuwalk.c:42` pins it. Nothing breaks, because the row's `ST_F_TX` makes `row_set` refuse it during TX (`pmr171_uiapps_glue.c:315-320`), and test_settings `test_tx` pins that flag. Fix: drop the id from `tx_ids` and from the pin.
3. Minor. `test_menuwalk.c:209,226`: `item[]` is now `{ NULL, NULL }, /*ITEMS*/`, and the loop stops at the first NULL. An item added later at the marker lands after the sentinel and is never checked, and the test still passes. Fix: `if (!item[i][0]) continue;` in place of the stop condition.
4. Minor. `pmr171_afx.c:121,123` (`pmr171_afx.h:47`): `pmr171_edge_min` and `pmr171_edge_def` had only the removed case as their user. Only `pmr171_edge_max` is still read (`pmr171_afx.c:140`). Fix: remove the two arrays (16 B).
5. Minor, tests. I didn't run the new panelsim checks, but reading them, each fails if its side effect is dropped: the edge count is 2 per edge row and 0 for every other row (`sim_main.c:258`), the flag is checked set and cleared alone (262-267), and 8 must store 0xFF (268-269). Two things go unchecked. One is `Pmr171Afx_SetEdges`'s CW argument: a swap of SSB and CW passes. The other is which variable band pull writes, because get and set share it. Fix: count CW and SSB calls apart in the stub, with the loop run once in CW, and read `pmr171_band_pull` directly.
6. Merge with `settings-move-3` (trial `git merge-tree`). The fork merges clean. Main has one conflict, `firmware/test/test_settings.c:95-96`: `test_tx`'s TX list, where settings-move-3 drops `ST_R_VOX` and this branch adds `ST_R_RX_MODEL` on the same line. Resolve by keeping both changes. `test_transmit`'s `tx == 9` counts only group 2 (`test_settings.c:340`), so the model row doesn't change it. Master merges clean in both repositories.
7. Room, estimated, not built. On master, main changes only docs, and the fork changes only the release name, at the same length (0 B). settings-move-3 changes table values at the same size, so sectors 8-9 are unchanged (`ST_BANK2` places only the table's data there). Its NR step branch in `st_step` and its glue edits are code in bank 1, an estimated under 200 B of its 68,180 B free.
8. Docs out of date, minor: `docs/settings-map.md:51-52,63` still names the UHSDR items RX/CW Edge Low/High and BAND-PULL, and `docs/settings-app.md:41-42` still has the model as "to check".

Checked and found right:
- Ranges match `pmr171_edge_*` and the store entries (0-1000, 1000-5000, 0-1500, 200-2000), and the step is 50 (`PMR171_EDGE_STEP`).
- Store ids are 656-659, 505 and 434, and the OOB row has the same `FLAGS2_FREQ_MEM_LIMIT_RELAX` bit.
- Edges call the same `Pmr171Afx_SetEdges(filter mode == CW)`. It redesigns only the receive FIR, double-buffered, and returns unless the path is Custom, so a write during TX touches nothing that UHSDR's menu and the link didn't already allow.
- The model write is now refused during TX, which is stricter than UHSDR's menu and the same as the link's `tx_ids`.
- Nothing else calls the removed cases. In the fork, only their enum entries and `tx_ids` remain. Neither the mode panel, CAT nor the oproto glue refers to them, and neither do the CLI in `pmr171/` or panelsim. The V1 aliases in `web/settings.js` match the old labels in lower case and map to `0x4000 + key`.

## Verdict

Merge. Nothing blocks. Resolve the one test conflict when `settings-move-3` comes in. Findings 1-5 go to the next settings job, and finding 8 to a docs job.

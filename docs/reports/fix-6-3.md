# fix-6-3: Aram's follow-ups on #6, and the release notes

Brief: `~/.local/state/openpmr/briefs/fix-6-3.md`. Base 34ab0ae2. Follow-ups from Aram's review 6386438368 (of 4de4306b); fix-6-2's finding 7.

## Commits
- a022c78a: follow-ups 1 and 4 (code and comment).
- fcfa1b28: CHANGELOG "Not released yet" section, `docs/install.md` key note (follow-up 3, fix-6-1's point 4).

## Follow-ups
1. Torn word at the log's end that reads all ones: fixed. `append` in `firmware/chanstore/chs2.c` tries once more past a failed write, behind a `T_GAP` word, so the save is not dropped; a second failure returns the first error and the next save marks the gap, as before. Test `t_torn_blank` in `test_chs2 fix62` (one such word: the 12-setting save lands, `chs2_lost == 0`; two: that save fails, the next lands). Failed before the fix: 4 checks (fix62 20149 checks, 4 failed on the base code).
2. Faults outside the store no longer close it: confirmed, not changed. `pmr171_fault.c:175-179` still counts every boot fault in `count_get`, but only `store_get` (faults with the store's mark, thread mode) closes the store (`pmr171_chan_glue.c:150`), and nothing else acts on the general count. A record that crashes other code would restart the radio again and again with Reset store out of reach. Whether to close the store again after three boot faults of any kind is for the coordinator and the owner: it brings back store-v2-fix's false closes.
3. Cleared keys stay readable: said in `docs/install.md` (after the going-back paragraph) and in the CHANGELOG. `docs/settings-app.md` row 10 (Crypt) only points to the Keys app and is not changed.
4. Autosave can run a whole copy in use: the comment over `UiDriver_AutoSave` in `ui_driver.c` now says `Pmr171Flash_FreeSlots()` is 0 only while the store takes no saves (`Pmr171Store_SetRoom`, `pmr171_chan_glue.c:394`), so a save that fills the log copies in RX use; the time is flash-design.md's 1-4 s estimate, not measured.
5. "STORE NOT MOVED" and "STORE READ ONLY, TX OFF" leave TX off with no way out on the radio: confirmed, not changed. `Pmr171Chan_ResetStore` (`pmr171_chan_glue.c:171`) refuses unless `cs_closed`, which only the three store faults and "STORE DAMAGED" set (`:121-125`, `:150-152`); the notes at `:129` and `:139` leave it false. Opening Reset store to a read-only store would erase another build's store: the owner's call.
6. `settings-read` still reads 10-11: confirmed, not changed. `tools/swd/run.py:3327` (the row's comment) and `:3486` ("valid, live sector") read sectors 10-11 only. After the move those hold the settings as at the first store-v3 boot. A fix (read 12-13, or print that 10-11 is the old copy) needs `tools/swd/test_run.py` cases; not in this job's budget.

## Release notes (fix-6-1's point 4)
CHANGELOG "Not released yet": the store move, going back to stock (12-13 kept, the stock import runs only while 12-13 hold no store of ours: `chs2_import_ok`, `chs2.c:386`), going back to an older OpenPMR build and updating again (from `docs/install.md`), "STORE DAMAGED, TX OFF" with Reset store (row in SET while closed, RIGHT confirms; `pmr171_uiapps_glue.c:2554-2558`), "SAVE LOST: OLDER VALUE USED", the copy pause, cleared keys.

## Tests on fcfa1b28
test_chs2 `fix62` 20149 checks 0 failed, `damaged` 1090 checks 0 failed; test_chan_glue 12/12; test_flash_store 49/49; test_chanstore 0 failed; test_fault 8/8; test_save_result.sh ok. Full test_chs2 and the firmware build: with the merge check (not run here; a merge check was running).

## Docs made out of date
`docs/flash-design.md` doesn't describe the retry past a failed write (nor `T_GAP`, as fix-6-2 said).

## Next
Done: follow-ups 1, 3, 4 and the release notes; 2, 5, 6 answered. Left: decisions on 2 and 5 (coordinator, owner), a `settings-read` fix for 6, the full test_chs2 (do the cut sweeps still give 0 bad with the retry) and the build in the merge check.

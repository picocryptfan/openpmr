# store-asks: three store changes on top of #6

Opus high, 17 Dec 2026 UTC. Branch `store-asks` from `origin/fix-store-v3` (f7b8902c, #6). Code and tests: de7dfd6f. No radio, no firmware build (the coordinator queues it).

## Items (all in de7dfd6f)
1. **SAVE LOST names the setting.** `chs2_lost_set` (`firmware/chanstore/chs2.c`): with exactly one lost entry, the setting id when the entry's first word reads as a one-pair settings entry (tag, type 4, one pair, id under 1024); -1 when the word is unreadable, the entry holds several pairs or is not a setting, or more than one entry was lost. The glue (`pmr171_chan_glue.c`, `lost_note`) adds the Settings row's label (`st_find`, under `ST_LABEL_W`) as a second line: "SAVE LOST: OLDER VALUE USED" / label. With no row or no label, the note is as before. Still once, TX on. Caveat: the entry failed its check, so its id is the word as read; a bad bit in the id itself names another setting. `SetPutN` batches (several pairs) are never named.
2. **Start-up crash guard of any cause.** `Pmr171Fault_Count` (new, `pmr171_fault.c`): every fault through the fault path before the boot is done, thread or interrupt. `Pmr171Chan_Init` closes the store at 3 ("STORE CLOSED, TX OFF", Reset store offered), as well as at 3 store faults. `Pmr171Fault_StoreClear` (Reset store) now zeroes it too.
   How a normal start clears it: `Pmr171Fault_BootDone` (the boot got through) sets it to 0 while it is under 3, and a fault after the boot is done also leaves 0 under 3 (`Pmr171Fault_Reset`). So one crash then a good start never adds up. At 3 or more it stays through restarts (the store stays closed) until Reset store or a power-off (the DTCM words lose their magic). Not counted: a watchdog reset from a hang outside the store's code (only a hang with the store's mark counts, as before).
3. **Reset store for another build's store.** `cs_other` in the glue: set for "STORE READ ONLY, TX OFF" (read only, no CHS2 copy in use) and "STORE NOT MOVED, TX OFF: RESTART". `Pmr171Chan_ResetOffer` (new): 0 none, 1 closed, 2 another build's store; the Settings glue puts it in `store_closed`, so System shows the row for 1 or 2. `Pmr171Chan_ResetStore` accepts both; erases 12 and 13 (never 0, 14, 15 or the EEPROM); refused in TX as before. The confirm for 2 (`ua_rs_other`, `uiapps.c`): "Erases the store the other build / wrote: its channels, settings, keys. / To keep it, install that build." (fix-123-2, 2637c8a7) "CH STORE READ ONLY" (TX on) gets no row, as the brief named only the two TX-off notes.

## Tests
Run on de7dfd6f (only the binaries the change touches; no full suite): test_fault 10/10, test_chan_glue 17/17, test_chs2 fix62 23,407 checks 0 failed, test_uiapps 68,380 checks 0 failed.
Before the change (base code files from f7b8902c with the new tests; new names mapped to stand-ins so they build): test_fault FAILED (`t_count_any`), test_chan_glue 13/17 (failed: any faults close, lost save named, Reset store not moved, Reset store read only; `case_lost_no_row` passes on both, it guards the old note), test_chs2 fix62 3 failed (`t_lost_name`), test_uiapps 1 failed (`test_rs_other`).
Changed test: `case_boot_faults` now checks 2 faults leave the store open (it checked 3, the old rule); `case_any_faults` checks 3 close it. test_fault's last line said "8/8" for 9 tests; now "10/10".
Not host tested: the uiapps glue picking `ua_rs_other` (`rs_page_draw`). panelsim's stub gained `Pmr171Chan_ResetOffer` (returns 1 or 0); panelsim not run.

## Build changes
`firmware/Makefile`: test_chan_glue links `settings/settings.c` (`-Isettings`). The firmware already builds settings.c beside the chan glue (both under `PMR171_BOARD`). No dependencies added.

## Docs made out of date
`CHANGELOG.md` "Not released yet": line 10 says the screen can't name the setting; line 9 says Reset store only while the store is closed; nothing on the any-cause crash guard. `docs/reports/fix-6-3.md` follow-ups 2 and 5 are now decided. Not changed here (a shared file; the coordinator's call).

## Radio rows (receive only, for the testing list)
1. Crash guard: halted after reset, write the DTCM count (0x2001FF00 magic 0x464C5431, +4 = 3, +8 = ~3) with openocd, resume. Expect "STORE CLOSED, TX OFF", Settings > System shows Reset store; a restart keeps it closed; Reset store opens it after its restart.
2. Count clears: the same with 1 instead of 3. Expect the store opens and, read after 15 s, the count word is 0.
3. Read-only store: an SWD image of sectors 12-13 with store-v2's 0x82 header and no CHS2 copy (as `case_readonly_no_copy`), stock backup at hand. Expect "STORE READ ONLY, TX OFF", the Reset store row, the confirm's "Erases the store the other build wrote" lines, then the migration from 10-11 after yes.
4. SAVE LOST name: needs a mid-log settings entry with a flipped bit, so 12-13 rewritten by SWD (read, change, erase, write). Expect the note's second line names that row. Recoverable by Reset store.
"STORE NOT MOVED" needs a program fault during the move; no radio row known for it.

## Carry-up after #6 (carry-f, 22 Dec 2026)
- Merged #6's carried head 5a1ca820 (base 3155ab50 and the chain's conflicting heads inside it), as a merge commit; after it no chain member conflicts with this head.
- One conflict, firmware/test/test_fault.c: keeps `t_count_any` and the chain's `t_stall`, `t_stall_mark_in_loop`, `t_wdg_keyed`, `t_keyed_until_run`; the count is 14/14.
- TX (carry-triage-2 disagreement 4): the merge carries the chain's CW TX check and #238's stall guard (`Pmr171Stall_Tick`); the txpolicy files are as on #6's head, and pmr171_fault.c differs from it only by this branch's own five lines.
- Tests on the merge: test_fault 14/14, test_chanstore 0 failed, test_chan_glue 21/21, test_oproto 0 failed. Firmware build queued (coordinator's build queue).

## Next
Done: items 1-3, tests, draft pull request. Left: the firmware build (coordinator), the CHANGELOG lines above, the radio rows.

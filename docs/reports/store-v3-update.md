# store-v3-update: PR #6 brought up to master (17 Dec 2026 06:39 UTC)

Brief: store-v3-update (17 Dec 2026). Worktree fix-store-v3, base df2193be, master 244994ff.

## Done
1. Merge 70d2b648: `git merge --no-rerere-autoupdate origin/master`. 3 conflicts, one hunk each, as store-assess §2 said; no recorded resolution existed (rerere recorded fresh preimages). Both sides kept in each:
   - `firmware/Makefile` `test:`: master's line (with `test_pwrtab`) plus `build/test_chs2` at the end.
   - `tools/panelsim/main/stubs.c`: #6's side (Tick returns a scene's note, store stubs) plus master's `Pmr171TxProtect_DriveOn` stub.
   - `tools/swd/test_run.py`: #6's 14 store-run tests, then master's 6 probe tests; no test name repeats (checked by script), file parses.
2. test_chs2 is slow, not hung. On df2193be: 91439 checks, 0 failed; real 622 s, user 481 s, sys 2 s, load average 16-17 on 8 CPUs. It printed its section lines all along when run under `stdbuf -oL`; the assess job saw an empty file because stdout to a file is block-buffered until exit. Why slow: each cut sweep (`t_migrate_cuts`, `t_copy_cuts` and the layout 2 and 3 migrations, 3,700-3,800 steps each) cuts power at flash op k, then restores the sectors, boots, migrates and boots again, so a sweep runs about k ops for each k: the work grows with the square of the steps. The Makefile allows 900 s. Aram's agent reported 172 s on df2193be (via the coordinator, 06:19 UTC); not checked here.
   - On 70d2b648 the test binary is byte-identical to df2193be's (`cmp`): the merge changes no store source and not the test. Its run: not done at hand-back
3. Images on 70d2b648 through `tools/build-uhsdr.sh`:
   - `firmware-pmr171`: rc 0, layout ok, bank 1 813,776 B used, 103,728 B free: 38,192 B above the 64 KB (65,536 B) floor.
   - `firmware-pmr171-rx`: rc-rx not done; not done at hand-back
4. `pytest tools/swd`: not done at hand-back
   `node --test web/test/` and panelsim: not run. The coordinator asked (06:40 UTC) that no new heavy run start while a merge check runs; the chain that would have started them was stopped before it got there.

## Not changed
No code beyond the merge. Radio rows stay as they are: the store writes on the radio need the owner's OK. No sector 0, 14, 15 or EEPROM path touched.

## Round fix-6-1 (17 Dec 2026 08:50 UTC): Aram's review of 4de4306b
1. A failed settings save showed as finished: `UiConfiguration_SaveEepromValues` set `retval = HAL_OK` under `PMR171_BOARD` after taking `Pmr171Flash_SaveEnd()`'s error. Removed, so the PMR-171 keeps the save's result (34c6a0d3). Test: `firmware/test/test_save_result.sh` (in `make test`), a source check: no `retval = HAL_OK` after the SaveEnd call. Passes here, fails on 4de4306b's file. No host test builds `ui_configuration.c`, hence a source check. Not checked on a radio: an earlier write that returns an error on a good radio would now show every save as failed.
2. A good header over a damaged base was taken as a cut copy. `header_kind` now returns `H_DAMAGED` there. In `chs2_open`, a damaged copy newer than every good copy of ours (or with none) sets `damaged` and `readonly` and uses no copy: nothing is migrated, written or erased. A damaged copy older than a good copy is treated as before (an erase cut part way, or a fault in an old copy). The glue closes the store ("STORE DAMAGED, TX OFF"): no settings load, so the config store is ERROR and TX is refused, and Reset store (with its confirm) is the only way on (34c6a0d3). Test: `test_chs2 damaged` (t_damaged, also in the full run), 1089 checks, 0 failed; it doesn't build on 4de4306b (no `chs2_damaged`). `test_chan_glue` 11/11.
3. `restore-store --from` and `flash-boot-test --from` now refuse a file from another radio. What names the unit: the STM32H743's 96-bit unique ID at 0x1FF1E800 (RM0433), read in the guard session. `save-store` writes FILE.unit beside the file: the first 16 hex of the ID's SHA-256, never the ID itself. A mismatch or a missing FILE.unit is refused before any write; only `--allow-other-radio` writes it anyway (08fd9841). Not used: a hash of sectors 14-15, since sector 14 can change. Files saved before this have no FILE.unit and need the flag. Tests: 7 new in `tools/swd/test_run.py`; `-k "store or save or from or guard or other_radio"` 119 passed on 08fd9841's tree. The same tests on 4de4306b's `tools/swd` gave a collection error, so their failure there is shown by reading, not by a run. The stand-in's chip ID is made up. The real ID address is not yet read on a radio.
4. The web app's settings-store line now warns that going back to an older build and updating again changes settings (08fd9841; `web/test/serial-update.test.js` 18 pass, the new test fails on 4de4306b's words by reading). `docs/install.md`: settings, key slots and channels in 12-13, 10-11 only for older builds, and the warning (ab8343ad). Owed: the release notes (`docs/flash-design.md` step 4).
Not done: the follow-ups in the review, panelsim. The firmware build was started on fc959d2b at hand-back (log `~/.cache/openpmr-jobs/fix-6-1/build-fc959d2b.log`); its result is not known here.

## Round 2 (22 Dec 2026): origin/batch-1 merged in
Merge f00d4f9c: origin/batch-1 (9ed1161f, master plus batch 1) into fix-store-v3 (6b8db205), 669 commits, 11 files in conflict. Master is 17 commits past batch-1; those are not in (the brief named batch-1), and none of them changes `ui_configuration.h`, `firmware/chanstore` or the store glue. The local branch fix-store-v3 was already at 6b8db205 with no commits of its own, so `tools/wt-new.sh` refused it; the worktree was added on it with that script's other steps (identity, submodules, ELFs).

Conflicts, each with both sides read:
1. `CHANGELOG.md`: both. Batch 1's loose power meter line, then this branch's "Settings, key slots and channels", then batch 1's sections.
2. `docs/protocol.md` §7: batch 1's text (TUNER_MEM, 0xA7/0xAF) plus this branch's sentence on cap bit 30 (CHS2). Bit 30 is used nowhere on batch-1.
3. `firmware/Makefile`: batch 1's test list plus `build/test_chs2`; `test_chanstore` at batch 1's 300 s, `test_chs2` at 900 s.
4. `firmware/test/test_fault.c`: both sides' tests (store faults, IRQ hang, hang after hold; stall guard, mark in loop, keyed watchdog, keyed until run): 13 in main, the count line 13/13 (this branch's said 8/8 for 9 calls).
5. `tools/panelsim/check.py`, 6. `tools/panelsim/main/sim_main.c`: batch 1's scene lists plus this branch's 13 Reset store scenes (`rs*`).
7. `tools/panelsim/main/stubs.c`: batch 1's TX protection stubs (SwrResult's new arguments, LevelHeld, HoldStart, SwrLast) with this branch's Tick (the note scenes' text) and store stubs.
8. `tools/swd/run.py`: the rows that need `--elf` hold both `store-fault` and `relay-start`.
9. `pmr171_fault.c`: batch 1's stall guard (`stall_mark`, `Pmr171Stall_Tick`) kept; `Pmr171Fault_BootFaults` left out, as this branch removed it for `Pmr171Fault_StoreFaults` (no caller on either side but the tests this branch changed). The store mark uses `FAULT_WORDS[4-6]`, the stall record `HB_WORDS`: no shared word.
10. `pmr171_txpolicy_glue.c`: batch 1's fix-130-2 (the CW loop gone, the dial checked) returning this branch's `store_why(r)`.
11. `ui_configuration.c`: both lines, batch 1's `Pmr171ModeKey_Now()` first (the side noted), then this branch's `Pmr171Flash_SaveBegin()`.
Auto-merged but checked: `ST_KEY_NONE + 50` (Reset store) and `+ 61` (Clear tuner memory) don't clash; `TXR_STORE` stays 17 on the wire, batch 1's tuner reasons 62 and 63 (txrefuse's static asserts and test pass).

Settings and channels since 17 Dec: batch 1 adds ids 879, 964-987, 988, 991 and 992-994 (`EEPROM_FIRST_UNUSED` 964 to 995), keeps 673 for the one watt protection and drops 672 and 674. CHS2 keeps ids 0-1023 (`CHS2_SETTINGS`); `chs2_migrate` copies every id under 1024 the old page holds, and `t_migrate` fills all 1024 and checks each, so every new id moves in. No channel field changed on batch-1 (`firmware/chanstore`, `chansets` and the channel glue are as at the merge base, 9e77e073). Nothing in the build pins `EEPROM_FIRST_UNUSED <= CHS2_SETTINGS`: a `_Static_assert` beside the glue would; not added here (for a review).

Tests on f00d4f9c: test_chs2 112677 checks, 0 failed; test_chanstore ok; test_settings 6433489 checks, 0 failed; test_memmap ok; test_chansets 1294, 0 failed; test_chanui 0 failed; test_flash_store 50/50; test_fault 13/13; test_chan_glue 12/12; test_txp_glue, test_txrefuse, test_txpolicy, test_oproto, test_setstate_glue, test_norflash pass; test_uiapps 67884, 0 failed. `node --test` on oproto and serial-update: 40 pass, 0 fail. `pmr171/tests/test_fwupdate_cli.py`: 33 passed. `tools/swd/test_run.py`: cut off by its 280 s timeout at 18 % under a load of about 25, result not known. Panelsim not run.
Firmware build (`tools/build-uhsdr.sh firmware-pmr171`, layout, EEPROM and NOR checks) on f00d4f9c: not run. It waited on the build guard's CPU check (79 % in use; the guard waits up to 20 min) and was stopped at hand-back after about 11 min, before any step started. Owed: `tools/build-uhsdr.sh firmware-pmr171` on f00d4f9c (the report commit after it changes no code).
Room: not known: it comes from that build.

## Carry-up onto 3155ab50 and the chain (carry-f, 22 Dec 2026)
- No conflict with base 3155ab50. Merged the approved heads of #169 (d506f17f), #215 (105c2522; Aram's approval at that head was dismissed with "The merge-base changed after approval", which counts), #264 (dbee61a9), #73 (db85d7dc), #116 (dc2d59f5), #260 (3e5d3c11) and #214 (6b2521f6), as merge commits. After them no other chain member conflicts with this head.
- Makefiles (#169, #264, #73, #260, #214): the `test:` and `SRC +=` lines keep every target and source of both sides (`test_chs2`, `chs2.c` beside `$(MTRG_T)`, `usbq.c` and the rest).
- #215, tools/swd/run.py: `RESET_ROWS` holds both `store-fault` and `reset-run`; `RESET_RUN_CMDS` sits before `RESET_ALLOWED`, which holds both rows; the row dispatch keeps both branches. test_run.py's two `--reset` messages list the rows in that order.
- #116, standin_openocd.py: both `elif` branches kept (the store-fault restart and `wait_halt`; `mwb`).
- Tests on 5a1ca820: test_fault 13/13, test_chanstore 0 failed, test_chan_glue 12/12, test_oproto 0 failed, tools/swd test_run.py 393 passed; test_chs2 printed nothing within its 300 s limit, so its result is not known. No firmware build here: queued on #123, which holds this head.

## Next
Owed (the coordinator runs them) on this round's last commit: `python3 -m pytest -q tools/swd/test_run.py`, `python3 tools/panelsim/check.py`, then the full suite in the merge-check queue. Then the owner is asked whether to merge #6. Master's 17 commits past batch-1 come in with the merge check's update.

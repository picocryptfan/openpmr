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

## Next
Owed (the coordinator runs them): `node --test web/test/`, `python3 tools/panelsim/check.py`, and whatever above says "not done at hand-back", on 70d2b648. Then the full suite in the merge-check queue, and store-review-1-0.

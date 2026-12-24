# small-fixes-1: two small firmware fixes (21 Dec 2026)

Branch `small-fixes-1` from `origin/master` 81c55f29. No radio, no firmware build (the coordinator builds after).

## Fixes
1. S-meter search, `uhsdr/mchf-eclipse/drivers/ui/ui_driver.c:5158`: the bound `s_count < S_Meter_Cal_Size` is now tested before `S_Meter_Cal_Ptr[s_count]`, so s_count 33 no longer reads `S_Meter_Cal_dbm[33]`. The result is the same for every dBm (the loop stops at the same s_count).
2. NOR snapshot, `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_nor_glue.c:149-161`: `snap_cfg1` still records CFG1 as found (the diagnostic keeps showing a run in flight), then the snapshot waits out the panel's pixel run (`UiLcdHy28_Pmr171_SpiIdle`, outside interrupts only) and only then saves the CFG1 it puts back. `Pmr171Dma_Finish` (or the abort, which calls it) has cleared TXDMAEN by then, so it is never turned back on.
   Why the wait and not a masked bit: every frame can be refused in `Pmr171Nor_BusCheck` before its own wait (panel select low, HAL state), so a run can still be in flight at the end. A restore of `cfg1 & ~TXDMAEN` would then differ from CFG1, and `Pmr171Nor_Cfg1` writes a changed CFG1 with SPE off, which would cut that run short. With the wait, no run is in flight during the snapshot (main loop, single-threaded); from an interrupt nothing waits and every frame is refused, so the restore writes nothing, as before.

## Tests (host, cut out with awk as `test_modeset_glue` does)
- `firmware/test/test_smeter_loop.c`: the table and the loop cut from `ui_driver.c`, run on a copy of the table that ends at a guard page; every table level, the midpoints and -200 to +100 dBm in 0.25 steps, against a reference. Before the fix: 872 runs, 395 fails (reads past the end). After: 1267 runs, 0 fails.
- `firmware/test/test_nor_snap.c`: `Pmr171Nor_Cfg1` and `Pmr171Nor_Snapshot` cut from the glue on a stubbed SPI2; four cases (no run; a run in flight, the 21 Dec case; each from an interrupt). Before the fix (5ede5637): 2 fails (TXDMAEN back on, CFG1 not as found). After: 4 runs, 0 fails.
- Both added to `make test` (`run-smeterloop`, `run-norsnap`) in `firmware/Makefile`. No other host test covers these two files' changed lines. The full host suite was not run (the merge-check queue runs it).

## Commits
- 849514fd the two test files; f2db41f3 the Makefile rules; 5ede5637 a test stub change (before-fix run here).
- The fix commit is the one after 5ede5637 on this branch (both source files); this report is in its own commit after it.

## Not checked here
- The firmware build and `tools/check-pmr171-nor.sh` on the image: the coordinator's build.
- On a radio: not tried; the test unit has no NOR chip fitted, so the snapshot path only runs on a runner NOR request.

## Docs made out of date
- `docs/reports/nor-trace.md` (branch `nor-read-fix`), "Side finding": fixed here, by a wait rather than its suggested MBR-only restore.

Next: the coordinator's firmware build and merge check.

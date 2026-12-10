# txc-fm-digi-3: test_txc_glue doesn't build after txc-fm-digi

Agent: pmr171-dev, Sonnet (test stubs). Call budget 20, hard: 4 for reading, 10 for the fix, 4 for the check, 2 for the report. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
The merge check of `txc-fm-digi` (master 96adc21b, fork 57cc9424) failed in `make -s -C firmware check test`: `build/test_txc_glue` doesn't compile. `firmware/build/txcg_src.c` (the fork's TX glue as the test includes it) calls `Pmr171EepromCal_Plan`, `Pmr171EepromCal_FmPaLevel`, `Pmr171EepromCal_BandIndex`, uses `EEPROMCAL_PLAN_ITU1`-`3`, and calls `RadioManagement_PowerStepSet`, none declared in the test's stubs.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/txc-fm-digi`, `txc-fm-digi` in both repositories. Read by search: `firmware/Makefile`'s `test_txc_glue` rule, `firmware/test/test_txc_glue.c` and its stub folder, the real declarations of those five names (fork `pmr171_eepromcal_glue.h`, `radio_management.h`).

## What to do
Add the declarations and stubs the test needs, as the test does for the glue's other calls (stub values the test can set). Add one check that FM from 28 MHz takes the band's level from `Pmr171EepromCal_FmPaLevel` (it fails with that call taken out of the glue). Then `make -k -s -C firmware test FLASH_SRC=/nonexistent` in this worktree: rc 0, or every failure by name. No firmware code changes; no device.

## Report
Commit and push. Add `## txc-fm-digi-3` to `docs/reports/txc-fm-digi.md`, at most 5 lines. Hand back at most 3 lines. Scratch under `$CLAUDE_JOB_DIR/tmp/tfd3-*`.

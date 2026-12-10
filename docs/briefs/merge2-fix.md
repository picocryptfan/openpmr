# merge2-fix: the three failures of the dead-settings merge's check

Agent: pmr171-dev, Opus high (fork and firmware code). Call budget 40, hard: 6 for reading, 14 for the fixes and host tests, 14 for the checks, 6 for the report. Run times on this busy machine: a build 3-6 min, `make -C firmware check test` 30-45 min, panelsim about 20 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
The coordinator merged `dead-settings` (main d32ce86e, fork 53d926fb) into `master` (60725e3a, not pushed) and `pmr171` (681f1f9a, not pushed). `tools/merge-check.sh` failed three ways, none seen in the job's own checks:
1. The generic UHSDR image (`tools/build-uhsdr.sh both`): `drivers/ui/ui_configuration.c:16:10: fatal error: spkvol.h: No such file or directory`. `docs/working.md` § Merges, the bullets on shared UHSDR files, says how a shared file calls a PMR-171 symbol.
2. Panelsim, scene `set`: `sim failed: set: row 25: Codec_VolumeLineOut: not once a write`.
3. `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 2; which suite failed is not known (run it with `-k` and find out).

## Start
Worktree `/home/user/Work/pmr171-wt/merge2-fix`, branch `merge2-fix` in both repositories, based on those two local merges (they hold every merged branch). Read by search: `docs/reports/dead-settings.md` (handset volume, `spkvol_hvol_load`, the apps counts), `tools/panelsim/` (the `set` scene and its once-a-write rule), `docs/working.md` § Merges.

## What to do
Fix each failure at its cause, in the code if the code is wrong, in the scene or test only if the new behaviour is right (say why). Each fix with a host test or the check that caught it passing. No device.

## Leave alone
TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/m2f-*`.

## Checks and report
On your final code, in this worktree: `tools/build-uhsdr.sh both`, `firmware-pmr171`, `firmware-pmr171-rx` (rc 0, warnings as `tools/merge-check.sh` wants, guards ok), panelsim, `make -k -s -C firmware check test FLASH_SRC=/nonexistent`: counts, failures by name. Commit and push branch `merge2-fix` in both repositories after each fix. Report `docs/reports/merge2-fix.md`, at most 15 lines. Hand back at most 4 lines.

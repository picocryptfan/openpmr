# dead-settings-3: the font and apps rows, then panelsim (no device)

Agent: pmr171-dev, Opus high (settings code). Call budget 35, hard: 4 for reading, 15 for the code and host tests, 16 for the checks and the report. Run times on this busy machine: a build 3-6 min, `make -C firmware check test` 30-45 min, panelsim about 20 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/dead-settings`, `dead-settings` in both repositories. Read `docs/reports/dead-settings.md` § dead-settings-2 and § Next, and `docs/briefs/dead-settings-2.md` item 2. First read the summary of the last job's host run, `/home/user/.claude/jobs/8d7d82b5/tmp/dset2-run/summary.txt` (if its process, pid 1599426, still runs, wait on it), and fix anything this branch caused.

## What to do
1. **Item 2 of dead-settings-2**, as written there: Apps shown and Frequency font work as the stock's if the cost is small, else the row goes, listed with its reason in `development/hidden-settings.md`. Say which, with the flash cost. Host tests for what works; each fails with its line taken out.
2. **Checks**: on your final code `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, guards ok, bank 1 free stated), panelsim, `node --test web/test/`, `make -k -s -C firmware check test FLASH_SRC=/nonexistent`: counts and failures by name. Known from the base, not yours: `test_fmapp.c:114` and panelsim `setbeacon`, `setkoch` (fixed on `usb-control`; list them, don't fix them here, don't merge other branches in).

No device: the coordinator installs the merged build and reads the settings back. Leave alone: TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/dset3-*`. Commit and push after each item, in both repositories where both change. Add `## dead-settings-3` to `docs/reports/dead-settings.md`, at most 15 lines. Hand back at most 4 lines.

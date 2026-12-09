# legacy-startup-2: finish legacy-startup's checks (panelsim, host tests)

Agent: pmr171-dev, Sonnet (test records). Call budget 40, hard: 6 for reading, 26 for the runs and scene updates, 8 for the report. Panelsim 15-25 min, `make -C firmware check test` 30-45 min on this busy machine: run each detached through `tools/capped.sh` with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count. Never end a turn or hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## What
Worktree `/home/user/Work/pmr171-wt/legacy-startup`, branch `legacy-startup` (main b9bb67d8, fork 170dffed). Read `docs/reports/legacy-startup.md` whole: the job ran out of calls before panelsim and `make -s -C firmware check test FLASH_SRC=/nonexistent`.
1. Run panelsim (`tools/panelsim/check.py`, as `docs/working.md` says). The report expects the `startup` and `startfail` scenes to change (a row "TX calibration" instead of "PA bias", the oscillator line and the separate calibration line gone). For each scene that changes: look at the new picture; update its reference only if it shows exactly what the report says and nothing else moved; otherwise leave it and report what differs. Any other scene failing: report it, don't update it.
2. Run `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc and counts.
3. Code failures: don't fix code; report file, test and message.

## Leave alone
Code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/lstart2-*`.

## Report
Add a § Checks, finished to `docs/reports/legacy-startup.md`, at most 8 lines: panelsim count, each changed scene and what you saw, make check counts. Commit and push. Hand back at most 3 lines.

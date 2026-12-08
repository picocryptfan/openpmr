# hw-dump-fix-2: hw-dump-recheck's two leaks and the flash size

Agent: pmr171-dev, Opus high (other people's data). Call budget 25, hard: 3 for reading, 16 for the fixes and tests, 6 for the checks and the report. No device, no `openocd` on the radio. Never guess (a hard rule since 8 Dec 2026).

Worktree `/home/user/Work/pmr171-wt/hw-dump`, branch `hw-dump` (main 31261793, code 5ad6b096). Read `docs/reports/hw-dump-recheck.md` (each finding with file:line).

1. Ctrl-C and every unexpected exception end with a plain one-line message and no traceback or full path (the malformed voltage line among them); the private folder is left marked incomplete. A test for each, failing before.
2. The path scrub catches Windows paths as Python prints them in OSError messages (doubled backslashes, both slash kinds, any case of the drive letter). A test, failing before.
3. The flash read uses the size the guards read (never a fixed 2 MiB), within the known sizes; an unknown size is refused as now. A test, failing before.

Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hwf2-*`. Checks: `tools/capped.sh 2G ~/Work/.venv/bin/python -I -m pytest -q -p no:cacheprovider tools/hw-dump/ tools/swd/test_run.py` (counts only) and a stand-in run. Commit and push after each step. Report: a section "Fix 2" at the end of `docs/reports/hw-dump-code.md`, at most 8 lines. Hand back at most 3 lines. Written 8 Dec 2026 by the coordinator.

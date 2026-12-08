# hw-dump-recheck: the nine fixes, and three leftovers

Agent: pmr171-dev, Opus xhigh (other people's radios and their data). Call budget 30, hard: 24 for the re-check, 6 for the report. Review only: no code changes. No device, no `openocd` on the radio. Never guess: what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/hw-dump`, branch `hw-dump` (main 9125e683, code 5ad6b096; the review was on 303adc45). Read `docs/reports/hw-dump-review.md` and the "Fix" section of `docs/reports/hw-dump-code.md`, then the diff 303adc45..9125e683.

1. Each of the nine findings: fixed as the review asked, its test failing without the fix (spot-check three cuts in a scratch copy under `$CLAUDE_JOB_DIR/tmp/hwrc-*`, never in the worktree), nothing new broken by the fix.
2. The fix job's three leftovers: a malformed openocd voltage line crashes with a traceback; a known build's summary sits 3 lines under the 100-line cap; an `--out` folder outside the home folder prints in full. For each: harm to a tester, and fix now or later.
3. Anything else a tester on a TBR-119, a Q900 or an unknown board could hit on the first run.

Checks: `tools/capped.sh 2G ~/Work/.venv/bin/python -I -m pytest -q -p no:cacheprovider tools/hw-dump/ tools/swd/test_run.py` (counts only). Report `docs/reports/hw-dump-recheck.md`, at most 25 lines: findings ranked by harm with file:line, the failure in steps and the fix; a verdict (ready for testers once the owner says yes to the guide going live, or fix first). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.

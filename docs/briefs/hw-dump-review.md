# hw-dump-review: the read-only dump script for other people's radios

Agent: pmr171-dev, Opus xhigh (other people's radios, their firmware and calibration). Call budget 40, hard: 30 for the review, 10 for checks and the report. Review only: no code changes; fixes go to a fix job. No device, no `openocd` on the radio. Never guess: what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/hw-dump`, branch `hw-dump` (main c46c4bd6, code 303adc45). Read `docs/hw-dump-design.md` (the spec), `docs/reports/hw-dump-code.md`, then all of `tools/hw-dump/`, the stand-in's additions in `tools/swd/standin_openocd.py`, `CONTRIBUTING-HARDWARE.md` and `.github/ISSUE_TEMPLATE/hardware-dump.md`. RM0433 is at `~/Work/pmr171-docs/rm0433.pdf` (`pdftotext -f N -l M`, never the whole file).

Review hardest:
1. No path writes to the target: every openocd command the script can send, listed; none writes flash, option bytes, RDP, registers or RAM, none halts or resets; openocd's own connect-time writes named. A malformed or hostile openocd reply, a different openocd version, or a clone ST-Link can't push it onto a write path.
2. RDP level 1 and unknown chips: refused before any area read; what a level 1 connection does to the stock, as the guide warns.
3. The public summary: no firmware, calibration or store bytes, no unique id in the clear, nothing that identifies the tester or their computer (paths, user names, host names); the keyed tag's key never leaves their computer. The private folder: never in a git work tree, mode and `.gitignore` as designed, on Linux, macOS and Windows.
4. A probe pulled midway, a full disk, a second run over the first: nothing half-written passes as whole.
5. The tests: does each one fail when its guard is taken out? Spot-check three by editing them out in a scratch copy under `$CLAUDE_JOB_DIR/tmp/hwr-*`, never in the worktree.
6. The guide and the template: plain, correct for a tester who has never used openocd, Canadian spelling; nothing that tells them to power the radio from the probe.

Checks: `tools/capped.sh 2G ~/Work/.venv/bin/python -I -m pytest -q -p no:cacheprovider tools/hw-dump/ tools/swd/test_run.py` (counts only). Report `docs/reports/hw-dump-review.md`, at most 35 lines: findings ranked by harm, each with file:line, the failure in concrete steps, and the fix; the checks; a verdict (fit for a device run on our unit, fix first, or redesign). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.

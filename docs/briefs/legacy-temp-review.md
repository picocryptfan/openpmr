# legacy-temp-review: the PA temperature read and the probe off the Bluetooth lines, before the merge

Agent: pmr171-dev, Opus xhigh (the PA temperature feeds the TX protection). Call budget 30, hard: 25 for the review, 5 for the report. Review only: no code changes. Never guess: what you can't check, say is not known and what would settle it. Don't start panelsim or `make check test`.

Worktree `/home/user/Work/pmr171-wt/legacy-temp`, branch `legacy-temp` (main efd6fd97, fork 8c36f271; base main 6077e3ab, fork 108d2787). Read `docs/reports/legacy-temp.md`, `docs/legacy-purge-next.md` §1, then the diffs by file and ranges: `git -C uhsdr diff 108d2787..8c36f271`, `git diff 6077e3ab..efd6fd97 -- firmware tools`.

Review hardest:
1. TX refused while the PA is hot or its temperature unknown, in every path, exactly as before: before the first average, a failed NTC, the hot and clear hysteresis; nothing reads a temperature before `temp_known`.
2. The fan rule unchanged (first value at 320 ms, FAN-EN-TEMP, FAN-AUTO).
3. The 80 ms read cadence: nothing lost or doubled now that `meters_tick` owns it (the voltage state's PMR-171 branch gone); the battery figure and its low-voltage rule unchanged.
4. The RTC clock and the load figure still updated after `STATE_LO_TEMPERATURE` went.
5. PB6/PB7: nothing but the BT glue touches them on the PMR-171 build, on every start path; the `hi2c1` guard really fails a PMR-171 image that links it; the generic build keeps its I2C1.
6. Tests: does each new one cover the risk it claims?

Report `docs/reports/legacy-temp-review.md`, at most 25 lines: findings ranked by harm, each with file:line, the failure in concrete steps and the fix; a verdict. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.

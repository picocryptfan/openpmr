# legacy-startup-fix: the review's four items, then the checks the job didn't run

Agent: pmr171-dev, Opus high (the start-up rows that report the calibration and TX state). Call budget 75, hard: 8 for reading, 30 for the fixes and tests, 37 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count. Never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## What
Worktree `/home/user/Work/pmr171-wt/legacy-startup`, branch `legacy-startup` (pull first). Read `docs/reports/legacy-startup-review.md` whole and `docs/reports/legacy-startup.md`. Fix:
1. **Must fix**: the Si5351-class clock chip's start-up probe (`osc_si5351a.c:494`) comes back as one of our own start-up rows, from the table by model id, so a missing chip shows on the start-up screen again.
2. The "TX calibration" row (`ui_driver.c:6523`) says ok only when this boot's calibration read passed (the same status the key-up uses); otherwise it says what failed.
3. `test_keyup_ops` compares the real key-up op list (txswitch's own builder, as the firmware calls it) against a recorded one, so a changed write fails it; show it failing with one write changed.
4. The comment in `rfp_startup.h` says what the code does (an unknown model refuses).
Then run panelsim: the `startup` and `startfail` scenes change; update a reference only when the new picture shows exactly the rows the code now draws (say per scene what changed); any other scene failing, fix or report. Then `make -s -C firmware check test FLASH_SRC=/nonexistent`.

## Leave alone
As in `docs/briefs/legacy-startup.md`; `radio_management.c:1112-1120` too (job `tx-vu` is changing it).

## Checks
As in `docs/briefs/legacy-startup.md` § Checks, on the final code (ELF `legacy-startup-<fork hash>.elf`). Add a § Fixes to `docs/reports/legacy-startup.md`, at most 12 lines: per item file:line, the tests and which failed before, the scenes, checks with counts, the ELF. Hand back at most 4 lines.

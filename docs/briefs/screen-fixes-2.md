# screen-fixes-2: the checks for screen-fixes-1, and the fdvlist scene

Agent: pmr171-dev, Opus high. Call budget 22, hard: 3 for reading, 5 for fdvlist, 14 for the checks and the report. Builds 3-6 min each (they queue on a lock), panelsim about 5 min, `make check test` 5-15 min; run each long one detached and wait in calls of at most 280 s. Written 5 Dec 2026 05:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Same worktree and branch as screen-fixes-1: `/home/user/Work/pmr171-wt/screen-fixes` (main 6f89db9b, fork 99df4960). Read `docs/reports/screen-fixes.md` and the brief `docs/briefs/screen-fixes-1.md` for the rules.

## What to do

1. Run panelsim on these commits. If `fdvlist` fails because the Modes list covers the S-meter (the scene, not the fix), fix the scene's expectation and say exactly why; if the code is wrong, fix the code.
2. The checks below, all of them, read to the end.

Same "Leave alone" as screen-fixes-1. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing.

## Report

Add a section "screen-fixes-2" to `docs/reports/screen-fixes.md`, at most 8 lines. Commit it alone, push both repositories, hand back at most 4 lines.

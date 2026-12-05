# update-confirm-2: finish the update question page (three scenes, then the checks)

Agent: pmr171-dev, Opus high. Call budget 25, hard: 3 for reading, 8 for the fixes, 14 for the checks and the report. Builds 3-6 min each (they queue on a lock), panelsim about 5 min, `make check test` 5-15 min; run each long one detached and wait in calls of at most 280 s. Written 5 Dec 2026 05:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Same worktree and branch as update-confirm-1: `/home/user/Work/pmr171-wt/update-confirm` (main 5d1b5088, fork 9407b5d1). Read `docs/reports/update-confirm.md` (its Next has the three fixes) and the brief `docs/briefs/update-confirm-1.md` for the rules.

## What to do

1. The three fixes in the report's Next: the link page line that is too wide (`fulink`, `fulinkref`); the wrong check in the `fulinkout` scene (the linked view comes up after the time-out: check for what really shows); `Restore()` not redrawing the key line, so the bottom of the SET help is cut (`fuappsout`). Fix the code where the code is wrong, the scene only where the scene is wrong, and say which.
2. The checks below, all of them, read to the end.

Same "Leave alone" as update-confirm-1. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing.

## Report

Add a section "update-confirm-2" to `docs/reports/update-confirm.md`, at most 8 lines. Commit it alone, push both repositories, hand back at most 4 lines.

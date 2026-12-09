# redraw: MUSIC, GPS, APRS and HFSS keep their redraws off the key line

Agent: pmr171-dev, Sonnet (a mechanical UI fix with screen tests). Call budget 40, hard: 4 for reading, 14 for the fix, 22 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 01:02 UTC by the coordinator.

## Do

Worktree `/home/user/Work/pmr171-wt/redraw`, branch `redraw` in both repositories (main 329f2c2b, fork 009e3efe). `docs/reports/apps-fix-2.md` § Next (read it) names the six `banded(16, 212, ...)` sites in `pmr171_uiapps_glue.c` and the four bodies' `rect(0, 16, W, 212, bg)`; A-CALL's fix (`rect(0, 16, W, 208)`, `banded(16, 208, ...)`) is the pattern; APRS's last list row stays above 224. Add scenes `gpsrun`, `hfssrun`, `aprsrun`, `musicrun` that step past each timed redraw (as `acallrun` does) and check the key line is intact; show each fails with the old redraw (one full panelsim run on fork 009e3efe with the new scenes is enough).

## Leave alone

Everything but the redraws and the scenes. No device. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/rd-*`. Every run through `tools/capped.sh`.

## Checks

`tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout and pins ok, bank 1 free stated), panelsim with counts. Commit and push, in both repositories where both change. Report `docs/reports/redraw.md`, at most 12 lines. Hand back at most 3 lines.

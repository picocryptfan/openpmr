# legacy-startup-review: review purge job 3 before it merges

Agent: pmr171-dev, Opus xhigh (review: the calibration read and the PA bias path). Call budget 55, hard: 47 for reading and checking, 8 for the report. Read only: no code changes, no builds, no device. You may run host tests through `tools/capped.sh`. Never guess (a hard rule since 8 Dec 2026): a finding names file:line and the input that breaks it; what you can't settle, say is not known. Written 9 Dec 2026 by the coordinator.

## What
Branch `legacy-startup` (worktree `/home/user/Work/pmr171-wt/legacy-startup`): main 30fd2657..6aee6efc, fork 6b2686b0..170dffed (`uhsdr/`). Brief `docs/briefs/legacy-startup.md`. Review the diff, reading around it as needed. Another agent is running panelsim in the same worktree: don't touch the build or panelsim folders.

## Look for
1. TX: does any DAC value, expander bit, pin or the order of any write at a key-up or unkey change, on any band or model? Is any protection, the TX range, TX lock or the watt limit weakened or skipped? Is `test_keyup_ops` a real before-and-after test (would it catch a changed write)?
2. The calibration read: the EEPROM type fixed per model: right for the PMR-171 (as the stock and UHSDR's probe found it), safe for a model whose row is not known (refuses, never guesses a type), still read only (no write path reachable).
3. Start-up rows: anything shown as ok that isn't checked; anything that used to stop TX at start-up and now doesn't.
4. The B1 answer: is every TX path's file:line right; and the 1.8-32 MHz range at `radio_management.c:1115`: what it refuses today, against the TX range setting's three choices (`CLAUDE.md`: regional, filters, wide open).
5. The guard list and removed symbols: nothing still called through a removed name.

## Report
`docs/reports/legacy-startup-review.md` on the branch, at most 30 lines: findings ranked (must fix before merge, should fix, note), each with file:line and the breaking input. Commit and push (pull first: another agent pushes to this branch). Hand back at most 4 lines.

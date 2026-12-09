# chan-steps-review: review the channel record change before release

Agent: pmr171-dev, Opus xhigh (review: stored user data, the channel records). Call budget 50, hard: 42 for reading and checking, 8 for the report. Read only: no code changes, no builds, no device. You may run host tests through `tools/capped.sh` (`make -s -C firmware check test FLASH_SRC=/nonexistent` parts, `node --test web/test/`). Never guess (a hard rule since 8 Dec 2026): a finding names file:line and the input that breaks it; what you can't settle, say is not known. Written 9 Dec 2026 by the coordinator.

## What
Branch `chan-steps` (worktree `/home/user/Work/pmr171-wt/chan-steps`): main 6a496cd7..HEAD, fork bd6ced7d..1b39b083 (`uhsdr/`). Briefs `docs/briefs/chan-steps.md` and `chan-steps-2.md`, report `docs/reports/chan-steps.md`. Review the diff, reading around it as needed.

## Look for
1. Every channel written by any earlier build (released test.6 and master) reads with the same frequency, mode, tones, DCS and power it had; nothing is written on a read; an edit writes only through the store's own path.
2. A channel written by this build read by an older build: DCS and a power near the step, as the report says; no older build can be led to write something wrong back.
3. Recall: the step applied never exceeds what the VFO's step path allows (TX range, watt limit, fold-back); a channel with TX off, TX lock and the TX range still refuse as before.
4. The link tag 0x0D and the web: bounds, refusals, nothing written on a refused set; CSV import and export round-trip; a watts model unchanged.
5. Tests: do they fail for the faults they name?

## Report
`docs/reports/chan-steps-review.md` on the branch, at most 25 lines: findings ranked (must fix before release, should fix, note), each with file:line and the breaking input. Commit and push. Hand back at most 4 lines.

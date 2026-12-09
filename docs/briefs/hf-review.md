# hf-review: the HF power steps by the stock's rule, before they go on the radio

Agent: pmr171-dev, Opus xhigh (the PA's output into a real antenna; no dummy load). Call budget 35, hard: 29 for the review, 6 for the report. Review only: no code changes. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 9 Dec 2026 00:18 UTC by the coordinator.

## Read

Worktree `/home/user/Work/pmr171-wt/hf-power`, branch `hf-power` (main 1f86a1f6, fork 38b09af8), read only: `git diff 8cd9cbc8 HEAD -- firmware tools web` and `git -C uhsdr diff 09f524e1 HEAD`. The job's report `docs/reports/hf-power.md` and its source `git show origin/tx-hfpower:docs/reports/tx-hfpower.md`. By search and ranges.

## Review hardest

1. The factor never exceeds 0.55 and never exceeds what the stock gives at the same step, on every path (key-up, a step change while keyed, the fold-back, CAT and link power sets, a band change); any input missing or out of range refuses, never a default.
2. The import only reads; the ids it takes (510-520, 524-526) are the stock's for this, with the evidence; nothing writes them.
3. The mapping of our levels to S, what the screen and STATE show, and whether a user can read a label as watts it doesn't give.
4. The check struct's new field and size change: nothing that reads the old layout breaks.
5. Nothing else in the TX path changed; TX Lock's and the TX range's defaults unchanged.

## Report

`docs/reports/hf-review.md`, at most 30 lines: findings ranked by harm with file:line, the failure in steps and the fix; a verdict (merge and key up at the lowest step, fix first, or redesign). Commit on `hf-power` and push. No device, no builds. Hand back at most 4 lines.

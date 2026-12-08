# tx-recheck: tx-fix's four fixes against tx-review-2, before the first key-up

Agent: pmr171-dev, Opus xhigh (a key-up into the owner's antenna, no dummy load). Call budget 35, hard: 28 for the review, 7 for the report. Review only: no code changes. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 17:56 UTC by the coordinator.

## Read

Worktree `/home/user/Work/pmr171-wt/tx-fix`, branch `tx-fix` (main 64fe057c, fork 087bd2b8), read only. `docs/reports/tx-review-2.md` (the findings), `docs/reports/tx-fix.md` (what changed), `docs/reports/tx-split.md` (the path ranges). The diff: main `git diff 6a172455 64fe057c -- firmware tools`, fork `git -C uhsdr diff 3ca6874e 087bd2b8`. Read by ranges.

## Check

1. Each of findings 1, 2, 4 and 7 is closed on every path the review named (CAT set-frequency, the encoder's 10 MHz step, the link, a memory or band recall, `df.tune_new` in the main loop; the tune carrier under TX lock in CW, RTTY and PSK; the SWR trip and the fault path; the clamped frequency), with file:line.
2. The fixes open no new hole: an unkey that leaves a DAC up or a pin high, a race between the move and the main loop, a path that now keys where it was refused, the pin check's new allowance (`Pmr171TxSwitch_PinsLow` only) narrow.
3. The new tests would fail if the fix broke (read them).
4. Anything else in the path that would make the first key-up unsafe once the table is filled from the lowest power step.

## Report

`docs/reports/tx-recheck.md`, at most 25 lines: per finding closed or not with file:line; new findings ranked, each with the failure in concrete steps and the fix; a verdict (key-up safe once filled, or fix first). Commit on `tx-fix` and push. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no builds. Hand back at most 4 lines.

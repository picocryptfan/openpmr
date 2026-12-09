# tx-review-8: review of tx-vu-3's TX changes, the last before 1.0-beta1-test.9

Agent: pmr171-dev, Opus xhigh (TX path and protections, before a public test build). Call budget 35, hard: 25 for reading, 10 for the report. Read only: no build, no test run, no device. Never guess (a hard rule since 8 Dec 2026): each finding gives file:line and a breaking input, or is marked a question. Written 9 Dec 2026 by the coordinator.

## Why
`tx-vu-3` fixed `tx-review-7`'s must-fix and two should-fixes, and changed how TX values are taken between bands after the owner, 9 Dec 2026: "Don't mention anything about tx outside ham bands and don't restrict it either." It is merged with everything for test.9 (main 82113ddf, fork 1d8ebd8c); the merge check is running on them now. Only a must-fix stops the release.

## Start
Worktree `/home/user/Work/pmr171-wt/tx-review-8`, branch `tx-review-8` in both repositories. Read `docs/reports/tx-vu-3.md` and `docs/reports/tx-review-7.md` first. The changes: main `git diff 8baf099d d8830131 -- firmware tools web`, fork `git -C uhsdr diff a6daab40 95d82e33`.

## What to check
1. The VFO swap and split refusal in TX: every route, and that nothing else (channel recall, apps, the link) still changes mode or path while keyed.
2. The store's coupling factors winning at start-up (50-150) and the meter taking its factor from the TX dial's band: a store missing an id, out of range, or unread.
3. TX values between bands from the nearest band (`eepromcal_band_index_tx`, the drive, the power factor "never above the other neighbour's", the move check): any frequency where the drive or power factor comes out higher than both neighbouring bands', any refusal or protection loosened, any band edge where the nearest band is picked wrongly, and the TX range's three choices and TX lock still deciding.

TX Lock's default, the TX range's default, the power steps, the watt limit, the SWR trip and every protection are the reference: a change that loosens one is a must-fix.

## Leave alone
Read only: no edits outside your report and this brief's branch. No device, no `openocd`, no serial port. Scratch under `/home/user/.claude/jobs/8d7d82b5/tmp/txr8-*`.

## Report
`docs/reports/tx-review-8.md`, at most 20 lines: must fix before test.9, should fix, notes; each with file:line and the breaking input. Commit and push it on `tx-review-8`. Hand back at most 4 lines: the must-fix count first.

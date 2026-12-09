# tx-review-7: review of tx-vu-2's TX changes before 1.0-beta1-test.9

Agent: pmr171-dev, Opus xhigh (TX path and protections, before a public test build). Call budget 50, hard: 35 for reading, 15 for the report. Read only: no build, no test run, no device. Never guess (a hard rule since 8 Dec 2026): each finding gives file:line and a breaking input, or is marked a question. Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026: "Review the code, flash it to my radio to test it works, release the firmware". `tx-review-6` (`docs/reports/tx-review-6.md`) reviewed `tx-vu` (main f24e8150, fork e15ba728); `tx-vu-2` fixed its findings and is merged with everything for test.9 (main 23307604, fork a6daab40; the merge check is running on them now).

## Start
Worktree `/home/user/Work/pmr171-wt/tx-review-7`, branch `tx-review-7` in both repositories, on the merged commits. The changes to review: main `git diff f24e8150 96edfa3a -- firmware tools web` and fork `git -C uhsdr diff e15ba728 f25654b0`. Read `docs/reports/tx-vu.md` § tx-vu-2 and `docs/reports/tx-review-6.md` first.

## What to check
1. Each `tx-review-6` finding: fixed, partly, or not, with file:line.
2. CAT 0x0A ignored while keyed: every way the mode can change during TX (CAT, the link's SET, the keys, channel recall, apps) and whether any still reaches the TX path keyed.
3. Refusal 59: the coupling factor taken from the store at start-up, by band; a store with an id missing, out of range or unread; 60 MHz and up refused; what a key-up does when the start-up read failed; that it never loosens the SWR trip or the watt limit anywhere it held before; the store's factor replacing UHSDR's menu value at each start-up.
4. CAT NFM applied wherever the I/Q shift is on: any frequency or path where FM now keys that was refused before, against the TX range, TX lock and refusals 57 and 58.
5. The link's SET and CAT AM mode drops that `tx-vu-2` left: bug or by design.

TX Lock's default, the TX range's default, the power steps, the watt limit, the SWR trip and every protection are the reference: a change that loosens one is a must-fix.

## Leave alone
Everything is read only: no edits outside your report and this brief's branch. No device, no `openocd`, no serial port. Scratch under `/home/user/.claude/jobs/8d7d82b5/tmp/txr7-*`.

## Report
`docs/reports/tx-review-7.md`, at most 30 lines: must fix before test.9, should fix, notes; each with file:line and the breaking input. Commit and push it on `tx-review-7`. Hand back at most 4 lines: the must-fix count first.

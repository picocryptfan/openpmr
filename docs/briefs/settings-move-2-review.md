# settings-move-2-review: review of settings-move-2 (setter tests and the Transmit group) before it merges

Agent: pmr171-dev, Opus xhigh (review; group 3 holds the TX rows). Call budget 30, hard: keep the last 6 for the report. Written 06 Dec 2026 10:04 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move-2`, worktree `/home/user/Work/pmr171-wt/settings-move-2`: main `acc6f842..9cce7109`, fork `28a54112..3689e039`. Its brief is `docs/briefs/settings-move-2.md`, its report `docs/reports/settings-move-2.md`, the design `docs/settings-app.md` (§1 group 3). Read the diffs, not whole files.

Look hardest at:
1. The TX rows: each carries the TX flag and is refused while transmitting or with a PTT asked for, on the radio's page and over the link; a value can't reach the transmitter by any other path (the mode panel, CAT, the kept UHSDR cases). TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) unchanged; the SWR trip and every protection hold.
2. Each moved Transmit setter against the UHSDR handler case it replaces: every side effect kept, the same range, default and step, each still saved and loaded under its old store id.
3. The job's three choices: VOX now carries the TX flag; mic gain's handler case stays because the mode panel sets mic gain through it; TX bass and treble keep UHSDR's -20 to 5, not §1's 6. Say for each whether it is right.
4. The new setter tests (item 1): would each fail if its side effect were dropped, as the report claims?
5. Removed menu items and cases: nothing else used them (CAT, the oproto menu ids, `web/settings.js`'s V1 map, the CLI in `pmr171/`, panelsim).
6. Bank 1: 67,644 B free: anything that could tip it below the 64 KB floor in the merge with master (master now has `settings-move` merged).

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`; others may be building, it queues). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm2r-*`. The last job's checks may still be running in this worktree (results in `$CLAUDE_JOB_DIR/tmp/sm2-breaks/checks.log`): leave them; read the log at the end and put its result in the report.

## Report

`docs/reports/settings-move-2-review.md`, at most 30 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

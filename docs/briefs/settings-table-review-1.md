# settings-table-review-1: review of the Settings table and pages before they merge

Agent: pmr171-dev, Opus xhigh (review; the code holds TX Lock, the TX range, Region and the SWR trip). Call budget 30, hard: keep the last 6 for the report. Written 06 Dec 2026 07:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-table`, worktree `/home/user/Work/pmr171-wt/settings-table`: main `e0be3610..22c126f9` (code in `firmware/settings/`, `firmware/uiapps/`, `firmware/test/`, `tools/panelsim/`; bb3fc78c is a merge of `heldfix`, already on master: skip it), fork `522b489a..0e64c66c`. The job's brief is `docs/briefs/settings-table-1.md`, its report `docs/reports/settings-table.md`, the design `docs/settings-app.md` §1-§3, §5. Read the diffs, not whole files.

Look hardest at:
1. Every one of the 22 old SET rows: same store id, range, choices, order of values and setter as before the change (`git show e0be3610:firmware/uiapps/...` for the old `ua_rows`). Any change of meaning is a finding.
2. TX Lock, the TX range, Region and the SWR trip: defaults, ranges and setters exactly as before, including how and when a change reaches the TX check; nothing lets a value outside the old range through.
3. Saving: when a change is written to the store, how often (flash wear), and that nothing writes flash while transmitting.
4. Sectors 8-9 data read only from the main loop (rule 5 of `tools/check-pmr171-layout.sh`), never from an interrupt.
5. Keys: undo on hold, leaving a page, a key that does nothing; nothing reaches the main view behind the page.
6. The tests: do they test the claims, and would they fail if the behaviour broke?

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sr-*`.

## Report

`docs/reports/settings-table-review.md`, at most 30 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

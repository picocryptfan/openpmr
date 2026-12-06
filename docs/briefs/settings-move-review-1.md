# settings-move-review-1: review of settings-move (Display and Sound) before it merges

Agent: pmr171-dev, Opus xhigh (review; the moved rows drive the codec, the beep and the receive EQ). Call budget 30, hard: keep the last 6 for the report. Written 06 Dec 2026 09:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move`, worktree `/home/user/Work/pmr171-wt/settings-move`: main `aac1c169..HEAD` (9 commits plus the coordinator's menuwalk test fix 7e7d4f13), fork `20f6ac20..28a54112`. Its brief is `docs/briefs/settings-move-1.md`, its report `docs/reports/settings-move.md`, the design `docs/settings-app.md`. Read the diffs, not whole files.

Look hardest at:
1. Each moved row's setter against the UHSDR handler case it replaces: every side effect kept (the codec or volume applied, the beep's tone recomputed, the EQ's filters rebuilt, the backlight or screen sleep applied, Bluetooth levels sent), the same range, default and step, and nothing applied while it mustn't be (during TX, before start-up is done).
2. The store: each moved setting still saved and loaded under its old store id, so backups and the saved values survive the update; nothing left orphaned or saved twice.
3. The removed menu items and handler cases: nothing else used them (CAT, the oproto menu ids, `web/settings.js`'s V1 map, the CLI in `pmr171/`, the panelsim scenes), and the TX EQ's kept case still works with its RX neighbours gone.
4. The settings link: the moved rows read and written over the link with the same checks as on the radio.
5. Bank 1: 66,548 B free: anything that could tip it below the 64 KB floor in the merge with master.
6. The tests (panelsim setdisp and setsound, test_settings, the menuwalk fix): do they test the claims, and would they fail if the behaviour broke?

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`; a merge check may be building, it queues). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/smr-*`. A coordinator's `make check test` run may be going in this worktree: leave it.

## Report

`docs/reports/settings-move-review.md`, at most 30 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

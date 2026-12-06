# settings-link-review-1: review of the settings link before it merges

Agent: pmr171-dev, Opus xhigh (review; the link writes settings, TX rows included). Call budget 30, hard: keep the last 6 for the report. Written 06 Dec 2026 08:27 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-link`, worktree `/home/user/Work/pmr171-wt/settings-link`: main `7617a469..f45842d5`, fork `550d0422..20f6ac20`. Its brief is `docs/briefs/settings-link-1.md`, its report `docs/reports/settings-link.md`, the design `docs/settings-app.md` §3. Read the diffs, not whole files.

Look hardest at:
1. A setting written over the link: the same checks as on the radio (the TX rows refused while transmitting or PTT is asked for, values clamped to the table's range, listen-only links refused), for every path that writes (the new ids and any old one still answered).
2. The new messages (SET_DESC, SET_DESC_R, SET_TEXT, kind 6): lengths checked before use, a client's longest payload of 64 honoured, nothing read past a buffer, an unknown id answered with an error, the codec's vectors.
3. The UHSDR menu items removed: nothing else used them (the web app's old labels, the backup, the CLI in `pmr171/`), and an old backup file still restores or says plainly why not.
4. The web app's page: a value the radio refuses shows why and doesn't stick in the page; the TX rows can't be set from a page built before a refusal.
5. Bank 1: 65,948 B free, 412 B above the floor: anything that could tip it over in the merge with master.
6. The tests: do they test the claims, and would they fail if the behaviour broke?

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/slr-*`. A `make check test` run of the last job may still be going (pid 621236): leave it.

## Report

`docs/reports/settings-link-review.md`, at most 30 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

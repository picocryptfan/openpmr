# settings-move-6-review: review of settings-move-6 (CW decoder and FM) before it merges

Agent: pmr171-dev, Opus xhigh (review; FM deviation, TX tone and tone burst change what is sent). Call budget 24, hard: keep the last 6 for the report. Written 06 Dec 2026 13:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move-6`, worktree `/home/user/Work/pmr171-wt/settings-move-6`: main `ddf2ac66..6c14feba`, fork `74a4c5e4..ca4e1b2f`. Its brief is `docs/briefs/settings-move-6.md`, its report `docs/reports/settings-move-6.md`. Read the diffs, not whole files.

Look hardest at:
1. The FM rows that change what is sent (deviation, TX tone, tone burst): the TX flag, refused while transmitting or with a PTT asked for on the page and over the link; the FM panel's kept cases (`mode_items`) and the new setters agreeing on range, steps and store; the tone tables the same as UHSDR's (CTCSS and DCS values, burst frequency).
2. The CW decoder, FM squelch and FM RX tone setters: side effects kept, the same range, default, step and store id.
3. The tests: the new panelsim counts and host checks, and item 1's throwaway run: would each fail if its side effect were dropped?
4. Room: bank 1 70,328 B free, sectors 8-9 42,099 B: anything that changes these in the merge with master (which has `settings-move-5` merged).

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`; others may be building, it queues). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm6r-*`.

## Report

`docs/reports/settings-move-6-review.md`, at most 25 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

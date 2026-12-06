# settings-move-7-review: review of settings-move-7 (int32 table fields, CW threshold, FT8, Olivia, decoder, WeFax, FM follow-ups) before it merges

Agent: pmr171-dev, Opus xhigh (review; the table's field types change for every row, and three rows carry the TX flag). Call budget 26, hard: keep the last 6 for the report. Written 06 Dec 2026 13:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move-7`, worktree `/home/user/Work/pmr171-wt/settings-move-7`: main `68a33301..4e6e9ba2`, fork `ca4e1b2f..15442d0e`. Its brief is `docs/briefs/settings-move-7.md`, its report `docs/reports/settings-move-7.md`. Read the diffs, not whole files.

Look hardest at:
1. The table's lo, hi and step widened to int32: every reader updated (the page's edit and clamp, the link's SET_DESC / SETTING / SET_VALUE / SET_STEP, menuwalk, the web app's decoding if the wire changed, panelsim), no sign or width mix-up left (an int16 cast, a %d with a long, a step multiply that overflows), and the link's wire format unchanged or, if changed, versioned and documented in `docs/protocol.md`.
2. The moved rows (CW threshold, FT8 and its watchdog, Olivia's pair and centre, the text decoder, WeFax): each setter against the UHSDR case or our module's setter it replaces, side effects kept, same range, default, step and store id; the TX flag on the FT8 watchdog and Olivia's pair and centre (right? and anything else that changes what is sent?).
3. The three FM follow-ups (the burst check, the CTCSS stubs, "no tone"): right.
4. The tests: test_menuwalk's id 669 change; the panelsim burst and CTCSS checks never shown failing: would they fail if their side effect were dropped?
5. Room: bank 1 71,024 B free, sectors 8-9 39,011 B: anything that changes these in the merge with master (which has `settings-move-6` and the test.5 release name merged).

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`; a merge check may be building, it queues). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm7r-*`.

## Report

`docs/reports/settings-move-7-review.md`, at most 25 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

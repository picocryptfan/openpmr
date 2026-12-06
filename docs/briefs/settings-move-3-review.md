# settings-move-3-review: review of settings-move-3 (the review fixes and Receive part 1) before it merges

Agent: pmr171-dev, Opus xhigh (review; VOX arming in TX and the TX gains). Call budget 30, hard: keep the last 6 for the report. Written 06 Dec 2026 10:43 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move-3`, worktree `/home/user/Work/pmr171-wt/settings-move-3`: main `63af2b1a..HEAD` (the coordinator's menuwalk pins are 3904da56), fork `3689e039..9231cba7`. Its brief is `docs/briefs/settings-move-3.md`, its report `docs/reports/settings-move-3.md`, the previous review `docs/reports/settings-move-2-review.md` (findings 2-10, the ones this job fixes). Read the diffs, not whole files. Panelsim passed 74/74 on 23bdbd08 after the job ended (the coordinator's run); no build has run on the final commits (the merge check will).

Look hardest at:
1. VOX in TX: turning it off or its level down is allowed; arming (off to on, or level 0 to more with VOX on) is refused while transmitting or with a PTT asked for, on the page, over the link and from the mode panel. No path left that arms VOX in TX, and none that refuses turning it off.
2. Line in gain: sets the TX gain of the source picked (USB audio and USB I/Q included) exactly as UHSDR's case did, saved under the same store ids; nothing written while transmitting that UHSDR wouldn't have.
3. The mode panel's `ptt_req` refusal and the CAT mic gain clamp (findings 7 and 8): right, and no other path missed. They have no host test: say whether one is cheap.
4. Receive part 1 (AGC, AGC threshold, NB level, NB time, NR strength, NR type, LMS gain, notch width): each setter against the UHSDR case it replaces, side effects kept, same range, default and step, same store id; the kept NR type and notch width cases still right for the mode panel.
5. The tests: none was shown failing before its fix. For each new test (panelsim's counts, test_settings, the node V1 alias test), would it fail if its behaviour broke?
6. Bank 1: 67,868 B free after part 1 (measured on the working tree): anything that could tip it below 64 KB in the merge with master (master has `settings-move-2` merged).

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`; a merge check may be building, it queues). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm3r-*`.

## Report

`docs/reports/settings-move-3-review.md`, at most 30 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

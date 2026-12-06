# settings-move-5-review: review of settings-move-5 (the RX filter model's names, four minor fixes, Modes: CW) before it merges

Agent: pmr171-dev, Opus xhigh (review). Call budget 26, hard: keep the last 6 for the report. Written 06 Dec 2026 12:36 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move-5`, worktree `/home/user/Work/pmr171-wt/settings-move-5`: main `1110cc4a..c9e125f4` (it merges `origin/flash-room-2`, already reviewed: skip `firmware/js8/` and `tools/js8/`), fork `4e68929e..74a4c5e4`. Its brief is `docs/briefs/settings-move-5.md`, its report `docs/reports/settings-move-5.md`. Read the diffs, not whole files.

Look hardest at:
1. The RX filter model's names from `Pmr171_ModelName` through `st_model_name`: right for every model id and board variant the fork knows, an unknown id handled, nothing hard-coded to the PMR-171, the choice count and the stored value unchanged; the link's SET_DESC and SET_TEXT give the same names.
2. The CW rows (7): each setter against the UHSDR case it replaces, side effects kept (the keyer, sidetone, break-in timing, the CW filters), the same range, default and step and store id; none applied mid-transmission that UHSDR wouldn't have; TX flags where a row changes what is sent.
3. The four minor fixes (`tx_ids`, `test_menuwalk`'s NULL entry, the unused edge tables, the SetEdges CW check): right and complete.
4. The tests: the new panelsim checks were never shown failing; would each fail if its side effect were dropped?
5. Room: bank 1 70,188 B free, sectors 8-9 44,643 B: anything that changes these in the merge with master.

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`; others may be building, it queues). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm5r-*`.

## Report

`docs/reports/settings-move-5-review.md`, at most 25 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

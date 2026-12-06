# settings-move-4-review: review of settings-move-4 (Receive part 2) before it merges

Agent: pmr171-dev, Opus xhigh (review; the receive edges, band pull and the RX filter model set the radio's filters). Call budget 26, hard: keep the last 6 for the report. Written 06 Dec 2026 11:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move-4`, worktree `/home/user/Work/pmr171-wt/settings-move-4`: main `e63f5673..44576384`, fork `9231cba7..47b1e18a`. Its brief is `docs/briefs/settings-move-4.md`, its report `docs/reports/settings-move-4.md`. Read the diffs, not whole files. Its base, `settings-move-3`, is getting its own review's fixes on its branch (VOX, line in gain, NR strength, `RowSetLink`): leave those to that branch, but say if this branch's changes will conflict with them.

Look hardest at:
1. Each moved setter (SSB and CW edges, band pull, keep out-of-band, RX filter model) against the UHSDR case it replaces: every side effect kept (filters rebuilt, the receive path reset, the tune limits re-read), the same range, default and step, the same store id; no change applied while transmitting that UHSDR wouldn't have; the RX filter model's choices keyed by the model id and board variant, never hard-coded to the PMR-171.
2. The removed cases (none kept): nothing else called them (the mode panel, CAT, the oproto menu ids, `web/settings.js`'s V1 map, the CLI in `pmr171/`, panelsim); `tx_ids` still listing `CONFIG_PMR171_RFPATH_MODEL`, which is dead.
3. The tests: the new panelsim counts were never shown failing; would each fail if its side effect were dropped?
4. Room: bank 1 68,180 B free, sectors 8-9 6,896 B: anything in the merge with master and `settings-move-3` that changes these.

## Leave alone

Don't change code: findings only. No builds unless one is needed to settle a finding (then one, through `tools/build-uhsdr.sh`; another job may be building, it queues). No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm4r-*`.

## Report

`docs/reports/settings-move-4-review.md`, at most 25 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

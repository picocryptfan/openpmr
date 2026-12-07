# settings-move-8-review: review of settings-move-8 (FreeDV, CW practice and break-in, the FT8 station text row and the knob text entry) before it merges

Agent: pmr171-dev, Opus xhigh (review; new UI code on the radio and a new row kind over the link). Call budget 28, hard: keep the last 6 for the report. Written 06 Dec 2026 14:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What to review

Branch `settings-move-8`, worktree `/home/user/Work/pmr171-wt/settings-move-8`: main `08529a83..a465452b`, fork `15442d0e..5a156c3a`. Its brief is `docs/briefs/settings-move-8.md`, its report `docs/reports/settings-move-8.md`. Read the diffs, not whole files.

Look hardest at:
1. The text entry and the text row kind: buffer lengths checked everywhere (the page's edit buffer, the store's string, the link's SET_TEXT or the new message, the web app's page), a string never left without its terminator, characters limited to what the FT8 station field allows, hold-to-undo restoring the old text, and the link's wire format documented in `docs/protocol.md` (versioned if it changed).
2. FreeDV (mode, squelch, level), CW practice and CW break-in (read only): each setter against the UHSDR case it replaces, side effects kept, same range, default, step and store id; TX flags where a row changes what is sent (FreeDV mode? CW practice?).
3. The layout check: the job saw 3 FAIL lines (load address 0, no vector table, VTOR missing) it didn't compare with the base. Build `firmware-pmr171` once (`tools/build-uhsdr.sh`; it queues on a lock) and run `tools/check-pmr171-layout.sh` on its ELF: do they show, and is it this branch or how it was run?
4. Bank 1: 70,516 B free, 508 B under the job's floor (71,024 B) but above the 64 KB rule: what took it (the text entry?), and the cheapest way back (code to sectors 8-9 isn't allowed: only read-only tables).
5. The tests: the new text-entry host test and panelsim scene: would they fail if the behaviour broke?

## Leave alone

Don't change code: findings only. One build at most, as in item 3. No device, no `openocd`, no USB serial port. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm8r-*`. Delete the build folder you make when done.

## Report

`docs/reports/settings-move-8-review.md`, at most 25 lines: each finding with `file:line`, what goes wrong and when, severity (blocks the merge, fix soon, minor), and the fix in a line; the layout result; then a verdict: merge, merge after fixes, or not. Commit it alone on the branch and push. Hand back at most 4 lines.

# settings-move-3-fix: the review's four findings on settings-move-3

Agent: pmr171-dev, Opus high (VOX arming in TX and the TX gains). Call budget 28, hard: 4 for reading, 14 for the fixes and tests, 10 for the checks and the report. Run times: a build 3-6 min (builds queue on a lock), panelsim about 8 min on a busy machine. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 10:50 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never hand back with a run of yours still going: wait for it or stop it by its process group, and give its result.

## What to do

Worktree `/home/user/Work/pmr171-wt/settings-move-3`, branch `settings-move-3` in both repositories (main 499c0dac, fork 9231cba7). Read `docs/reports/settings-move-3-review.md` (findings 1-4, with file and line) and only the ranges it names.

1. **Finding 1 (blocks the merge)**: over the link, as on the radio's page, turning VOX off or its level down while transmitting or with a PTT asked for is allowed, and arming it (off to on, or level 0 to more with VOX on) is refused with the TX reason. The link's `row_change` / `mw_row_value` must not refuse VOX before the glue's own check runs (for example: VOX loses `ST_F_TX` and the glue's check is the one that refuses; keep the row shown as TX-related on the page if that's cheap). A host test through the link path (`test_menuwalk` or the link's tests), and update `test_settings`' pinned set of TX rows.
2. **Finding 2**: line in gain shows and sets the TX gain of the source picked when it isn't the mic (line left or right, USB audio, USB I/Q), as UHSDR's case did, and leaves the other sources' gains alone; with the mic picked, say in the report what it shows and sets, and keep it as UHSDR had it. A panelsim set count or host test that fails if it writes line left with USB audio picked.
3. **Findings 3 and 4**: NR strength back to UHSDR's range and steps (lo 1; or keep 0-200/5 only if UHSDR's steps can't be had cheaply, and say so in its help), with `test_settings` updated; `tx = r && row < ST_ROWS && refused == busy` in `RowSetLink`.

For each new test, show it fails with its fix reverted (say which). TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are; the SWR trip and every protection hold.

## Leave alone

Everything outside these findings. Another job (`settings-move-4`) is moving the Receive part 2 and Modes rows from this branch's base: don't touch those rows. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm3f-*`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171` and `tools/check-pmr171-layout.sh` on its ELF: warnings 37, no bool order FAIL, bank 1 free stated (at or above 67,868 B).
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts, on your final code.
- The host tests you touch, by name (`make -s -C firmware build/test_settings build/test_menuwalk` and the link's tests if touched; run each), through `tools/capped.sh`.

Commit and push after each fix, in both repositories where both change.

## Report

Add a "Fixes" section of at most 10 lines to `docs/reports/settings-move-3-review.md`: each finding, the fix, the test and whether it failed with the fix reverted, the checks with results. Commit it alone, push both branches. Hand back at most 4 lines.

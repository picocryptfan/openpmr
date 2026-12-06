# settings-move-5: the review's fix-soon, then Modes and the groups after it

Agent: pmr171-dev, Opus high (code in the image). Call budget 60, hard: 6 for reading, 8 for item 1, 34 for item 2, 12 for item 3, the checks and the report. Run times: a build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 8 min on a busy machine. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 11:56 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never hand back with a run of yours still going: wait for it or stop it by its process group, and give its result.

## Why

The owner wants one Settings app that takes the whole screen, with every setting this radio uses, and UHSDR's menu gone. The design is `docs/settings-app.md` (§1 groups 5 onward, §2, §5, §6 job 3). Display, Sound, Transmit and Receive are in (`docs/reports/settings-move-4.md` and the reports before it; reviews `docs/reports/settings-move-*-review.md`). Room was the limit: `flash-room-2` (`docs/reports/flash-room-2.md`, being merged to master now) frees about 39 KB of sectors 8-9.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-5`, branch `settings-move-5` in both repositories (main 1110cc4a, fork 4e68929e). First merge `origin/flash-room-2` into your main branch (`git merge --no-ff`; it touches only `firmware/js8/` and `tools/js8/`), build `firmware-pmr171` and state bank 1 and sectors 8-9 free from `tools/check-pmr171-layout.sh`: those are your floors. Read by searching and reading ranges only: `docs/reports/settings-move-4-review.md`, `firmware/settings/`, the glue's `row_get` and `row_set`, panelsim's set scene and stubs, and each setting's UHSDR menu entry and handler case in `ui_menu.c`.

## What to do

1. **settings-move-4-review's fix-soon**: the RX filter model's choices take their names from the fork's model table (`Pmr171_ModelName` or the like), keyed by the model id and board variant, never a name written into `settings.c`; a test that fails if a name is hard-coded. Then its minor findings: `tx_ids`' dead `CONFIG_PMR171_RFPATH_MODEL`, the NULL entry that stops `test_menuwalk`'s `item[]` loop, the unused `pmr171_edge_min`/`_def`, the panelsim check of SetEdges's CW argument.
2. **Group 5 Modes, then 6 Scan, then the next groups in §1's order**, as the budget allows: every §1 row not yet in the table, into it, its setter on UHSDR's own update function with every side effect kept, its UHSDR menu entry and handler case removed in the same commit (a case another caller still uses stays, and you say which), `web/settings.js`'s V1 aliases kept working, panelsim set counts for each side effect, `test_menuwalk`'s pins moved to the table. One commit per group (two if large). Each commit leaves bank 1 at or above its floor and sectors 8-9 at least 8,000 B free.
3. **Docs**: `docs/settings-map.md` and `docs/settings-app.md` brought up to what is in the table now (rows moved, TX flags, ranges as built).

For each new test, show it fails with its behaviour removed (one throwaway edit, reverted; say which). TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are; the SWR trip and every protection hold.

## Leave alone

Calibration data, the EEPROM, the TX policy's rules, the store's format and ids, `tools/swd/`, `pmr171/` unless a test there breaks, `firmware/js8/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm5-*`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171` after each group and `tools/check-pmr171-layout.sh` on its ELF: warnings 37, no bool order FAIL, bank 1 and sectors 8-9 free stated. (The -rx and both builds run in the coordinator's merge check.)
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts, on your final code.
- Only the host tests your change touches, by name (`make -s -C firmware build/test_settings build/test_menuwalk build/test_uiapps`, run each, and any other whose source you touch), through `tools/capped.sh`. The full suite runs in the coordinator's merge check.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-move-5.md`, at most 20 lines: the fixes, the settings moved and UHSDR items removed per group, cases kept and why, bank 1 and sectors 8-9 free after each commit, the tests and the throwaway edit each caught, the checks with results, Next (the groups left). Commit it alone, push both branches. Hand back at most 4 lines.

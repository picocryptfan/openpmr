# settings-move-2: tests for the moved setters, then the Transmit and Receive groups, paid for in bank 1

Agent: pmr171-dev, Opus high (code in the image; group 3 holds TX rows). Call budget 60, hard: 6 for reading, 10 for item 1, 28 for items 2-3, 16 for item 4, the checks and the report. Run times: each build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 5 min, `make check test` 10-25 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 09:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants one Settings app that takes the whole screen, with every setting this radio uses, and UHSDR's menu gone. The design is `docs/settings-app.md` (§1 groups 3 Transmit and 4 Receive, §2, §5, §6 job 3). Part 1 moved Display and Sound (`docs/reports/settings-move.md`); its review (`docs/reports/settings-move-review.md`) says merge, with one finding to fix soon and six minor. The base is `settings-move` acc6f842 / fork 28a54112: bank 1 66,548 B free.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-2`, branch `settings-move-2` in both repositories. Read by searching and reading ranges only: the two review reports above and `docs/reports/settings-link-review.md`'s minor findings, `firmware/settings/`, the glue's `row_get` and `row_set` in `pmr171_uiapps_glue.c`, and each setting's UHSDR menu entry and handler case in `ui_menu.c` by its label or `CONFIG_` name.

## What to do

1. **The review's fix-soon finding first**: tests that fail if a moved setter loses its side effect (Codec_VolumeLineOut, SetProcessingChain, the volume clamp, KeyBeepPrepare and the rest of the 18) or if the TX EQ case's band offset breaks. Show each fails when its side effect is removed (one throwaway edit each, reverted; say which).
2. **Group 3 Transmit**: every §1 row not yet in the table, into it, its setter on UHSDR's own update function with every side effect kept, its UHSDR menu entry and handler case removed in the same commit, `web/settings.js`'s V1 aliases kept working for the items removed, with tests. TX rows carry the TX flag and are refused while transmitting or with a PTT asked for, on the radio and over the link. TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are; the SWR trip and every protection hold.
3. **Group 4 Receive**, the same way, if the budget allows after group 3. One commit per group. Each commit must leave bank 1 at or above 66,548 B free (`tools/check-pmr171-layout.sh`): if a group can't pay for itself, stop at the last that did and say by how much it fell short; never lower the floor.
4. **The minor findings** of both reviews (settings-link-review's five, settings-move-review's six), as many as the budget allows, smallest first; list those left.

## Leave alone

Groups 5 onward, calibration data, the EEPROM, the TX policy's rules, the store's format and ids, `tools/swd/`, `pmr171/` unless a test there breaks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm2-*`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start, and never leave a job behind that commits for you.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` passing on each pmr171 ELF, bank 1 free stated.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts.
- `make -s -C firmware check test` through `tools/capped.sh`, detached: its rc, with the names of any failing (fix any test your change breaks, test_menuwalk's pins included); if it hasn't finished when the budget is spent, say so.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-move-2.md`, at most 20 lines: the tests added and what each caught when broken, the groups done, the settings moved and UHSDR items removed, bank 1 free after each group, the findings fixed and left, the checks with results, Next (the groups left). Commit it alone, push both branches. Hand back at most 4 lines.

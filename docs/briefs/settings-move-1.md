# settings-move-1: the Display and Sound groups moved into the Settings app, paid for in bank 1

Agent: pmr171-dev, Opus high (code in the image). Call budget 55, hard: 6 for reading, 34 for the code and tests, 15 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 5 min, `make check test` 10-25 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 08:36 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants one Settings app that takes the whole screen, with every setting this radio uses, and UHSDR's menu gone ("It doesn't exist unless you know about it. And it includes a ton of stuff we don't need"). The design is `docs/settings-app.md`: §1 (groups 1 Display and 2 Sound), §2, §5, and §6 job 3, of which this is the first part. Jobs 1 and 2 are in (`docs/reports/settings-table.md`, `docs/reports/settings-link.md`, their reviews); the base is `settings-link` aac1c169 / fork 20f6ac20.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move`, branch `settings-move` in both repositories. Read by searching and reading ranges only: `firmware/settings/`, the glue's `row_get` and `row_set` in `pmr171_uiapps_glue.c`, and each setting's UHSDR menu entry and handler case in `uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu.c` by its label or `CONFIG_` name.

## What to do

1. Every §1 row of groups 1 Display and 2 Sound not yet in the table: into the table, its setter on UHSDR's own update function (the same effect as the menu's handler, side effects included), and its UHSDR menu entry and handler case removed in the same commit, with the web app's labels and the version 1 backup aliases (`web/settings.js` `V1`) kept working for the items removed. One commit per group.
2. Bank 1 starts 412 B above the 64 KB floor. Each commit must leave it at or above where it started: measure with `tools/check-pmr171-layout.sh` after each group. If a group can't pay for itself, stop at the last group that did, and say by how much it fell short: never lower the floor.
3. From the settings-link review (`docs/reports/settings-link-review.md`), the minor findings for job 3: SET_DESC past a row's choice count answers ERROR 3, vectors for 0x87-0x89, a TX policy refusal reaches the page with its reason, `docs/protocol.md` brought up to date, a host test for the glue's write path, if the budget allows after item 1.
4. Tests: host tests per kind, a panelsim scene per group, a check that every §1 row of the groups done is in the table. Say whether each new test failed before the code it checks.

TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are.

## Leave alone

Groups 3 onward (later parts), calibration data, the EEPROM, the TX policy, the store's format and ids, `tools/swd/`, `pmr171/` unless a test there breaks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm-*`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start, and never leave a job behind that commits for you.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` passing on each pmr171 ELF, bank 1 free stated.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts.
- `make -s -C firmware check test` through `tools/capped.sh`, detached: its rc, with the names of any failing; if it hasn't finished when the budget is spent, say so.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-move.md`, at most 20 lines: the groups done, the settings moved and the UHSDR items removed, bank 1 free after each group, the tests and whether each failed before, the checks with results, Next (the groups left). Commit it alone, push both branches. Hand back at most 4 lines.

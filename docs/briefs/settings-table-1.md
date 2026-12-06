# settings-table-1: the Settings app's table and its first pages, for the next test build

Agent: pmr171-dev, Opus high (code in the image; the table carries TX Lock, the TX range, Region and the SWR trip). Call budget 50, hard: 6 for reading, 30 for the code and tests, 14 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 5 min, `make check test` 10-25 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 07:01 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants one Settings app that takes the whole screen and is easy to move around in, and every setting reachable from the phone or laptop app too. The design is `docs/settings-app.md` (this branch's base, e0be3610): read §1-§3 and §5, and §6 job 1, which is this job. The owner's questions in its §7 are open; build with the "if you say nothing" answers (tile named "Settings", no reset action, calibration not in this job).

## Start

Worktree `/home/user/Work/pmr171-wt/settings-table`, branch `settings-table` in both repositories (main e0be3610, fork 522b489a). Read by searching and reading ranges only: `firmware/uiapps/` (`ua_rows`, the SET page as it is), `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c`, the store's ids for the 22 SET rows, and how `ui_configuration.c` puts data in `.bank2_ro.config`.

## What to do

§6 job 1 as written: the table in `firmware/settings/` (in sectors 8-9), today's 22 SET rows moved into it with their meaning and defaults unchanged, the group list, the group page, and edits for a list, on/off, a number and an action, with its tests (`test_settings`, `test_uiapps`, panelsim scenes `setgroups`, `setpage`, `setedit`, and `set`'s help walk at 3 lines). Pay for bank 1 as §5 says (`ua_rows`' strings to bank 2). Say in the report whether each new test failed before the code it checks.

TX Lock's default (off; on only in a tester build, `PMR171_TX_LOCK_DEFAULT`), the TX range's default (Filters) and their meaning stay exactly as they are; a test checks them.

## Leave alone

The link and `web/` (job 2), UHSDR's menu entries other than moving `ua_rows`' strings (job 3), the store's format and ids, calibration, the EEPROM, `tools/swd/`, `pmr171/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/st-*`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` passing on each pmr171 ELF. If bank 1 would fall under the 64 KB floor, stop and say by how much: never lower the floor.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count.
- `make -s -C firmware check test` through `tools/capped.sh`, detached: rc 0, with the names of any failing. If it hasn't finished when the budget runs out, say so; don't leave a job behind that commits for you.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-table.md`, at most 20 lines: what was built, bank 1 and sectors 8-9 free before and after, the tests and whether each failed before, the checks with results, Next. Commit it alone, push both branches. Hand back at most 4 lines.

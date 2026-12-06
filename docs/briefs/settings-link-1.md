# settings-link-1: the app's settings page from the radio's own table

Agent: pmr171-dev, Opus high (the link's protocol and the app's settings writes, TX rows included). Call budget 55, hard: 6 for reading, 34 for the code and tests, 15 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 5 min, `make check test` 10-25 min, `node --test web/test/` about 20 s. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 07:52 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants every setting reachable from the phone or laptop app, from one table on the radio, so the two lists never drift. The design is `docs/settings-app.md`: read §3 and §6 job 2, which is this job. Job 1 (`settings-table`, this branch's base f47a2e33 / fork 550d0422) built the table in `firmware/settings/`; its report is `docs/reports/settings-table.md` and its review `docs/reports/settings-table-review.md`.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-link`, branch `settings-link` in both repositories. Read by searching and reading ranges only: `firmware/settings/`, `firmware/menuwalk/`, the settings messages in `docs/protocol.md` and `firmware/oproto/`, `web/settings.js` (`PAGES`) and its tests, and the glue that answers the settings messages in `pmr171_oproto_glue.c`.

## What to do

1. §6 job 2 as written: menuwalk over the table and UHSDR's remaining tree, the stable ids (0x4000 plus the store id), capability bit 29, kind 6, SET_DESC and SET_TEXT, `docs/protocol.md`; the web app builds its settings page from them and drops `PAGES`; the backup keys by id; the duplicate UHSDR menu items of the SET rows go. A setting the link writes takes the same checks as on the radio: the TX rows refused while transmitting or PTT is asked for, values clamped to the table's range.
2. From the review, small: finding 3 (a loop in `test_settings` over every row's store id, range, `mul`, reverse and zero text against `ui_configuration.h`), finding 5 (on the Transmit page, redraw the Region row when TX range changes).
3. Tests: host `test_menuwalk` and the link's tests (the new messages, a client's longest payload of 64), the web app's tests. Say whether each new test failed before the code it checks.

TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are.

## Leave alone

The radio's pages beyond finding 5 (job 3), the store's format and ids, calibration, the EEPROM, `tools/swd/`, `pmr171/` unless a test there breaks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up (the runner call on the radio in the design is the coordinator's). Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sl-*`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start, and never leave a job behind that commits for you.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` passing on each pmr171 ELF. If bank 1 would fall under the 64 KB floor, stop and say by how much: never lower the floor.
- `node --test web/test/` and `node tools/web-smoke.js $CLAUDE_JOB_DIR/tmp/sl-smoke` through `tools/capped.sh`: rc 0, no FAIL.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, with the count.
- `make -s -C firmware check test` through `tools/capped.sh`, detached: its rc, with the names of any failing.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-link.md`, at most 20 lines: what was built, the messages, bank 1 free before and after, the tests and whether each failed before, the checks with results, a one-line device check for the coordinator, Next. Commit it alone, push both branches. Hand back at most 4 lines.

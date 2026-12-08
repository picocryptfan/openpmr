# settings-g89: settings groups 8 (Links) and 9 (Radio) into the table, their UHSDR menu entries out

Agent: pmr171-dev, Opus high (code in the image). Call budget 60, hard: 8 for reading, 34 for the rows and their tests, 18 for the checks and the report. Run times: a build 3-6 min (builds queue on a lock; a merge check may hold it), panelsim 10-20 min, the host tests you touch a few minutes. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Written 8 Dec 2026 02:10 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants one Settings app with every setting the radio uses and UHSDR's menu gone ("purge or rewrite every piece of the old firmware"). `docs/settings-app.md` §1 is the design; `docs/legacy-purge-next.md` §2 lists what is left. This job is its first move: groups 8 and 9. Groups 7, 10 and 11 and `menu-out` come after.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-g89`, branch `settings-g89` in both repositories (main ce7f6d67, fork 52334aa3, both `integ-8`). Read by search and ranges only: `docs/legacy-purge-next.md` §2, `docs/settings-app.md` §1 groups 8 and 9, `docs/reports/settings-move-9.md`, `firmware/settings/`, the glue's `row_get` and `row_set`, panelsim's set scenes, and each setting's UHSDR menu entry and handler case in `ui_menu.c`.

## What to do

Rows: group 8, USB/SDR 436, RS-232 CAT 438, PTT by virtual RTS (`CONFIG_CAT_PTT_RTS`: find its store id); group 9, FAN-EN-TEMP 498, FAN-AUTO 499, tuner on 566, auto 567, SWR accepted 568, time 569, steps 570, state 571 (info), low voltage on/off and threshold (`LOW_POWER_CONFIG` 387, bit fields: two rows over one id, each changing only its own bits).

Each row into the table with its help text, its setter on UHSDR's own update function (or our module's) with every side effect kept, its UHSDR menu entry and handler case out in the same commit (a case another caller still uses stays, and you say which), `web/settings.js`'s V1 aliases kept working, a panelsim set check for each side effect, `test_menuwalk`'s pins moved to the table. One commit per group. For each new test, show it fails with its behaviour removed (say which edit). Store ids and the store format stay as they are.

The radio's own tuner stays held off ("Tune held off: relays untested"): its rows set values only and never start a tune; tuner rows carry the TX flag. TX Lock's default and the TX range's default stay exactly as they are; the SWR trip and every protection hold.

## Leave alone

Other jobs run beside you: `app-aprs`, `scope-draw`, `store-v2-tests` (the store, `uhsdr_flash.c`, `firmware/chanstore/`). Stay out of their files; group 7's APRS and GPS rows are not yours. Calibration data, the EEPROM, the TX policy's rules, `tools/swd/`, `firmware/js8/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/sg89-*`. Every run through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171` on your last code commit: rc 0, warnings at most 36, no bool order FAIL, layout ok, bank 1 free stated (floor 65,536 B). ELF to `/home/user/Work/pmr171-open-source/build/flash/settings-g89-<fork hash>.elf`, checked to exist.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py`, `node --test web/test/` and `make -s -C firmware check test`: rc 0 with counts, on your final code.

Commit and push after each step, in both repositories where both change. Report `docs/reports/settings-g89.md`, at most 25 lines: rows moved, cases removed and kept, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

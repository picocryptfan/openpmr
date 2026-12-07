# settings-move-8: the last Modes rows (FreeDV, FT8 station text, CW practice and break-in), then group 7 onward

Agent: pmr171-dev, Opus high (code in the image). Call budget 60, hard: 5 for reading, 20 for item 1, 23 for item 2, 12 for the checks and the report. Run times: a build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 8 min on a busy machine. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 13:46 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never hand back with a run of yours still going: wait for it or stop it by its process group, and give its result.

## Why

The owner wants one Settings app that takes the whole screen, with every setting this radio uses, and UHSDR's menu gone. The design is `docs/settings-app.md` (§1 group 5 Modes and groups 7 onward; group 6 is in). `settings-move-7` (`docs/reports/settings-move-7.md`) widened the table's fields to int32 and moved the CW threshold, FT8, Olivia, the text decoder and WeFax; it is under review now, and any fixes land on its branch (the coordinator merges them): don't touch those rows or the table's field types.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-8`, branch `settings-move-8` in both repositories (main 5fcf649d, fork 15442d0e). Floors: bank 1 71,024 B free, sectors 8-9 at least 8,000 B free (39,011 B now). Read by searching and reading ranges only: `docs/reports/settings-move-7.md` (its Next), `firmware/settings/`, the glue's `row_get` and `row_set`, panelsim's set scene and stubs, and each setting's UHSDR menu entry and handler case in `ui_menu.c`.

## What to do

1. **FreeDV** (submode, squelch on, level), **CW practice and break-in**, and **the FT8 station text** row: a text row needs the table's text kind and the page's text entry (`docs/settings-app.md` §2 and §6 job 3: "text entry and the popup list"); build the smallest text entry that fits the design (the knob picks characters, ▶ moves on, hold to undo), with a host test and a panelsim scene. One commit per family.
2. **Group 7 Position and time, then the groups after it in §1's order**, as the budget allows: every row not yet in the table, into it, its setter on UHSDR's own update function (or our module's, for our own modes) with every side effect kept, its UHSDR menu entry and handler case removed in the same commit (a case another caller still uses stays, and you say which), `web/settings.js`'s V1 aliases kept working, panelsim set counts for each side effect, `test_menuwalk`'s pins moved to the table. One commit per mode family or group. Each commit leaves bank 1 at or above its floor and sectors 8-9 at least 8,000 B free. For each new test, show it fails with its behaviour removed (say which edit).

TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are; the SWR trip and every protection hold. Rows that change what is sent carry the TX flag.

## Leave alone

Calibration data, the EEPROM, the TX policy's rules, the store's format and ids, `tools/swd/`, `pmr171/` unless a test there breaks, `firmware/js8/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm8-*`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171` after each commit that changes the image and `tools/check-pmr171-layout.sh` on its ELF: warnings 37, no bool order FAIL, bank 1 and sectors 8-9 free stated. (The -rx and both builds run in the coordinator's merge check.)
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts, on your final code.
- Only the host tests your change touches, by name (`make -s -C firmware build/test_settings build/test_menuwalk build/test_uiapps`, run each, and any other whose source you touch), through `tools/capped.sh`. The full suite runs in the coordinator's merge check.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-move-8.md`, at most 20 lines: the text entry, the settings moved and UHSDR items removed per commit, cases kept and why, bank 1 and sectors 8-9 free after each commit, the tests and the edit each caught, the checks with results, Next (the groups left). Commit it alone, push both branches. Hand back at most 4 lines.

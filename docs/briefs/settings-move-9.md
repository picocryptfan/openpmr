# settings-move-9: the text row finished (web page, length, scene), bank 1 back, then group 7 onward

Agent: pmr171-dev, Opus high (code in the image). Call budget 60, hard: 5 for reading, 22 for item 1, 21 for item 2, 12 for the checks and the report. Run times: a build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 8 min on a busy machine. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 14:28 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never hand back with a run of yours still going: wait for it or stop it by its process group, and give its result.

## Why

The owner wants one Settings app that takes the whole screen, with every setting this radio uses, and UHSDR's menu gone. The design is `docs/settings-app.md` (§1 group 5 Modes and groups 7 onward; group 6 is in). `settings-move-8` (`docs/reports/settings-move-8.md`) moved FreeDV, CW practice and break-in and added the first text row (the FT8 station) with a knob text entry; its review (`docs/reports/settings-move-8-review.md`) says merge, with four things to fix soon, which are item 1 here.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-9`, branch `settings-move-9` in both repositories (main d5d487d8, fork 6303c406). Floors: bank 1 back to at least 71,024 B free by your last commit (70,516 B now), sectors 8-9 at least 8,000 B free. Read by searching and reading ranges only: `docs/reports/settings-move-8.md` (its Next) and `docs/reports/settings-move-8-review.md`, `firmware/settings/`, the glue's `row_get` and `row_set`, panelsim's set scene and stubs, and each setting's UHSDR menu entry and handler case in `ui_menu.c`.

## What to do

1. **The part 8 review's fix-soon items**: the web app's Settings page gets a text control for kind 6 (and the demo radio a text row to test it against), with node tests; `mw_row_text` takes the row's own length (16 for the FT8 station), and a longer text gets ERROR 3 on the link, with a test, and `docs/protocol.md`'s SET_TEXT line says so; the panelsim "settext" scene gets its box manifest, so it checks the layout, not only that it draws; bank 1 back to at least 71,024 B free (the review's cheapest ways: the glue's two messages to sectors 8-9 as read-only strings, and more UHSDR cases out). Then the part 7 review's two left: the FM RX tone's "no tone" acts as off in receive, with a test; panelsim's CTCSS check resets its saved values first.
2. **Group 7 Position and time, then the groups after it in §1's order**, as the budget allows: every row not yet in the table, into it, its setter on UHSDR's own update function (or our module's, for our own modes) with every side effect kept, its UHSDR menu entry and handler case removed in the same commit (a case another caller still uses stays, and you say which), `web/settings.js`'s V1 aliases kept working, panelsim set counts for each side effect, `test_menuwalk`'s pins moved to the table. One commit per mode family or group. Each commit leaves bank 1 at or above its floor and sectors 8-9 at least 8,000 B free. For each new test, show it fails with its behaviour removed (say which edit).

TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are; the SWR trip and every protection hold. Rows that change what is sent carry the TX flag.

## Leave alone

Calibration data, the EEPROM, the TX policy's rules, the store's format and ids, `tools/swd/`, `pmr171/` unless a test there breaks, `firmware/js8/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm9-*`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171` after each commit that changes the image and `tools/check-pmr171-layout.sh` on its ELF: warnings 37, no bool order FAIL, bank 1 and sectors 8-9 free stated. (The -rx and both builds run in the coordinator's merge check.)
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts, on your final code.
- Only the host tests your change touches, by name (`make -s -C firmware build/test_settings build/test_menuwalk build/test_uiapps`, run each, and any other whose source you touch), through `tools/capped.sh`. The full suite runs in the coordinator's merge check.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-move-9.md`, at most 20 lines: the fixes, the settings moved and UHSDR items removed per commit, cases kept and why, bank 1 and sectors 8-9 free after each commit, the tests and the edit each caught, the checks with results, Next (the groups left). Commit it alone, push both branches. Hand back at most 4 lines.

# settings-g7-10: settings groups 7 (Position and time) and 10 (Crypt and hopping) into the table, their UHSDR menu entries out

Agent: pmr171-dev, Opus high (code in the image; crypt and hop rows). Call budget 55, hard: 8 for reading, 35 for the rows and their tests, 12 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants one Settings app with every setting the radio uses and UHSDR's menu gone ("purge or rewrite every piece of the old firmware"). `docs/settings-app.md` §1 is the design; `docs/legacy-purge-next.md` §2 lists what is left. settings-g89 did groups 8 and 9; this job does 7 and 10; group 11 and `menu-out` come after.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-g7-10`, branch `settings-g7-10` in both repositories (main 560f1bde, fork 811c603f: test.8's commits). Read by search and ranges only: `docs/legacy-purge-next.md` §2, `docs/settings-app.md` §1 groups 7 and 10, `docs/reports/settings-g89.md` (how g89 did it), `firmware/settings/`, the glue's `row_get` and `row_set`, panelsim's set scenes, and each setting's UHSDR menu entry and handler case in `ui_menu.c`.

## What to do

Rows: group 7, GPS 541, GPS clock 542, grid 543, APRS beacon 544, SSID 545, path 546, symbol 547, KISS TNC 548; group 10, crypt 619, key slot 620, receive 621, own id 622, target id 623, hop 624, set 625, start 626, end 628, step 630, first 631, last 632, rate 633, pattern 634, time 635, hold 636. GPS FIX, SAT TRACK and SAT LIST (no store id) are group 11's job: leave them.

Each row into the table with its help text, its setter on UHSDR's own update function (or our module's) with every side effect kept, its UHSDR menu entry and handler case out in the same commit (a case another caller still uses stays, and you say which), `web/settings.js`'s V1 aliases kept working, a panelsim set check for each side effect, `test_menuwalk`'s pins moved to the table. One commit per group. For each new test, show it fails with its behaviour removed (say which edit). Store ids and the store format stay as they are. Key material is never shown on screen or over the link beyond what today's code shows; the key slot row selects a slot, never prints a key. Stock features (encryption, hopping) are kept as they work today; no legal commentary anywhere.

TX Lock's default and the TX range's default stay exactly as they are; every protection holds. Bank 1 is 67,420 B free on the base (floor 65,536 B): say the free space after each group; if a group would go under the floor, stop and say so.

## Leave alone

Other jobs run beside you: `js8-hb` (`firmware/js8/`), `store-v2` (the store, `uhsdr_flash.c`, `firmware/chanstore/`, `tools/swd/`). Stay out of their files. Calibration data, the EEPROM, the TX policy's rules. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/sg710-*`. Every run through `tools/capped.sh`.

## Checks

Yours: `tools/build-uhsdr.sh firmware-pmr171` on your last code commit (rc 0, warnings at most 36, layout ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/settings-g7-10-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, `test_uiapps`, `node --test web/test/`. The whole panelsim and `make check test` are run by the coordinator after you hand back. Commit and push after each step, in both repositories where both change. Report `docs/reports/settings-g7-10.md`, at most 20 lines: rows moved, cases removed and kept, tests and whether each failed before, checks with counts, the ELF, bank 1 free, Next. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.

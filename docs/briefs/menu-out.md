# menu-out: UHSDR's menu out of the image

Agent: pmr171-dev, Opus high (code in the image, key and link paths). Call budget 65, hard: 10 for reading, 40 for the removal and its tests, 15 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. An xhigh review follows your work.

## Why

The owner: "we really need to purge or rewrite every piece of the old firmware so it doesnt keep coming up and giving us problems." Every setting the radio uses is now in the Settings table (settings-g89, settings-g7-10, settings-g11, settings-time; `tools/settings-rows-check.py` passes in `make check`). UHSDR's menu is the last copy.

## Start

Worktree `/home/user/Work/pmr171-wt/menu-out`, branch `menu-out` in both repositories (main 0646a4b4, fork 5f0570ab: settings-g7-10's heads). Read `docs/legacy-purge-next.md` §2 (the `menu-out` line), `docs/reports/settings-g7-10.md` (the list left for menu-out: 273 entries), `docs/legacy-purge-plan.md` on the guard (search "guard"), then by grep and ranges the callers the plan names.

## What to do

- Hold MENU then 0 (UHSDR's menu) goes; MENU's short and hold keep what they do today.
- `ui_menu.c`, `ui_menu_internal.c`, `ui_menu_structure.c` and the tree in `pmr171_menu_glue.c` compiled out of the PMR-171 image; their callers in `ui_driver.c` (16), `ui_spectrum.c` (7), `pmr171_menu_glue.c` (7), `pmr171_uikeys_glue.c` (2), `pmr171_cat_glue.c` (1) moved to the table or removed, each one named in the report with which.
- A setting with no row in the table keeps the value it has in the store and the default it has today: nothing a user saved changes, and nothing's behaviour changes because its menu entry went. Say any setting whose value something still reads but no row sets.
- `test_menuwalk` walks the table only; the menu's `ts.Layout` geometry goes; the descriptor tables go on the link-check guard so they can't come back.
- The link's MENU_READ (and any other link command that read the menu) answers from the table, with `web/settings.js`'s V1 aliases still working; its test passes.

TX Lock's default and the TX range's default stay exactly as they are; every protection holds. Store ids and the store format stay as they are.

## Leave alone

Other jobs run beside you: `js8-hb`, `store-v2`. Stay out of their files. Calibration data, the EEPROM, the TX policy's rules. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/mo-*`. Every run through `tools/capped.sh`.

## Checks

Yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36 read from the build log's own count, layout ok, guard ok, bank 1 free stated against 68,808 B before; ELF to `/home/user/Work/pmr171-open-source/build/flash/menu-out-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, `test_uiapps`, the link's MENU_READ test, `node --test web/test/`, the rows check. The whole panelsim and `make check test` are run by the coordinator after you hand back. Commit and push after each step, in both repositories where both change. Report `docs/reports/menu-out.md`, at most 25 lines: what went, each caller and where it went, settings with no row that something reads, tests and whether each failed before, checks with counts, the ELF, bank 1 free, what the owner should try on the radio. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.

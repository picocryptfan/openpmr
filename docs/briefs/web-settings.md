# web-settings: every radio setting reachable from the web app

Agent: pmr171-dev, Opus high (code that changes the radio's settings). Call budget 34, hard: about 6 for reading, 16 for the code and tests, 6 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 09:44 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/web-settings`, branch `web-settings` in both repositories (main d000127, fork f124df22). Read `docs/protocol.md` lines 70-90 (SET_GET 0x83, SETTING 0x84, SET_STEP 0x85, SET_VALUE 0x86), `web/settings.js` and `web/settings-ui.js`, and search (don't read whole) the radio's own settings: the SET page's rows and the mode settings panels in `firmware/uikeys/uikeys.c` (`uk_panel_t`, `UK_SRC_MENU`), and the menu ids the fork adds (`grep -n "id 5[0-9][0-9]\|MENU_.*PMR171" uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.h` or where `settings-fork` put them: `docs/reports/settings-fork.md`).

## Why

The owner's measure of done (29 Nov 2026): "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application". Since the web app's settings page was written, the radio gained the SET page (brightness to clock), each mode's settings (CW keyer, RTTY, PSK, FT8, JS8, FreeDV), the scan settings, the five screen layouts and the Modes list's ticks.

## What to do

1. **The table:** `docs/settings-map.md`: every setting on the radio (the SET page, each mode's settings, scan, layout, the Modes list's ticks, the UHSDR menu items our screens show), its item id if it has one, and whether the web app reads and writes it today. One row each, short.
2. **The web app:** every setting with an item id gets its place in the web app's settings page, grouped as the radio groups them (the SET page, then per mode), read with SET_GET and written with SET_VALUE or SET_STEP; a value the radio refuses shows as the radio stored it. Node tests in `web/test/` for the new groups against the demo or a stub link (no radio).
3. **Settings with no item id:** list them in the table with what giving one would take (the fork's menu table, `firmware/`'s host side); give them ids only where it's a table entry and a host test, not new glue. Never change TX lock's default (off) or the TX range's default (filters), and keep every protection as it is.

## Leave alone

The radio's screens and `pmr171_uikeys_glue.c`, `pmr171_uimodes_glue.c` (`set-fix` is working there), the keys and their map, `tools/panelsim/`, `docs/screen-mockup.html`; the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT. Never the serial EEPROM or flash sectors 0, 14 or 15. No USB serial port opened, no device. Commit nothing from `vendor/` or `swd/`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ws-*`.

## Checks

`timeout 300 node --test web/test/` all pass; if `firmware/` changed, the host tests by name, and `make -s -C firmware check test` once at the end after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` (detached, waited with `timeout 590 tail --pid`). No ARM build: the coordinator runs it in the merge check. Write each checks line only from a finished log. Leave no process running.

## Report

`docs/reports/web-settings.md`, at most 25 lines: the count of settings and how many the web app reaches before and after, each item with commits and tests (by name, with counts), the settings with no id, Next. Branch pushed in both repositories. Hand back at most 5 lines.

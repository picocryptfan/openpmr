# settings-ids: the radio settings the web app can't reach get item ids

Agent: pmr171-dev, Opus high (code that changes the radio's settings). Call budget 34, hard: about 5 for reading, 18 for the code and tests, 6 for the checks, the last 5 for the report. Items in priority order; stop an item that grows past 7 calls and put it in Next. Written 2 Dec 2026 10:44 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-ids`, branch `settings-ids` in both repositories (main and fork from the trunks with `web-settings` and `set-fix` merged). Read `docs/settings-map.md` (its rows marked "no" and the section "Giving the rest an id") and `docs/reports/web-settings.md`, then search (don't read whole) one existing PMR-171 menu row end to end as the pattern: its `CONFIG_PMR171_*` value, its row in `ui_menu_structure.c`, its case in `UiMenu_UpdateItem`, and how `web/settings.js` matches it by label.

## Why

The owner's measure (29 Nov 2026): "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application". Ten of the radio's 40 settings have no item id, so the web app can't reach them.

## What to do

1. **Key labels, linked view, apps shown, clock:** each a `CONFIG_PMR171_*` value, a menu row and a `UiMenu_UpdateItem` case stepping the same variable the SET page uses, so a change from either side shows on the other. Host test per setting that the SET row and the menu row agree (range, text).
2. **Tuning step:** the same, with `uikeys`' step table as its list.
3. **FM squelch:** if UHSDR's menu already has the value rxpanel's RXP_SQL sets, map the row to it (no new value); else as item 1.
4. **CW break-in and FreeDV squelch on or off:** a stored value behind each first (cwpanel, `freedv_uhsdr.c`), then as item 1; if either needs more than a value and a row, put it in Next.
5. **The web app:** each new id on its page in `web/settings.js` and `web/settings-ui.js` (no dim row left for it), with node tests in `web/test/`; `docs/settings-map.md` updated (one line per row). FreeDV text sent and clip have nothing behind them: leave them.

## Leave alone

The radio's screens and their draws (`covers` is working in `pmr171_uikeys_glue.c`'s draw code and `ui_driver.c`), the keys and their map, `tools/panelsim/`, `docs/screen-mockup.html`; the store and `uhsdr_flash.c` beyond adding the new values to its list, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT. Never change TX lock's default (off) or the TX range's default (filters), and keep every protection as it is. Never the serial EEPROM or flash sectors 0, 14 or 15. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/si-*`.

## Checks

Before the host suite or the ARM build, wait for any merge check in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` (repeat once if it times out). Then: `timeout 300 node --test web/test/` all pass; host tests by name while you work; panelsim `check.py` all scenes pass with no new fork warning; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx` (it waits on the build lock), with the free bytes from `tools/check-pmr171-layout.sh`; `make -s -C firmware check test` once. Run each in the foreground with a `timeout` under 590 s per call, or detached and waited with `timeout 590 tail --pid` in later calls; never hand back with one still running. Write each checks line only from a finished log.

## Report

`docs/reports/settings-ids.md`, at most 25 lines: settings the web app reaches before and after, each item with commits and tests (by name, with counts), free bytes, Next. Branch pushed in both repositories. Hand back at most 5 lines.

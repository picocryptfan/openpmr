# mode-menu-4: SET's MODE key row out, the Modes list's ticks gone, the mockup's list matched to the radio

Agent: pmr171-dev, Opus high (menu rows next to stored settings). Call budget 30, hard: about 3 for reading, 15 for items 1-5, 7 for the checks, the last 5 for the report. Items in priority order; stop an item that grows past 8 calls and put it in Next. Written 2 Dec 2026 22:40 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-menu`, branch `mode-menu` in main and in the fork (`uhsdr/`), where mode-menu-3 stopped (main 985932b, fork 6f78dd47). Read the "mode-menu-3" section of `docs/reports/mode-menu.md` (its Next has the line-by-line list for item 1). Search, don't read whole files.

## What to do

1. **SET's "MODE key" row** (`UA_R_MODEKEY`, `UA_ID_END` 553): first check whether taking it out of the row enum moves any stored setting id or any id the web app or CAT uses (`uiapps.h:33`, the static asserts at `pmr171_uiapps_glue.c:38-40`, `docs/settings-map.md`). If it would, keep the id reserved and only hide the row. Then remove the row, its help and `UA_A_MODE_LIST` where only it uses them, `uk_mode_next` and the actions `UK_A_NEXT_MODE`, `UK_A_SIDEBAND`, `UK_A_MODE_TICK`, with `test_uikeys.c`, `test_uiapps.c`, `web/settings.js` and `docs/settings-map.md` changed to match. The store's format stays as it is.
2. **The ticks:** the Modes list's rows lose "on MODE" (only "now" stays), and the list's head loses "MODE ticks", on the radio and in the mockup.
3. **The mockup's Modes list:** it draws all 12 rows from y 50, over the frequency. Make it match the radio: 14 px rows, at most 10 shown from y 56, scrolling a row at a time.
4. **DIGI's page** shows Sideband "-" and AGC "I" in panelsim (the sim's values or a bug?): find out from the code whether DIGI's page reads its sideband and AGC the way the other modes' pages do; fix it if it is a bug, and say which it was.
5. **Merge leftover:** `panel_load` and `panel_set` in `pmr171_uikeys_glue.c` carry the `UK_SRC_FDV` branch twice; remove the second.

## Leave alone

`firmware/wspr/`, the spectrum and `ui_spectrum.c`, the TX path and PTT, `tools/swd/`, the store's format, every other key's press and hold. No device. Scratch files under `$CLAUDE_JOB_DIR/tmp/mm4-*`. PNGs are never committed.

## Checks

By-name host tests any time (`test_uikeys`, `test_uiapps`, `test_uimodes`, `test_menuwalk`, `test_cat`). Panelsim, the mockup render, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. At the end: panelsim `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` with no script error, and the `modes` and `modesdigi` PNGs from both Read once to compare; one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file); `make -s -C firmware check test` once. Each in the foreground with a `timeout` above its length, and nothing left running when you hand back. Commit and push after each item with a plain `git push`, the fork first.

## Report

Add at most 12 lines under a heading "mode-menu-4" at the end of `docs/reports/mode-menu.md`: each item with commits, the stored-id check's answer, tests by name with counts, panelsim's result, the picture check, free flash bytes, Next. Branches pushed. Hand back at most 4 lines.

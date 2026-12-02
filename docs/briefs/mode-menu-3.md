# mode-menu-3: the Modes list's cover and scroll fixed, then mode-menu's last items and checks

Agent: pmr171-dev, Opus high (drawing code on the radio). Call budget 36, hard: about 4 for reading, 12 for the list fix, 8 for items 2-4, 7 for the checks, the last 5 for the report. Items in priority order; stop an item that grows past 12 calls and put it in Next. Written 2 Dec 2026 22:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-menu`, branch `mode-menu` in main and in the fork (`uhsdr/`), where mode-menu-2 stopped (main 645d849, fork 4e0e0506). Read `docs/reports/mode-menu.md` (the mode-menu and mode-menu-2 sections, about 35 lines). Search, don't read whole files.

## What to do

1. **The Modes list's cover and scroll.** Panelsim fails `modes` (the list, x 23-296, y 45-224, covers the bottom of the frequency text, y 24-54) and `modesdigi` (the same, plus 12 covers: while scrolling, rows' text is drawn over the old rows' text, 2 px off). With 11 rows (wspr-glue-2) the scenes passed, so start from what the 12th row (DIGI) changed: the list's geometry and its visible-row count in the fork's `pmr171_uikeys_glue.c` (`draw_list`). The mockup's Modes list with 12 rows (`docs/screen-mockup.html`, `MODES`, and the `mockup_modesdigi` scene) decides how it looks: a fixed number of visible rows that scroll, or whatever the mockup does. Fix it so both scenes pass with no covers, and a scroll redraws its rows cleanly.
2. **Picture check:** Read the PNGs of `modes`, `modesdigi`, `digipage` and `digimain` and the mockup's same views (`node tools/mockup-shot.js`) once each; fix text position or wording differences, list the rest in a line each.
3. **SET's "MODE key" row** (`UA_R_MODEKEY`, id 553): remove the row and its help from SET (the files are in mode-menu-2's Next: `pmr171_uiapps_glue.c`, `uiapps.c`, `test_uiapps.c`, and its mentions in `web/settings.js` and `docs/settings-map.md`); keep the store's field (the format doesn't change). Remove `uk_mode_next` and the three unused actions (`UK_A_NEXT_MODE`, `UK_A_SIDEBAND`, `UK_A_MODE_TICK`) with `test_uikeys.c` changed to match.
4. **Docs:** MODE as now in `keys-plan.md`, `screen-plan.md` (line 44) and `protocol.md`: press = Modes list (again closes), hold = the mode's settings page, no double press, no sideband hold.

## Leave alone

`firmware/wspr/`, the spectrum and `ui_spectrum.c` (tune-line works there now), the TX path and PTT, `tools/swd/`, the store's format, every other key. No device. Scratch files under `$CLAUDE_JOB_DIR/tmp/mm3-*`. PNGs are never committed.

## Checks

By-name host tests any time (`test_uikeys`, `test_uiapps`, `test_uimodes`, `test_menuwalk`). Panelsim, the mockup render, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. At the end: panelsim `check.py` all scenes pass with no covers and no new fork warning; one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file); `make -s -C firmware check test` once. Each in the foreground with a `timeout` above its length. Commit and push after each item with a plain `git push`, the fork first.

## Report

Add at most 12 lines under a heading "mode-menu-3" at the end of `docs/reports/mode-menu.md`: the list's cause and fix, each item with commits, tests by name with counts, panelsim's result, the picture check, free flash bytes, Next. Branches pushed. Hand back at most 4 lines.

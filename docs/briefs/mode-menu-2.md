# mode-menu-2: mode-menu's checks, its three scenes, the docs' MODE wording, SET's MODE key row

Agent: pmr171-dev, Sonnet (checks, scenes, wording and a menu row's removal). Call budget 28, hard: about 3 for reading, 14 for the scenes, docs and row, 7 for the checks, the last 4 for the report. Items in priority order; stop an item that grows past 8 calls and put it in Next. Written 2 Dec 2026 21:55 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-menu`, branch `mode-menu` in main and in the fork (`uhsdr/`), where the last job stopped (main 15834de, fork 4e0e0506). Read `docs/reports/mode-menu.md` (23 lines); it lists each item below.

## What to do

1. **Checks first:** panelsim `check.py` (it failed 2/32 on fork c1a58943, from the `PMR171_MODE_KEYS_*` mask fixed in 4e0e0506). If a scene still fails, find why and fix it if it is in mode-menu's own change; otherwise stop and report it.
2. **Scenes:** the Modes list with DIGI (12 rows: check it scrolls and nothing is covered), DIGI's settings page, the main screen in DIGI (the mode shown as "DIGI"), in `tools/panelsim/sim.c`, `check.py` and `compare.py` as the other scenes are. Read each PNG once and compare with the mockup's same view (`node tools/mockup-shot.js`).
3. **SET's "MODE key" row** (`UA_R_MODEKEY`, id 553, the press-list presets): nothing steps that list now, so remove the row from SET and its help; keep the store's field as it is (the store's format doesn't change). Remove `UK_A_NEXT_MODE`, `UK_A_SIDEBAND`, `UK_A_MODE_TICK` and `uk_mode_next` only if nothing but tests uses them, with those tests changed to match; otherwise leave them and say why.
4. **Docs:** MODE's press, double press and sideband hold as described in `keys-plan.md`, `screen-plan.md` and `protocol.md` (search for them): now press = Modes list (again closes), hold = the mode's settings page, no double press, no sideband hold.

## Leave alone

`firmware/wspr/` (wspr-speed is working there), the spectrum, the TX path and PTT, `tools/swd/`, the store's format, every other key. No device. Scratch files under `$CLAUDE_JOB_DIR/tmp/mm2-*`. PNGs are never committed.

## Checks

By-name host tests any time (`test_uikeys`, `test_uimodes`, `test_menuwalk` and anything you touch). Panelsim, the mockup render, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. At the end: panelsim `check.py` all scenes pass with no covers and no new fork warning; one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file); `make -s -C firmware check test` once. Each in the foreground with a `timeout` above its length. Commit and push after each item with a plain `git push`, the fork first.

## Report

Add at most 10 lines under a heading "mode-menu-2" at the end of `docs/reports/mode-menu.md`: each item with commits, tests by name with counts, the scenes, the picture comparison, free flash bytes, Next. Branches pushed. Hand back at most 4 lines.

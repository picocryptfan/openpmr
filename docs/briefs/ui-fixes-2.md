# ui-fixes-2: the two failing panel-sim scenes, and the grid's checks

Agent: pmr171-dev, Opus high. Call budget 30, hard: 4 for reading, 14 for the fixes, 12 for the build, checks and the report. Written 7 Dec 2026 14:41 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/ui-fixes`, branch `ui-fixes` in both repositories (main as pushed, fork faf72158). Read `docs/reports/ui-fixes.md` (its Next items 2 and 3 have the exact causes) and the rules in `docs/briefs/ui-fixes.md` (no radio, no openocd, builds through `tools/build-uhsdr.sh`, not `STATUS.md`; the settings-finish job owns store ids 669-670 and has a 1-line clock change in ui_driver.c and 2 lines on the meter in pmr171_mainview_glue.c on its branch: keep yours apart from those). Grep, read ranges.

## What to do

1. The `battery` and `links` scenes fail from the volts by the clock: the report's Next item 3. Fix both so all 76 scenes pass.
2. Panel-sim manifest checks for the Apps grid's four items (report Next item 2), so a regression shows.
3. Bank 1 stays at or above its floor; say the free bytes.

## Checks

`tools/panelsim/check.py` all scenes (over 5 min: run it in the background with a timeout above that, and wait for it), `make -C firmware check test` in full (give it 15 min), `tools/build-uhsdr.sh firmware-pmr171` with no new warnings, the flash guard and layout. ELF `build/flash/ui-fixes-<fork hash>.elf`.

## Report

Add to `docs/reports/ui-fixes.md`, at most 25 lines in all: each fix, the checks with counts, bank 1, the ELF path, Next. Commit it alone, push both branches. Hand back at most 3 lines.

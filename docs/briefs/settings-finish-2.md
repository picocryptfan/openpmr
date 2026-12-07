# settings-finish-2: settings-move-9 over its last two checks

Agent: pmr171-dev, Opus high. Call budget 40, hard: 6 for reading, 22 for the fixes, 12 for the build, checks and the report. Written 7 Dec 2026 14:40 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-9`, branch `settings-move-9` in both repositories (main as pushed, fork fc852b64). Read `docs/reports/settings-move-9.md` (the last job's report and Next), `docs/briefs/settings-finish.md` (the rules for tonight's jobs, which still hold: no radio, no openocd, builds through `tools/build-uhsdr.sh`, not `STATUS.md`), and how the editing row is meant to look in `docs/settings-app.md` (grep "edit"). Grep, read ranges.

## What to do

1. **The settext scene fails**: panelsim finds the whole edited row lit (amber) while editing a text row; the check expects the amber bar off. Decide which is right from `docs/settings-app.md` and the `setedit` scene (a number row being edited, which passes): a text row being edited must look like a number row being edited. Fix the row or the manifest to match that, and say which and why.
2. **Bank 1 back over its floor**: 70,508 B free, the floor 71,024 B (516 B short). Use the cheapest ways the settings-move-8 review names (strings to sectors 8-9, more UHSDR menu cases out where the table now owns the setting), never by dropping a feature. Say the free bytes after each commit.
3. If both are done inside the budget: the app's clock shows local time from the new time zone row (store id 669), with a node test.

## Checks

`make -C firmware check test` (at least test_settings, test_menuwalk, test_uiapps), `node --test web/test/`, `tools/panelsim/check.py` all scenes (over 5 min: once at the end, with a timeout above that), `tools/build-uhsdr.sh both` at 38 warnings or fewer, bank 1 and sectors 8-9 floors.

## Report

Add to `docs/reports/settings-move-9.md` and bring it to at most 25 lines: each fix, the checks, the floors, Next. Commit it alone, push both branches. Hand back at most 3 lines.

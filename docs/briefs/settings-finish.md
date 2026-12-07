# settings-finish: settings-move-8 and -9 ready to merge, the FM tone, the time zone, the meter choice kept

Agent: pmr171-dev, Opus high. Call budget 70, hard: 10 for reading, 40 for the work, 20 for the build, checks and the report. Written 7 Dec 2026 14:11 UTC by the coordinator.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-9`, branch `settings-move-9` in both repositories (main 9db483da, fork 09265142; it contains settings-move-8). The last agent was stopped by a usage limit at 14:44 UTC 6 Dec with its item 1 mostly done and pushed, nothing checked and no report. Read `docs/briefs/settings-move-9.md` (its "What to do", "Checks" and floors) and `docs/reports/settings-move-8-review.md`'s fix-soon list; grep, read ranges.

## What to do

1. **Make it mergeable.** settings-move-8 added two new warnings in the plain build (`tools/build-uhsdr.sh both`): find and fix them. Finish settings-move-9's item 1: the panelsim "settext" scene's box manifest (or fix the row if the manifest is right), and every check in its brief's Checks list, with bank 1 at or above its floor.
2. **FM receive tone:** "no tone" must mean the tone squelch is off (today it doesn't). A test that fails before.
3. **Group 7, Position and time** (the brief's item 2 order), with a new **time zone** row: an offset from UTC in 15-minute steps (-12:00 to +14:00, default 0). It changes only the clock shown on the radio and in the app; GPS, FT8, FT4, WSPR, JS8 and every log keep UTC. The `ui-fixes` job adds seconds to the clock's drawing at the same time: you own the setting and where local time is worked out, it owns the drawing.
4. **The meter choice kept:** the main view's meter choice (the VFO line's right: S-unit, dBm, volts; `Pmr171MainView_NextMeter`, `meter` in `pmr171_mainview_glue.c`) becomes a saved setting, restored at start-up. Add the row and its setter; leave the drawing to `ui-fixes`.
5. Rest of group 7 onward only as budget allows; stop with the checks green rather than one more group.

TX Lock's default and the TX range's default stay exactly as they are; every protection holds.

## Checks

As `docs/briefs/settings-move-9.md` lists them, plus: `tools/build-uhsdr.sh both` with no new warnings against origin/master, bank 1 and sectors 8-9 floors, `node --test web/test/`.

## Report

`docs/reports/settings-move-9.md`, at most 20 lines: the warnings and their fix, each item, the tests and whether each failed before, the floors after each commit, the checks, Next. Commit it alone, push both branches. Hand back at most 4 lines.

## Rules for every job tonight

The owner, 7 Dec 2026: "FULL STEAM AHEAD ON BUG FIXES AND NEW BETA RELEASE". Three jobs run at once: `app-fixes` (web and app), `settings-finish` (Settings rows), `ui-fixes` (main view, Apps grid, keys). Stay inside your own files; if you must touch a file another job owns, say so in the report instead. Builds only through `tools/build-uhsdr.sh` (it waits for the build lock). No `openocd`, no radio, no USB serial port: the coordinator does every device run. Tests and runners through `tools/capped.sh`. Scratch under `$CLAUDE_JOB_DIR/tmp/<job>-*`, never `/tmp`. Never `STATUS.md`, `README.md`, `CHANGELOG.md` or `docs/status-archive.md` (the coordinator writes them at release). Commit and push after each step. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

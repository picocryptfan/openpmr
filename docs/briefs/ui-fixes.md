# ui-fixes: the Apps grid, the battery by the clock, the power key, seconds

Agent: pmr171-dev, Opus high. Call budget 60, hard: 8 for reading, 32 for the fixes and their tests, 20 for the build, checks and the report. Written 7 Dec 2026 14:11 UTC by the coordinator.

## Start

Worktree `/home/user/Work/pmr171-wt/ui-fixes`, branch `ui-fixes` in both repositories, from `smeter-fix` (main 559915a6, fork b1afa861: the old meters guarded, the red TX meter; not merged yet). Read `docs/reports/smeter-fix.md`, `docs/reports/button-test.md`, items 4, 11 and 12 of `docs/test-pass-2026-12-06.md`; grep, read ranges.

## What to do

1. **Apps grid** (the owner's photo, 6 Dec): on tiles 3 and 4 the big labels run into each other ("GPS" and "FHS" with a line through them); tiles 10 to 12 have no numbers; the help line is cut off ("DMR: Digital voice on DMR. The stock"); on the selected tile the small label is too faint to read. Fix all four; the panelsim `apps` scene's manifest checks each.
2. **The battery by the clock**, always shown (the owner: "if there is space put it by the clock"). The strip still keeps room for it (`pmr171_mainview_glue.c` 109, 124: `PWR_IND`, `strip_end`); `Pmr171MainView_Voltage` today only feeds the VFO line's right. Draw the supply volts on the top strip beside the clock in every state, coloured by the low-supply warning as now. The VFO line's meter choice stays (the `settings-finish` job makes it a saved setting; don't change `meter`).
3. **The power key's short press does nothing**: `uk_key_of_code` (`firmware/uikeys/`) has no case for code 16, so the table's power entry (the meter choice on a short press, power off on a hold) is never reached (`docs/reports/button-test.md`; `docs/reports/hold-trace.md` saw code 16 for the power key). Map it, with a test in `firmware/test/test_uikeys.c` that fails before. Make sure a short press can never power the radio off. Leave code 10 (MENU and the knob) for after the owner's button test.
4. **Seconds on the clock** (HH:MM:SS), redrawn once a second without flicker, wherever the clock shows. The `settings-finish` job owns the time zone setting and local time; you draw what it gives (UTC until it merges).

Bank 1 stays at or above its floor (see `docs/working.md`); say the free bytes after each commit.

## Checks

`make -C firmware check test` (the uikeys and mainview tests), `tools/panelsim/check.py` all scenes (it takes over 5 min: run it once at the end, in the background with a timeout above that), `tools/build-uhsdr.sh both` with no new warnings, the flash guard and layout checks. Name the ELF `build/flash/ui-fixes-<fork hash>.elf` and give its path.

## Report

`docs/reports/ui-fixes.md`, at most 20 lines: each cause with its line, each fix, the tests and whether each failed before, bank 1 free, the checks, the ELF, Next. Commit it alone, push both branches. Hand back at most 4 lines.

## Rules for every job tonight

The owner, 7 Dec 2026: "FULL STEAM AHEAD ON BUG FIXES AND NEW BETA RELEASE". Three jobs run at once: `app-fixes` (web and app), `settings-finish` (Settings rows), `ui-fixes` (main view, Apps grid, keys). Stay inside your own files; if you must touch a file another job owns, say so in the report instead. Builds only through `tools/build-uhsdr.sh` (it waits for the build lock). No `openocd`, no radio, no USB serial port: the coordinator does every device run. Tests and runners through `tools/capped.sh`. Scratch under `$CLAUDE_JOB_DIR/tmp/<job>-*`, never `/tmp`. Never `STATUS.md`, `README.md`, `CHANGELOG.md` or `docs/status-archive.md` (the coordinator writes them at release). Commit and push after each step. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

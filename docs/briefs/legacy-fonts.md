# legacy-fonts: UHSDR's text printing out of the PMR-171 build (purge job 7, D4)

Agent: pmr171-dev, Opus high (code). Call budget 75, hard: 10 for reading, 40 for the change and its tests, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock; another job's checks may hold it), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 11:25 UTC.

## Why
The owner, 8 Dec 2026: "we really need to purge or rewrite every piece of the old firmware so it doesnt keep coming up and giving us problems", and 9 Dec: "Do the code cleanup jobs as well". `docs/legacy-purge-plan.md` § 3 job 7: D4, UHSDR's text printing (`UiLcdHy28_PrintText*`, `ui_lcd_hy28_fonts.c`), replaced by `pmr171_font.c`, once jobs 4 (`legacy-draws`) and 5 (`menu-out`) left few callers. Both are merged.

## Start
Worktree `/home/user/Work/pmr171-wt/legacy-fonts`, branch `legacy-fonts` in both repositories (main 84a0a3c9, fork 7a9a124a = master). Read by search and ranges: the plan's D4 row, § 2 (the guard: `tools/check-legacy-symbols.sh`, `tools/legacy-symbols.txt`), § 3 job 7, and `docs/reports/legacy-draws.md` for how job 4 did it.

## What to do
1. Count what still calls the old printing and fonts in the `firmware-pmr171` build (`arm-none-eabi-nm` on your build, `git grep` in the fork): each caller, file:line. If what's left would take more than this budget, do the part that fits and list the rest in the report.
2. Move each caller to our font (`pmr171_font.c`), drawing the same text in the same place and colours; then compile the old printing and the font tables out under `PMR171_BOARD` and add the symbols that go to `tools/legacy-symbols.txt` (data and non-static functions, as § 2 says).
3. Tests: panelsim, every scene (any scene that changes, say why and update it only if the new picture is right); the host tests of whatever you touch. Show the guard failing with one removed symbol put back (say which).
4. Bank 1 and sectors 8-9 free before and after.

Nothing about TX, the PA, the calibration import, the EEPROM or the flash store changes. The start-up rows stay as they are (job 3 `legacy-startup` runs after `txif-import`, which touches the calibration path).

## Leave alone
Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/lfonts-*`. Every run through `tools/capped.sh`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, the legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/legacy-fonts-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each step, in both repositories where both change. Report `docs/reports/legacy-fonts.md`, at most 20 lines: callers moved, symbols listed, bytes freed, scenes changed, checks with counts, the ELF, what's left. Hand back at most 4 lines.

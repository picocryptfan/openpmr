# apps-fix: MUSIC joined, every panelsim scene passing, the full checks on the apps work

Agent: pmr171-dev, Opus high. Call budget 55, hard: 5 for reading, 25 for the work, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 23:29 UTC by the coordinator.

## Why

Four app jobs (acall, fmapp, apps-join, acall-2) and music leave panelsim failing and `make check test` not run on the last code. Reports: `docs/reports/acall-2.md` and `git show origin/music:docs/reports/music.md` (read both whole). On master (6d72d712, merge check of 22:21 UTC) every panelsim scene passed, so each failure here came from the app work.

## Start

Worktree `/home/user/Work/pmr171-wt/apps-fix`, branch `apps-fix` in both repositories (main 0c633a4c, fork 1942d228: acall-2's last commits).

## Do

1. **Join**: merge `origin/music` in both repositories; list each conflict and how it was joined, nothing of either side lost.
2. **The scenes**: `acallrun` and `radiopre` fail because A-CALL's and RADIO's redraw (`rect(0,16,W,212)`) covers the help bar at y 216-227: keep both redraws above it. `setfm` and the three `fu*` scenes: find which commit broke each (`git log` and a run on the parents is fine) and fix the cause, not the scene, unless the scene's expectation is what's out of date (then say why, as test_txswitch's was). Then the `music` scene. Every scene passes, or a failure is explained and left for the coordinator.
3. **The full checks** below, on the final code.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/af-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/apps-fix-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Master's `test_txswitch` was updated after your base (6d72d712): failures on its lines 24-28, 71, 119 or 304 are that: say so, don't change it. Commit and push after each item, in both repositories where both change. Report `docs/reports/apps-fix.md`, at most 25 lines: the joins, each scene's cause and fix with file:line, checks with counts, bank 1 free, the ELF, Next. Hand back at most 4 lines.

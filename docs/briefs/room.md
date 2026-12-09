# room: flash bank 1 back above its floor with room to spare, and the compass scene passing

Agent: pmr171-dev, Opus high (flash layout: a wrong move can stop the radio booting). Call budget 70, hard: 8 for reading, 37 for the change, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `$CLAUDE_JOB_DIR/tmp/tc-carrier/chain.sh` does, with your own folder) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going: if the budget runs short, stop the run yourself. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 05:10 UTC.

## Why

The merge check on master 2960c46c / fork bd17f714 (redraw, power-steps, scope-fix, about-scroll, compass, tx-carrier) failed: `firmware-pmr171` has 61,300 B free in bank 1, under the layout check's 65,536 B floor (`tools/check-pmr171-layout.sh:95`, rule 5), and panelsim's new `gpscompass` scene fails (`build/merge-check.txt` in the main checkout). Since then tx-carrier's review 5 fixes were merged too (main eceeb693, fork 8f9e7c7d), which take more. Sectors 8-9 had 21,554 B free.

## Start

Worktree `/home/user/Work/pmr171-wt/room`, branch `room` in both repositories (main eceeb693, fork 8f9e7c7d). Read by search and ranges: the layout check's rule 5, the linker script's `.bank2_ro`, how earlier jobs moved tables there (`git log -S bank2_ro`, `docs/settings-app.md:170`), and the biggest read-only symbols in bank 1 (`arm-none-eabi-nm -S --size-sort` on your build).

## What to do

1. **Room**: move read-only tables and strings (never code) from bank 1 to `.bank2_ro` until bank 1 has at least 75,000 B free on `firmware-pmr171`, keeping rule 5 (no bank-2 read reachable from an interrupt handler; the check must still pass) and the receive-only image's own checks. Pick what's read only from the main loop. List each move with its size in the report. Nothing about TX, the PA, the calibration import or the flash store changes.
2. **gpscompass**: find why the scene fails on this merge (it never ran on the compass branch), fix the scene or the code, whichever is wrong, and say which.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Don't lower the floor. Scratch under `$CLAUDE_JOB_DIR/tmp/room-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, ELF to `/home/user/Work/pmr171-open-source/build/flash/room-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/room.md`, at most 20 lines: each move with its size, bank 1 and sectors 8-9 free before and after, the gpscompass cause, checks with counts, the ELF, Next. Hand back at most 4 lines.

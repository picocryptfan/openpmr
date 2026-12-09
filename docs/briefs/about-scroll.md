# about-scroll: ABOUT's long lines scroll slowly when picked

Agent: pmr171-dev, Sonnet (a UI change with screen tests). Call budget 45, hard: 5 for reading, 18 for the work, 22 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 02:05 UTC by the coordinator.

## Why

The owner, 9 Dec 2026 02:05 UTC, on the radio: "About page writing gets cut off. Should be able to scroll to the line item and have it scroll. Slowly so it can all be read".

## Start

Worktree `/home/user/Work/pmr171-wt/about-scroll`, branch `about-scroll` in both repositories (main 77f2c5c5, fork 899e46e8: master). Read: `docs/reports/app-about.md`, `pmr171_about_glue.c` and how ABOUT draws in `pmr171_uiapps_glue.c`, how other screens move a highlight with the knob.

## Do

1. The knob (and the up/down keys if other screens use them) moves a highlight from line to line on ABOUT; the list scrolls so the picked line is on screen.
2. A picked line longer than the screen scrolls sideways, slowly enough to read (pick a pace, about 3 to 4 characters a second, with a pause at each end; say the numbers), then starts again; unpicked lines stay cut off as now, and nothing scrolls under the key line (y 216 and down). Only the picked line redraws while it scrolls.
3. Tests: host tests for the pick and the pace; panelsim scenes of a picked long line at its start and part way; each shown failing with its code taken out (say which edit).

## Leave alone

Every other screen. Calibration data, the EEPROM, `tools/swd/`. No device. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/abs-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/about-scroll-<fork hash>.elf`, checked to exist), panelsim, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/about-scroll.md`, at most 15 lines. Hand back at most 3 lines.

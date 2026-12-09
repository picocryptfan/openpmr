# hf-fix: hf-review's findings 1, 3 and 4 fixed

Agent: pmr171-dev, Opus high (the PA's output). Call budget 45, hard: 4 for reading, 18 for the fixes, 23 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 00:27 UTC by the coordinator.

## Why

`docs/reports/hf-review.md` (read it whole) says fix first.

## Start

Worktree `/home/user/Work/pmr171-wt/hf-power`, branch `hf-power` in both repositories (main 8c10edc0, fork 38b09af8), carrying on from it.

## Do

1. **Finding 1**: each range's top S is the stock's own (S0 0-20 from id 585, S1 0-5 from id 584: the descriptors' ranges), so FULL never asks for more than the stock's top step on that range. Host test on range 1.
2. **Finding 3**: on the PMR-171's TX row, a board whose variant isn't known refuses HF TX ("TX values not known") instead of falling back to UHSDR's factor. Host test.
3. **Finding 4**: `eepromcal.h` and `docs/reports/hf-power.md` say range 2 is refused, and the row defaults as the descriptors give them (docs only).
4. **Not in this job**: the watt labels (finding 2) wait for the owner's decision; leave the labels and the levels as they are.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. No calibration value of this radio goes in the repository.

## Leave alone

`tools/swd/`, `firmware/txswitch/`'s DAC rules. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hff-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/hf-fix-<fork hash>.elf`, checked to exist, with `pmr171_txcal_check`'s address), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Append a short "Fixes" section to `docs/reports/hf-power.md` (at most 10 lines): per finding what changed with file:line, tests and whether each failed before, checks with counts, the ELF. Hand back at most 4 lines.

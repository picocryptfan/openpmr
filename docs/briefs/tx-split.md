# tx-split: the HF and VHF/UHF TX path by the ranges the stock settles, refused where it doesn't; tx-drive's checks finished

Agent: pmr171-dev, Opus high (TX path choice). Call budget 45, hard: 5 for reading, 20 for the change, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 16:55 UTC by the coordinator.

## Why

`docs/reports/tx-drive.md` item 3 decoded the stock's path pick (`0x0806d1a0`, `0x0804ee70`, the five region lists at `0x08131a20`): below 74 MHz is PB1 (HF) and 118-225 MHz and 300-520 MHz are PA9 (VHF/UHF) in every list; 74-118 MHz, 225-300 MHz and anything outside the lists depend on a region byte not yet decoded. One split frequency can't hold that, so `.vu_from_hz` (`firmware/txswitch/txswitch.c:26`) stays unfilled and every key-up is refused.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-split`, branch `tx-split` in both repositories (main e0ec22c1, fork b61b4eb4: tx-drive's last commits). Read by search and ranges: `docs/reports/tx-drive.md`, `firmware/txswitch/`, its glue and tests.

## What to do

1. Replace the single split with a short range table in the model row: HF path below 74 MHz; VHF/UHF path 118-225 MHz and 300-520 MHz; every other TX frequency refused with its own reason through the existing refusal table (`firmware/txrefuse`), text such as "NO TX: TX PATH NOT KNOWN HERE", code and web text as the others. The ranges are known from the static decode, so this entry counts as filled; say in a comment where they come from. Edges: name in a comment which side each edge falls on and why (the stock lists' bounds), or refuse at the edge if the lists don't settle it.
2. Host tests: a frequency in each range picks the stock's pin; 74-118, 225-300 and above 520 MHz are refused and switch nothing; each edge. Show each failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. A reviewer reads the `tx-drive` worktree beside you: stay out of it. Scratch under `$CLAUDE_JOB_DIR/tmp/tsp-*`. Every run through `tools/capped.sh`.

## Checks

On your final code (this also finishes tx-drive's, whose panelsim never ran): `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-split-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each step, in both repositories where both change. Report `docs/reports/tx-split.md`, at most 20 lines: the ranges and edges with their source, the refusal, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

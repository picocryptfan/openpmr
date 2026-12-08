# tx-power: the drive DAC by power step as the stock scales it; recheck finding A

Agent: pmr171-dev, Opus high (the PA's drive). Call budget 60, hard: 8 for reading, 32 for items 1-3, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 18:03 UTC by the coordinator.

## Why

`docs/reports/tx-review-2.md` finding 3: the TX switch has one drive DAC value per band, whatever the power step (`txsw_drive`, `firmware/txswitch/txswitch.c`), so the first key-ups use the lowest step's value. The stock scales a calibration byte by float factors (`0x08045f88`-`0x08046056`, `docs/reports/tx-path.md` step 10). `docs/reports/tx-recheck.md` (read it whole) closes the other findings and adds A: a TX check made while keyed overwrites `key_hz`.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-power`, branch `tx-power` in both repositories (main dc1f8b8f, fork 087bd2b8: tx-fix with its recheck). Read by search and ranges: the three reports above, `docs/reports/tx-static.md` step 10, `firmware/txswitch/`, its glue, where our firmware loads the unit's calibration.

## What to do

1. Decode the stock's drive and bias DAC values per band and power step to the end, statically (`tools/stock-ana.sh` on the SWD dump, as tx-static did; any listing stays outside the repository): which calibration bytes, which factors, which power steps, HF and VHF/UHF. Write the formula in `docs/hardware-reference.md` § TX/RX sequence, each part with its address.
2. Drive by step in `firmware/txswitch` from the calibration our firmware already loads, as the stock computes it; for any part the decode doesn't settle, that step is refused with the existing not-known reason. Gate: until the sitting's keyed reads at two power steps match the formula (a known bit in the model row, one edit), every step uses the lowest step's filled value, as now. The SWR fold-back and every protection still apply on top.
3. Recheck finding A: latch the key-up frequency in `Pmr171TxSwitch_KeyOps` so a check while keyed can't overwrite it. Test.

Host tests: the formula against the stock's for each step and band from the decode; the gate holds the lowest value until the known bit; A. Each shown failing with its code taken out (say which edit). TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`: read the calibration only as the firmware loads it; no calibration value from this unit in the repository (tests use made-up values). Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tpw-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-power-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-power.md`, at most 25 lines: the formula with addresses, what was built with file:line, the gate and the one edit that lifts it, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

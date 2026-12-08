# tx-fix-2: tx-review-3's findings 2, 3, 5, 6 and 7 fixed before TX goes out to users

Agent: pmr171-dev, Opus high (TX code, the PA). Call budget 60, hard: 6 for reading, 34 for the fixes, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 19:55 UTC by the coordinator.

## Why

`docs/reports/tx-review-3.md` (read it whole, 40 lines) found two faults that matter once users transmit: a move while keyed keeps the old band index's DAC values, and failed expander writes are dropped while keying. Today's release ships TX.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-fix-2`, branch `tx-fix-2` in both repositories (main c453e580, fork 0922fb0d: integ-13). `tx-cal-3` changes the stock's band index beside you (`Pmr171EepromCal_BandIndex` and the region list, in eepromcal): call the index through that function only, don't change it, and stay out of its worktree.

## What to do

1. **Finding 2 (high)**: `Pmr171TxSwitch_MoveRefused` (`pmr171_txswitch_glue.c:80`) also refuses (so the radio unkeys fully) when the band index at the new frequency differs from the one at key-up. Host test: keyed at an index 0-3 frequency, a move to an index above 3 unkeys; a move inside the same index stays keyed.
2. **Finding 3 (medium)**: the runner returns the first failed op. On the key path a failure before the TX pin stops and refuses (its reason through `firmware/txrefuse`'s one table, code and web text as the others); after the pin, unkey fully. Unkey failures are counted for the diagnostics. Host tests for each.
3. **Finding 5 (low)**: PA9 on HF from the key-up's source passed in by the caller, never on a CAT, link or tune key-up. Host test.
4. **Finding 6 (low)**: assert the filled values at most 250, or remove `txsw_drive` and `txsw_drive_step` if nothing calls them (say which).
5. **Finding 7 (low)**: TX_STATE's watts clamped as `swr_x100` is (NaN and negatives to 0). Host test if the code is host-built; else say so.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. `PMR171_DAC_HF` and `PMR171_VU_CONFIRM` stay 0. Each fix with a host test shown failing with the fix taken out (say which edit).

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, eepromcal's band index. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tf2-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-fix-2-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-fix-2.md`, at most 25 lines: per finding what changed with file:line, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

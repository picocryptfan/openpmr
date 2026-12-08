# tx-fix: tx-review-2's findings 1, 2, 4 and 7 fixed before the first key-up

Agent: pmr171-dev, Opus high (TX code, the PA). Call budget 60, hard: 6 for reading, 34 for the fixes, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 17:31 UTC by the coordinator.

## Why

`docs/reports/tx-review-2.md` (read it whole, 40 lines; verdict "fix first") found the TX path unsafe once the fill table is filled. The first key-up on our build goes into the owner's antenna, with no dummy load.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-fix`, branch `tx-fix` in both repositories (main d92be868, fork 3ca6874e: tx-split's result with tx-drive's review report merged). Read by search and ranges: the review report, `docs/reports/tx-split.md`, and the code each names.

## What to do

1. **Finding 1 (high)**: while keyed, any frequency change (CAT set-frequency, the encoder, the link, a memory or band recall, `df.tune_new` applied by the main loop) that would change the TX switch's band, leave the TX range, or land where the path or the values are not known unkeys fully first (or is refused while keyed, whichever the stock does; say which and its evidence, or if the stock's isn't known, unkey: the safe one). A move inside the same band and range stays keyed. Host tests: 14.200 to 145.000 keyed unkeys before any switch to PA9; 14.200 to 14.250 stays keyed; a move into a refused range unkeys.
2. **Finding 2 (medium)**: `RadioManagement_Tune(false)` always ends TX when the tune carrier was what keyed it, TX lock or not. Host test: CW, carrier on, TX lock on: RX after the recheck.
3. **Finding 4 (low)**: `Pmr171TxProtect_PaOff` drives PB1 and PA9 low once they're set up, as the stock's trip does (`0x0806d1a0(0)`), with the pin check's allowance as narrow as the existing one; the out-of-date comment fixed. Test.
4. **Finding 7 (low)**: the TX check asks with the clamped frequency before step 1, so a refusal there switches nothing. Test.
5. **Finding 5**: a row in `docs/hardware-unknowns.md` for PB1, PA9, PA4 and PA5 between reset and set-up (board pull-downs not known; what settles it: the schematic or a meter on each line with the MCU held in reset).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. Each fix with a host test shown failing with the fix taken out (say which edit).

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tf-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-fix-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-fix.md`, at most 25 lines: per finding what changed with file:line, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

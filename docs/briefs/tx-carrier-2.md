# tx-carrier-2: tx-review-4's findings fixed before the next key-up

Agent: pmr171-dev, Opus high (the TX path, the PA, a key-up into a real antenna through the ATU: there is no dummy load). Call budget 80, hard: 8 for reading, 47 for the fixes, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (your `$CLAUDE_JOB_DIR/tmp/tc-carrier/chain.sh` with a new log folder) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going: if the budget runs short, stop the run yourself. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 03:30 UTC.

## Why

`docs/reports/tx-review-4.md` (read it whole, 21 lines; verdict "fix first") reviewed `tx-carrier` (main d31e42a4, fork 7b138b80). The next key-up goes into the owner's antenna through the ATU, at step 1 on 14.200 MHz.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-carrier`, branch `tx-carrier` in both repositories (main f9bbd253, fork 7b138b80). Your earlier `make check test` run was stopped by the coordinator (it ran on code these fixes change). Commit `docs/reports/tx-review-4.md` and this brief first.

## What to do

1. **Finding 1**: the Si5351 TX offset follows our own `ts.iq_freq_mode` by the stock's rule (+6, -6, +12, -12 kHz; none in CW and wherever `RadioManagement_IsTxAtZeroIF` says zero IF). Host test: each mode's offset, and the RF at 14.200 MHz equals the dial.
2. **Finding 2**: each BK4819 write at unkey waits for SPI2 for a bounded time and retries; if one still fails, latch a fault that refuses every key-up until a restart, with its own reason through the refusal table (code, screen and link text as the others) and a count. Host test: a busy SPI2 at unkey still writes the receive values; a write that never goes through latches the refusal.
3. **Finding 5**: a TX frequency move inside the band that isn't refused rewrites the step-8 frequency (0x38/0x39 and the Si5351), as the stock re-runs its frequency set. Host test.
4. **Finding 6**: the step-8 failure path unkeys in the stock's order (BK4819 receive-on before PB1 low). Host test.
5. **Finding 3 and 4, statically**: decode the stock's settings store load and the descriptor table at `0x080e6464` with `tools/stock-ana.sh` to find where `+0x5cf` (finding 3's condition) and `+0x5dc` (the BK4819 calibration c) come from. You may read the local stock backup `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` to see whether and where they're stored: never copy anything from it, or any unit value, into the repository, a commit, a test or the report. If c is in the store our eepromcal import already reads, read it at run time (by id, with a range check against the stock's ±150 ppm; out of range or missing: refuse the key-up as not known). If finding 3's condition holds for this kind of board and setting, do the stock's `0x0806cfc4(4,f)` exp 2 bit 3/bit 4 writes at key-up and clear them at unkey, as the stock does; check whether our steps 4-6 already do it (tx-norf stage 3 says `txswitch.c:133-152` touches exp 2 bit 3). Anything still not settled: the exact SWD read on the running stock that settles it, in the report.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds; the power factor rule stays as it is. Each fix with a host test shown failing with it taken out (say which edit).

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tc2-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-carrier-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Add § Review fixes to `docs/reports/tx-carrier.md`, at most 25 lines: per finding what changed with file:line, tests and whether each failed before, what stays not known with its SWD read, checks with counts, the ELF, Next. Hand back at most 4 lines.

# tx-cal-2: the stock's measured key-up state copied; VHF/UHF computed behind a confirm flag; the loaded inputs readable for a check

Agent: pmr171-dev, Opus high (the PA on every user's radio). Call budget 70, hard: 6 for reading, 39 for items 1-4, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 18:58 UTC by the coordinator.

## Why

`docs/reports/tx-cal.md` (read it whole): every key-up is still refused (the tuner source doesn't match the keyed read; HF values computed, not confirmed) and its two questions are decided here by the coordinator: what the stock was measured doing on a key-up that transmitted (21 W on the owner's meter) wins over a static reading; where only a static reading exists, copy it.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-cal-2`, branch `tx-cal-2` in both repositories (main c34ce984, fork fe0c7ee2). Local evidence, never committed: `/home/user/.claude/jobs/8d7d82b5/tmp/txpoll/stock-key-1-182358.txt` (HF keyed, mic, high power), `stock-key-9-182406.txt` (HF keyed, low power), `stock-rx-1-*.txt` and `stock-rx-inputs-184944.txt` (receive, the formula's inputs live). Each file's "words" line names the addresses.

## What to do

1. **Expander state at key-up and unkey**: the stock's expander caches (`0x24000b20`-`3f`) keyed against receive. Our key-up and unkey write exactly the bits the stock changes, to the values it has keyed and in receive, and nothing it leaves alone: expander 1 bits 8-10 stay as they are if the stock doesn't change them; the tuner source code as the keyed read shows. Name each changed bit in the report.
2. **PA9 on HF by key source, as the stock**: high with PB1 on a mic (or paddle) key-up, as measured; low on a CAT or link key-up on HF, as the static reading shows (tx-cal's finding). VHF/UHF as now.
3. **VHF/UHF computed**: tx-cal's Next, exactly: id 59 loaded; ch1 by `txsw_stock_drive(TXSW_VU)`, ch2 = 2 x TX level, 200 with range 1, cap 250; behind `PMR171_VU_CONFIRM 0` (refused while off). Say how sure the decode is.
4. **A check without TX**: the inputs our firmware loaded and the DAC values it would use on 14.2 MHz, kept in one RAM struct at a fixed symbol (in the ELF) so the coordinator can read them over SWD with the radio in receive and compare them with the stock's live values; say the symbol and layout. `PMR171_DAC_HF` stays 0 in the build: the coordinator flips it after that comparison.

Tests use made-up values only: no value from this unit in the repository, a test, a comment or the report. TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. Each behaviour with a host test shown failing with it taken out (say which edit). `power-limit` runs beside you (`firmware/txprotect`, the link's METERS, settings rows, `web/`): stay out of those.

## Leave alone

The EEPROM and calibration: read only. `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tc2-*`. Every run through `tools/capped.sh`.

## Checks

On your final code (tx-cal's panelsim and make check never finished): `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-cal-2-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Run panelsim and make check before anything optional. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-cal-2.md`, at most 25 lines: per item what changed with file:line, the RAM struct, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

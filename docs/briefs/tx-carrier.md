# tx-carrier: the stock's TX frequency set (step 8), so a key-up makes an HF carrier

Agent: pmr171-dev, Opus high (the TX path, the PA, a key-up into a real antenna: there is no dummy load). Call budget 80, hard: 10 for reading, 45 for the change, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 9 Dec 2026 by 02:30 UTC by the coordinator.

## Why

The first key-ups on our build (9 Dec 02:13-02:25 UTC, master e42f6058) switched the HF path (PB1 and PA9 high, both DAC1 outputs set, the PA drew current) but gave no RF on either meter. `docs/reports/tx-norf.md` (read it whole, 29 lines) found the cause most likely in step 8: the stock's TX frequency set `0x08046fd4(1,f,1)` puts the Si5351 into its TX state (CLK2 = 4 x TX IF, reg 3 0xFA), tunes the BK4819 to dial + TX IF (45 MHz default; FM above 17 MHz at the dial) with its TX bits on, and writes exp 7 bits 10-12, exp 7 bit 15 and exp 0 bit 2. Ours does none of it.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-carrier`, branch `tx-carrier` in both repositories (main b5596923, fork 899e46e8: master, the build on the radio). Read by search and ranges: `docs/reports/tx-norf.md`, `docs/reports/tx-static.md` (step 8, the unkey), `docs/hardware-reference.md` lines 230-240, 330-345, 455-480, `docs/hardware-unknowns.md` rows 9 and 18, `firmware/si5351/si5351_plan.h`, `firmware/bk4819/`, `osc_si5351a.c:380-420`, `pmr171_bk4819_glue.c`.

## What to do

1. **Decode step 8 exactly** with `tools/stock-ana.sh` (listings stay outside the repository): every register and value the stock writes to the Si5351, the BK4819 and the expanders at TX frequency set and at unkey, in order, by band and mode (HF SSB/CW/AM, FM below and above 17 MHz), and the TX IF's source (setting id or constant). Where a value comes from the unit's calibration or a setting, say which; never copy this unit's values into the repository.
2. **Do the same on key-up and undo it on every unkey** (PTT release, keep-alive lapse, link close, TX timer, SWR, watt, battery and temperature trips, a band move while keyed), in the stock's order, inside `RadioManagement_SwitchTxRx` after every TX check passes, through `si5351_tx_plan`, the BK4819 driver and the expander writes. Narrow `bk4819_write`'s refusal of the reg 0x30 TX bits and reg 0x36 to exactly the stock's values while keyed on a path the TX switch allows; still refused otherwise, with its negative test. VHF/UHF stays refused as now. If a value step 8 needs is not known from the static decode, refuse the key-up with the not-known reason (as the fill table does) and list the SWD read that settles it.
3. **Host tests**: a key-up writes the stock's sequence for HF SSB at 14.2 MHz and FM at 14.2 and 29.6 MHz; every unkey path restores the receive state; a refused key-up writes none of it. Show each failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. The power factor rule stays as it is.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tc-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-carrier-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change (commit `docs/reports/tx-norf.md` and this brief first). Report `docs/reports/tx-carrier.md`, at most 30 lines: the decoded sequence by band and mode with addresses, what was built with file:line, what stays not known and its SWD read, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

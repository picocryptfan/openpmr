# tx-cal-3: the PA DAC band index as the stock picks it (the device check found ours off by two on 14.2 MHz)

Agent: pmr171-dev, Opus high (the PA's bias on every radio). Call budget 50, hard: 6 for reading, 24 for the fix, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 19:44 UTC by the coordinator.

## Why

The coordinator flashed `tx-cal-2-9a314f2c.elf` (it can't key) and read `pmr171_txcal_check` in receive (local: `/home/user/.claude/jobs/8d7d82b5/tmp/txpoll/ours-txcal-check.txt`). Every loaded input equals the stock's live RAM (`stock-rx-inputs-184944.txt`): `ts+0x23`, `ts+0x27`, the range, the 17-entry table at `ts+0x16d`, the TX level table. But for 14.2 MHz our band index is 5, so the computed DAC values differ from the stock's keyed HF read (`stock-key-1-182358.txt`, `stock-key-9-182406.txt`). On those inputs only band index 3 gives both keyed values (by the formula in `docs/reports/tx-power.md`; check it yourself). So the stock's index for the owner's HF frequency was 3 (the owner keyed on 20 m, ATU tuned for 14 MHz; the exact frequency wasn't read). `PMR171_DAC_HF` stays 0 until this is fixed and the coordinator rechecks on the radio.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-cal-3`, branch `tx-cal-3` in both repositories (main e325e3e6, fork 9a314f2c). Read by search and ranges: `docs/reports/tx-cal-2.md`, `tx-power.md` (the formula and its index), `tx-split.md` (the five region lists at `0x08131a20`, `0x0804591c`), `firmware/txswitch/txswitch.c` (the band index the DAC computation uses), the stock image with `tools/stock-ana.sh` (listings outside the repository).

## What to do

1. The index the DAC formula uses, exactly as the stock computes it: which function gives it (`0x0804591c` on the active region list behind `0x240003e4`, or another), which list is active and how the stock picks it (`ts+0x5bd`, the region setting: where it is stored and whether our import loads it; if not known, say so), each list's index for every HF ham band. Ours then uses the same list and index, keyed by model; if the active list can't be settled from the stock's store, refuse HF with the not-known reason rather than pick one.
2. Host tests: 14.2 MHz gives index 3 in the list the owner's radio uses (show from the image and the store which list that is), and each HF band's index in each list; shown failing with the old index.
3. The check struct gains the active list id so the coordinator's read shows it.

Tests use made-up DAC inputs only: no value from this unit in the repository, a test, a comment or the report. TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

The EEPROM and calibration: read only. `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tc3-*`. Every run through `tools/capped.sh`.

## Checks

`tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-cal-3-<fork hash>.elf`, checked to exist, with the check struct's address), `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts; panelsim if the budget allows (the merge check runs it). Commit and push after each item. Report `docs/reports/tx-cal-3.md`, at most 20 lines: the index source with addresses, the active list and how it's chosen, what changed with file:line, tests and whether each failed before, checks with counts, the ELF and the struct's address, Next. Hand back at most 4 lines.

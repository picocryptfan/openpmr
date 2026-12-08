# tx-cal: the PA's DAC values computed per radio from its own calibration, as the stock does; PA9 on HF; the fill finished

Agent: pmr171-dev, Opus high (the PA's bias on every user's radio). Call budget 80, hard: 10 for reading, 45 for items 1-4, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 18:30 UTC by the coordinator.

## Why

The owner wants TX in today's release. `docs/reports/tx-power.md` (read it whole) decoded the stock's formula: both PA DAC channels come from the radio's own calibration and setup values (`ts+0x23`, `ts+0x27`, `ts+0x128`, the tables at `ts+0x16d` and `ts+0x17f`, the TX level table at `0x24017014+0x2b9`, the float g at `0x24017014+0x30`, `0x2405e1ec`, `0x2405d2d0`). So a value read from our radio must never ship: on another radio it would be wrong, perhaps harmful to its PA. The stock sitting (8 Dec): keyed on HF at full power and at the 10 W setting, both DAC channels read the same (HF power is set elsewhere, not by the DACs), and PA9 was high together with PB1, PG10 low (the mic PTT), `0x24033d80` 0.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-cal`, branch `tx-cal` in both repositories (main 38174e79, fork 83bee5f6: tx-power). Read by search and ranges: `docs/reports/tx-power.md`, `tx-path.md`, `tx-split.md`, `tx-recheck.md`, `docs/hardware-reference.md` § TX DAC values and § TX/RX sequence, `firmware/txswitch/`, our calibration and stock-settings import (`firmware/eepromcal`, the stock-store import), the stock image via `tools/stock-ana.sh` (listings stay outside the repository).

Local evidence, never committed (this unit's data): the stock flash backup `~/Work/pmr171-re/swd/dump-20261127-124626/flash_2M.bin` (its sectors 14-15 hold the stock's store), the EEPROM reads under `~/Work/pmr171-re/swd/calib-*`, and the sitting's reads in `/home/user/.claude/jobs/8d7d82b5/tmp/txpoll/stock-key-1-182358.txt` (HF keyed, high power) and `stock-key-9-182406.txt` (HF keyed, low power), `stock-rx-1-*.txt` (receive). Their "words" line names each address.

## What to do

1. **Where each input comes from**: for every input of the formula, find where the stock loads it (store field, EEPROM address, or a constant) and make our firmware load the same from the same place, read only, keyed by model id as the receive filters are. An input it can't find stays not known.
2. **Computed at key-up**: both DAC channels per band from `txsw_stock_drive` on the loaded inputs, replacing the fixed fill values; any input not loaded refuses the key-up with the not-known reason. HF keeps the stock's behaviour (no change with our power step). Check locally that the computation from this unit's backup and EEPROM reproduces the HF reads in the files above exactly; say in the report whether it does, never the values themselves.
3. **PA9 on HF**: high together with PB1 on HF key-ups, as the stock's keyed read shows, set only after every check passes (unlike the stock's press handler), and dropped in the unkey and trips as now. Say whether the stock does the same on a CAT key-up, if the image settles it; if not, say not known.
4. **The rest of the fill**: the skip flag from the keyed read; the tuner codes and expander 1 bits 8-10 checked against the keyed expander caches (`0x24000b20`-`3f`, TX against receive) and filled if they match tx-static's sequence; DAC roles per band as tx-power named them. VHF/UHF stays not known until its keyed read (the SWD link dropped during it): leave VHF/UHF refused, with one place to confirm it.

Tests use made-up values only: no value from this unit in the repository, in a test, a comment or the report. TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. Each behaviour with a host test shown failing with it taken out (say which edit).

## Leave alone

The EEPROM and calibration: read only, never written. `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tc-*`. Every run through `tools/capped.sh`.

## Checks

On your final code (also tx-power's, which didn't finish): `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-cal-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-cal.md`, at most 30 lines: each input and its source, what was built with file:line, whether the local check matched, the fill's state per entry, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

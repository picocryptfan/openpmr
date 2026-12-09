# hf-power: the HF power steps give the stock's power, by the stock's own rule and this radio's table

Agent: pmr171-dev, Opus high (the PA's output). Call budget 70, hard: 10 for reading, 38 for the work, 22 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 23:31 UTC by the coordinator.

## Why

The owner asked for the power settings with their safeties. HF transmit is on in master, but our power steps set UHSDR's `tx_power_factor` (UHSDR's power-adjust tables, a square root, /400 below 8 MHz), which no one has compared with the stock: the watts at any of our steps are not known (`docs/reports/tx-review-3.md` finding 4). The stock sets HF power only by that factor, from a per-band, per-step table in the serial EEPROM, capped at 0.55 (`git show origin/tx-hfpower:docs/reports/tx-hfpower.md`, read it whole: 24 lines; its §4 is this job).

## Start

Worktree `/home/user/Work/pmr171-wt/hf-power`, branch `hf-power` in both repositories (main f4c97774, fork 09f524e1: master). Read by search and ranges: the hf-power report, `firmware/eepromcal/` (the read-only import, the block at 0x1000), `radio_management.c` near :406, :509 and :545, `uhsdr_board.h:119`, the power-limit code (`firmware/txprotect`), `docs/hardware-reference.md` "Variant bytes". On this radio our board variant `pmr171_board.a` reads 2 (SWD, receive, 8 Dec 2026 23:2x UTC); whether our numbering is the stock's `ts+0x5cf` is for you to settle from the code.

## Do

1. **Which rule this radio uses**: settle the variant mapping; for variants 0-2 identify the u16 row at `0x24017014+0x286` (which ids, where the stock loads it from) statically with `tools/stock-ana.sh`; listings stay outside the repository. If it can't be settled, stop there and say what would settle it.
2. **Import**: table B and the u16 row in the existing read-only import (never a write to the serial EEPROM), keyed by model and variant as the other tables are; anything not loaded or out of range refuses HF TX with "TX values not known", never a default.
3. **The steps**: on the PMR-171 HF path set the factor by the stock's rule for the unit's variant, our power steps mapped to the stock's S (0-20 on range 0, 0-10 on range 1; say how ours map and what the screen and the link's STATE power show), keeping the 0.55 cap and the fold-back to the lowest step. Other models and VHF/UHF unchanged.
4. **Tests**: host tests on made-up tables for each variant path, the cap, a missing table refusing, and the mapping; each shown failing with its code taken out (say which edit). Add the factor at each step for 14.2 MHz to the check struct (`pmr171_txcal_check`, a new field at its end, its size and magic noted) so the coordinator can read it in receive before keying.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds, the watt limit included. `PMR171_DAC_VU` and `PMR171_VU_CONFIRM` stay 0. No calibration value of this radio goes in the repository.

## Leave alone

`tools/swd/`, `firmware/txswitch/`'s DAC rules. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hfp-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/hf-power-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/hf-power.md`, at most 30 lines: the variant and the rule with their source, the import, the mapping, the check struct's new field and address, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

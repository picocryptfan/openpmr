# swr-power: the SWR sweep at the stock's scan power, and saying so when it reads nothing

Agent: pmr171-dev, Opus high (it keys the transmitter). Call budget 55, hard: 12 for the stock trace, 20 for the work, 23 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 02:04 UTC by the coordinator.

## Why

The owner, 9 Dec 2026 02:04 UTC, on master e42f6058: "Vswr sweep doesn't seem to do anything. maybe power is too low?" Our sweep keys UHSDR's tune at `PA_LEVEL_MINIMAL` (`pmr171_swrsweep_glue.c:55`), which with hf-power is the stock's step 1, 1/20 of full drive on HF (`docs/reports/hf-power.md`). Whether the SWR bridge reads anything there is not known, and the sweep shows nothing when it doesn't.

## Start

Worktree `/home/user/Work/pmr171-wt/swr-power`, branch `swr-power` in both repositories (main 29306de1, fork 899e46e8: master). Read by search and ranges: `docs/reports/swr-ui.md`, `firmware/swrsweep/`, the glue, the SWR meter's reading floor (`firmware/meters` or the glue that turns forward and reflected into SWR), `docs/stock-firmware.md` (VSWR scan, menu 8). `tools/stock-ana.sh` for the image; listings outside the repository.

## Do

1. **The stock's scan**: trace the stock's VSWR scan: the power (step, factor or DAC values) it keys at on HF, the dwell per point, the forward power below which it shows no SWR, and what it shows then. Addresses; what isn't settled said so.
2. **Ours**: the sweep keys at the stock's scan power, never more (the watt limit, the SWR trip and every TX check hold, as now); if the stock's isn't settled, keep the lowest step and say so. Each point with forward power under the bridge's floor shows "no reading" and the sweep ends with a plain message ("No SWR reading: power too low") instead of a blank plot.
3. **Tests**: host tests for the power choice and the no-reading path; a panelsim scene of the message; each shown failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/swp-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/swr-power-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/swr-power.md`, at most 25 lines: the stock's scan with addresses, what changed with file:line, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

# power-steps-2: no stored power from an earlier build or a channel ever loads as a higher step

Agent: pmr171-dev, Opus high (the PA's output). Call budget 50, hard: 5 for reading, 22 for the work, 23 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what is left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 02:02 UTC by the coordinator.

## Why

`docs/reports/power-steps.md` lines 28-29: a level saved by an earlier build loads as another step (0.5W, level 4, becomes step 16; tune 5 becomes step 15), and channel power and CHAN_INFO still carry UHSDR's levels. A user updating from test.8 could transmit at a much higher step than they set.

## Start

Worktree `/home/user/Work/pmr171-wt/power-steps`, branch `power-steps` in both repositories (main 3023de27, fork f16235d1), carrying on from it.

## Do

1. **The store**: a power level stored by an earlier build (tell old from new by the store's own version or a marker you add; say which) loads as step 1, the safe choice (the user turns it up); a stored tune choice keeps its meaning ("as TX power" stays that). Host test from an old store's bytes.
2. **Channels**: a channel's stored power level maps to a step no higher than the same drive (FULL 20, 5W 5, 2W 2, 1W 1, 0.5W 1) on recall, and CHAN_INFO and the web app's channel view show steps on the PMR-171; other models unchanged. Host and web tests.
3. Each shown failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Every run through `tools/capped.sh`. Scratch under `$CLAUDE_JOB_DIR/tmp/ps2-*`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/power-steps-2-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Append a "Stored power" section to `docs/reports/power-steps.md` (at most 12 lines): what changed with file:line, tests and whether each failed before, checks with counts, the ELF. Hand back at most 4 lines.

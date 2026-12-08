# tx-drive: DAC1 started as the stock does, the band split decoded, the new refusal joined to the TX indicator's table

Agent: pmr171-dev, Opus high (the PA's bias and drive). Call budget 70, hard: 8 for reading, 45 for items 1-3, 17 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 8 Dec 2026 16:19 UTC by the coordinator.

## Why

The owner wants a release today with working TX. `tx-path` (report `docs/reports/tx-path.md`, read it whole) put in the PG10 PTT and the stock's TX steps, but every key-up is refused until its not-known table (`firmware/txswitch/txswitch.c:14`) is filled from a sitting with the owner, and DAC1, which drives the PA's bias and drive, is never started on the PMR-171 (no `MX_DAC1_Init`; the pin check fails an image with the DAC clock on). This job makes everything ready so that after the sitting only the table's values change.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-drive`, branch `tx-drive` in both repositories (main 47e5e736, fork 04dd0d78: master's integ-12 with battery-colour and tx-indicator, plus tx-path merged; the three Makefile conflicts were joined by hand, check them). Read by search and ranges only: `docs/reports/tx-path.md`, `docs/reports/tx-static.md` (steps 1 and 10, the unkey, the SWR trip), `docs/reports/tx-indicator.md`, `firmware/txrefuse/`, `firmware/txswitch/`, `tools/check-pmr171-pins.py`'s DAC rule, `docs/pin-map.md` rows for PA4 and PA5.

## What to do

1. **Join the refusal**: `TXPR_TX_NOT_KNOWN` ("NO TX: TX VALUES NOT KNOWN") in `firmware/txrefuse`'s one table, so it shows on screen, goes out as PTT_STATE with its code, and the web app and `docs/protocol.md` name it like the others. Host test.
2. **DAC1**: set up as the stock sets it up (read its DAC init in the stock image with `tools/stock-ana.sh`, as tx-static did: mode, output buffer, trigger, which pins; any listing stays outside the repository). Both channels written 0 before the outputs are enabled, at start-up and at every unkey and trip; nothing but the TX steps and `RadioManagement_DisablePaBias` writes them (check UHSDR's speaker-volume use of DAC channel 1, `codec.c:131` and `test_spkvol`, and every other DAC writer: list them in the report, each with what you did). Change the pin check's DAC-clock rule as narrowly as the stock's set-up allows, with its negative test. While the table isn't filled, the key-up stays refused as now, so this build still can't key.
3. **The band split**: decode `0x0806d1a0` statically for where the stock switches from PB1 (HF) to PA9 (VHF/UHF), fill `.vu_from_hz` and its known bit if it settles it; else say what would.
4. **The fill**: make filling each remaining entry one edit in one place, and add a host test that a filled PMR-171 row keys in the stock's order and unkeys fully on every end of TX (PTT release, keep-alive lapse, link close, TX timer, SWR trip). In the report, per entry: the SWD read that fills it (from tx-static's read list and tx-path's table) and the exact line to change.

TX Lock's default and the TX range's default stay exactly as they are. The SWR trip, the TX timer, the battery and temperature trips and every TX check hold on every path. Each behaviour with a host test or panelsim check shown failing with it taken out (say which edit).

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/td-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-drive-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-drive.md`, at most 30 lines: per item what was built with file:line, the DAC writers, the fill table, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

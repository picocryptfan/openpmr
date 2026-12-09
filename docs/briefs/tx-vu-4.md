# tx-vu-4: the meter's trims follow the drive's band between bands; a move in TX never raises the power factor

Agent: pmr171-dev, Opus high (the SWR trip and the watt limit). Call budget 60, hard: 10 for reading, 25 for the changes and their tests, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count. Never end a turn or hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
`tx-review-8` (`/home/user/Work/pmr171-wt/tx-review-8/docs/reports/tx-review-8.md`, read it whole) found one must-fix in `tx-vu-3`, and it holds 1.0-beta1-test.9: between bands the drive now comes from the nearest band, but the meter's forward trim stays x1 (`pmr171_meters_glue.c:70,76`, plain index 17), so the SWR trip and the watt limit read looser there than at that band.

## Start
Worktree `/home/user/Work/pmr171-wt/tx-vu-4`, branch `tx-vu-4` in both repositories (main 82113ddf, fork 1d8ebd8c: everything for test.9, the version set). Read `docs/reports/tx-vu-3.md`, then the review's file:line.

## What to do
1. **Must fix**: between bands, the meter's forward and reflected trims come from the same band the drive does (`Pmr171EepromCal_TxBandIndex`), or for each trip the more cautious of the two neighbours: pick the one that can never read looser than either neighbour, and say why. The review's breaking input (15.000 MHz with 20 m's trim) as a host test, failing with the fix out; a test that the SWR trip and the watt limit read the same at a frequency between bands as at the band they take their values from.
2. **Should fix**: a move while keyed never leaves the power factor above what a fresh key-up at the new frequency would get (`pmr171_txswitch_glue.c:108`, `radio_management.c:1589`); a test. The 630 m question (the other neighbour has no row): answer it with file:line, and if the factor can then come out above what a key-up in band would get, fix it the same way.

TX Lock's default, the TX range's default, the power steps, the watt limit, the SWR trip and every protection stay as they are, and nothing refuses TX between bands (the owner, 9 Dec 2026: "don't restrict it either"). No text about TX outside the ham bands in docs or comments meant for users.

## Leave alone
Calibration data, the EEPROM, `tools/swd/`, `firmware/dmr/`, `firmware/dmrboot/`, the channel record, `pmr171_release.h`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/txvu4-*`. Every run through `tools/capped.sh`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-vu-4-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-vu-4.md`, at most 15 lines: per item what changed with file:line, the tests and which failed with their edit out, checks with counts, the ELF. Hand back at most 4 lines.

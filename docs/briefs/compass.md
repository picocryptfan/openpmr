# compass: the stock's compass and motion sensor, found and driven

Agent: pmr171-dev, Opus high (a sensor on the soft I2C bus that the TX expanders share). Call budget 65, hard: 15 for the stock trace, 28 for the driver, 22 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what is left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 02:02 UTC by the coordinator.

## Why

The owner, 9 Dec 2026 02:02 UTC: "Compass module code is missing from compass". Our GPS app's compass shows only the GPS course: `docs/reports/app-gps.md` line 7 (no magnetometer driver). The stock has a motion-sensor driver (V3.3.2, "MPU6050", heading and attitude: `docs/stock-firmware.md` lines 207, 258); `docs/hardware-unknowns.md` row 21: an LIS3DH-class part at 8-bit 0x32 or an MPU-6050/9250 at 7-bit 0x68 with an AK8963, whether either is fitted not known.

## Start

Worktree `/home/user/Work/pmr171-wt/compass`, branch `compass` in both repositories (main 29306de1, fork 899e46e8: master). Read by search and ranges; `tools/stock-ana.sh` for the image, listings outside the repository.

## Do

1. **The stock**: trace its sensor code statically: the bus and address, every register written and read, the start-up, how heading and attitude are computed (a magnetometer, or not), any calibration and where it's kept, and what the screen shows. Facts with addresses; what isn't settled said so.
2. **The probe**: at start-up our firmware reads the stock's sensor's id registers, read only, the way the stock does, and keeps the answers in a struct at a symbol for an SWD read in receive (name it and its layout in the report), so the coordinator can tell which part is fitted.
3. **The driver and the app**: if the stock's code settles the part, drive it as the stock does and show heading (and attitude if the stock does) in the GPS app's compass, the GPS course as the fall-back with no sensor; never on the bus while the TX switch's expander writes run (the same rule as the FM chip; say how). Host tests on recorded register values; a panelsim scene; each shown failing with its code taken out.
4. **Unknowns**: update row 21 with what the trace settled and what the probe read will settle.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Every run through `tools/capped.sh`. Scratch under `$CLAUDE_JOB_DIR/tmp/cmp-*`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/compass-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/compass.md`, at most 30 lines: the stock's sensor code with addresses, the probe's symbol and layout, the driver with file:line, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.

# tx-enable: transmit blocked by an old receive-only key rule and a calibration that never loads

Agent: pmr171-dev, Opus high. Call budget 60, hard: 10 for reading, 32 for the fixes and tests, 18 for the build, checks and the report. Written 7 Dec 2026 15:34 UTC by the coordinator. An Opus xhigh review follows before any key-up: write for it.

## What the owner saw (7 Dec 2026, the first TX test, TX lock off)

Holding TUNE shows "Sends: off in this receive-only image". At boot the radio says TX is not possible, PA bias 0. Nothing was keyed. The coordinator's SWD reads on the running image: `ts.tx_disable` 0; `pmr171_board` model 6, a 2 (known, "PMR-171"); `pmr171_eepromcal_result` 0x12 (bad type), `pmr171_calib_imported` 0; `ts.pa_bias` 0, `ts.pa_cw_bias` 0, `ts.tx_power_factor` 0.0. On 30 Nov the stock firmware's own cache also showed no usable EEPROM type (`~/Work/pmr171-re/swd/runs/20261130T*-eeprom-cache.txt`): so where this unit's calibration really lives is open (the serial EEPROM with a type our table refuses, or the stock's flash config store in sectors 14-15, UHSDR's flash format).

## Start

Worktree `/home/user/Work/pmr171-wt/tx-enable`, branch `tx-enable` in both repositories, from today's local merge (main 05c2f317, fork 04e75e15: smeter-fix, settings-move-9, ui-fixes, dsp-fix). Read `docs/reports/eeprom-import.md`, `docs/reports/calib-format.md`, `firmware/uikeys/uikeys.c` around 500-510 and `pmr171_uikeys_glue.c` around 573. Grep, read ranges.

## What to do

1. **TX holds**: `uikeys.c:509` gives every TX hold "Sends: off in this receive-only image" and `pmr171_uikeys_glue.c:573` returns on `o.tx`, in every image: a leftover from the receive-only builds. Only the receive-only image (`PMR171_RX_ONLY`) says that; the TX image sends each hold (TUNE hold the tune carrier, DOT hold the carrier, NUM hold the auto-call) through the same TX request as PTT, so the TX policy, TX lock and every protection apply. Tests that fail before.
2. **The calibration**: find why the import says bad type here and where the unit's calibration is. Sources, read only: the serial EEPROM over our soft bus (the code's path), the local stock flash backup `~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, the sector 14 reference `~/Work/pmr171-re/swd/sector14-20261207/`. Make the import read the unit's own PA bias (7), CW bias (153), power per band (97-131), SWR coupling, voltmeter (178), dBm (379) and IQ from where they really are. Never write the EEPROM or sectors 0, 14, 15. Add SWD-readable diagnostics (the type byte read, the source used, the result) so the coordinator can confirm on the radio.
3. **No calibration, no TX, said plainly**: when no calibration loads, TX stays refused and the key line and start-up screen say "No calibration found: TX off", never a silent bias 0 or power factor 0.
4. **The S-meter**: once dBm (379) is imported, the model offset of -12 dB (`Pmr171RfPath_DbmOffset`, from smeter-fix) must not count twice. Work out what the imported value changes and set the offset so the no-antenna floor stays about S1 (measured today with the -12: -117 to -121 dBm from 1.9 to 146 MHz). Show the arithmetic.

## Rules

Builds only through `tools/build-uhsdr.sh` (it waits for the lock); copy the ELF you build to `build/flash/<job>-<fork hash>.elf` and check it exists (two jobs forgot today). No `openocd`, no radio, no USB serial port: the coordinator flashes and reads. Tests through `tools/capped.sh`, with timeouts above their length (`make -C firmware check test` takes over 15 min, panelsim over 5). Scratch under `$CLAUDE_JOB_DIR/tmp/<job>-*`. Not `STATUS.md`, `README.md`, `CHANGELOG.md`. Never commit anything from `~/Work/pmr171-re/` (stock firmware, dumps, calibration): read it, describe it in your own words, never copy values into the repository. Commit and push after each step. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Checks

`make -C firmware check test` in full, `tools/panelsim/check.py` all scenes, `tools/build-uhsdr.sh firmware-pmr171` with no new warnings, flash guard and layout, bank 1 free.

## Report

`docs/reports/tx-enable.md`, at most 25 lines: each cause with its line, each fix, where the calibration is (offsets, never values), the tests and whether each failed before, the S-meter arithmetic, the checks, the ELF path, what the coordinator should read over SWD after the flash, Next. Commit it alone, push both branches. Hand back at most 4 lines.

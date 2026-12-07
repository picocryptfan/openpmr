# tx-enable-2: import the calibration when the EEPROM's type byte is blank

Agent: pmr171-dev, Opus high (the calibration sets PA bias and power: safety). Call budget 45, hard: 5 for reading, 20 for the fix and its tests, 20 for the checks and the report (the full test run takes over 15 min and panelsim over 10: wait for them inside the budget; never hand back with a run going). Written 7 Dec 2026 16:21 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/tx-enable-2`, branch `tx-enable-2` in both repositories, on `tx-enable` (main 5a32fcce, fork 5d89ad8b). Read `docs/reports/tx-enable.md` first.

## What the radio showed (coordinator, 7 Dec 2026 16:20 UTC, tx-enable-5d89ad8b flashed)

`pmr171_eepromcal_result` 0x12, tries 3, got 0x049A (full), I2C stalls 0, `pmr171_eepromcal_head` = ff 00 00 01 00 6b f4 b8, `pmr171_saved_head` ff 00. The stock's RAM cache of 30 Nov 15:11 starts 10 00 00 01 00 6b f0 d0. So the read is right, with no shift: bytes 1-5 match, and bytes 6-7 are a value the stock saves. Byte 0 on the chip is 0xFF, blank; the stock works out type 16 itself and keeps it only in RAM. The slow retries didn't matter. `pa_bias`, `pa_cw_bias`, `tx_power_factor` 0.

## The fix

1. When byte 0 is 0xFF and byte 1 is 0x00 (in use), take the type from a table keyed by model id and board variant (PMR-171 {6, 2}: 16; TBR-119 and Q900 rows say unknown until measured, so they keep refusing), and import. Any other byte 0 outside the known types still fails as now. Never write the type, or anything, to the EEPROM: read only, as now.
2. Since the type byte no longer vouches for the data, check every imported value the TX path uses (PA bias, CW bias, the power factors per band, dBm 379, and the rest the import sets) against a plausible range before use. One value out of range means no import at all: the result says which id, and TX stays refused with "No calibration found: TX off". Take the ranges from the stock's own limits where `docs/stock-firmware.md` or `docs/reports/calib-format.md` gives them, else from the UHSDR menu limits for each id; say which in the report. Never copy this unit's calibration values into the repository or the tests: tests use made-up values.
3. Drop the two slow retries if they serve nothing now, or keep one and say why.
4. The `uimodes` leftovers: "Sends: off in this receive-only image" for FT8 and CQ (`firmware/uimodes/`), only under `PMR171_RX_ONLY` as `tx-enable` did for the holds.
5. Host tests, each failing before: blank type with in-use 0x00 imports on the PMR-171 row and refuses on an unknown model; an out-of-range value refuses the whole import; FT8 and CQ send in the TX image.

## Checks and hand-back

`make -C firmware check test` in full; `tools/build-uhsdr.sh firmware-pmr171` (the build lock: others build), no new warnings, flash guard, layout, EEPROM check (no write call); `tools/panelsim/check.py` all scenes. ELF to `build/flash/tx-enable-2-<fork hash>.elf` in the main checkout (`/home/user/Work/pmr171-open-source/build/flash/`), checked to exist. No `openocd`, no radio, no USB serial port: the coordinator flashes and reads, and wants after the flash: the result, the source, and `ts.pa_bias`, `pa_cw_bias`, `tx_power_factor`, `dbm_constant` (give their offsets from `ts`). Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tx2-*`; every run through `tools/capped.sh`.

Report `docs/reports/tx-enable-2.md`, at most 20 lines: the fix with its lines, each range and its source, the tests and whether each failed before, the checks with counts, the ELF, the SWD reads wanted, Next. Hand back at most 4 lines.

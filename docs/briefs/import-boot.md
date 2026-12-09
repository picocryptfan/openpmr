# import-boot: the start that imports the calibration keeps it in RAM and in the store

Agent: pmr171-dev, Opus high (TX calibration, refusals and the settings store). Call budget 60, hard: 12 for reading, 25 for the changes and their tests, 23 for the checks and the report. Run times on this busy machine: a build 3-6 min, panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count. Never end a turn or hand back with a run going. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
The release candidate 1.0-beta1-test.9 (main 9e4a3e6b, fork d4b726b4) on the radio, 9 Dec 2026 18:20-18:42 UTC, installed over a freshly restored stock flash, read over SWD:
- Start 1: `Flash_Init` failed (`pmr171_store_state` [0] 0x30001, [2] 0x106: `PMR171_ST_PROGRAM` at flash word 1 of sector 10, [3] 0x2: `HAL_FLASH_ERROR_PGS_BANK2`); config store ERROR, TX refused with reason 16 (no calibration). Not this job: a later one.
- Start 2 (a restart): the store formatted, `Pmr171EepromCal_Import` ran (result IMPORTED, source EEPROM), then `UiConfiguration_LoadEepromValues` found no record (`mv_cfg_has_record`, fork `ui_configuration.c` near 1355-1362) and gave every setting its default, the `Calib_Val` ones too: `ts.dbm_constant` read 0 in RAM and the S-meter read about 25 dB high on 80, 40 and 20 m (`Pmr171RfPath_DbmOffset`, `pmr171_rfpath_glue.c` near 146, moves the offset once `Pmr171EepromCal_Loaded()`).
- The saves on that start wrote the defaults over the imported values: start 3 imported again (IMPORTED, S-meter right), start 4 read ALREADY.
So on the start that imports, `Loaded()` is true while RAM holds UHSDR's defaults for every calibration setting (power factors, PA bias, frequency, dBm, trims), and TX is allowed with them. Every install over the stock goes through that start. TX Lock is on by default there, but the release text asks testers to turn it off.

## Start
Worktree `/home/user/Work/pmr171-wt/import-boot`, branch `import-boot` in both repositories (main 9e4a3e6b, fork d4b726b4). Read by search and ranges: `uhsdr_main.c` 405-425 (the import, `LoadTx`, `UiDriver_Init`, `UseCoupling`), `Pmr171EepromCal_Import` and `Pmr171EepromCal_Loaded` (`pmr171_eepromcal_glue.c`), `UiConfiguration_LoadEepromValues` and `UiConfiguration_ReadConfigEntries`, where `UiConfiguration_SaveEepromValues` runs at start-up, `firmware/eepromcal/eepromcal.c` (the table).

## What to do
1. **Must fix**: on the start that imports, RAM ends up holding the imported values (the store's), not the defaults, and nothing later on that start saves defaults over them or over `EEPROM_PMR171_CALIB_IMPORTED`. If that can't be done safely, TX is refused on that start with its own reason and the S-meter offset stays as with no calibration until a restart. Prefer the first; say why with file:line. A host test of the sequence (blank store, import, load with no record, the start-up saves): the imported values and the imported mark survive in RAM and in the store, and `Loaded()` is true only when RAM holds them; failing with the fix out.
2. Every id the import writes (the table, the forward and SWR trims, the TX levels) gets the same treatment; check `Pmr171EepromCal_LoadTx` and `Pmr171EepromCal_UseCoupling` on that start, and the other settings a no-record load defaults (they stay defaults: only the calibration ids change).
3. Don't touch the store's flash code (`uhsdr_flash.c`): start 1's failure is another job.

TX Lock's default, the TX range's default, the power steps, the watt limit, the SWR trip and every protection stay as they are. No text about TX outside the ham bands.

## Leave alone
Calibration data, the EEPROM, `tools/swd/`, `firmware/dmr/`, `firmware/dmrboot/`, the channel record, `pmr171_release.h`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/impb-*`. Every run through `tools/capped.sh`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/import-boot-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/import-boot.md`, at most 15 lines: what changed with file:line, the tests and which failed with their edit out, checks with counts, the ELF. Hand back at most 4 lines.

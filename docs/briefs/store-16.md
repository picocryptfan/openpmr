# store-16: the first start after installing over the stock sets up the settings store

Agent: pmr171-dev, Opus xhigh (the settings store's flash writes; four jobs have worked on this store's first start before). Call budget 90, hard: 20 for reading, 30 for the cause and the fix with host tests, 25 for device rows, 15 for checks and the report. Run times on this busy machine: a build 3-6 min, panelsim 15-25 min, `make -C firmware check test` 30-45 min, a device cycle (restore, flash, boot, read) about 3 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count. Never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026, of the first start after installing test.9 over the stock ("TX is refused and nothing is saved until a restart"): "You have to fix that."

Seen on the radio twice (9 Dec, 18:21 and 19:55 UTC), each time `tools/swd/run.py restore-all --write` (the stock back, sectors 10-13 and 1-9), the stock running a while, then `flash-boot-test <elf> --write` of test.9 (fork 097bd2ea's code, `/home/user/Work/rc/1.0-beta1-test.9/fw.1.elf`), read over SWD about 25 s after the start:
- `pmr171_store_state` (0x2400016c) = 0x30001 0xffff 0x106 0x2: `Flash_Init` failed; CR1 and CR2 were locked before the unlock, CR2 unlocked after; the first failure `PMR171_ST_PROGRAM` at flash word 1 from sector 10; bank 2's error code `HAL_FLASH_ERROR_PGS_BANK2` (0x2000 >> 12), no SR2 error bits kept.
- Sector 10's flash word 0 holds the receive mark; word 1 is blank. `ts.configstore_in_use` 0x05 (error), the calibration not imported, TX refused with reason 16.
- After a restart (`reset run` by openocd) the page read as receiving, `Flash_Init` programmed word 1 and everything after it passed: store valid, the import ran, 117 saves OK.
So `Flash_Format` (fork `misc/v_eprom/uhsdr_flash.c`: erase page 0, erase page 1, program word 0, program word 1) fails at its second program, and a later single program of the same word passes. Whether a USB stick install or a power-on start does the same: not known (nobody can power-cycle the radio; it runs on its battery).

## Start
Worktree `/home/user/Work/pmr171-wt/store-16`, branch `store-16` in both repositories (main d1afdda8, fork 097bd2ea). Read `docs/reports/store-13.md`, `store-14.md`, `store-15.md` (their causes and what's left), then `uhsdr_flash.c` by search: `Flash_Format`, `Flash_Check_And_EraseIfNeeded`, `Flash_Erase`, `Flash_Program`, `pmr171_flash_ready`, `pmr171_flash_done`, `pmr171_readback`, the D-cache handling, and the HAL's `HAL_FLASH_Program` and `FLASH_WaitForLastOperation` for bank 2. RM0433's PGSERR, INCERR and WBNE rules: say which page of which document you used, or that it wasn't to hand.

## What to do
1. **The cause**: what in the format's sequence (two erases, then two programs) leaves bank 2 so that the second program raises PGSERR. Rank the candidates; settle them with device rows where the code can't (below), each row's evidence in your report.
2. **The fix**: the first start after an install over the stock (and over a blank store) ends with a valid store, the calibration imported, and no restart. If the cause can't be removed outright, a retry that is safe for a flash word (a word is programmed once per erase: never reprogram a word that may have been written; say how you know it wasn't) is acceptable only with the cause explained. A host test in `firmware/test` (the flash store's stub, `test_flash_store`) that fails with the fix out.
3. **On the radio**: the fix's build installed over a freshly restored stock, three times if the budget allows: each start 1 reads `pmr171_store_state` clean, `ts.configstore_in_use` 0xFF, `pmr171_eepromcal_result` 1 (imported) and the S-meter's dBm constant non-zero (print only zero or not), then a restart reads ALREADY (2).

## Device rows
Allowed: `tools/swd/run.py` rows (`restore-all --write`, `flash-boot-test <elf> --write`, `diag`, the guards in `docs/device-runs.md`), openocd memory reads with the core running, `reset run`, and an SWD erase of sectors 10-13 only, if a row needs a blank store. At most 10 install cycles. Never sectors 0, 14 or 15, never the serial EEPROM, no halt-and-poke of flash registers outside a row. No key-up, no CAT, no serial port at all. Each run through `tools/capped.sh`. Leave the radio running your final build, its store valid, and say so.

## Leave alone
`tools/swd/` code, `firmware/dmr/`, `firmware/dmrboot/`, the calibration code, TX code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/st16-*`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/store-16-<fork hash>.elf`), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/store-16.md`, at most 25 lines: the cause with its evidence, the fix with file:line, the tests and which failed with the fix out, the device rows and their readings, checks with counts, the ELF. Hand back at most 4 lines.

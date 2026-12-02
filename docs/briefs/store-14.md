# store-14: the store's first program reads back blank

Agent: pmr171-dev, Opus high (flash programming; the unit's calibration lives in sectors our code must never touch). Call budget 30, hard: about 6 for reading, 16 for the trace, the fix and tests, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 03:05 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `rx-waterfall-4` works beside you on the panel and waterfall: leave those alone.

## Start

Worktree `/home/user/Work/pmr171-wt/store-14`, branch `store-14` in both repositories (master 0ba1abc or later, fork `pmr171` c6e4d628). Read `docs/reports/store-13.md` and `docs/reports/boot-handover.md` (on master after the coordinator's merge) first.

## Evidence (SWD, 2 Dec 2026)

- Every start of images R2 and R3 fails the store: on the first start after a restore, word 0 of sector 10 (0x08140000) reads blank after 16384 or more reads and is still wrong after a second issue (Flash_Init 0x0001, state 0x05); after a plain reset the same on word 1 (0x08140020). A minute later SWD reads our 32-byte mark at 0x08140000. Records `~/Work/pmr171-re/swd/runs/20261202T023307Z-diag-image-r2-store13.txt`, `…T025122Z-diag-image-r3-store13.txt`, `…T025124Z-flash-state.txt`.
- Live at 02:58 UTC: FLASH_CR2 0x31 (locked, PSIZE 3), SR2 0.
- store-13 found the program ends after both waits saw bank 2 idle. boot-handover's lead, not traced: the H7 starts programming a 256-bit flash word only when all 32 bytes are in the write buffer or force-write (CR2 bit 6) is set. If our code writes fewer bytes, or skips words that are already 0xFF, or waits only on BSY and QW while WBNE stays set, the read-back sees blank until something later completes the word. The caches are ruled out (boot-handover).

## What to do

1. **The trace:** our program path in `uhsdr_flash.c` and the PMR-171 store glue: the bytes and accesses per program (width, order, any skipped words), PSIZE, FW, which SR2 bits each wait reads and in what order, the error flags checked, the read-back's address and timing. Say which step fits all the evidence, including word 1 after a plain reset.
2. **The fix:** each flash word written whole, in order, then the wait on WBNE, QW and BSY with the error flags checked (or FW where a partial word is meant); a host test in the flash fake that fails without it, if the fake can model the write buffer, else add that model. Error results reach the diag block as now.
3. **A read plan** in `docs/device-runs.md` under "Plan: store-14": what the coordinator reads after the next flash (the existing store-13 rows plus FLASH_SR2 and CR2) and what each result means.

## Leave alone

Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the guard that refuses them stays as it is (say in the report that you checked it). `MPU_Config`, the linker script, start-up code, the panel and waterfall, `firmware/txpolicy/`, the TX path. Commit nothing from `vendor/` or `swd/`. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/store14-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/store14-checks.log` (allow two waits). Write the checks line only from the finished log. Leave no process running.

## Report

`docs/reports/store-14.md`, at most 40 lines: the cause and how sure, each commit with its tests, the guard check, the read plan's place, Next. Branch pushed in both repositories. Hand back at most 5 lines.

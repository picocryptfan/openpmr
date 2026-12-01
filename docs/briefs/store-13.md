# store-13: the store's program lands, but the read-back right after it sees it erased

Agent: pmr171-dev, Opus high (the flash store: code that writes flash). Call budget 32, hard: about 8 for reading, 3 for device reads, 13 for the fix and host tests, 3 for the checks, the last 5 for the report. Written 1 Dec 2026 23:45 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image). `js8-web` runs beside you on `web/` only.

## Why

Image O (master 9cc5d5a, fork c3b6d0dc: store-12's re-issue and store-review-3's MPU record) was flashed at 23:40 UTC after `restore-all --write` (`verify-store`: sectors 10-15 match the backup). Records in `~/Work/pmr171-re/swd/runs/` (read the part from `== summary`):

- `20261201T234038Z-diag-image-o.txt` (about 2 s after the start): store state 0x0000ffff, "flash start not run".
- `20261201T234056Z-diag-image-o-2.txt` and `20261201T234150Z-diag-image-o-3.txt`: "store failure 0x90000008 0xffffffff: read back blank after 4 reads, still blank after one re-issue, flash word 0 of sector 10 (0x08140000)"; Flash_Init failed, code 0x0001; every setting at its default. `mpu left`: none of regions 3-15 on before `MPU_Config` (the bootloader leaves none: ruled out).
- `flash-state`, 23:41 UTC, a minute later: sector 10 word 0 holds our valid mark (8 words, not blank); SR2 0x00010000 (EOP only), CR2 locked, ECC_FA2 0, no write protection.

So the program lands, but after Flash_Init's four reads and its re-issue, which therefore programmed a word that wasn't erased. This is the same pattern as image K (the word landed, only the first read was wrong) and N ("every second program dropped"). It's a wait or read-visibility fault, not a dropped program.

## Read only

`docs/reports/store-12.md`, `store-review-3.md`, `rx-readback.md`. In the fork, by function: `misc/v_eprom/uhsdr_flash.c` (the program, the wait, `pmr171_readback`, the re-issue), the HAL calls it makes (`HAL_FLASH_Program`, `FLASH_WaitForLastOperation` and the bank it's given), `basesw/ovi40-h7/Src/main.c` `MPU_Config` (region 2: does it cover 0x08140000-0x081BFFFF?), and the D-cache set-up. In `tools/swd/run.py`: `diag`'s store words and `flash-state`.

## What to do

1. **The cause, from the code:** check each of these:
   - the wait polls the right bank's QW, BSY and WBNE (bank 2: SR2), after a `__DSB()`, for long enough;
   - the read-back is served by the D-cache or the AXI path, not the flash (region 2's base, size and attributes; `SCB_InvalidateDCache_by_Addr` before the read);
   - an SWD `diag` at about 2 s after the start can disturb it.
   Name the cause, or the two left and the read that splits them.
2. **The re-issue:** it just programmed a word that had landed. Remove it, or allow it only after the bank is shown idle and a read that can't be stale still shows erased. Fix both of `store-review-3`'s gaps: bit 31 and the first evidence are lost if the second issue fails (`uhsdr_flash.c` about l.540); a later note can replace a passed re-issue's note (l.191-198).
3. **The fix**, with host cases: a program that lands late, a read served stale, a second issue on a word that isn't erased (refused). A failure stays visible to `diag`.
4. **Plan** in `docs/device-runs.md` under "Plan: store-13": after the next flash, no `diag` before 30 s; then `diag`, `flash-state` and `verify-store`, and what each should show if the fix works.

## Leave alone

No write, reset or restore rows: no `--write`, no `--reset`, nothing from `WRITE_ROWS` or `RESET_ROWS`. The owner is away: no key presses, no TX. Never the serial EEPROM or flash sectors 0, 14 or 15; the guard stays. The UI and JS8 files. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits: the `tools/swd` tests if you changed `run.py`; and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/store13-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/store13-checks.log` (the store test alone takes about 6 minutes; the machine is loaded, so allow two waits). The ARM syntax check doesn't work outside the build: the coordinator's image build is the compile.

## Report

`docs/reports/store-13.md`, at most 30 lines: the cause with file and line, each item's commits and tests, Next. Branch `store-13` pushed in both repositories. Hand back at most 5 lines.

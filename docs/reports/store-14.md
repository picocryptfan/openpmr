# store-14: the store's first program reads back blank

Main `store-14` (4796dbd code and tests, bb0c30c plan), fork `store-14` (a9d80fd6). Based on master 65e6ae7 and fork c6e4d628.

## The trace (fork `uhsdr_flash.c` `Flash_Program`, the HAL's `HAL_FLASH_Program`)

- The brief's three leads don't match the code. Each program writes the whole 32-byte flash word, in order, as four 64-bit stores from a 32-byte-aligned buffer (`*dest++ = *src++` on `__IO uint64_t`), with no words skipped, 0xFF ones included. PSIZE is x64 (CR2 0x31, reset value, never changed). FW is never set and isn't needed for a whole word. Then `__DSB`, then the HAL's wait while any of BSY, QW or WBNE is set (fixed in the fork), then EOP cleared if set, then PG cleared, then `pmr171_flash_done`'s own wait on all three and its error-flag check. Before each program, `pmr171_flash_ready` checks the lock, waits on all three and clears any old errors.
- The read-back: `pmr171_readback` at the programmed address. Each try waits for bank 2 to be idle, takes any EOP and reads the 8 words under FAULTMASK. That's up to 0x40000 reads.
- What fits R2 and R3 (record 025122Z: `0x3c000009`, bit 31 clear): no EOP showed up after either HAL call returned. The re-issue check's `pmr171_eop_take` saw none, and SR2 was 0 when SWD read it afterwards. A program that ended after the HAL's wait would leave EOP set, since nothing clears it after Flash_Init fails. Both programs therefore ended inside the HAL's wait, and the HAL cleared EOP as usual. The flash then held the mark, as SWD saw. The core's reads stayed erased throughout: the reads are wrong, not the program. On the "word 1 after a plain reset" case: that start's first program is the valid mark at word 1 (word 0 was already there), so it is the same step on the next word. Confidence: medium. It rests on EOP being set at the end of each program, which store-13 saw on the device. How the reads come back stale is not known: the region is not cacheable, and a write that hit a cached line would update it anyway.
- One more risk this exposed: under this cause the second issue programs a word that is already programmed. The H7 allows only one program per flash word per erase.

## Fix (fork a9d80fd6, main 4796dbd)

1. The HAL keeps bank 2's SR2 as its program wait ends (`pmr171_hal_sr2`, set before it clears EOP). `Flash_Program` checks it. When the read-back sees the word erased throughout and the HAL saw EOP, the store records step 10 ("read back blank though the program ended") with the usual read-back fields and does not issue the word again. Step 9 stays for a wait that ended without EOP (image N's drop). Errors reach `pmr171_store_state` [2]-[3] as before. The fake HAL sets `pmr171_hal_sr2` the same way.
2. `run.py` `store_fail_line` decodes step 10.
3. Not done: FW and a write-buffer model in the fake. The code never leaves a word partly written, so neither applies.

Host case `case_stale_past_reads`: the program is held past every read, and the HAL saw EOP. On the base code it failed: line 764, a second issue ran (30/31). With the fix it passes (31/31).

## Guard

`pmr171_flash_guard.h` is unchanged; `git diff c6e4d628` on the fork touches only `uhsdr_flash.c` and `stm32h7xx_hal_flash.c`. Only sectors 10-13 are writable, so 0, 14 and 15 and the serial EEPROM are never erased or written.

## Tests

On main 4796dbd with fork a9d80fd6: `make -C firmware check test` finished with 0 build errors and 0 failing suites, and 23 suites reported 0 failed. Flash store: 31/31 cases. `tools/swd` `test_run.py`: 189 passed in 191.74s (0:03:11) (it includes the step 10 decode).

## Read plan

`docs/device-runs.md`, "Plan: store-14" (bb0c30c): the store-13 rows on A and B, plus FLASH_SR2, FLASH_CR2 and two SWD reads of 0x08140000, with what steps 8, 9 and 10 each mean.

## Next

- Coordinator: build the image from fork a9d80fd6, flash it, then run "Plan: store-14".
- If step 10 comes back, the next job traces the core's read path to bank 2 (the MPU region live at Flash_Init, the AXI read path), not the program. One way to get a read that can't be stale is the flash CRC unit over the word.

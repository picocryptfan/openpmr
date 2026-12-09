# store-16: the first start after installing over the stock sets up the settings store

Main `store-16` (7e9c92a4 test), fork `store-16` (3da190ae record, 9de6ba87 fix), from main d1afdda8, fork 097bd2ea. Times UTC, 9 Dec 2026. Sources: RM0433 Rev 9 from st.com (4.3.9 p. 164, 4.7.3 p. 194, 4.7.5 p. 195); ST's current HAL (`STMicroelectronics/stm32h7xx_hal_driver` master, `Src/stm32h7xx_hal_flash.c`), both fetched today.

## Cause (medium confidence: the code, the manual and ST's later HAL; the race itself not caught on the radio)
- RM0433: a write to a bank while its PG bit is clear is rejected and raises PGSERR (p. 164); the program is aborted, "nothing is changed", the write buffer flushed (p. 194).
- 1, fits every reading: PG2's set reaches the flash after the word's writes. HAL 1.2.0 `HAL_FLASH_Program` sets PG2 (a store to CR2, device memory) and writes the word right after (normal memory) with no barrier; ST's current HAL has `__ISB(); __DSB();` there. The HAL's own wait saw PGSERR2 (code 0x2000 alone), the word stayed erased, a later program of it passed.
- 2, low: a write to bank 2 with PG2 clear between `pmr171_flash_ready`'s clear and the HAL's first wait: the code there only reads, kicks the watchdog and copies to RAM.
- Ruled out: INCERR left pending (`FLASH_SetErrorCode` records every flag; the code held PGS only); the writes landing after the HAL cleared PG2 (the HAL couldn't then have seen it).
- test.9 failed 3 of 3 (two coordinator runs, row T9); row E, the same code plus `pmr171_hal_rec` set after each program, passed 1 of 1. So the failure turns on timing or code placement, not logic: it fits a race, and F's passes alone don't prove the fix.

## Fix (fork 9de6ba87; no retry)
- `uhsdr_flash.c` 585-604: `pmr171_pg_on` sets PG2, reads CR2 until it shows PG2 (at most 64 reads; the read returns only once the write has landed), then `__DSB`/`__ISB`; `pmr171_pg_off` clears it. `Flash_Program` 641 and 676 wrap both `HAL_FLASH_Program` calls; PG2 never read set: step 6, nothing written.
- Kept from row E: `pmr171_hal_rec` (`stm32h7xx_hal_flash.c` 173): bank 2 programs since start, the first refused one's number, which wait failed, SR2 and CR2 then.

## Tests
- `test_flash_store` "PG2 set after the word's writes" (stub: each program of a start but its first refused with PGSERR2 unless the store read PG2 set first; over the stock and a blank store). Fix out (fork 3da190ae): FAIL line 775, `Flash_Init` (run cut at 200 s after it). Fix in: 36/36.

## Device rows (each: `restore-all --write`, 60 s, `flash-boot-test --write`, reads at 30 s, `reset run`, reads at 30 s)
- E 20:48 (`store-16E-3da190ae.elf`), F1 21:02, F2 21:05, F3 21:09, F4 21:16 (`store-16-9de6ba87.elf`): start 1 `pmr171_store_state` 0x30000 0x750000 0 0, `pmr171_hal_rec` 0x378 (888 programs, none refused), import 1, store 0xFF, dBm constant non-zero; restart 0x30000 0xffff 0 0, import 2, store 0xFF.
- T9 21:12, test.9's ELF: 0x30001 0xffff 0x106 0x2, import 3, store 0x05, dBm constant zero; restart valid, import 1. 6 installs in all; the radio is left on F (row F4), its store valid; nothing set to ring.

## Checks (main 7e9c92a4, fork 9de6ba87)
- `firmware-pmr171` rc 0, 36 warnings, layout, pins, legacy ok, bank 1 80,924 B free; `-rx` rc 0, 36 warnings, layout, pins, legacy ok, 153,156 B free. Both above the 65,536 B floor. ELF `/home/user/Work/pmr171-open-source/build/flash/store-16-9de6ba87.elf`.
- panelsim 126/126 scenes; `node --test web/test/` 273/273; `make -s -C firmware check test FLASH_SRC=/nonexistent` rc 0, 11 min, 85 suite lines, each 0 failed (the flash store skipped there; run on its own above).

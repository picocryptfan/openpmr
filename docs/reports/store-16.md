# store-16: the first start after installing over the stock sets up the settings store

Main `store-16` (7e9c92a4 test), fork `store-16` (3da190ae record, 9de6ba87 fix), from main d1afdda8 and fork 097bd2ea. Running record, times UTC. Sources: RM0433 Rev 9 from st.com (4.3.9 p. 164, 4.7.3 p. 194, 4.7.5 p. 195); ST's current HAL, `STMicroelectronics/stm32h7xx_hal_driver` master `Src/stm32h7xx_hal_flash.c`, both fetched 9 Dec 2026.

## Cause (medium confidence: the code and the manual, not reproduced on the radio)
- RM0433: a write to a bank while its PG bit is clear is rejected and raises PGSERR (p. 164); on PGSERR the program is aborted, "nothing is changed", the write buffer flushed (p. 194).
- 1 (fits every reading): PG2's set reaches the flash after the word's writes. HAL 1.2.0 `HAL_FLASH_Program` sets PG2 (a store to CR2, device memory) and writes the word right after (normal memory) with no barrier; ST's current HAL has `__ISB(); __DSB();` there. The HAL's own wait saw PGSERR2 (code 0x2000 alone), the word stayed erased, and a later program of it passed.
- 2 (low): a write to bank 2 with PG2 clear between `pmr171_flash_ready`'s clear and the HAL's first wait: the code there only reads, kicks the watchdog and copies to RAM.
- Ruled out: INCERR left pending (`FLASH_SetErrorCode` records every flag; the code held PGS only); the writes landing after the HAL cleared PG2 (the HAL couldn't then have seen the error).
- Row E (fork 3da190ae: the old code plus `pmr171_hal_rec`, set after each program, nothing before or between its writes), installed once over a freshly restored stock, passed: `pmr171_store_state` 0x30000 0x750000 0 0, `pmr171_hal_rec` 0x378 (888 bank 2 programs, none refused), import 1, store 0xFF, dBm constant non-zero; restart: import 2. test.9 failed 2 of 2. So the failure depends on something that code moved (timing or placement, not logic): it fits a race and does not settle which.

## Fix (fork 9de6ba87)
- `uhsdr_flash.c` 585-604 `pmr171_pg_on`: sets PG2, reads CR2 until it shows PG2 (at most 64 reads), then `__DSB`/`__ISB`; `pmr171_pg_off` clears PG2. `Flash_Program` (641, 676) calls them around both `HAL_FLASH_Program` calls; if PG2 never reads set, the program fails as step 6 and nothing is written. No retry. Reading CR2 back is more than ST's barrier: the read returns only once the write to CR2 has landed.
- HAL (3da190ae, kept): `pmr171_hal_rec` (`stm32h7xx_hal_flash.c` 173): bank 2 programs since start, the first refused one's number, which wait failed, SR2 and CR2 as it failed.

## Tests
- `test_flash_store` case "PG2 set after the word's writes": the stub refuses each program of a start but its first (PGSERR2, nothing written) unless the store read PG2 set first; over the stock and over a blank store. Fix out (fork 3da190ae): FAIL at line 775, `Flash_Init` (the run was cut at 200 s after it, so no full count). Fix in: 36/36 (main 7e9c92a4, fork 9de6ba87).

## Device rows (ELF F `store-16-9de6ba87.elf`; each: `restore-all --write`, 60 s, `flash-boot-test --write`, reads at 30 s, `reset run`, reads at 30 s)
- F1 21:02-21:05, F2 21:05-21:09, F3 21:09-21:12, each the same: start 1 `pmr171_store_state` 0x30000 0x750000 0 0, `pmr171_hal_rec` 0x378 (none refused), import 1, store 0xFF, dBm non-zero; restart 0x30000 0xffff 0 0, import 2 (ALREADY), store 0xFF.

- T9 21:12-21:16, control, test.9's own ELF (fork 097bd2ea): failed as on the coordinator's two runs: 0x30001 0xffff 0x106 0x2, import 3 (no store), store 0x05, dBm constant zero; restart 0x30000 0x750000 0 0, import 1, store 0xFF, dBm non-zero. So test.9 fails 3 of 3, while E (no fix) passed 1 of 1 and F 3 of 3: F's passes alone don't prove the fix; the host case does, for the race it models.

Next: F4 (the radio left on F); panelsim, node, check in the chain.

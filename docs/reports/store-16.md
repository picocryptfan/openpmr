# store-16: the first start after installing over the stock sets up the settings store

Main `store-16` (7e9c92a4 test), fork `store-16` (3da190ae record, 9de6ba87 fix), from main d1afdda8 and fork 097bd2ea. Running record, times UTC. Sources: RM0433 Rev 9 from st.com (4.3.9 p. 164, 4.7.3 p. 194, 4.7.5 p. 195); ST's current HAL, `STMicroelectronics/stm32h7xx_hal_driver` master `Src/stm32h7xx_hal_flash.c`, both fetched 9 Dec 2026.

## Cause (medium confidence: the code and the manual, not reproduced on the radio)
- RM0433: a write to a bank while its PG bit is clear is rejected and raises PGSERR (p. 164); on PGSERR the program is aborted, "nothing is changed", the write buffer flushed (p. 194).
- 1 (fits every reading): PG2's set reaches the flash after the word's writes. HAL 1.2.0 `HAL_FLASH_Program` sets PG2 (a store to CR2, device memory) and writes the word right after (normal memory) with no barrier; ST's current HAL has `__ISB(); __DSB();` there. The HAL's own wait saw PGSERR2 (code 0x2000 alone), the word stayed erased, and a later program of it passed.
- 2 (low): a write to bank 2 with PG2 clear between `pmr171_flash_ready`'s clear and the HAL's first wait: the code there only reads, kicks the watchdog and copies to RAM.
- Ruled out: INCERR left pending (`FLASH_SetErrorCode` records every flag; the code held PGS only); the writes landing after the HAL cleared PG2 (the HAL couldn't then have seen the error).
- Row E (fork 3da190ae: the old code plus `pmr171_hal_rec`, set after each program, nothing before or between its writes), installed once over a freshly restored stock, passed: `pmr171_store_state` 0x30000 0x750000 0 0, `pmr171_hal_rec` 0x378 (888 bank 2 programs, none refused), import 1, store 0xFF, dBm constant non-zero; restart: import 2. test.9 failed 2 of 2. So the failure depends on something that code moved (timing or placement, not logic): it fits a race and does not settle which.

Next: the chain (host flash test, build F, rows F1-F3, rx build, panelsim, node, check) started 20:53 by `st16-chain.sh`.

# store-12: image N's store at its first start

Main `store-12`, fork `store-12` (no fork change). Budget spent on the reads; the fix is not made.

## The cause (narrowed, not settled)

- Flash_Init failed first, not the channel store: `flash-state` (record `20261201T221220Z-flash-state.txt`) shows sector 10 word 0 = the receive mark and word 1 blank. `Flash_Format` (`uhsdr_flash.c` `pmr171_mark_page_valid`) programs word 0, then the valid mark at word 1: word 1 never landed, and nothing erases sector 10 after a failed start (no valid page, so no save writes). High confidence.
- Why the diag names sector 12: `pmr171_store_state[2]` keeps the last failure from any path. `ConfigStorage_Init` (`uhsdr_main.c` 386) fails at word 1; later `Pmr171Chan_Init` (`pmr171_cat_glue.c` 708) imports the stock channels and its read-back failure at word 8194 overwrites [2] (`uhsdr_flash.c` 478). Flash_Init's own step and word are lost. High.
- Index label: word 8194 counted from sector 10 is sector 12 word 2; the index was right, the label read as sector 10. Fixed (main 82ec7d8).
- Pattern: in each run a program lands, the next fails with no error bit: N: word 0 ok, word 1 not; chan 8193 passed, 8194 failed. Image K: word 0 ok, word 1 not, 8193 landed. Alternate programs fail silently. Medium (two runs).
- Ruled out by the device: write protection (WPSN_CUR2 0xff), PCROP and secure areas (none), SWAP_BANK 0, bank 2 locked (CR2 unlocked during the start per the diag's unlock bits; locked now as expected), ECC (ECC_FA2 0, SR2 only EOP). SR2 kept no WRPERR/PGSERR/STRBERR/INCERR/OPERR; `pmr171_flash_done` would have stepped 6 on any of them.
- Two left: (a) the 4 64-bit stores of `HAL_FLASH_Program` never reach bank 2's write buffer (the region treated as cacheable or held in the M7's store buffer when PG is cleared); (b) they reach it, but the HAL's wait sees QW clear before the buffer fills and clears PG, dropping the word with no flag. Split: (a) read the image's `MPU_Config` from the ELF (host only: does a later MPU region cover 0x08100000 and override region 2?); (b) in the fix, after the stores wait for WBNE and QW both clear before PG is cleared, and keep SR2 and CR2 as read then.

## Items

1. `run.py` read row `flash-state` (bank 2's registers, sectors 10 and 12 first 0x80 bytes) and the label fix; tests `test_flash_state_row`, `test_flash_state_commands`, the image N label case in `test_store_state_names_the_failed_step` (main 82ec7d8). `test_run.py`: 176 passed, 1 failed (the new row's test, a wrong RDP byte in the test), then fixed: `-k 'flash_state or store or dry_run'` 43 passed on 82ec7d8.
2. Plan: `docs/device-runs.md`, "Plan: store-12".

## Not done

The fork fix, its host cases, the fork syntax check and `make check test` (no fork change to check).

## Next

1. Host only: read `MPU_Config` in the fork and the image N ELF's MPU setup (case a).
2. Fork fix: keep the first failure since start in [2] (Flash_Init's not overwritten); wait for WBNE|QW clear before clearing PG and record SR2/CR2 then; host case: sector 10 page 0 fresh, sectors 11-13 blank, every second program dropped: the start must fail visibly with Flash_Init's word in [2].
3. After the next flash: the plan's reads.

# store-12: image N's store at its first start

Main `store-12` (code 82ec7d8, 48d0b5a), fork `store-12` (0fad7371).

## The cause

- Flash_Init failed first: `flash-state` (record `20261201T221220Z-flash-state.txt`) shows sector 10 word 0 holding the receive mark and word 1 (the valid mark) blank, and nothing erases sector 10 after a failed start. The diag named sector 12 because `pmr171_store_state[2]` kept the last failure, and the channel import's failure at 8194 (`pmr171_cat_glue.c` 708, after `ConfigStorage_Init` at `uhsdr_main.c` 386) overwrote Flash_Init's. The index was right; only the label said sector 10 (fixed, 82ec7d8).
- Pattern, from 2 runs (medium confidence): every second program is dropped. The HAL returns OK with no SR2 error bit and the word stays erased. Image N: word 0 ok, word 1 dropped, 8193 ok, 8194 dropped. Image K: word 0 ok, word 1 dropped, 8193 landed. CR2's PSIZE now reads 32-bit (0x21), which only an erase sets, so sector 12 was erased after 8193 landed.
- Ruled out on the device: write protection (WPSN_CUR2 0xff), PCROP, the secure area, SWAP_BANK, ECC (ECC_FA2 0, SR2 only EOP).
- Caching ruled out from the code: `MPU_Config` (`basesw/ovi40-h7/Src/main.c` 357-409) sets regions 0 (0x60000000), 1 (0x30000000) and 2 (0x08100000, 1 MB, TEX 1 C 0 B 0: normal, not cacheable, not bufferable). Region 2 is the highest, and no other code writes the MPU. The D-cache is turned on after `MPU_Config` (`main.c` 119, 127). One gap: `HAL_MPU_Disable` leaves regions 3-15 as an earlier stage set them. The stock bootloader (sector 0 of the backup) holds no MPU register address as a literal (a guess-level check), and the regions can't be read without writing MPU_RNR. `MPU_Config` is inlined in the image N ELF (no symbol).
- The stores are the HAL's (`HAL_FLASH_Program`): PG set, 4 x 64-bit stores, `__DSB`, then a wait while BSY, QW or WBNE is set, then PG cleared. So PG is never cleared with a partly filled buffer, and the "HAL clears PG early" cause is ruled out. Why a program is dropped is still unknown.

## Fix (fork 0fad7371)

1. `Flash_Program`: when the read-back fails and the word still reads erased (readable, all 0xFF), the program was never applied. It is issued once more (`PMR171_ISSUES` 2), and [2] keeps it as bit 31 (note on a pass, failure if still blank). A word that reads anything else is never programmed twice.
2. `pmr171_keep`: [2]-[3] keep the first failure since start. A note is kept only over no failure. `pmr171_readback` hands its words to the caller.
3. `diag` decodes bit 31 ("read back blank after 4 reads, passed after one re-issue"); test asserts in `test_store_state_names_the_failed_step` (48d0b5a).
4. Host cases (48d0b5a): "image N's first start: every second program dropped, issued again" (blank sectors 10-13: valid page, channel words land, no erase) and "every program dropped: the first failure kept". Neither compiles against the old code (bit 31 is new). On the old code, the first would fail at Flash_Init.

## Checks (main 48d0b5a, fork 0fad7371)

`make -s -C firmware check test`: passed, no failures, flash store 27/27, chanstore ok. `test_run.py`: 176 passed + 1 fixed on the row's test (82ec7d8); `-k 'store_state_names or flash_state'` 3 passed (48d0b5a). `uhsdr_flash.c` with `-fsyntax-only -Wall -Wextra` and the PMR171_CAT flags: exit 0, no output.

## Next

Plan in `docs/device-runs.md`, "Plan: store-12". After the next flash, a `store note ... passed after one re-issue` confirms drops that a re-issue recovers. A failure that is still blank after the re-issue means the drop is not per issue: then read the MPU regions with a halted register-write row (needs the owner's OK).

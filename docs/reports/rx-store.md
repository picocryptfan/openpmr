# rx-store: the flash store's first write on the radio

Branch `rx-store` here and in the fork. Written 1 Dec 2026 by the job. Host only, no device calls.

## Cause (by reading, medium)
- On this unit's start (sectors 10-11 blank, both banks locked) `Flash_InitA` formats: no erase (both pages blank), then `pmr171_mark_page_valid` programs the receive mark, then the valid mark. There's no `HAL_FLASH_Lock` between them, so the brief's guess (a relock) doesn't fit this path.
- HAL V1.2.0's `FLASH_WaitForLastOperation` loops on `__HAL_FLASH_GET_FLAG(BSY|QW|WBNE)`, which is true only when all three bits are set. They never are together, so the wait returns at once. `HAL_FLASH_Program` (and `HAL_FLASHEx_Erase`) return OK with the flash still at work, PG is cleared under it, and the error check runs too early. The store then reads the word back, or starts the next program, while the first is still running. Either the receive mark's read-back or the valid mark's program fails; the receive mark lands anyway. That matches image J: one flash word, Flash_Init 1. Which of the two calls failed isn't settled from the code: the new failure words name it on the next run.

## Done
1. Failing step, fork 44f40bc9: the HAL wait loops while any busy bit is set (`stm32h7xx_hal_flash.c`). The store also waits for bank 2 itself (`SR2` BSY/QW/WBNE clear, capped at 2^28 polls) before and after each erase and program, refuses either while CR2 is locked, and clears leftover error bits first. `Flash_Init` and `Flash_WriteVariable` still relock both banks after. Tests, here d169dd4: the stub models each bank's lock (lock locks both, V1.2.0's unlock needs both locked) and an erase or program that runs until the store polls SR2. Case "this unit's start": both locked, blank, ends valid with 0 erases and 2 programs, a save kept over a boot. Without the store's wait: 3/22 cases pass (this one fails as on the radio: Flash_Init 1, page 0 with only the receive mark). With it: 22/22.
2. Next boot from today's state, d169dd4: case "the next boot: page 0 only the receive mark" ends with a valid page and 0 erases (at most 1 allowed), and a second boot erases and programs nothing.
3. store-review's hardenings, 44f40bc9 and d169dd4: `Flash_Init` skips `Flash_InitA` when CR2 is still locked after the unlock. Stub: a locked bank's erase returns OK and erases nothing; its program writes nothing and raises PGSERR (a guess at the H7). Case "bank 2 still locked after the unlock": no erase, no program, step 1 kept.
4. diag, both commits: `pmr171_store_state` grew to 4 words. [2] the last failed step (1 bank 2 locked, 2 guard, 3 erase failed, 4 erase still busy, 5 not blank, 6 program failed, 7 program still busy, 8 read back differs) with the flash word index from sector 10 or the sector << 8; [3] SR2's error bits at their places and the HAL's bank-2 code >> 12. `diag` prints a `store failure` line and still reads a 2-word image. Case "a flash error at the end of a program" and `test_store_state_names_the_failed_step`.
5. Plan: `docs/device-runs.md`, "the flash store's first save". `verify-store` needs a mode naming sectors 10-11 as ours: the pre-write runs can't pass while our store is on the radio.

## Warnings
- The HAL fix is in the vendored HAL and isn't host-tested (the stub replaces the HAL); the store's own wait is. The same V1.2.0 wait serves every flash user in the image.
- The stub's "HAL call while one runs: PGSERR" and "program on a locked bank: PGSERR" are guesses at the H7, not checked against RM0433 here.

## Checks
- Run 1 (here aff74aa, fork 44f40bc9): both fork builds failed, 3 errors, `FLASH_SR_CRCRDERR` undeclared in this CMSIS; panelsim rc 0; the EEPROM and pin negative tests ok. Its flash store line (3/22) came from a stale binary of my own no-wait build (make saw it newer than its sources); rebuilt from the real source on the same commits: 22/22. `test_run.py -k store`: 38 passed.
- Fork da577176: CRCRDERR out of the mask (host build clean). Run 2 started on this report's commit; its pid is in the hand-back, not waited for (out of calls).

## Next
Flash the new image (owner's OK) and run the plan; then a job for `verify-store`'s mode for sectors 10-11.

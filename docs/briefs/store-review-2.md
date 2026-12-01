# store-review-2: is rx-store's flash fix safe to flash

Agent: pmr171-dev, Opus xhigh (a review of a change to the flash HAL and the first settings writes on the radio). Call budget 18, hard: about 12 for reading, the last 6 for the report. Written 1 Dec 2026 18:36 UTC by the coordinator. Review only, in the worktree `~/Work/pmr171-wt/rx-store` (branch `rx-store`, its own job finished): commit only your report there and push. No builds, no device calls.

## Why

On image J the store's start failed after programming its first mark in sector 10 (`docs/briefs/rx-store.md` Why). `rx-store` says the cause is HAL V1.2.0's wait for the last operation: it loops only while BSY, QW and WBNE are all set at once, so erase and program return before the flash has finished. It changed the HAL's wait (4 lines), made the store wait on bank 2 before and after each erase and program, refuse both while bank 2 is locked, and skip `Flash_InitA` when bank 2 stays locked. It also widened `pmr171_store_state` to 4 words. The HAL change reaches every flash write the image makes.

## Read only

`docs/reports/rx-store.md`, `docs/reports/store-review.md`. The fork diff `git -C uhsdr diff aad08d02..da577176` (the HAL's `stm32h7xx_hal_flash.c` and `uhsdr_flash.c`), then by search: the HAL's flag macros (`__HAL_FLASH_GET_FLAG_BANK1/2`), every caller of `FLASH_WaitForLastOperation` and `FLASH_OB_WaitForLastOperation` in what the rx image links, our sector guard. The host cases in `firmware/test/test_flash_store.c`.

## What to judge

1. The cause: is the V1.2.0 wait wrong as `rx-store` says (quote the macro and the loop's line), and is the fix right for both banks, with its timeout kept, no hang, no change in what a finished operation returns.
2. Every other caller of the changed wait in the rx image: what it now does differently, and whether any of them writes flash outside sectors 10-11 (option bytes, the bootloader's own code if linked).
3. Every erase and program the store can reach: still through the guard, only sectors 10-11, bank 2 unlocked for each and both banks relocked after.
4. The next boot from today's state (sector 10's first flash word holding only the receive mark, the rest of 10 and all of 11 blank): what it erases and programs, how many erases, that it ends with a valid page and no erase on every later boot.
5. A failed or refused erase or program: the store stays in its error state with the failure kept for `diag`, no retry loop, no format on every boot.
6. Verdict: safe to flash as it is, or the fixes needed first, each with its line.

## Report

`docs/reports/store-review-2.md`, at most 30 lines: each item with its evidence (file and line), the verdict. Commit it to `rx-store` and push. Hand back at most 6 lines.

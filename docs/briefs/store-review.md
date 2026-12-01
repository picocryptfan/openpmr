# store-review: is rx-keys' flash store fix safe to flash

Agent: pmr171-dev, Opus xhigh (a review of the first flash writes our firmware will make on the radio). Call budget 18, hard: about 12 for reading, the last 6 for the report. Written 1 Dec 2026 17:11 UTC by the coordinator. Review only, in the worktree `~/Work/pmr171-wt/rx-keys` (branch `rx-keys`, its own job finished): commit only your report there and push. No builds, no device calls.

## Why

`rx-keys` found the config store reads 0x05 (error) on the radio because `Flash_Init` fails: HAL V1.2.0's `HAL_FLASH_Unlock` does nothing to bank 2 when bank 1 is already unlocked, so bank 2 stays locked (from the code, not seen on the radio). Its fix unlocks bank 2 on its own (fork `rx-keys` 97bb3c58, `mchf-eclipse/misc/v_eprom/uhsdr_flash.c`, about 24 lines). Until now the store's writes failed, so this image would be the first whose firmware erases and programs flash on this unit. The store is meant for sectors 10-11 (bank 2, `docs/reports/store-h7.md`); bank 2 also holds the channels (12-13) and the stock's store and calibration copy (14-15), which our firmware must never erase or write. Sector 0 holds the boot code.

## Read only

`docs/reports/rx-keys.md`, `docs/reports/store-h7.md`. The fork diff `git -C uhsdr diff 7f3e8ca1..97bb3c58 -- mchf-eclipse/misc/v_eprom/uhsdr_flash.c`, then by search: our sector guard (refused sectors 0, 14, 15), every erase and program call reachable from the config store, the flash HAL's unlock and lock for both banks. The host test cases for the store (`firmware/test/flash_stub/` and its test).

## What to judge

1. The unlock: it touches only bank 2's key register with the right key sequence, it relocks (or the existing lock covers it) after each write, and a failed unlock leaves the store in its error state rather than writing.
2. Every erase and program the store can reach goes through the guard, and can touch only sectors 10-11: list each call with the sector or address it can be given. Say whether `Flash_PageTransfer`'s page-index bug (store-h7 item 5) is fixed or still only stopped by the guard, and what a refused erase does next (a loop, a retry each boot, a format).
3. The first boot on this unit: sectors 10-11 may hold the stock's leftovers. What the store will erase and write, how many erases, and that it ends with a valid page.
4. Power lost during an erase or a write: the store recovers at the next boot without touching another sector.
5. Verdict: safe to flash as it is, or the fixes needed first, each with its line.

## Report

`docs/reports/store-review.md`, at most 30 lines: each item with its evidence (file and line), the verdict. Commit it to `rx-keys` and push. Hand back at most 6 lines.

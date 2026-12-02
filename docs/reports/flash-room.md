# flash-room: room in flash bank 1 for the full image

Brief `docs/briefs/flash-room.md`. Branch `flash-room` in both repositories; fork base `81c15147`.

## What moved
- The JS8 word list (`js8_jsc_blob`, `js8_jsc_off`, `js8_jsc_sorted`, about 150 KB) now sits in flash sectors 8-9 (bank 2, 0x08100000): `JS8_BANK2` in `firmware/js8/js8_tables.h` (radio builds only; host builds unchanged), emitted by `tools/js8/gen_tables.py`; master `08a3cea`.
- Fork linker script (`b8401513`): `rom` is now bank 1 only (896 KB), so an overflow is a link error; new `rom2` (sectors 8-9, 256 KB) holds only `.bank2_ro`. No other table needed moving.

## The rule and where it is checked
- Written in the linker script above `.bank2_ro`: data in 8-9 is read only from the main loop, never from an interrupt, and so never while the store erases or programs, which also runs only in the main loop.
- Checked by `tools/check-pmr171-layout.sh` check 5 on every build: no code in bank 2 (CODE sections or function symbols), at least 64 KB free in bank 1, and no bank-2 read (a literal or movt into 0x08100000-0x0813FFFF) and no store write (Flash_Erase, Flash_Program, the HAL's erase and program) reachable from any `*_Handler`/`*_IRQHandler` but Reset_Handler by direct calls. Misses calls through a pointer. Anything in sectors 10-15 fails check 1 as before.
- Where the main loop is shown: the readers are only `js8_msg.c` `word_of` and the sorted search (l.317-327), reached from `Pmr171Ft8_Tick` (`ui_driver.c` l.7723, `UiDriver_TaskHandler_MainTasks`); the store saves from `UiConfiguration_SaveEepromValues` (`ui_driver.c` l.5035, 5085), also main tasks. Check 5 proves neither is reachable from a handler.
- Negative tests: `tools/layout-negtest/bank2-negtest.sh` (small ELFs from `bank2.c`, no firmware build): 6 of 6 ok (positive case; ISR read; ISR store write; code in bank 2; data in sector 10; 860 KB in bank 1).
- `MPU_Config` left as is. Cost of uncached reads for the JS8 join (estimate, not measured): a word costs one 4-byte index read and its few bytes, the sorted search about 14 of each; well under 10 us a frame.

## Tools
- `run.py` `flash-boot-test` (one span split at the bank line by `split_banks`), `verify-app` and `restore-all` (sectors 1-9) already cover 8-9 with `DUAL_BANK 1`: unchanged, so its tests not run.
- `make-update.py` takes images up to 0x08140000 (sector 9); the stock bootloader erases up to the file's last sector and the stock app itself ends in sector 9 (`docs/reports/usb-update.md`): unchanged. The update file now holds the bank 1 gap (zeros from objcopy) up to 0x08100000.

## Sizes
- Before: rx text+data 916 720 B of 917 504 (784 B free); full about 40 KB over (did not link). Pre-JS8 full ELF: bank 1 801 152 B, 116 352 B free.
- After (coordinator's merge check, 2 Dec 2026 01:00 UTC, master 6d2f695 + fork 26db83c8, with store-13 and mode-key-2): full 828 716 B in bank 1 (88 788 B free), rx 809 420 B (108 084 B free), 110 004 B in sectors 8-9; both print "layout ok", warnings at baseline (37, both 38). The estimate above was about 22 KB short on the full image and 42 KB on rx: the merged code since then is in it.

## Next
- Not done: both builds, their sizes, warnings (baseline 37) and the 15 largest bank-1 symbols (brief step 1). The merge check (pid 3579759) was still running after 30 min when the call budget ran out.
- Left running: pid 3634842 (`build/flash-room/run.sh`, log `build/flash-room/run.log` in this worktree). It waits up to 60 min for the merge check, then runs `tools/build-uhsdr.sh firmware-pmr171` and then `firmware-pmr171-rx` (logs `build/flash-room/<target>.log`), then the layout check and the top 15 symbols for both ELFs.
- Exact next step: read `build/flash-room/run.log`, fill in "After" here, and check that both layout checks print "layout ok" with at least 64 KB free in bank 1.

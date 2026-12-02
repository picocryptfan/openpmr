# store-13: the store's read-back after a program

Main `store-13` (code 8192555), fork `store-13` (1bd591b5, 840d78e1).

## The cause

- The program ends after both waits have seen bank 2 idle (high confidence on the "after", unknown on the why). Evidence: image O's `flash-state` a minute after the failure shows SR2 with EOP set. `HAL_FLASH_Program` (fork `stm32h7xx_hal_flash.c`) clears EOP before it programs and again after its wait if set, and nothing after the store clears it, so the last bank 2 operation ended after the HAL's wait and `pmr171_flash_done`'s (`uhsdr_flash.c` 231) had both looked. Image N's record (store-12) showed SR2 with EOP only, the same sign. File and line: `uhsdr_flash.c` `pmr171_readback` and `Flash_Program`'s re-issue loop (old l.456-563).
- The read-back then made its 4 reads within microseconds (`pmr171_flash_idle` returns at once when SR2 shows idle), all before the program ran; the re-issue did the same, then went onto a word that would be programmed anyway.
- D-cache ruled out from the code: `MPU_Config` (`basesw/ovi40-h7/Src/main.c`) region 2 is 0x08100000, 1 MB, TEX 1 C 0 B 0 (normal, not cacheable), covering 0x08140000-0x081BFFFF; image O's `mpu left` shows no region above it on. The D-cache is turned on after `MPU_Config`.
- SWD ruled out: `diag` never halts the core, and at 2 s it read the store as not started, so it couldn't overlap Flash_Init. The plan's 30 s wait removes the question.
- Left open: why SR2 shows idle while a program is pending (a guess: the stores are posted and reach the flash after `__DSB`). The read that splits "the wait returned early" from "the reads were stale": the new bit 31 (EOP seen after the HAL returned) with the reads-made field, on the next `diag`.

## Fixes (fork 1bd591b5 and 840d78e1, main 8192555)

1. `pmr171_readback`: reads again, with bank 2's wait before each, until the word reads right, up to 0x40000 reads (far past a flash word's program time), and takes EOP when it comes up after the HAL returned (bit 31 of [2]). [2] bits 26-29 now hold the reads made as their bit length (15: 16384 or more).
2. Second issue: kept only for a program that never ran (image N's word 1 read blank over SWD long after, so true drops exist; I kept it instead of removing it, against the brief's preference): word 0 erased on every read-back read, no EOP since the HAL returned, bank 2 idle, and the word still erased. A word that isn't erased by then is never issued again. It's step 9 in [2], kept before the second issue (store-review-3 gap 1: a failed second issue can't lose the first evidence); a pass turns it into a note.
3. `pmr171_keep`: a note is kept over nothing and only a failure replaces it (gap 2); a passed second issue doesn't replace an earlier note.
4. `run.py`'s `store_fail_line` decodes step 9, the reads-made field and the late-EOP bit.

Host cases (`firmware/test/test_flash_store.c`): image O (every second program held 5 reads, EOP set as it lands: passes, bit 31); stale reads (held 3 reads, no EOP: passes, no bit 31); held past every read and landing at the check before a second issue (no second issue, refused before the HAL); image N (every second program never runs: second issue lands, note step 9); every program dropped (one second issue, first failure kept). Two expectations changed with the fixes: `case_readback_flagged` (the first note now stays) and `case_readback_differs` (reads field 15).

## Tests

On main 8192555 with fork 840d78e1: `make -C firmware check test` every suite 0 failed, flash store 30/30 cases; `tools/swd` pytest 189 passed (on 8192555, run.py unchanged since). The first run caught the image N case's [3] overwritten by the second read-back (fixed, 840d78e1). The ARM compile is the coordinator's image build.

## Next

- Coordinator: build the image, flash, then the plan "store-13" in `docs/device-runs.md` (read rows only).
- Not done: a read that can't be stale (the flash's own CRC unit over the word) to gate the second issue; error bits that come up in SR2 after the HAL returned are still cleared by the next `pmr171_flash_ready`, not kept.

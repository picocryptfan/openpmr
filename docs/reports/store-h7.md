# store-h7: the settings store in sectors 10-11, made safe on the H7

Job of 29 Nov 2026, brief `docs/briefs/store-h7.md`. Branch `store-h7` in both repositories.

## Commits

- Fork `store-h7`: fbdab9bf the PMR-171 store (under `PMR171_BOARD`; the plain build keeps upstream's code).
- Here `store-h7`: 6d441f8 the host harness; d2b6f76 the docs (`hardware-reference.md` config store, `install.md` § What each way keeps); this report in commits of its own.

## The coordinator's claims

1. Unaligned program, wrong neighbours: **confirmed, high.** `toAddress & ~0xFFFFFFE0` is `toAddress & 0x1F`, so the 7 other words come from 0x00-0x1C (ITCM on the H7), and `HAL_FLASH_Program` gets the unaligned `toAddress` and writes 32 bytes from there. The harness on the old code: every case that programs faults on the host at that read (signal 11, 9 of 10 cases).
2. Same flash word programmed again: **confirmed as what the code tries, high**; on the device the result depends on what ITCM holds (guess). With only the mask fixed, the stub refuses the second program of a word: 2,061 refused writes over the harness, first boot included. What the H7 does: nothing local settles it. `HAL_FLASH_Program` (`stm32h7xx_hal_flash.c`) writes 4 doublewords and waits, with no check that the word is erased; the header lists PGSERR, STRBERR, INCERR, SNECCERR and DBECCERR. From RM0433 as I recall it (not checked here, medium): a flash word that isn't erased must not be programmed again, its ECC is then wrong, a double ECC error on a read is a bus error, and a write that runs into a second flash word sets INCERR.
3. Page judged by its first halfword: **confirmed, high.** `Flash_InitA` and `Flash_FindPage` read one `uint16_t` at each page base. The old code with the mask fixed reads stock leftovers with a `0x0000` header as settings.

## Found besides (old code, high, by reading; the new code has none of them)

4. A page transfer copies nothing: `Flash_TransferFullPage` passes a virtual address to `Flash_ReadVariable`, which takes an id and adds 0xAA01 again (0x5402 + id never matches). Every setting is lost at the first transfer.
5. `Flash_PageTransfer` passes page indices 0 and 1 where `Flash_TransferFullPage` wants sector ids, so it erases sector 0 or 1: our guard refuses it, the old page stays valid, and the next boot finds two valid pages and formats. Upstream's F4 boards have no guard there.
6. `Flash_InitA` passes sector ids (10, 11) where page indices are compared, so a resumed transfer marks the wrong page.
7. `Flash_InitA` with page 0 receiving and page 1 erased erases page 0, the copy, against its own comment.
8. The H7 build turns the D-cache on (`basesw/ovi40-h7/Src/main.c`); an erase doesn't invalidate it, so reads may see the page as it was (medium: the MPU setting for flash wasn't checked).

First boot, old code: blank sectors format (`retval` stays 0x80). Stock leftovers: `0x0000` at page 0 is taken as the valid page; `0xEEEE` with page 1 blank is marked valid after page 0 is erased; other headers and `0xFFFF` over data format.

## The fix (fork, `misc/v_eprom/uhsdr_flash.c`, under `PMR171_BOARD`)

- Each 32-byte flash word is programmed once between erases, aligned, after a check that it is blank, and read back. Flash word 0 of a page is the receive mark, word 1 the valid mark, words 2-4095 one variable each (value, virtual address, and the complement as a check): 4,094 slots against 511 variables.
- A page is receiving or valid only if its marks match exactly; anything else formats, which erases both pages first. A receive mark with a torn valid mark is a finished copy and is copied again.
- A transfer erases the other page if needed, writes its receive mark and the new value, copies what it lacks, erases the old page, then marks the new one valid. A boot resumes from each of those states. The D-cache is invalidated after each erase. The guard and `Flash_Erase` are unchanged.

## Harness (`firmware/test/test_flash_store.c`, run by `make -C firmware test`)

Stub HAL in `firmware/test/flash_stub/`; sectors 10-13 mapped at 0x08140000. Cases: first boot on blank sectors; stock leftovers with `0x0000`, `0xEEEE`, another header and `0xFFFF` over data (page 1 blank and stock); all 511 variables written and read back across a boot; a transfer each way; a power loss before each of the 514 steps of a transfer, and in the middle of each (half a word programmed, half a sector erased), each followed by a boot, a full read and a write; the guard refusing sectors 0, 1, 9, 14, 15, 16 and a swapped bank. New code 10/10. Old code 1/10 (only the guard case passes); with the mask fixed, still 1/10.

## Checks

On 6d441f8 (fork fbdab9bf): `make -C firmware check test` passes (flash store 10/10), exit 0; `tools/pinmap/check.py` passes (84/85, IDR 4/4, again on the new ELF). `tools/build-uhsdr.sh both`: bootloader 5, firmware 40 warnings. `firmware-pmr171`: 37 warnings; flash guard 59 checks, layout, EEPROM, pins (every exception seen), SAI and both negative tests pass. Panelsim 5/5 scenes, 0 warnings.

## A device run would confirm (read-only first)

1. Read-only: dump sectors 10-11 after the current firmware has run, to see which headers it left.
2. With the owner's OK to flash: boot this build, change a setting, power off and on, and check it stayed; dump sectors 10-11 and check the marks and slots; read `FLASH_SR2` for error flags.
3. Force a transfer (4,094 writes) and check every setting survives it.

## Next

`firmware-pmr171-boot` and `-negtest` were still waiting on machine load at 17:43 UTC, 11 minutes in, load 17 (runner pid 2141248, retries once if the guard gives up; log `~/Work/pmr171-wt/store-h7-job/builds-1.log`); read their lines there, or run `tools/build-uhsdr.sh firmware-pmr171-boot` and `firmware-pmr171-negtest` (want 4 warnings and no flash writer; a pin-check failure with 5 problems).

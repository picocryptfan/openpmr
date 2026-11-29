# chanstore-review: an independent read of the channel store's flash writes before any image with it is flashed

Agent: pmr171-dev, Opus xhigh. Call budget 30, hard, read only: about 18 for the reading, 6 for the cases below, the last 6 for the report. Written 29 Nov 2026 23:39 UTC by the coordinator. Owner's rules (`CLAUDE.md`): our firmware never erases or writes flash sectors 0, 14 or 15, or the serial EEPROM (it holds the unit's calibration); no flash write without the owner's OK and a tested restore. Roadmap 17, 47.

## Why

`channels-store` (master `7a95cbe`, fork `ca83c679`) is the first code of ours that erases and programs flash in normal use, and it runs at the first boot: it copies sector 14's channels into sectors 12-13. A fault here could touch the calibration, stop the radio booting, or stall the main loop while keyed. Its own tests are host-side, and its author names two risks: a word torn by a power cut may raise an ECC fault when the boot scan reads it, and the erase times are from memory. So it gets a read that isn't the author's.

## Read only

- `docs/reports/channels-store.md` (all), `docs/briefs/channels-store.md`, `docs/reports/bsp-flash.md` and `docs/reports/store-h7.md` (the guard, the config store, the flash layout), `docs/hardware-reference.md` § flash map.
- `firmware/chanstore/` and its test, `firmware/calib/` (`calib_parse`), `firmware/channel/`.
- Fork at `~/Work/pmr171-open-source/uhsdr`, read only, check out nothing: the change is `git -C uhsdr diff ca83c679^1 ca83c679`. Read all of it, then `uhsdr_flash.[ch]`, `Flash_Program`, `Flash_Erase`, the guard (`pmr171_flash_writable`), the fault handlers, the linker script, and ST's flash HAL and CMSIS headers in the fork's drivers for the H743's ECC and bank facts; open by function.
- For the erase and program times and the ECC behaviour, one download is allowed: ST's RM0433 reference manual and the STM32H743 datasheet, into your job's tmp, read with `pdftotext` if it is there, never committed. If they can't be had, say which facts stay unchecked.

## What to check

For each case: the file and function, what happens, and whether it is safe.

1. The bound: every path from the store, the glue, the import and the menu to a flash program or erase reaches sectors 12-13 only (10-11 stay the config store's). Sectors 0, 14 and 15 can't be reached by any value of the inputs; nothing touches the serial EEPROM. The import only reads sector 14.
2. A power cut at each step of a save, a copy, an erase and the import: what the H743 does when the boot scan reads a torn 32-byte word (a double ECC error: bus fault, NMI or a flag), whether a torn header or entry can stop the radio booting or leave it in a fault loop that needs SWD, and the smallest fix. Whether the host test's model of a torn word matches the chip.
3. The stall: which code and interrupts are fetched from bank 2 (sectors 8-15) while sectors 12-13 are programmed or erased (the audio interrupt, the TX protection, the PTT path, the watchdogs, the USB), from the linker script and, if `build/uhsdr/*.map` or the `.elf` is in the main checkout, read with `nm` or `objdump` (don't build). Can an erase start or still be running when TX keys, and what happens to the trips, the TX timer and the PA meanwhile? What the operator hears in RX.
4. The flash controller: bank 2's error flags after each operation, the D-cache invalidate, reading records straight from flash while the same bank is being programmed, the unlock and lock around each call, and an interrupt arriving mid-operation.
5. Lost saves: a full store, a flash error and a ninth waiting save drop the save with no error. What the operator and the PC software see, and the smallest way to tell them.
6. The import: a blank, erased, foreign or corrupt sector 14; the DEFLT gate on the menu item; refused during TX; a cut mid-import.
7. The wear figures in the report, checked against the chip's endurance.

## Leave alone

No code changes, no builds, no device, no `openocd`. Your one commit is the report, in worktree `~/Work/pmr171-wt/chanstore-review`, branch `chanstore-review`. Commit nothing from `vendor/` or `swd/`, and none of ST's documents.

## Done when

Report at `docs/reports/chanstore-review.md` (at most 60 lines): the verdict (safe to flash as merged or not, and why); findings ranked, each with its severity (blocks flashing, fix before a release, or a note), its failure case and the smallest fix; the chip facts with their source (manual page or header line) or marked unchecked; the host tests the fixes need; Next. Run anything that can loop under `timeout`; stop your processes by pid.

## After

The coordinator writes the fixes into `chanstore-fix` (building lane) with the dropped-save error, before any image with the store is flashed.

# flash-room: the full image no longer fits flash bank 1

Agent: pmr171-dev, Opus high (the flash layout: code that decides where things are written). Call budget 36, hard: about 6 for reading, 18 for the change and host tests, 7 for the two builds and checks, the last 5 for the report. Written 1 Dec 2026 23:57 UTC by the coordinator. Both repositories. `store-13` works beside you on `uhsdr_flash.c` and `MPU_Config`; `js8-tx` on the JS8 send path. Leave those alone.

## Why

The JS8 merges (master `c8e1713`, fork `883d47a8`; your fork base `81c15147` adds the bool-order fix) broke the full (TX) image's link: `linker/arm-gcc-link_h7_pmr171.ld` l.162-163, "the image runs into flash bank 2 (0x08100000)". The rx image links with text+data 916 720 B against 917 504 B (784 B to spare). Before JS8 the full image was 801 152 B, about 41 KB more than rx, so it is now about 40 KB over. `js8-rx` measured its headroom against the whole app region (sectors 1-9, 1 152 KB), not against the bank 1 limit (896 KB) the linker sets. The JS8 word tables are about 158 KB (`docs/reports/js8-rx.md` item 3).

## Read only

`docs/reports/js8-rx.md` item 3. The linker script's sections and the l.162 comment (bank 2 holds the stores and is not cacheable; a bank-2 erase would stall code there). `tools/check-pmr171-layout.sh`. In `tools/swd/run.py`: `flash-boot-test`, `verify-app`, `restore-all` (which sectors each writes or compares). Any tool that builds an update file for the owner's own flashing.

## What to do

1. **Measure:** the 15 largest symbols in bank 1 of the full and rx images (`arm-none-eabi-nm --size-sort -S` on the ELFs in `build/uhsdr/`), marked code or read-only data.
2. **Move large read-only tables to sectors 8-9** (0x08100000-0x0813FFFF, already app space for the layout check): the JS8 word tables first, then other large constant tables if needed, until both images leave at least 64 KB free in bank 1. No code in bank 2. Rule, written in the linker script and checked: data in 8-9 is read only from the main loop, never from an interrupt, and never while the store erases or programs (the store runs in the main loop too: say where that is shown). Leave `MPU_Config` as it is; say what uncached reads cost the JS8 join.
3. **Checks and tools:** `check-pmr171-layout.sh` fails on code in bank 2, on anything in 10-15, and on a bank 1 image with less than 64 KB free, with a negative test each. `flash-boot-test`, `verify-app` and `restore-all` cover sectors 8-9 (the runner's `DUAL_BANK 1` is set); change them only if they don't, with tests. The same for any update-file tool.
4. **Builds:** once the coordinator's merge check is done (no `tools/merge-check.sh` process), `tools/build-uhsdr.sh` for `firmware-pmr171` then `firmware-pmr171-rx`, one at a time; give each image's bank 1 and bank 2 bytes and warnings (baseline 37).

## Leave alone

`uhsdr_flash.c`, `MPU_Config`, the store sectors 10-13; never the serial EEPROM or flash sectors 0, 14 or 15; the flash guard stays. No device calls. Commit nothing from `vendor/` or `swd/`, no binaries.

## Checks

The `tools/swd` tests if you changed `run.py`; the layout check and its negative tests; both builds as above.

## Report

`docs/reports/flash-room.md`, at most 30 lines: the sizes before and after, what moved, the rule and where it is checked, commits, Next. Branch `flash-room` pushed in both repositories. Hand back at most 5 lines.

# flash-trim-2: room in bank 1 from the golay23 tables and UHSDR code the PMR-171 never runs (flash-budget §3 items 4 and 7)

Agent: pmr171-dev, Opus high (fork code in the FreeDV path and the UI). Call budget 40, hard: about 4 for reading, 12 for item 1, 14 for item 2, 6 for builds and checks, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 12:40 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/flash-trim-2`, branch `flash-trim-2` in main (from master ab2e183) and the fork (`uhsdr/`, from `pmr171` e4b9136c). Why: after cw-glue-2 the full image leaves 68,852 B in bank 1 against layout check 5's floor of 64 KiB, so the next radio feature (the ARQ glue, the data receiver) fails the check. Read `docs/reports/flash-budget.md` §3 items 4 and 7 (lines 39 and 42) and `docs/reports/flash-trim.md` (how the last trim was done and checked). Search, don't read whole files: `drivers/freedv/golay23.c` in the fork (its `RUN_TIME_TABLES` and `NO_TABLES` options, and who calls it: FreeDV 1600 only, by the report), and for item 7 the files the report names (`ui_vkeybrd.c`, `osc_si570.c`, `ui_lcd_hy28.c`, `uhsdr_hmc1023.c`) and how the PMR-171 build already leaves code out (`PMR171_BOARD`).

## What to do

1. **golay23:** measure both options on the host (the file's own unit test, built with `cc` in scratch: encode and decode the same results as the tables, and the time a call), then take the one that frees bank 1 without costing what the radio can't spare: `RUN_TIME_TABLES` moves 24 KiB into RAM (say whether the RAM is there: `docs/hardware-reference.md`'s memory map, the arena), `NO_TABLES` costs CPU per FreeDV 1600 frame (say how much against a frame's 40 ms on the M7). Behind `PMR171_BOARD` only, so other boards keep the tables.
2. **UHSDR code the PMR-171 never runs:** for each candidate, show from the code that the PMR-171 can't reach it (no touchscreen, no Si570, the display it doesn't have), then leave it out of the PMR-171 build with `#if` or the Makefile, file by file, with the bytes each frees. Stop at what's provable; a candidate you can't prove unreachable stays and is named in the report.

Both images must keep building, the receive-only one included, with warnings at master's count and every check `merge-check.sh` runs on a build passing (the layout, eeprom, pins and bool-order checks the build prints). Nothing in the TX path, the store, the protections or the audio interrupt changes.

## Leave alone

`firmware/` in main except a test if one is needed, the protocol, `web/`, the store and its format, the linker script and sectors 10-13 (item 1 of §3 is the owner's call), sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/f2-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while another job or a merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` after item 1 and again at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. `make -s -C firmware check`. Commit and push after each item, in both repositories (`git push -q -u origin flash-trim-2` the first time in each).

## Report

`docs/reports/flash-trim.md`: a "flash-trim-2" section, at most 14 lines, keeping the file at most 34: the golay23 option taken and its cost (RAM or CPU, measured), each item-7 file with its bytes and the proof it is unreachable, the ones left and why, bank 1 free before and after in both images, warnings, the layout line, Next. Then update `docs/reports/flash-budget.md`'s items 4 and 7 to say what was done, in a few words each. Branch pushed in both repositories. Hand back at most 4 lines.

# nor-flash-3: why the NOR answered 00 00 00, and the BK4819's missed writes

Agent: pmr171-dev, Opus high (bus code shared with the display and the VHF/UHF chip). Call budget 65, hard: 12 for reading, 30 for items 1-2, 23 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/nor-flash`, branch `nor-flash` in both repositories (main 75afff3a, fork 782288c3). Read `docs/reports/nor-flash.md` (part A and part 2), the hardware reference's SPI2 and display rows (search "SPI2"), then `firmware/norflash/`, the fork's `drivers/pmr171/pmr171_nor_glue.c`, `pmr171_bk4819_glue.c` and `UiLcdHy28_Pmr171_PanelRelease`, and the `nor-read` row in `tools/swd/run.py`. The stock image is `~/Work/pmr171-re/vendor/PMR-171/V3.7.6/FW-NEW.bin` with the tools in `tools/boardchips/`; read only, never copy its code or data into the repository.

## The device result (8 Dec 2026, 05:14 UTC, the fixed build 782288c3)

`NOR: JEDEC ID 00 00 00, size 0 bytes (no size; SFDP 0, JEDEC 0), probe rc -4 after 1 tries` and `NOR bus: no failed transfer`. So the bus checks passed and the transfers ran, but every byte read back 0x00. test.7 is back on the radio; sectors 0, 14 and 15 match the backup.

## What to do

1. **The NOR.** (a) From the stock: how its NOR routines drive the chip: SPI2 prescaler and mode at that time, the select's timing, anything sent before its first read (0xAB release from power-down, 0x66/0x99 reset, a write-protect or hold pin, a power or enable line), and which pin it reads data on. Compare with our glue and say each difference, with its anchor. (b) In our probe: record, on every probe and not only on a failed transfer, the raw bytes back from 9F, AB (with its three dummy bytes, the release and ID), 90, 05 and 03 at address 0 (8 bytes), at the stock's rate and at the slowest prescaler, plus SPI2 CFG1, CFG2 and SR and the mode, alternate function, pull and level of PG3, PI1, PI2, PI3, PD7, PB13 and PD6 at that moment. `nor-read` prints them. Only read commands: AB, 90, 05, 03, 9F and 5A; the build check that refuses program, erase and write-enable commands stays and still passes its negative test. Fix what (a) shows is wrong; say what only the radio can settle.
2. **The BK4819.** `Pmr171Bk_BusFree` checks PD7 as the NOR glue did, so a write sequence may be skipped (`bk_missed`) while the display leaves PD7 low. Show from the code when that happens on test.7 (start-up, each VHF/UHF tune, while the screen draws). Give the BK4819 glue the same `UiLcdHy28_Pmr171_PanelRelease()` call the NOR glue now has, count skipped sequences in a RAM field the `diag` row reads and prints, and add a test that fails without the fix (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every protection holds.

## Leave alone

Other jobs run beside you: `store-v2` (the store, `uhsdr_flash.c`, `firmware/chanstore/`), `tuner-switch`, `owner-asks`. Stay out of their files. Calibration data, the EEPROM, sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up: the coordinator runs the radio. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/hardware-unknowns.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/nf3-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, nor check and its negative test ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/nor-flash-<fork hash>.elf`, checked to exist), the whole `tools/swd/test_run.py`, `run-norflash`, panelsim, `make -s -C firmware check test`: rc 0 with counts.

Commit and push after each step, in both repositories where both change. Report: a section "Part 3" in `docs/reports/nor-flash.md`, at most 20 lines: each stock-versus-ours difference, what changed, tests and whether each failed before, checks with counts, the ELF, what the device run should look for. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.

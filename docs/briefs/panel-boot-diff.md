# panel-boot-diff: why the boot test lit the panel and the full image doesn't

Agent: pmr171-dev, Opus high (reading start-up code that runs on the radio). Call budget 30, hard: about 22 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 19:58 UTC by the coordinator. Read only.

## Why

The second receive-only run (`docs/reports/rx-power2-run.md` A): the screen stays black with the backlight on, with the stock's SPI2 pin set-up and at 6 MHz with inversion off sent after start-up, so the panel takes none of our commands, though the diag shows them flowing with no SPI2 errors. The boot test (`docs/reports/first-boot.md`) lit this same panel with the same start-up table (`ui_lcd_st7789.c`). Already ruled out: SPI2 mode, rate, pin speed and pulls, the select path, the command table (`docs/reports/panel-trace.md`, `docs/reports/panel-supply.md`).

## Read only

- The three reports above, `docs/reports/rx-screen.md` (the diag words), `docs/reports/power-trace.md` § 2.
- The fork in `uhsdr/` of the main checkout (branch `pmr171`, `ebc3f03b`; read only; fork branch `spi-speed` changes only `basesw/ovi40-h7/Src/spi.c`'s SPI2 pins): `drivers/pmr171/pmr171_boot_test.c`, `pmr171_boot_pins.h`, `pmr171_full_pins.h`, `pmr171_expander_glue.c`, `pmr171_bk4819_glue.c`, `drivers/ui/lcd/ui_lcd_hy28.c` and `ui_lcd_st7789.c` by function, `basesw/ovi40-h7/Src/spi.c`, `main.c` and the start-up order up to the main loop.
- ELFs, with `arm-none-eabi-objdump`/`nm` only: the boot test `build/uhsdr/fw-i40h7-pmr171-boot.elf`, the full receive image `build/flash/rx-ebc3f03b.elf`.

## Questions, each answered with evidence (file and line)

1. **Reset order:** in the full image, put in time order the panel reset's low and high writes and the first panel command (0x11). Are the expander writes queued or deferred, so the reset could end after the start-up table? Does any later write (expander refresh, power hold, backlight, keys, lights) drive the reset bit low again? What did the boot test do with that bit?
2. **Other SPI2 users:** after the panel start-up, does anything re-initialize SPI2 or its pins (`HAL_SPI_Init` again, mode 3 for another chip, UHSDR's touchscreen code, the BK4819 glue, DMA for fills), or hold a select low that shares the bus?
3. **Framing:** chip select against the end of each transfer (EOT on the H7, not just TXE), D/C settling before the select, SPI2's NSS, keep-IO-state, idleness and FIFO settings: boot test (direct registers) against the full image (HAL).
4. **Pins at the first command:** every pin the boot test sets before its first command against the full image's state at that moment (not at rest), including PI0, PI10, PI11 and PG11, which the stock holds high and ours leaves unset. Could any be the panel's supply, enable or a second select?
5. **The fan:** where the full image could drive PG12 low earliest, as the stock (file, function).

## Report

`docs/reports/panel-boot-diff.md`, at most 50 lines: a table of the differences (boot test, full image, evidence), ranked by how likely each explains a panel that takes no commands; for the top three, the exact one-variable change for an experiment image (file, function, what to change); the fan change; Next.

## Leave alone

No code changes, no builds, no device calls.

## Done when

The report is pushed on branch `panel-boot-diff` (worktree in the start message). Hand back at most 8 lines.

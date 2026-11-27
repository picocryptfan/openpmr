# first-boot: report

Brief: `docs/briefs/first-boot.md`. Branch `first-boot` here (from `master` `6fe2d11`) and in the fork (from `pmr171` `7f463a88`). No device, no openocd, no flashing.

## Result

- `-DPMR171_BOOT_TEST` (needs `-DPMR171_BOARD`, refuses `-DPMR171_CAT`): the Makefile swaps the source list for the boot test's own: `drivers/pmr171/pmr171_boot_test.c`, `drivers/ui/lcd/ui_lcd_st7789.c`, `ui_lcd_hy28_fonts.c`, and from the HAL only the start-up file, `system_stm32h7xx.c` and the core, cortex, GPIO, RCC, RCC-ex, PWR and PWR-ex files. None of UHSDR's radio code is compiled, so nothing can call `mchfMain` or key.
- `main`: PC13 high (level before mode) first; interrupts the stock bootloader may have left on are masked and cleared; I-cache, `HAL_Init`, `HAL_RCC_DeInit`; the stock clocks (HSE 16 MHz bypass, PLL1 M8 N400 P2: 400 MHz, HCLK 200, APB 100, flash latency 3; PLL3 M16 N192 P3: 64 MHz for SPI1-3; PLL2 left off); the four other SPI2 selects high (level before mode), then the six display pins; SPI2 by register (master, 8-bit, mode 0, 64 MHz / 8 = 8 MHz, software select); the panel; text; backlight on; loop.
- ST7789V start-up in the LCD layer (`ui_lcd_st7789.[ch]`), bus handed in by the caller (a write with the data/command level, a delay), so the full firmware can reuse it: software reset 0x01 and 150 ms in place of the expander reset bit, then the stock table from `docs/hardware-reference.md`, screen filled black. Text with UHSDR's 1-bit fonts, decoded as `UiLcdHy28_DrawChar_1bit` does. The loop shows "PMR-171 open firmware", "boot test, TX compiled out", the build date and time, and "loop N" redrawn every 250 ms.
- TX compiled out, asserted twice: a Makefile rule after the link fails the build if `mchfMain` or `RadioManagement_SwitchTxRx` is in the ELF (log line `[OK] ... has no mchfMain, no RadioManagement_SwitchTxRx`), and the pin check below refuses the same symbols.
- `tools/check-pmr171-pins.py <elf>` (`~/Work/.venv/bin/python -I`): runs `tools/pinmap` and fails on: a pin outside the allow-list set up or written; PH7/PH8 seen at all (read included); an unresolved GPIO call; a MODER/ODR/BSRR store of an unknown value, a full MODER store setting a pin outside the list, a full ODR store; a peripheral clock other than GPIOB, GPIOC, GPIOD, GPIOG, GPIOI, SPI2; a `_SEL` pin written low; the two symbols above. It reads the allow-list from the fork's header, so there is one list.
- `tools/check-pmr171-layout.sh <elf> --no-flash-writes`: the boot image has no config store, so instead of the store table it requires that no flash writer is linked (`pmr171_flash_layout`, `Flash_Erase`, `Flash_Program`, `HAL_FLASH_Program`, `HAL_FLASHEx_Erase`). Without the option it behaves as before.
- `tools/build-uhsdr.sh firmware-pmr171-boot`: builds with `-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_BOARD -DPMR171_BOOT_TEST` (the board flags only reach the fonts' headers), then both checks; cleans the boot objects at the end.

## Commits

- Fork `first-boot`: `1c1b4054` ST7789V driver; `7e30a9a6` boot test, allow-list, linker script, Makefile; `0d0f358e` the other SPI2 selects held high.
- Here `first-boot`: `d2e8402` pin check, build target, layout option; `47c581b` selects allowed, never low; this report in its own commit.

## Allow-list (`drivers/pmr171/pmr171_boot_pins.h`, each with its pin-map row)

| pin | setup | use |
|---|---|---|
| PC13 | out-pp, pull-up, set high first | power hold |
| PI1, PI2, PI3 | AF5, pull-down | SPI2 SCK, MISO, MOSI |
| PD7 | out-pp, idle high | display select, active low |
| PI8 | out-pp | display data/command, high for data |
| PD2 | out-pp, low until the text is drawn | backlight |
| PB13, PG3, PD6, PG7 | out-pp, set high before mode and before SPI2 starts, never written low | selects of the BK4819, NOR flash, fourth SPI2 device, touch |

pinmap on the built image: 11 pins touched, exactly these, 11 init sites, the four selects only ever set, 0 unresolved.

## Heartbeat (`.pmr171_heartbeat`, NOLOAD at DTCM `0x20000000`, symbol `pmr171_hb`, 40 bytes)

| addr | field |
|---|---|
| 0x20000000 | magic `0x31373150` ("P171") once `main` runs |
| 0x20000004 | stage: 1 power hold, 2 clocks, 3 pins, 4 SPI2, 5 panel started, 6 looping; `0xEE0000nn` if stage nn failed (clock set-up only) |
| 0x20000008 | loop counter |
| 0x2000000C | HAL tick (ms) at the last loop |
| 0x20000010 | fault marker `0xFA17FA17` after a HardFault, else 0 |
| 0x20000014-0x20000024 | stacked PC, stacked LR, CFSR, HFSR, BFAR |

The start-up code does not clear it; `main` writes every field. After a HardFault the core spins in the handler, so a halt shows the record.

## Image

`fw-i40h7-pmr171-boot.elf`: text 10824, data 12, bss 76 bytes; `.bin` 10836 bytes, vectors at `0x08020000` (sp `0x2407fff8`, reset `0x080202d9`).

## Defaults chosen, limits

- Commands go out as 0x00 then the command byte with data/command low, as the stock driver does. The select stays low for one command or one data run, not per byte as in the stock driver.
- PLL3 runs its 1 MHz input with the medium VCO (the wide one needs 2 MHz in); OVI40 uses wide. The supply set-up copies OVI40's.
- The documented negative gamma (0xE1) has 13 values, the command takes 14: sent as documented, so the last stays at its reset value.
- The window for drawing puts x on the column address (0x2A) and y on the row address (0x2B), as MADCTL 0x60 implies; the stock start-up writes columns 0-239, rows 0-319 before its fill, which I kept. If text comes out skewed on the device, swap these.
- The 4 build warnings are newlib's `_close`, `_lseek`, `_read`, `_write` stubs. To keep every GPIO store resolvable, the data/command level is set by two small functions instead of one computed write: pinmap's single forward pass took the wrong port register for a store the compiler had placed after a return (a false PD8 write). Worth a look in pinmap at the next review.

## SPI2 selects (coordinator's decision on the recommendation)

- PB13 (BK4819), PG3 (flash), PD6 and PG7 (touch) are held high from before SPI2 starts, so those chips ignore the display traffic; the stock driver raises them before each display transfer. PD6 is also set up as SAI1_SD_A in the stock image; an idle-high output does not disturb that, and this image has no SAI.
- PI1-PI3, PD7 and PI8 are on pin-map's "confirm by SWD before driving" list (SPI2 and the untraced outputs); this job drives them on the strength of the board-io display trace, as the brief's list does.

## Device steps for the first run (only with the owner's OK, after the restore drill)

1. Owner OK in the thread; device hours agreed.
2. Restore drill passed: stock backup written back and verified on this unit (roadmap 5).
3. Radio on its own battery, probe on P6, no antenna load needed (nothing keys), probe never powering it.
4. Write `build/uhsdr/fw-i40h7-pmr171-boot.bin` at `0x08020000` only (sectors 1-9); never erase sectors 0, 14 or 15.
5. Reset, let the stock bootloader jump in; release the power button after about 3 s.
6. Read `0x20000000`, 10 words: magic, stage 6, counter rising between two reads, fault marker 0; text on the panel, backlight on, power held with the button released.
7. Restore the stock image and verify, unless the owner says to keep the test image.

## Checks (on the commits above)

Fork `7e30a9a6`, here `d2e8402`, one run (`build/first-boot/checks-1.log`): `both` bootloader rc 0, 5 warnings, firmware rc 0, 40 warnings (unchanged); `firmware-pmr171` flash guard 59/59, rc 0, 40 warnings, layout ok; `firmware-pmr171-boot` rc 0, 4 warnings, layout ok (no flash writer), pins ok, `[OK]` symbol rule; `make -C firmware check test` clean, all self-tests passed. Negative tests: the pin check fails `build/uhsdr/fw-i40h7.elf` with 143 problems (once on the copied reference, once on the `both` rebuild, which overwrote that copy); that ELF holds both forbidden symbols; `--no-flash-writes` fails `fw-i40h7-pmr171.elf` (`Flash_Program`, `pmr171_flash_layout`). After the selects (fork `0d0f358e`, here `47c581b`): `firmware-pmr171-boot` rc 0, 4 warnings, layout ok, pins ok (11 pins); the pin check still fails `fw-i40h7.elf` (137 problems). The other targets were not rebuilt: the change is inside the boot-test block.

## Next

- Docs now out of date: `docs/roadmap.md` items 5 and 7 (the image exists), `STATUS.md` Pick up here: the coordinator's.
- Coordinator: merge; then the SWD runner (roadmap 9) and the first device run.

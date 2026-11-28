# panel-ui: report

Job of 28 Nov 2026 (brief `docs/briefs/panel-ui.md`). All checks pass on the final commits: fork `19ae1fa0`, here `3c70edb` (the code; this report is the next commit).

## Commits

- Fork, branch `panel-ui`: `9aed8b9c` untracks `mchf-eclipse/drivers/ui/menu/ui_menu.Td` (`git rm --cached`, fork `.gitignore`), in a commit of its own. `15a65e0d` adds the ST7789V display type, the SPI2 pins and the shared window helper. `19ae1fa0` makes the boot screen header-only, moves `boot_pins` out of line and puts the title on two lines.
- Here, branch `panel-ui`: `bc2861d` adds the simulator and check, `8bbf85c` updates the boot scene, `3c70edb` adds `tools/panelsim/README.md`.

## Display type and how it is picked

- `DISPLAY_ST7789V_SPI` in `mchf_display_types_t`, under `PMR171_BOARD` only. With `PMR171_BOARD`, `display_infos[]` holds that one entry and nothing else, so `UiLcdHy28_DetectController` picks it without probing. Upstream builds compile the old list unchanged (`#else`).
- Its hooks: the ID read runs `St7789_Init` through a `St7789_Bus` built on UHSDR's SPI path (`UiLcdHy28_SpiSendByte`, the CS and DC macros, `HAL_Delay`) and returns 0x7789. The window uses the new `St7789_SetWindow` (0x2A, 0x2B). The RAM write uses 0x2C. Drawing reuses the ILI9486 SPI paths (`WriteDataOnly`, `BulkPixel_*`), so text, fills, lines and the spectrum's bulk writes all reach the panel. The start-up table stays in `ui_lcd_st7789.c`, the one copy, which the boot test shares.
- SPI2: mode 0 and soft NSS (OVI40 uses mode 3). `HAL_SPI_MspInit` uses PI1/PI2/PI3 AF5 under `PMR171_BOARD`. `UiLcdHy28_GpioInit` drives the other selects (PB13, PG3, PD6, PG7) and DC (PI8) high before making them outputs. The select is PD7 and the backlight PD2. The OVI40 `LCD_RESET` pin toggle is skipped: the software reset stands in.
- DMA: UHSDR's `USE_SPI_DMA` is for non-H7 only, so nothing on H7 uses SPI DMA. If the simulator sees a DMA start, the scene fails.
- A generic fix: `UiLcdHy28_DisplayInfoGet` now scans until the `DISPLAY_NUM` sentinel; the old loop read past a table shorter than the enum.

## Simulator (`tools/panelsim/`, README there)

- Real fork code built with `cc -std=gnu11 -O1 -DPMR171_BOARD`, with 0 warnings: the whole of `ui_lcd_hy28.c`, plus `ui_lcd_st7789.c`, `ui_lcd_hy28_fonts.c`, `pmr171_boot_screen.h` and `pmr171_boot_pins.h`.
- Stubs in `stub/`: `uhsdr_board.h` (GPIO ports as plain registers, SPI2, HAL delay, the OVI40 LCD pin names, the layout table, `ts`), `uhsdr_board_config.h`, `spi.h`, `fmc.h`, `arm_math.h`. `sim.c` records each SPI2 byte with DC, the selects and the SPI mode, plus select rises, delays and the backlight.
- `check.py` builds and runs both scenes, decodes the stream into a 320x240 RGB565 frame, and writes `build/panelsim/boot.png` and `test.png` (zlib, stdlib).

## Scenes and checks

- `boot`: `Pmr171_BootScreen_Draw` then "loop 1", through a copy of the boot test's `lcd_write`. 259 commands, 5 boxes.
- `test`: `UiLcdHy28_Init` must return `DISPLAY_ST7789V_SPI`, 320x240, from SPI2 in mode 3. Then: the six fonts, a filled and an outlined rectangle, a line, a double line, a point, and a 200x64 spectrum-style block through `BulkPixel_Put` and `BulkPixel_PutBuffer`. 124 commands, 12 boxes.
- Checked:
  - The start-up matches the Panel start-up line of `docs/hardware-reference.md`, parsed at run time: 20 commands, parameters and the 120 ms delay, with 0x01 standing in for the reset.
  - Then a full-frame fill.
  - Every byte goes out with the panel selected, the other selects high and mode 0.
  - Every window and pixel stays inside the frame; a write while asleep or in another colour mode fails.
  - At the end the panel is on, awake and inverted, with the backlight on.
  - Each box holds its colours and exact counts, and nothing non-black lies outside the boxes.
- Result: 2/2 scenes pass.
- Mutation runs, made locally and not committed, each failed the check as they should: a changed VCOM parameter, a byte with the select high, another select low, SPI mode 3, a changed spectrum pixel.
- Blind spot: a pixel dropped inside the black clear goes unseen, because the frame counts it as written black.

## Findings

- The boot title "PMR-171 open firmware" in 16x24 is 336 px wide, past the 320 px frame, so the panel cut it at 19 glyphs. It is now two 16x24 lines. 12x12 would fit, but it pulls its font table into the boot image: 13264 bytes of text, past the 2 KB margin.
- The boot heartbeat's PANEL stage is now set after the text is drawn, not before.
- `tools/check-pmr171-pins.py` follows pin constants only forward from their loads. Once the boot screen moved, LTO inlined `boot_pins` into `main` with pin numbers held in registers, and the check reported PG0 and PI0. `boot_pins` is now `noinline`; the code is unchanged and all 11 pins resolve. Any future change to `main` can trip this again.
- `docs/hardware-reference.md`: nothing new, unchanged.

## Checks on the final commits (fork `19ae1fa0`, here `3c70edb`)

- `check.py`: 2/2 scenes, start-up 20 commands, 0 host warnings.
- `firmware-pmr171`: rc 0, 40 warnings, layout ok, flash guard 59 checks 0 failed.
- `both`: bootloader 5 warnings, firmware 40, both rc 0 (unchanged).
- `firmware-pmr171-boot`: rc 0, 4 warnings, text 10948 bytes (10824 + 124), layout ok, pins ok (11, all on the allow-list).
- `make -C firmware check test`: passed.

## What the main screen needs next

- In `mchfMain` start-up and the `MX_*` inits: the PMR-171 clocks and pins. SPI2's MSP is now PI1-3; its kernel clock under UHSDR's clock tree is unknown. Prescaler 8 is set, and the real SCK rate needs a scope or the RCC values.
- The expander and I2C bus (PH7/PH8): the panel reset, keys and codec. The encoder.
- Touch is not fitted. Its select PG7 is held high, and `TP_IRQ` (OVI40 PG6) needs a PMR-171 mapping or a stub.
- To run `UiDriver` in the simulator: stubs for `ts`, the audio and DSP state, the menu, the RTC and the config store, or a screen-only build of `ui_driver.c`.

## Next

1. Coordinator: merge `panel-ui` both sides and look at the PNGs (`python -I tools/panelsim/check.py` writes them).
2. A main-screen sim job: `UiDriver_Init` plus the spectrum in panelsim, with the stubs listed above.
3. On the first device run, with the owner's OK: confirm the SPI2 rate and that the panel matches `boot.png`.

# panelsim: the PMR-171 panel on the host

Builds the fork's LCD code with plain `cc`, records every byte it sends the ST7789V, decodes that stream into a 320x240 RGB565 frame and writes it as a PNG. It shows what the panel would show, without the radio.

```
~/Work/.venv/bin/python -I tools/panelsim/check.py
```

Prints one line per scene and a summary, writes `build/panelsim/boot.png` and `build/panelsim/test.png` (gitignored), and exits 0 only when every check passes.

## What runs

- Real code from the fork (`uhsdr/mchf-eclipse`, built with `-DPMR171_BOARD`): `drivers/ui/lcd/ui_lcd_hy28.c` (UHSDR's LCD layer, whole file), `ui_lcd_st7789.c` (the start-up table, windows, the boot test's text), `ui_lcd_hy28_fonts.c`, the boot test's screen (`drivers/pmr171/pmr171_boot_screen.h`), and the real headers, `pmr171_boot_pins.h` included.
- Stubs (`stub/`): `uhsdr_board.h` (GPIO ports as plain registers, SPI2, `HAL_Delay`, the OVI40 LCD pin names, the layout table), `uhsdr_board_config.h` (the display switches of an OVI40 H7 build), `spi.h`, `fmc.h`, `arm_math.h`. `sim.c` implements them: a GPIO write updates the port, and each SPI2 byte is recorded with the data/command level (PI8), the panel select (PD7), the other SPI2 selects (PB13, PG3, PD6, PG7) and the SPI mode; select rises, delays and the backlight (PD2) are recorded too. Starting the parallel bus or SPI DMA stops the run.

## Scenes

- `boot`: the boot test's screen (`Pmr171_BootScreen_Draw`, then "loop 1"), through a bus written as the boot test's own `lcd_write`.
- `test`: `UiLcdHy28_Init` (it must pick `DISPLAY_ST7789V_SPI` at 320x240), then through UHSDR's primitives: each of the six fonts, a filled rectangle, an outlined one, a line, a double line, a point and a 200x64 spectrum-style bulk block (`BulkPixel_Put` and `BulkPixel_PutBuffer`). SPI2 starts in the OVI40 mode 3, so the display type must switch it to mode 0.

## What the check tests

- The start-up: parsed from the Panel start-up line of `docs/hardware-reference.md` (commands, parameters, the 120 ms after sleep out), with the software reset 0x01 and at least 120 ms standing in for "reset"; then the fill: 0x2A 0-319, 0x2B 0-239, 0x2C and 76800 black pixels.
- The bus: every byte with the panel selected, the other selects high, mode 0; no select rise inside a pixel.
- The decoder: commands 0x00 (NOP), 0x01, 0x10/0x11, 0x20/0x21, 0x28/0x29, 0x2A, 0x2B, 0x2C, 0x36, 0x3A and the table's power and gamma commands; any other command, a parameter without a command, a memory write while asleep or outside MADCTL 0x60 / COLMOD 0x05, a window outside the frame or a pixel past its window fails the scene.
- The end state: awake, display on, inversion on, backlight on.
- The boxes: each box the scene lists in `build/panelsim/<scene>.man` holds what it says (filled and line boxes one colour, exact count; the outline its ring; text only its two colours; the 8-bit font blends with a tenth of the box near white; the spectrum block exact counts per colour), and every pixel outside the boxes is black.

The PNG shows colours as the panel does with inversion on (the stock setting); unwritten pixels are magenta.

## Record format (`build/panelsim/<scene>.rec`)

Two bytes per record: `0x10 | flags, byte` for an SPI2 byte (flags: 1 data, 2 panel select high, 4 another select low, 8 not mode 0); `0x30, 0` select rise; `0x50, level` backlight; `0x40` then 4 bytes little-endian for a delay in ms.

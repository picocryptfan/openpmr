# panel-supply: what else the stock does for the panel, and the pins ours leaves different (read only)

Branch `panel-supply`, base master 2e1be39. Stock app from the SWD backup (`tools/stock-ana.sh`, power-trace's listing); ours from fork `pmr171` ebc3f03b; the stock's pins from `20261130T012941Z-gpio-rx.txt`. No device, builds or code changes. Item 4 (the stock's kernel clock) not traced: budget.

Key fact found on the way: the boot test put text on this panel (`first-boot-2.md`, 30 Nov 03:32 UTC) with the same table (`ui_lcd_st7789.c`), SPI2 driven directly from the CLKP kernel clock, and no expander write at all (its reset is the 0x01 command). So the panel, its supply and the table work; the cause is in what the full image does differently.

## 1. The command table (high)
The stock (`0x0803d0de`): expander reset pulse, 0x11, 120 ms, then 0x36 (1 param), 0x3A (1), 0xB2 (5), 0xB7, 0xBB, 0xC0, 0xC2, 0xC3, 0xC4, 0xC6 (1 each), 0xD0 (2), 0xE0 (14), 0xE1 (13), 0x21 (inversion on, 0), 0x2A (4: columns 0-239), 0x2B (4: rows 0-319), 0x29 (display on, no wait), 0x2C, then the whole screen filled black (`0x0803d098`: window 320 x 240, 76,800 pixels of 0).
Ours (`st7789_start`, `St7789_Init`): the same commands, counts, values and order, the same black fill. Differences: ours sends 0x01 then waits 150 ms before 0x11 (harmless by the datasheet); ours pulses the reset once, the stock twice (see 2). None can leave the screen black. Note: both end with a black fill, so a black screen can't tell a failed init from a good init whose later drawing never arrives; the diag's command count (about 22 after init, rising as the UI draws) does.

## 2. Before the panel init (high on the order; medium that nothing earlier powers the panel)
The start-up routine `0x0806d250` makes 16 other calls first, then the display start `0x0803d34c`. `path` finds no route from any of those 16 to the expander write or the HAL GPIO init (call graph; pointers not followed). The display start then:
1. PD2 (backlight) output, low.
2. Set-up `0x0803d298` with the descriptor at `0x080dee08` (type 9, one fixed entry, no probing; panel-trace's `0x080dedf4` is 0x14 early): select PD7 output and high; PD3 output, never written; PI8 output (types 7 and 9 only).
3. Prescaler: the descriptor's flag byte gives /8 for this panel (/4 for the type 7 entry), then SPI2 enabled.
4. Reset pulse on exp 0 bit 5 (`0x0803be54`), then the ID hook, which returns 0x7789 without touching the bus; then the init, which pulses the reset again.
No supply or enable bit, no other expander write, no wait other than the reset's. The other panel (type 7) is not tried.

## 3. Pins: the stock at rest in receive, and ours by the first panel command
| Pin | Stock (mode, AF, level) | Ours by the first command | Same? |
|---|---|---|---|
| PD2 backlight | out, 1 | not set by the display code before the init (`UiLcdHy28_BacklightInit` runs after it) | check |
| PD3 | out, 0 (never written) | not set (excluded in `UiLcdHy28_GpioInit`) | differs: expect analog |
| PD6 | out, 1 | out, 1 | yes |
| PD7 select | out, 0 at rest (held low after the last write) | out, 1 between transfers | level differs, harmless |
| PI1 SCK, PI2 MISO, PI3 MOSI | AF5 (pull-down by pin-map) | AF5, no pull, speed low (`spi.c` MSP init) | speed: see 4 |
| PI8 D/C | out, 1 | out, 1 | yes |
| PB13 BK4819 | out, 1 | out, 1 | yes |
| PG3 NOR flash | out, 1 | out, 1 | yes |
| PG7 | out, 0 | out, 1 | differs |
| PC13 power hold | out, 1 | out, 1 | yes |
| PI0, PI11 | out, 1 (use not traced) | not found in ours | differs |
The `gpio` record has no OSPEEDR or PUPDR, so it can't show speed or pull.

## 4. Ranked: what could leave the screen black
1. Panel held in reset by expander 0 bit 5 (medium). The boot test lit the panel without touching the expander; the full image writes exp 0 to 0 at its start (bit 5 low, the panel in reset) and relies on `Pmr171Expander_PanelReset` to raise it; those writes are dropped if exp 0 did not start. Settled by diag words 8-10 (started mask, the three reset writes' status). Change: start exp 0 with bit 5 high, and retry the start or report it if it fails.
2. SPI2 pins at low speed with a 12 MHz SCK (low to medium). Ours sets PI1-PI3 to the lowest output speed; at 12 MHz the edges may be too slow for the panel to read bytes, and the bytes go out with no error. The boot test drove its own pins (its speed not read). Not settled by `diag` or `gpio` (no OSPEEDR): the fix is cheap, very high speed on PI1-PI3, or a third `diag` word with GPIOI OSPEEDR.
3. Kernel clock and rate (low). Ours: PLL3 at 96 MHz, /8, 12 MHz (main.c:322); the boot test: CLKP. The `spi2` diag word shows ours' source and prescaler.
4. PG7 driven high where the stock holds it low, and PI0, PI11 left unset where the stock holds them high (low): only matters if one is not what pin-map guesses (PG7 a touch select). The `gpio --label ours-rx` read shows each against the table above.
5. SPI2 traffic before the panel's select is an output (low): `Pmr171Bk_Init` runs before `UiLcdHy28_GpioInit`, with PD7 floating; the reset pulse after it clears the panel.

## Next
Read the run's diag words 8-13 and `gpio --label ours-rx` against § 3. If the expander and SPI2 words are clean, try very high speed on PI1-PI3.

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
| PI0, PI10, PG11 (out 1); PG6, PG12, PD3, PB1 (out 0); PI11 (out 1) | stock outputs | analog in ours' record | differs |
Ours' record (`20261130T193844Z-gpio-ours-rx.txt`, coordinator's read) matches the display pins' modes; PB12 (red LED) and PG7 are high in ours, low in the stock. Neither record has OSPEEDR or PUPDR.
Who sets the extra outputs (pin-map addresses, the routine by its prologue): PI0, PI10, PG11, PG6 and PG7 are set up in one routine, `0x0808f140`, next to the routine that sets up PC10-PC12 as scan lines (`0x0808f11c`); pin-map lists no writer for any of them, so their levels are the set-up's, and their OVI40 names are key inputs (BUTTON_G1, G4, E4): most likely the key matrix (guess). PI11 is set up in `0x0807ed30`, which turns it between output and input (a two-way line). PB1 is the TX/RX switch, PG12 SPI6 or an output, PD3 the unused display reset. When `0x0808f140` runs against the panel init: not traced (budget).

## 4. Ranked: what could leave the screen black (after the 19:38 run)
The run rules out the expander reset (started, reset writes ok), SPI2 failures, the mode and the select path: commands flow at about 100 a second, last 0x2C. At 50 s the diag also shows the backlight at level 0, blanked, PD2 low: check the screen was read while lit, or the run saw a blanked UI, not a dead panel.
1. SPI2 pins at the lowest output speed with a 12 MHz SCK (medium). `spi.c` sets PI1-PI3 to the lowest speed; the bytes then leave with no error while the panel may misread every one, and a misread init leaves sleep on and the display off: black. The boot test drove its own pins (speed not read). Not settled by `diag` or `gpio` (no OSPEEDR): change PI1-PI3 to very high speed, or read GPIOI OSPEEDR (0x58022008) once.
2. Kernel clock and rate (low): pll3_p /8 = 12 MHz confirmed; the boot test ran from CLKP. Within the panel's write spec; only 1 makes it matter. A test: /16 for the init.
3. The extra stock outputs, PI0, PI10, PI11, PG11 (low): set up away from the display path, with key-matrix names; the boot test lit the panel without them (its own pins only, medium). A cheap check: set them as the stock holds them and see if the screen changes.
4. PG7 high in ours, low in the stock (low): matters only if PG7 is not the touch select pin-map guesses.
5. SPI2 traffic before the panel's select is an output (low): `Pmr171Bk_Init` runs before `UiLcdHy28_GpioInit`; the reset pulse after it clears the panel.

## Next
Read GPIOI OSPEEDR on ours, or build with PI1-PI3 at very high speed; then the stock's levels on PI0, PI10, PI11, PG11 as a test.

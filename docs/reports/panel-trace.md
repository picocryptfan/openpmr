# panel-trace: the stock's path for each display command, against ours (read only)

Branch `panel-trace`, base master 53403ac. Stock app from the SWD backup (`tools/stock-ana.sh`, power-trace's listing); ours from fork `origin/pmr171` ebc3f03b. No device, no builds, no code changes.

Result: the stock's command path matches ours in every point traced. Nothing found here can leave the screen black; the cause is outside the SPI command path (high confidence on items 1 to 3, medium on the kernel clock, not traced).

## 1. The four calls before chip select low (high)
They sit in the stock's select routine `0x0803bd20`, then it drives the panel's select low from the display struct (port at offset 0xc, pin at 6: PD7, from the ST7789 descriptor at `0x080dedf4`). Each of the four only drives another SPI2 device's select high (deselect):
- `0x0805f810`: PD6 high, through the HAL write-pin.
- `0x0805f23c` and `0x0805f2a4`: PB13 high (two routines, same pin; direct set register).
- `0x0806c67c`: PG3 high.
No bus lock, no wait, no SPI mode or speed change, no delay.

## 2. The hook at offset 0x24 and its pair (high)
- The ST7789 descriptor holds two small routines on PI8: one sets it low (`0x0803bc60`), one sets it high (`0x0803bc50`); the other panel's descriptor (`0x080dedb8`) has the same pair (`0x0803bc28`, `0x0803bc18`).
- The command routine `0x0803c080` calls the hook at 0x24 after select low, then sends 0x00 and the command, then raises select. The data-start routine `0x0803bd40` selects and calls the hook at 0x20. By pairing: 0x24 is PI8 low (command), 0x20 is PI8 high (data). Not traced: the copy from descriptor to struct (medium on which offset gets which routine, high that both are PI8 and nothing else).
- After each command the stock's write-command wrapper (`0x0803c0a4`) selects again and sets data mode at once, so select stays low into the parameter bytes. Ours closes select after the command and reopens it for data. The ST7789 accepts both.
- A byte (`0x0803bd54`) is one HAL transmit-receive of one byte, 15 ms timeout. Ours: the same call, 100 ms timeout.
- The struct's byte at offset 4 picks SPI (set) or the FMC parallel bus at 0x60000000 (clear); the ST7789 descriptor sets it.

## 3. SPI2 as the stock uses it (high, except the clock)
- Init (`0x08030140`): master, full duplex, 8-bit, CPOL 0, CPHA 0 (mode 0), MSB first, software select, select pulse off, prescaler /4.
- `0x0803bf04` keeps a display prescaler, /4 or /8 by its argument (callers not traced), and enables the SPI.
- Touch or fourth device (`0x0803bcf0`, `0x0803bc74`, used by `0x0803be10`): waits for the HAL SPI state to be ready, raises the panel's select, sets /32, drives PG7 low, does a 7-byte exchange, PG7 high, then restores the saved display prescaler. Mode never changes; only the prescaler.
- Kernel clock: not traced here (budget). rx-screen gives the stock 16 MHz, consistent with /4 of 64 MHz.

## 4. Ours against it
| Point | Stock | Ours | Black? |
|---|---|---|---|
| SPI mode | mode 0 | MX_SPI2_Init sets mode 3, then `UiLcdHy28_SpiInit` re-inits mode 0 for the ST7789 | no (if the re-init runs) |
| Prescaler | /4 (or /8), /32 for PG7 | lcd_spi_prescaler, /8 at 96 MHz = 12 MHz | no |
| Select pulse (NSSP) | off | on (from MX_SPI2_Init); no effect with software select on a GPIO select | no |
| Other selects | PD6, PB13, PG3 high before each select | set high once; BK4819 glue raises PB13 after its frames | maybe, only if one is driven low between |
| D/C | PI8, low command, high data | the same | no |
| Framing | 0x00 then command | the same | no |
| Select across params | held low from command into data | closed, reopened | no |
| Byte timeout | 15 ms | 100 ms | no |

Change needed: none proven. Optional, cheap: raise PD6, PB13, PG3 (and PG7) before each select in `UiLcdHy28_SpiLcdCsEnable`, as the stock does.

What the next run's diag shows: SPI2 prescaler, size, mode, master, soft select and kernel clock (the `spi2` word, so whether the mode 0 re-init took), HAL errors on panel bytes, byte and command counts. What it can't show: the levels of PI8, PD7 and the other selects on the wire, whether the panel received the bytes, and the panel's supply and reset line.

## Next
If the diag is clean with the screen black: trace the panel's supply (an expander bit or rail before the reset) and the stock's display set-up `0x0803d338` before the init, and the kernel clock choice in the stock's clock set-up.

# rx-waterfall-2: a faster screen bus

Brief `docs/briefs/rx-waterfall-2.md`. Branch `rx-waterfall-2` in both repositories, from main b0497a5 and fork 26db83c8. No ARM build (the coordinator builds), no device calls.

## 1. Panel writes at 32 MHz (fork 44b00a71, main 7c8d190)
- Speed: 64 MHz / 2 = 32 MHz. The ST7789V's serial write cycle is 16 ns at least (62.5 MHz); its read cycle 150 ns. The stock firmware runs this bus at 16 MHz on the same wiring, the pins at high speed (`spi.c`). Confidence in the 16 ns figure: from memory of the ST7789V datasheet, not checked against a copy here. `docs/reports/rx-waterfall.md` gave 66 ns, which is the ST7735's figure (a guess as to why).
- How: `firmware/spidma/spibus.h` (each user's divider, CFG1's MBR field); `UiLcdHy28_Pmr171_SpiFor(user)` in `ui_lcd_hy28.c` sets it before each transfer, and writes CFG1 only when the divider moves, after waiting out a pixel run and with SPE off (CFG1 is read-only with SPE on). Only in the firmware (`PMR171_CAT`); panelsim and the boot test image are unchanged.
- No overlap: every SPI2 user runs in the main loop (the BK4819 glue refuses from an interrupt: `__get_IPSR`), the HAL's transfers are polled and end with SPE off, and each user first calls `UiLcdHy28_Pmr171_SpiIdle`, which waits out a DMA run.
- Way back: hold MENU while powering on: panel writes stay at 8 MHz until the next power-on (`Pmr171Keys_MenuHeldAtStart`, one raw matrix scan in `UiLcdHy28_SpiInit`). Not saved: no setting id added (js8-tx-2 works on the settings files beside this job).

| SPI2 user | Before | After | Set where |
|---|---|---|---|
| Panel writes (commands, data, polled and DMA pixels) | 8 MHz (/8, `UiLcdHy28_SpiInit`) | 32 MHz, 8 with MENU held | `UiLcdHy28_SpiSendByte`, `UiLcdHy28_Pmr171_SpiBytes`, the DMA pixel call |
| Panel reads (ID at start-up, `SpiReadByte`, `SpiReadByteFast`) | 8 MHz | 8 MHz | before each read |
| BK4819 (PB13) | 8 MHz (the panel's setting) | 8 MHz | `Pmr171Bk_Send`, via `UiLcdHy28_Pmr171_SpiForBk4819` |
| XPT2046 touch (PG7, not fitted) | /32 around its read | same | `UiLcdHy28_SetSpiPrescaler` (unchanged) |
| NOR flash (PG3), PD6 device | not used by our firmware (only their selects held high) | same | - |

- Test: `test_spidma` gains the dividers and the CFG1 field (fails on the old tree: no `spibus.h`). 0 failed.
- Expected lines a second: the 320 x 120 rewrite drops from 77 ms to 19 ms. Image O drew 6.9 a second, so about 68 ms of each line was not the waterfall's write (a guess: the trace's writes, the FFT, the scheduler). So about 10-12 lines a second at speed 10, up from 6.9; the scheduler's ceiling at speed 10 is 15. The bus is no longer the cap; the next is the trace's writes and the scheduler step (Next 2).

## 2. DMA1_Stream4's interrupt (fork 44b00a71)
- STATUS says "no handler"; the code has one: `DMA1_Stream4_IRQHandler` (`stm32h7xx_it.c` l.238) calls `HAL_DMA_IRQHandler(&hdma_spi2_tx)`, and `MX_DMA_Init` enables the interrupt at priority 0. Our runs set no interrupt enable on the stream (CR and FCR), so it is never requested.
- Now masked and its pending bit cleared in `Pmr171Dma_Init`, so a stray request can't run the HAL's handler on a handle our runs bypass.

## 3. Trace edges, centre line, Spectrum panel rows
Not done: out of calls (Next 1).

## 4. Resolution today (from the code and `rx-waterfall.md`, no change)
1024-point FFT, 512 bins of 93.75 Hz over 48 kHz, 320 columns: 1.6 bins a column at zoom 1 (150 Hz a pixel), each column the strongest of its bins; 120 rows, one data line each; 64 palette steps. Nothing cheap left: finer needs UHSDR's zoom (fewer Hz a bin) or a larger FFT.

## Checks (main 6b71b5e, fork 44b00a71)
- `make -s -C firmware check test`: not complete. My `timeout 500` cut the test target off (`make: *** [Makefile:150: test] Terminated`); 57 suite lines before it all passed, none with a non-zero failure count, `test_spidma` ok. A gap: rerun without the cap.
- Panelsim `check.py`: 2/18 scenes. The main build doesn't link, from the base, not this job: mode-key-2 left `pmr171_modekey_glue.c` out of `tools/panelsim/mainbuild.py` (added, main 6b71b5e), and that glue calls `Pmr171Ft8_SetMode` (the FT8 glue, not in panelsim): a stub or the glue is still needed. So no pictures; no ARM build here.

## Next
0. Panelsim: stub `Pmr171Ft8_SetMode` (or build the FT8 glue), then all scenes and the ARM build (`ui_lcd_hy28.c`, the keys and BK4819 glue are compiled only there).
1. Item 3 of the brief (the rx-waterfall brief's items 4 and 5).
2. After the device read: if 32 MHz holds, measure the trace's write time and the scheduler step; a saved setting for the panel speed (SET row and the link) if the owner wants one.

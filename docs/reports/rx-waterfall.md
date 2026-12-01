# rx-waterfall: the audio interrupt's rate, the waterfall's lag and resolution

Brief `docs/briefs/rx-waterfall.md`. Branch `rx-waterfall` in both repositories, from main `de96984` and fork `7f3e8ca1`. No device calls.

## 1. The audio interrupt's rate: not a fault
- What sets it: SAI2 at 48 kHz (PLL2P 12.288 MHz = 256 x 48 kHz), I2S, two 32-bit slots; block B's RX DMA is circular over 2 x 32 frames (`IQ_BLOCK_SIZE` = 48000 / `IQ_INTERRUPT_FREQ` 1500), and `HAL_SAI_RxHalfCpltCallback` and `RxCpltCallback` each run one block: 1500 a second. `dim_ticks` counts once per block (`UiDriver_BacklightDimHandler`, first thing in `UiDriver_Callback_AudioISR`). The sample rate is right.
- The 16:25:34 read was `0 -> 332`: read 1 was 0, so the interrupt started inside the second (about 0.22 s of it), and 332 is not a rate. Every other read since 30 Nov with a non-zero first read gave 1500-1504. The panel writes are polled HAL calls that never mask interrupts, so they can't hold the interrupt off.
- Fix: the decoder (`tools/swd/run.py`) says "started between the reads ... not a rate; read again" when read 1 is 0. Test `test_diag_counter_from_zero_is_a_start_not_a_rate` (fails on the old text, which said "332 in 1 s"). Main `935f097`.
- Warning: the interrupt starts late. Image I read 0 at 16:25:17 and was still 0 at the first read of 16:25:34; image F's start read was 0 too. Something holds the audio start 10-20 s after power-up: not looked into (Next 3).

## 2. The screen's cost (from the code)
| What | Before | After |
|---|---|---|
| SPI2 clock | pll3_p 64 MHz / 8 = 8 MHz, 1 MB/s on the wire, polled (`USE_SPI_DMA` off on H7) | same |
| Pixel writes | one `HAL_SPI_TransmitReceive` per byte, plus the diag log: several us a byte (a guess, 2-4 us: not measured) | one call per 64 pixels (128 bytes): about the wire's 1 us a byte |
| Waterfall area 320 x 120 | 76,800 bytes: about 150-300 ms (guess, as above) | 77 ms |
| Spectrum area 320 x 60 | 38,400 bytes if all written; the trace writes only each column's changed run, a window (about 11 command bytes) per run, still per byte | same |
| FFT | 1024-point (512 complex IQ samples) -> 512 bins, 93.75 Hz a bin; 1.6 bins per column | same |
| Bins to columns | a weighted sum: neighbours blended, a carrier smeared over 2-3 columns | the strongest bin of each column's own bins (times 1.6, the same scale) |
| Rows | buffer 80 x 256 bytes held 60 of 320-wide lines: each data line drawn 3 rows tall, 40 lines on screen | 120 x 320 bytes: one data line per row, each drawn once |
| Palette | 64 steps interpolated from the mockup's `PAL` (`mv_wf_palette`, rx-spectrum) | same |
| Lines a second | a draw every speed x 20 ticks of 1500/s, a new data line every 3 draws: at speed 10, at most 2.5 lines/s, each a 3-row jump | a line every speed x 10 ticks: at most 150 / speed; the bus caps it near 11/s (77 ms + FFT) |
| A new line | the whole area rewritten as one window, newest line at the top | same, 1 row a step |

## 3. Fixes (fork `934c8dbe`)
- One data line per row: `sd.waterfall` sized for 120 lines of 320 under `PMR171_BOARD` (+17.9 KB in `sd`), `repeatWaterfallLine` 0 when the buffer holds the area, the scheduler's step kept at least 1.
- Each column its own bins, the strongest (`UiSpectrum_Pmr171MaxBins`), for the trace and the waterfall.
- Writes: the waterfall already went as one window; its pixels now go in one SPI transfer per 64 (`UiLcdHy28_Pmr171_SpiPixels`), with the same diag counts (`lcd_bytes`, the command log, `lcd_errors`).
- SPI clock left at 8 MHz: the ST7789V's serial write cycle is 66 ns minimum (15.15 MHz); the next step from 64 MHz is /4 = 16 MHz, 6 % over it. Margin chosen: stay inside the datasheet.
- The palette was already the mockup's.

## Not done
- Fast speed near 25 lines/s: the full rewrite takes 77 ms at 8 MHz, so about 11 lines/s is the ceiling (Next 1).
- Item 4 (the trace's smooth edges, the centre line) and item 5 (Spectrum panel binding): out of calls.

## Checks
(filled in after the run)

## Next
1. 25 lines/s: either SPI2's kernel clock from PLL1Q (400 MHz / 32 = 12.5 MHz, within the datasheet, but every SPI1-3 user's prescaler must move with it: BK4819, NOR flash, touch) for about 16 lines/s; or DMA from a double line buffer, so the FFT runs during the write; or the panel's vertical scroll (`VSCRDEF`/`VSCSAD`), which scrolls along the panel's native 320-line axis, sideways in our landscape set-up, so it doesn't fit without a portrait layout. Each about a job.
2. Item 4 and item 5 of the brief.
3. Why the audio interrupt starts 10-20 s after power-up (a `diag` read at 5 s steps after power-up).

# rx-panel-dma: the panel's pixels by DMA

Agent job, 1 Dec 2026. Main `rx-panel-dma` (code af7d900, plan in `docs/device-runs.md`), fork `rx-panel-dma` 70db70f5 on 3d8b92de. No device calls.

## Streams and why they're free
- DMA1 stream 4, DMAMUX1 channel 4, request SPI2_TX: the stream CubeMX already gave SPI2 (`basesw/ovi40-h7/Src/spi.c`), unused on H7 (`USE_SPI_DMA` off). The audio's SAI streams are DMA2 0, 1, 2 and 6; the UART glue's is DMA1 5; nothing else in `drivers/` touches DMA1 4. Set up by our code at the first run (clock, DMAMUX, CR, FIFO), not left to the MspInit's order with the DMA clock.
- No DMA or SPI interrupt at all: the stream's interrupt enables stay off, and the next SPI2 user ends the run. So nothing of ours runs above the audio.
- SPI2 is a simplex transmitter (CFG2 COMM) for the run, so there is no receive FIFO for an interrupt to overrun; CFG2 goes back as the HAL left it when the run ends.
- Buffers: two of 512 pixels (1 KB each), 32-byte aligned, in `.bss`, which the linker puts in AXI SRAM (0x24000000, reachable by DMA1). The D-cache is on (`SCB_EnableDCache`, `main.c`), so each buffer is cleaned by address before its run; a buffer in DTCM would be refused (fallback).

## Items
1. Pixels by DMA (main af7d900, fork 70db70f5): `firmware/spidma` holds the logic (chunks of 512, the two-buffer swap: one filled high byte first while the other is on the wire, the bus wait with its timeout, the polled fallback); the fork's glue (`ui_lcd_hy28.c`) does the registers. `UiLcdHy28_Pmr171_SpiIdle` waits a run out before: the panel's select going low or high, every command and read byte, the ST7789 read, the touch read and the BK4819's send. A wait past `SPI_TIMEOUT` (100 ms) aborts the run and counts in `lcd_errors` (status 3, code `HAL_SPI_ERROR_DMA`) and `lcd_dma_fb` bits 16-31; a run that can't start goes out on 3d8b92de's polled 16-byte path, counted in `lcd_dma_fb` bits 0-15. Host test `test_spidma` (new: chunking, swap with the wire read at the run's end, timeout and abort, fallback and its failure).
2. Measure: `pmr171_diag.wf_lines` counts waterfall rewrites (each scrolls in one line), `lcd_dma` the runs. Prediction: SPI2 runs at 8 MHz, 1 byte a microsecond, with or without DMA. A rewrite is about 77 KB (77 ms, `docs/reports/rx-waterfall.md`), so the waterfall tops out near 13 lines a second; DMA removes the HAL call per 16 bytes and lets the FFT and the next line's build run during the wire time, it can't make the wire faster.
3. Not done (calls): `rx-waterfall` brief items 4 and 5.
4. Plan: `docs/device-runs.md`, "the panel's pixels by DMA".

## Brief versus code
- 25 lines a second needs about 2 MB/s for full rewrites: SPI2 at 8 MHz can't. Ways there: SPI2 from PLL1Q at 12.5 MHz (about 20 lines/s, every SPI1-3 prescaler moves), or writing fewer bytes a line.
- The DMA path is built only where `firmware/spidma` is, the firmware (`-DPMR171_CAT`); panelsim and the boot test image keep the polled path, so panelsim doesn't exercise the DMA.

## Checks
Not finished at hand-back: `tools/job-checks.sh` pid 3060528, started 19:34Z on main d5d62b0 and fork 70db70f5, summary `build/job-checks.txt` (13 min in, still in `make -C firmware test` on a machine at load 27). Before it, on af7d900: `make -C firmware check` clean and `test_spidma` ok, run by hand. The firmware build, warnings, layout, EEPROM, pin and bool-order checks and panelsim are the coordinator's to read.

## Next
1. Flash after the owner's OK; the plan's reads. If the panel shows torn or wrong pixels, the register sequence is the first suspect (untested on hardware).
2. `diag` (`diag-problems`): print `lcd_dma`, `lcd_dma_fb`, `wf_lines` (+72, +76, +80) and lines a second from two reads.
3. `rx-waterfall` brief items 4 and 5; then the clock or fewer bytes a line for more lines a second.

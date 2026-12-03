# parity-radio: where our back end is slower or worse than the stock's

Static review, 3 Dec 2026, main c96f35a, fork 4f130707 (`parity-radio`). No device, no build. Paths: `main.c` is the fork's `basesw/ovi40-h7/Src/main.c`. "Datasheet" means ST's STM32H743 datasheet and RM0433, cited from memory: check the two rules marked (d) against the PDFs before changing code.

## Worse than the stock, or not proven, worst first

| # | Item | Ours | Stock | How known | What the owner notices | Fix and size |
|---|---|---|---|---|---|---|
| 1 | PLL2 (audio, SAI 12.288 MHz) and PLL3 (USB 48 MHz, SPI1-3, ADC) VCO range | wide VCO with 1.6 MHz (PLL2, M10) and 1.0 MHz (PLL3, M16) in; PLL3's VCO at 192 MHz, the wide range's floor (`main.c:308-317`) | same M and N; its VCO choice not read | code read; rule (d): the wide VCO needs 2-16 MHz in, the medium one takes 1-2 MHz (also `first-boot.md` line 53, whose boot test uses medium) | maybe nothing; at worst audio-clock jitter (a raised noise floor or spurs on receive), USB audio or CAT dropouts, or a PLL that won't lock on a cold unit (a start-up hang) | `PLL2VCOSEL` and `PLL3VCOSEL` to medium (307.2 and 192 MHz both fit 150-420): 2 lines |
| 2 | Flash wait states | `FLASH_LATENCY_2` at 200 MHz bus, VOS1 (`main.c:292`); nothing raises it later | 3 (`board-chips.md`); our own boot test also uses 3 | code read; rule (d): 2 wait states reach only 185 MHz at VOS1 | rare and temperature-dependent: a wrong fetch from flash, a hard fault or odd behaviour; the I-cache hides most fetches, so 2 buys almost no speed | `FLASH_LATENCY_3`: 1 line |
| 3 | SPI1-3 kernel clock | 96 MHz (PLL3 P2, `main.c:313`, SPI123SEL PLL3 `:322`), while `firmware/spidma/spibus.h` assumes 64: the BK4819 runs at 96/8 = 12 MHz, not 8 | 64 MHz (P3): BK4819 at 8 MHz | code read | V/UHF register writes may fail or corrupt at 1.5 times the stock's rate (the BK4819's limit is not known: guess); also panel writes at 48 MHz and panel reads at 12 MHz, over the ST7789V's 150 ns read cycle (`panel-speed`'s: they should know their 32 and 8 MHz are really 48 and 12) | PLL3 P3, 1 line; it moves only SPI1-3, not USB (Q) or the ADCs (R). Agree it with `panel-speed` first |
| 4 | Audio interrupt load and headroom, each mode with NR, NB, notch, EQ, compressor on | not measured; UHSDR's profiler runs (`eventProfile`, event 0 timed in `uhsdr_hw_i2s.c:84-129`); budget 266,667 core cycles per 32-sample block at 1500 blocks/s | not measured | open: needs SWD read A | if headroom runs out: clicks, dropouts or a slow screen in heavy modes; nothing says it does | read A first; if over about 60 %, move the audio buffers and the interrupt's code to DTCM and ITCM (medium) |
| 5 | Soft I2C (expanders, codec, EEPROM) | 5 us half bit on the DWT counter, about 100 kHz (`expander-bus.md`) | 4 units of its delay, most likely 4 us: under 125 kHz | code read; the stock's unit is a guess | nothing visible: a 4-byte expander write takes about 0.36 ms against 0.3 | 4 us only after a scope shows SCL rises in time (open question in `expander-bus.md`): 1 line |
| 6 | CAT reply time | USB bytes queued in the USB interrupt (`Pmr171Cat_UsbReceive`), parsed and answered once per main-loop pass (`ui_driver.c:7752`): the reply waits behind blocking panel draws and the 45 ms filter-relay waits | UHSDR's same split (guess: its parse site not read) | code read | slow replies in logging programs while the screen redraws or a filter changes | measure B; then a CAT pass between draw chunks (small) |

## SWD reads to run (no halt, no write; `tools/swd/run.py`)

A. Ours, row `symbol` on `eventProfile` (12 events of 24 bytes: count, start, stop, pad, 64-bit duration; event 0 the audio interrupt), twice about 10 s apart, in USB, LSB, AM, FM and CW, then again with NR, NB, notch, EQ and compressor on (the owner sets them by hand). Count delta over time should be 1500/s; duration delta over count delta is cycles per block; divided by 266,667 is the load.
B. Ours and the stock, from the PC (not SWD): 100 FT-817 frequency reads over the CDC port, reply time min, median and max, idle and while tuning across a filter edge.
C. Ours and the stock, row `heartbeat` with many `DWT_PCSR` samples: the share of PCs in the audio interrupt's tree (ours from the ELF; the stock's from `stock-ana.sh reach` on its DMA2 stream 2 handler) gives the stock's load beside ours.
D. Ours and the stock, a new read-only row of `mdw` (`core-state` needs a reset): RCC PLLCFGR 0x5802442C (VCO choice and input range per PLL), PLL2DIVR 0x58024438, PLL3DIVR 0x58024440, D2CCIP1R 0x58024450, FLASH_ACR 0x52002000 (latency), SPI2 CFG1 0x40003808 (divider) right after a BK4819 write. They settle items 1-3.

## As good as the stock or better (checked)

- Core and buses: SYSCLK 400, HCLK 200, APB 100 MHz, the same as the stock; I- and D-cache on (`main.c:123-127`).
- Memory: stack at the top of AXI SRAM, as the stock's (its first vector word, read from the backup, points there too); neither uses DTCM; audio DMA buffers in SRAM1 at 0x30000000 as the stock's; all code in bank 1; bank 2 holds only read-only tables, uncached, read from the main loop only (layout check 5).
- Audio: 48 kHz, 32-sample blocks, two halves each way, the same as the stock: about 1.3 ms of buffering each way before filter delay, for receive audio and for mic to RF.
- Filter relays: 4 coils at 10 ms each, about 45 ms per low-pass change on the main loop, the same as the stock (`rx-switch.md`); ours never drives a coil while its number changes.
- Receive LO: a few SPI4 words per tune step with about 22 us of waits each, under 0.2 ms, the same waits as the stock's.
- TX/RX turnaround: UHSDR's sequence (2 silent blocks, a 10 ms codec wait with the mic, at least 40 ms mute on unkey in some modes), which the stock is built from (guess: not traced in the stock). Our key-up check adds no wait.
- Not compared, out of budget: AGC attack and decay, receive level for the same signal, S-meter scale and update rate, USB throughput.

## Checks

`make -s -C firmware check` on 270d1fd3 (this report's first commit, no code changed): rc 0, "cores compile clean", no error or FAIL lines.

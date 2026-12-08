# uhf-birdies: where the 2 MHz comb on 2 m and 70 cm could come from (8 Dec 2026)

Static reading only (main 766a368f, fork fbcfbe0b), no radio. The scan is in `uhf-scan-2026-12-08.md`. Its lines sit on exact multiples of 2.000 MHz up to 434 MHz (harmonic 217), inside the 250 kHz step, so the source holds 2 MHz to about 0.06 %. Free-running regulators drift by percent, so the source is likely derived from a crystal (an estimate: the true peaks aren't measured).

| Clock (firmware sets it unless marked) | Frequency | Fits 2 MHz? |
|---|---|---|
| HSE oscillator (hardware) | 16 MHz | only by mixing: its gcd with 22 or 26 MHz is 2 MHz |
| MCU PLL1 input HSE / M8; SYSCLK, HCLK, APB | **2 MHz**; 400, 200, 100 MHz | **yes**: the core clocks carry its reference spurs |
| MCU PLL2 input / VCO / SAI MCLK, SCK, FS | 1.6 / 307.2 / 12.288, 3.072 MHz, 48 kHz | no |
| MCU PLL3 input / VCO / SPI1-3, USB and SPI4, ADC | 1 / 192 / 64, 48, 96 MHz | weak: a 1 MHz input would put lines on odd MHz too, and the scan saw none |
| SPI2 panel (64 / 8); SPI4 LO words | 8 MHz SCK, 1 MHz bytes, in bursts; 3 MHz, only while tuning | weak; no |
| SPI3 (64 / 32), SPI6, FMC, I2C1/2/4 | 2 MHz SCK; other rates | started, but nothing on the PMR-171 uses them, so idle |
| Soft I2C, TIM3/4/5/8 (encoder inputs), SysTick, USB FS | kHz bursts, no outputs, 1 kHz, 48 MHz | no |
| Si5351 PLL B (26 MHz x 32), CLK0 = 832 / 32 | 832, 26 MHz, integer | CLK0 with CLK1: gcd(26, 22) = **2 MHz** |
| Si5351 CLK1 = 832 / (37 + 9/11), drive code 3 (the strongest) | 22 MHz, **fractional** | **yes**: the 37/38 divide pattern repeats every 11 cycles = 2.000 MHz, a strong jitter that fills every 2 MHz at high harmonics |
| SPI4 LO, 88 MHz comparison, VCO 4x (70 cm) or 16x (2 m) | 1720-1800, 2304-2368 MHz | no (integer boundaries at 88 MHz multiples) |
| BK4819 26, LO 22, DMR 49.95 MHz crystals; DC-DC converters (hardware) | as marked; regulators not known | mixing only; regulators unlikely (precision) |

Suspects, ranked: 1. Si5351 CLK1's fractional divider, or the CLK0/CLK1 pair (medium, about 50 %). 2. MCU PLL1's 2 MHz input (low, about 20 %). 3. Crystals mixing elsewhere, or a regulator (low).

Test builds, in the main checkout's `build/flash/`. Test-only, never merged; receive scan only, no key-up. Both built clean (`firmware-pmr171`, 0 errors). Each was checked against the scan's lines and the floor beside them:
- T1 `uhf-clk1plla-fbcfbe0b.elf` (main `uhf-birdies-clk1plla` 03cf33da): CLK1 stays exactly 22 MHz, now from PLL A at 792 MHz (26 x (30 + 6/13)) through an integer /36. CLK0 stays on PLL B; both PLLs are reset. The plan was host-checked (PLL A P1 0x0D3B, P2 1, P3 13; MS1 36; CLK1 control 0x4F). The fork never runs the TX plan, so PLL A is free. Divider jitter as the source: 432, 434 and 146 MHz drop toward the floor (a small leftover from PLL A's loop-filtered fractional feedback). The CLK0/CLK1 pair as the source: no change. Receive must work as before.
- T2 `uhf-mcupll-c215c250.elf` (fork `uhf-birdies-mcupll` c215c250, main 158c5c49): MCU PLL inputs at 4, 3.2 and 4 MHz (PLL1 M4 N200, PLL2 M5 N96, PLL3 M4 N48), every output unchanged. PLL1 as the source: 146 and 434 vanish (not multiples of 4), 144, 148 and 432 may stay. Also check audio, USB CAT and the panel.
- Neither changes: the source is hardware or crystal mixing. Compare with the stock firmware, then try CLK1 at drive code 0.
- Next: the coordinator flashes T1, then T2. Scan 143-149 and 430-440 MHz at 250 kHz, plus 433 and 145 MHz to confirm there are no odd-MHz lines.

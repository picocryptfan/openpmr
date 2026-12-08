# uhf-birdies: where the 2 MHz comb on 2 m and 70 cm could come from (8 Dec 2026)

Static reading only: main 766a368f, fork fbcfbe0b. No radio, no openocd. The scan: `uhf-scan-2026-12-08.md`.

Clue from the scan: lines sit on exact multiples of 2.000 MHz up to 434 MHz (harmonic 217) inside the 250 kHz step, so the source holds 2 MHz to about 0.06 %. Free-running switching regulators drift by percent, so the source is most likely derived from a crystal. That's an estimate: the lines are wide, and the true peaks aren't measured.

| Clock (firmware sets it unless marked) | Frequency | Fits 2 MHz? |
|---|---|---|
| HSE, an external oscillator (hardware) | 16 MHz | only by mixing: gcd with 22 or 26 MHz is 2 MHz |
| MCU PLL1 input, HSE / M8 | **2 MHz** (phase detector) | **yes**: SYSCLK 400, HCLK 200, APB 100 MHz carry its reference spurs |
| MCU PLL2 input / VCO / P | 1.6 / 307.2 / 12.288 MHz (SAI MCLK; SCK 3.072 MHz, FS 48 kHz) | no |
| MCU PLL3 input / VCO / P, Q, R | 1 / 192 / 64, 48, 96 MHz (SPI1-3, USB and SPI4, ADC) | weak: a 1 MHz input would also put lines on odd MHz, and the scan saw none |
| SPI2, the panel, 64 MHz / 8 | 8 MHz SCK, 1 MHz bytes, 0.5 MHz pixels, only in bursts | weak (1 MHz framing) |
| SPI3, 64 MHz / 32 | 2 MHz SCK | started, but nothing found that uses it, so idle |
| SPI4, the LO words | 3 MHz, only while tuning | no |
| SPI6, FMC, I2C1/2/4 | started, no PMR-171 user found | idle |
| Soft I2C (PH7/PH8), TIM3/4/5/8 (encoder inputs), SysTick | kHz, in bursts / no outputs / 1 kHz | no |
| USB FS | 48 MHz, 12 Mbit/s, 1 kHz frames | no |
| Si5351 PLL B (26 MHz crystal x 32) | 832 MHz, integer | no |
| Si5351 CLK0 = 832 / 32 | 26 MHz, integer | with CLK1: gcd(26, 22) = **2 MHz** |
| Si5351 CLK1 = 832 / (37 + 9/11), drive code 3 (the strongest) | 22 MHz, **fractional** | **yes**: the divider's 37/38 pattern repeats every 11 cycles = 2.000 MHz, a strong deterministic jitter whose 20th harmonic (440 MHz) fills every 2 MHz |
| SPI4 LO, 88 MHz comparison (4 x 22?), VCO 4x (70 cm), 16x (2 m) | 1720-1800, 2304-2368 MHz | no (integer boundaries at 88 MHz multiples) |
| BK4819 26 MHz, LO 22 MHz, DMR 49.95 MHz crystals; DC-DC converters (hardware) | as marked; regulators not known | mixing only; regulators unlikely (precision) |

Suspects, ranked: 1. Si5351 CLK1's fractional divider, or the CLK0/CLK1 pair (medium, about 50 %). 2. The MCU's PLL1 at a 2 MHz input (low, about 20 %). 3. Crystals mixing elsewhere, or a regulator (low).

Test builds, `build/flash/` in the main checkout. Both are test-only and never merged; receive scan only, no key-up. Both built clean (`firmware-pmr171`, 0 errors). Each was checked against the scan's lines and the floor beside them:
- T1 `uhf-clk1plla-fbcfbe0b.elf` (main `uhf-birdies-clk1plla` 03cf33da, fork fbcfbe0b): CLK1 still exactly 22 MHz, but from PLL A at 792 MHz (26 x (30 + 6/13)) through an integer /36 divider. CLK0 stays 26 MHz on PLL B; both PLLs are reset. The plan was host-checked: PLL A P1 0x0D3B, P2 1, P3 13; MS1 a = 36; CLK1 control 0x4F. The fork never runs the TX plan, so PLL A is free in receive. If CLK1's divider jitter is the source: 432, 434 and 146 MHz drop well toward the floor. A small leftover could come from PLL A's own fractional feedback, which also repeats at 2 MHz but is filtered by its loop. If the CLK0/CLK1 pair is the source: no change. Also check that receive still works the same on a known signal (the LO reference is unchanged).
- T2 `uhf-mcupll-c215c250.elf` (fork `uhf-birdies-mcupll` c215c250, main 158c5c49): the MCU PLL inputs go to 4, 3.2 and 4 MHz (PLL1 M4 N200, PLL2 M5 N96, PLL3 M4 N48), with every output as before (400/200/100, 12.288, 64/48/96 MHz). If PLL1's 2 MHz input is the source: 146 and 434 MHz (not multiples of 4) vanish, while 144, 148 and 432 may stay. Also check: audio, USB CAT and the panel work as before.
- Neither changes: the source is in hardware or in crystal mixing. Compare with the stock firmware on the same frequencies, then try CLK1 at drive code 0.

Next: the coordinator flashes T1, then T2, and scans 143-149 and 430-440 MHz at 250 kHz, plus 1 MHz points (433, 145) to confirm there are no odd-MHz lines.

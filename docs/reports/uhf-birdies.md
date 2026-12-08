# uhf-birdies: where the 2 MHz comb on 2 m and 70 cm could come from (8 Dec 2026)

Static reading (main 766a368f, fork fbcfbe0b) and test builds the coordinator ran; no radio here. The scan is in `uhf-scan-2026-12-08.md`. Its lines sit on multiples of 2.000 MHz to within the 250 kHz step up to 434 MHz (harmonic 217), so the source likely comes from a crystal, not a free-running regulator (an estimate).

| Clock (firmware sets it unless marked) | Frequency | Fits 2 MHz? |
|---|---|---|
| HSE oscillator (hardware); MCU PLL1 input, HSE / M8 | 16 MHz; **2 MHz** | gcd with 22 or 26 is 2; PLL1 ruled out by T2 |
| MCU PLL2, PLL3 (SAI 12.288 MHz; SPI1-3 64, USB 48, ADC 96 MHz) | inputs 1.6 and 1 MHz | no; 1 MHz would also give odd-MHz lines |
| SPI2 panel and BK4819 (8 MHz, 1 MHz bytes, bursts); SPI4 LO words (3 MHz, tuning only) | | weak; no |
| SPI3 (2 MHz SCK), SPI6, FMC, I2C1/2/4; soft I2C, encoder timers, SysTick, USB FS | | idle on the PMR-171, or no fit |
| Si5351 PLL B 832 MHz; CLK0 832 / 32; CLK1 832 / (37 + 9/11), drive 3 | 26 MHz, 22 MHz fractional | CLK1's divider pattern repeats at 2.000 MHz (ruled out by T1); CLK0 with CLK1 or HSE: gcd 2 MHz |
| SPI4 LO (fork `firmware/spipll`): 88 MHz comparison, fractional (DEN 2200 on 70 cm, 550 on 2 m, FRAC2 0 on 10 kHz steps), VCO = 4x LO (330-960 MHz), 16x (108-250 MHz) | VCO 1720-1800, 2304-2368 MHz | Integer boundaries (VCO = n x 88) fall at LO multiples of 22 MHz on 70 cm (418, 440) and 5.5 MHz on 2 m (143, 148.5), not on the comb, and 440 is no stronger than 438. Even-MHz LOs do give the fraction j/11 on both bands (odd MHz j/22), a short modulator cycle: possible but weak, and it can't be tested without knowing the part (88 MHz and the ratios come from the stock) |
| BK4819 (hardware crystal, likely 26 MHz) | VCO and PLL on, frequency never written | **yes, possibly**: the receive-on (0x30 0xBFF1) after every tune starts its VCO, PLL, receive and DSP, but 0x38/0x39 hold only what reset leaves, so the synthesizer runs at an unknown, maybe unlocked, frequency |
| LO 22 MHz, DMR 49.95 MHz crystals; the DMR module's oscillator; DC-DC converters (hardware) | | mixing only; regulators unlikely |

Round 1 on the radio (coordinator, 00:25-00:37 UTC; receive only, USB, sm dBm over SWD, diag clean). MHz: test.7 / T1 / T2 in dBm. 144: -78 / -75 / -78. 146: -84 / -80 / -82. 148: -80 / -82 / -83. 432: -96 / -95 / -94. 434: -99 / -98 / -98. 436: -101 / -101 / -99. 438: -101 / -99 / -103. Between the lines: -110 to -114 (70 cm), -98 to -101 (2 m). Neither moved the comb, so CLK1's fractional divider (T1 `uhf-clk1plla-fbcfbe0b.elf`, CLK1 from PLL A /36) and PLL1's 2 MHz input (T2 `uhf-mcupll-c215c250.elf`, MCU PLL inputs 4, 3.2, 4 MHz) are ruled out.

Suspects now: 1. The BK4819, running with a frequency never set (medium, about 40 %). 2. Si5351 CLK0 at 26 MHz, or its mixing with 22 or 16 MHz (low-medium, about 25 %). 3. The LO's j/11 fraction (low, about 15 %; no test). 4. Hardware: compare with the stock.

Round 2 test builds in `build/flash/`, both built clean (`firmware-pmr171`, 0 errors). Test-only, never merged; receive only, no key-up:
- T3 `uhf-bkoff-5f4e4c03.elf` (fork `uhf-birdies-bkoff` 5f4e4c03, main 5a129b1c): after each tune's BK4819 writes, register 0x30 goes to 0 (VCO, PLL, receive and DSP off). This is a non-TX write the start-up already sends. If the BK4819 is the source, the lines at 432, 434 and 146 fall to the floor between them. Check a known signal on 2 m and 70 cm: whether SSB receive there needs the BK4819 isn't known. If the floor falls too, the test can't tell.
- T4 `uhf-clk0-fbcfbe0b.elf` (main `uhf-birdies-clk0` c52dd60d): CLK0 is 832 / 34 = 24.47 MHz (integer, host-checked MS0 P1 0x0F00) instead of 26 MHz; CLK1 unchanged. If CLK0 is in the source (directly, as the BK4819's reference, or by mixing), the lines leave 432, 434 and 146. A CLK0/13 source would sit every 1.882 MHz, near 431.1, 433.0, 434.8, 144.9 and 146.8. Receive must still work, since the LO doesn't use CLK0 by the arithmetic.
- Next: flash T3, then T4. Scan 143-149 and 430-440 MHz at 250 kHz, plus 433.0, 431.1 and 144.9. If neither changes anything, run the stock on the same frequencies.

# synth: report

Job `synth`, brief `docs/briefs/synth.md`, 28 Nov 2026. Static reading of the stock image only: no device, no `openocd`.

## Result

- The Si5351 is on the expander bus (soft I2C, PH7 SCL, PH8 SDA) at 7-bit 0x60. The brief's "the soft bus carries no 0xC0" is wrong: the address goes in through the stock's I2C wrapper, not as a constant at a soft-bus call.
- On this board the Si5351 is not the HF receive LO. Receive tunes the SPI4 PLL on every range. The Si5351 gives two fixed clocks, plus a 4x clock at the TX IF when transmitting.
- The 0x22 device is an RDA5807-class broadcast FM receiver (two anchors).
- The fork's UHSDR Si5351 driver now uses the real bus and the 26 MHz crystal, and drives CLK2 only.
- The new host test fails on 7 of 10 HF frequencies by 1.0 to 2.1 Hz. UHSDR's arithmetic causes it (below). I left the test as the brief set it.

## Commits

- Fork `synth`: `8c9d73f9` driver on the soft bus, 26 MHz, CLK2 only (`osc_si5351a.c`, `pmr171_expander_glue.c/.h`).
- Here `synth`: `faa144e` host test `firmware/test/test_si5351.c` with stubs; `a681ca0` hardware reference (docs only); this report (docs only).

## Si5351: bus and crystal

- Write helper `0x08044e4c` → `0x08044da0`: wrapper `0x0806d974` with the handle `0x24002058`, 8-bit address 0xC0, an 8-bit register, 1 byte. The wrapper uses the HAL (I2C3) only when the handle's Instance is I2C3, which no code sets (eeprom-guard). Otherwise it calls the soft-bus write `0x0805dd9c`, the one the expanders use: START `0x0805da34` and byte send `0x0805dc70` on GPIOH masks 0x80/0x100. Two anchors.
- Crystal: 26 000 000 in a RAM copy (`0x24016f34+0x3c`), filled in when zero. Two anchors (the value, and the 32 x crystal PLL).
- Outputs, from start-up (`0x08044ba0`): CLK1 22 MHz and CLK0 26 MHz, both drive 2.
  - Receive state: register 3 0xFC (CLK0 and CLK1 on), and CLK1 set to 22 MHz again with drive 3.
  - Transmit state: 0xFA (CLK0 and CLK2 on), CLK2 = 4 x (TX IF setting + mode offset), drive 3.
- What each output feeds, all guesses: CLK2 drives a 4x quadrature divider at the IF, and CLK1 is the SPI4 PLL's reference (the PLL's arithmetic uses 88 MHz, 4 x 22). CLK0 may be the BK4819's 26 MHz reference.
- Arithmetic: up to 100 MHz, PLL B is integer 32 x 26 = 832 MHz and the multisynth is fractional, the exact ratio reduced by gcd. 100-150 MHz uses integer /6 and above that /4. For R dividers and the /3 and /5 rule, see the hardware reference.

## Per-range plan (`0x08046fd4`, one anchor)

- Third argument = TX state. RX, all ranges: Si5351 receive state, then the SPI4 PLL tuned to the dial frequency (plus an offset for one mode and RIT), then the BK4819 receive-on writes with no frequency. Whether the SPI4 table adds an IF is not traced.
- TX other than FM, or FM up to 17 MHz: Si5351 transmit state, BK4819 audio muted (0x50 0xBB20) and tuned to dial + TX IF.
- FM above 17 MHz: the BK4819 is tuned to the dial frequency, audio on (0x50 0x3B20).
- TX IF: a menu setting from 45 to 200 MHz (settings `+0x4c`), default not traced. The flag `0x24016f8c` skips the Si5351 steps; its source is not traced.
- BK4819 0x38/0x39: value x (1 + cal/10^7), /10 Hz, low 16 bits to 0x38 and the rest to 0x39. Two anchors. Its ranges: TX on every range (above); FM RX not traced.

## 0x22 device

- Write `0x0805ef60` and read `0x0805ef8a`: an 8-bit register and 16-bit values, MSB first, on the soft bus. Writes:
  - register 2: 0x0002 (reset), then 0xC001 (on); 0 (off); bit 9 set or cleared (seek direction).
  - register 3: the channel, with the tune bit 4 and the band and spacing taken from the cache.
- Band bases 8700/7600/7600/5000 (10 kHz) and spacings 100/200/50 kHz decode register 3. The code also reads registers 0x0A and 0x0B. This is the RDA5807 register map: two anchors.
- When it runs: from the FM radio app's functions near `0x0805efba`-`0x0805f170`, never at start-up. Callers are not listed.

## What the fork now drives (`PMR171_BOARD` only; upstream targets unchanged)

- UHSDR's driver writes through `Pmr171Si5351_Write/Ready` in the expander glue. The glue fixes the address to 0x60, and it shares the static `softi2c` handle with the expanders. No new pins: PH7/PH8 were already allowed, and the pin check still finds 20 of 20.
- Crystal 26 MHz. `TEST_QUADRATURE` is off: the stock tunes only CLK2, at 4x, and the OVI40 quadrature pair would take CLK0 and CLK1. `readyForIrqCall` returns false because the soft bus has no lock, so the oscillator changes from the main loop only.
- Default chosen: probing at start-up is an address-only write.
- Not matched yet: the driver still tunes to the dial frequency x4, writes CLK0 and CLK1 off, and leaves their 26/22 MHz unset. Both are harmless while no other chip is driven.

## Finding: UHSDR's arithmetic misses 1 Hz

- `test_si5351` (on `faa144e` with fork `8c9d73f9`): 3/10 pass. At 10.136-29.6 MHz, CLK2 is 1.0-2.1 Hz below 4f.
- Cause: the PLL numerator is a float32 product, truncated, over a fixed 2^20-1 denominator. Below 8 the divider is even, so one count is 24.8/div Hz at CLK2 (4.1 Hz at div 6). Rounding alone still misses 1 Hz above about 18 MHz.
- Fix options for the coordinator:
  - do it the stock's way: an integer PLL with an exact fractional multisynth;
  - use best-rational PLL fractions;
  - or set the bound per output.
- The brief allowed no other oscillator change, so the code is unchanged. The test is honest for an HF LO, but this board's Si5351 serves the TX IF, where the same gap holds.

## Tests (on `faa144e` / `a681ca0`, fork `8c9d73f9`)

- `make -C firmware check test`: cores clean; cat, txpolicy, calib, expander, rfpath all pass; si5351 7 failures (above).
- `tools/build-uhsdr.sh`: `both` 5 and 40 warnings; `firmware-pmr171` 39 warnings, with the layout, EEPROM and pin checks ok (20/20); `-negtest` fails its pin check (PA9, PG4) as it should; `-boot` ok (11/11).
- panelsim 5/5 scenes; pinmap 84/85, pass.
- No dependencies added, no permission changes.

## Docs made out of date

- `docs/reports/expander-bus.md` and `rf-switch.md` still call the 0x22 device and the Si5351's bus unknown. `docs/pin-map.md` is unchanged, because there's no new pin.

## What an SWD read or photo would settle

1. SWD in RX and TX at 7, 145 and 435 MHz: the settings byte `+0x4c` (TX IF), `0x24016f8c`, `0x2400dd04[0,8,0x14]`, and Si5351 registers 3, 16-18 and 26-65 over the bus.
2. Photo: the parts on CLK0, CLK1 and CLK2 (the BK4819 crystal pin, the SPI4 chip's reference pin, a 74AC74 or a pair of flip-flops after CLK2), and the RDA5807 marking.

## Next

- Coordinator: decide the arithmetic fix, or change the test's target to the TX IF.
- Make the Si5351 driver match the stock: CLK0 26 MHz and CLK1 22 MHz kept on, CLK2 at 4 x TX IF in TX.
- The SPI4 PLL table at `0x24000ca4` and its IF, the BK4819 driver, then the RDA5807 FM app (roadmap 41).

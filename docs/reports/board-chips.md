# board-chips: report

Brief: `docs/briefs/board-chips.md`. Branch `board-chips`, from `origin/master` `66999e7`. Static analysis of the stock V3.7.2 app image only; no device, no openocd (corrected 23 Dec 2026: the backup is V3.7.2).

## Result

- `tools/boardchips/boardchips.py`: built on `tools/pinmap` (its disassembly, constant propagation and `__FILE__` lookup, reused by subclassing). It records every call site (r0-r3, and the stack words r0 or r1 points at) and every store to a fixed address, then decodes the `RCC_OscInitTypeDef`, `RCC_ClkInitTypeDef` and `RCC_PeriphCLKInitTypeDef` structs by their shape, the RCC divider registers when the clock setup is inlined, `HSE_VALUE` from the HAL's literal pools, and the SPI, I2C, SAI and ADC handles (Instance and Init fields, the calls that pass them).
- `tools/boardchips/check.py`: on the OVI40 reference ELF, 37 clock fields match `SystemClock_Config` (`main.c`) and `HSE_VALUE` 16 MHz, the WM8731 codec writes (I2C2, 0x34, 6 registers) and the Si570/Si5351a writes (I2C1, 0xAA and 0xC0) are found, and both SPI2 and SPI6 setups decode. Exit 0 only when all match: **PASS**.
- `docs/hardware-reference.md` § Hardware: a chips table, a clocks line, a power line, and the peripheral-map rows for SPI2, SPI3/6, SPI4 and the soft I2C bus. `docs/pin-map.md`: rows PA6, PB10, PB13, PC13, PG3, PH7, PH8 and the TX-side list.

## Commits

- `2edfbb6` boardchips tool and check.
- `9a87ded` hardware reference and pin map (docs only).
- this report (docs only).

## Chips (stock image)

| chip | bus, select | conf. | marking |
|---|---|---|---|
| Beken BK4819 FM/AM transceiver | SPI2, PB13 | two: 24-bit framing (8-bit register, 16-bit value) and its known start-up register values | `BK4819` |
| eight 16-bit I2C GPIO expanders (PCA9555 class) | soft I2C, PH7 clock, PH8 data | two for the type (registers 2/4/6, 16-bit, cached), one for addresses 0x40-0x4E | `PCA9555`, `TCA9555`, `XL9555` |
| 25-series SPI NOR flash | SPI2, PG3 | two: commands 06/03/02/20/35 | `W25Q`, `GD25Q` |
| XPT2046 touch (not fitted) | SPI2, select from a variable | two: X/Y read commands, driver name | `XPT2046` |
| accelerometer (LIS3DH/LSM303 class) | soft I2C, 0x32 | one: control registers 0x20, 0x23 | `LIS3DH`, `LSM303` |
| PLL or synthesizer | SPI4, PB10 | guess: 24-bit words chosen from a frequency table | near the RF section |
| unknown | SPI2, PD6 | guess: one register read | - |
| audio codecs on SAI1/SAI2 | none found | unknown: no hardware I2C, no codec writes | `WM8731`, `PCM`, `ES8388` |

- SPI3 and SPI6: their clocks are enabled by the shared SPI setup function, but no handle, no Init and no transfer uses them: unused, left over from the OVI40 base (one anchor).
- Display: driver names `ST7789V SPI`, `ILI9486`, `RA8875`; the bus is not traced. The earlier guess (SPI4 with PG3 as RS) does not hold: PG3 selects the flash and SPI4 runs at 3 MHz with 24-bit words.
- RF switching: no SPI shift registers found; the expanders are the likely band, filter and PA switches. The I/Q path (SAI2) chip is not identified.

## Clocks (stock beside our OVI40 build)

- HSE 16 MHz, bypass, both. PLL1 M8 N400 P2 Q2 R2, both: SYSCLK 400 MHz, HCLK 200, APB 100. Flash latency 3 (OVI40 2).
- PLL2 M10 N192 P25 Q100 R2, both: SAI1, SAI2/3 at 12.288 MHz.
- PLL3 M16 N192 **P3** (OVI40 P2) Q4 R2: SPI1-3 at 64 MHz (OVI40 96), USB 48 MHz from PLL3Q, ADC 96 MHz from PLL3R. Stock adds SPI4/5 and USART1/6 on PLL3Q, USART2-8 and I2C1-3 on APB1. ETH from the RMII reference clock.
- Two identical peripheral-clock structs are passed in the stock image.

## Power

- PC13: power hold, set by `main`'s 11th call, cleared by the shutdown routine; two expander outputs switch with it.
- Battery: ADC1 input 3 (PA6), the only ADC1 channel, the pin UHSDR uses for supply sense. ADC3: inputs 1, 7 (PF8), 10 (PC0).
- Power button: not traced (the shutdown routine's callers were followed four levels up).

## Defaults chosen, limits

- Struct layouts are those of the STM32H7 HAL in the UHSDR tree; the stock image matches them (same values decode in both).
- Kernel clock fields are printed when stored; the selection mask is not decoded bit by bit. `USB` and `I2C123` do not decode on the reference ELF (stored in a form the propagation does not follow), so the check does not test them.
- The check covers decoding against a known build; the stock results rest on the anchors above.

## Dependencies, permissions, tests

- No dependencies added; no permission changes.
- On `9a87ded` (tool unchanged since `2edfbb6`): `tools/boardchips/check.py` PASS; `tools/pinmap/check.py` 84/85 (98.8 %) pass; `make -C firmware check test` pass.

## Docs now out of date

- `docs/reports/pin-map.md` § Next (display from SPI4 with PG3 RS): superseded by the display line above.

## What a board photo or SWD read would settle

1. Photo: the markings of the chips on SPI4 (PB10), SPI2 (PD6), the SAI1/SAI2 codecs and the expanders (count and part), and the display connector.
2. SWD read, RX and TX: GPIO ODR of PC13, PB10, PB13, PG3, PD6; SPI4 CFG1/CFG2 at run time; the eight expanders' cached outputs (RAM objects at `0x24000b20`, 4 bytes each) per band and in TX.

## Next

- Trace the expander output bits to band, filter, attenuator and PA functions (the cached-output objects at `0x24000b20`), the TX/RX path first.
- Identify the SPI4 device from its register values and the frequency table.
- Trace the display bus and the power-button path.

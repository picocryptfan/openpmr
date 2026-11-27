# PMR-171 hardware and firmware reference

Facts needed to build open firmware for this radio. No methodology notes, no history.

## Hardware

- **MCU:** STM32H743IIT6 (Cortex-M7, LQFP176 package), confirmed from the chip's own top
  marking.
- **Board:** silkscreen "PMR-171 V4.2 GUOHE". Stock firmware reports `HW: V4.0` on its
  ABOUT screen.
- **SWD debug header:** `P6`, 5 pins next to the MCU. Pin 5 = `GND`, pin 3 = `SWDIO`
  (internal pull-up), pin 4 = `SWCLK` (internal pull-down), pins 1/2 = `3V3`/`NRST` in
  either order. `3V3` is sense-only — do not power the board from a debug probe; it runs
  on its own battery.
- **Flash map:** bootloader `0x08000000`–`0x0801FFFF` (128 KB); app from `0x08020000`;
  config/calibration region starting around `0x081C0000`.
- **Confirmed NOT fitted on this unit:** touchscreen (an `XPT2046` driver exists in the
  stock firmware's code but the physical controller isn't populated on this board);
  cellular modem (a Quectel AT-command driver exists in code, not fitted here).
- **Unconfirmed on this unit:** GPS/GNSS, compass/IMU (`MPU-9250`). Driver code for both
  exists in the stock firmware; physical population on this specific unit not verified.
- **DMR voice:** no dedicated vocoder chip identified on the main board. Reportedly
  available as a separate add-on module (purchased alongside the radio); which UART it
  uses is not yet identified.
- **Display** (stock, board-io): an ST7789V panel on SPI2, 320x240 landscape, RGB565.
  The stock image keeps UHSDR's display table (seven entries, parallel ones included) but
  starts only the `ST7789V SPI` entry; it does not probe the others. Device code 0x7789 is
  returned without reading the panel. Pins: SCK PI1, MISO PI2, MOSI PI3 (SPI2, AF5), select
  PD7 (active low, as OVI40 `LCD_CSA`), data/command PI8 (high for data), backlight PD2.
  Reset is expander 0 output bit 5 (high, wait 1 ms, low, wait 10 ms,
  high, wait 300 ms), not PD3: PD3 is set up as an output but never written. Before each transfer the
  driver raises the selects of the other SPI2 devices (PB13 BK4819, PG3 flash, PD6). Clock:
  SPI2 runs at 64 MHz / 4 = 16 MHz, 8-bit, mode 0; the display's own prescaler setting is
  /8 (8 MHz), written to SPI2 only after a touch transfer (the touch select is PG7; touch is
  not fitted). Each command is sent as 0x00 then the command byte with data/command low;
  each data byte is one transfer with data/command high. Confidence: two anchors (the table
  entry's select port and pin, the data/command store in its prepare function, the SPI2
  handle reached from its register write).
- **Panel start-up** (stock routine at `0x0803d0de`, run in place of the register table when
  the ID is 0x7789): reset; 0x11 sleep out, wait 120 ms; 0x36 MADCTL 0x60 (row/column
  exchange and column order: landscape); 0x3A COLMOD 0x05 (16-bit RGB565); 0xB2 porch
  08 08 00 22 22; 0xB7 gate control 0x70; 0xBB VCOM 0x3E; 0xC0 LCM control 0x2C; 0xC2 VDV/VRH
  enable 0x01; 0xC3 VRH 0x0D; 0xC4 VDV 0x20; 0xC6 frame rate 0x0F (60 Hz); 0xD0 power control
  A4 A1; 0xE0 positive gamma F0 03 05 08 08 05 1F 44 2F 14 0B 0A 06 0D; 0xE1 negative gamma
  F0 03 06 05 04 12 1F 53 2F 27 0A 0A 05; 0x21 inversion on; 0x2A columns 0-239; 0x2B rows
  0-319; 0x29 display on; 0x2C memory write; then the whole 320x240 window filled black.
  Confidence: two anchors (the command/data call sequence, and the ST7789V command set it
  matches). The ST7789V entry also points at a 59-pair register table (`0x080df048`: 0x11,
  120 ms, 0x36 0, 0x3A 5, then ILI932x-style 16-bit registers); the start-up path skips it.
- **Keys** (stock): six direct inputs with pull-up, in a (port, pin, index) table at
  `0x080eb1cc` (index 0-5: PD13, PH6, PB4, PB3, PE5, PE4); no code loads its flash address,
  so it is likely copied to RAM. PC8, PB2 and PG9 are read in one polling function
  (`0x0806dcfc`) beside two tick counters: key or power-button candidates. Expander inputs:
  expander 0 bits 6 and 7 and expander 3 bits 0 and 1 are set as inputs; the rest of the
  eight expanders are outputs. No key matrix is confirmed; PC9-PC12 and PH9 are switched
  between input and output by direct register writes (`0x0808f2a0`), purpose not traced.
  Which manual key sits on which input is not found: none of BAND, SPLIT, AF, RF, R/X, MODE,
  TUNE, A/B, BW, NR, DSP, PA, `.`, the D-pad, MENU or 0-9 is tied to a pin yet. Long-press
  timing is not found (the manual gives about 0.5 s short, 2 s long, 3 s for power).
- **Interrupt inputs** (stock): EXTI lines 2 (PC2), 4 (PD4, both edges), 5 (PB5, rising),
  8 (PB8), 9 (PI9), 10 (PA10/PG10) and 12 (PG12). Lines 2, 8 and 10 are the PTT and paddle
  candidates (board-chips); PD4's handler checks PD4 and a flag and calls code that also
  sets up PD5; PB5's handler writes two state words (purpose not traced).
- **Encoder** (stock): not counted by a timer: no timer encoder setup and no timer pins.
  Guess: PB5 (EXTI rising) with PB4 (in the key table), the pins of OVI40's `ENC_ONE`; its
  push switch is not found.
- **Networking:** onboard Ethernet PHY + LwIP stack. Stock protocol: outbound TCP 8081
  (CAT control) and UDP 8000 (audio/IQ streaming).
- **USB:** USB-C is data-only (CDC-ACM serial + USB Audio composite) — does not power the
  radio. USB-A is host mode, for a firmware-update stick (FAT32, drop a new image on it,
  boots into the update) and other peripherals (keyboard, encoder wheel).
- **Power:** battery only. A separate 5.5×2.5 mm DC barrel jack (16.8 V, 3 A, original
  charger only) recharges the battery — neither it nor USB powers the radio directly
  without a battery fitted.
- **Chips** (from the stock image, tool `tools/boardchips/`; report `docs/reports/board-chips.md`):

  | chip | bus | evidence | conf. | marking to look for |
  |---|---|---|---|---|
  | Beken BK4819 FM/AM transceiver | SPI2, select PB13 | 24-bit writes (8-bit register, 16-bit value): soft reset 0x8000 to register 0, then the known BK4819 start-up values (register 0x37 0x1D0F, AGC table 0x10-0x14, 0x30 0xC1FE/0xBFF1), frequency in 0x38/0x39 | two | `BK4819` |
  | 16-bit I2C GPIO expanders, eight (PCA9555 or TCA9555 class) | soft I2C on PH7/PH8 | 16-bit writes to registers 2, 4 and 6 (output, polarity, direction) with a cached copy; eight objects whose start-up data holds addresses 0x40-0x4E; drive the power-on path and most likely band, filter and PA switching | two (type), one (addresses) | `PCA9555`, `TCA9555`, `TCA6416`, `XL9555` |
  | 25-series SPI NOR flash | SPI2, select PG3 | commands 06, 03, 02, 20 (4 KB erase), 35 (status 2) | two | `W25Q`, `GD25Q` |
  | XPT2046 touch controller (not fitted on this unit) | SPI2, select from a variable | 7-byte read 91 00 D1 00 90 00 00; SPI2 slowed to / 32 for it; driver name in the image | two | `XPT2046` |
  | 3-axis accelerometer (LIS3DH or LSM303 class) | soft I2C, address 0x32 | register 0x20 set to 0x37, 0x23 to 0 | one | `LIS3DH`, `LSM303` |
  | unknown, most likely a PLL or synthesizer | SPI4, select PB10 | 24-bit words, low bits look like a register address, 10 ms after each; its caller picks values from a frequency table | guess | any `ADF`, `LMX`, `MAX2`, `Si4` part near the RF section |
  | unknown device | SPI2, select PD6 | one 1-byte register read (0x12, sent with bit 7 clear) | guess | - |
  | audio codecs on SAI1 and SAI2 | SAI only | no control bus found: no hardware I2C, no codec writes | unknown | `WM8731`, `PCM`, `ES8388`, `CS4` |
- **Clocks** (stock, `tools/boardchips/boardchips.py`): HSE 16 MHz, bypass (an external oscillator,
  not a crystal), the same `HSE_VALUE` as OVI40. PLL1 M8 N400 P2 Q2 R2: SYSCLK 400 MHz, HCLK
  200 MHz, all APB buses 100 MHz, flash latency 3 (OVI40 2). PLL2 M10 N192 P25 Q100 R2: P 12.288
  MHz for SAI1 and SAI2/3 (256 x 48 kHz). PLL3 M16 N192 P3 Q4 R2: P 64 MHz for SPI1-3 (OVI40 P2,
  96 MHz), Q 48 MHz for USB, SPI4/5 and USART1/6, R 96 MHz for the ADCs. I2C1-3 APB1, I2C4 HSI.
  ETH runs from the RMII reference clock (pin PA1), no kernel clock mux. Everything else matches
  our OVI40 build.
- **Power** (stock): PC13 is the power hold, set high early in `main` and cleared by the
  shutdown routine, with two expander outputs switched beside it. Battery voltage is ADC1
  input 3 on PA6, as UHSDR's supply sense. ADC3 reads inputs 1, 7 (PF8) and 10 (PC0). The power
  button's path to PC13 is not traced; guess: PC8 (OVI40 `POWER_DOWN`, here an input) in
  the polling function above. The manual's hold time is 3 s.
- **Peripheral map** (STM32H743 IRQ/peripheral assignments, from the stock firmware):

  | peripheral | use |
  |---|---|
  | SAI1 | voice codec (mic/speaker) |
  | SAI2 (+SAI3) | SDR I/Q stream to/from the RF front end |
  | SPI2 | shared bus, 8-bit, mode 0, kernel clock / 4: BK4819 (select PB13), SPI NOR flash (PG3), XPT2046 touch, one more device (PD6); chips table below |
  | SPI3, SPI6 | clocks enabled by the shared SPI setup, but no handle, no transfers: unused |
  | SPI4 | 8-bit, one data line, kernel clock / 16 (3 MHz): a device written in 24-bit words, select PB10 |
  | soft I2C | bit-banged on PH7/PH8: eight 16-bit GPIO expanders and an accelerometer |
  | ADC1/2/3 | forward/reflected power (SWR), PA temperature, battery voltage, S-meter |
  | DMA2D | TFT framebuffer (real framebuffer, not a character LCD) |
  | ETH | wired Ethernet |
  | OTG_HS / OTG_FS | USB-C device / USB-A host, as above |
  | USART1/2/3, UART4/7 | CAT/console, Bluetooth AT-command module, GPS/GNSS (if
    fitted), DMR module (if fitted) — exact assignment per-unit, not yet pinned down |

## Firmware base

Fork of [UHSDR](https://github.com/df8oe/UHSDR) ("Universal Ham SDR"), upstream version
2.12.2, GPLv3. STM32H7/OVI40 board target. Most of the running firmware — HAL, CMSIS-DSP,
FreeRTOS, the core SDR/DSP path, the CAT driver skeleton — is stock UHSDR; only a modest
set of additions are vendor-specific (see "What's vendor-specific" below).

## CAT protocol — already reconstructed, `firmware/cat/`

- Frame: `A5 A5 A5 A5 | LEN | CMD | DATA... | CRC_hi CRC_lo`. `LEN = len(DATA) + 3`. CRC
  input is `LEN + CMD + DATA`.
- CRC: CRC-16/CCITT-FALSE (poly `0x1021`, init `0xFFFF`, no reflect, no xorout).
- Transports: USB-C (CDC-ACM serial), RS-232 (ACC connector), Bluetooth SPP (same byte
  stream), BLE (separate UUID-based framing, same protocol), network (TCP 8081, same
  frames).
- Full command dispatch table and builder logic: `firmware/cat/cat_dispatch.{c,h}`.

## Channel memory — already reconstructed, `firmware/channel/`

1000 channels, 116-byte records each. Wire codecs and flash-backing hook in
`firmware/channel/channel_manager.{c,h}`.

## Config-storage mechanism

A generic key-value store, not a flat memory-mapped array. Each setting has a 24-byte
descriptor: `{type: u32, id: u32, ptr: u32 (a RAM address), default: u32, min: u32,
max: u32}`, in one array table. A generic apply-loop walks the whole table (at boot and
on save) to populate/persist RAM from/to flash; there is no per-setting dedicated code.
Reading or writing a setting means finding its descriptor by `id` and following `ptr`.

## TX-lock mechanism — the restriction to not carry forward

One bit (bit 2) of a byte in the firmware's global radio-state struct gates transmission.
It's recomputed on every frequency change from three config-stored inputs: a region
setting, an out-of-band-allow flag (`OUT_BAND_EN`, Guohetec's own name for it, confirmed
from their release notes), and a 30 m-band-specific disable flag. The TX-request function
refuses outright when that bit is set.

**For the open firmware: don't implement this at all.** No region lock, no out-of-band
check, no per-band restriction — TX allowed on any frequency the hardware/PA can actually
support, by default, as a design decision, not a patch applied after the fact.

One caveat: the same TX-request function has a **second**, separate condition that can
also refuse transmission (a different global, different byte, checked against a fixed
value) that has not been traced or explained. It may be unrelated to the region lock —
possibly a genuine safety interlock (a mode where transmitting isn't appropriate). Don't
assume it's safe to drop until it's understood.

## Model-identity mechanism — cosmetic only, probably not needed

A separate config id selects which of 8 cosmetic brand identities
(`Q900/HS2/QR20/TBR-119/PMR-119/SJR-188/PMR-171/MX-1000`) the firmware presents — display
strings, Bluetooth device name, APRS destination callsign. It is not itself a TX
restriction; it's a label. Confirmed working end-to-end against real hardware. The open
firmware doesn't need this mechanism at all — it can just be one fixed identity, or a
build-time choice.

## Known gaps

- Pin map: `docs/pin-map.md`, from the stock image (97 pins, 43 with two anchors). The
  TX-side pins wait on a read-only SWD check. Our UHSDR build links for this board
  (`-DPMR171_BOARD`) but has no board support yet.
- DMR voice path (vocoder) not located — may be an external module.
- GPS/compass: driver code exists upstream in the stock firmware; physical presence on
  this unit unconfirmed.
- Ethernet/LwIP integration, Bluetooth AT-command glue: not yet reconstructed as open
  code (stock behavior documented at a protocol level only).
- RF-side band-filter switching and PA control: Guohetec-specific, not yet reconstructed.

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
- **Display:** an `ST7789V`-class SPI TFT most likely fitted; the stock driver also
  supports `ILI9486` and `RA8875` alternates (same driver family).
- **Networking:** onboard Ethernet PHY + LwIP stack. Stock protocol: outbound TCP 8081
  (CAT control) and UDP 8000 (audio/IQ streaming).
- **USB:** USB-C is data-only (CDC-ACM serial + USB Audio composite) — does not power the
  radio. USB-A is host mode, for a firmware-update stick (FAT32, drop a new image on it,
  boots into the update) and other peripherals (keyboard, encoder wheel).
- **Power:** battery only. A separate 5.5×2.5 mm DC barrel jack (16.8 V, 3 A, original
  charger only) recharges the battery — neither it nor USB powers the radio directly
  without a battery fitted.
- **Peripheral map** (STM32H743 IRQ/peripheral assignments, from the stock firmware):

  | peripheral | use |
  |---|---|
  | SAI1 | voice codec (mic/speaker) |
  | SAI2 (+SAI3) | SDR I/Q stream to/from the RF front end |
  | SPI2/3/6 | set up by the stock firmware; RF control (PLL/synth, band/BPF/LPF switching, attenuator) is the likely use, not yet traced to chips (`docs/pin-map.md`) |
  | SPI4 | display panel: PE2 SCK, PE6 MOSI, with PD2 backlight, PD3 reset, PG3 RS (`docs/pin-map.md`) |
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

# board-io: report

Brief: `docs/briefs/board-io.md`. Branch `board-io`, from `origin/master` `5dca769`. Static analysis of the stock V3.7.2 app image only; no device, no openocd (corrected 23 Dec 2026: the backup is V3.7.2).

## Result

- `tools/boardio/boardio.py`: built on `tools/boardchips` (loading, disassembly, constant propagation, SPI handles) and `tools/pinmap` (pin setups). It finds UHSDR's display table by its shape (60-byte entries: type, name, eleven function pointers, select port, pin, flags) and per entry the select, the data/command pin, the SPI bus its register write reaches, the device code and register tables its ID read selects; panel start-up routines coded as command/data calls; and the input pins.
- `tools/boardio/check.py`: on the OVI40 reference ELF, the `HY28B SPI` and `RPi 3.5 SPI` entries, select PD7 (`LCD_CSA`), data/command PG3 (`LCD_RS`), bus SPI2, four ILI932x register tables opening as in `ui_lcd_hy28.c`, and 32/32 encoder and button pins of `UHSDR_UI_ovi40_config.h`. Exit 0 only when all match: **PASS**.
- Docs: `docs/hardware-reference.md` § Hardware (Display, Panel start-up, Keys, Interrupt inputs, Encoder, and the Power line); `docs/pin-map.md` rows PB2, PB5, PC8, PD3, PD4, PD7, PG7, PG9, PI8.

## Commits

- `b5e85f4` boardio tool and check.
- `ac5e7a5` hardware reference and pin map (docs only).
- this report (docs only).

## Display (two anchors unless noted)

- Driver: ST7789V. The stock image keeps UHSDR's seven-entry display table but its start-up calls the detect step on the `ST7789V SPI` entry only; the ID read returns 0x7789 without reading the panel. Resolution 320x240 (the default layout, two anchors: layout pointer and MADCTL), landscape, RGB565.
- Bus: SPI2, 8-bit, mode 0, 16 MHz as set up (64 MHz / 4); the display's prescaler variable is /8 (8 MHz) and is written to SPI2 only after a touch transfer (one anchor).
- Pins: SCK PI1, MISO PI2, MOSI PI3; select PD7; data/command PI8; backlight PD2; reset through expander 0 bit 5, not PD3 (PD3 set up, never written); touch select PG7 (not fitted). Before each display transfer the selects of PB13 (BK4819), PG3 (flash) and PD6 are raised.
- Start-up table: `docs/hardware-reference.md` § Hardware, "Panel start-up" (the routine at `0x0803d0de`, 19 commands, 51 data bytes, delays). A 59-pair register table (`0x080df048`) hangs off the same entry but is skipped.

## Keys, encoder, power button

| input | what | conf. |
|---|---|---|
| PD13, PH6, PB4, PB3, PE5, PE4 | direct keys, index 0-5 of the (port, pin, index) table at `0x080eb1cc` | two for "key"; names not found |
| PC8, PB2, PG9 | read in one polling function with tick counters | guess: keys or power button |
| expander 0 bits 6, 7; expander 3 bits 0, 1 | the only expander bits set as inputs | one |
| PC2, PB8, PA10/PG10 | EXTI 2, 8, 10: PTT and paddle candidates (board-chips) | one |
| PB5 (EXTI rising) with PB4 | encoder candidate: OVI40 `ENC_ONE` pins; no timer encoder setup, no timer pins | guess |
| PD4 (EXTI both), PD5 | an input pair of one module; handler reads PD4 and a flag | guess |
| power button | path to PC13 not traced; guess PC8; manual hold 3 s | guess |

- Manual keys with no source yet: BAND, SPLIT, AF, RF, R/X, MODE, TUNE, A/B, BW, NR, DSP, PA, `.`, the D-pad, MENU, 0-9, the encoder push. Debounce and long-press timing: not found.
- PC9-PC12 and PH9 are switched between input and output by direct register writes at `0x0808f2a0`: a key matrix is possible but not shown.
- Expander outputs met (for the next job): the start-up sets every expander's direction and polarity registers to 0 (all outputs) except expander 0 (bits 6, 7 in) and expander 3 (bits 0, 1 in), and writes start-up outputs of 0x0002 (expander 1), 0x2000 (expander 2), 0x0003 (expander 7) and 0 elsewhere.

## Defaults chosen, limits

- The brief says `ui_lcd_hy28.c` has ST7789 start-up code; the 2.12.2 tree has none (no `ST7789` anywhere), so the ST7789V routine is read from the stock image alone.
- The display-table shape and the 0x00-then-command framing are UHSDR's; the start-up finder needs a call with 0x11 followed by at least 15 constant-argument calls to four targets or fewer.
- The check covers the decoder against a known build; the stock results rest on the anchors above.

## Dependencies, permissions, tests

- No dependencies added; no permission changes.
- On `ac5e7a5` (tool unchanged since `b5e85f4`): `tools/boardio/check.py` PASS; `tools/boardchips/check.py` PASS; `tools/pinmap/check.py` 84/85 (98.8 %) pass; `make -C firmware check test` pass.

## Docs now out of date

- `docs/reports/board-chips.md` § Chips and § Next: the display bus and the "unknown" SPI2 device on PD6 (still unknown, now known to share SPI2 with the display).

## What a board photo or SWD read would settle

1. Photo: the display connector and flex (ST7789V, 2.8 or 3.2 inch), the keypad's wiring (matrix lines or expander), the encoder's pins, the power-button trace.
2. SWD read with keys held one at a time: GPIO IDR of ports B, C, D, E, G, H, I and the input registers of expanders 0 and 3; EXTI pending bits while turning the encoder.
3. SWD read: SPI2 CFG1 at run time (16 or 8 MHz).

## Next

- Map the expander bits (band, filter, PA, TX/RX) from the cached-output objects at `0x24000b20`, then identify the SPI4 device.
- Name the keys: follow the six-key table's RAM copy and the polling function `0x0806dcfc` into the key-event codes, and the scan at `0x0808f2a0`.

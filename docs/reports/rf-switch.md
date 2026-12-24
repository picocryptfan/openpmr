# rf-switch: report

Brief: `docs/briefs/rf-switch.md`. Branch `rf-switch`, from `origin/master` `b30d87f`. Static reading of the stock V3.7.2 app image only; no device, no openocd (corrected 23 Dec 2026: the backup is V3.7.2). Every TX-side item below is to be confirmed by SWD before our firmware drives it.

## Result

- `tools/rfswitch/rfswitch.py`: built on `tools/boardchips` (subclass of its `Board`, same loading and propagation). It records compares against whole-kHz constants and reports frequency tables in data (8-byte entries, referenced from a literal pool), compare chains (tables folded into code), every call whose first argument is an expander object, and per function its GPIO writes, expander writes, callees and callers.
- `tools/rfswitch/check.py`: on the OVI40 reference ELF it finds `mchf_rf_bandFilters` folded into `RadioManagement_ChangeFrequency` as a chain with edges 4, 8, 16, 32 MHz, and in the same function BAND0 (PG0), BAND1 (PA8) and BAND2 (PA10) both set and cleared. Exit 0 only on a match: **PASS**.
- Docs: `docs/hardware-reference.md` § Hardware (RF switching, RF path, low-pass and band-pass tables, expander bit table, TX/RX sequence; SPI4 and Si5351 rows in the chips table); `docs/pin-map.md` rows PA9 and PB1 (TX-side list and pin table).

## Commits

- `c73efc2` rfswitch tool and check.
- `079da50` hardware reference and pin map (docs only); `e8e433a` override ranges fix (docs only).
- this report (docs only).

## RF path

- The frequency-set routine `0x08046fd4` switches the filters (`0x08046dd8`), the Si5351-class synthesizer (`0x0804537c`), and on a branch taken on flags `0x2405e1ec`/`0x24016f8c` the SPI4 PLL (`0x0806bed4`) with a timed expander 4 sequence. Which chip serves which range is not settled; the BK4819 frequency path is not traced. One anchor.
- Si5351 class, two anchors: register 3 written 0xF8 (output enable), register 177 written 0xAC (PLL A and B reset), R dividers below 4 MHz and 500 kHz, VCO 600-900 MHz arithmetic, divide by 3 above 270 MHz and by 5 above 810 MHz. Its bus is not traced.

## Filter edges (the TX bound table, roadmap 20)

- Low-pass, expander 3 relays: 2.7, 4.6, 8, 15, 22, 30, 70 (one variant only), 108 MHz. Nothing switched above 108 MHz.
- Band-pass/path, expander 7 bits 0-9: 2.7, 4, 6, 9, 16, 24, 45, 108, 219, 230, 330, 480, 700 MHz, two pattern tables (one per board variant). Above 700 MHz nothing matches and entry 0's pattern is used: the TX bound must stop at the PA's real range, not at the table's end.
- The ranges where a filter exists are not the amateur bands: the TX bound table needs the PA limits too (SWD or the manual).

## Expander bits (full table in `docs/hardware-reference.md`)

- Two anchors: exp 0 bit 5 display reset; exp 3 bits 11-15 low-pass relay coils (4-bit coil number, bit 11 strobe); exp 7 bits 0-9 band-pass/path bank.
- One anchor: exp 2 bits 1-4 VHF/UHF TX-side select (bit 3 up to 174 MHz, bit 4 above, cleared on unkey); exp 2 bits 5-6 with the PC13 power hold; exp 3 bits 2-3 HF / VHF-UHF split above 70 or 74 MHz; exp 0 bit 2 with exp 7 bit 15.
- Guess: exp 0 bits 8-11, 14, 15 six RX options; exp 3 bit 10 relay driver enable; exp 4 bits 2, 3, 7-12, 15 VHF/UHF front end.
- Not traced: exp 0 bit 3; exp 1 bits 2, 3, 7, 14; exp 2 bits 7, 11-13; exp 5 bits 9, 10, 13, 14 and exp 6 bits 12-14 (TX side, written by the PTT handler); exp 7 bits 10-12.
- Inputs (board-io): exp 0 bits 6-7, exp 3 bits 0-1.

## SPI4 device

- Unknown. Facts: 24-bit words, MSB first, PB10 low, 1 delay unit, 3 bytes, 1 unit, PB10 high, 10 units (`0x0806b7ac`). Per tune, four words from a 24-byte entry picked by frequency in the RAM table `0x24000ca4`, computed with floating point and an 88 MHz constant; the low 4 bits hold the register number (0, 2, 3, 5 seen). Two fixed words, `0x2001f6` and `0x014001`.
- Tried: a 2-bit control field in the low bits (ADF4153/ADF41xx class; register 5 doesn't fit) and a 7-bit address in the top byte (LMX2571/LMX2572 class; the computed words spill into it). Markings to look for: `ADF4153`, `ADF4157`, `LMX2571`, `LMX2572`, any `ADF`/`LMX` part beside a VCO.

## TX/RX sequence (PTT handler `0x080473e8`, no delays between steps)

1. Key: frequency set forced; PB12 high (red LED), PB9 low (green LED); exp 5/6 routine; exp 1 bits 2, 3, 7; then PB1 high, or PA9 high when the band check `0x0804ee70` says so (guess: PB1 HF TX, PA9 VHF/UHF TX).
2. Unkey: exp 5/6 routine with 2; PB12 low, PB9 high; PB1 low, PA9 low, exp 2 bits 3 and 4 low.

## Defaults chosen, limits

- Expanders numbered 0-7 for 0x40-0x4E, objects `0x24000b20 + 4 x number` (board-chips); the tool's `--objects` default.
- "Variant A" (`0x2405d3a0 + 0x5cf`) and "variant B" (`+0x5a2`) are my names for two state bytes that pick tables and wirings; where they are set from is not traced.
- Propagation is straight-line (pinmap), so values set only in a branch can show as unknown; exp 0 bit 14 was read from the switch by hand.
- On the stock image the chain finder also reports chains in unrelated code (clock and ADC ranges); only the filter ones are used.

## Dependencies, permissions, tests

- No dependencies added; no permission changes.
- On `e8e433a` (tool unchanged since `c73efc2`): `tools/rfswitch/check.py` PASS; `tools/boardio/check.py` PASS; `tools/boardchips/check.py` PASS; `tools/pinmap/check.py` 84/85 (98.8 %) pass; `make -C firmware check test` pass.

## Docs now out of date

- `docs/reports/board-chips.md` § Chips: the SPI4 row (now a PLL with known word layout) and "RF switching: ... likely band, filter and PA switches" (now traced in part).

## What a board photo or SWD read would settle

1. Photo: the SPI4 chip's marking (beside PB10's trace and a VCO), the Si5351's place and bus, the relay count by the HF low-pass bank, the parts on expander 4.
2. SWD read in RX and TX on one HF, one VHF and one UHF frequency: the eight expanders' cached outputs (`0x24000b20`, 4 bytes each), GPIO ODR of PA9, PB1, PB9, PB12, PC13; the bytes `0x2405d3a0 + 0x5cf`, `+0x5a2`, `+0x5bd`, and `0x2405e1ec`, `0x24016f8c`.
3. SWD read of the RAM table `0x24000ca4` (the SPI4 per-range entries).

## Next

- TX bound table (roadmap 20): the edges above plus the PA limits; stays a guess until the SWD read in step 2.
- Trace the exp 5/6 routine and exp 1 bits in the PTT handler, and the BK4819 frequency writes (registers 0x38/0x39) to settle the RF path per range.
- Name the keys (board-io Next).

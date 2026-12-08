# Hardware unknowns: what we don't know yet, and how each gets found out

Summary (hw-unknowns, 8 Dec 2026; docs only, no device, no build):
1. 44 rows below: 12 block TX, 6 block receive quality, 20 block features in `docs/coverage.md`, 6 are loose ends or settled.
2. New from the 8 teardown photos (another unit, also marked V4.2): a QFN marked "MSi001" sits in the LO/RX area, a strong lead for the SPI4 receive LO (row 13), and a TSSOP-24 marked "NCA9555" names the expander type (row 39).
3. The same photos show a BK4819 on the main board beside a "LCX74" flip-flop, while our docs put a BK4819 on the DMR module: this unit may carry two (row 16).
4. Settled already, docs behind: the MCU is rev V (`rev 0x2003`, `docs/reports/device-run-1.md`, 30 Nov 2026); `docs/hardware-reference.md` line 10 still calls it a guess.
5. Cheapest first: one static job settles or narrows 14 rows with no device (job 1); SWD reads on our running image with no one there settle 6 more (job 2).
6. Then one stock-image sitting (receive only; it needs the owner's OK for the flash), one sitting with the owner and keys or cables, one TX sitting into the antenna, and one photo set with the case open.

Ways to settle: (a) static trace of the stock image; (b) read-only SWD read of the running image (stock or ours, as named); (c) device test with the owner there, reason given; (d) board photos (the owner's, case open, or the teardown set in `~/Work/pmr171-re/vendor/board-photos/online/`, local only).
"Stock" reads need the stock image flashed back (a flash write: the owner's OK and a tested restore). Sources: HWR = `docs/hardware-reference.md`, PM = `docs/pin-map.md`, SF = `docs/stock-firmware.md`.

## A. Blocks TX (key-up, the TX range, protections)

| # | unknown | known, with source | not known | blocks | cheapest way to settle |
|---|---|---|---|---|---|
| 1 | TX/RX lines PB1 and PA9 | key sets PB1, or PA9 when band check `0x0804ee70` says so; unkey clears both (HWR TX/RX sequence, one anchor) | which is HF and which VHF/UHF (a guess), what each drives (PA enable, bias, relay) | every key-up | (a) trace `0x0804ee70`; then (c) TX sitting: SWD read of GPIOB/GPIOA ODR on stock while keyed (TX needs the owner) |
| 2 | Exp 1 bits 2, 3, 7 and exp 2 bits 3, 4 on key and unkey | written by `0x0806d524` and `0x0806d1a0` (HWR) | what each switches; three other callers of `0x0806d1a0` not traced | key-up | (a) the callers; (c) TX sitting: expander caches at `0x24000b20 + 4 x n` read keyed and unkeyed |
| 3 | Exp 5/6 source latch: relays 2 and 3, strobe as enable or edge, group 1 polarity | writes read (high); polarity medium; relay 2 position 1 on key (medium) | whether a low strobe drives the coil or latches it (a guess: enable) | key-up, ATU | (c) TX sitting: exp 5/6 caches before, during and after key-up on stock; a relay click heard by the owner |
| 4 | Low-pass relay driver: exp 3 bit 10 enable, bit 11 strobe | write sequence (two anchors) | roles are a guess; physical filter per setting | TX range "filters" | (b) stock sitting: exp 3 cache after a receive tune on each band (the stock switches low-pass in receive too, HWR RF path) |
| 5 | TX filter bank: 13 filters, low-pass or not, four 8-pin QFN switches | labels and count from the owner's photos; table of 13 by count (HWR) | LPF80, LPF300, LPF400 not tied to entries; QFN part; no filter labelled for 30 m or 60 m | TX range (roadmap 20) | (d) owner: one sharp shot per QFN and the filter labels; (a) tie the three to the table |
| 6 | Expander 4 VHF/UHF bits and setting A/B | band codes and the A/B pins 15, 7, 8 (HWR, exp4-setting) | what A and B select; bits 2, 3, 7-12 roles (a guess: front end) | VHF/UHF RX and TX | (b) stock sitting: `0x2405d3bf` and exp 4 cache per band; (c) owner flips A/B and listens (no TX) |
| 7 | Second TX refusal in the stock's TX request | a separate global checked against a fixed value (HWR TX-lock) | what it is; whether a safety interlock | dropping the TX lock safely | (a) one static trace, no device |
| 8 | PA board and PA9 | "RF/PA board" photos still wanted (HWR); bias id 7 in the EEPROM | PA part, bias line, band split | TX power per band | (d) owner: RF/PA board photo; (c) TX sitting |
| 9 | HF transmit chain | Si5351 CLK2 = 4 x TX IF, BK4819 at dial + IF (HWR, arithmetic only) | the mixer and quadrature parts; teardown photo -20 shows a "LCX74" (74LCX74 dual flip-flop by marking) beside a BK4819, photo -31 a mixer the page names LT5560 (marking not legible at this size) | HF TX | (d) owner: TX_BASE shot on this unit; (c) TX sitting |
| 10 | DMR module TX path to the PA | u.FL to `P3` "DMR TX", "LO2=IF+FO", an adjustable part (owner's photo) | how the main board carries it to filters and PA | DMR TX (closed row) | (d) owner: back of board under `P3`; (a) |
| 11 | Straps and board version | pads ALL_BAND_TX, HW_VERSION x2 empty; variant A read from exp 0 input bits 6-7 (two anchors); stock shows "HW: V4.0" on a V4.2 board | which inputs read the straps; where "V4.0" comes from | `rfp_board` identity, model tables | (a) trace the "V4.0" string; (b) our image: exp 0 input port read (our `rfp_board` already reads it) |
| 12 | Fan PG12 and EXTI line 12 | stock sets PG12 as an output and EXTI 12 exists (HWR, PM) | which port EXTI 12 is on | fan rule, PA temperature | (b) stock sitting: SYSCFG EXTICR4 and GPIOG MODER |

## B. Blocks receive quality

| # | unknown | known, with source | not known | blocks | cheapest way to settle |
|---|---|---|---|---|---|
| 13 | Receive LO on SPI4, select PB10 | 24-bit words, address in bits 0-3, one-hot path 1/2/4/8/16 in bits 4-8, 88 MHz comparison (HWR spi4-pll); teardown photo -16 shows a QFN marked "MSi001" (page caption "MSi001 mixer") | whether the SPI4 part is that chip on this unit; not compared here with the MSi001's published register map (the Linux kernel's msi001 driver is one) | RF gain (R1), LNA, filter bandwidth | (a) desk compare of the word layout, no device; (d) owner: LO/RX section photo |
| 14 | 2 MHz comb on 2 m and 70 cm | lines every 2 MHz, -78 to -110 dBm; four test builds moved none (Si5351 CLK1 and CLK0, PLL1 input, BK4819 ruled out) (`docs/reports/uhf-scan-2026-12-08.md`) | the source | VHF/UHF receive | ask the owner whether the stock showed it; else (b) stock sitting: same scan with the stock's S-meter |
| 15 | Codec mute, power and amplifier lines | WM8731-class at 0x1A (HWR); teardown photo -96 "WM8731L" | mute and amplifier bits (unknown, HWR) | audio pops, speaker | (a) static |
| 16 | BK4819 count and receive role | stock writes one at PB13, never reads it; the owner's photo shows one on the DMR module; teardown photo -20 one on the main board by a "26MHZ" mark | whether this unit has two; where its receive audio goes | FM, DMR, M17 rows | (d) owner: main-board RX/TX_BASE shot; (a) |
| 17 | Exp 0 bits 8-11, 14, 15 and bit 3 | six lines, 22 call sites (HWR); bit 3 key lighting (a guess) | preamp, attenuator, IF filter roles (a guess) | RX options | (c) owner taps RF and PA on the stock while SWD reads exp 0 (keys pressed) |
| 18 | Exp bits not traced | exp 1 bit 14, exp 2 bits 7, 11-13, exp 7 bits 10-12, exp 7 bit 15 with exp 0 bit 2 (HWR, rf-switch) | function of each | RF path | (a) static, then (b) stock sitting reads |

## C. Blocks features (coverage rows)

| # | unknown | known, with source | not known | blocks | cheapest way to settle |
|---|---|---|---|---|---|
| 19 | SPI NOR flash, select PG3 | commands 06, 03, 02, 20, 35 (HWR) | size, stock contents | JS8 words, keyer, log, SSTV, themes | `nor-flash` job (running): (a) then a read-only driver; (b) JEDEC ID on our image |
| 20 | Fourth SPI2 device, select PD6 | one 1-byte read of register 0x12 (HWR); PD6 also set up as SAI1_SD_A (PM) | the part, what reads the byte | none known; SPI2 sharing (keep PD6 high) | (a) the caller and use of the byte; (d) trace PD6 on the owner's photo |
| 21 | Motion sensor / accelerometer | two drivers: LIS3DH-class at 8-bit 0x32 (one anchor, board-chips) and MPU-6050/9250 at 7-bit 0x68 with an AK8963 (gps-trace) | whether either is fitted | GPS/compass app, heading | (b) stock sitting: the probe's type byte; or a read-only probe in our image (a code job) |
| 22 | GPS module and PB5 | USART2 RX PA3, UART4 TX PH13, 9600; PB5 EXTI restarts hopping (HWR); manual: GPS antenna jack | fitted or not; PB5 as the pulse is a guess | time, grid, APRS, satellites, WSPR, FHSS | (b) our image: USART2 receive count over SWD, no one there |
| 23 | Ethernet PHY | RMII pins (PM, one anchor); LAN8720 named (SF); teardown bottom shot shows a HanRun RJ45 jack | PHY address, PE3 as reset (one anchor) | Ethernet remote, network rows | (a) the stock's PHY address; (d) owner: LAN section shot |
| 24 | LoRa | an icon on the manual's main screen (SF) | whether any driver or part exists | none yet | (a) string and bus search of the stock image |
| 25 | Bluetooth module, PB6/PB7 | USART1 115200, AT set-up, family A (KT1025A/BT201-like) or B (JDY-like) (bt-modes); a shielded radio module in the teardown bottom shot | which family is fitted, PIN, audio path; our UHSDR I2C1 probe also claims PB6/PB7 for the MCP9801 (legacy-trace, timing a guess) | BT CAT, BLE web app | (b) stock sitting: USART1 receive buffer after boot; (a) check our I2C1 init order in the fork |
| 26 | USART3 connector | PD8/PD9, 115200, CAT frames (uart-trace) | which jack | second CAT port | (c) owner plugs each jack's cable while SWD counts USART3 bytes |
| 27 | UART7 as the RS-232 jack | 9600 CAT, medium for the connector | confirmed jack | RS-232 CAT | (c) same sitting as row 26 |
| 28 | DMR module bus and lines | detect PI9; stack drives PB9/PB12, PG6, PG7, PC7, reads PG10; "SCT3258TD" (owner's photo) | bus to the module, chip role (a guess) | DMR (item 71) | (b) stock sitting: PI9 and the line states; (d) module photos |
| 29 | 8-bit bus PC9-PC12 with PH9-PH12 | switched in and out by `0x0808f2a0` (HWR, board-io) | what is on it | not known | (a) static; (b) stock reads |
| 30 | Power button path | PC8 is key code 16; PC13 low alone leaves the rail on (rx-power-run) | what cuts the rail | power off | (c) owner holds Power while SWD reads PC8 (key held) |
| 31 | Update key at power-on (PB2) | bootloader reads PB2 (usb-update); PB2 is key code 3 | which key pulls it low (manual says Power) | stick updates | (c) owner holds BAND at power-on, no stick (key held) |
| 32 | Unnamed key codes | codes 2, 5, 9, 11, 12, 14, 16, 29, 30 (HWR) | which key each is | key map | (c) owner presses each while `watch --set keys` reads |
| 33 | Mic key read | ladders on PF8 and PC0 (high) | caller of the read; how a bit is cleared | mic keys | (a) static |
| 34 | Tuner relays | 20 latching relays on exp 5/6, values in the table (high for writes) | values in nH and pF (a guess); which patterns put capacitors on each side; untested on the radio | ATU row 71 | (c) TX sitting: a tune needs a carrier into the antenna |
| 35 | Untraced outputs | PA8 PA15 PC7 PF10 PG6 PG11 PH1 PH4 PH15 PI0 PI10 PI11, PF0-PF2, input PH14 (PM, guess) | use of each | safety of our pin list | (a); (b) stock sitting: ODR/IDR in receive |
| 36 | RTC backup | coin cell in the DSP section (photo) | whether LSE runs | time without GPS | (b) our image: RCC BDCR LSERDY, no one there |
| 37 | Broadcast FM chip | RDA5807-class (HWR); teardown photo -49 "WFM", own u.FL, a crystal | heard on this unit | WFM row | (c) owner listens (no TX) |
| 38 | PB9 and PB12 | LEDs in the PTT handler, audio routing in the DMR stack (a guess) | both roles | LEDs, DMR | (b) stock sitting with DMR on |

## D. Loose ends and settled

| # | item | state | action |
|---|---|---|---|
| 39 | Expander type | teardown photo -16: "NCA9555" (another unit); the owner's markings not read | (d) owner: expander block shot |
| 40 | MCU revision | settled: rev 0x2003, rev V (device-run-1) | HWR line 10 to update |
| 41 | Touch controller | not fitted (HWR); its select PG7 also driven by the DMR stack | none |
| 42 | Board version | teardown upper shot reads "PMR-171 V4.2 GUOHE" at this size, like this unit | row 11 |
| 43 | ADC2, PF3 analog | unused by the stock (HWR); PF3 unknown (full-pins) | (a) with row 35 |
| 44 | Mode offset `+0x1f8`, flags at `0x2400dd04` | firmware, not hardware (HWR) | (a) with job 1 |

## Plan, in order

1. **hw-static** (no device, Opus high): rows 1, 2, 5, 7, 11, 13, 15, 18, 20, 23, 24, 29, 33, 44, and the strap and PD6 callers. No one needed.
2. **swd-ours** (no one there, our image, read only): rows 11, 19 (after `nor-flash`), 22, 36, and an I2C probe of 0x68 and 0x19 for row 21 if a code job adds it.
3. **stock sitting** (receive only; flash stock and back, with the owner's OK and a tested restore; no one needed after): rows 4, 6, 12, 14, 18, 21, 25, 28, 35, 38.
4. **owner sitting, no TX** (keys held, cables): rows 17, 26, 27, 30, 31, 32, 37, and the A/B half of row 6.
5. **TX sitting** (owner there, each key-up with the owner's OK, the antenna through the ATU): rows 1, 2, 3, 8, 9, 34, on stock first, then ours.
6. **photos** (owner, case open): rows 5, 8, 9, 10, 13, 16, 20, 23, 25, 28, 39, one chip per shot.

Teardown photos and what each settles: bottom assembly (RJ45, radio module, relays: rows 23, 25), -20 (BK4819, LCX74: rows 9, 16), -31 (mixer: row 9), -49 (FM chip: row 37), -16 (MSi001, NCA9555: rows 13, 39), -5 (MCU, another unit: none), -96 (WM8731L: row 15), upper (sections, V4.2: row 42).

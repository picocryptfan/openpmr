# Hardware unknowns: what we don't know yet, and how each gets found out

Summary (hw-unknowns, 8 Dec 2026; docs only, no device, no build):
1. 45 rows below (row 45 added by hw-static): 12 block TX, 6 block receive quality, 20 block features in `docs/coverage.md`, 6 are loose ends or settled.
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
| 1 | TX/RX lines PB1 and PA9 | narrowed (hw-static, stock dump): `0x0806d1a0(1)` sets PA9 when band check `0x0804ee70` is true, else PB1; the check takes the band index from `0x0804591c` (the region's 17-entry band table; three tables at `0x08131a20`, `0x08131a68`, `0x08131ab0`) and is true for index 12 (118-225 MHz) and 13 (300-520 MHz), and with region (`+0x5bd`) ALL or AIR also for 11 (26-28 MHz), 14 (an empty entry, or 70 MHz in one table) and 15 (135.7 kHz). So PB1 keys HF, 6 m and 630 m, PA9 keys VHF and UHF (high). A second check `0x0804fcf8` goes to the PA9 setter `0x0806d164`, which ignores it. Unkey: PB1 low, PA9 low, two expander bits off (HWR) | what each line drives (PA enable, bias, relay) | every key-up | (c) TX sitting: GPIOA/GPIOB ODR on stock while keyed (TX needs the owner) |
| 2 | Exp 1 bits 2, 3, 7 and exp 2 bits 3, 4 on key and unkey | written by `0x0806d524` and `0x0806d1a0` (HWR). Callers traced (hw-static): `0x08046638` (at `0x080469f8`) and `0x08048558` (at `0x08048c1c`) only drop the lines, each after `0x08045578` and `0x08045582`; `0x0807319c` keys or drops them from a toggled byte (`0x2403373c + 0x644`) and, on key, calls `0x08045590`, which sets up the VHF/UHF route when the band check is true or byte `0x2405d2d0` is set | what each bit switches; what the three callers are (a tune carrier is not shown) | key-up | (c) TX sitting: expander caches at `0x24000b20 + 4 x n` read keyed and unkeyed |
| 3 | Exp 5/6 source latch: relays 2 and 3, strobe as enable or edge, group 1 polarity | writes read (high); polarity medium; relay 2 position 1 on key (medium) | whether a low strobe drives the coil or latches it (a guess: enable) | key-up, ATU | (c) TX sitting: exp 5/6 caches before, during and after key-up on stock; a relay click heard by the owner |
| 4 | Low-pass relay driver: exp 3 bit 10 enable, bit 11 strobe | write sequence (two anchors) | roles are a guess; physical filter per setting | TX range "filters" | (b) stock sitting: exp 3 cache after a receive tune on each band (the stock switches low-pass in receive too, HWR RF path) |
| 5 | TX filter bank: 13 filters, low-pass or not, four 8-pin QFN switches | labels and count from the owner's photos; table of 13 by count (HWR) | LPF80, LPF300, LPF400 not tied to entries; QFN part; no filter labelled for 30 m or 60 m | TX range (roadmap 20) | (d) owner: one sharp shot per QFN and the filter labels; (a) tie the three to the table |
| 6 | Expander 4 VHF/UHF bits and setting A/B | band codes and the A/B pins 15, 7, 8 (HWR, exp4-setting) | what A and B select; bits 2, 3, 7-12 roles (a guess: front end) | VHF/UHF RX and TX | (b) stock sitting: `0x2405d3bf` and exp 4 cache per band; (c) owner flips A/B and listens (no TX) |
| 7 | Second TX refusal in the stock's TX request | narrowed (hw-static): the keying routine `0x0804781c` returns at once, leaving the request pending, while `ts+0x142` is nonzero; in receive it keys (`0x080473e8(1,0)`) unless `ts+0x1e1` bit 0 is set, then if any bit of `ts+0x1e1` is set it calls `0x080516c4` and clears the request. Bits of `ts+0x1e1`: 2 the region lock (`0x080470f6`-`0x080472f8`); 3 set when the mode routine's argument is 4, cleared otherwise (`0x08046362`-`0x080464c4`); 1 set by `0x0804ac2e` in receive when its argument isn't 1; 0 set once in a start-up load (`0x080564c8`). `ts+0x142` is toggled by `0x08050d6c` through `0x08047784` (refused while `ts+0x1e1` is nonzero or `ts+0xb3` is 4), set at `0x08049856`, cleared at `0x080496be` and `0x0804978a`, and changes the exp 5/6 source code | what `ts+0x142` and bits 0, 1, 3 mean; what `0x080516c4` does; which gate the HWR's "second condition" was (it names no address); the whole-byte writes at `0x08041caa` and `0x08043d7c` not read | dropping the TX lock safely | (a) the setters' callers and `0x080516c4` |
| 8 | PA board and PA9 | "RF/PA board" photos still wanted (HWR); bias id 7 in the EEPROM | PA part, bias line, band split | TX power per band | (d) owner: RF/PA board photo; (c) TX sitting |
| 9 | HF transmit chain | Si5351 CLK2 = 4 x TX IF, BK4819 at dial + IF (HWR, arithmetic only) | the mixer and quadrature parts; teardown photo -20 shows a "LCX74" (74LCX74 dual flip-flop by marking) beside a BK4819, photo -31 a mixer the page names LT5560 (marking not legible at this size) | HF TX | (d) owner: TX_BASE shot on this unit; (c) TX sitting |
| 10 | DMR module TX path to the PA | u.FL to `P3` "DMR TX", "LO2=IF+FO", an adjustable part (owner's photo) | how the main board carries it to filters and PA | DMR TX (closed row) | (d) owner: back of board under `P3`; (a) |
| 11 | Straps and board version | narrowed (hw-static): the stock prints "HW: V4.0" when variant A (`+0x5cf`) is above 1 and "HW: V3.0" otherwise (`0x080928d6`); A comes at start-up from exp 0 input bits 6-7 (0 gives 2, 1 gives 3: both V4.0), so this unit reads 0 or 1 there or kept a saved A above 1 (high for the code). Pads ALL_BAND_TX, HW_VERSION x2 empty | whether the HW_VERSION pads wire to exp 0 bits 6-7; ALL_BAND_TX not found in the code | `rfp_board` identity, model tables | (b) our image: exp 0 input port read; (d) the pads' traces |
| 12 | Fan PG12 and EXTI line 12 | stock sets PG12 as an output and EXTI 12 exists (HWR, PM); the EXTI callback's line-12 case reads PG12's level before reading the PD6 device (hw-static, row 20), which points to port G | which port EXTICR4 selects; how PG12 is both the fan output and an interrupt line | fan rule, PA temperature | (b) stock sitting: SYSCFG EXTICR4 and GPIOG MODER |
| 45 | Tuner relay strobes at start-up | ours pulses both tuner strobes once at start-up (tuner-switch). Stock (hw-static): start-up `0x0806d250` calls the source routine `0x0805ccc4(2)` at `0x0806d28a`, which writes through `0x0805cc00`: exp 6 bit 12 high, a code in exp 6 bits 0-3, exp 5 bit 14 low, wait, exp 5 bit 14 high. Only the group-0 strobe (exp 5 bit 14); the group-1/2 strobe (exp 5 bit 10, `0x0805cc70`) is not on this path. Codes for state 2: 6 then 4 (HWR tuner-4; the case table was not decoded here) | whether `0x0805d260`, called just before, pulses relays | matching the stock's start-up | (a) `0x0805d260` and the state-2 case |

## B. Blocks receive quality

| # | unknown | known, with source | not known | blocks | cheapest way to settle |
|---|---|---|---|---|---|
| 13 | Receive LO on SPI4, select PB10 | narrowed (hw-static): the stock's words match the MSi001 register layout as the Linux kernel's msi001 driver writes it (fetched 8 Dec 2026): 24-bit words, address in bits 0-3; R2 fraction in bits 4-15 and integer N in bits 16-21; R5 the denominator; R1 gain with the driver's bit 16 constant (stock 0x014001); R6 a fixed word (stock 0x2001f6, driver 0x3ffff6). Differences: the stock writes R3 (a second fraction), the driver writes it as 0; the stock's fixed R0 bit 17 against the driver's bit 18; the stock divides by 88 MHz, the driver uses a 24 MHz reference. Teardown photo -16 shows a QFN marked "MSi001" | the chip on this unit; the meaning of the stock's R0 bits beside the path code | RF gain (R1), LNA, filter bandwidth | (d) owner: LO/RX section photo |
| 14 | 2 MHz comb on 2 m and 70 cm | lines every 2 MHz, -78 to -110 dBm; four test builds moved none (Si5351 CLK1 and CLK0, PLL1 input, BK4819 ruled out) (`docs/reports/uhf-scan-2026-12-08.md`) | the source | VHF/UHF receive | ask the owner whether the stock showed it; else (b) stock sitting: same scan with the stock's S-meter |
| 15 | Codec mute, power and amplifier lines | WM8731-class at 0x1A (HWR); teardown photo -96 "WM8731L" | mute and amplifier bits (unknown, HWR) | audio pops, speaker | (a) static |
| 16 | BK4819 count and receive role | stock writes one at PB13, never reads it; the owner's photo shows one on the DMR module; teardown photo -20 one on the main board by a "26MHZ" mark | whether this unit has two; where its receive audio goes | FM, DMR, M17 rows | (d) owner: main-board RX/TX_BASE shot; (a) |
| 17 | Exp 0 bits 8-11, 14, 15 and bit 3 | six lines, 22 call sites (HWR); bit 3 key lighting (a guess) | preamp, attenuator, IF filter roles (a guess) | RX options | (c) owner taps RF and PA on the stock while SWD reads exp 0 (keys pressed) |
| 18 | Exp bits not traced | exp 1 bit 14, exp 2 bits 7, 11-13, exp 7 bits 10-12, exp 7 bit 15 with exp 0 bit 2 (HWR, rf-switch) | function of each | RF path | (a) static, then (b) stock sitting reads |

## C. Blocks features (coverage rows)

| # | unknown | known, with source | not known | blocks | cheapest way to settle |
|---|---|---|---|---|---|
| 19 | SPI NOR flash, select PG3 | commands 06, 03, 02, 20, 35 (HWR) | size, stock contents | JS8 words, keyer, log, SSTV, themes | `nor-flash` job (running): (a) then a read-only driver; (b) JEDEC ID on our image |
| 20 | Fourth SPI2 device, select PD6 | narrowed (hw-static): one read routine (`0x0805f854`: PD6 low, the register with bit 7 clear, n bytes, PD6 high) through one 1-byte wrapper (`0x0805f88c`), called once: the EXTI line-12 case (`0x0809533e`), when byte `0x2405d2d0` is set and PG12 reads high; a value 0x08 sets `0x2405d2d0[1]`, 0x40 sets `[2]`. Register 0x12 with 0x08 and 0x40 matches the Semtech SX127x LoRa map (RegIrqFlags: TxDone, RxDone) | the part (the match is a register map, not a marking); no write routine for it was found, but other PD6 writes were not searched in full | none known; SPI2 sharing (keep PD6 high) | (d) trace PD6 on the owner's photo; (a) a full search for PD6 writes |
| 21 | Motion sensor / accelerometer | two drivers: LIS3DH-class at 8-bit 0x32 (one anchor, board-chips) and MPU-6050/9250 at 7-bit 0x68 with an AK8963 (gps-trace) | whether either is fitted | GPS/compass app, heading | (b) stock sitting: the probe's type byte; or a read-only probe in our image (a code job) |
| 22 | GPS module and PB5 | USART2 RX PA3, UART4 TX PH13, 9600; PB5 EXTI restarts hopping (HWR); manual: GPS antenna jack | fitted or not; PB5 as the pulse is a guess | time, grid, APRS, satellites, WSPR, FHSS | (b) our image: USART2 receive count over SWD, no one there |
| 23 | Ethernet PHY | RMII pins (PM, one anchor); LAN8720 named (SF); teardown bottom shot shows a HanRun RJ45 jack | PHY address, PE3 as reset (one anchor) | Ethernet remote, network rows | (a) the stock's PHY address; (d) owner: LAN section shot |
| 24 | LoRa | an icon on the manual's main screen (SF); hw-static: no "LoRa", SX12xx, LLCC68 or Semtech string in the stock app, and the only PD6 code reads an interrupt-status register that matches the SX127x map (row 20) | whether a LoRa part is fitted; the stock has no routine found that configures one | none yet | (d) photo of the part at PD6 |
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
| 40 | MCU revision | settled: rev 0x2003, rev V (device-run-1); HWR line 10 updated (hw-static) | none |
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

## hw-static

Static reading of the stock app from the SWD dump, no device, 8 Dec 2026.
1. Settled: row 40 (HWR line 10 updated); row 1's which-line question (PB1 HF, PA9 VHF/UHF, by band index).
2. Narrowed: 1, 2, 7, 11, 12, 13, 20, 24, 45. New lead: the PD6 device's only read matches the SX127x LoRa interrupt register (rows 20, 24).
3. Not reached in this job's 50 calls, unchanged: 5, 15, 18, 23, 29, 33, 44. They need a second static job.
4. swd-ours (our image, read only) should read: exp 0 input port bits 6-7 (row 11), the RCC BDCR LSERDY (row 36), USART2 receive count (row 22).
5. Stock sitting should read: SYSCFG EXTICR4 and GPIOG MODER (row 12), `ts+0x142` and `ts+0x1e1` in receive (row 7), byte `0x2405d2d0` and the exp 5/6 caches right after start-up (rows 20, 45).
6. TX sitting: GPIOA/GPIOB ODR keyed on HF and on 2 m (row 1), the exp 1/2 caches keyed and unkeyed (row 2).

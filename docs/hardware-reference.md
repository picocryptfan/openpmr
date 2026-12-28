# PMR-171 hardware and firmware reference

Facts needed to build open firmware for this radio. No methodology notes, no history.

## Hardware

- **MCU:** STM32H743IIT6 (Cortex-M7, LQFP176 package), confirmed from the chip's own top
  marking. Its other marking lines read "AA097 VQ V" and "TWN AA 334" (owner's photo, 28 Nov 2026, kept locally; the Feb 2026 microscope photo set, another unit (board-photos-mic), reads "VQ249982 AA021 / TWN AA 326 / V" on the MCU, file `Microscope/img26022420-5.jpg`): the last "V" is the silicon revision, rev V, which runs to
  480 MHz where rev Y stops at 400 MHz: settled, the SWD guard line read `rev 0x2003`
  (`docs/reports/device-run-1.md`, 30 Nov 2026). 334 is likely the date code (2023, week 34).
- **Board:** silkscreen "PMR-171 V4.2 GUOHE". Stock firmware reports `HW: V4.0` on its
  ABOUT screen.
- **Board layout** (owner's photos, 28 Nov 2026, kept locally): the main board's silkscreen
  names its shielded sections: FILTER (the low-pass bank), RX, TX_BASE (two crystals marked
  "IF 49.95M" and "LO 49.95M", a 4.8 V rail), LO (a 22 MHz crystal), DSP (the MCU, `P6` and a
  coin cell, likely the RTC backup), LDO (3.3 V), ADDAC (a QFN, likely the audio codec, on
  5 V and 3.3 V), LAN (a small QFN, likely the Ethernet PHY) and TX. Beside DSP sits a block
  of TSSOP-24 chips, likely the PCA9555-class expanders (guess: markings not readable yet).
- **TX filter bank** (owner's photos, 30 Nov 2026, kept locally): the shielded section
  marked "TX_FILTER" holds 13 filters, labelled 1.8-2.0, 3.5-4.0, 4.8-5.2, 7-7.3,
  13.5-15.3, 17-24, 24.5-31.7 and 50-70 MHz, "LPF80MHz", 131-200 and 400-480 MHz,
  "LPF300MHz" and "LPF400MHz". Each is a ladder of series inductors and shunt capacitors,
  so likely low-pass (guess: from the layout, not traced). Four small 8-pin QFNs beside
  the bank are likely its RF switches (guess). Feb 2026 photo set: the camera photos show an 8-pin switch with gull-wing leads, so a leaded package, marking partly read (`Camera/PXL_20260224_070510501.jpg`, board-photos-cam; unit not known); the microscope photos of another unit (board-photos-mic) show small QFN switches with no marking (`Microscope/img26022420-17.jpg`). The two disagree on the package: type not known. No label names 30 m (10.1 MHz) or the
  Canadian 60 m channels (5.33-5.41 MHz, just above the 4.8-5.2 label). The stock's 13-entry
  filter table on expander 7 matches these 13 filters by count and range (one anchor; LPF80,
  LPF300 and LPF400 not tied), and it picks the filter from the frequency alone, so TX uses
  the same filter as RX (`docs/reports/tx-bound.md`). What it means for the TX bound: `docs/roadmap.md` item 20.
- **Straps:** a silkscreen table beside the expander block lists "ALL_BAND_TX" (OFF / ON)
  and "HW_VERSION" twice (0 / 1), over three rows of resistor pads: R29 / R18, R46 / R39,
  R47 / R45 (left pad OFF or 0, right pad ON or 1, by position). On this unit all six
  appear empty (tinned pads, no part), so each line reads whatever its pull gives. Feb 2026 photo set, another unit (board-photos-mic): R18, R46 and R47 are fitted and R29, R39 and R45 empty (`Microscope/img26022419-6.jpg`), which by the left-or-right rule above is ALL_BAND_TX ON and both HW_VERSION 0; that set is not shown to be this unit. Which
  inputs read them, and what the stock does with them, is not traced yet. Our TX bound
  comes from the filters and PA and the locks are settings, so ALL_BAND_TX takes no part;
  The stock prints V4.0 for variant A 2 or 3 and V3.0 otherwise (hw-static); whether HW_VERSION feeds variant A is not known.
- **SWD debug header:** `P6`, 5 pins next to the MCU. Pin 5 = `GND`, pin 3 = `SWDIO`
  (internal pull-up), pin 4 = `SWCLK` (internal pull-down), pins 1/2 = `3V3`/`NRST` in
  either order. `3V3` is sense-only — do not power the board from a debug probe; it runs
  on its own battery.
- **Flash map:** bootloader `0x08000000`–`0x0801FFFF` (128 KB); app from `0x08020000`;
  sector 14 (`0x081C0000`) holds the stock's user store (channels, APRS, DMR, network
  settings), sector 15 an older copy in the same format (`docs/reports/calib-format.md`).
  A stick update erases sector 1 up to the sector holding the file's last byte, never sector 0:
  a 1.37 MB stock file erases 1-11, a file over 1,703,936 bytes reaches 14-15
  (`docs/reports/usb-update.md`). Our image stays in 1-9 up to 1.0-beta1-test.15 and may use 1-11 after it (`PAST_9` in `tools/check-pmr171-layout.sh`, `tools/make-update.py`, `docs/flash-design.md` §4).
  Sectors 12-13 (`0x08180000`) are our channel store, sector 14's channels copied in at the first boot (`docs/reports/channels-store.md`).
  Layout rule: a sector header with our magic and a good CRC is never erased or imported over, whatever its layout, model or sizes. A store of another layout opens read only and refuses saves until a migration for it exists; each layout change ships one, with a host test that keeps every channel. The stock import runs only when neither sector holds our magic (`docs/reports/chanstore-fix.md`).
  Sectors 8-11, in bank 2 with the stores, hold tables, text and code that only the main loop reads and runs, or the start before any store write (`firmware/include/bank2.h`); nothing is linked in sectors 12-15. A program or erase in bank 2 holds up the main loop (display, knobs, CAT, key-up), which waits for it in bank 1; interrupts run on from bank 1. Sectors 12-15 are not cacheable (MPU region 2), 8-11 are.
- **Calibration:** not in flash. The stock keeps it in UHSDR's config store on an I2C
  serial EEPROM (24xx class, probed by type at boot), one 16-bit value per UHSDR id:
  frequency reference (id 75), voltmeter (178), S-meter dBm offset (379), PA bias (7),
  RX/TX IQ gain and phase per band (17-20, 139-142, 168, 300-301, 358, 414-425), TX
  power per band at 5 W and full (97-131), SWR coupling per band (56-58, 91-96, 311-312),
  RTC (382). The ids match upstream 2.12.2. The flash dump can't show the values: an
  SWD read of the RAM cache (`0x2405d994`, 0x49A bytes) or of the EEPROM can.
- **Calibration read (ours, `firmware/eepromcal/`):** once, at boot, while our setting
  "calibration imported" (id 435) is unset. It reads the chip at 7-bit 0x54 on the PH7/PH8
  soft bus from address 0, 0x49A bytes in 32-byte write-then-read chunks with a two-byte
  address, the way every chip type the stock accepts is addressed. It takes the image only
  when byte 0 is a type the stock runs from (13, or 15-19) and byte 1 reads 0x00 (in use).
  73 calibration ids go into our flash store, each only inside the stock's range; the rest
  keep UHSDR's defaults. The stock's power ids keep UHSDR's band meanings: its band list
  starts at 160 m, and its descriptors point each id at the matching slot
  (`docs/reports/eeprom-import.md`). Nothing writes the chip.
- **Confirmed NOT fitted on this unit:** touchscreen (an `XPT2046` driver exists in the
  stock firmware's code but the physical controller isn't populated on this board);
  cellular modem (a Quectel AT-command driver exists in code, not fitted here). Feb 2026 photo set, another unit (board-photos-mic): a Quectel MC25 is fitted (`Microscope/img26022420-104.jpg`; the camera set also shows one, `Camera/PXL_20260225_033254029.jpg`, unit not known); on the test radio the line above stands, and an open-case photo of it would settle it (unknowns row 72).
- **Unconfirmed on this unit:** GPS/GNSS and the motion sensor (gps-trace, 29 Nov 2026).
  Motion sensor: soft I2C on PH7/PH8 (the expander bus), 7-bit 0x68; the stock reads
  WHO_AM_I and takes 0x71/0x73 as MPU-9250/9255 class, 0x68/0x69/0x98 as MPU-6050 class,
  with an AK8963-class magnetometer at 0x0C-0x0F (WIA 0x48) in bypass. GPS: USART2 RX
  PA3, UART4 TX PH13, 9600 8N1; PB5 (EXTI, rising) feeds the hop sync only, not the
  clock. Whether either module is fitted on this unit is not verified.
- **DMR voice** (corrected 9 Dec 2026, dmr-1 and dmr-static-2; `docs/dmr-design.md`): no
  vocoder chip on the main board; the add-on module's SCT3258 does DMR and dPMR with its
  vocoder on chip. The stock drives the SCT3258's 8-bit host port by bit-banging GPIOs, not
  a UART or other peripheral: data PH12-PH9 and PC12-PC9, select PH15, read/write PI0,
  strobe PG11, status PH14, reset PI10. It detects the module on PI9 (an input, apps-trace).
  At a DMR key-up the stock's frequency-set routine hands the key to the DMR stack and skips
  the BK4819 tune; with DMR on it sets bit 10 of the expander object at `0x24000B3C`
  (expander 7: the objects are 4 bytes apart). USART1 still carries a packet
  server's and debug replies (dmr-trace); PB9 and PB12's DMR role is not traced.
- **DMR module, fitted on this unit** (owner's photos, 30 Nov 2026, kept locally): a
  shielded board of its own, soldered to the main board by its edge pads. On it: an
  LQFP-64 marked "SCT3258TD" (Wuxi Sicomm's SCT3258 DMR and dPMR baseband with an
  on-chip vocoder: dmr-1, from the maker's datasheet); a TI QFN-32 marked "AIC3204" (likely a TLV320AIC3204
  codec, separate from the ADDAC one); a Beken QFN-32 marked "BK4819" (a single-chip FM
  transceiver, roughly 18-660 and 840-1300 MHz, the one in several low-cost handhelds; here
  likely the module's own receiver and low-level transmitter, which would make the module a
  complete DMR radio fed from "RX" and driving "DMR TX": a guess, owner's photo 30 Nov
  2026); a crystal oscillator (likely 26 MHz, the BK4819's usual reference; marking only
  partly read) and a small four-pad oscillator. A u.FL marked "RX" takes the receive signal
  in, and a u.FL lead runs from the module to `P3`, marked "DMR TX" on the main board,
  where "LO2=IF+FO" and "FO" are printed beside a small adjustable part (guess: a
  trimmer). So the module has its own RF and audio path; how the main board carries its
  TX output to the filters and PA is not traced.
- **Display** (stock, board-io): an ST7789V panel on SPI2, 320x240 landscape, RGB565.
  The stock image keeps UHSDR's display table (seven entries, parallel ones included) but
  starts only the `ST7789V SPI` entry; it does not probe the others. Device code 0x7789 is
  returned without reading the panel. Pins: SCK PI1, MISO PI2, MOSI PI3 (SPI2, AF5), select
  PD7 (active low, as OVI40 `LCD_CSA`), data/command PI8 (high for data), backlight PD2.
  Reset is expander 0 (U25, bus address 0x26) output bit 5 (high, wait 1 ms, low, wait 10 ms,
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
- **Keys** (stock, job keys): a six-line matrix, PD13, PH6, PB4, PB3, PE5, PE4 (lines
  0-5, table `0x080eb1cc`), scanned any-to-any by `0x0806dcfc`: each line in turn is made an
  output and driven low while the other five are read as inputs with pull-ups; low means
  pressed. Each ordered pair (driven, read) is its own key, so the keys have diodes: 28
  keys (PE5 and PE4 driven have no key on PD13). The key table `0x080eb220` gives each pair
  a code, a bit of a 32-bit map. Three keys have pins of their own, low when pressed: PC8
  (code 16), PB2 (code 3) and PG9 (code 10, shared with the PE4-PB4 key). The stock follows
  one key at a time, the lowest code: still down after 200 ticks it counts, a release before
  1500 ticks is a short press, 1500 ticks is a long press, sent while held (tick likely 1
  ms; the manual says about 0.5 s and 2 s). Names come from the stock's USB keyboard
  handler, which sends the same codes (likely): RF 0, PA 1, BAND 3, BW 4, right 6, left 7,
  AF 8, MENU 10, MODE 15, up 17, down 18; digits 0-9 are likely codes 19-28. Codes 2, 5, 9,
  11, 12, 14, 16, 29 and 30 are SPLIT, R/X, TUNE, A/B, NR, DSP, `.`, the encoder push and
  Power in an order not found. The hand mic supplied with this unit is a DTMF mic marked MH-48
  (the owner's photos, 2 Dec 2026, kept local): a 4x4 pad (digits with phone letters, `*`, `#`,
  A-D), a row P1-P4, UP and DWN on its top end, PTT on the side, and LOCK and LAMP marks
  pointing at its side switches (likely the mic's own key lock and key light). Its keys are read on ADC channels 7 and 10
  against thresholds and join the same map (t9-text, from the stock image): two resistor
  ladders, input 10 (PC0) the column and input 7 (PF8) the row, 12-bit readings (high,
  `0x0806db50`). Input 10 under 500 is the side pair: input 7 at 601-999 is mic code 21,
  1401-1799 code 22. Otherwise input 10 at 500-999, 1000-1799, 1800-2999 and 3000-4049 is
  column 1-4, input 7 under 300, 300-999, 1000-1999, 2000-2999 and 3000-3999 row 0-4, and
  the mic code is row x 4 + column (1-20); input 10 at 4050 or more, input 7 at 4000 or
  more, or a side reading out of its band is no key (code 23) (high). A table (in RAM,
  set from flash at start) turns mic codes 1-22 into panel codes 20, 21, 22, 3, 23, 24,
  25, 15, 26, 27, 28, 8, 14, 19, 11, 0, 4, 10, 7, 6, 17, 18, and the bit is set in the
  same two key maps the panel scan `0x0806dcfc` writes, so a mic key gives the panel's
  code and the same press, long-press and one-key-at-a-time handling, with no repeat
  (high). Names (likely: a 4x4 phone pad and a row of four, matched to the manual's
  list): 1 2 3 A / 4 5 6 B / 7 8 9 C / `*` 0 `#` D / P1-P4, then UP and DWN; so A BAND,
  B MODE, C AF, D RF, P1 BW, P2 MENU, P3 left, P4 right, UP up, DWN down, `*` code 14
  (TUNE) and `#` code 11 (NR/spectrum), and the digits are codes 19-28 (likely, was a
  guess). Not traced: what calls the read (no direct call found) and how a mic key's bit
  is cleared (the no-key path clears none). Our `firmware/keys/keys_map.c` holds the map
  with a confidence per key. PC9-PC12 with PH9-PH12 are an 8-bit bus switched between
  input and output by `0x0808f2a0` (read as one byte): not the keys, the DMR module's host
  port (dmr-1).
- **Interrupt inputs** (stock): EXTI lines 2 (PC2), 4 (PD4, both edges), 5 (PB5, rising),
  8 (PB8), 9 (PI9) and 10 (PG10: set up after PA10, so port G). The handler also asks about
  line 12, but no pin 12 is set up as an interrupt and nothing else arms the line, so PG12 is
  only the fan output (stock-376-rows-15-20-44-56 § 6, V3.7.6 static; `docs/pin-map.md` PG12 row,
  `docs/reports/image-review.md` item 3). Lines 2, 8 and 10 are the PTT and paddle
  candidates (board-chips); PD4's is the encoder (below); PB5's resets a timer counter and
  sends a command: it restarts the frequency-hopping pattern (dmr-trace; a GPS
  one-pulse-per-second input is a guess). TIM4 is the hop timer, its update rate the hop
  count per second (1-1000); TIM3 is the system tick.
- **Encoder** (stock, job keys; read 30 Nov 2026, job encoder-2): A on PD4 (EXTI 4, both
  edges), B on PD5, no timer. Each detent is one whole cycle of four states from the rest
  state A=1 B=1, 60-150 ms a detent by hand. Clockwise B falls first (11, 10, 00, 01, 11, as
  AB), counter-clockwise A does (the owner turned 5 detents clockwise, then 5 back, in
  `20261130T045128Z-watch-encoder`). At each A edge the stock's handler
  `0x0805ea84` compares the two: equal counts +1, different -1 (likely), so +2 a detent,
  B-first (clockwise) up. Ours (`firmware/keys` `keys_quad_feed`) is a full-state decoder fed by a
  1 kHz poll from SysTick: only single-bit steps move it, a two-bit jump is ignored, and
  it gives one step on reaching rest after the whole cycle one way, so bounce cancels and
  a turn back before rest gives nothing. The glue counts clockwise up, as the stock does.
  Its push switch is PG9, sending MENU's code 10 (read 30 Nov 2026: `watch --set
  keys`, a tap set bit 10 with PG9 low; a MENU hold set bit 10 with no PG9 change). Ours (job encoder): the same
  set-up, and at each A edge `firmware/keys` counts it; two edges per detent is a guess.
  The count stands in for the timer UHSDR reads its dial from. PD4 stays on the pin map's
  TX-side list, allowed only as this input.
- **To read by SWD with keys held** (no device run yet): hold each key and read GPIOx IDR
  with one matrix line driven low, or the stock's key map word at `0x2405d988` (bit =
  code). Expected: BAND sets bit 3 (PB2 low), MENU bit 10, MODE bit 15, BW bit 4, AF bit 8,
  RF bit 0, PA bit 1, the D-pad bits 6, 7, 17, 18, digit d bit 19 + d. Unknown, to name:
  bits 2, 5, 9, 11, 12, 14, 16 (PC8), 29, 30 (the encoder push is PG9, above; digits 0
  and 1 read as bits 19 and 20, 30 Nov 2026). PC8 is the Power key (held 3 s on a radio, 30 Nov 2026: `docs/reports/rx-power-run.md` row 8), and in V3.7.6 its long press runs the power-off routine (stock-376-rows-15-20-44-56 § 1, static).
- **Networking:** onboard Ethernet PHY + LwIP stack. Stock protocol: outbound TCP 8081
  (CAT control) and UDP 8000 (audio/IQ streaming).
- **USB:** USB-C is data-only (CDC-ACM serial + USB Audio composite) — does not power the
  radio. USB-A is host mode, for a firmware-update stick (FAT32, `FW-NEW.bin`, read only while
  the PB2 key is held at power-on; `docs/install.md`) and other peripherals (keyboard, encoder wheel).
  - USB-C device: OTG_FS on PA11/PA12 (AF10), internal full-speed PHY, no ULPI. One composite
    device: CDC-ACM (the CAT port) and UAC1 audio, 48 kHz 16-bit stereo each way. The stock
    shows VID 0x5680, PID 0x5740 and its own strings; the layout and formats are UHSDR's.
    The baud rate set by the PC is stored and ignored. Our firmware takes the ids and strings
    from `firmware/usbid/`, by model (`docs/reports/usb-trace.md`, `docs/reports/usb-glue.md`).
    In our firmware the CDC port carries both protocols, the stock CAT (A5 A5) and the open
    protocol (C3 5A, `docs/protocol.md`), sorted per packet (`docs/reports/oproto-usb.md`).
  - USB-A host: OTG_HS on its internal full-speed PHY, PB14/PB15 (AF12).
- **Power:** the battery, or the DC input: 9 to 18 V, 6 A for full power (the manual, p. 9-10,
  `docs/stock-firmware.md`; the second maintainer's radio runs from a 12.0 V bench supply on it).
  The separate 5.5x2.5 mm charging jack (16.8 V, 3 A, original charger only) recharges the
  battery: neither it nor USB powers the radio without a battery fitted.
- **Chips** (from the stock image, tool `tools/boardchips/`; report `docs/reports/board-chips.md`):

  | chip | bus | evidence | conf. | marking to look for |
  |---|---|---|---|---|
  | Beken BK4819 FM/AM transceiver | SPI2, select PB13 | 24-bit writes (8-bit register, 16-bit value), never read: soft reset 0x8000 to register 0, then its start-up (0x37 0x1D0F, a PA write to 0x36, AGC table 0x10-0x14, ending with the receive-on 0x30 0xBFF1; no transmit bit in 0x30), frequency in 0x38/0x39 in transmit only (see "BK4819" below) | two | `BK4819` |
  | 16-bit I2C GPIO expanders, eight (PCA9555 or TCA9555 class) | soft I2C on PH7/PH8 | 16-bit writes to registers 2, 4 and 6 (output, polarity, direction) with a cached copy; eight objects whose start-up data holds addresses 0x40-0x4E; drive the power-on path and most likely band, filter and PA switching | two (type and addresses, expander-bus) | `PCA9555`, `TCA9555`, `TCA6416`, `XL9555` |
  | 25-series SPI NOR flash | SPI2, select PG3 | commands 06, 03, 02, 20 (4 KB erase), 35 (status 2) | two | `W25Q`, `GD25Q` |
  | XPT2046 touch controller (not fitted on this unit) | SPI2, select from a variable | 7-byte read 91 00 D1 00 90 00 00; SPI2 slowed to / 32 for it; driver name in the image | two | `XPT2046` |
  | 3-axis accelerometer (LIS3DH or LSM303 class) | soft I2C, address 0x32 | register 0x20 set to 0x37, 0x23 to 0 | one | `LIS3DH`, `LSM303` |
  | unknown fractional-N synthesizer, the receive LO (spi4-pll) | SPI4, select PB10 | 24-bit words, MSB first, register number in bits 0-3; 88 MHz comparison, 12-bit modulus plus a 12-bit second fraction, VCO about 1.3-5.3 GHz, a one-hot output path field, a gain register (R1). Not Si4112/Si4133 (integer-N), ADF41xx, LMX257x/LMX259x, ADF435x or MAX287x (word layouts differ) | low | any part beside PB10's trace and a VCO; `docs/reports/spi4-pll.md` |
  | Si5351-class clock synthesizer | soft I2C on PH7/PH8 (the expander bus), write address 0xC0 (7-bit 0x60); the stock's wrappers would use I2C3 only if a handle held it, and none does | 26 MHz crystal in the arithmetic (a RAM copy, default 26 000 000); CLK0 26 MHz and CLK1 22 MHz from start-up; register 3 0xFC (CLK0, CLK1 on) in receive, 0xFA (CLK0, CLK2 on) in transmit with CLK2 at 4x the TX IF setting; CLK0 and CLK1 on PLL B at 32 x 26 = 832 MHz (/32 and 37 + 9/11, exact), drive codes 2 and 3; CLK2 on PLL A with a fractional multisynth up to 100 MHz, integer /6 and /4 above. Not the receive LO: the fork holds the receive state from start-up and never retunes it (synth, synth-match) | two (address and register map) | `Si5351`, `MS5351` |
  | RDA5807-class broadcast FM receiver | soft I2C on PH7/PH8, write address 0x22 (7-bit 0x11, random access; the image also has a driver for 0x10, sequential access) | 8-bit register, 16-bit value MSB first: register 2 0x0002 (soft reset), 0xC001 (audio on, enable), 0 (off), bit 9 (seek up); register 3 channel, tune bit 4, band bits 2-3 (87, 76, 76, 50 MHz bases), spacing bits 0-1 (100, 200, 50 kHz); reads of 0x0A and 0x0B (status, signal); the FM radio app (synth) | two | `RDA5807`, `RDA5807M`, `RDA5807FP` |
  | unknown device | SPI2, select PD6 | one 1-byte register read (0x12, sent with bit 7 clear) | guess | - |
  | one stereo ADC and DAC (ADDAC section, a QFN) | SAI2, slave to the MCU's clocks; control on the soft I2C bus (PH7/PH8), write address 0x34 (audio-out) | MCLK 12.288 MHz (256 fs), 32-bit I2S slots (audio-sai). The stock runs UHSDR's mcHF WM8731 driver on it: reset (register 15), active (9), power (6), path (4), DAC mute (5), left and right headphone volume (2, 3), each a 7-bit register and 9-bit value through the I2C wrapper at `0x0806d974`, which takes the soft bus as no handle holds I2C3 (audio-out, two anchors: the wrapper's address and byte layout, the register map) | WM8731-class codec (audio-out; whether a chip answers at 0x34 needs a device read) | `PCM30`, `AK455`, `AK4558`, `CS4270`, `WM87`, `ES7` |
- **Broadcast FM audio** (stock, `docs/reports/radio-trace.md`, medium): opening RADIO sets
  expander 0 bit 14 low and bit 10 high, and selects the FM source on expander 5 (bit 9 or 13,
  chosen by a board variant byte; both low is the receiver); closing reverses them and powers the
  chip down. Guess: bit 14 enables the receiver's audio, bit 10 the FM chip's. The SAI stream is
  never muted. Expander 5's low nibble takes a code on every RX, TX or RADIO change.
  The stock holds expander 0 bit 14 high in receive on every band (SWD, seven tune reads); our
  images held it low and were silent (`docs/reports/panel-diag-run.md`); ours sets it at start-up.
- **Broadcast FM, ours** (`firmware/fmchip`, `docs/reports/broadcast-fm.md`): random access at 7-bit 0x11 only, the id (00h, 0x58 in the high byte) read first, soft reset, then 02h 0xC001, 04h 0x0200, 05h 0x8880 plus the volume; band 87.5-108 MHz at 100 kHz, tune and seek ended on STC polled from the main loop; 02h = 0 on close. Expander 5's low nibble is left at its receive value.
- **Clocks** (stock, `tools/boardchips/boardchips.py`): HSE 16 MHz, bypass (an external oscillator,
  not a crystal), the same `HSE_VALUE` as OVI40. PLL1 M8 N400 P2 Q2 R2: SYSCLK 400 MHz, HCLK
  200 MHz, all APB buses 100 MHz, flash latency 3 (OVI40 2). PLL2 M10 N192 P25 Q100 R2: P 12.288
  MHz for SAI1 and SAI2/3 (256 x 48 kHz). PLL3 M16 N192 P3 Q4 R2: P 64 MHz for SPI1-3 (OVI40 P2,
  96 MHz), Q 48 MHz for USB, SPI4/5 and USART1/6, R 96 MHz for the ADCs. I2C1-3 APB1, I2C4 HSI.
  ETH runs from the RMII reference clock (pin PA1), no kernel clock mux. Everything else matches
  our OVI40 build.
- **Audio and IQ stream** (stock, audio-sai): one stereo stream on SAI2, 48 kHz, nothing on
  SAI1 or SAI3. The stock keeps UHSDR's single-codec buffer scheme (as on the mcHF): the
  stream carries IQ in and, on the way out, audio in receive and IQ in transmit.

  | | SAI2 block A | SAI2 block B |
  |---|---|---|
  | role (conf.) | out: speaker audio in RX, IQ in TX (guess); left slot to the codec's left headphone output (register 2, SVOL: the speaker), right slot to its right one (register 3, HVOL: the front handset) (audio-out, one) | in: IQ in RX, the mic path in TX (guess) |
  | mode | master transmitter, MCLK on, divider 1 (two) | slave receiver, synchronous to A (two) |
  | format | I2S: free protocol, FS = channel, active low, one bit early; 32-bit data, 32-bit slots, 2 slots, 64-bit frame; data out on the falling edge (two) | same, sampled on the rising edge (two) |
  | clocks | MCLK 12.288 MHz, SCK 3.072 MHz, FS 48 kHz (two) | from A (two) |
  | pins | PI4 MCLK, PI5 SCK, PI6 SD, PI7 FS, AF10 (two) | PA0 SD, AF10 (two) |
  | DMA | DMA2 stream 6, request SAI2_A, memory to peripheral (two) | DMA2 stream 2, request SAI2_B, peripheral to memory (two) |
  | DMA set-up | circular, FIFO full, single bursts, low priority; halfword at init, word before the start (two) | same (two) |
  | buffer | 64 frames (128 words) at `0x30000300`, two halves of 32 (two) | 64 frames at `0x30000500` (two) |

  Start-up: both blocks set up 16-bit, then switched to 32-bit with word DMA; receive DMA
  started before transmit. Only block B's callbacks do work: the half callback hands the
  first 32 frames to the DSP, the full one the second 32, with the output written to the
  same half of A's buffer (two). Codec control: a WM8731-class register set at 0x34 on the soft I2C bus (audio-out; earlier "none" missed the wrapper). Mute, power and
  amplifier bits: not traced (unknown). The stock image still holds UHSDR's OVI40 SAI1 pin
  and DMA set-up (PD6, PF6-PF9, DMA2 streams 0 and 1), but no SAI1 handle is ever set up,
  so it never runs (two).
  Our firmware (codec-bus): UHSDR's mcHF WM8731 driver, each write two bytes to 7-bit 0x1A
  through the expander glue's softi2c handle (firmware/codec), so the EEPROM rule covers it;
  start-up reset, line in 0x1F, path 0x12, DAC unmuted, power 0x62, I2S 32-bit slave 0x0E,
  256 fs 48 kHz, active; register 2 the speaker volume, 3 the handset (line out, muted in TX
  by UHSDR's rule); no register reads, a shadow instead; a missing ACK counted, no retry.
- **Power** (stock): PC13 is the power hold, set high early in `main` and cleared by the
  shutdown routine, with two expander outputs switched beside it. Battery voltage is ADC1
  input 3 on PA6, as UHSDR's supply sense, through a 21:1 divider on a 2.5 V reference (full
  scale 52.5 V; adc-meters). ADC1 input 9 (PB0) is the PA temperature: a 10 kohm NTC (B 3435)
  to ground with 2 kohm up to the reference. ADC3 input 1 (the analog-only pad PC3_C) is
  forward power and input 2 (PF9) reflected, read on UHSDR's mcHF bridge curve; inputs 7
  (PF8) and 10 (PC0) are the hand mic's keys. Every read is one software-started 12-bit
  conversion, 1.5-cycle sampling, no DMA. The power
  button is PC8 (OVI40 `POWER_DOWN`, here an input), read in the polling function above;
  its long press ends in the cut, PC13 last (`docs/reports/power-trace.md` § 1). The manual's hold time is 3 s. Off is the MCU without power:
  the ST-Link does not power it, and SWD gets no answer from a radio the stock turned off
  (the owner, 30 Nov 2026). Ours driving PC13 low left the rail on (SWD answered 60 s after
  the release, `docs/reports/rx-power-run.md` B), so PC13 alone does not cut it. The
  stock's cut (`docs/reports/power-trace.md`, high): after the message, the settings save
  and a 1 s wait, interrupts off, the clock back on HSI, exp 0 bit 3 low, PB9 and PD2 low,
  exp 2 bit 5 high and bit 6 low, PC13 low last, then a spin; ours follows that order
  (fork `power-fix`), with the expander step before interrupts go off.
- **Peripheral map** (STM32H743 IRQ/peripheral assignments, from the stock firmware):

  | peripheral | use |
  |---|---|
  | SAI1, SAI3 | unused: no handle is set up (audio-sai) |
  | SAI2 | the one stereo stream: IQ in, audio or IQ out (Audio and IQ stream above) |
  | SPI2 | shared bus, 8-bit, mode 0, kernel clock / 4: BK4819 (select PB13), SPI NOR flash (PG3), XPT2046 touch, one more device (PD6); chips table below |
  | SPI3, SPI6 | clocks enabled by the shared SPI setup, but no handle, no transfers: unused |
  | SPI4 | master, transmit only on one line, 8-bit, mode 0, MSB first, software select, kernel clock / 16 (3 MHz): the receive LO, 24-bit words, select PB10; nothing else uses SPI4 (spi4-pll) |
  | soft I2C | bit-banged on PH7/PH8: eight 16-bit GPIO expanders and an accelerometer |
  | ADC1 | battery voltage (input 3, PA6), PA temperature (input 9, PB0) (adc-meters) |
  | ADC2 | unused by the stock |
  | ADC3 | forward power (input 1, PC3_C), reflected (input 2, PF9), the hand mic's keys (inputs 7 and 10) |
  | DMA2D | TFT framebuffer (real framebuffer, not a character LCD) |
  | ETH | wired Ethernet |
  | OTG_FS / OTG_HS | USB-C device / USB-A host, as above |
  | USART1/2/3, UART4/7 | CAT/console, Bluetooth AT-command module, GPS/GNSS (if
    fitted), DMR module (if fitted) — exact assignment per-unit, not yet pinned down |

- **RF switching** (stock image, rf-switch job; static reading only, every TX-side item to
  be confirmed by SWD before our firmware drives it). Expanders are numbered 0-7 for
  addresses 0x40-0x4E; their cached objects sit at `0x24000b20 + 4 x number`. The bytes
  "variant A" (`0x2405d3a0 + 0x5cf`) and "variant B" (`+0x5a2`, values 0-6) pick between
  two sets of tables and wirings (sources under "Variant bytes" below).
- **Variant bytes** (stock image, rx-switch job; static reading). Variant A (`+0x5cf`) is
  a saved setting (id 485, default 1), but the start-up (`0x0806d250`, after the
  expander start-up) overwrites it from a direct read (`0x0806cd4c`) of bus address 0x4C input port 0
  (8-bit; 7-bit 0x26: object 0, our row 0, expander-audit),
  bits 6-7: 0 gives A 2, 1 gives 3, 2 gives 1, 3 keeps the saved value (two anchors:
  the read and the stores). On row 0 those two pins are inputs (configuration 0x00C0), so
  the read is a real level (an earlier reading took the wrong chip; whether HW_VERSION
  straps sit on those pins is not traced). Variant B (`+0x5a2`) is the model identity: a
  saved setting (id 63, default 0, 0-8), the menu beside the brand names, and CAT
  command 0x67 sets it from its data byte, clamped to 0-7 (two anchors). Index 6 is
  likely PMR-171 (guess, from the name order). The override byte `+0x5bd` is the region
  setting (id 34, default 3): 0 ALL, 1-3 ITU regions 1-3, 4 AIR; CAT command 0x54 sets it,
  clamped to 0-4 (two anchors). Which inputs read the straps is still not traced.
  Ours: 0x54 sets the menu's Region in these numbers (0-3; 4 AIR is refused, Canada and the US read back as 2), never during TX (`docs/reports/settings-link.md`).
- **RF path** (from the frequency-set routine `0x08046fd4`): below 108 MHz the low-pass
  relays on expander 3 are switched; every frequency up to 700 MHz selects a pattern on
  the band-pass/path bank, expander 7 bits 0-9. Tuned parts called from the same routine:
  the Si5351-class synthesizer (`0x0804537c`), and, on a branch taken on the flag bytes
  `0x2405e1ec` and `0x24016f8c`, the SPI4 PLL (`0x0806bed4`) followed by a timed sequence
  on expander 4 (`0x0806bc70`). One anchor. The expander 4 step has no delays: a 2-bit band code on
  pins 9-10 from its own range table (upper edges 12, 30, 60, 108, 240, 960 MHz, the last
  range from 960 MHz up), a second code on pins 12-11 below 60 MHz and on pins 3-2 from
  60 MHz up; codes 1 and 2 swap when variant A is 2 or 3. Then pins 15, 7, 8 at 0, 1, 0
  or 1, 0, 1 by a two-value setting the stock shows as "A" and "B" (A gives 0, 1, 0), not
  by transmit: the step's second argument is that setting, and TX passes it unchanged
  (exp4-setting; what A and B select is not known). Our image holds A.
- **Setting A/B** (exp4-setting, static reading): item 4 of a five-item panel turned by a
  knob, wrap-around 0-1; with B the panel's level item runs 0-48 instead of 0-100. Saved
  with the settings and also set by a remote command. On this unit, read it over SWD: the
  live byte `0x2405d3bf` (0 A, 1 B) and its saved copy `0x30000fdd`, in receive and in
  transmit.
- **Synthesizers per range** (synth job, static reading of `0x08046fd4`; one anchor unless
  marked). The third argument is the TX state (the PTT handler passes it; the others pass
  the stored one). Receive, every frequency: the Si5351 goes to its receive state (CLK0
  and CLK1 on, CLK2 off, CLK1 set to 22 MHz), then the SPI4 PLL is tuned to the dial
  frequency (plus a mode offset for one mode and the RIT, `0x08046d3c`), then the BK4819
  gets its receive-on writes (0x37 0x1F0F, 0x30 0 then 0xBFF1) but no frequency. Whether
  the SPI4 PLL adds an IF: it does, 132 MHz below 64 MHz (see SPI4 PLL below). Transmit outside FM, or
  FM up to 17 MHz: the Si5351 goes to its transmit state, CLK2 = 4 x (the TX IF setting
  plus a mode offset), the BK4819's audio path is muted (0x50 0xBB20) and the BK4819 is
  tuned to dial + TX IF. FM above 17 MHz: no IF, the BK4819 is tuned to the dial
  frequency with audio on (0x50 0x3B20). So the HF transmit chain reads as a 4x quadrature
  exciter at the IF mixed with the BK4819's carrier at dial + IF (guess, from the
  arithmetic only). The TX IF setting (settings `+0x4c`, a 32-bit word) is in Hz: the menu
  steps it by a step setting and clamps it to 45 000 000 - 200 000 000, and both its reset
  key and a settings-reset routine store 45 000 000, so the default is 45 MHz (two anchors
  for the unit and range, one for the default). The mode offset (`0x08032fd4`) comes from
  settings `+0x1f8`: 1, 2, 3, 4 give +6, -6, +12, -12 kHz, anything else 0; it is left out
  for two modes (`0x0804552c`). `+0x1f8` is store id 174, the RX/TX frequency translation (stock-376-rows-15-20-44-56 § 2; V3.7.6 static, name inferred). The flag `0x24016f8c` (set from three bytes at `0x2400dd04`) skips both Si5351
  steps; those bytes are the CAT 0x49 FHSS block's +0 (on), +8 and +0x14 (stock-376-rows-15-20-44-56 § 3); who writes +8 and +0x14 is not traced.
- **Reading the Si5351 back** (one radio, 23 Dec 2026): the FM broadcast chip answers at 7-bit 0x60 too, so a plain
  read is the AND of both. The first byte of a read came back ANDed with the register number sent, the second with the
  first value byte of the last write to 0x60 (0xFC then), bytes 2 to 5 nearly always 0. From byte 6 on the FM chip sends
  0x58, 0x04 over and over (0x58 is the id our FM code checks for), so bits 6, 4 and 3 of an even register and bit 2 of an
  odd one show there: all 253 known bytes in each copy of the record fit. A 1 in a read is always the Si5351's own; a 0 may
  be the FM chip's. An acknowledge at 0x60 can be the FM chip's alone.
  Read that way, 20 to 23 held 0x80 where AN619 prints 0x00, and 2 had bit 1 set. Register 0 read 0x10 in all 6 such places
  of the second copy, bit 6 showing: **PLL B was locked in that record** (saved 15:15 UTC), with the radio quiet. PLL A's lock
  (bit 5) doesn't show there. The start (`firmware/si5351/si5351_regs.h`)
  writes 0xFF to register 3 first, then reads each register as a second byte: tested on a computer, not on a radio.
- **Crystal load** (static reading of the stock): its start sets register 183 to 8 pF; AN619's power-on value is 10 pF.
  Ours leaves it as it is and shows it in `run.py diag`.
- **Si5351 output rule** (`0x08045188`, CLK2): the R divider is /64 up to 500 kHz and /8
  up to 4 MHz; above 270 MHz the output is a third of the asked value and above 810 MHz a
  fifth (so the 4x IF of a 200 MHz setting is asked as 266.7 MHz, a third of 800 MHz; the synth job's 160 MHz was wrong). The PLL is reset when
  the divider mode changes. Two anchors.
- **BK4819** (SPI2, select PB13; bk4819 job, static reading, one anchor unless marked).
  Write `0x0805f2b4`: register byte, then the value high byte and low byte, one 3-byte
  transfer with the select low; nothing else lowers PB13. The stock never reads the chip:
  its read routine returns 0 without a transfer, so the S-meter, squelch and tone
  detection don't come from the BK4819 (two anchors). Start-up `0x0805f700`: soft reset,
  10 ms, then fixed values to 0x37, 0x36 (PA), the AGC registers 0x10-0x14, 0x49, 0x7B,
  then 0x10, 0x7D, 0x48, 0x1F, 0x3E, 0x19, 0x29, 0x50 (TX audio mute), then the receive-on.
  Receive-on `0x0805f5e8`: 0x37 0x1F0F, 0x30 0, 0x30 0xBFF1 (receive bits only). Transmit-on
  `0x0805f4ec`: the PA write, 0x37 0x1D0F, then deviation (0x40), bandwidth (0x43), 150 ms,
  and 0x30 0xC1FE (FM) or 0xC0FA (else), which set the TX DSP, PA gain and, for FM, mic ADC
  bits. The PA write `0x0805f2e8` (0x36, PA enable bit 7 and bias 0xFF) goes out at start-up
  and on power changes, in receive too. Sub-tone 0x51/0x07 is sent only in FM transmit.
  In its own FM it hardly hears what the codec sends, which is I/Q and not sound: a packet gave about 30 Hz of deviation
  and USB sound 15 (@aramder's bench, 28.5 MHz, 25 Dec 2026). What its audio input is wired to is not known
  (`docs/reports/packet-bench-2.md`).
  Role in receive: switched on but never tuned; where its audio goes is unknown; our guess
  is none. Ours (`firmware/bk4819`) sends the start-up without the PA write and the
  receive-on after each SPI4 tune, refuses 0x30 with bits 1-3 and 0x36 with any value but
  0, and sends no frequency.
- **BK4819 frequency** (`0x0805f580`): value x (1 + c / 10^7) with c a calibration in
  0.1 ppm (setting `+0x5dc`), divided by 10 (10 Hz units), low 16 bits to 0x38, the rest to
  0x39. Its only caller is the frequency set, at two sites, both transmit (above), and it
  ends by calling the BK4819 transmit-on, so the stock never tunes the BK4819 in receive
  (bk4819 job). Two anchors.
- **Low-pass filters** (TX side, expander 3), table `0x080e60e0` (variant A above 1) or
  `0x080e6120` (else): upper edges 2.7, 4.6, 8, 15, 22, 30, 70 (variant A above 1 only)
  and 108 MHz, eight relay settings 0-7 (the 30-108 MHz range shares setting 6 when the
  70 MHz entry is absent). Above 108 MHz the low-pass relays are left as they were. Each
  setting pulses four latching-relay coils: coils 11 and 9 for settings 0-3, 10 and 8 for
  4-7, then one coil of 2/3 and one of 0/1 (settings 0-3) or of 6/7 and 4/5 (4-7):
  settings 0-7 end on 2,0 / 3,0 / 3,1 / 2,1 / 6,4 / 7,4 / 7,5 / 6,5. Sequence (two
  anchors): bit 10 set first and never cleared after; per coil, bits 12-15 written one
  bit at a time, bit 11 low, a 10-tick wait on the HAL tick (10 to 11 ms), bit 11 high;
  no wait between coils. Bit 10 and bit 11 are both low after the start-up, so bit 10
  reads as the coil driver's enable and bit 11 as an active-low strobe (guess). The
  stock pulses only when the table entry differs from the last one it pulsed, and does
  the same for the band-pass bank and exp 3 bits 2-3. Ours (`firmware/rfpath`) writes
  the coil number, bit 10 and bit 11 high in one write, so no coil is driven while the
  number changes, and pulses after any failed or unknown state.
- **Band-pass/path bank** (expander 7, bits 0-9 written, bits 10-15 kept), first entry
  whose upper edge is above the frequency; no match (above 700 MHz) falls back to entry 0:

  | below MHz | 2.7 | 4 | 6 | 9 | 16 | 24 | 45 | 108 | 219 | 230 | 330 | 480 | 700 |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|---|
  | variant A above 1 (`0x080e5fd0`) | 040 | 020 | 0B0 | 0D0 | 141 | 121 | 1B1 | 1D1 | 342 | 342 | 3D2 | 322 | 3B2 |
  | else (`0x080e6058`) | 080 | 010 | 070 | 0E0 | 281 | 211 | 271 | 2E1 | 382 | 103 | 3E2 | 312 | 372 |

  Patterns in hex. Bits 0-1 give the path (0 below 9 MHz, 1 for 9-108 MHz, 2 or 3 above),
  bits 4-7 a filter code (the two tables differ by swapping bits 4/5 and 6/7, a wiring
  change), bits 8-9 the bank. Entries above 108 MHz also set bit 3 (variant A 0-2) or bit
  13 (above 2); the stock sets bit 13 but never clears it (ours clears it below 108 MHz).
  Overrides replace the entry, in this order (rx-switch job, two anchors): model 0 with
  region AIR and the flag `0x2405e1ec + 1` clear, 225-275 MHz entry 7; models 3-6, 74-108
  MHz entry 9; region ALL or AIR or models 3-5, when that flag is set or the mode byte
  `+0xb3` is 5 with `+0x1e6` bit 1 clear, 108-230 MHz entry 9, 230-330 entry 10, above 330
  entry 12; else the table, with variant A above 1 turning 219-320 MHz into entry 12.
  Exp 3 bit 2 is high above 74 MHz (A above 1) or from 70 MHz, bits 2-3 not written at
  all for models 0-2 with A 1.
- **Tuner relays** (tuner job, static reading of the stock). The tuner is 20 latching relays
  behind expanders 5 and 6, the two the start-up log names AT_U8 and AT_U3 (high: the
  exp 5 and 6 rows below are the tuner's coil drivers). Each relay has two coil codes
  (code and code + 1, one per position) on one of exp 6's three 4-bit groups: relays 0-3
  on bits 0-3, 4-11 on bits 4-7, 12-19 on bits 8-11, each group latched by its exp 5 or
  exp 6 strobe (high). A write pulses only the relays whose wanted position differs from
  the last one latched, with 5 ms before the batch and 10 ms after each pulse; bypass and
  a tune's start clear the latched copy, so every relay is pulsed to a known position
  (high). The stock's relay table gives relays 4-11 the values 160, 200, 260, 320, 620,
  1100, 2100, 4000 and relays 12-19 the values 15, 25, 45, 88, 155, 330, 660, 1200; relays
  0-3 have none. Guess: 4-11 the series inductors in nH (about 8.9 uH in all), 12-19 the
  shunt capacitors in pF (about 2.5 nF in all), 0-3 the network's configuration. The
  configuration has four patterns of relays 0-3 (0 0 1 0, 1 1 1 0, 1 1 1 1, 1 1 0 0); they
  are the latched copy it starts from, and the wanted positions are their inverse (1 1 0 1,
  0 0 0 1, 0 0 0 0, 0 0 1 1; hw-static-2, `docs/hardware-unknowns.md` row 45, high).
  Bypass and start-up use the first (high). Which of the others puts the capacitors on the
  antenna side and which on the radio side: not read (guess: the second and fourth).
  Start-up pulses all 20 relays once: relays 0-3 to 1 1 0 1, relays 4-19 to 0 (row 45,
  high). Confirm by SWD.
- **Exp 6: source latch and tuner coils share it** (tuner-4, static reading of the stock).
  One writer moves the tuner: for each relay whose wanted position differs from the latched
  copy, it puts a coil code in that relay's group and waits 10 ms (5 ms before the batch),
  then copies the wanted positions into the latched copy (high). Group 0 (relays 0-3): exp 6
  bit 12 high, code in bits 0-3, exp 5 bit 14 low, 10 ms, bit 14 high, exp 6 bit 12 high (high). Group 2 (12-19):
  exp 6 bit 14 high, code in bits 8-11, exp 5 bit 10 low, 10 ms, bit 10 high (high). Group 1
  (4-11): exp 6 bit 13 high, code in bits 4-7, exp 5 bit 10 low, bit 13 low; bit 10 stays low
  until the next group-2 pulse (high for the writes, guess for the effect). Nothing puts a
  group's earlier code back after a pulse (high). Polarity: groups 0 and 2 take the table's
  code for position 0 and code + 1 for position 1; group 1 the reverse (high: read from the
  writer's code, row 45). The receive/TX source state pulses group 0 through the same strobe:
  code 5 on its first case (held, strobe left low, while the tuner state is 2, a tune, unless a
  setting is 1), code 6 then code 4 on the other three (high for the writes). Relays 0-3's
  codes in the table are 0/1, 10/11, 8/9 and 14/15 (row 45, high), so codes 4-7 are none of
  them, and the earlier guess that relays 2 and 3 are the path's own relays does not fit;
  what codes 4-7 in group 0 drive is not known. The receive codes 4, 0xB, 0xA are
  the last codes written, likely idle while the strobes are high; whether a strobe low drives
  the coil (enable) or latches it (edge) is not settled (guess: enable, since every relay has
  two codes and a group of 8 has no spare one). Exp 5 bits 9 and 13: the source code only.
  Our firmware: the tuner glue writes the relays when built with `PMR171_TUNER_RELAYS`,
  which `tools/build-uhsdr.sh` sets for firmware-pmr171 (since #133; no relay has been seen
  to move on a radio yet). Built without it, the glue writes neither exp 5 nor exp 6 after
  start-up, and no tune starts. Start-up runs the stock's relay sequence once (tuner-start,
  row 45): 5 ms, group 0 codes 1, 11, 8, 15, 5 ms, group 1 codes 1, 3, 5, 7, 13, 15, 9, 11,
  group 2 codes 0, 2, 4, 6, 12, 14, 8, 10, 10 ms after each, then group 0 codes 6 and 4 and
  exp 5 bits 9 and 13 low; it ends at the receive levels above. Confirm by SWD before
  turning the relay writes on.
- **Expander output bits** (functions with one anchor unless noted):
  Expanders are numbered as the stock's objects in memory; their 7-bit bus addresses, read
  from the running stock (`panel-diag-run.md`), are 0x26, 0x25, 0x22, 0x23, 0x24, 0x20,
  0x21 and 0x27 for 0-7.

  | exp | bits | function | conf. |
  |---|---|---|---|
  | 0 | 2 | switched with exp 7 bit 15 by `0x0806cd60` (off, on, exp 7 only) from frequency set: not traced | one |
  | 0 | 3 | set and cleared by `0x0806d21c` (mode 1 sets it, 2 clears it; mode 0 writes the high byte of exp 0 instead): cleared at start-up and power-off, set when SVOL is 4 or less or HVOL 65 or less (rx-panels), also by the loop at `0x0806d374` on `ts+0x5d7`; not in the codec's TX/RX switch (`0x080361d4`), other TX callers not checked. A speaker amplifier gain or shutdown pin (guess, audio-out). A collaborator's unit (measured): a relay clicks on each toggle and receive I/Q falls from 1200-2100 to about 13 rms with it cleared, so a front-end RX/TX relay there; the squelch writer above fits a speaker line better, so one reading is wrong. Settles it: UR 74 | one |
  | 0 | 5 | display reset (board-io) | two |
  | 0 | 8, 9, 10, 11, 14, 15 | six lines, one per index 1, 4, 2, 3, 0, 5 of `0x0806d418(index, on)`, 22 call sites; indexes 0, 1, 4 also set exp 2 bits 11-13 to 1,1,0 / 0,0,0 / 1,0,1. Guess: RX options (preamp, attenuator, IF filter) | guess |
  | 1 | 2, 3, 7 | `0x0805eec8`, reached from the PTT handler: not traced | - |
  | 1 | 14 | follows the setting byte `+0x24c` (`0x0806ccf8`): not traced | - |
  | 2 | 1-4 | VHF/UHF TX-side select (`0x0806cfc4`): bit 3 high up to 174 MHz, bit 4 above; both cleared on unkey. Variant B 3: a 4-bit code on bits 2, 1, 4, 3 (71-134 MHz 0xA, 135-174 9, 175-299 5, 300 up 6). Confirm by SWD before driving. On a collaborator's unit bits 3 and 4 also alternate in receive across a frequency sweep (measured), read there as a receive filter A/B; both may hold (UR 75) | one |
  | 2 | 5, 6 | switched with the PC13 power hold (`0x0806cd24`) | one |
  | 2 | 7 | cleared by `0x0805fe94`, set in a start-up path (`0x0806d8a0`): not traced | - |
  | 3 | 2, 3 | bit 2 high from 70 MHz (variant A 1) or above 74 MHz: HF / VHF-UHF path or antenna (guess); bit 3 high when the frequency set calls with 3, low from `0x080462a0`. Confirm by SWD | one |
  | 3 | 10 | set before each low-pass change: relay driver enable (guess) | guess |
  | 3 | 11-15 | low-pass latching relays: bits 12-15 a coil number 0-11, bit 11 a strobe (low, short delay, high). Confirm by SWD | two |
  | 4 | 2, 3, 7-12, 15 | `0x0806bc70`, beside the SPI4 PLL write, no delays: 9-10 a band code from its own range table, 12-11 a second code below 60 MHz and 3-2 from 60 MHz up (each range writes only its own pair; 3-2 are 0 0 for 60-108 MHz, 1 1 for 108-240, code 1 for 240-960, code 2 from 960, codes swapped on variant A 2 and 3; exp4-range), 7 high and 8, 15 low with setting A, the reverse with B (exp4-setting; TX-side in our image, refused) | likely |
  | 5 | 9, 10, 13, 14 | 10 and 14 latch strobes for exp 6's codes, high at rest, pulsed low on each change (`0x0805cbb4`-`0x0805cc70`); 9 and 13 a 2-bit source code, 0 0 for the receiver (`0x0805cce8`); all written by the source state (`0x0805ccc4`), the PTT handler included (expander-audit) | two |
  | 6 | 0-14 | three 4-bit codes: 0-3 latched by exp 5 bit 14, 8-11 by exp 5 bit 10, 4-7 written with bit 13 high; 12 and 14 set high before each write. Receive codes 4, 0xB, 0xA (expander-audit) | two |
  | 7 | 0-9, 13 | band-pass/path bank above | two |
  | 7 | 10, 11, 12 | written by the frequency-set routine itself: not traced | - |
  | 7 | 15 | with exp 0 bit 2 | one |

  A collaborating project's roles for the same eight objects (their unit, V3.7.2; `docs/reports/fw-re-intake.md` #10-#17; each to be checked on ours): exp 0 bit 2 SDR/FM mode and bits 8-15 SDR RF switches; exp 1 bits 2, 7, 3 the selects of the three SN74CBT3251s, 7 from boot on (measured); exp 2 bit 6 set in every mode and bit 5 never written (measured); exp 3 an HF preselector; exp 4 bit 7 preamp, bit 8 attenuator, bit 15 antenna relay, 1 in TX; exp 5 a diversity filter and exp 6 a parallel bus to the tuner (static, against our tuner relays). Where they differ from the table, both stand until a read on this unit (UR 73-76).

- **Expander bus** (stock image, expander-bus job; static reading). PH7 is SCL and PH8 is
  SDA: only pin 8's mode bits are switched between output and input, around each ACK and
  each read (two anchors). The stock sets both up as push-pull outputs with the pull-up on
  and turns SDA into an input to read it. SCL is read once, with SDA, before the probe's
  START; there is no clock stretching. Every half bit is a 4-unit wait on a SysTick-based
  delay, most likely 4 us, so under 125 kHz (one anchor). START, STOP and the repeated
  START of a register read (no STOP between the register byte and the read address) are
  standard. For an ACK the master releases SDA, raises SCL and polls SDA up to 250 times,
  4 units apart; with no ACK it sends a STOP and reports a failure, but the byte writer
  goes on clocking the rest of its bytes onto the idle bus. Reads ACK each byte but the
  last. The bus carries 8-bit write addresses 0x40-0x4E (the expanders; 0x4C, row 0, is also read
  directly), 0x22 (an RDA5807-class FM receiver, below) and 0xA8 (the
  EEPROM), and 0xC0 (the Si5351, through the I2C wrappers at `0x0806d974`). Register writes send the register, then port 0, then port 1.
- **Expander start-up** (`0x0805ed04`, run right after the bus set-up; two anchors: the
  call sequence and the PCA9555 register map it matches). For each expander 0-7 in turn:
  configuration (register 6) 0, polarity (4) 0, then the output (2). A configuration
  write with no ACK logs that expander's part number as lost: 0-7 are U25, U11, U8, U19,
  U38, AT_U8, AT_U3, U29. Expander 0 then gets configuration 0x00C0 (bits 6, 7 in) and,
  at the very end, expander 3 gets 0x0003 (bits 0, 1 in). Outputs: 0x0002 (exp 1),
  0x2000 (exp 2), 0 then 0x0003 (exp 7), 0 elsewhere. Next the start-up clears exp 0 bit
  3 and runs the power-on step: PC13 high, exp 2 bit 5 low and bit 6 high. The display
  driver pulses exp 0 bit 5 later. The stock's cached copy takes every register write,
  not only the output's, so after start-up exp 3's copy holds 0x0003 (harmless: those
  bits are inputs). A PCA9555 powers up with all pins as inputs and its outputs at 1, so
  between the stock's configuration and output writes every output drives high for a
  few hundred microseconds. Our firmware (`firmware/expander`) writes the same final
  state (exp 2 output 0x2040) in the order output, polarity, configuration, so no pin
  ever drives a level other than its start-up one.

- **TX/RX sequence** (stock, tx-static, static reading of the SWD dump; `docs/reports/tx-static.md`).
  PTT: PG10 on EXTI line 10, active low (`0x0806d1d4` reads PC2 or PG10 low as held; PG10's
  set-up at `0x0802f830` follows PA10's at `0x0802f6cc`, so line 10 is on port G). The press
  (callback `0x08095174`, case `0x080951f8`) sets the PTT source byte `ts+0x1c` to 1, sets PA9
  high at once, before any check (`0x0809529c`; that is V3.7.2: V3.7.7 dropped it, `0x08095d22`-`0x08095d2a`), and raises the TX request (`0x080460e0`). The
  keying routine `0x0804781c` then calls the TX/RX switch `0x080473e8`. Release is polled: 3 ticks of
  `ts+0x1e8` after the PTT reads released (tick unit not known). PC2 (line 2) and PB8 (line
  8) are the paddles and act only in CW, RTTY, BPSK or with `ts+0x11d` set. Key, in order:
  countdown `ts+0x224` = 2; both DAC1 channels to 0 (`0x0806cf28` steps channel 1 down
  through v/4, v/2, v; `0x0806cf58` channel 2); TX audio source and codec mic power
  (`0x08036174`); a busy-wait until the audio routines count `ts+0x224` to 0; exp 5/6 source
  code 5 (HF) or 7 (VHF/UHF) by the band check (`0x0805ccc4`); PB1 high on HF or PA9 high on
  VHF/UHF (`0x0806d1a0`, skipped when byte `0x24033d80` is 1); exp 1 bits 8-10 = 7 for the mic
  PTT, 1 for source 0 (`0x0806d524`, table `0x080e9f70` entry 3: mask 0xf8ff, shift 8); PB12 high,
  PB9 low; the frequency set with TX (`0x08046fd4(1,f,1)`); `0x08045e78`, `0x08034cd4`; codec
  to TX (`0x080361d4(1)`); DAC channel 1 (`0x08045590`) and channel 2 (`0x08045f54`), as
  below, both 8-bit, up to 250;
  `ts+0x224` set again (60 or 15 x `ts+0x21d`), then the state `ts+0xaf` = 1. With the TX-range
  hook `0x08046db8` returning 2 it doesn't key; with any `ts+0x1e1` bit set it keys with no RF
  steps. Unkey: countdown and DACs 0, RX frequency set, wait, DACs 0, PB1 low, PA9 low with
  exp 2 bits 3 and 4 low (`0x0806d174`), exp 5/6 codes 6 then 4, audio source back, PB12 low,
  PB9 high, codec to RX, state 0; exp 1 bits 8-10 aren't written back. The SWR trip
  (`0x080469ee`) drops the DACs, PB1, PA9 and exp 2 bits 3-4 but leaves the radio keyed.
- **TX DAC values** (tx-power, static, SWD dump; `docs/reports/tx-power.md`). Band index `i` =
  `ts+0xab` (`0x0804591c`); the VHF/UHF group (`0x0804ee70`) is index 11-15 with region
  `ts+0x5bd` ALL or AIR, 12-13 with ITU 1-3. Power range `R` = `ts+0x128` (0 or 1); power
  table `T[i]` = `ts+0x16d+i` (R 0) or `ts+0x17f+i` (R 1). Each conversion to an integer
  truncates (`vcvt.u32.f32`).
  - HF, channel 2: v = 2 x `ts+0x23` + 5 (`0x08045f8a`); v = trunc(v x (1 +
    (T[i] - 100)/100)), factor 1 past index 17 (`0x08045fa0`-`0x08045fd0`); v = trunc(v x (1 +
    (g - 100)/100)), g the float at `0x24017014+0x30` (`0x08045fe0`-`0x08045ffe`); +25 when both
    bytes of `0x2405e1ec` are set (`0x08046016`); doubled on index 0-3 (`0x08045f7a`); above 200
    on index 4 and up with R 1: 200 (`0x08046050`); cap 250 (`0x08046054`). `ts+0x23` is a setup value, not the power step (keyed HF reads at two power settings, 8 Dec
    2026, moved neither channel), capped at 50 by its setup-screen edit (`0x08042806`); R swaps it with `ts+0x24`/`+0x25`
    (`0x0804cb0e`, `0x0804cb8a`).
  - HF, channel 1 (fixed): min(2 x `0x24017014+0x2b9+i`, 250) (`0x080456ae`-`0x080456c4`), the
    imported TX level ids 547-562, unless byte `0x2405d2d0` is set (then the VHF/UHF rule).
  - VHF/UHF, channel 1 (power-scaled): t = (int8)(T[i] - 100) (`sxtb`); s = `ts+0x27` + t on
    index 12 (`0x0804fce4`, `0x080455d2`-`0x080455e4`), `ts+0x27` - 4 + t otherwise
    (`0x0804564a`-`0x08045660`); v = 4 x s, 0 when s < 0; cut by up to 20% when model `ts+0x5a2`
    is 0-2, `ts+0x27` is 38 and the word `0x24033ffc+8` is 1500-1700 (`0x080455e6`-`0x080456ac`;
    never on the PMR-171, model 6); cap 250. `ts+0x27`'s default is 35 (`0x080547dc`).
  - VHF/UHF, channel 2 (fixed): 2 x `0x24017014+0x2b9+i`; above 200 with R 1: 200; cap 250.
  - On HF neither channel follows the power step: the stock sets HF power elsewhere (not traced).
    Not settled: which `ts+0x27`
    value each power step the user picks is (and its watts), what sets R and `0x2405d2d0`, and
    g (our import doesn't load it).

## SPI4 PLL: the receive LO (spi4-pll, static reading)

- Range table (initialised data, copied from flash at reset; nothing writes it). Lower
  bounds in MHz, output path code, ratio VCO / LO: 0, 12 and 30 (path 1, ratio 16, HF:
  132 MHz added); 64 (2, 32); 108 and 250 (4, 16); 330 (8, 4); 960 (16, 2); the table
  ends at 2400 MHz. A sixth value per entry is never read by the tune routine.
- Tune (`0x0806bed4`): LO = the dial frequency, plus UHSDR's IQ conversion offset (+-6 or
  +-12 kHz), plus 132 MHz on the HF ranges. VCO = LO x ratio, N = VCO / 88 MHz, DEN =
  88 MHz / (10 kHz x ratio), NUM the 10 kHz x ratio steps left over, a second fraction
  in 1/4096 of a step; DEN over 4095 (ratio 2 only) halves DEN and NUM. The stock does
  the fraction in single-precision floating point.
- Words, in order: R0 (path one-hot in bits 4-8, HF bits 9 and 11, fixed 0x3400 and
  bit 17), R5 (DEN), R2 (NUM, N in bits 16-21), R3 (second fraction), R1 (gain from a
  0-102 setting; 0x014001 at 102), R6 fixed 0x2001f6. 10 us between words; select low
  1 us before and after the 3 bytes. No read-back or lock check.
- Start-up: R1 0x014001 fourteen times 10 ms apart, one tune, then R1 and R6 twice.
- Our R1: `spipll_r1` of the RF panel's RFG (config id 486, 0-100, default 40, 0-48 with B) in every tune and the fourteen start-up words, never in TX (a change made in TX goes out back in receive).
- Gates: the tune runs on receive when flag `0x24016f8c` is set (bytes 0, 8, `0x14` of
  `0x2400dd04` all nonzero, cleared on each TX state change), or on the branch that
  flag `0x2405e1ec[1]` selects (set after path switches 0 off and 4 on, `0x08072aec`).
- Our firmware: `firmware/spipll/` builds the words; the fork tunes on each receive
  frequency change, never in transmit, at gain setting 102.

## Receive tuning limits (tune-limits, static reading)

- The stock keeps the dial between 100 kHz and 2 GHz, both ends included: one
  unsigned clamp routine, called with those two bounds from every site that loads
  the 2 GHz value. No model setting is read beside those calls. This matches the
  manual's receive coverage.
- The receive LO plan runs to 2400 MHz and the receive filter tables start at 0 Hz,
  so both cover that range. 2 GHz also keeps every dial value below 2^31.
- Our firmware: `firmware/rfpath/rfp_tune` holds the limits as a table keyed by the
  model identity (0-7) and board variant A; every row is 100 kHz-2 GHz for now, and
  an unset or unknown model gets the range every row covers. The fork reports them
  as the oscillator's limits, clamps the dial to them and stops the tuning knob at
  them. Transmit is bounded separately, by the TX policy's hardware table.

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
- Bluetooth from a phone (the owner, 30 Nov 2026): a scan shows two entries, one that looks like a headset and one that asks for a pairing code. That fits uart-trace's reading of a dual-mode module: a classic device (its audio path and SPP) and a BLE device (service FFF0). Which entry is which, their names and the code are not yet known; the stock sends no PIN command, so the code is the module's own default (a guess). Later the same day: both entries carry the same name, and the one asking a code never accepts one (the owner); a scan from the PC at 02:46 UTC saw one entry, `PMR-171-BT`, a BLE device advertising service `FFE0`, with no pairing needed.
- Full command dispatch table and builder logic: `firmware/cat/cat_dispatch.{c,h}`.
- Ours only, `0xF0` identify (no data): the reply is `0xF0` with `4F 50 4D 52 01`, "OPMR" and
  the layout version; version 1 means 0x0B d21 bit 6 is the tuner setting. It reads and
  changes nothing. The stock has no handler above 0x67: by our dispatcher's reading of the
  stock it echoes the frame (LEN 3, no data), and by the older notes on another stock
  build (`10-cat-dispatch.md` in the reverse-engineering notes) it ignores it. Either way a
  host sees the two apart, and nothing changes on a stock radio.

## Serial ports (uart-trace, static reading)

The stock sets up five UARTs, all 8N1 at a fixed baud, each receiving by DMA with
an idle-line event (`docs/reports/uart-trace.md`):

| Port | Pins | Baud | Carries | Confidence |
|---|---|---|---|---|
| UART7 | PF6 RX, PF7 TX | 9600 | CAT, both A5 frames and FT-817 style 5-byte commands; most likely the RS-232 jack | set-up high, connector medium |
| USART1 | PB6 TX, PB7 RX | 115200 | the Bluetooth module: AT set-up at boot, then CAT | high |
| USART3 | PD8 TX, PD9 RX | 115200 | CAT A5 frames; which connector is unknown | port high, connector low |
| USART2 | PA3 RX only | 9600 (115200 for a cellular module) | GPS NMEA in | high |
| UART4 | PH13 TX only | 9600 (115200 likewise) | commands to the GPS module | high |

USB-C (CDC) and the network port carry CAT too.  The stock keeps one "last port"
for every reply, so a frame on one link can be answered on another; ours keeps a
parser per link and answers on the frame's own link.  Ours runs CAT on UART7
(menu RS-232 CAT: on at 9600 by default, or off, or 4800 to 115200 baud) and
tells A5 frames from FT-817 commands by the A5 sync, not by burst length as the
stock does.  The pins, port and stock baud are in `firmware/cat/cat_ports.c`,
keyed by model and board variant.  USART3 stays unused until its connector is
known; Bluetooth is a later job.  PF6 and PF7 are also set up as SAI1 in the
OVI40 base; that set-up is compiled out on the PMR-171.

## Channel memory — already reconstructed, `firmware/channel/`

1000 channels, 116-byte records each. Wire codecs and flash-backing hook in
`firmware/channel/channel_manager.{c,h}`.

## Config-storage mechanism

A generic key-value store, not a flat memory-mapped array. Each setting has a 24-byte
descriptor: `{type: u32, id: u32, ptr: u32 (a RAM address), default: u32, min: u32,
max: u32}`, in one array table. A generic apply-loop walks the whole table (at boot and
on save) to populate/persist RAM from/to the store; there is no per-setting dedicated
code. Reading or writing a setting means finding its descriptor by `id` and following
`ptr`. The store is the I2C serial EEPROM, value `id` at byte `2 * id`, big-endian, read
whole into a RAM cache at boot (588 ids, against upstream's 433). UHSDR's internal-flash
emulation (pages at sectors 14 and 15) is still linked but never selected. The `id` is a
u16 followed by two pad bytes, and the type word carries `0x10000000` on calibration
entries (`docs/reports/calib-format.md`).

Our firmware never writes the serial EEPROM, so its own settings go in UHSDR's flash
emulation, moved to sectors 10 and 11 (one page each, 128 KB) and rewritten for the H7
(`docs/reports/store-h7.md`). The H7 programs flash 32 bytes at a time, with ECC per
32-byte word, and a word can't be programmed again before its sector is erased; so every
word is programmed once, whole and aligned. Word 0 of a page marks it as filling, word 1
as valid, and each word after that holds one setting (id, value and a check): 4,094 slots
for 511 ids. A page whose marks are not exactly these, such as stock code left there,
is erased at boot. When a page fills, the settings move to the other page; a power cut at
any point of the move leaves one whole copy, which the next boot finishes.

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

## Model-identity mechanism — a label, and the receive filter tables

A separate config id (63, set over CAT 0x67, 0-7) selects which of 8 brand identities
(`Q900/HS2/QR20/TBR-119/PMR-119/SJR-188/PMR-171/MX-1000`, index 0-7) the firmware presents —
display strings, Bluetooth device name, APRS destination callsign. It is not itself a TX
restriction. Confirmed working end-to-end against real hardware. It is not only a label:
the stock's band-pass/path switching also reads it ("variant B", `docs/reports/rx-switch.md`),
so our firmware keeps it as the setting "RX Filter Model", unset by default, and switches no
receive filter until it is set. A unit sold as a PMR-171 is most likely index 6.
Since `settings-link` the setting's default comes from the model table in `pmr171_rfpath_glue.h`: 6 on the PMR-171 (the owner's word), so a fresh unit switches its receive filters.

**The three stock files** (board-check, 3 Dec 2026; static, Guohetec's `FW-NEW.bin` for each
model, V3.7.6, built the same day). They are one firmware. The PMR-171 and TBR-119 files are
the same size and differ in 12 bytes: the build time, the model name in the USB product
string and in the USB audio interface's name, and one byte of the USB device descriptor's id
(sure: byte compare, every difference placed). The Q900 file is 8 bytes shorter because its
name is: before those strings every differing word is an address moved by 4 or 8, and after
them the file lines up 8 bytes along (sure for the code; the 3462 differences in the data
after the strings are not each checked, likely the same moved addresses). So no model has a
different default for setting 63, a different variant A read or mapping, a check that
refuses to run or to transmit on another board, or code for a chip only one model has
(sure). The stock knows the model only from setting 63 as saved on the unit, which its menu
and CAT 0x67 change, so it is no proof of the board. Our image therefore identifies the
board from variant A and the expanders that answer at start-up (`firmware/rfpath/rfp_board`),
and runs receive only on anything else. It also reads setting 63 as saved, read only, at each
start-up: a known model other than the PMR-171 means receive only too, whatever the board
reads (`docs/reports/board-model.md`). The stock's default for it is 0 (Q900), so a PMR-171
whose setting was never saved reads as unknown. The vendor PMR-171 file is not the build on our
unit (the dump differs from it throughout), so addresses traced on the dump don't carry over.

## Third-party teardown (aramd.net, Feb 2026)

Thank you to Aram (aramder) for this teardown: https://aramd.net/PMR-171-Teardown/.

Source: a public teardown by Aram, https://aramd.net/PMR-171-Teardown/ (dated 27 Feb 2026 on the
page; read 9 Dec 2026). It is from another unit, from photos and datasheets: its author says
the block diagrams are inferred from typical use and placement, not traced, and some
assumptions are probably wrong. Our `vendor/board-photos/online/` files named `aramd-*` are
photos from the same page, so several of our unknowns rows already cite its photos; this
section adds what its text and diagrams say. Status: **confirmed** = our own reading or run
backs it; **consistent** = fits our docs, nothing of ours proves it; **differs** = our docs and
the page disagree (both stated, neither picked); **new** = we had no entry. Rows of `docs/hardware-unknowns.md` are "UR".

| Part as named | Role the page gives | Status and where |
|---|---|---|
| STM32H743IIT6 | main MCU | confirmed: top marking in the owner's photo, rev V read over SWD (UR 40; first Hardware bullet) |
| LAN8720A | Ethernet PHY on RMII | consistent: stock's PHY strings, reset line PE3 and link routine name a LAN8720 (UR 23); marking on this unit not read. The page says its stock Ethernet seems not to work yet |
| WM8731L | audio codec, I2S from the MCU | confirmed in code, not in marking: the stock and our firmware drive a WM8731-class register set on the soft I2C bus (codec rows above; UR 15); this unit's marking not read |
| GS8554 | conditions the codec's audio before the TX switch mixer | new: no entry. The page shows one audio feed into the mixer; our docs call the exciter I/Q (guess), so how many channels reach it is not known |
| CBTLV3253 | analog mux used as a switching mixer at the 49.95 MHz TX IF | consistent, arithmetic only: CLK2 = 4 x the TX IF (Synthesizers per range); a run with CLK2 at 4 x the unit's stored IF gave RF, 45 MHz and +-12 or 24 kHz did not (`docs/reports/txif-import.md`). Part name new |
| 74LCX74 | divides CLK2 (199.8 MHz) by 4 to 49.95 MHz | consistent: a "LCX74" is legible beside the BK4819 in the photo (UR 9, 16); the 199.8 MHz figure is the page's, our value is 4 x the stored IF |
| 49910GQ9 | the 49.95 MHz IF filter | not checked: our board reading has silkscreen "IF 49.95M" and "LO 49.95M" on two parts (Board layout); the page names a filter and no 49.95 MHz crystal, and its marking reads 49910, whose link to 49.95 MHz we haven't checked. See UR 61 |
| LT5560 | upconversion mixer, output = LO - 49.95 MHz | consistent: dial = (dial + IF) - IF is what our BK4819 tuning and CLK2 rule give (UR 9); which oscillator is the LO differs, below |
| FM3418 | the TX path select (three sources) and the RF switches of the TX bank (eight in its diagram) and RX bank (four) | partly: our photo count of the TX bank's small QFN switches is four (UR 5); the page's diagram has eight. Labels differ too: UR 5 |
| NCA9555 | I/O expander driving the bank switches | consistent: eight 16-bit PCA9555-class expanders on soft I2C PH7/PH8, bank on exp 7 bits 0-9 (Expander output bits); "NCA9555" legible in one photo (UR 39) |
| MS5351M | LO generator: CLK0 26 MHz to the BK4819, CLK1 22 MHz (destination unknown), CLK2 199.8 MHz to the divider, plus the LT5560's LO | partly: our Si5351-class part at 7-bit 0x60 follows the Si5351 register scheme and CLK2 follows the TX IF (txif-import), so the register match is backed by that run; CLK1 22 MHz in receive is in the stock (below; UR 60); whether the MS5351M is the Si5351's equal in every register is not checked. LO source differs, below |
| BK4819 | FM transceiver on the main board, its own analog FM output a TX source | consistent: a BK4819 beside "26MHZ" in the photo (UR 16); SPI2 select PB13 |
| MSi001 | RX tuner: HF input pin 39, VHF/UHF pins 10, 3, 6 and 24/25, 24 MHz reference typical | consistent: the stock's SPI4 words match the msi001 register layout (UR 13); the page's pin map is from a community board, not this one |
| RDA5807M | FM broadcast receiver | consistent: RDA5807-class at 7-bit 0x11 (UR 37); not yet heard on this unit |
| TC8002D x2 | audio output amplifiers | new: no entry. Enable lines not known (UR 66) |
| SN74CBT3251 and SN74LV4066A | analog switches southwest of the codec, routing signals to its ADCs and DACs (page: "presumably") | new: candidates for exp 1 bits 8-10, exp 5/6 source codes and PB9/PB12 (below; UR 63) |
| HMC482ST89 | gain block: one after the TX path select (diagram), and one ahead of each PA chain (text) | differs inside the page: one or several. `docs/reports/pa-study.md` §3 has one on the main board. Its supply or enable: not known (UR 62) |
| RD06HHF1 | HF driver, one part ahead of the HF final pair; the teardown page, as corrected 15 Dec 2026, calls it the "HF PA driver stage", "30 MHz / 6 W" | known from the photos we have (UR 49): a collaborator's unit, their microscope photos of 16 Dec 2026 (earlier coordinate reading, 15 Dec: `docs/reports/fw-re-intake.md` #4), and the corrected teardown: it drives the RD15HVF1 pair. See pa-study §3 against the 21 W |
| RD15HVF1 x2 | HF final, a push-pull pair ("15 W each"); the teardown page, as corrected 15 Dec 2026, calls each "one of the HF PA output pair", a push-pull output stage around the output transformer | known from the photos we have (UR 49): a collaborator's unit, 16 Dec 2026, and the corrected teardown: both sit in the HF chain as a push-pull pair behind the RD06HHF1. The VHF/UHF finals (whether the VHF/UHF section holds other parts) and whether every board variant matches: not known |
| "KB 235", "UFF 3E" | further transistors in the VHF/UHF section, not fully resolved by the page | new (UR 64) |
| MPU-6050 | motion sensor, used as a compass | partly: the stock probes MPU-9250 class, LSM303DLHC class, then MPU-6050 class at 0x68 (UR 21); which one this unit has is not known |
| SCT3258-side link "HPI" to the DMR module, module self-contained | DMR module on a host port; its TX RF goes to the TX path select | consistent: the stock bit-bangs the SCT3258's host port (UR 28) and a u.FL "DMR TX" runs to P3 (DMR module bullet) |
| LNA ("TAt"), protection diode, splitter and combiner, SP8T | RX front end; the LNA's bias switched by a GPIO | new: no entry. Which expander bit or pin switches it: not known (UR 65) |
| reference oscillator | reportedly a TCXO, +-0.5 ppm | not checked: our code holds 26 MHz for the Si5351 arithmetic (a RAM copy); the part itself is unread |

The questions the brief asked, each with both sides:
- **LO of the upconversion mixer.** The page: the MS5351M, through a balun and a "LO filter", at the dial plus the IF. Its own clock list gives CLK0 to the BK4819, CLK1 to nowhere known and CLK2 to the divider, so it names no free output for a dial-tracking LO. Ours (stock, static): above 17 MHz FM the BK4819 is tuned to the dial; below it and in every other mode the Si5351 gets CLK2 = 4 x the TX IF and the BK4819 is tuned to dial + the TX IF with its audio muted. The lines read name only CLK1 and CLK2 values for the Si5351, but whether CLK0 changes in TX is not stated there. Our runs (`docs/reports/tx-selftest-9dec.md` item 5): moving the TX IF moved both oscillators and the RF stayed put, which fits either side. Not known. Would settle it: the LO balun's input traced on the board or in a close photo; or, with the owner there at the lowest power, a key-up with the BK4819 moved a few kHz from dial + IF and CLK2 left alone, read on a receiver (RF follows the BK4819 if it is the LO).
- **CLK1's 22 MHz.** Ours: the stock sets CLK1 to 22 MHz on every receive (Synthesizers per range). The page: destination not found; it notes the MSi001 usually runs on 24 MHz. Arithmetic: the stock divides the SPI4 PLL's VCO by 88 MHz, which is 4 x 22 MHz, so a link from CLK1 to the MSi001's reference is possible; not traced. Also differs: our Board layout says a 22 MHz crystal in the LO section, while the page reads 22 MHz as a label on CLK1 and the code holds 26 MHz for the chip's reference. Would settle it: a close photo of the LO section; a continuity trace from the CLK1 pin; a test build that moves CLK1 and a known carrier that moves with it.
- **Three TX sources at the path switch.** Page: superhet (the LT5560 output), the BK4819's own FM output, and the DMR module. Ours: FM above 17 MHz keys the BK4819 alone (audio on), the other modes use the superhet, and a DMR key-up has its own path (UR 3, 28, 59); exp 5/6 source codes 5 (HF) and 7 (VHF/UHF) on key-up, 6 then 4 on unkey. Consistent in count; which expander bits are the FM3418's select lines, and what codes 4-7 pick, is not known (UR 3).
- **Analog switches by the codec.** SN74CBT3251 and SN74LV4066A are candidates for what exp 1 bits 8-10 (code 7 for the mic PTT, 1 for source 0) and PB12 high / PB9 low on key-up (reverse on unkey) switch. Three select bits would fit a part with three select pins (the datasheets are not fetched: unchecked). Role of PB9 and PB12: UR 38. Not known. Would settle it: the traces from those pins and bits in a close photo, then a receive-only SWD toggle with the owner there.

## Known gaps

- Pin map: `docs/pin-map.md`, from the stock image (97 pins, 43 with two anchors). The
  TX-side pins wait on a read-only SWD check. Our UHSDR build links for this board
  (`-DPMR171_BOARD`) but has no board support yet.
- DMR voice path (vocoder) not located: no baseband chip on any bus the stock drives, so
  likely the add-on module (dmr-trace).
- GPS/compass: the stock's drivers are traced (gps-trace); whether they are fitted on
  this unit is unconfirmed (a device run would show it).
- Ethernet/LwIP integration, Bluetooth AT-command glue: not yet reconstructed as open
  code (stock behavior documented at a protocol level only).
- RF-side band-filter switching and PA control: Guohetec-specific, not yet reconstructed.

## Front panel

Read from the owner's photo of the front, 16 Dec 2026. The screen sits in the middle, with a block of 15 keys on each side, 3 across and 5 down:

| Left of the screen | | | Right of the screen | | |
|---|---|---|---|---|---|
| power | BAND | SPLIT | AF | RF | R/X |
| 1 | 2 | 3 | MODE | up | TUNE |
| 4 | 5 | 6 | left | MENU | right |
| 7 | 8 | 9 | A/B | down | NR |
| PTT | 0 | . | DSP | PA | BW |

- The tuning knob is at the upper right, next to R/X. The MIC socket is at the lower right.
- Two antenna sockets are on the left side. Cables hide part of their labels: the upper one starts "74-" and the lower one "0.1-", both in MHz; the full ranges were not read.
- That makes 30 keys and the knob. The firmware's key map (`firmware/keys/keys_map.c`) names 26 of them: the digits, `.`, MODE, BAND, MENU, RF, BW, AF, PA, the four arrows, SPLIT, R/X, DSP and A/B. Power, PTT, TUNE and NR have no name there. By count they are likely the four codes the map leaves unnamed (11, 14, 16 and 30); the panel alone doesn't say which key is which code (the mic keys above give code 14 as TUNE and 11 as NR, likely).
- PTT and TUNE key up the radio. The app's panel (`web/settings.js` `PANELS`) draws every key in this layout, but only keys with a link id act; the rest, TUNE among them, do nothing and say so. Its PTT key keys the radio while held, as the bar's Hold to transmit does. Keys 1 to 4 and PA take a short press only from the app: their long press starts an A-CALL slot, which can transmit, or switches the TX lock.

## Lights and fan as our firmware drives them

- PD2 (display backlight): UHSDR's 16-step dimming from the audio interrupt (1500 Hz), level from BACKLIGHT (id 497), forced off by the screen blanking (AUTO-SLEEP, id 177, 10 s per unit).
- PB9 (green LED): the same patterns and tick, level from LED_BRIGHTNESS (id 496), lit in receive only (`pmr171_lights_glue.c`).
- PG12 (fan): set up as an output by `pmr171_lights_glue.c` only; the same patterns at row 3 - level, from the fan rule on the PA temperature (FAN-EN-TEMP id 498, FAN-AUTO id 499), full when the temperature is unknown.

## Photos still wanted

From the owner's photos so far (four on 28 Nov 2026, six on 30 Nov 2026; findings above). Still wanted, sharp and square-on, one chip per shot: the RX, ADDAC, LAN, LO and TX_BASE chips, the expander block's markings, the big QFN on the board's edge and the back of the board. No PA photos are wanted: the PA parts are known from the photos we have (UR 49; the owner, 21 Dec 2026: no more PA photos).

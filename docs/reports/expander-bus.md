# expander-bus: the PH7/PH8 soft I2C bus and the eight expanders, EEPROM writes refused at the bus

Brief `docs/briefs/expander-bus.md`. Static reading of the stock app (`flash_2M.bin` from `0x20000`) only: no device, no `openocd`.

## Commits
- Here (`expander-bus`): `700da89` `firmware/softi2c`, `firmware/expander`, `firmware/test/test_expander.c`, Makefile; `ac241ab` pin check (PH7/PH8 only in the bus hooks) and EEPROM check (soft I2C refusal); `c1f88e3` docs; this report.
- Fork (`expander-bus`): `43e4b0d4` glue, start-up, pins header, Makefile; `23bda487` `GPIO_SetBits`/`ResetBits` (this H7 HAL has no `BSRR` field); `8f7a6ec2` panel reset moved to board start-up (panelsim compiles `ui_lcd_hy28.c` without expanders and failed on the first version).

## Bus protocol (stock; confidence two unless noted)
| fact | finding |
|---|---|
| pins | PH7 SCL, PH8 SDA: only pin 8's mode bits are switched to input, around each ACK and read |
| drive | both push-pull with pull-up; SDA made an input to read. SCL read once, before the probe's START |
| clock | half bit = 4 units of a SysTick-based delay, most likely 4 us: under 125 kHz (one) |
| stretching | none: SCL is driven, never waited on |
| repeated start | the register read: register byte, then START and the read address, no STOP between |
| ACK | releases SDA, SCL high, polls SDA up to 250 times 4 units apart; none: STOP and a failure |
| errors | the byte writer ignores the failure and clocks its remaining bytes onto the idle bus; no retry |
| reads | ACK on every byte but the last; register writes send register, port 0, port 1 |
| addresses | 8-bit 0x40-0x4E expanders (0x4C also read directly), 0x22 a 16-bit-register device not in the start-up, 0xA8 EEPROM |

## Start-up table (stock `0x0805ed04`, after the bus set-up; two anchors)
Stock order per expander 0-7: configuration 0, polarity 0, output; a configuration write without ACK logs the part number as lost. Then exp 0 configuration 0x00C0, exp 7 output 3, exp 3 configuration 0x0003 last; then exp 0 bit 3 cleared and the power-on step (PC13 high, exp 2 bit 5 low, bit 6 high). The display driver pulses exp 0 bit 5 later. Final state, as `expander_startup[]`:

| exp | 7-bit | part | output | polarity | config (1 = in) | TX-side mask |
|---|---|---|---|---|---|---|
| 0 | 0x26 | U25 | 0x0000 | 0 | 0x00C0 | 0 |
| 1 | 0x25 | U11 | 0x0002 | 0 | 0 | 0x008C (bits 2, 3, 7) |
| 2 | 0x22 | U8 | 0x2040 | 0 | 0 | 0x001E (bits 1-4) |
| 3 | 0x23 | U19 | 0x0000 | 0 | 0x0003 | 0 |
| 4 | 0x24 | U38 | 0x0000 | 0 | 0 | 0 |
| 5 | 0x20 | AT_U8 | 0x0000 | 0 | 0 | 0x6600 (bits 9, 10, 13, 14) |
| 6 | 0x21 | AT_U3 | 0x0000 | 0 | 0 | 0x7000 (bits 12-14) |
| 7 | 0x27 | U29 | 0x0003 | 0 | 0 | 0 |

Addresses corrected 1 Dec 2026: rows are the stock's objects in memory order, and SWD reads of the running stock give each object's address (`panel-diag-run.md`); the first version had row n at 0x20 + n.

Stock quirk: its cached copy takes every register write, so exp 3's copy ends at 0x0003 (harmless, input bits).

## TX-side mask
The bits the PTT handler moves on key and unkey (rf-switch § TX/RX sequence): exp 1 bits 2, 3, 7; exp 2 bits 1-4 (VHF/UHF TX select, with variant B's 4-bit code); exp 5 bits 9, 10, 13, 14 and exp 6 bits 12-14. Their receive level is the start-up output. `expander_set`/`_set_bit` refuse any change that moves one off it, before touching the bus; no call writes polarity or configuration after start-up. Not masked, for the next job: exp 3 low-pass relays and bits 2-3, exp 7 band-pass bank, exp 4's timed sequence.

## How EEPROM writes are made impossible
- `softi2c_refused()` runs first in both calls: 7-bit 0x50-0x57 can't be written at all; a write-then-read there sends at most 2 address bytes and then always a repeated START, never a STOP (a 24xx starts a write cycle only on a STOP after a data byte; a START aborts one), even after a missing ACK. Reserved addresses 0x00-0x07 and 0x78-0x7F (general call included) and anything above 0x7F are refused too, so nothing else reaches the range. Bus recovery ends in START then STOP for the same reason.
- In the fork the bus handle is static in `pmr171_expander_glue.c`; only the expander driver gets it.
- `tools/check-pmr171-eeprom.sh` now also needs `pmr171_softi2c_guard` ('SI2r', 0x50, 0x57, 2) and the names `softi2c_refused`, `softi2c_write`, `softi2c_write_read` in the image's symbols or DWARF.

## How the tests prove it (`firmware/test/test_expander.c`)
- The simulated bus decodes the wire from the hook levels: eight PCA9555 models (power-on outputs 1, all inputs) and a 24xx answering 0x50-0x57, run with 1- and 2-byte addresses. The 24xx counts a write cycle on any STOP after a data byte; a TX-side bit driven off its receive level at any STOP counts as a glitch. Every test fails on either.
- The models bite: a raw hook-level write to 0x54 counts one write cycle; the stock's order (configuration first) on exp 1 counts glitches.
- All 256 addresses x 0-4 bytes: refused calls make no hook call at all; EEPROM reads work; start-up writes match the table byte for byte (72 bytes); every TX-side bit refused both ways, every other output bit moves; a missing expander gives a failure mask and EXP_NOT_STARTED.
- Fuzz: 40 rounds x 5000 random calls (both layers, random addresses, lengths, masks, missing devices, input levels): 0 write cycles, 0 glitches. Raw bus writes skip 0x20-0x27, as nothing but the driver has the bus.
- Mutations, run once and not committed: write refusal removed: 24 failures; STOP instead of the repeated START: 8.

## Defaults I chose
- Our start-up writes output, polarity, configuration in that order (stock: configuration first), so no pin ever drives the PCA9555's power-on 1; the final state is the stock's.
- Hooks open drain with the internal pull-up (the brief); half bit 5 us on the DWT cycle counter, about 100 kHz.
- The panel reset runs from `Board_InitMinimal` right after the start-up, before `UiLcdHy28_Init`, which keeps its 302 ms wait: start-up is 0.3 s longer than needed.
- Our writer stops at a missing ACK (the stock carries on). ACK is sampled once, not polled.

## Checks (fork `8f7a6ec2`, here `c1f88e3`)
`both`: bootloader 5 warnings, firmware 40, rc 0. `firmware-pmr171`: 39 warnings, layout, EEPROM and full pin checks ok (20 pins, PH7/PH8 only in `Pmr171I2c_*`), both negative tests ok; with the hook list emptied the pin check fails on PH7 and PH8. `firmware-pmr171-negtest`: fails its pin check (PA9, PG4), ok. `firmware-pmr171-boot`: pins ok, 11 of 11. `make -C firmware check test`: 5 suites pass (test_expander: 200000 fuzz calls, 0 write cycles, 0 glitches). panelsim 5/5 scenes; pinmap check 84/85, pass.

## What an SWD read would settle
- The expanders' registers after the stock's start-up (output, polarity, configuration of 0x20-0x27), and the EEPROM at 0x54 answering a 2-byte-address read.
- Whether PH7/PH8 have external pull-ups: with only the internal ones, open-drain SCL rises slowly (we hold 5 us per half bit).
- The delay unit (4 us assumed) and the expander chip type (PCA9555, TCA9555, TCA6416 or XL9555: same register map).

## Docs out of date
- `docs/roadmap.md` item 10 (the bus is in now); `docs/reports/full-pins.md` § The check (PH7/PH8 rule). The hardware-reference chip table row still says one anchor for the addresses.
- The pin check doesn't see a direct `IDR` read (pinmap records none for `Pmr171I2c_SdaRead`): a read of PH8 elsewhere would pass.

## Next
Receive band and filter switching on the expanders (roadmap 10), through `expander_set`; TX keying gets its own path past the mask after an SWD read of the TX-side bits.

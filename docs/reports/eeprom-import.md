# eeprom-import: the unit's calibration read from the serial EEPROM, never written

Brief: `docs/briefs/eeprom-import.md`. Running record; times UTC.

## Commits
- here: portable module and tests (see git log on `eepromcal`); fork: pending.

## The stock's read (static, the SWD backup's app at `0x08020000`; confidence per fact)
- `0x0806e1a0` is upstream UHSDR's serial-EEPROM start-up, call for call: it detects the type (`0x0806e6f0`), keeps it at store byte `+0x24d`, and stops unless the type's descriptor (12 bytes each at `0x080eb2a4`: size, usable flag, page size) is marked usable. High.
- Usable types in the stock's table: 13 (8 KB) and 15-19 (32 KB-256 KB); upstream marks 13 unusable. High (read from the table).
- Signature: byte 0 the type, byte 1 the in-use state, `0x00` in use. After a 10 ms wait it reads byte 1 (`0x0806e698`, a single-byte read at 1); `0x00` sets the store to the serial EEPROM, anything else writes `0x00` at byte 1 (`0x0806e680`). An unusable type leaves the store as it was: nothing read. High.
- The read: `0x0806e200` reads 0x49A bytes from address 0 (`0x0806e558`, upstream's bulk read), then overwrites cache bytes 0-1 with the type and the store state and sets the store byte to `0xAA`. Chunks are the type's page size (32 for type 13, 64-256 for 15-19), one address set-up per chunk. High for the call, medium for the chunking (one anchor: the page size load).
- Address width: two bytes for every type above 8, so for every usable type; the image is under 64 KB, so the device address stays 7-bit 0x54 throughout. Medium-high (upstream's address set-up, the same call here).
- Bus object `0x240020a4` against the soft bus: its wrappers send any handle but I2C3 to the GPIOH 7/8 routines (eeprom-guard), and nothing sets I2C3, so this is the soft bus. Medium-high; the value in its `Instance` is still not traced.
- Version check: none beyond type and in-use. The stock's id count (588) isn't checked against the chip. Unknown whether an older stock wrote fewer ids.

## Calibration ids
- The stock flags 184 of its 352 descriptors as calibration (`0x10000000`). Imported: 73 whose UHSDR meaning and range match: 7, 153 (PA bias, CW bias, 0-70), 75 (frequency), 143 (SWR sensor null, 75-125), 178 (voltmeter), 379 (dBm), 382 (RTC), IQ 17-20, 139-142, 168, 300-301, 358, 414-425, coupling 91-96, 311-312, power 97-113 and 115-131.
- Left out, flagged but stock-only or meaning something else in UHSDR: 45-55 (100, 0-200) and 56-58 (85, 1-250) and 59 (35, 33-38), which are band memories in UHSDR; 387 (60, 0-254); 392-403 (touch-screen calibration, 32-bit); 478-479; 496-588 (power-like 0-200/0-250 rows, 0-7 steps, 0-100 rows, a second frequency calibration 546). Their meaning needs the stock's screens traced (Next).

## Band order for the power ids
- Each power row is 18 bytes: 5 W at `0x2405d51e`, full at `0x2405d50c`. Ids 97-112 (115-130) point at slots 2-17, id 113 (131) at slot 1, slot 0 has no id (no 114 or 132). The stock's frequency-to-band table starts at 160 m (index 1, 1-3.5 MHz), then 80 m (2), 60 m (3), 40 m ... 10 m (10), 6 m (11). High for the layout, medium-high for the match.
- So the stock keeps UHSDR's id meanings: id 97+k is UHSDR band k (80 m ... 630 m), 113 is 160 m. `eepromcal_uhsdr_id` goes through the slot table and gives the same id back.
- The stock's bands above 6 m cover its own ranges (index 12 74-118 MHz, 13 118-230, 14 400-520), not UHSDR's 4 m, 2 m, 70 cm limits: a power value there calibrates the stock's range.

## Done
- `firmware/eepromcal/`: chunked read (32 bytes, two address bytes, write-then-read only), signature check, extraction with ranges and the band map. `firmware/test/simbus.h`: the simulated bus moved out of `test_expander.c`, EEPROM model now 4 KB and able to stop answering mid-read.
- `test_eepromcal`: six usable types, bad types and in-use bytes, a blank chip, 22 out-of-range and edge values, a chip lost halfway and an absent chip, the band map. 0 write cycles, at most 2 bytes in any write phase.

## Next
- Fork glue: read once after `ConfigStorage_Init`, write the good values into the flash store, set "calibration imported" (id 435).

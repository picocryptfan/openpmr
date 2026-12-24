# eeprom-import: the unit's calibration read from the serial EEPROM, never written

Brief: `docs/briefs/eeprom-import.md`. Running record; times UTC.

## Commits
- here (`eeprom-import`): `299caf9` eepromcal module and tests, `fa40887` and `ebbed9b` EEPROM check walks the import's read path, `10e7508` and `c5c881c` docs; reports `2daa0ef` and this one.
- fork (`eeprom-import`): `a902e929` the import, setting 435 and the call after `ConfigStorage_Init`; `17ea6d4a` the setting's variable moved next to its descriptor (panelsim failed to link on `a902e929`: 2/5 scenes, `pmr171_calib_imported` undefined).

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
- Left out, flagged but stock-only or meaning something else in UHSDR: 45-55 (100, 0-200) and 56-58 (85, 1-250) and 59 (35, 33-38), which are band memories in UHSDR (56-58 are the stock's reflected coupling factors for 17, 30 and 60 m: still not imported, but read from the chip at every start with the other 8, `docs/reports/stock-cpl.md`); 387 (60, 0-254); 392-403 (touch-screen calibration, 32-bit); 478-479; 496-588 (power-like 0-200/0-250 rows, 0-7 steps, 0-100 rows, a second frequency calibration 546). Their meaning needs the stock's screens traced (Next).

## Band order for the power ids
- Each power row is 18 bytes: 5 W at `0x2405d51e`, full at `0x2405d50c`. Ids 97-112 (115-130) point at slots 2-17, id 113 (131) at slot 1, slot 0 has no id (no 114 or 132). The stock's frequency-to-band table starts at 160 m (index 1, 1-3.5 MHz), then 80 m (2), 60 m (3), 40 m ... 10 m (10), 6 m (11). High for the layout, medium-high for the match.
- So the stock keeps UHSDR's id meanings: id 97+k is UHSDR band k (80 m ... 630 m), 113 is 160 m. `eepromcal_uhsdr_id` goes through the slot table and gives the same id back.
- The stock's bands above 6 m cover its own ranges (index 12 74-118 MHz, 13 118-230, 14 400-520), not UHSDR's 4 m, 2 m, 70 cm limits: a power value there calibrates the stock's range.

## How the import runs once (fork, `-DPMR171_BOARD`)
- `Pmr171EepromCal_Import` runs right after `ConfigStorage_Init`, so after the expander start-up in `Board_InitFull` and before the settings load. It does nothing unless the flash store works and id 435 (`EEPROM_PMR171_CALIB_IMPORTED`, descriptor default 0, range 0-1) reads other than 1.
- It reads 0x49A bytes into a static buffer, extracts, clears the buffer, writes each good value into the flash store under UHSDR's id, then writes 435 = 1. Any check failure, or any failed store write, leaves 435 unset (the next boot tries again). UHSDR's settings load then reads the imported values with its own ranges (PA bias 0-115 there, 0-70 here, so the stricter one holds).
- For an SWD read: `pmr171_eepromcal_result` (0 not run, 1 imported, 2 already, 3 no flash store, 4 store write failed, 0x11 short, 0x12 bad type, 0x13 not in use) and `pmr171_eepromcal_flagged` (ids kept at the default).
- Load defaults resets 435 with the rest, so the calibration is imported again on the next boot (upstream's defaults also reset calibration).

## How writes stay impossible
- The read path is `eepromcal_read`, `softi2c_write_read` with two address bytes and 32-byte reads, through `Pmr171I2c_EepromRead` in the expander glue, which keeps the bus handle static. The bus refuses any write to 0x50-0x57 and never ends an EEPROM address phase with a stop. UHSDR's writers stay compiled out.
- `tools/check-pmr171-eeprom.sh` now walks every direct call from `Pmr171EepromCal_Import` (26 functions, 53 indirect calls counted) and fails if `softi2c_write` or any of the 13 writers is reachable, or the read isn't. Mutation, run once and not committed: a data-dependent `softi2c_write` in `Pmr171I2c_EepromRead` made it fail ("writes reachable: softi2c_write"). A constant-length guard was folded away by the compiler and proved nothing, so it was replaced.
- Limit: indirect calls aren't followed; in this path they are the pin hooks and the flash driver's.

## Defaults I chose
- Accepted types 13 and 15-19, as the stock's table; byte 1 must be 0x00. No check of id 407 (entry count): the stock doesn't make one.
- An erased cell reads -1 for the signed ids (IQ, frequency, dBm, RTC) and is in range, so it is imported; unsigned ids reject 0xFFFF.
- 143 (sensor null) and 153 (CW bias) imported beyond calib-format's list: same UHSDR meaning and range.

## What the `eeprom-cache` SWD row would confirm
- On the stock: the cache's byte 0 (the type: expect 13 or 15-19) and that byte 1 reads as the store state, plus the 73 ids holding in-range values. Values stay local.
- On ours, later, with the owner's OK to flash: `pmr171_eepromcal_result` 1 on the first boot, 2 after; flagged 0; the 73 values in our store matching the stock's cache.

## Done
- `firmware/eepromcal/`: chunked read (32 bytes, two address bytes, write-then-read only), signature check, extraction with ranges and the band map. `firmware/test/simbus.h`: the simulated bus moved out of `test_expander.c`, EEPROM model now 4 KB and able to stop answering mid-read.
- `test_eepromcal`: six usable types, bad types and in-use bytes, a blank chip, 22 out-of-range and edge values, a chip lost halfway and an absent chip, the band map. 0 write cycles, at most 2 bytes in any write phase.

## Checks (here `c5c881c`, fork `17ea6d4a`)
- `make -C firmware check test`: exit 0, all eight suites ok, eepromcal 0 failures.
- `build-uhsdr.sh both`: 5 and 40 warnings. `firmware-pmr171`: 37, layout, EEPROM (with the walk) and full pin checks pass, both negative tests ok. `firmware-pmr171-boot`: 4, passes. `firmware-pmr171-negtest`: fails its pin check as it should (3 problems).
- panelsim 5/5 scenes; pinmap 84/85 (98.8 %), pass.
- No device steps, no dependencies, no permission changes.

## Out of date
- `docs/reports/eeprom-guard.md` ("reads stay for a later importer": the importer reads through softi2c, not UHSDR's `ReadBulk`) and calib-format's "What the fork needs" (now done for 13, 16, 21). `docs/roadmap.md` item 12.

## Next
- Trace the stock's setup screens to name ids 45-59, 387 and 478-588, then decide which to carry (a table entry each). A re-import menu item (brief: Next).

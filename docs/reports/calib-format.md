# calib-format: the stock's flash sectors 14-15 and where its calibration lives

Job of 28 Nov 2026 (brief `docs/briefs/calib-format.md`), branch `calib-format`, from the V3.7.2 image in the local backup (corrected 23 Dec 2026: the backup is V3.7.2). Static reading only: no device, no `openocd`. No value from this unit's sectors 14-15 is in this report or any commit.

**The brief and the code disagree:** the brief expects the factory calibration in sectors 14-15. It is not there. Sector 14 holds the stock's own user store (channels, APRS, DMR, network). The calibration is in UHSDR's config store on an I2C serial EEPROM, under UHSDR's own ids. The job followed the code: it maps the flash block in full and lists the calibration ids.

## Commits
- `fef6719` `firmware/calib/`: C11 parser for the sector 14 block, with a host test (`firmware/test/test_calib.c`, 27 checks) wired into `make -C firmware check test`.
- `f2e7ea0` `tools/calib/`: `calib.py <backup>` prints the decoded block to stdout and writes nothing. `check.py` runs 15 checks on synthetic stores, then 8 on the backup (size, three anchors in the stock image, magic and erased tail of both sectors). It prints nothing read from the backup.
- `a310482` docs: `docs/hardware-reference.md` (flash map, a calibration line, the config-storage section corrected: it said flash), `docs/stock-firmware.md` § 6 and gap 8.

## How the stock stores and saves the block (sector 14)
- RAM image at `0x2401773c`, 0x1C690 bytes (0x71A4 words). Boot (`0x0806c4e0`, called from `0x0804b338`) invalidates the D-cache over the range and reads the first word. If its low byte is 1, it reads the whole block. If the u16 at 0 is then not 1, it zeroes the block, writes defaults (callsign "NOCALL", DMR defaults, network defaults at `0x0806a720`) and shows "Flash RESET". If the DMR valid byte (0x1C645) is not 1, it fills in the DMR defaults.
- Save (`0x0806c488`, runs only while a flag at `0x2405d3a0+0x146` is 1): sets u16 0 = 1 and byte 0x1C648 = 1, erases every sector in the range that isn't blank (bank 2, so one 128 KB erase), then programs 32-byte flash words straight from RAM. The last flash word carries 16 bytes from beyond the block, so the sector is used to 0x1C6A0. It is a whole-sector rewrite with one copy. Nothing is appended and there is no mirror in the SPI NOR.
- No checksum and no CRC; the magic word 1 is the only version mark. A save torn after the erase reads back as erased, and the stock then resets to defaults.
- Sector 15: same format and magic, different contents. No code in the app writes a block there. The bootloader holds both sector addresses as literals at `0x0800e230` (not traced): probably a copy made by the bootloader. The app reads `0x081E0000` only in UHSDR's flash EEPROM emulation (pages at 14 and 15, status `0xEEEE`/`0x0000`, ids from `0xAA01`). That code is linked but never selected: the config-store init sets the store to 5 (none) or 0 (I2C), never `0xFF`.

## Field table (offsets in the block; LE; confidence: 2 = two anchors, 1 = one, g = guess)
| Offset | Type | Meaning | Conf. |
|---|---|---|---|
| 0x0000 | u16 | magic, 1 (boot checks the low byte, then the word; save writes it) | 2 |
| 0x0002 | char[20] | APRS callsign, default "NOCALL" (reset copy; "CALL:%s", APRS-IS login) | 2 |
| 0x0016 | char[3] | APRS SSID ("SSID:%s") | 1 |
| 0x0019 | char[6] | APRS-IS passcode ("PASSWORD:%s", login line) | 1 |
| 0x001F | u8 | default 5, read by the APRS client: unknown | 1 |
| 0x0020 | u16 | current channel number (channel and rename screens) | 1 |
| 0x0022 | u8 | reset to 0: unknown | 1 |
| 0x0024 | rec[1002] × 0x74 | channels 0-1000 plus record 1001, a work copy that is copied to and from `0x240176c8` (`mla` with 0x74 in 20 functions; the records end exactly at 0x1C62C) | 2 |
| 0x1C62C-0x1C647 | 28 B | DMR defaults; 0x1C630 and 0x1C634 are u32 DMR IDs (which is own and which call: g); 0x1C63E default 0x50; 0x1C645 valid flag (2); read by the "CALLID/OWNID/SEED" code | 1 |
| 0x1C648 | u8 | set to 1 by every save | 1 |
| 0x1C64A, 4E, 52, 56 | u8[4] ×4 | IPv4: remote, local, netmask, gateway (the last three are passed together to the network setup; the order is g) | 1 |
| 0x1C65A, 0x1C65C | u16 ×2 | TCP and UDP ports (order g) | 1 |
| 0x1C65E | u8 | network flag (DHCP: g) | g |
| 0x1C660-0x1C662 | u8 ×3 | FHSS settings | 1 |
| 0x1C663-0x1C68F | | unknown, never seen accessed | unknown |

Channel record (from the channel-save code `0x08050df0`): +0x00 u16, 0x59 in record 1001 (2; unknown elsewhere); +0x02 u8, DMR channel (1 when the mode is 8; selects the DMR copy) (1); +0x03-0x17 unknown (the name: g); +0x18 and +0x1C u32 frequencies from the VFO table (1; Hz and RX/TX: g); +0x20 u8 demodulator mode (1). The settings below come from the stock's config descriptors (1 each; units g): +0x28 DSP mode, +0x34 FM tone sent, +0x38 FM tone detected, +0x3C tone burst, +0x42 FM squelch, +0x45 AF gain, +0x46 line-out gain, +0x47 mic gain, +0x48 compression + 1, +0x49 bass + 20, +0x4A treble + 20. +0x4C-0x65 is a copy of the DMR block (1). Several of these are mapped field by field in `docs/reports/chan-trace.md` (the RX/TX CAT modes at 0x21/0x22, the flags word at 0x24 with bit 7 for split, the band at 0x4B, the RIT/XIT offsets at 0x2A/0x2C stored + 60, and the DMR-defaults copy); it counts record offsets from the block, so a record offset is the block offset less 0x24. Static reading of the V3.7.6 and V3.7.7 images confirms the record layout is unchanged since V3.7.2. Some bytes stay open in that report too: 0x2E-0x30, 0x3E (DCS a guess), 0x41, 0x43, 0x44, and what the bytes in 0x66-0x73 hold.

## The calibration (not in flash)
- Store: UHSDR's ConfigStorage, kept as stock. At boot (`0x0806e1a0`) the firmware probes a 24xx-class serial EEPROM by type (table `0x080eb2a4`). The bus object is `0x240020a4`; whether that is the soft I2C bus on PH7/PH8 is not settled. It then copies 0x49A bytes from address 0 into RAM at `0x2405d994` and runs from that cache (store byte `0x2405d3a0+0x24e` = `0xAA`). Saving writes 0x498 bytes back from address 2. Setting id n is a big-endian u16 at byte 2n; there are 588 ids against upstream's 433.
- Correction (eeprom-guard-2, 30 Nov 2026): on the device the store byte read `0x00` (device-run-1 step 3). `0x00` is the steady state, where settings are read and written on the chip itself; `0xAA` holds only while a save works in the cache. The boot routine doesn't fill the cache: only a save does (`0x0806e200`, called from `0x0804a440`), so the cache holds the chip as of the last save since power-up (`docs/reports/eeprom-guard-2.md`).
- Descriptor table (24 B: type u32 with `0x10000000` on calibration entries, id u16 + pad, RAM pointer, default, min, max) around `0x080e6600`-`0x080e8440`. Calibration ids, each with two anchors (the same id and the same range as upstream 2.12.2): FREQ_CAL 75 (±1499), DBM_CALIBRATE 379 (default -25, ±100), VOLTMETER 178 (100, 0-200), PA_BIAS 7 (40, 0-70), RTC 382 (-487..488), RX/TX IQ gain and phase 17-20, 139-142, 168, 300-301, 358, 414-425 (-128..127), power per band 5 W 97-113 and full 115-131 (100, 0-220), SWR coupling 91-96, 311-312 (85, 1-250). Band 17 (ids 114, 132) is absent, and band 16 points just before band 0: the stock reorders its band list.

## Calibration screens (gap 8)
The items are UHSDR menu entries ("Freq. Calibrate", "Voltmeter Cal.", "dBm calibrate", "… 5W PWR Adjust", "… Full PWR Adjust", "… Coupling Adj.", "RX/TX IQ Balance/Phase", "RTC Calibration"). The stock adds a setup screen (`0x08055a60`, reached from `0x08057038`) with three levels, "user setup", "agent setup" and "factory setup", each behind a code of up to six digits typed on an on-screen pad ("Password ERROR"). The level-to-items map and the key path are not traced (1).

## What the fork needs

Since then, eeprom-import reads the calibration on the target (`docs/reports/eeprom-import.md`).
- 13 (IQ), 16 (meters: 379, 178, coupling), 21 (power steps: 97-131): turn on UHSDR's serial EEPROM path for this board's bus, with the same ids, read-only until the EEPROM is backed up. Our `-DPMR171_BOARD` config store in sectors 10-11 would otherwise start from defaults. The band-index order must match the stock's before the power ids are used.
- `firmware/calib/` is for importing channels and the APRS, DMR and network settings from sector 14, not calibration.

## What an SWD read (read-only, values kept local) would settle
The store byte (`0x00` in normal running, `0xAA` only during a save: `docs/reports/eeprom-guard-2.md`), the 0x49A-byte cache at `0x2405d994` (confirms the id layout and that values exist), the EEPROM's bus and address, and the bootloader's use of sector 15.

## Checks on `a310482`
`tools/calib/check.py` ok (23 checks, 0 failed); `tools/boardchips/check.py` PASS; `tools/pinmap/check.py` 84/85 pass; `make -C firmware check test`: compile clean, cat and txpolicy passed, calib 27 checks 0 failed. No dependencies added. Another job's cmake build (Android SDK, not this repository) was running; this job's builds were host compiles only.

## Out of date
`docs/roadmap.md` item 12 ("calibration from sectors 14-15") should point at the EEPROM, which is the coordinator's to change.

## Next
1. Find the EEPROM's bus and I2C address (`0x240020a4` against the PH7/PH8 soft bus), then write a read-only importer for the EEPROM cache image covering the calibration ids above.
2. Trace the setup screen: the key path to `0x08057038`, and which items each level shows.
3. Decode the unknown channel bytes, the name first.

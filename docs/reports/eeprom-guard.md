# eeprom-guard: our firmware never writes the serial EEPROM; an SWD row saves the stock's copy

Brief: `docs/briefs/eeprom-guard.md`. Branch `eeprom-guard` in both repositories. 28 Nov 2026.

## Commits
- Fork `pmr171-uhsdr`: `0f9fa399` compiles out every EEPROM writer and the detection probe under `-DPMR171_BOARD`.
- Here: `326e1cb` `tools/check-pmr171-eeprom.sh`, run by `tools/build-uhsdr.sh firmware-pmr171`; `1867bf7` the `eeprom-cache` row, its stand-in support and tests; `a2f67c8` `docs/device-runs.md`; this report in its own commit.

## The EEPROM, from the stock image (static reading of the app in sectors 1-9)
- Bus: a bit-banged I2C on GPIOH pins 7 and 8. Confidence medium-high. The stock's I2C wrappers (read, write, ready) send a handle to the HAL only when its `Instance` is I2C3, and to a soft-bus routine otherwise. Those routines drive only GPIOH (`0x58021C00`) with pin masks `0x80` and `0x100`. In the app, the only literals for I2C3 are the wrappers' own compares, so no code sets any handle to I2C3. The value the stock stores in `0x240020a4`'s `Instance` isn't traced, and I didn't work out which pin is SCL. The same handle carries register writes that look like a WM8731 codec's (registers 9 and 4), so the bus is probably shared with the codec, as in UHSDR's OVI40. That last part is a guess.
- Address: `0xA8` as a write address (7-bit `0x54`). Confidence high. This is upstream's address routine with the base changed: `0xA8`, `+8` for a 24LC1025, `+2` for a 24LC1026, and bits 16-17 for a 24CM02. Upstream uses `0xA0`, so upstream's detection would not find this chip.
- Type: not in the image. The stock picks it the way upstream does, from the chip's byte 0 when that byte isn't `0xFF`, and by probing otherwise. The saved cache settles it: its byte 0 holds the type.
- Does the stock's probe write? Yes, but only on a blank chip (byte 0 reads `0xFF`). It writes test bytes `0x66`/`0x77` at addresses 1, `0x101` and `0x201 << n`, and restores them. It also writes the type at 0 and the signature at 1. At boot (`0x0806e1a0`) it writes the in-use signature again when byte 1 doesn't read "in use". Confidence high: it matches upstream 2.12.2 call for call.

## How writes are shut off (fork, `-DPMR171_BOARD`)
- Compiled out in `misc/serial_eeprom.c`: `SerialEEPROM_24Cxx_Write`, `_WriteBulk`, the detection probe, `SerialEEPROM_Detect`, `Set_UseStateInSignature`, the `Clear_*` functions, `WriteVariable` and `UpdateVariable`. Their declarations in `serial_eeprom.h` are compiled out too, so any new caller fails to compile.
- In `misc/config_storage.c`/`.h`: `CopyFlash2Serial`, `CopyRAMCache2Serial` and `CopyArray2Serial` are compiled out, and so is the I2C branch of `ConfigStorage_WriteVariable`. `ConfigStorage_Init` doesn't detect anything: it sets `EEPROM_SER_NONE`, and the config store stays in flash sectors 10-11 (the layout check reports the store at `0x08140000-0x0817ffff`).
- The callers: the save path in `ui_configuration.c` sets `retval = HAL_OK` where upstream's keyer copy did (I chose to keep upstream's behaviour). In `ui_menu.c`, "Restore config" no longer copies to the EEPROM, and both "Reset Ser EEPROM" items show "n/a" without touching the bus.
- The read paths (`ReadBulk`, `Read`, `ReadVariable`, `CopySerial2RAMCache` and `CopySerial2Array`) stay in the source for a later importer. (Since then, eeprom-import reads the chip through the soft bus instead: `docs/reports/eeprom-import.md`.) Nothing calls them on this board, so the linker drops them.
- `pmr171_eeprom_guard`: an 8-byte table in `.pmr171_layout` ("EEro", followed by 0 write paths).
- Upstream targets are unchanged: every change is inside `#ifdef PMR171_BOARD` or `#ifndef PMR171_BOARD`.

## How the check proves it (`tools/check-pmr171-eeprom.sh <elf>`)
- It fails without the guard table, or if the table's words are wrong.
- It also fails if any of the 13 writer names appears anywhere in the image, either as a symbol or in the debug info. The firmware links with LTO, so a writer that was inlined has no symbol. Its name still sits in DWARF, though, because the fork builds with `-g3`. An ELF with no `.debug_info` fails.
- Negative test: on upstream `build/uhsdr/fw-i40h7.elf` it fails on both counts and names all 13 writers. `build-uhsdr.sh firmware-pmr171` runs this negative test whenever that ELF is there.
- There is no runtime guard, so there is no host test of one.

## The new row: `tools/swd/run.py eeprom-cache`
- It uses the same guards as the other rows, with read commands only. It never halts the core.
- It reads the store byte `0x2405D5EE` (the store at `0x2405D3A0`, plus `0x24E`), reads the `0x49A` bytes at `0x2405D994` twice, then reads the store byte again.
- It refuses (exit 2) unless the store byte reads `0xAA` both times. If the two reads of the cache differ it exits 3. In both cases nothing is saved.
- Otherwise it writes `<UTC>-eeprom-cache.bin`, mode 600, next to its record in `~/Work/pmr171-re/swd/runs/`. It prints only the size, the SHA-256 and the store byte.
- The stand-in `openocd` can now dump RAM from its `bytes` map, and a byte can have a list of values (one per read).
- New tests: the command list; the saved copy (contents, mode, no values in the summary or the record, no halt or write commands); refusals for store bytes `0x00`, `0xFF`, and `0xAA` then `0x00`; and a cache that changes between reads.

## What an SWD read would settle
- The type byte, and whether the ids line up with calib-format's table. Both come from the saved copy, read locally.
- Whether the copy matches what the stock shows, since the D-cache may lag (`docs/device-runs.md`, known limits).
- The bus pins and the address can only be confirmed by a read on the target. A full read of the chip needs code on the target, which is later and needs the owner's OK.

## Checks on fork `0f9fa399`, here `a2f67c8`
- `firmware-pmr171`: rc 0, 40 warnings. The flash-guard host test passed 59 checks with 0 failed; the layout check passed; the EEPROM check passed; its negative test passed.
- `both`: bootloader 5 warnings and firmware 40, unchanged. `check-pmr171-eeprom.sh` fails on the fresh upstream `fw-i40h7.elf` (rc 1).
- `firmware-pmr171-boot`: rc 0, 4 warnings, the layout check passed with no flash writer, and the pins check passed (11 of 11).
- `python3 -I -m pytest -q tools/swd`: 37 passed (on `1867bf7`, the row's commit).
- `make -C firmware check test`: the cat, channel and txpolicy self-tests passed, and calib passed with 0 failed.
- `build-uhsdr.sh` waited for another job's build before each run. My host-only `make -C firmware` ran while another job's 2 `make` processes were running.
- No dependencies were added and no permissions changed.

## Out of date
- `docs/roadmap.md` items 4 and 12 could now name the EEPROM's address `0xA8` and the PH7/PH8 soft bus. That edit is the coordinator's.
- The boot-test image builds with the same `PMR171_BOARD` changes, and its checks pass. I didn't compare its size with an earlier build.

## Next
1. Run `eeprom-cache` in the first SWD session, after `stock-ram`, with the owner's OK for the device hours.
2. Write a read-only importer for the saved copy (the calibration ids), then a soft-bus EEPROM driver for PH7/PH8 at `0xA8`. Its reads come first; any write comes later and needs the owner's word.

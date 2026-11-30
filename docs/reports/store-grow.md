# store-grow: the config store holds 1023 ids, broadcast FM's settings saved

Brief `docs/briefs/store-grow.md`. Written 30 Nov 2026 by the store-grow agent.

## What the limit reaches (fork `misc/v_eprom/uhsdr_flash.c`, PMR-171 path)
- Record: one 32-byte flash word, word 0 = `virtaddr << 16 | value`, word 1 its complement. `virtaddr` = 0xAA01 + id, a full 16 bits with no flag bits: id 1022 is 0xADFF, far below the 0xFFFF a blank reads as. No high bit is used, so 1023 ids need no format change.
- Transfer: `pmr171_finish_transfer` copies ids 0 to `NB_OF_VAR - 1`, one record each: at most 1023 records plus the receive and valid marks, 1025 of a sector's 4096 slots (25 %), leaving about 3070 writes before the next transfer (it was about 3580 at 511).
- Off by one found: the `#error` allowed `MAX_VAR_ADDR == NB_OF_VAR`, but the transfer loop stops below `NB_OF_VAR`, so such an id would be lost at the next transfer. The check is now `>=`.
- RAM: `config_ramcache` is sized by `MAX_VAR_ADDR` (2 bytes an id), not `NB_OF_VAR`: 990 to 1046 bytes (+56) for ids up to 522. The host test's model arrays follow `NB_OF_VAR` (host only).
- Serial EEPROM: unchanged and unreachable on the PMR-171. `ser_eeprom_type` is `EEPROM_SER_NONE`, `configstore_in_use` is never `I2C`, so `ConfigStorage_CopySerial2RAMCache` (bulk read of `MAX_VAR_ADDR*2+2` bytes) and the backup menu's `CopySerial2Flash` never run; every EEPROM write path stays under `#ifndef PMR171_BOARD`. The bulk length grows 990 to 1046 bytes only in that dead path, still below the keyer memory at 0x1000.
- Transfer time (estimate, not measured on the radio): each id does two backward scans (new page, then old page, up to 4094 slots), so about 1023 x (4094 + 1023) = 5.2M flash-word reads at worst, about twice the 2.4M at 511; my guess is under half a second at 480 MHz, plus up to 1025 flash-word programs and one 128 KB sector erase (the erase is the same as before). No watchdog is started by our firmware (no IWDG driver compiled in).

## Items

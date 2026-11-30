# store-grow: the config store holds 1023 ids, broadcast FM's settings saved

Brief `docs/briefs/store-grow.md`. Written 30 Nov 2026 by the store-grow agent.

## What the limit reaches (fork `misc/v_eprom/uhsdr_flash.c`, PMR-171 path)
- Record: one 32-byte flash word, word 0 = `virtaddr << 16 | value`, word 1 its complement. `virtaddr` = 0xAA01 + id, a full 16 bits with no flag bits: id 1022 is 0xADFF, far below the 0xFFFF a blank reads as. No high bit is used, so 1023 ids need no format change.
- Transfer: `pmr171_finish_transfer` copies ids 0 to `NB_OF_VAR - 1`, one record each: at most 1023 records plus the receive and valid marks, 1025 of a sector's 4096 slots (25 %), leaving about 3070 writes before the next transfer (it was about 3580 at 511).
- Off by one found: the `#error` allowed `MAX_VAR_ADDR == NB_OF_VAR`, but the transfer loop stops below `NB_OF_VAR`, so such an id would be lost at the next transfer. The check is now `>=`.
- RAM: `config_ramcache` is sized by `MAX_VAR_ADDR` (2 bytes an id), not `NB_OF_VAR`: 990 to 1046 bytes (+56) for ids up to 522. The host test's model arrays follow `NB_OF_VAR` (host only).
- Serial EEPROM: unchanged and unreachable on the PMR-171. `ser_eeprom_type` is `EEPROM_SER_NONE`, `configstore_in_use` is never `I2C`, so `ConfigStorage_CopySerial2RAMCache` (bulk read of `MAX_VAR_ADDR*2+2` bytes) and the backup menu's `CopySerial2Flash` never run; every EEPROM write path stays under `#ifndef PMR171_BOARD`. The bulk length grows 990 to 1046 bytes only in that dead path, still below the keyer memory at 0x1000.
- Transfer time (estimate, not measured on the radio): each id does two backward scans (new page, then old page, up to 4094 slots), so about 1023 x (4094 + 1023) = 5.2M flash-word reads at worst, about twice the 2.4M at 511; my guess is under half a second at 480 MHz, plus up to 1025 flash-word programs and one 128 KB sector erase (the erase is the same as before). The fault path (`pmr171_fault.c`) starts the IWDG, and on the next boot `Pmr171Fault_WdgBoot` stretches it to about 32 s before the store starts (fm-review N3); a page transfer is estimated well inside that, not measured.

## Items
1. **1023 ids** (fork `107bb24e`): `NB_OF_VAR` 0x3ff under `PMR171_BOARD`, 0x1ff on every other board (their 16-bit F4/F7 format is untouched). `#error` now `MAX_VAR_ADDR >= NB_OF_VAR`. Host tests (`7c24988`): the stub now takes `NB_OF_VAR` from the fork's `config_storage.h` (it had its own copy), so every old case runs at 1023 ids; new cases: ids 512-523, 700, 1000 and 1022 write, read back and survive transfers both ways; a store built by hand in the old format with ids 1-494 (and newer copies of every 7th) boots with nothing written or erased, reads back unchanged, and keeps its values through a transfer; a full transfer of 1023 ids programs exactly 1025 flash words and leaves 1025 of 4096 slots used. Not run against the old code; by reading, at 0x1ff the new cases stop at their first check (`NB_OF_VAR == 0x3ff`).
2. **Broadcast FM saved** (fork `107bb24e`): the `<= MAX_VAR_ADDR` guard is gone, ids 513-522 and their rows unchanged, `EEPROM_FIRST_UNUSED` 523. On/off is still not a row (start-up off). Build check: a new `#error` in `ui_configuration.c` fails any PMR-171 build where 513-522 are not below `EEPROM_FIRST_UNUSED`, so the rows can't drop out silently again; the host test writes and reads back 513-515, 518 and 522 across transfers.

## Warnings and costs
- The two power-loss cases now cut each of 1027 steps (was 515) and take about 100 s each on this machine (the whole flash store suite 3.5 min, was under a minute): their time limit is 600 s, every other case keeps 60 s.

## Checks (main `7c24988`, fork `107bb24e`)
- `make -C firmware check test`: exit 0, flash store 17/17 (14 before, 3 new); `make -C firmware hamlib`: exit 0.
- `firmware-pmr171`, `-rx`, `-negtest`: rc 0, 37 warnings each, as at the base; `both`: 5 and 38, as at the base. Layout, EEPROM and pin checks pass; flash guard 59 checks, 0 failed.

## A device run would confirm
1. Boot on the current store (ids up to 494): every setting as before, nothing reset to defaults.
2. Set FM frequency, volume and a preset, power off and on: they come back, FM starts off.
3. Enough setting changes to force a transfer (about 3070 writes): settings kept, and the transfer's time (my estimate above is a guess).

## Next
The coordinator merges both `store-grow` branches; then the Opus xhigh read of `broadcast-fm` with `store-grow` named in the brief.

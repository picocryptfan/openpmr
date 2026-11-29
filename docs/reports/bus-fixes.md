# bus-fixes report

Job: `docs/briefs/bus-fixes.md`, 29 Nov 2026. Here branch `bus-fixes` from `36afd45`; fork branch `bus-fixes` from `origin/pmr171` `babf2b2f`. No device, no flashing.

## Items

1. EEPROM check 2 (`tools/check-pmr171-eeprom.sh`): writer names now come from `nm --defined-only` (suffixes after the first `.` cut) and every `DW_AT_name`/`DW_AT_linkage_name` in `objdump --dwarf=info`, plus the old whole-string search. Negative case `tools/eeprom-negtest/tail_writer.c`: `SerialEEPROM_Detect` called by `X_SerialEEPROM_Detect`, linked as a small ARM ELF by `tools/build-uhsdr.sh firmware-pmr171` (`eepromtail`), which also asserts the ELF holds the name only as a tail. Before: the old check reports no writer on it (0 lines); after: `EEPROM writers in the image: SerialEEPROM_Detect`. On the master build's ELFs: passes `fw-i40h7-pmr171.elf`, fails `fw-i40h7.elf`, 1.5 s for both. Commit `6a92508`.

## Next

Item 2 in the fork (`RadioManagement_SwitchTxRx_Possible`).

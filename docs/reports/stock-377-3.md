# stock-377-3: stock-377-2's leftovers (10 Dec 2026)
Brief `docs/briefs/stock-377-3.md`. Static only: no device, SWD, serial port or build. Old: V3.7.2 (the SWD backup's app); new: V3.7.7 (`FW-NEW.bin`, SHA-256 f5886b47fd371b2e...), both at `0x08020000` through `tools/stock-ana.sh`, listings and diffs in scratch, deleted at the end. Addresses old → new. "Same" = the same instructions once addresses, moved fields and block order are set aside. No unit values. Inferences are marked.

## 1. The boot dispatcher: a start saves only after a person answers a dialog that shows when setting id 40 is 0 (high)
- `0x08056378` → `0x08056844`, called by the boot routine `0x0805660c` → `0x08056ad0` (`0x08056adc`). Same in both: a sorted, address-free comparison differs only in the moved fields (+0x5b5 → +0x5b1, +0x1e1 → +0x1dd, +0x5b8 → +0x5b4) and jump-table words. It is setup-trace's second code pad.
- Its first test is the byte ts+0x5b1 (`0x0805684a`): setting id 40, 0-1, default 0, in both (descriptors `0x080e7e4c` → `0x0811c060`), the flag settings-trace-4 § 3 found as menu item 95 (its RESET clears it). The settings load it from the serial EEPROM at start (stock-firmware.md, settings storage).
- Flag set (every normal start): reads the chip's unique ID word 0 (`0x0806e964` → `0x0806e948`, `0x1ff1e800`), reads a 16-bit value from the SPI NOR (`0x0806d9be`, NOR byte 2 x 0x1ac + 1, result unused), and if ts+0x5b4 (id 428, `0x0811c690`) differs, stores the ID word there in RAM. No save, no write (`0x08056a7c`-`0x08056aa2`).
- Flag clear: a dialog with two choices and a key loop (`0x0805689e`-`0x080568cc`). The code choice takes digits (key codes 19-28) and the code check (`0x080504c8`); agent or factory sets ts+0x5b or +0x5a and returns, no save. The other choice (`0x0805694a`-`0x08056996`): ID word 0 → ts+0x5b4; a fixed 16-bit value to the same NOR slot (`0x0806da0c`, which writes only if it differs, through `0x0806d914`, a read, erase-if-needed and program of the NOR's 4 KB sector 0); the RTC date into the user block +0x1b0-+0x1b2; id 40 = 1; **ts+0x1dd bit 0 set**, UHSDR's Transmit Disable (settings-trace-4 § 1; stock-377-2 § 3's refusal bit); then the settings save `0x08051604` → `0x0804aa00` → the 0x498-byte EEPROM write-back `0x0806f2d4`.
- The boot routine's 19 other callees reach no save, no EEPROM write-back, no MCU flash program (`0x0806d464`) and no NOR write (`0x0806d914`) (`stock-ana.sh reach`, direct calls only). The graph's path dispatcher → `0x0806da0c` → `0x0806d588` is an artefact: `0x0806da0c` ends at `0x0806da36`; `0x0806da38`, a separate wrapper, calls the sector-14 save.
- For a tester: a radio whose id 40 holds 1 never saves at a start; calibration changes only at a save the person causes (power-off, menus), and then the RAM copy goes back whole. A radio whose id 40 is 0 shows the dialog at start; the non-code choice saves and switches TX off (TX Disable), which the person must switch back on.

## 2. Differences, ranked by how much they could bear on HF power and V/UHF drive
(in progress)

## Left
Next: item 2 (the tail of `0x08047670`, register 0x50 in V3.7.2), then item 3 (V/UHF bit setters), then item 4.

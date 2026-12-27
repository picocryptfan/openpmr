# More flash room for the firmware: a design

Written 8 Dec 2026 01:15 UTC (flash-design), from master 08649cec and the fork as checked out there. Design only: nothing built or run. "Code" marks what was read from the code or a report, "guess" what wasn't checked.

## 1. Where the room is, and where it isn't

- The chip: 16 sectors of 128 KB; bank 1 is sectors 0-7, bank 2 is 8-15. The app: code in 1-7 (`rom`, 896 KB), read-only tables in 8-9 (`rom2`, 256 KB, `.bank2_ro`). Settings and the 4 key slots in 10-11 (UHSDR's page store, `uhsdr_flash.c`), channels in 12-13 (`firmware/chanstore`, CHS1), the stock's user store in 14 and an older copy in 15 (code).
- A stick erases sector 1 up to the sector holding the file's last byte (`docs/reports/usb-update.md`). So every sector the image uses is erased by every stick update, and a store can only sit above the image.
- Bank 1 can't grow: 1-7 is all of it. Moving the stores up gives room only in bank 2, and bank 2 today takes read-only tables only (layout check 5: no code in bank 2). On its own, then, a store move helps tables (word lists, fonts, help texts, decoder tables read from the main loop), not code. Code is what fills bank 1 (about 81-87 KB free on today's branches, per the brief). So the pick (§4) pairs the store move with a rule change: functions reached only from the main loop may live in bank 2.
- Why that rule holds, the same as for the tables (code: `uhsdr_flash.c` `Flash_Erase` polls to the end; `docs/reports/flash-room.md`): the stores erase and program only from the main loop, which waits in bank 1 until done, and interrupts run from bank 1. So nothing fetches bank-2 code during an erase, provided no handler reaches it.
- Pool for the move (flash-budget §1, 3 Dec): UHSDR UI 128.9 KB, our fork glue 114.8, our `firmware/` modules 64.3. Guess: half of that runs only from the main loop, so about 100-150 KB could leave bank 1.

## 2. The options

| | stores | image | room for the image in bank 2 | store work | sectors 14-15 |
|---|---|---|---|---|---|
| today | settings 10-11, channels 12-13 | 1-9 | 256 KB | - | only read |
| A | one combined store in 12-13 | 1-11 | 512 KB (+256) | new layout, one migration | only read |
| B | one combined store in 14-15 | 1-13 | 768 KB (+512) | A's layout, a second move | backed up, then ours |
| B1 | settings 14-15, channels 12-13 | 1-11 | 512 KB (+256) | small | as B |
| A2 | both stores with one spare sector, 11-13 | 1-10 | 384 KB (+128) | both stores' sectors become variable | only read |

- **Two stores can't share two sectors as they are.** A sector erases whole, so each store needs its own pair. Both in 12-13 (A) or both in 14-15 (B) needs one combined store; that store is the first job of A and of B alike.
- **They don't fit as they are, either.** A channel entry is 4 flash words (128 B for 116 stock bytes): 1000 channels are 4000 of a sector's 4095 words (code: `docs/reports/channels-store.md`). Settings are one word per id (up to 1023), keys 2 words a slot. All of it in one sector: about 5,100 words. So the combined store packs at each copy.
- B1 gives A's room but with all of B's 14-15 work and its first-install gap (below). A2 keeps both layouts but gives half A's room for nearly the same work. Neither is picked.

## 3. The combined store (CHS2), for A and later B

- Two sectors, A/B as the channel store is now: a header word (magic `CHS2`, generation, layout 2, model, counts, CRC-32), then a **base** written at each copy: the settings (1023 u16, CRC), the 4 key slots (48 B each, as now), a 1000-bit map of channels in use, the used channels' 116 stock bytes packed back to back, and the used exts (16 B each). After the base, a **log** of 32-byte entries as now: channel 4 words, ext 1, key 2, settings 1 word of up to 6 id-value pairs (a save batches what changed). The log's first word, written right after the header, holds the copy's generation again (entry type 8, 23 Dec 2026): when a header no longer checks, it says which of the two copies is newer. The last good entry wins; a full sector copies to the other, header last; the old one is marked, and `chanstore_service` erases it later.
- Worst case, all 1000 channels, every setting and every key: a base of about 3,700 words, leaving about 390: about 95 channel edits or 390 to 2,300 setting changes between copies. A new ext is refused under 64 free words (32 today), so settings and channel edits always fit. Today, with 1000 channels, only 63 can have an ext; here several hundred can, once a copy packs them.
- `uhsdr_flash.c`'s `Flash_ReadVariable`, `Flash_WriteVariable`, `Pmr171Flash_KeyGet` and `KeyPut` become wrappers over the store; the page code stays only as a read-only reader for the migration. The store's guard narrows from 10-13 to 12-13.
- Each copy is one erase (1-4 s with the main loop held, as now; datasheet figure from memory, `channels-store.md`). Endurance (guess, the H743's 10,000 cycles): fine even at one copy a day.

## 4. The pick: A now, B only when 512 KB of bank 2 is full

**A** gives 256 KB and never writes 14-15, so going back to stock stays as it is, and it fixes a gap: today a V3.7.7 stock file (about 1.37 MB, reaches 11) erases our settings on a round trip; under A it never reaches our store.

How settings, keys and channels survive, on radios on OpenPMR now (test builds since test.6, and the owner's):
1. **Release R1** carries CHS2 and the migration, its image still in 1-9. At boot, with no CHS2 header in 12 or 13: read the valid settings page (10 or 11) with its key slots, and the current CHS1 sector; write CHS2 into the other channel sector (erased first: it holds the old copy CHS1 would erase next), header last; then mark the CHS1 sector. A cut before the header leaves both old stores whole, and the next boot starts over. Sectors 10-11 are read, never written again.
2. **R2** may run into 10-11, and keeps the v1 settings reader (changed 24 Dec 2026, `docs/reports/layout-11.md`): it reads a page only in a sector its own image doesn't reach, so an R2 that ends in sector 9 still moves the settings of a radio that skipped R1. R1's writer stops at sector 9, so the first release with the 1-11 writer must itself end in sector 9, or the cable can't carry anyone past it: `PAST_9` in `tools/check-pmr171-layout.sh` holds the image there until the owner opens 10-11. Land R1 before the next beta, so few radios ever carry the old stores.
3. **Skipping R1 by stick** loses the settings and keys (the stick erases 10-11 first); channels still migrate. The radio's "SETTINGS, KEYS LOST" line needs a channel store in 12-13: a radio that never wrote one starts on the defaults, TX lock's included, and says nothing. R2's first boot says so: restore the settings from the app's backup (`web/settings.js` keeps one beside the channels); keys are typed again (the backup holds none, `docs/hop-crypt-design.md`). **By cable** the app refuses an image past sector 9 to a radio that doesn't report CHS2 (a new HELLO_ACK capability bit) and offers R1 first.
4. **Going back below R1**: the old build sees CHS2 in 12-13 and opens it read only (the layout rule), with settings as at the migration. Say so in the release notes.

What each path needs under A:
- **Stick:** `make-update.py` `APP_END` 0x08180000 (files up to 1,441,792 B, end of sector 11; the bootloader's own limit is 1,966,080); a stick erases 1-11 at most. Ours over stock: as now, sector 14's channels imported once, into CHS2. Stock over ours: 1-11 (V3.7.7) or 1-9 (V3.7.6) erased, 12-13 kept, 14 as the stock left it; back to OpenPMR keeps settings and channels.
- **Cable update:** `fwwriter` `FW_APP_END` and its update guard 1-11, its erase list over 1-11; `fwimage.js`, `dfu.js`, `serial-update.js` limits; FLASH_READ inside 1-11; `docs/protocol.md`. An older page still refuses a big image (safe).
- **Backup:** the firmware backup reads 1-11; the settings and channel backup over the link is unchanged.
- **Way back to stock:** the stock's own `FW-NEW.bin` on a stick, nothing else: 14-15 never written.
- **Tools and checks:** linker `rom2` 512 KB; `check-pmr171-layout.sh` (`APP_HI`, store 12-13, check 5's range, a floor for bank 2); `pmr171_flash_guard.h` and its test (refuse 0-11 and 14-15); the read probe from sector 12; `tools/swd/run.py` (`verify-app`, `restore-all`, `flash-boot-test` over 1-11) and its tests; docs `install.md` (the table), `hardware-reference.md` (flash map), `serial-update.md`, `hop-crypt-design.md` (keys' place).

**Code in bank 2** (with A, for bank 1's sake): a `.bank2_text` section set by a function attribute (file placement doesn't survive `-flto`; guess that the attribute does, to check on the first build). Check 5 then: no handler reaches a bank-2 function by direct calls, as for the tables, and every place a bank-2 function's address is taken is on an allowlist reviewed once (app and screen tables), since a handler calling through a pointer would stall interrupts for a whole erase: audio drops, a late PTT release, the watchdog. MPU: a region over 8-11, cacheable and executable, above region 2 (8-11 are never written while the app runs; the writer cleans and turns off the caches first); 12-15 stay uncached. Speculative fetches into bank 2 during an erase are a guess to settle on the radio (job 7).

**B, later:** CHS2 moves from 12-13 to 14-15 the way R1 moved it (one release moves, a later one grows). Before that: FLASH_READ of 14-15 (read only) and the app keeping that backup with its SHA-256, keyed by the chip's unique id; a restore that writes 14, then 15, the stock's magic word last (the stock block has no checksum, so a torn restore must not look valid). The gaps: a first install from stock has nowhere to save settings until the app has made that backup (the stock has no open protocol, so it can't come before the stick): settings in RAM and a "Connect the app to finish setup" screen; and going back to stock needs the app's restore first. The stock rebuilding sector 14 is not a restore: a block without magic 1 is reset to defaults, "Flash RESET" and callsign NOCALL (`docs/stock-firmware.md`, read from code, not seen), so the user's stock channels, APRS and DMR data are gone. **Proof before any write to 14-15**, on the radio with the owner there: (1) the app's backup of 14-15 equals the SWD dump byte for byte, and `verify-protected` passes; (2) with the owner's OK and the ST-Link restore tested, a test build overwrites 14 and 15 and the app's restore puts them back: SWD read equals the dump; (3) the same with a cut mid-restore (SWD reset at a breakpoint after k programs): the next boot finishes it, equal again; (4) stock V3.7.7 by stick then shows the owner's channels, APRS callsign and DMR ids, with no "Flash RESET"; (5) the calibration read from the serial EEPROM is the same before and after.

## 5. The 64 KB floor

24 Dec 2026: 24 KB for one release, 1.0-beta1-test.15, the last image that ends in sector 9 (batch 11: 46,076 B free before its last branches). 25 Dec 2026: the release after it uses sectors 10-11 (`PAST_9=1`, `docs/reports/layout-11.md`), and the floor is 64 KB again.

Still right for bank 1. `docs/working.md` doesn't say why it exists (the brief says it does); my reading of `flash-budget.md` and STATUS item 29: it is the margin for one round of merges (merge check 27 fell to 62,428 B when two branches landed together), and bank 1 is the only home for handler and DSP code, which grows with each decoder (JS8's LDPC tables stayed there). Bank 1 never grows, so keep 64 KB. Once code can go to bank 2, add a floor there too (32 KB free in the image's bank-2 part, guess at the size), and write the reason into `docs/working.md`.

## 6. Jobs, in order

1. `store-v2` (Opus high): CHS2 in `firmware/chanstore` (base, settings and key entries, packing), the migration from the settings page and CHS1, the wrappers in `uhsdr_flash.c`, guard 12-13. Tests: `test_chanstore` and `test_flash_store` with a cut at every step of a copy and of the migration, 1000 channels with every setting, a v1 radio's store kept whole, the guard test. Radio: none.
2. `store-v2-review` (Opus xhigh): the flash writes, the migration and the power-cut cases. Radio: none.
3. `store-v2-device` (Sonnet runner, the owner's OK for the flash write): SWD save of 10-13 and the app's backups first; flash R1; settings, keys and channels as before; a cut at three migration steps by SWD breakpoint and reset; a stick round trip to stock V3.7.7 and back.
4. `bank2-code` (Opus high, fork and here): `.bank2_text`, check 5 for code (direct calls, the allowlist) with negative tests in `tools/layout-negtest/bank2-negtest.sh`, the MPU region over 8-11; move one cold module as the trial. Tests: both builds, layout check, panelsim. Radio: in job 7.
5. `layout-11` (Opus high): the image to 1-11, every file in §4's paths, the HELLO_ACK bit and the app's refusal. Tests: `test-make-update.py`, `test_fwwriter`, `web/test`, `tools/swd/test_run.py`, the guard test, the layout check's negative tests. Radio: in job 7.
6. `layout-docs` (Sonnet): `install.md`, `hardware-reference.md`, `serial-update.md`, `hop-crypt-design.md`, `protocol.md`, the floor's reason in `working.md`, README's what works.
7. `layout-device` (Sonnet runner, the owner's OK): a stick install of an image reaching sector 11, then stock and back; a cable update across sector 9; a store copy with a bank-2 screen open; the longest interrupt gap during an erase (DWT counter in the audio interrupt, read over SWD), audio unbroken. No key-up.
8. Later, for B only: `stock-backup` (FLASH_READ of 14-15 and the app's backup, read only, worth doing early), then `stock-restore` and its proof (§4), then the move.

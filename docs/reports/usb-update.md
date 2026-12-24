# usb-update: the stock bootloader's USB stick update

Brief `docs/briefs/usb-update.md`. Branch `usb-update`, from `bb25810`. Static reading of the bootloader in the SWD backup (sector 0) with `STOCK_ANA_PART=boot tools/stock-ana.sh`, and of the app for boot requests (corrected 23 Dec 2026: the backup is V3.7.2). No device run. The bootloader is UHSDR's own (`uhsdr/mchf-eclipse/src/bootloader/`, built from an `ovi40-h7` tree) with small changes; every fact below was checked in the stock code, the upstream source only guided the reading.

## What starts an update (high, unless marked)

- Boot (`0x08003228`): a delay (short when the RAM word `0x38000000` holds `0x55`, the bootloader's own "rebooted" mark), board init, 50 ms. Then, if PB2 reads high (key not held) and the USB state is idle, it checks the app and jumps; else it falls through to the update screen and the USB host loop.
- PB2 is key code 3 in `docs/hardware-reference.md`, a key with its own pin, low when held. The manual says hold Power; whether PB2 is the Power key or another key is not traced (medium: a device run settles it).
- The stick is not looked for on a normal boot: USB host starts only after that check (upstream order; the stock's main loop polls USB only in update mode). Medium.
- No flag from the app: the app never loads `0x38000000` (no move or PC-relative load of it in 1.37 MB; 25 data words, none read by code) and has no `FW-NEW` string. The bootloader's other RAM words: `0x99` jumps to the chip's ROM bootloader, `0x66993300` jumps straight to the app. High.
- No valid app and no key: the stack check fails and it drops PC13 (the power hold, `0x080026b8`), so the radio switches off. With the key held it never checks the app, so a blank or broken app can still be replaced by stick. High.
- No stick: the update screen stays until power off. Empty stick or no file: error 2. Over 8 GB: no size check in the code; such sticks are normally exFAT, and FatFs then finds no FAT, so error 2 (guess).

## The file (high)

- FatFs on USB host MSC, drive `0:`, exact name `0:FW-NEW.bin` (FatFs matches 8.3 names without case).
- Checked: only the size, at most `0x1E0000` (1,966,080) bytes, else error 3 before anything is erased. No header, CRC, version or vector check before flashing; the stack check runs only at the next boot.

## The flash (high)

- Unlock, then erase from sector 1 (start fixed at `0x08020000`) to the sector holding the file's last byte, one sector per call, ascending, stopping at the first failure (error 7). The size decides the range: a 1.37 MB stock file erases 1-11 (our config store in 10-11 goes); any file over 1,703,936 bytes reaches 14-15. Sector 0 is never erased or written. Sectors 12-15 survive a stock-sized file.
- Then reads 32 KB at a time and writes 32-byte flash words from `0x08020000`. The last word is written whole: bytes past the file's end come from the buffer's previous contents (stale), so a file should be padded to 32 bytes. The write wrapper returns success whatever the HAL says, so error 6 never shows and a failed write is not seen. No read-back or verify. A read failure gives error 5. Then lock, close.
- Failure part way: the vectors are written first, so an interrupted write leaves a valid stack pointer and a broken app that the next boot jumps into. Holding the key still reaches the update screen, so the stick recovers the unit while sector 0 is intact, and no update path touches it.

## After 100% (high)

- Shows "Finished" and "Remove USB drive to reboot", waits for the key to be released, then for the stick to be removed, then resets with `0x55` (short delay) and boots the app if the key is not held. It does not reflash by itself; the manual's warning fits a restart with the key held and the stick still in (guess).
- An error shows its number and text and blinks the count forever: power off.

## Error codes (ours)

0 none; 1 USB problem; 2 file not found or stick not readable; 3 file too big; 4 backup write failed (upstream's FW-OLD backup, not called here); 5 file read failed; 6 flash write failed (never raised, see above); 7 erase failed; 8 write protected.

## Items

- Item 1 above. Item 2 (`bfec178`): `tools/make-update.py` pads with 0xFF to 32 bytes and refuses an image under 8 bytes, a stack pointer not strictly inside `0x24000000`-`0x24100000`, a reset vector that is even or outside the image, and anything past `0x08140000` (sector 9's end). Test `tools/test-make-update.py`, 11 made-up images, new, so no failing run before it.
- Item 3: `docs/install.md`, draft, every step marked untried. Item 4: `docs/stock-firmware.md` § 6 and gap 7, `docs/hardware-reference.md` flash map and USB.

## For the next review

- Stock to ours by stick leaves the end of the stock app (code bytes) in sectors 10-11, where our config store lives. Our store must treat that as unformatted and erase it, not read it as settings. Not checked here (the fork is out of scope).
  - Correction (30 Nov 2026): on this unit the stock app ends in sector 9 (`0x0813347F`) and sectors 10-13 are blank in the flash backup; the vendor's update file also ends in sector 9 and is a different build from the one on this unit (a guess from comparing them). So a stick update with our image leaves stock code in sectors 6-9, outside our image, and sectors 10-11 start blank.
- The update key: a device run (owner's OK first) should confirm which key pulls PB2 low, the screens, and that a stick left in does not reflash on a normal power-on.

## Checks

- `tools/test-make-update.py`: 11/11 on `bfec178` (tool unchanged since).
- `tools/build-uhsdr.sh firmware-pmr171` on `c65af2f` (later commits docs only): rc 0, 0 errors, layout, eeprom, pins and SAI checks ok. `tools/make-update.py` on its `.bin`: 568,048 bytes padded by 16 to 568,064, sp `0x2407fff8`, reset `0x080202f9`, erases sectors 1-5. The `FW-NEW.bin` was deleted after.
- On `72d699f`: `make -C firmware check test` exit 0, every suite passed (cat and channel manager, txpolicy, calib, rfpath, bk4819, exp4, lsb, battery); panelsim 5/5 scenes.

## What a device run would confirm

1. Which key pulls PB2 low at power-on, and that the update screen shows with no stick.
2. A stick update of our `FW-NEW.bin`: progress, "Finished", restart once the stick is out.
3. A normal power-on with the stick in boots the app and does not reflash.
4. Our config store starting clean over the stock's leftover bytes in sectors 10-11.
5. Going back with the stock's file: channels in sector 14 and calibration intact.

Commits: `bfec178` tool and test; `e44f89c` install guide and docs; `c65af2f`, `72d699f`, `f6bcde6` and this one: report.

Next: coordinator review and merge; then a device run of the list above, with the owner's OK and an SWD backup first.

# nor-flash: report

Brief `docs/briefs/nor-flash.md`. Branch `nor-flash` in both repositories.

## A. What the stock does with the chip (V3.7.6, static, image base 0x08020000)

- Driver (one copy, 0x0806df48-0x0806e40c): select PG3 low by a BSRR store (0x0806df48), high (0x0806e130), one-byte SPI2 exchange (0x0806e108). Commands sent: 03 read (0x0806e18c), 06 write enable (0x0806e17a), 02 page program (0x0806e1fc, 256-byte pages), 20 4 KB erase (0x0806e298), and a status read that takes a register number (1: 05, 2: 35, 3: 15; only 05 is reached, from the busy poll at 0x0806e1ec). The 35 seen before is in that status routine, not a separate use.
- No 9F, 90, AB or 5A anywhere in the driver's calls: the stock never reads the chip's ID, size or SFDP. Size and maker are not known from the image; only a device read settles them.
- Write path (0x0806e2e4): the usual read-modify-write of a whole 4 KB sector through a 4 KB RAM buffer (0x2403e694): read the sector, if the target bytes are all FF program in place, else erase the sector and program the buffer back.
- Use: 16-bit values in slots, big-endian, slot n at NOR byte 2n+1 (0x0806e388); read (0x0806e38e), write (0x0806e3b8), write-if-changed (0x0806e3dc). One caller only (0x08056bb0, the routine that holds the "Password ERROR" text, reached from 0x08056e44): slot 428 (bytes 0x359-0x35A) is written with 1000 when it differs, and read back later. What the value means is not known.
- So at run time the stock writes only NOR sector 0 (0x000-0xFFF), and only bytes 0x359-0x35A change (the rest of the sector is written back as read). No fonts, pictures, voice, DMR, music, settings or channels come from the chip (no other read path exists); settings live in internal flash bank 2 (`docs/reports/calib-format.md`).
- Factory data: not known. Anything a factory tool or the bootloader put on the chip outside slot 428 is invisible to this static read; the bootloader's strings name a SPI flash and `Flash RESET` (`docs/stock-firmware.md`), not traced here. A full dump (`nor-read`) settles both.
- SPI2 for the chip in stock: 8-bit, mode 0, kernel clock / 4 (board-chips); 3-byte addresses only, so at most 16 MB is addressed.

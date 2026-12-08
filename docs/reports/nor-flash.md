# nor-flash: report

Brief `docs/briefs/nor-flash.md`. Branch `nor-flash` in both repositories (main repo, fork `uhsdr/`).

## A. What the stock does with the chip (V3.7.6, static, image base 0x08020000)

- Driver (one copy, 0x0806df48-0x0806e40c): select PG3 low by a BSRR store (0x0806df48), high (0x0806e130), one-byte SPI2 exchange (0x0806e108). Commands sent: 03 read (0x0806e18c), 06 write enable (0x0806e17a), 02 page program (0x0806e1fc, 256-byte pages), 20 4 KB erase (0x0806e298), and a status read that takes a register number (1: 05, 2: 35, 3: 15; only 05 is reached, from the busy poll at 0x0806e1ec). The 35 seen before is in that status routine, not a separate use.
- No 9F, 90, AB or 5A anywhere in the driver's calls: the stock never reads the chip's ID, size or SFDP. Size and maker are not known from the image; only a device read settles them.
- Write path (0x0806e2e4): the usual read-modify-write of a whole 4 KB sector through a 4 KB RAM buffer (0x2403e694): read the sector, if the target bytes are all FF program in place, else erase the sector and program the buffer back.
- Use: 16-bit values in slots, big-endian, slot n at NOR byte 2n+1 (0x0806e388); read (0x0806e38e), write (0x0806e3b8), write-if-changed (0x0806e3dc). One caller only (0x08056bb0, the routine that holds the "Password ERROR" text, reached from 0x08056e44): slot 428 (bytes 0x359-0x35A) is written with 1000 when it differs, and read back later. What the value means is not known.
- So at run time the stock writes only NOR sector 0 (0x000-0xFFF), and only bytes 0x359-0x35A change (the rest of the sector is written back as read). No fonts, pictures, voice, DMR, music, settings or channels come from the chip (no other read path exists); settings live in internal flash bank 2 (`docs/reports/calib-format.md`).
- Factory data: not known. Anything a factory tool or the bootloader put on the chip outside slot 428 is invisible to this static read; the bootloader's strings name a SPI flash and `Flash RESET` (`docs/stock-firmware.md`), not traced here. A full dump (`nor-read`) settles both.
- SPI2 for the chip in stock: 8-bit, mode 0, kernel clock / 4 (board-chips); 3-byte addresses only, so at most 16 MB is addressed.

## B. Read-only driver (nothing flashed, no device used)

- `firmware/norflash/` (f0abac45, e49ec2e5): commands 03, 05, 9F, 5A only; `norflash_guard` ('NFro' 03 05 9F 5A) is the list the gate `norflash_cmd_ok` reads; JEDEC capacity code and SFDP density (both JESD216 forms) to a size, SFDP first, capped at 16 MB; reads in 256-byte transactions, bound by the size. Host test `test_norflash`: all 256 command bytes (4 pass), a refused command never reaches the bus, sizes, bad SFDP, no chip, bus failure, reads at any start and length.
- Fork glue `drivers/pmr171/pmr171_nor_glue.c` (fork 0b3ec7c9): `Pmr171Nor_Xfer` is the one place PG3 goes low; it refuses a command outside the list before the select, and shares SPI2 as the BK4819 glue does (not from an interrupt, not during a panel transfer, 8 MHz, mode 0). `Pmr171Nor_Poll` in the CAT poll list: the probe on the first main-loop passes (50 tries on a busy bus), then any chunk `nor-read` asks for. RAM struct `pmr171_nor` (48-byte header, 4 KB buffer, 4144 B .bss).
- Check `tools/check-pmr171-nor.sh` in `tools/build-uhsdr.sh` (2564bd4b): the list's 8 bytes in the image, no NOR writer's name in symbols or debug info, `Pmr171Nor_Xfer` calls the gate. Negative test `tools/nor-negtest/rogue_nor.c` (06 in the list, `norflash_sector_erase`, an ungated select): fails all three. The pin check holds PG3 low to `Pmr171Nor_Xfer`.
- Build 1 found LTO had folded the list into compares (check 1 failed: a finding, not hidden); the list is now `used` and read through a volatile pointer (e49ec2e5).
- Runner row `nor-read` (e49ec2e5): needs the running ELF and `--write` (it writes only the two request words in RAM; checked per command), RDP level 0; prints the ID and size, dumps the chip in 64-chunk sessions (one retry with a longer wait) to `~/Work/pmr171-re/swd/nor-<UTC>-<id>.bin` (a folder in the repository is refused), with SHA-256 and the count of non-blank 4 KB sectors. Five new tests in `tools/swd/test_run.py`; the whole dump through the stand-in openocd is not tested.
- Checks, main e49ec2e5 with fork 0b3ec7c9: `tools/build-uhsdr.sh firmware-pmr171` rc=0, 36 warnings, layout ok, bank 1 free 67,864 B, nor ok, pins ok, every negative test ok, no FAIL line; `tools/swd/test_run.py` 222 passed; `test_norflash` all passed (f0abac45). Not run (call budget): panelsim, the whole `make -s -C firmware check test`. Defaults: 8 MHz (the stock's rate is not known), 4 KB buffer.

## The design: the whole word list on the NOR

- Size, measured with `tools/js8/gen_tables.py` on `firmware/third_party/js8call`: 262,144 words, 1,913,881 bytes of text, 65,536 of checkpoints, 1,048,576 of sorted index (4 bytes a word), 116 of segments: 3,028,109 bytes. Today's list: 10,800 words, 66,801 bytes of text.
- Layout: NOR sector 0 (0x000000-0x000FFF, the stock's slot 428 and whatever else is there) never erased or written; the tables start at 0x010000 (a 64 KB block of their own): a header (magic, version, word count, each table's offset and length, SHA-256 of the payload, header CRC), payload from 0x011000. Anything else the dump shows in use stays out too. Needs a 4 MB chip or larger; on 2 MB the index must shrink or go: settled by `nor-read`'s size.
- Getting it there: the app sends the tables over the link in chunks; a later job adds the write path (06, 20, 02, bounded to 0x010000 and up, never sector 0, in receive only) with its own check change, only with the owner's OK.
- On the radio: at start-up, header checks, then the SHA-256 over the payload in main-loop chunks (about 3 s of reads at 8 MHz, not measured); the JS8 word lookups switch to NOR reads only after it passes, and stay on the internal 10,800 words when the header is missing, wrong or the hash fails.

## Next

1. Run panelsim and `make -s -C firmware check test` on these commits (not run here).
2. Coordinator: flash the build, then `tools/swd/run.py nor-read ELF --write` with the owner's OK; read ID, size and which 4 KB sectors hold data, and update the design's layout to that.
3. Docs out of date: `docs/hardware-reference.md` chips row (commands 05/15, slot use), `docs/device-runs.md` (no `nor-read` row yet), `docs/working.md` (the new check).

## Part 2 (nor-flash-2, 8 Dec 2026)

- Cause the code shows (high confidence from the code, not yet seen on the radio): `Pmr171Nor_BusFree()` was false on every probe because the display's select PD7 stays low after each pixel write. `UiLcdHy28_CloseBulkWrite` does nothing for SPI; the select only rises at the panel's next command. Upstream closed it each pass from the touch-panel read, which the PMR-171 build leaves out. So all 50 tries returned -2 before any byte went out. The BK4819 glue's `Pmr171Bk_BusFree` makes the same check, so its writes may be missed the same way (`bk_missed`): worth a look in another job.
- Not shown by the code: a receive set-up fault. The panel-ID read already uses `HAL_SPI_TransmitReceive` on SPI2 with PI2 as MISO. Only the radio can rule out PI2's mode or the HAL timeouts; the new fields below show both.
- Fix (fork 782288c3): `Pmr171Nor_Xfer` calls the new `UiLcdHy28_Pmr171_PanelRelease()` (the upstream close: waits out the pixel run, raises PD7) after the interrupt and HAL-state checks, then checks PD7. A band being drawn stays open. The bus rules and the read-only list are unchanged.
- Codes: -21 interrupt, -22 hspi2 not ready, -23 PD7 low, -24 Transmit, -25 TransmitReceive. `norflash_cmd` still reports any of them as -2, so the code goes in `pmr171_nor.fail` at offset 4144, with fails, hspi2 State and ErrorCode, CFG1, CFG2, SR, and the PG3/PI2/PD7 pin modes and levels. `nor-read` (main 6dd9560a) reads them and prints a "NOR bus:" line.
- Checks on fork 782288c3 / main 6dd9560a: build rc 0, warnings 36, layout ok, nor check and its negative test ok, bank 1 67672 B free, pmr171_nor 4176 B; ELF `build/flash/nor-flash-782288c3.elf`. test_run.py -k nor: 10 passed. Full test_run.py: cut off by a 280 s cap, no result. run-norflash: norflash: all passed  [exited with code 0]. Panelsim and `make check test`: not run (call budget). My wait loop on the test result spun until its 270 s timeout; stopping it by pid was refused by the permission check (`kill` of the pgrep'd loop pid).

Next: full test_run.py, panelsim and `make -s -C firmware check test` on fork 782288c3 / main 6dd9560a, then flash and run `nor-read`. A "NOR bus" line saying -23 would mean a band was open at every try.

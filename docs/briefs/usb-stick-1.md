# usb-stick-1: why the factory stick updates the radio when other sticks fail

Agent: pmr171-dev, Opus high (reading the stock bootloader's code; the answer goes to testers). Call budget 30, hard: 5 for reading, 18 for the bootloader, 7 for the report. Written 5 Dec 2026 02:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner: "People have had flashing with other USB sticks besides the one it came with. Its worth investigating what makes this one special" (5 Dec 2026).

## Start

Worktree `/home/user/Work/pmr171-wt/usb-stick`, branch `usb-stick` (main 74c4ab4f). Read `docs/reports/usb-update.md` (61 lines: FatFs on USB host MSC, the exact name, the error codes) and `docs/install.md` lines 1-40. The bootloader is sector 0 of `~/Work/pmr171-re/swd/dump-20261127-124626/flash_2M.bin` (0x08000000-0x0801FFFF; local only, never committed, never quoted). Use `arm-none-eabi-objdump -b binary -m arm -M force-thumb --adjust-vma=0x08000000` on a copy cut into your scratch.

What the coordinator read from the factory stick on the laptop (nothing written to it):
- 960 MB, logical and physical sectors 512 bytes; **no partition table**: the FAT32 file system starts at sector 0 (a "superfloppy"); clusters 4096 bytes; label `USBSTICK`;
- USB 2.0 (480 Mb/s on the laptop), `bMaxPower` 100 mA, class 8/6/0x50 (SCSI, bulk-only), one LUN, id `048d:04d2` ("General UDisk", an ITE controller);
- one file, `FW-NEW.bin`, the stock V3.7.2, 1,127,552 bytes, which matches this unit's flash at 0x08020000 byte for byte.

If `~/Work/pmr171-re/usb/factory-stick-head.bin` exists (the stick's first 8 MB, if the owner ran the read), read its boot sector's fields (OEM name, sectors per cluster, reserved sectors, FATs, hidden sectors, FAT size, root cluster, FSInfo) with a short Python script and report them; never print the file data.

## What to do

From the bootloader's code, answer each with the address it comes from, or "not found":
1. **The volume:** does FatFs look at sector 0 only, or also read an MBR partition table (FatFs's `find_volume`/`check_fs`: the 0x55AA test, the "FAT"/"FAT32" tests at 0x36/0x52, the partition entry at 0x1BE)? Is exFAT built in? Is the sector size fixed at 512?
2. **The file:** 8.3 only or long names; the root folder only; read with `f_read` cluster by cluster (a fragmented file works) or as one run?
3. **USB host:** OTG_FS or OTG_HS with an external PHY (which pins and registers); the enumeration and MSC timeouts and retries (Test Unit Ready, Read Capacity, the LUN count: does it use LUN 0 only?); anything that refuses a device by its descriptors (class, speed, power, packet size); the port's power switch pin, if any.
4. **The verdict:** which of the stick's traits matter (no partition table, the size, FAT32 with 4 KB clusters, USB 2.0, 100 mA, one LUN), ranked, and which other sticks fail and why. Say what is read from the code and what is a guess.
5. **The fix for testers:** the steps that make any stick work (for example `mkfs.fat -F 32 -I` on the whole device on Linux, or a Windows tool), and how to tell a stick that can't. Don't format or write any device; write the commands only.

## Leave alone

No device, no `openocd`, no USB port, no `/dev/sd*` (read or write). Don't copy any of the stock code or its strings into a commit: describe it in your own words with addresses. Code, `web/`, `tools/swd/`, `STATUS.md`, `docs/status-archive.md`, `docs/tester-guide.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/us-*`, never `/tmp`.

## Report

`docs/reports/usb-stick.md`, at most 50 lines: items 1-5, then a paragraph of at most 8 lines the coordinator can put in the tester guide. Commit it and push the branch. Hand back at most 4 lines.

# usb-stick: why the factory stick updates the radio

Brief `docs/briefs/usb-stick-1.md`, branch `usb-stick` from `74c4ab4`. Static reading of the stock bootloader (sector 0 of the SWD backup, cut to a scratch copy, disassembled); no device, no USB port. Addresses are in the bootloader. "Code" means read from it; "guess" is marked. The upstream tree (`basesw/ovi40-h7`: FatFs config revision 68300, ST USB host library V3.2.2) guided the reading and matches every part checked.

Factory stick boot sector (decoded by the coordinator from the first 8 MB): 55AA at 510, OEM `mkfs.fat`, 512 bytes per sector, 8 sectors per cluster, 32 reserved, 2 FATs, media F8, 0 hidden, 1,966,020 sectors, FAT size 1920, root cluster 2, FSInfo at 1 (signatures good), backup boot sector at 6, drive 0x80, type `FAT32`, zeros at 0x1BE. So: Linux `mkfs.fat -F 32 -I` on the whole device.

## 1. The volume (code, high)

- `check_fs` at `0x0800ae38`: needs 55AA at 510 (`0x0800ae54`), a jump byte E9 or EB..90, then "FAT" at 0x36 (`0x0800ae70`) or "FAT32" at 0x52 (`0x0800ae82`). Returns 0, 2, 3 or 4; there is no exFAT result, and no exFAT or GPT signature anywhere in the bootloader. exFAT and NTFS: not readable.
- `find_volume`: tries sector 0 first (`0x0800b3ce`). If that sector has 55AA but is not a FAT boot sector, it reads the four MBR entries at 0x1BE (`0x0800b3da`-`0x0800b406`) and uses the first one that passes (`0x0800b40a`-`0x0800b42a`). So a plain MBR stick works too; "no partition table" is not needed. Not read: GPT (its protective entry points at sector 1, which has no 55AA), extended or logical partitions.
- Sector size fixed at 512: the boot sector's bytes per sector must equal 512 (`0x0800b440`). Any power-of-two cluster size passes (`0x0800b486`). The FAT type comes from the cluster count (`0x0800b4e2`, `0x0800b4f0`): FAT32 needs more than 65,525 clusters, so a tiny volume forced to FAT32 is read as FAT16 and refused. FAT12 and FAT16 work.

## 2. The file (code, high)

- 8.3 names only: no long-name tables in the image (FatFs's LFN offset table is absent; upstream sets no LFN). Case is ignored. The path is the root folder of drive 0, no relative paths.
- Read with FatFs's read (`0x0800a08c`), called for 32 KB at a time (`0x08002a14`). It follows the cluster chain through `get_fat` (`0x0800aba0`, called at `0x0800a0fe`), so a fragmented file works.

## 3. USB host (code, high unless marked)

- OTG_HS core (`0x40040000`) on its built-in full-speed PHY, set at `0x08002180`: 16 channels, speed full, no DMA, embedded PHY, no external VBUS sensing. Pins PB14/PB15, alternate function 12 (`0x080021f0`). Every stick runs at 12 Mb/s, USB 2.0 or 3.x.
- Port power: the VBUS routine (`0x0800203c`) only waits 200 ms; no switch pin in the bootloader. The port's current limit is a hardware question (not found).
- Attach: 200 ms wait, port reset, 100 ms wait (`0x080093e2`-`0x080093f0`), then enumeration. Only interface 0's class is compared with mass storage (`0x080094b0`); a mismatch aborts. The class then needs an interface with subclass 6 (SCSI) and protocol 0x50 (bulk-only) (`0x0800bcd2`). No hub support. No check of speed, bMaxPower or packet size found.
- LUNs: the Get Max LUN reply plus one is kept with no cap (`0x0800b880`), but the table holds 2 LUNs (104 bytes cleared at `0x0800bd98`). A reader with more than 2 LUNs writes past it, onto the LUN counter (medium: likely a hang). Every LUN goes through Inquiry, Test Unit Ready, Read Capacity(10); a failure asks Request Sense. Not ready or unit attention is retried until 10 s after the first Inquiry (`0x0800bbe4`), then that LUN is dropped. The file is read from LUN 0 (upstream disk layer maps drive 0 to LUN 0; not traced in the stock, medium). Reads time out after 10 s per block (`0x0800c0bc`).

## 4. Verdict

| Trait of the factory stick | Matters? |
|---|---|
| FAT32, not exFAT or NTFS | Yes, the main one (code) |
| 512-byte sectors | Yes, but nearly every stick has them (code) |
| Plain mass storage, interface 0, no hub | Yes (code) |
| One LUN | Up to 2 is fine; more likely hangs (code, medium) |
| No partition table | No: MBR works. It does avoid GPT and multi-partition traps |
| 960 MB, 4 KB clusters | No size or cluster check; size matters only because big sticks ship exFAT |
| USB 2.0, 100 mA | Speed no (always 12 Mb/s). Power: guess, a stick drawing a lot may brown out the port |

Sticks that fail, with why (the cause is code; how common each is, a guess): exFAT or NTFS (most sticks over 32 GB, and what Windows offers for them); GPT (macOS Disk Utility's default, some Linux tools); several partitions where the first FAT one lacks the file (Ventoy or a written live image); card readers with 3+ slots, sticks with a built-in hub or a CD-ROM interface first; sticks slow to report ready (over 10 s); the file saved as `FW-NEW.bin.bin` or `FW-NEW (1).bin`.

## 5. The fix for testers (commands only; none run here)

- Linux: `lsblk -o NAME,SIZE,LOG-SEC,TRAN,MODEL` (LOG-SEC must be 512), unmount it, then `sudo wipefs -a /dev/sdX && sudo mkfs.fat -F 32 -I -n OPENPMR /dev/sdX`, copy the file, `sync`. Sticks under 512 MB: drop `-F 32`.
- Windows (32 GB or less): `diskpart`, `list disk`, `select disk N`, `clean`, `convert mbr`, `create partition primary`, `format fs=fat32 quick`, `assign`. Turn on file name extensions to check the name.
- macOS: `diskutil eraseDisk FAT32 OPENPMR MBRFormat /dev/diskN`.
- A stick that can't: LOG-SEC not 512; `lsusb -t` shows a hub; `lsusb -v` shows interface 0 not 8/6/80; it shows as more than two drives. Try another stick.

## For the tester guide

Use a USB stick of 32 GB or less, formatted FAT32 with an MBR or no partition table. Most sticks over 32 GB come formatted exFAT, and Macs often use GPT; the radio's bootloader reads neither. Put the file in the top folder, named exactly `FW-NEW.bin`, and check Windows has not added a second `.bin`. On Linux, `sudo mkfs.fat -F 32 -I /dev/sdX` on the whole stick gives the same layout as the factory stick (replace `sdX` with your stick; this erases it). Card readers, sticks with a built-in hub and live-boot sticks with several partitions won't work. The radio talks to every stick at USB 1.1 speed, so a USB 3 stick has no edge. Read from the bootloader's code; not yet tried with other sticks on a radio.

Next: the coordinator reviews and moves the paragraph into `docs/tester-guide.md`; a device run with two or three failing sticks would confirm the ranking.

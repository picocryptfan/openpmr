# Installing by USB stick (draft)

The steps below were run on one PMR-171, both ways (OpenPMR over stock and stock back), on 7 Dec 2026, and checked byte for byte against the radio's original backup, as the README records; the update screen appeared on that radio with the factory stick on 5 Dec. The candidate's own install rows (group A of `docs/test-record.md`: each way twice, with sectors 0, 14 and 15 and the EEPROM read after each) have no result yet, so this page stays marked draft until they do. The error codes and the notes on other sticks come from reading the stock bootloader's code (`docs/reports/usb-update.md`), not from a radio. Keep an SWD backup of your radio's flash and a way to restore it.

The stock bootloader in sector 0 does the work. Neither our firmware nor the stock's own update file ever erases or writes that sector, so the stick stays a way back as long as the bootloader is intact.

## What you need

- A USB stick of 8 GB or less, formatted FAT32. Bigger sticks usually come formatted exFAT, which the bootloader can't read.
- The update file, named exactly `FW-NEW.bin`, in the top folder of the stick.
  - Our firmware: the `FW-NEW.bin` on the [Releases](https://github.com/picocryptfan/openpmr/releases) page. Check it first with `sha256sum -c SHA256SUMS` in the folder you downloaded to. To build it yourself instead, run `tools/make-update.py`: it writes `build/uhsdr/FW-NEW.bin` and refuses an image the bootloader would not start or one that would reach the flash our settings use.
  - Going back to stock: the stock release's own `FW-NEW.bin`.

## Making the stick with the app (Linux)

The app as its own program can make the stick: in "Update the radio", choose the firmware under "Firmware to write", then "Make an update stick", "Look for USB sticks", and pick the stick. Only USB drives the system marks removable are listed, never a disk the computer runs from or one mounted outside the places a desktop mounts sticks; a stick the system marks fixed is not listed (make it by hand, below). A drive over 64 GB, a second slot of a card reader (the radio reads only the first drive of a USB device) or a device that shows more than 2 drives is listed with no button. The app shows the stick's model, size and layout:

- FAT32 or FAT16, with an MBR partition table or none: "Write the stick" puts `FW-NEW.bin` in its top folder and reads it back. Other files stay.
- exFAT, NTFS, GPT, FAT12 or no file system: "Format and write the stick" asks again, naming the drive, its model and size, and each partition's file system, label and used space, then formats it FAT32, or FAT16 on a stick of a few hundred MB (`mkfs.fat`'s choice; everything on it is lost), and writes the file.
- Sectors other than 512 bytes: the radio can't read it. Use another stick.

Nothing is formatted or written if the drive or its layout changed since it was listed. Whether the desktop asks for your password is up to udisks2's policy: on the computer this was made on, the format asks nothing for the signed-in user and opening the stick asks once. Then follow the steps below. On Windows and macOS, make the stick by hand for now (`docs/reports/usb-stick.md`, section 5). Not yet tried with a real stick.

## Steps

1. Charge the battery. A power cut part way leaves no working firmware (see "If it fails").
2. Turn the radio off and put the stick in the USB-A port.
3. Turn the radio on. With a stick in at power-on the bootloader goes to its updater with no key held (seen on one radio with the factory stick, 5 Dec 2026; `docs/reports/usb-update.md`: it jumps to the firmware only when the key is not held and the USB host is idle). If it starts the installed firmware instead, hold the update key: the bootloader reads pin PB2, which the stock's key table names BAND (`docs/reports/keys.md`, code 3); the manual says Power.
4. The screen shows "USB Disk detected.", then "Ereasing Flash..." (the stock's spelling) and a percentage.
5. At 100% it shows "Finished." and "Remove USB drive to reboot." Pull the stick out (let go of the key, if you held one). That restarts the radio into the new firmware.

Take the stick out after the update: with a stick in, turning the radio on installs the stick's file again.

## After the first install

Turn the radio off and on once before you use it. The first start sets up OpenPMR's own settings and copies the stock channels across once. If the radio then says "TX off: no calibration loaded", turn it off and on again (known issue 17 in [known-issues.md](known-issues.md)). TX lock is on when your radio has no setting saved. Settings › Transmit › TX lock turns it off.

## Going back to stock

1. Get the stock `FW-NEW.bin` for the version your radio ran before: it belongs to Guohetec and isn't here. If you don't have it, V3.7.6 is 1,134,380 bytes.
2. Put it on the stick as `FW-NEW.bin` and follow "Steps" above.
3. Your stock channels, settings and calibration stay as they were: OpenPMR never writes where the stock keeps them. V3.7.7 is about 1.37 MB and reaches sector 11, so it erases OpenPMR's settings, which start from defaults if you come back (see the table below).

The app's "Go back to the stock firmware" (pull request #290) refuses every file for now, so use the stick. If the radio won't start at all, the SWD backup route is in the [README](../README.md#recovery-and-development-swd).

## What each way keeps

| | Our firmware, installed over stock | Stock, installed over ours |
|---|---|---|
| Firmware in sectors 1 up to the file's size | replaced | replaced |
| Our settings (flash sectors 10-11) | start from defaults: our first boot erases whatever is there, stock code included | erased by a stock file of about 1.37 MB (V3.7.7), which reaches sector 11; a 1,134,380-byte one (V3.7.6) ends in sector 9 and leaves them |
| Our channels (flash sectors 12-13) | the stock's channels copied in from sector 14 at the first boot, once | kept: a stock file stays below sector 12; the stock doesn't read them |
| Stock channels, APRS, DMR, network settings (sector 14) | kept, only read: its channels copied into ours once | kept: a stock file stays below sector 14 |
| Stock settings and calibration (serial EEPROM) | kept | kept, as the stock left them |

The bootloader erases from sector 1 up to the sector holding the file's last byte, so a bigger file erases more. A file over 1,703,936 bytes would also erase sectors 14 and 15. `tools/make-update.py` refuses anything past sector 9.

## If it fails

The screen shows "Error Code" with a number, and the light blinks that many times. Turn the radio off.

| Code | What happened | What to do |
|---|---|---|
| 1 | USB problem | try another stick |
| 2 | no `FW-NEW.bin`, or the stick could not be read | check the name and the FAT32 format |
| 3 | the file is too big (over 1,966,080 bytes) | use the right file |
| 5 | the file could not be read | copy it again or try another stick |
| 7 | flash erase failed | try again |
| 8 | flash is write protected | needs SWD |

Codes 2 and 3 stop before anything is erased, so the old firmware still starts. After any other code, or a power cut part way, the old firmware is gone or broken. Turn it on with a good stick in, or hold the update key, and it installs again: the bootloader looks at the stick and the key before it checks the firmware.

The bootloader does not check what it wrote. A flash write that failed shows no error, and the radio may then not start. Install again, and if that fails too, restore over SWD.

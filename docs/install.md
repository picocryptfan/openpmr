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

## Updating from test.13 or older

The first start of test.14 moves your settings, key slots and channels into flash sectors 12-13 and keeps them. Don't switch the radio off during it; if the power is cut, the old copies are still whole and the next start tries again. Make a backup in the app first (Settings › Back up and Channels › Back up).

## Going back to stock

1. Get the stock `FW-NEW.bin` for the version your radio ran before OpenPMR (one owner's radio lost VHF/UHF power and saved settings after moving between stock versions): it belongs to Guohetec and isn't here. If you don't have it, V3.7.6 is 1,134,380 bytes.
2. Put it on the stick as `FW-NEW.bin` and follow "Steps" above.
3. Your stock channels, settings and calibration stay as they were: OpenPMR never writes where the stock keeps them. V3.7.7 is about 1.37 MB and reaches sector 11. It doesn't reach the settings, keys and channels an OpenPMR keeps in sectors 12-13, and erases the ones an older build kept in 10-11 (see the table below).

From an OpenPMR build after test.13 the app can do it too, over the cable, with no stick: "Update the radio", then "Go back to the stock firmware". It takes Guohetec's V3.7.2, V3.7.6 and V3.7.7 files for the PMR-171 and refuses anything else. The radio asks first, on its own screen. OpenPMR's channels, settings and keys stay on the radio, as with the stick, unless you tick the box that erases them. Someone with a debug probe can read what stays, the keys too, so erase them before you sell or lend the radio. If the power goes before the radio says it is done, the erase may not be complete. From a computer without the app, `pmr171 fw update FW-NEW.bin` does the same with the stock file, and `--erase-openpmr` erases. It hasn't been tried on a radio yet; the builds up to test.13 refuse every file, so use the stick with those. The app's ordinary update refuses the stock files. If the radio won't start at all, the SWD backup route is in the [README](../README.md#recovery-and-development-swd).

## What each way keeps

| | Our firmware, installed over stock | Stock, installed over ours |
|---|---|---|
| Firmware in sectors 1 up to the file's size | replaced | replaced |
| Our older settings (flash sectors 10-11), used by builds before store-v3 | a build before store-v3 starts from defaults and erases whatever is there, stock code included; a later one only reads our own page there, and stock code left there stays until a bigger firmware covers it | erased by a stock file of about 1.37 MB (V3.7.7), which reaches sector 11; a 1,134,380-byte one (V3.7.6) ends in sector 9 and leaves them |
| Our settings, key slots and channels (flash sectors 12-13, store-v3 on) | the first boot of a store-v3 build moves the settings and key slots in from 10-11 (only read) and the channels from our older store or the stock's sector 14, once | the stock file stays below sector 12; whether the stock firmware writes there while it runs isn't known |
| Stock channels, APRS, DMR, network settings (sector 14) | kept, only read: its channels copied into ours once | kept: a stock file stays below sector 14 |
| Stock settings and calibration (serial EEPROM) | kept | kept, as the stock left them |

Going back to a build before store-v3, then updating again, changes settings with no message on the radio. The older build starts from the settings and key slots in 10-11 as they were at the first store-v3 boot, so a TX lock set since is gone and a key cleared since is in its slot again, ready to use. When you update again, the store-v3 build goes on from its own copy in 12-13, so whatever you changed on the older build is dropped. The older build's channel list is the one from the day of the move and it can't save channels; once the newer build has copied its store over, the older one finds no channel list, though the channels stay in flash. Check the TX lock and your settings after each step. The web app says the same next to the radio's settings store, and asks before it writes an older build to such a radio. An update from a USB stick can't ask.

A key slot you clear or change keeps its old bytes readable in flash for a while: in the store's log and its older copy in 12-13 until the store is next copied and the old sector erased, and in 10-11 until a later build reuses them. Anyone with the radio open and an SWD probe could read them.

Reset store (a row in SET, there only while the store can't be used) erases 12-13 and moves the settings in from 10-11 again, as they were at the first store-v3 boot. It leaves the key slots there: they are from before the move, and one of them may be a key you cleared since. So after it every key slot is empty, and you enter the keys you use again. Two cases keep them: a store that never moved in, whose slots in 10-11 are the newest there are, and a damaged store with a good copy of ours beside it, which goes on from that copy (a key cleared only in the damaged one is there again). If the power goes off during Reset store's own restart, before the new store is written, the slots in 10-11 are moved in after all: look at your key slots then. A firmware file past sector 9 leaves nothing in 10-11 to move in: after one, Reset store starts on default settings, unless a good copy of ours is in the store.

The bootloader erases from sector 1 up to the sector holding the file's last byte, so a bigger file erases more. A file over 1,703,936 bytes would also erase sectors 14 and 15. `tools/make-update.py` refuses anything past sector 11.

Bigger firmware (flash layout 11): the firmware may fill flash sectors 1-11, up to 1,441,792 bytes. Releases up to 1.0-beta1-test.13 keep the settings and key slots in sectors 10-11; a later release moves them to sectors 12-13 the first time it starts. Releases up to 1.0-beta1-test.15 end in sector 9 (1,179,648 bytes) at most; the ones after it may go past.

- Coming from 1.0-beta1-test.15: install the bigger one by cable or USB stick, with no step between.
- Coming from 1.0-beta1-test.14: by USB stick, no step between. By cable, install 1.0-beta1-test.15 first: test.14 can't write a bigger file.
- Coming from 1.0-beta1-test.13 or older: install 1.0-beta1-test.15, which moves the settings, start it once, then install the bigger one. A file that ends in sector 9 moves them itself and needs no step between.
- By USB stick, a file that goes past sector 9 erases the settings and key slots of a radio whose settings have not moved to the new store yet. Its first start then says "SETTINGS, KEYS LOST", but only if the radio had ever saved a channel. One that never did starts on the default settings and says nothing. Check TX lock, TX range and your region after such an update, and load the app's backup.
- By cable, the web app and `pmr171 fw` refuse a bigger file while the radio's firmware can't write it or its new settings store isn't in use, and the radio refuses while old settings are there and the store isn't in use. In its updater after a failed start, the radio refuses a bigger file whenever old settings are still in sectors 10-11, moved or not: write one that ends in sector 9 and start it once. If a bigger update was cut off early, the app then lets you choose a smaller release or your backup under "Firmware to write".
- By USB stick, the radio's own updater writes without looking. A bigger file put straight over 1.0-beta1-test.13 or older erases the settings and keys. The channels stay. The first start of a release that moves the settings then shows "SETTINGS, KEYS LOST" and "CHECK TX LOCK, USE BACKUP" until you press a key: check that TX lock is as you want it, restore the settings from the app's backup, and type the keys again. A stock file past sector 9 (V3.7.7) in between does the same. The app asks before it makes such a stick.
- The app's other path, the chip's own USB updater, writes files up to the end of sector 9 only and reads back only that much, so it can't write a bigger firmware or put one back. Use the cable update or the stick.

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

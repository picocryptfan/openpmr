# 2. Installing, updating and going back

Three ways to put OpenPMR on, and two ways back. The first install over stock is by USB stick, because the app can't talk to a radio on the stock firmware yet.

## Install by USB stick

1. Use the USB stick that came with the radio: it is the only one tried so far. Another stick must be FAT32 with an MBR or no partition table, 8 GB or less. Most larger sticks come as exFAT, and Macs often use GPT. The radio's updater reads neither. Card readers, sticks with a built-in hub and live-boot sticks with several partitions won't work.
2. Copy `FW-NEW.bin` to the top folder of the stick. The name must be exactly `FW-NEW.bin`, and Windows must not have added a second `.bin`.
3. Check the file: in the download's `firmware/` folder run `sha256sum -c SHA256SUMS`. On Windows, `certutil -hashfile FW-NEW.bin SHA256` and compare by eye.
4. Turn the radio off and put the stick in the USB-A port.
5. Turn the radio on. With a stick in, the radio goes straight to its updater with no key held. If it starts the installed firmware instead, turn it off, then hold BAND (or Power, if BAND does nothing) while you turn it on.
6. The screen shows "USB Disk detected.", then "Ereasing Flash..." (that spelling is the stock bootloader's) and a percentage.
7. At 100% it shows "Finished." and "Remove USB drive to reboot." Pull the stick out. That restarts the radio into OpenPMR.

Take the stick out once the update is done. With a stick in, turning the radio on installs the stick's file again.

On Linux, `sudo mkfs.fat -F 32 -I /dev/sdX` on the whole stick gives the same layout as the factory stick. Replace `sdX` with your stick. This erases it.

The stick install worked both ways on one radio on 7 Dec 2026, checked by comparing the stock firmware written back with the radio's original backup byte for byte. Other sticks haven't been tried on a radio.

The first start sets up OpenPMR's own settings and copies the stock channels across once. Your stock settings and the radio's calibration are kept.

<!-- source: docs/tester-guide.md, docs/install.md, README.md -->

## Install or update by cable, from the app

Once the radio runs OpenPMR, later builds go on over its USB-C cable. From test.3 on, the update goes over the radio's usual link, with no updater mode and no driver. Only for a radio on a build before test.3 does the app use the chip's own updater, which needs the WinUSB driver on Windows and a udev rule on Linux (the Linux start script offers it).

1. Start the app and connect the radio (Connect radio), with control. Press ▶ on the radio when it asks.
2. Press Update the radio. The app backs the radio up by itself, then offers Write the update.
3. Press Write the update. The radio shows a 5 s notice, and any key on the radio stops it. Then it writes, checks and restarts by itself in about a minute. Keep the cable in.
4. If the cable comes out, plug it back in, connect, and press Continue the update. It carries on where it stopped.

The radio must read 11.0 V or more, or it says no. The backup goes to your Downloads folder and stays in the app. From a computer without the app: `pmr171 fw update FW-NEW.bin`, which backs up first, then writes and checks.

The app's update was seen working on 6 and 7 Dec 2026, and from the command line too.

<!-- source: docs/tester-guide.md, README.md -->

## Going back to stock

Your stock channels, settings and calibration stay on the radio while OpenPMR runs. Go back to the stock version you had and the radio comes back as you left it.

1. Copy the stock `FW-NEW.bin` to a FAT32 stick, top folder.
2. Follow "Install by USB stick" above.

Use the version your radio ran before if you have its file. Going back by stick has been checked with V3.7.2, the version the test radio came with, byte for byte against its original backup (7 Dec 2026). If you don't have your own version's file, V3.7.6 (1,134,380 bytes) is the other choice; going back to it is not recorded as checked. Some owners report lower VHF/UHF power, and the radio naming itself a Q900, after moving between stock versions, so your own version is the safest way back.

V3.7.7 is about 1.37 MB. It reaches flash sector 11 and erases OpenPMR's settings along with the app, so they start from defaults if you come back. Go back to V3.7.7 by stick: the app's cable update writes only up to sector 9.

To go back to the last working OpenPMR, install its `FW-NEW.bin` by stick or by cable.

Neither way touches the bootloader. Keep the stock file and a good stick where you can find them.

### What each way keeps

| | OpenPMR installed over stock | Stock installed over OpenPMR |
|---|---|---|
| Firmware in sectors 1 up to the file's size | replaced | replaced |
| OpenPMR's settings (flash sectors 10-11) | start from defaults | erased by a stock file of about 1.37 MB (V3.7.7); a 1,134,380-byte one (V3.7.6) leaves them |
| OpenPMR's channels (sectors 12-13) | the stock's channels copied in once | kept; the stock doesn't read them |
| Stock channels, APRS, DMR, network settings (sector 14) | kept, only read | kept |
| Stock settings and calibration (serial EEPROM) | kept | kept as the stock left them |

<!-- source: docs/install.md, docs/tester-guide.md, README.md -->

## If a stick update fails

The screen shows "Error Code" with a number, and the light blinks that many times. Turn the radio off.

| Code | What happened | What to do |
|---|---|---|
| 1 | USB problem | Try another stick. |
| 2 | No `FW-NEW.bin`, or the stick couldn't be read | Check the name and the FAT32 format. Nothing was erased. |
| 3 | The file is too big (over 1,966,080 bytes) | Use the right file. Nothing was erased. |
| 5 | The file couldn't be read | Copy it again or try another stick. |
| 7 | Flash erase failed | Try again. |
| 8 | Flash is write protected | Needs the debug link (SWD). |

After any code but 2 and 3, or a power cut part way, the old firmware is gone or broken. Turn the radio on with a good stick in, or hold the update key, and it installs again.

The bootloader doesn't check what it wrote. A flash write that failed shows no error, and the radio may then not start. Install again. If that fails too, restore over the debug link from a backup you made before you started.

<!-- source: docs/install.md, docs/tester-guide.md -->

## Files for another model

Our firmware files say which radio they are for. The app, `pmr171 fw update` and the radio refuse a file for another model. The stock firmware and our older releases don't say, so the app and the command warn you and ask first. The USB stick doesn't check: make sure the file is for your radio.

## If the firmware keeps crashing: the rescue screen

When the firmware crashes three times in a row, each time within 10 minutes of starting, the radio opens its updater by itself. The screen says OPENPMR RESCUE and "3 STARTS IN A ROW CRASHED". It doesn't transmit, and it has erased nothing.

1. Connect the USB-C cable to your computer, start the app and press Connect radio. This takes the cable: over Bluetooth the radio only accepts a restart here.
2. Press Update the radio and write a firmware file that worked before. The radio shows no notice this time: it starts to erase once the app sends a file it accepts. From a computer without the app: `pmr171 fw update FW-NEW.bin`, which makes no backup here.
3. The radio restarts by itself with the new firmware.

If no update starts within 5 minutes, the radio tries a normal start by itself. The screen and the app count down to it, and Start now in the app starts it at once. If that crashes too, it waits 5 minutes longer each time, up to an hour.

After a start it made by itself, the radio doesn't transmit for the first 10 minutes. The main screen shows TX OFF and "TX off: crashed, turn off and on". Turn the radio off and on to transmit at once.

To try a normal start yourself, hold POWER for 3 s to switch off, then turn the radio on, or run `pmr171 restart`. If it crashes again, the rescue screen comes back, after one to three starts. If the last line shows FAULT and a number, send a photo of it with your report.

A radio that freezes restarts by itself after about 32 seconds, and that counts as a crash. Leave it alone three times in a row to get the rescue screen: if you switch it off sooner, the count starts over. Switching off, losing power, restarting from the app and updating don't count as crashes. After a crash, the app and `pmr171 fw update` skip the backup, because the radio may not run long enough for one.

The radio must read 11.0 V or more to take the file. If the rescue screen never comes up, use the stick, as above.

Not seen on a radio yet.

<!-- source: docs/serial-update.md -->

## Recovery over the debug link (SWD)

Developers flash and back up over SWD with an ST-Link V2 and openocd, on the board's `P6` header. Back up the whole flash before you write anything: it holds your radio's own calibration, and nobody else's backup can replace it. The steps are in `docs/device-runs.md`. Never power the radio from the probe.

Gap: this draft has no step-by-step SWD recovery for a user. `docs/device-runs.md` is a developer's guide.

<!-- source: README.md -->

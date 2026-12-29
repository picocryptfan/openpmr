# 2. Installing, updating and going back

The first install over stock is by USB stick, because the app can't talk to a radio on the stock firmware. After that you can update over the cable.

## Install by USB stick

1. Use the USB stick that came with the radio: it is the only one tried. Another stick must be FAT32 with an MBR or no partition table, and 8 GB or less. Most larger sticks come as exFAT, and Macs often use GPT. The radio's updater reads neither. Card readers, sticks with a built-in hub and live-boot sticks with several partitions won't work.
2. Copy `FW-NEW.bin` to the top folder of the stick. The name must be exactly `FW-NEW.bin`, and Windows must not have added a second `.bin`.
3. Check the file: in the download's `firmware/` folder run `sha256sum -c SHA256SUMS`. On Windows, `certutil -hashfile FW-NEW.bin SHA256` and compare by eye.
4. Turn the radio off and put the stick in the USB-A port.
5. Turn the radio on. With a stick in, the radio goes straight to its updater with no key held. If it starts the installed firmware instead, turn it off, then hold BAND (or Power, if BAND does nothing) while you turn it on.
6. The screen shows "USB Disk detected.", then "Ereasing Flash..." (that spelling is the stock bootloader's) and a percentage.
7. At 100% it shows "Finished." and "Remove USB drive to reboot." Pull the stick out. That restarts the radio into OpenPMR.

Take the stick out once the update is done. With a stick in, turning the radio on installs the stick's file again.

On Linux, `sudo mkfs.fat -F 32 -I /dev/sdX` on the whole stick gives the same layout as the factory stick. Replace `sdX` with your stick. This erases it.

The first start sets up OpenPMR's own settings and copies the stock channels across once. Your stock settings and the radio's calibration are kept.

<!-- source: docs/tester-guide.md, docs/install.md, README.md -->

## Update by cable, from the app

Once the radio runs OpenPMR, later builds go on over its USB-C cable.

1. Start the app, press Connect radio and take control. Press ▶ on the radio when it asks.
2. Press Update the radio. The app backs the radio up by itself, then offers Write the update.
3. Press Write the update. The radio shows a 5 s notice, and any key on the radio stops it. Then it writes, checks and restarts by itself in about a minute. Keep the cable in.
4. If the cable comes out, plug it back in, connect, and press Continue the update. It carries on where it stopped.

The radio must read 11.0 V or more, or it says no. The backup goes to your Downloads folder and stays in the app. From a computer without the app: `pmr171 fw update FW-NEW.bin`, which backs up first, then writes and checks.

A radio on a build older than test.3 can't be updated over the cable. Use the USB stick: put 1.0-beta1-test.15 on first and start it once, then the newer one. A newer one straight over it erases the radio's settings and encryption keys.

<!-- source: docs/tester-guide.md, README.md -->

## Going back to stock

Your stock channels, settings and calibration stay on the radio while OpenPMR runs. Go back to the stock version you had and the radio comes back as you left it.

Use the version your radio ran before. Some owners report lower VHF/UHF power, and the radio naming itself a Q900, after moving between stock versions. If you don't have your own version's file, V3.7.6 (1,134,380 bytes) is the other choice, but going back to it isn't recorded as checked. Going back by stick was checked with V3.7.2, byte for byte against the radio's original backup.

No way back touches the bootloader. Keep the stock file and a good stick where you can find them.

### With the stick

1. Copy the stock `FW-NEW.bin` to a FAT32 stick, top folder.
2. Follow [Install by USB stick](#install-by-usb-stick).

### From the app, with no stick

Built, not tried on a radio yet.

1. In the app, connect, press Update the radio and let it back up. Open "Go back to the stock firmware".
2. Decide what happens to OpenPMR's channels, settings and keys. With the box "Also erase OpenPMR's channels, settings and keys" off, they stay on the radio. Whether a stock version writes over them isn't known, so save them to files first with the two buttons there. If you tick the box, save what you want to files first, and note your crypt keys, which no file holds. Tick it before you sell or lend the radio: someone with a debug probe can read them there, the keys too. If the power goes before the radio says it is done, the erase may not be complete.
3. Pick the stock file. The app takes Guohetec's V3.7.2, V3.7.6 and V3.7.7 for the PMR-171 and refuses anything else. V3.7.7 is about 1.37 MB and reaches further into the flash: on a radio that still keeps OpenPMR's settings in their oldest place (sectors 10-11), they are erased even with the box off. The app and the radio both say so before anything is written.
4. Press Write the stock firmware. The app says what goes and what stays; press its button that names the write, or Cancel. Then the radio asks on its own screen: press ▶ within 30 seconds. Any other key means no, and the question goes away if the cable comes out.
5. Leave the cable and the battery in until the radio restarts. If the cable comes out, connect again and press Continue the update. If the radio says FAILED, leave it on and don't take its battery out: if it goes off then, it may start only from the USB stick. Continue the update writes the file again. If the app says the battery is too low (under 11.0 V), connect 12 V to the radio's DC input, not to the charger jack, and press it again. If the radio lost power and won't start, use the stick.

From a computer without the app, `pmr171 fw update` with the stock file does the same. It says what goes and what stays, offers to erase OpenPMR's channels, settings and keys, asks, then backs up and writes. The radio asks too.

If you put OpenPMR back later and it says "STORE MAY BE OLD: CHECK SETTINGS", part of its saved copy was gone: check your TX lock and settings, or restore your files.

### What each way keeps

| | OpenPMR installed over stock | Stock installed over OpenPMR |
|---|---|---|
| Firmware in sectors 1 up to the file's size | replaced | replaced |
| OpenPMR's settings, key slots and channels (flash sectors 12-13) | settings start from defaults, the stock's channels copied in once | left by the write, unless you tick the erase box in the app; whether the stock firmware writes there while it runs isn't known |
| Stock channels, APRS, DMR, network settings (sector 14) | kept, only read | kept |
| Stock settings and calibration (serial EEPROM) | kept | kept as the stock left them |

<!-- source: docs/install.md, docs/tester-guide.md, README.md -->

## If you are updating from a test build

Back up the radio in the app first (Settings › Back up, and Channels › Back up), and check TX lock and your settings after each step.

- From test.14 or older, put test.15 on first, or use a USB stick: later builds are bigger than test.14 can write over the cable.
- From test.13 or older, install test.15 and start it once before going further, by stick too. The first start of test.14 or later moves your settings, keys and channels to a new place in the flash. Don't switch off during it.
- Going back to an older test build can put settings back to their defaults or drop changes made since, TX lock among them. [The install notes](../install.md) say what each version keeps.

<!-- TX -->
<!-- source: docs/install.md, CHANGELOG.md -->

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

A file of ours that was cut short while downloading is refused too, by the app, also when it writes a USB stick, and by `pmr171 fw update`. That works for firmware from test.16 on. If it happens, download the file again.

## If the firmware keeps crashing: the rescue screen

When the firmware crashes three times in a row, each time within 10 minutes of starting, the radio opens its updater by itself. The screen says OPENPMR RESCUE and "3 STARTS IN A ROW CRASHED". It doesn't transmit, and it has erased nothing.

1. Connect the USB-C cable to your computer, start the app and press Connect radio. This takes the cable: over Bluetooth the radio only accepts a restart here.
2. Press Update the radio and write a firmware file that worked before. The radio shows no notice this time: it starts to erase once the app sends a file it accepts. From a computer without the app: `pmr171 fw update FW-NEW.bin`, which makes no backup here.
3. The radio restarts by itself with the new firmware.

If no update starts within 5 minutes, the radio tries a normal start by itself. The screen and the app count down to it, and Start now in the app starts it at once. If that crashes too, it waits 5 minutes longer each time, up to an hour. After a start it made by itself, the radio doesn't transmit for the first 10 minutes and says "TX off: crashed, turn off and on". Turn it off and on to transmit at once.

To try a normal start yourself, hold POWER for 3 s to switch off, then turn the radio on, or run `pmr171 restart`. If the last line of the screen shows FAULT and a number, send a photo of it with your report. A radio that freezes restarts by itself after about 32 seconds, and that counts as a crash: leave it alone three times in a row to get the rescue screen. The radio must read 11.0 V or more to take the file. If the rescue screen never comes up, use the stick.

Not seen on a radio yet.

<!-- TX -->
<!-- source: docs/serial-update.md -->

## Recovery over the debug link (SWD)

Developers back up and flash over SWD with an ST-Link V2 and openocd, on the board's `P6` header. Back up the whole flash before you write anything: it holds your radio's own calibration, and nobody else's backup can replace it. The steps are in [device-runs.md](../device-runs.md), a developer's guide. Never power the radio from the probe.

<!-- source: README.md -->

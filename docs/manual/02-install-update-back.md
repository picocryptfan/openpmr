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

V3.7.7 is about 1.37 MB and reaches flash sector 11. It doesn't reach the settings, keys and channels that OpenPMR keeps in sectors 12-13. An older OpenPMR kept its settings and keys in 10-11, and those are erased.

To go back to the last working OpenPMR, install its `FW-NEW.bin` by stick or by cable.

From test.16, built and not tried on a radio yet: the app can go back over the cable, with no stick.

1. In the app, connect, press "Update the radio" and let it back up. Open "Go back to the stock firmware".
2. Decide what happens to OpenPMR's channels, settings and keys. With the box "Also erase OpenPMR's channels, settings and keys" off, they stay on the radio. Whether a stock version writes over them isn't known, so save them to files first with the two buttons there. If you put OpenPMR back and it says "STORE MAY BE OLD: CHECK SETTINGS", part of them was gone: check your TX lock and settings, or restore the files. Someone with a debug probe can read them there, the keys too. Tick the box before you sell or lend the radio. If you tick it, first save what you want again to files with the two buttons there, and note your crypt keys, which no file holds. If the power goes before the radio says it is done, the erase may not be complete.
3. Pick the stock file, the version your radio had before OpenPMR. The app takes Guohetec's V3.7.2, V3.7.6 and V3.7.7 for the PMR-171 and refuses anything else. With V3.7.7, on a radio that still keeps OpenPMR's settings in sectors 10-11, the settings and keys are erased even with the box off. The app and the radio both say so before anything is written.
4. Press "Write the stock firmware". The app says what goes and what stays; press its button that names the write, or Cancel. Then the radio asks on its own screen: press ▶ within 30 seconds. Any other key means no. The question goes away by itself if the cable comes out.
5. Leave the cable and the battery in until the radio restarts. If the cable comes out, connect again and press "Continue the update". If the radio says FAILED, leave it on and don't take its battery out: if it goes off then, it may start only from the USB stick. "Continue the update" writes the file again. If the app says the battery is too low (under 11.0 V), connect 12 V power to the radio's DC input, not to the charger jack, and press it again. If the radio lost power and won't start, use the stick.

From a computer without the app: `pmr171 fw update FW-NEW.bin` with the stock file. It says what goes and what stays, offers to erase OpenPMR's channels, settings and keys, asks, then backs up and writes. The radio asks too.

No way back touches the bootloader. Keep the stock file and a good stick where you can find them.

### What each way keeps

| | OpenPMR installed over stock | Stock installed over OpenPMR |
|---|---|---|
| Firmware in sectors 1 up to the file's size | replaced | replaced |
| OpenPMR's settings, key slots and channels (flash sectors 12-13) | settings start from defaults, the stock's channels copied in once | left by the write, unless you tick the erase box in the app; whether the stock firmware writes there while it runs isn't known |
| The settings of an OpenPMR from before they moved to sectors 12-13 (sectors 10-11) | - | erased by a stock file of about 1.37 MB (V3.7.7); a 1,134,380-byte one (V3.7.6) leaves them |
| Stock channels, APRS, DMR, network settings (sector 14) | kept, only read | kept |
| Stock settings and calibration (serial EEPROM) | kept | kept as the stock left them |

<!-- source: docs/install.md, docs/tester-guide.md, README.md -->

### The first start from test.13 or older, and going back

The first start of test.14 or later moves your settings, key slots and channels into flash sectors 12-13 and keeps them. Don't switch the radio off during it. If the power is cut, the old copies are still whole and the next start tries again. Make a backup in the app first: Settings › Back up and Channels › Back up.

Going back to test.13 or older changes your settings with no message on the radio. The older build starts from your settings and key slots as they were at that first start, so a TX lock set since is gone and a key cleared since is back. It can't save channels, and once the newer build has copied its store over, the older build finds no channel list. When you update again, the newer build carries on from its own copy and drops what you changed on the older build. The app and `pmr171 fw update` ask before they write an older build; an update from a stick can't. Check the TX lock and your settings after each step. <!-- TX -->

Going back from test.15 to test.14 starts every setting at its default, TX lock among them. Your channels and key slots stay. That comes from the code, not from trying it. <!-- TX -->

Going back to test.15 or test.14 from test.16 keeps your settings, channels and key slots. A power set in watts becomes a power step that gives no more than those watts. A power set as a step stays that step. On a radio of power range 1, a steady carrier on 17 or 12 m at a low step (4 and 5 in the computer test) can be stronger there, up to 1.22 times the drive here: this version holds it lower, away from a stray signal at half the frequency. A steady tone in USB, as FT8 and JS8 send, can be stronger there too, but never over the watts you set. A channel's watts become a step worked out when the channel was saved: if you saved power table points after that, save the channel again first, or it can give more there. What the older build would send with more power or less protection comes back on its safe choice: the radio's own tuner is off, 10 m and 6 m TX is off, "TX audio from" is the mic if it was USB I/Q, the TX timer is 60 s if it was longer, and the compressor is at 0 if it was OFF. Tested on a computer, not on a radio. <!-- TX -->

test.14 has no Hold TUNE setting: holding TUNE there turns the radio's own tuner on and tunes with it, on 20 and 17 m with 9 to 12 W, even with that tuner off and Hold TUNE on "Outside tuner" here. The Regional TX range in Region 3 ends at 7.3 MHz in test.14. In test.15 and test.16 it ends at 7.2 MHz. <!-- TX -->

If you put a backup back in the older build, leave out four settings from it: the antenna tuner, 10 m and 6 m TX, "TX audio from" on USB I/Q, and the compressor at OFF. A backup holds them as they were here, and the older build acts on them. <!-- TX -->

Either way, save a backup in the app first (Settings › Back up), and check the TX lock and your settings afterwards.

test.16 keeps your settings when you go back to it from a later one. A value it doesn't know goes to its default. Tested on a computer.

test.16 is bigger than the versions before it. From test.14 or older, put test.15 on first, or use a USB stick. From test.13 or older, install test.15 and start it once before test.16, by stick too ([install notes](../install.md)).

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

# OpenPMR tester guide

This is a test build, not a release. It is OpenPMR, open-source firmware for the Guohetec PMR-171, with companion apps. It is built on UHSDR (GPLv3), and the source for exactly this build is in `source/`. The build's name is on the radio's About page and in its release notes. Please send back what works and what doesn't.

Before you start, read "Going back" below. You need a way to return to the stock firmware before you flash anything. [docs/known-issues.md](https://github.com/picocryptfan/openpmr/blob/master/docs/known-issues.md) lists what is known to be wrong or untested, and the release notes say which of its fixes are in your build.
## What is in this folder

| Folder or file | What it is |
|---|---|
| `firmware/FW-NEW.bin` | The OpenPMR update file. Its size and SHA-256 are in `firmware/SHA256SUMS`. |
| `app/` | The companion app, with this firmware built in (`app/firmware/`). It is plain files with nothing to install. |
| `start-linux.sh`, `start-windows.bat` | Start the app on your own computer. |
| `source/` | The source of this build: this project and the UHSDR fork it is built on, as two archives with a `SHA256SUMS` file. |

The stock firmware is not in this folder. It belongs to Guohetec. Before you start, note the stock version your radio runs now and get that version's `FW-NEW.bin` from them or from your dealer (see "Going back").

## What you need

- The radio, charged. A power cut part way through an update leaves no working firmware.
- Stock V3.6.0 or later on the radio now. Guohetec says versions below V3.6.0 kept the factory data differently and has its own steps for moving up from them. This build hasn't been tried on such a radio, so don't install it over one yet.
- A USB stick of 8 GB or less, formatted FAT32. Larger sticks usually come as exFAT, which the radio can't read.
- For the cable update: a computer with Chrome, Chromium or Edge, and a USB cable to the radio.

## TX lock

When your radio has no TX lock setting saved, a fresh install turns it on, and the radio won't transmit. A radio that has the setting saved keeps it. To turn it off, open Settings › Transmit › TX lock on the radio, or change "TX lock" on the app's settings page. The SWR trip, the watt limit, the PA temperature and supply checks and the TX timer stay on. The release notes for your build say whether a fresh install starts with TX lock on. <!-- TX -->

What transmit has been tried on: one radio, into an antenna through a tuner: 40 m on 9 and 15 Dec 2026, and 160, 80, 40, 20 and 17 m on 16 Dec. Two things you will meet:

- The radio's own power and SWR readings are wrong. The power reads far below the real output and the SWR can read nothing or too much. Use an outside power and SWR meter, and don't trust the radio's meter or the SWR trip alone. Known issues 1 and 5.
- 2 m and 70 cm transmit is refused with a reason on screen. <!-- TX -->

### Your first key-up

Treat it as the test. Use an antenna matched for the band, an outside meter, and be ready to stop.

1. In Settings › Transmit, turn on Low power if your build has that row: with it off, the lowest step on some radios is the lowest their own tuner works at, about 4 to 6 W. Then set TX power to its lowest step (not "keep current"), switch the TX timer on at 40 to 60 s, then turn TX lock off. <!-- TX -->
2. Key up with PTT first, for 3 s, on a band your antenna matches. Watch your outside meter. A refused key-up shows its reason on screen: note the text. <!-- TX -->
3. Step the power up one step at a time, and only while the outside SWR stays low. Don't go above what your antenna and meter are rated for. Steps 1 to 6 can give almost no power on 40, 20 and 17 m, so choose steps by the outside meter, not by the number. <!-- TX -->
4. On 10 m FM (28 MHz and up) step 1 isn't low power: two readings of it gave 14.7 W and 21 W. Check your antenna and supply first, and try USB before FM. Known issue 4. <!-- TX -->

Things that differ in this build:

- The radio's own tuner is off by default, and no relay has moved on a radio yet. On HF, use an external tuner or a band your antenna already matches. <!-- TX -->
- The SWR trip's lowest setting is 2, and there is no off. The watt limit (Settings › Transmit, 1 to 50 W) is always on. <!-- TX -->
- On a radio that isn't a PMR-171, the radio asks at start-up: "Is this radio a PMR-171?", showing the model it has saved. The knob picks, MENU or a press answers. If you say no, it asks "Enable TX at your own risk?". Both start on No, so two presses leave the radio receive only. The answer is kept in Settings › System › Model check. The filter and power tables are only filled in for the PMR-171.
- On the FT8 screen, MENU calls CQ. It answers by itself too: at most 5 calls, any key stops it, and the screen says why it stopped. <!-- TX -->
- With no calibration found, or a calibration value out of range, the radio says "No calibration found: TX off" and won't transmit.

## Install by USB stick

1. Check the file: in `firmware/`, run `sha256sum -c SHA256SUMS` (Windows: `certutil -hashfile FW-NEW.bin SHA256` and compare by eye).
2. Copy `FW-NEW.bin` to the top folder of the stick. The name must be exactly `FW-NEW.bin`.
3. Turn the radio off and put the stick in its USB-A port.
4. Turn the radio on. With a stick in, the radio goes straight to its updater, no key needed (tried on one radio with the factory stick). If it starts the installed firmware instead, turn it off, then hold BAND (or Power, if BAND does nothing) while you turn it on.
5. The screen shows "USB Disk detected.", then "Ereasing Flash..." (the stock's spelling) and a percentage.
6. At 100% it shows "Finished." and "Remove USB drive to reboot." Pull the stick out (let go of the key, if you held one). That restarts the radio into OpenPMR.

Take the stick out once the update is done: with a stick in, turning the radio on installs the stick's file again.

The first start sets up OpenPMR's own settings and copies the stock channels across once. Your stock settings and the radio's calibration are kept: the update never touches the bootloader, the calibration sector or the serial EEPROM.

If the screen shows "Error Code" and the light blinks, turn the radio off. Code 2 means the file name or the stick's format is wrong, and code 3 means the file is too big; both stop before anything is erased. After any other code, turn the radio on with a good stick in and it installs again.

Which stick: use one of 8 GB or less, formatted FAT32 with an MBR or no partition table. Most larger sticks come formatted exFAT, and Macs often use GPT; the radio's updater reads neither. Put the file in the top folder, named exactly `FW-NEW.bin`, and check Windows has not added a second `.bin`. On Linux, `sudo mkfs.fat -F 32 -I /dev/sdX` on the whole stick gives the same layout as the factory stick (replace `sdX` with your stick; this erases it). Card readers, sticks with a built-in hub and live-boot sticks with several partitions won't work. The radio talks to every stick at USB 1.1 speed, so a USB 3 stick has no edge. This comes from reading the updater's code; other sticks haven't been tried on a radio yet.

## Install by cable, from the app

The app carries this build's firmware, so there is no file to find.

1. Start the app and connect the radio over its usual link (Connect radio), with control.
2. Scroll to Update the radio and press Update the radio. The page shows one step at a time, with one button.
3. Press Restart the radio into its updater, then press the play key (▶) on the radio to say yes.
4. Press Connect to the updater. The first time, pick "DFU in FS Mode" in the window that opens. After that the page finds it by itself.
5. The page backs up the radio by itself. The backup goes to your Downloads folder and stays in the app.
6. Press Write and check. Keep the cable in and the radio on until the page says it is done. The radio restarts and the app connects to it again.

A shut button says why under it. Leave without writing is there until the write starts. "Use another file" writes a backup or another version. Linux: `start-linux.sh` offers to install the rule the updater needs, in a password window. Windows: the updater needs the WinUSB driver. Details, on the page, has the rest.

From the stock firmware, use the stick: the app can't talk to the stock firmware yet. From test.3 or later, use the flow below.

## Updating from test.3 or later, over the cable

Once the radio runs test.3 or later, later builds go on over its usual USB-C link, with no updater mode and no driver.

1. Connect the radio in the app (Connect radio), with control: press ▶ on the radio when it asks.
2. Press Update the radio. The app backs up the radio by itself, then offers Write the update.
3. Press Write the update. The radio shows a 5 s notice; any key on the radio stops it. Then it writes, checks and restarts by itself, in about a minute. Keep the cable in.
4. If the cable comes out, plug it back in, connect, and press Continue the update: it carries on where it stopped.

The radio must read 11.0 V or more on its battery or a 12 V supply, or it says no. From a computer without the app: `pmr171 fw update FW-NEW.bin`.

## Going back

Your stock channels, settings and calibration stay on the radio while OpenPMR runs: OpenPMR never writes where the stock firmware keeps them. Go back to the stock version you had and the radio comes back as you left it, settings and all.

To the stock firmware, by stick: copy the stock `FW-NEW.bin` to the stick and follow "Install by USB stick". Use the version your radio ran before, if you have its file; otherwise V3.7.6 (1,134,380 bytes). Some owners report lower VHF/UHF power, and the radio naming itself a Q900, after moving between stock versions, so the version you had is the safest way back. V3.7.7 is about 1.37 MB: it reaches flash sector 11 and erases OpenPMR's settings along with the app, so they start from defaults if you come back. Go back to V3.7.7 by stick: the app's cable update writes only up to sector 9.

To the last working OpenPMR: install the `FW-NEW.bin` from this folder by stick, or by cable from the app.

Neither way touches the bootloader, so the stick stays a way back. Keep the stock file and a good stick where you can find them.

## The app

The app is the files in `app/`. It needs no server on the internet and no install.

- Linux: run `./start-linux.sh`. It needs `python3`.
- Windows: double-click `start-windows.bat`. It uses PowerShell and opens Edge. This script has not been tried on Windows yet, so tell us if it fails.
- Either one serves the app on your own computer only (127.0.0.1) and opens an app window in Chromium, Chrome or Edge, whichever is installed. If none is found, it prints an address to open yourself.

Use Chrome, Chromium or Edge. It was tested in Chromium. Firefox 151 and later may work and is untested. Safari and phones are not supported yet. The app goes online only for the lists you open yourself: POTA and WWFF spots and Celestrak satellite data. Nothing else leaves your computer.

## Settings

- Open it on the radio: hold the knob or MENU for the Apps grid, then press 8 (or turn to the Settings tile and press). Hold MENU again to go back a level, out to the main screen.
- The first screen lists the groups: Display, Sound, Transmit, Receive, Modes, Scan, Position and time, Links, Radio, Crypt and hopping, System. Turn the knob to move, press ▶ or the knob to open one, or press its number (1 to 9).
- Inside a group, turn the knob to pick a setting. Its help text shows under the list. Press the knob (or ▶) to change it, turn to change the value, and press to keep it. Hold to put back the value from before. ◀ goes back to the groups.
- A change takes effect as you turn. It is saved about 10 s after the last change, while the radio is receiving.
- Amber settings (TX lock, TX range, region, TX timer, SWR trip and the other ones that change what goes out) are refused while the radio is transmitting. VOX can still be turned off or down then. The help line says "Not while transmitting". Change them between transmissions.
- Links and Radio are in the Settings app now. Crypt and hopping is still UHSDR's menu: open it with 0 on the Apps grid.
- In the app on your computer, connect the cable and open Settings, then "Read settings". It shows the same groups, names and help texts, from the radio's own list, with the same refusals. "Back up" saves every setting to a file and "Restore" puts it back, including files from older builds.

## What to test

Each item says what it needs. Items marked (coming) are in pull requests that may not be in your build: the release notes say which. Nothing here has been tried on more than one radio.

With an outside wattmeter into your antenna (keep each key-up to 3 s) <!-- TX -->:

1. Power against the radio's reading. First turn on Low power (Settings › Transmit) if your build has it, or the steps under the tuner's lowest (14 on 40 m) aren't used. On 40 m, key at steps 5, 10, 15 and 25 and send the outside watts next to what the radio shows. Then the same at step 1 and step 25 on 20 m and 17 m. This is the check the power meter's accuracy waits on. Known issues 1 and 2.
2. SWR. At the lowest step where the radio shows an SWR, send your outside meter's SWR next to the radio's. Known issue 5.
3. CW at step 25: key for 3 s and send the outside watts.
4. 10 m FM at steps 1, 5 and 25 on your own antenna, only if your build has #318 (coming): do the first key-up in USB, as above. Known issue 4.

Receive only, no meter needed:

5. FT8 on 7.074 MHz or 14.074 MHz until a free-text message or a "CQ DX" is listed. JS8 on 7.078 MHz: it has never decoded a real signal on the radio, so a decode is worth a report. Known issue 21.
6. Channels: store an FM and an AM channel, recall each, and check the radio comes up in that mode (known issue 15; #98 and #108, coming). Check a channel's power step and TX off setting (#251, coming).
7. The S-meter against a known signal, and noise reduction by ear. Known issue 20.
8. Control from a computer: the app over USB-C, and the app's rigctld server for WSJT-X, JS8Call or fldigi with Hamlib model 2 (#220 and #250, coming). Known issue 19.
9. The app's dashboard and its update page (#273 and the pull requests after it, coming), and your own settings through "Back up" and "Restore".

When you report, send the band, frequency, mode, power step, the watts and SWR on both meters, which meter, the supply current if you can read it, the firmware name from the radio's About page, and the text the radio showed if a key-up was refused. Please don't key a transmitter on this firmware without being ready to stop it.

## Known issues

The list is [docs/known-issues.md](https://github.com/picocryptfan/openpmr/blob/master/docs/known-issues.md): 26 items, each with what to do and the pull request that fixes it. The ones most likely to catch you are the radio's own power and SWR readings (1 and 5), power steps 1 to 6 on 40, 20 and 17 m (2), FM on 10 m (4), and the first start after installing over stock (17).

## Source and licence

OpenPMR is built on UHSDR and is licensed under GPLv3. `source/` holds the source of this exact build; `SHA256SUMS` there lists both archives.

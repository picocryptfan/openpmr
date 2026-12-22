# OpenPMR 1.0-beta1-test.8: tester guide

This is a test build, not a release. It is OpenPMR, open-source firmware for the Guohetec PMR-171, with a companion app that runs in your browser. It is built on UHSDR (GPLv3), and the source for exactly this build is in `source/`. Please send back what works and what doesn't.

Before you start, read "Going back" below. You need a way to return to the stock firmware before you flash anything.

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

## TX Lock is on

On a fresh install, TX Lock is on and the radio will not transmit. To turn it off, open Settings › Transmit › TX lock on the radio and set it to off, or change "TX lock" on the app's settings page. The SWR trip and the other protections stay on.

test.7 was the first build built to transmit, and test.8 still is: PTT, CAT and the app key up through the TX rules and the protections (SWR trip, PA temperature, supply, TX timer). I haven't tried it on the air yet. <!-- TX -->

If your radio has no TX Lock setting saved, a fresh install turns it on. A radio that has the setting saved keeps it.

### Your first key-up

Treat it as the test. Use an antenna matched for the band, a clear frequency, and be ready to stop.

1. In Settings › Transmit, set TX power and tune power to their lowest step (not "keep current"), and switch the TX timer on, at 40 to 60 s. Then turn TX lock off. Tune power sets the carrier you send by holding `.`. The radio's own tuner doesn't use it: it tunes at a step measured for each band, about 4 to 6 W. On a band with no measured step yet it tunes at step 1, and ends bypassed ("Low power") when the meter reads too little there. When the radio uses UHSDR's power levels instead of the power steps, it tunes at the lowest level. <!-- TX -->
2. Key up with PTT first, on a band your antenna matches, and watch the red power bar and your SWR meter. <!-- TX -->
3. To send a carrier for tuning, hold `.`. Any key, PTT or 30 seconds ends it, whatever the TX timer is set to. It refuses while a tune or an SWR sweep runs. <!-- TX -->
4. Step the power up slowly. The bar reads 0 to 25 W.

Things that differ in this build:

- The radio's own tuner: a short press of TUNE switches it on and off ("Tuner on", "Tuner off"). The T icon shows it: grey when off, white when on, green when matched, grey again when a tune failed. Holding TUNE puts back the band's stored match, with no carrier, when it has one; else it starts a tune at the band's tune step ("Tuning at tune step: TUNE stops", or "Tuning, lowest power" at step 1), and any press of TUNE stops it. The tune ends "Matched", or "Bypassed:" and the reason. On HF, use an external tuner or a band your antenna already matches. <!-- TX -->
- The SWR trip's lowest setting is 2, and there is no off. <!-- TX -->
- Auto-call (hold NUM 1) has no texts stored yet and says so.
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

## What's new in test.8

All of this is built and tested on a computer, and none of it is yet seen on my radio. Tell me what you see.

- Picking a mode (MODE key) turns its decoder on and tunes to its usual frequency, by ITU region: FT8 on 7.074 MHz, JS8 on 7.078 MHz, FT8 on 70 cm at 432.174 MHz. A mode with no usual frequency on the band you're on stays where it is and says so. The frequency you left a mode at is kept.
- Apps › APRS: a list of stations heard, newest first, with distance and direction once the GPS has a fix. A press shows a station's detail. It is receive only, and Mic-E, object, item and weather positions show as "no position". Set Settings › Text decoder to APRS and tune FM to your local APRS frequency (144.390 MHz in North America).
- Apps › HFSS: the frequency hopping screen. The knob's press turns hopping on or off, and with no key in the slot it stays off and says why. Hop sets from memories and TX hops are refused for now.
- Apps › TEXT opens the last text mode you used (CW, RTTY or PSK31). In FT8, BAND tunes to the band's FT8 frequency.
- The scope and waterfall are drawn by OpenPMR's own code now. Look for anything that draws differently from test.7: the trace and fill, the passband box after a filter change, span changes, the labels after a dial move, and a message over the scope.
- JS8 free text keeps its first word. Received words outside the radio's 10,800-word list show as "?".

## Known issues

- The S-meter now uses your radio's own calibration, since it read 15 to 20 dB high in test.6. It isn't checked against a known signal yet, so tell me what it reads on a quiet band and on a known signal.
- GPS: I don't know yet whether the radio has a GPS module fitted. Without one the GPS app says "No GPS data".
- Some frequencies show birdies (steady carriers that aren't on the air), and the waterfall shows marks while you tune.
- Nothing about transmit on the air is tested yet (see above). <!-- TX -->
- Crypt and hopping hasn't moved into the Settings app yet. Not every setting has moved into the Settings app yet. The rest are in UHSDR's menu, which the last groups point to.
- The cable update from test.3 on was tried on one radio with the command line, not yet with the app.

## Source and licence

OpenPMR is built on UHSDR and is licensed under GPLv3. `source/` holds the source of this exact build; `SHA256SUMS` there lists both archives.

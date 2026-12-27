# OpenPMR tester guide

This is a test build, not a release. It is OpenPMR, open-source firmware for the Guohetec PMR-171, with companion apps. It is built on UHSDR (GPLv3), and the source for exactly this build is in `source/`. The build's name is on the radio's About page and in its release notes. Please send back what works and what doesn't.

Before you start, read "Going back" below. You need a way to return to the stock firmware before you flash anything. [docs/known-issues.md](https://github.com/picocryptfan/openpmr/blob/master/docs/known-issues.md) lists what is known to be wrong or untested, and the [release notes for test.16](https://github.com/picocryptfan/openpmr/blob/master/docs/public/release-notes-test16.md) say what changed and what has been tried on a radio.

Before you update, make a backup in the app: in Settings, Read settings then Back up, and in Channels, Read channels then Back up. test.16 is bigger than the versions before it: from test.14 or older, put test.15 on first, or use a USB stick. From test.13 or older, install test.15 and start it once before test.16. That first start moves your settings, key slots and channels to a new place on the chip and keeps them, so don't switch the radio off during it. Going back to test.13 or older afterwards changes your settings (see "Going back").

If you go back to test.11 later, expect it to start from its defaults, because this build stores more settings than test.11 can read. That comes from the code, not from trying it. The Power meter scale you set for test.11 isn't kept: it starts again at 100 %.

## What is in this folder

| Folder or file | What it is |
|---|---|
| `README.md` | This guide. |
| `firmware/FW-NEW.bin` | The OpenPMR update file. Its SHA-256 is in `firmware/SHA256SUMS`. |
| `app/` | The companion app, with this firmware built in (`app/firmware/`). It is plain files with nothing to install. |
| `start-linux.sh`, `start-windows.bat`, `start-windows.ps1` | Start the app on your own computer. On Windows, use the `.bat`. |
| `50-openpmr-dfu.rules` | The Linux rule the updater needs. `start-linux.sh` offers to install it. |
| `source/` | The source of this build: one archive, with the UHSDR fork in its `uhsdr/` folder, and a `SHA256SUMS` file. |

The stock firmware is not in this folder. It belongs to Guohetec. Before you start, note the stock version your radio runs now and get that version's `FW-NEW.bin` from them or from your dealer (see "Going back").

## What you need

- The radio, reading 11.0 V or more on its battery or a 12 V supply. A power cut part way through an update leaves no working firmware.
- Stock V3.6.0 or later, or any OpenPMR build, on the radio now. Guohetec says versions below V3.6.0 kept the factory data differently and has its own steps for moving up from them. This build hasn't been tried on such a radio, so don't install it over one yet.
- A USB stick of 8 GB or less, formatted FAT32. Larger sticks usually come as exFAT, which the radio can't read.
- For a cable update, on a radio that already runs OpenPMR: a computer with Chrome, Chromium or Edge, and a USB cable to the radio.

## TX lock

TX lock is on in this build when your radio has no TX lock setting saved, and then the radio won't transmit. A radio that has the setting saved keeps it. To turn it off or on, hold PA on the main screen, open Settings › Transmit › TX lock, or change "TX lock" on the app's settings page. It can't be changed while the radio is transmitting. The SWR trip, the watt limit and the other protections hold with TX lock off. <!-- TX -->

Transmit has been tried on two radios: mine, into an antenna through a tuner, and a second one on @aramder's bench, mostly into a 50 ohm load. FM and CW have gone out on every HF band from 160 m to 10 m. Voice in SSB hasn't been listened to on another receiver. The release notes list what was seen, when and at what step. Two things you will meet:

- The watts the radio shows come from a curve measured on one PMR-171, where they were within -5 to +6 % of an outside meter from 1 W up, on nine bands. Yours may differ. The SWR reads high into a good load: 1.3 to 2.6 into 50 ohm on a second radio. Trust an outside power and SWR meter, and don't rely on the SWR trip alone. Known issues 1 and 5.
- 2 m and 70 cm transmit is refused with a reason on screen. <!-- TX -->

### Your first key-up

Treat it as the test. Use an antenna matched for the band, or a dummy load rated for the power, an outside meter, and be ready to stop. Never key up without one of the two connected. <!-- TX -->

Low steps can give more power than in test.11: <!-- TX -->

- In test.13 to test.15, with Low power off, a PMR-171 with board variant 2 on power range 0 doesn't go below step 8 on 160 m, 9 on 80 m, 14 on 40 and 20 m and 13 on 17 m. Those gave 4.3 to 6.3 W in FM on my meter on 16 Dec 2026. CW and SSB give more at the same step, about 12 W on 20 and 17 m by our own sums. test.16 has no Low power row and uses the power you set. <!-- TX -->
- Power range 1 now reaches full power. A step from 13 to 25 that you set on such a radio, or saved in a channel, gives far more at the first key-up: in FM on 40 m my outside meter read 1.8 W at step 12 and 23 W at step 25. <!-- TX -->
- Up to test.15, voice in narrow FM on 10 m from 28 MHz, from the microphone, puts out about 15 W or more at any step. test.16 follows the power you set, tested on a computer only. <!-- TX -->

Then:

1. In Settings › Transmit, set Power set by to Steps. Press PA for the Power panel and set the power step to 1. In Settings › Transmit, set Tune power to step 1 (not "as TX power") and switch the TX timer on at 40 to 60 s. Then turn TX lock off. <!-- TX -->
2. Key up with PTT first, for 3 s, on a band your antenna matches. Watch your outside meter. A refused key-up shows its reason on screen: note the text. <!-- TX -->
3. Step the power up one step at a time, and only while the outside SWR stays low. Don't go above what your antenna and meter are rated for. Steps 1 to 6 gave no power on 40, 20 and 17 m, and power hardly rises above step 20, so choose steps by the outside meter, not by the number. Stay at step 25 or below: steps 26 to 30 are barely tested. <!-- TX -->
4. This build refuses TX on 10 m and 6 m ("TX off: stray signals, 10/6/2 m"), because the radio can send weaker signals there, away from your frequency. Settings › Transmit › 10 m and 6 m TX allows it: use it only into a dummy load. Narrow FM there follows the power you set from test.16, tested on a computer only, so have an outside meter ready. Up to test.15 your voice from the microphone gave 14.7 W at step 1 on a second radio. Known issue 4. <!-- TX -->

Holding keys 1 to 4, on the radio or on the app's front panel, starts that key's A-CALL slot, which can transmit. Don't hold them unless you mean to send. <!-- TX -->

## What works differently

| Key or control | In test.11 | Now |
|---|---|---|
| MENU, press | nothing on the main screen | the Apps grid |
| MENU, hold | the Apps grid | a list of what every key does |
| PTT key on the front panel | nothing | transmits while you hold it, like the mic's |
| Power key, short press | nothing | shows the next meter |
| `.`, hold | sent a carrier | nothing |
| TUNE, press | turned the radio's tuner on or off | the same, and with the tuner on, auto tune is set at SWR 2.0 |
| TUNE, hold | refused | starts a tune, or recalls a saved match |

- PTT stops whatever the radio is sending by itself: FT8, FT4, JS8, Olivia, Hellschreiber, APRS, SSTV, CW or keyed text, the beacon, A-CALL. That press doesn't transmit. Let go, then press again to talk. <!-- TX -->
- In a panel, the knob moves between rows and a press opens the row to change it. Hold the knob or MENU to go back.
- Channel mode shows what its keys do on the bottom line, and asks before it clears or replaces a channel. A/B takes you back to the VFO from anywhere in it.
- A key you hold while the radio starts does nothing until you let go and press it again.
- CW transmits with the speaker off, so you hear no sidetone. It also goes out about 0.16 s behind your hand. <!-- TX -->
- The radio's own tuner is off by default. Holding TUNE now transmits and works it. Its relays have moved on one radio, into a 50 ohm load. It hasn't matched an antenna yet, so on HF use an external tuner or a band your antenna already matches, and if you use an external tuner, leave TUNE alone, or switch the radio's tuner off and set Settings › Radio › Hold TUNE to "Outside tuner" ([where it works](https://github.com/picocryptfan/openpmr/blob/master/docs/manual/05-transmitting.md)). <!-- TX -->
- The SWR trip's lowest setting is 2, and there is no off. The watt limit (Settings › Transmit › Watt protection, 1 to 50 W, starting at 20 W) is always on. <!-- TX -->
- This build is for the PMR-171. On a radio that isn't one, the radio asks at start-up: "Is this radio a PMR-171?", showing the model it has saved. The knob picks, MENU or a press answers. If you say no, it asks "Enable TX at your own risk?". Both start on No, so two presses leave the radio receive only. The answer is kept in Settings › System › Model check. The filter and power tables are only filled in for the PMR-171. <!-- TX -->
- On the FT8 screen, MENU calls CQ. It answers by itself too: at most 5 calls, any key stops it, and the screen says why it stopped. <!-- TX -->
- With no calibration found, or a calibration value out of range, the radio says "No calibration found: TX off" and won't transmit. <!-- TX -->

## Install by USB stick

1. Check the file: in `firmware/`, run `sha256sum -c SHA256SUMS` (Windows: `certutil -hashfile FW-NEW.bin SHA256` and compare by eye).
2. Copy `FW-NEW.bin` to the top folder of the stick. The name must be exactly `FW-NEW.bin`.
3. Turn the radio off and put the stick in its USB-A port.
4. Turn the radio on. With a stick in, the radio goes straight to its updater, no key needed (tried on one radio with the factory stick). If it starts the installed firmware instead, turn it off, then hold BAND (or Power, if BAND does nothing) while you turn it on.
5. The screen shows "USB Disk detected.", then "Ereasing Flash..." (the stock's spelling) and a percentage.
6. At 100% it shows "Finished." and "Remove USB drive to reboot." Pull the stick out (let go of the key, if you held one). That restarts the radio into OpenPMR.

Take the stick out once the update is done: with a stick in, turning the radio on installs the stick's file again.

The first start sets up OpenPMR's own settings and copies the stock channels across once. Coming from the stock firmware, turn the radio off and on once more before you use it. Your stock settings and the radio's calibration are kept: the update never touches the bootloader, the calibration sector or the serial EEPROM.

If the screen shows "Error Code" and the light blinks, turn the radio off. Code 2 means the file name or the stick's format is wrong, and code 3 means the file is too big; both stop before anything is erased. After any other code, turn the radio on with a good stick in and it installs again.

Which stick: use one of 8 GB or less, formatted FAT32 with an MBR or no partition table. Most larger sticks come formatted exFAT, and Macs often use GPT; the radio's updater reads neither. Put the file in the top folder, named exactly `FW-NEW.bin`, and check Windows has not added a second `.bin`. On Linux, `sudo mkfs.fat -F 32 -I /dev/sdX` on the whole stick gives the same layout as the factory stick (replace `sdX` with your stick; this erases it). Card readers, sticks with a built-in hub and live-boot sticks with several partitions won't work. The radio talks to every stick at USB 1.1 speed, so a USB 3 stick has no edge. This comes from reading the updater's code; other sticks haven't been tried on a radio yet.

## Install by cable, from the app

From the stock firmware, use the stick: the app can back up a radio on the stock firmware but can't install over it. If your radio runs test.3 or later, use the next section. The steps here are only for an OpenPMR build older than test.3.

The app carries this build's firmware, so there is no file to find.

1. Start the app and connect the radio over its usual link (Connect radio), with control.
2. Open Radio › Update and press Update the radio. The page shows one step at a time.
3. Press Restart the radio into its updater, then press the play key (▶) on the radio within 30 s to say yes.
4. Press Connect to the updater. The first time, pick "DFU in FS Mode" in the window that opens. After that the page finds it by itself.
5. The page backs up the radio by itself. The backup goes to your Downloads folder and stays in the app.
6. Press Write and check. Keep the cable in and the radio on until the page says it is done. The radio restarts and the app connects to it again.

A shut button says why under it. Leave without writing is there until the write starts. "Use another file" writes a backup or another version. Linux: `start-linux.sh` offers to install the rule the updater needs, in a password window. Windows: the updater needs the WinUSB driver. Details, on the page, has the rest.

## Updating from test.3 or later, over the cable

Once the radio runs test.3 or later, later builds go on over its usual USB-C link, with no updater mode and no driver. The step from test.13 to test.14 was tried this way on an earlier image of test.14's code (24 Dec 2026). To go to test.16, the radio needs test.15 first.

1. Connect the radio in the app (Connect radio), with control: press ▶ on the radio when it asks.
2. Open Radio › Update and press Update the radio. The app backs up the radio by itself, then offers Write the update.
3. Press Write the update. The radio shows a 5 s notice; any key on the radio stops it. Then it writes, checks and restarts by itself, in about a minute. Keep the cable in.
4. If the cable comes out, plug it back in, connect, and press Continue the update: it carries on where it stopped.

The radio must read 11.0 V or more on its battery or a 12 V supply, or it says no. From a computer without the app: `pmr171 fw update FW-NEW.bin`. It asks the same question as the app before a build from before the settings moved to sectors 12-13 goes on a radio that has them there.

## Going back

Your stock channels, settings and calibration stay on the radio while OpenPMR runs: OpenPMR never writes where the stock firmware keeps them. Go back to the stock version you had and the radio comes back as you left it, settings and all.

To the stock firmware, by stick: copy the stock `FW-NEW.bin` to the stick and follow "Install by USB stick". Use the version your radio ran before, if you have its file; otherwise V3.7.6 (1,134,380 bytes). Some owners report lower VHF/UHF power, and the radio naming itself a Q900, after moving between stock versions, so the version you had is the safest way back. V3.7.7 is about 1.37 MB: it reaches flash sector 11, below where test.14 and later keep your settings, keys and channels. The app can also put the stock firmware back over the cable ("Update the radio", then "Go back to the stock firmware"), with your own copy of the file. That hasn't been tried on a radio yet, so use the stick if you can.

To the last working OpenPMR: install the `FW-NEW.bin` from this folder by stick, or by cable from the app.

To test.15 or test.14 from test.16: your settings, channels and key slots stay, with a few transmit settings on their safe choice, and the older version's faults come back ([test.16 notes](https://github.com/picocryptfan/openpmr/blob/master/docs/public/release-notes-test16.md#going-back)). <!-- TX -->

To test.13 or older: the older build starts from your settings and key slots as they were before test.14 or later first moved them, with no message on the radio, so a TX lock set since is gone and a key cleared since is back. It can't save channels. Check the TX lock and your settings after each step; the [test.14 notes](https://github.com/picocryptfan/openpmr/blob/master/docs/public/release-notes-test14.md#if-you-go-back-to-an-older-build) have the steps. <!-- TX -->

Neither way touches the bootloader, so the stick stays a way back. Keep the stock file and a good stick where you can find them.

## The app

The app is the files in `app/`. It needs no server on the internet and no install.

- Linux: run `./start-linux.sh`. It needs `python3`.
- Windows: double-click `start-windows.bat`. It uses PowerShell and opens Edge. This script has not been tried on Windows yet, so tell me if it fails.
- Either one serves the app on your own computer only (127.0.0.1) and opens an app window in Chromium, Chrome or Edge, whichever is installed. If none is found, it prints an address to open yourself.

Use Chrome, Chromium or Edge. It was tested in Chromium. Firefox, Safari and phones are untried. Once a day at most, the app asks GitHub whether there is newer firmware. This is on by default; turn it off in Radio › Update. It also goes online for the lists you open yourself: POTA and WWFF spots and Celestrak satellite data.

Your logger, WSJT-X, JS8Call or fldigi can use the radio through the app. In its settings, tick "Let other programs on this computer use the radio", then pick Hamlib's NET rigctl (model 2) on port 4532 in the other program.

## Settings

- Open it on the radio: press MENU or hold the knob for the Apps grid, then press 8 (or turn to the Settings tile and press). Hold the knob or MENU to go back a level, out to the main screen.
- The first screen lists the groups: Display, Sound, Transmit, Receive, Modes, Scan, Position and time, Links, Radio, Crypt and hopping, System, A-CALL, Broadcast FM. Turn the knob to move, press ▶ or the knob to open one, or press its number (1 to 9 for the first nine).
- Inside a group, turn the knob to pick a setting. Its help text shows under the list. Press the knob (or ▶) to change it, turn to change the value, and press to keep it. Hold to put back the value from before. ◀ goes back to the groups.
- A change takes effect as you turn. It is saved about 10 s after the last change, while the radio is receiving.
- Amber settings (TX lock, TX range, region, TX timer, SWR trip and the other ones that change what goes out) are refused while the radio is transmitting. VOX can still be turned off or down then. The help line says "Not while transmitting". Change them between transmissions. <!-- TX -->
- In the app on your computer, connect the cable, open Settings › Radio settings, then press Read settings. It shows the same groups, names and help texts, from the radio's own list, with the same refusals. "Back up" saves every setting to a file and "Restore" puts it back, including files from older builds.

## What to test

Start in receive. These need no transmitting:

1. Your settings and channels after the update: is anything missing, or in the wrong mode?
2. The keys in the table above, the panels, and channel mode.
3. JS8 on 7.078 MHz and FT8 on 7.074 MHz.
4. The app's new layout, and your logger or WSJT-X through it. Tell me what doesn't fit or doesn't respond.

New in test.14: are your settings, channels and key slots as they were before the update? Do the app's front panel, VFO controls, Scan, Preamp and Listen do what they say? What do FT8, JS8, CW, RTTY and PSK31 decode beside another program on the same antenna? Does Restore put your backup back?

New in test.15: how do your AM and FM voice sound to another station? Do your packets, and the radio's own FT8 and JS8 sends, get decoded? Does Hold TUNE work your outside tuner? Do a USB keyboard's keys do what the manual says? <!-- TX -->

New in test.16: does the watts figure match your outside meter? With "TX audio from" on mic, do the radio's own FT8 and JS8 sends get decoded? Does plain DIGI from a program go out? Who hears your WSPR beacon? Are the built-in channel lists right where you are? <!-- TX -->

If you have an outside wattmeter, and an antenna matched on the band:

5. Set Power set by to Steps and turn TX lock off. In FM, key for 3 s at steps 5, 10, 15, 20 and 25, and note the outside watts and the radio's each time. Stop at what your antenna, meter and supply are rated for. <!-- TX -->
6. Do the same in CW at step 25. <!-- TX -->
7. The front panel's PTT key: it should transmit while held and stop when you let go. <!-- TX -->
8. Start an FT8 CQ, then press PTT: it should stop, and not transmit until you press again. <!-- TX -->

Send the band, mode, step, both meters' watts and SWR, and your supply voltage. If the radio refuses or trips, send the text it showed. Please don't key a transmitter on this firmware without being ready to stop it. <!-- TX -->

## Known issues

The list is [docs/known-issues.md](https://github.com/picocryptfan/openpmr/blob/master/docs/known-issues.md): each item with what to do and, where there is one, the fix. The ones most likely to catch you are the radio's own power and SWR readings (1 and 5), power steps 1 to 6 on 40, 20 and 17 m (2), FM on 10 m (4), and the first start after installing over stock (17).

## Report a problem

Send a photo of the screen, what you did and what happened, the firmware name from the radio's About page, and the radio's model and hardware version.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

## Source and licence

OpenPMR is built on UHSDR and is licensed under GPLv3. `source/` holds the source of this exact build; `SHA256SUMS` there lists the archive.

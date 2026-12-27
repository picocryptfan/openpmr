# OpenPMR 1.0-beta1-test.15

Open firmware for the Guohetec PMR-171, with a companion app that controls and updates the radio over its USB-C cable (Linux, and Windows to try). This is a test build, mostly about transmitting. These notes list what changed since test.14. [CHANGELOG.md](../../CHANGELOG.md) has the longer list, and [the manual](../manual/README.md) explains the screens and settings.

Much of this has been tested on a computer only. "Tried on a radio" below lists what has been seen on one.

It runs on the PMR-171 only. The TBR-119 and Q900 don't have their tables yet.

## Read this before you update

- Make a backup in the app first: in Settings, press Read settings, then Back up, and in Channels, press Read channels, then Back up. Neither file holds your keys, so keep your own record of those.
- Install test.15 before the version that comes after it. That one will be bigger, and test.14 and older can't take it over the cable ([install notes](../install.md)).
- On test.13 or test.14, don't hold TUNE on 20 or 17 m with the radio's own tuner: it tunes there at about 9 to 12 W, more than meant. No harm was seen. Update first. test.15 tunes at about 5 W or less. <!-- TX -->
- Hold TUNE on a supply of 13.8 V or less, whichever tuner you use. <!-- TX -->
- AM and the radio's own FT8, FT4, JS8, SSTV, Olivia and packet sends now give the power your step sets. Check the step before your first one. <!-- TX -->
- As in test.14, this build doesn't transmit on 10 m or 6 m until you turn on Settings › Transmit › 10 m and 6 m TX. On both bands the radio can send weaker signals away from your frequency, so turn it on only for a dummy load or tests. <!-- TX -->
- TX lock is on if your radio has no TX lock setting saved. Hold PA to turn it off or on. <!-- TX -->
- Coming from test.13 or older: the first start moves your settings, key slots and channels to a new place on the chip. Don't switch the radio off during it. If the power is cut anyway, the old copies are still whole and the next start tries again.
- Coming from test.11 or test.12? Also read "Read this before you update" in [the test.13 notes](release-notes-test13.md).

Before your first key-up, turn on Low power, set a low step, and use a band your antenna is matched on. <!-- TX -->

## The main changes

- AM transmits properly. The step sets the peak power, which loud speech reaches, and the carrier is about a quarter of it. Before, it put out about half a milliwatt at any step. On 6 m it is still weak. Check your SWR in CW or FM first: at low steps the SWR trip can't act on the AM carrier. <!-- TX -->
- FM voice stays inside the deviation you set, 2.5 or 5 kHz, with a sub-tone or tone burst counted in. APRS and packets go out with both tones at 3 kHz deviation in wide and 2.5 kHz in narrow. Your microphone's voice in narrow FM from 28 MHz up is made by another chip, and what limits it isn't known. <!-- TX -->
- The radio's own FT8, FT4, JS8, SSTV, Olivia and packet sends go out at full strength. In test.13 and test.14 they were far too weak. <!-- TX -->
- Hold TUNE for an outside automatic tuner. Set Settings › Radio › Hold TUNE to "Outside tuner", with the radio's own tuner off. Holding TUNE then sends about 5 W for 3 s at most, on 160, 40, 20 and 17 m on a radio like the one measured, or on a band whose power table you have filled in. Elsewhere it sends nothing and says so. The default is still the radio's own tuner. <!-- TX -->
- The band plans of the Regional TX range are up to date. Canada and the United States have the whole 60 m band (5351.5 to 5366.5 kHz) and USB voice on the four other 60 m channels, Region 3's 40 m is 7000 to 7200 kHz, and Canada's 1.25 m is corrected. The Region setting's help says which to pick. <!-- TX -->

## Other changes

### Transmit

- Voice peaks in SSB, AM and FreeDV, and sound from a computer over USB in these modes, stay at the step you set. If your voice comes through weaker at the same step, go up a step or two. <!-- TX -->
- The speech compressor's OFF no longer takes the limit off your audio. <!-- TX -->
- With "TX audio from" set to USB I/Q, the radio now follows the power step. In test.13 and test.14 it drove the transmitter as hard as it can, by my reading of the code. <!-- TX -->
- A key-up no longer starts with a burst of the end of your last transmission. <!-- TX -->
- FreeDV sends your last words: the radio stays on up to half a second in 700D after you let go. <!-- TX -->
- Narrow FM from 28 MHz up: packets, sound over USB, line in and voice keyer clips now go out with their sound and follow the power step. Your voice from the microphone still gives about 15 W or more at any step there. <!-- TX -->
- The 1750 and 2135 Hz tone burst in wide FM is about 2.9 kHz deviation, where it was about 5.8. <!-- TX -->
- With Regional and Canada or the United States, AM is refused on 60 m: it is too wide for the band there. In the United States the limit from 5351.5 to 5366.5 kHz is 9.15 W ERP, and the radio doesn't hold its power to it. <!-- TX -->
- Moving to a frequency or channel where the radio has to stop transmitting now stops it, also while the app's PTT or a Bluetooth mic is held. <!-- TX -->
- The radio's own tuner tunes at about 5 W or less. Where that is too little to read an SWR, it says "Bypassed: low power": use an outside tuner there. <!-- TX -->
- The app: Stop also cancels an automatic tune that is about to start, and Tune no longer takes over a tune started on the radio. VFO, split, RIT and XIT can't be changed while a send waits for its turn. <!-- TX -->
- A USB keyboard on the radio now has the stock's keys, and F1 no longer transmits. TAB starts and stops what you type in RTTY, PSK and CW, and ALT+F1 to ALT+F5 send your A-CALL texts. It also types a frequency, a setting or a message. [The manual](../manual/03-keys-and-screens.md) has the keys. <!-- TX -->

### Receive, modes and the app

- PSK31, CW, RTTY, NAVTEX, WSPR and APRS read weaker signals: about 6 dB weaker for PSK31, 3 for RTTY, 2 for CW and NAVTEX, 1.5 for WSPR and 1 for APRS, measured on a computer.
- APRS and DSC receive with the squelch closed, and FM squelch 19 and 20 open on a strong signal.
- In CW the receive filter follows your CW pitch.
- FT8 and FT4 contacts work with calls such as EA8/K1ABC and K1ABC/QRP. <!-- TX -->
- A mode set by a CAT program holds through the next frequency it sets, onto a new band too.
- The app's scope shows stations at their true frequency, and it shows the radio's RIT and XIT.
- Moving the dial while transmitting no longer leaves receive on the old frequency.
- The channel sets follow today's plans. Channels already in your radio stay as they are until you use "Load channel sets".
- New for developers: `tools/emulator` runs the firmware on a computer.

## Tried on a radio

On my radio, receive only, 25 Dec 2026, a build of this exact firmware code: <!-- TX -->

- It went on over the USB cable, on top of a build made after test.14, and the radio read it back as sent. After that, after more restarts and at the end of the hour, 209 settings and 177 channels read the same, sectors 0, 14 and 15 matched the copies saved before, and the receiver heard as before.
- FT8 on 40 m for 6 minutes: the radio read 16 messages, and jt9, WSJT-X's own decoder, read 12 from the same sound. The radio had all 12. WSPR on 40 m for 24 minutes read nothing, and in the half that was also given to wsprd, it read nothing either.
- FM squelch opened on steady signals and stayed shut on noise. APRS, PSK31, RTTY and CW ran for 4 to 10 minutes each and decoded no station. Whether one was on the air there is not known.
- No audio block was missed or late. The radio had no keys saved, so key slots weren't part of this.

Nothing was transmitted with this exact build. In particular, the radio's own tuner has not been tried with its new steps. <!-- TX -->

Earlier builds of the same code, 25 Dec 2026. On Aram's radio, on a bench into an attenuator and a spectrum analyzer at 12.0 V: <!-- TX -->

- AM on 20 m: a 4.4 W carrier at step 20 and 14.3 W peaks with a full tone, about 91 % modulation. On 80 m at step 10, a 0.28 W carrier. <!-- TX -->
- An FT8 send on 20 m at step 10: 2.5 W for 13 s, and it ended by itself. <!-- TX -->
- A packet on 28.5 MHz in narrow FM at step 10: 0.8 W, with its tones on it. <!-- TX -->
- FM deviation on 20 m with steady tones over USB: close to what was aimed for, except the higher tone in wide, which read about 5.8 kHz where 5 is the setting. That reading may be off by 1 kHz, and it isn't settled. <!-- TX -->

On my radio, receive only: an update over the cable kept 209 settings, 35 channels and the key slots, and the receiver heard as before.

No station or program has yet been recorded decoding this radio's own signal, in any mode.

## Known not to work

- AM is weak on 6 m, and on any board but the PMR-171 with board variant 2. <!-- TX -->
- Steps 1 to 5 give very little on most bands, and on 40, 20 and 17 m steps 1 to 6 gave no power. Power hardly rises above step 20. <!-- TX -->
- The TX timer (60 s by default) cuts the longer SSTV pictures and long Olivia texts short. <!-- TX -->
- Transmitting on 2 m and 70 cm is refused. <!-- TX -->
- Your microphone's voice in narrow FM on 10 m from 28 MHz ignores the power step: about 15 W or more. <!-- TX -->
- The radio's SWR reads high into a good load: 1.3 to 2.6 into 50 ohm on a second radio ([#150](https://github.com/picocryptfan/openpmr/issues/150)). Trust an outside meter.
- The watts come from one radio's curve, so yours may differ. At full power on 13.8 V or more, the 20 W limit can trip in normal use. Lower the step or raise the limit. <!-- TX -->
- On 10 m and 6 m the radio can send weaker signals far from your frequency ([#411](https://github.com/picocryptfan/openpmr/issues/411)), and pairs of weaker signals a few kHz either side, seen on 6 m and 20 m. The cause isn't known. Measured by Aram. <!-- TX -->
- On 17 and 12 m, near 1 W on a 12 V supply, the radio also sends a weaker signal at half your frequency. On 13.8 V it was about 50 dB or more under the carrier, so use 13.8 V there. Measured by Aram. <!-- TX -->
- SSB is distorted at low power steps. <!-- TX -->
- FreeDV goes out on the opposite sideband from the one you pick, and its 700D is 55.6 Hz off, sending and receiving. In 1600 you can hear others. Mended for the next version. <!-- TX -->
- The KEYER app records and plays received audio, but can't send yet.
- "Go back to the stock firmware" in the app refuses every file for now. Use the USB stick, below.
- The app's SWR sweep page can show only a made-up sweep or one saved as a CSV file.
- If you press the mic's PTT just as FT8 or another send ends, the radio may transmit instead of only stopping. Letting go ends it. <!-- TX -->
- PSK31, APRS and NAVTEX haven't decoded a real signal yet. Noise reduction hasn't been listened to, the S-meter hasn't been checked against a known signal, and some frequencies have birdies.
- A turn of the knob from the app failed once, and the app can lose control while it sends a key press.
- After crashes or a long stay in the updater, my radio's receiver went deaf twice. Turning it off and on with the POWER button cured it the second time. The cause isn't known.
- After a first install over the stock firmware, the radio can say "TX off: no calibration loaded" and forget its settings. Turn it off and on again.

[Known issues](../known-issues.md) has more, and [the manual's last chapter](../manual/10-what-it-doesnt-do-yet.md) lists what the firmware and the app don't do yet.

## What to test

Use an antenna matched for the band or a dummy load, keep the step low at first, and stop at what your antenna, meter and supply are rated for. <!-- TX -->

1. AM and FM voice: ask another station for a report on loudness, distortion and width. <!-- TX -->
2. Packets and APRS: did another station or gateway decode you? <!-- TX -->
3. The radio's own FT8 and JS8 sends: who decoded them, and what report did you get? <!-- TX -->
4. Hold TUNE with an outside tuner: did it match, on which bands, and what did the screen say? <!-- TX -->
5. A USB keyboard on the radio: do the keys do what the manual says, and does anything transmit that shouldn't? <!-- TX -->

Send the band, mode, step, your meters' watts and SWR, and your supply voltage. If the radio refuses or trips, send the text it showed.

## Install or update

You need the stock `FW-NEW.bin` for the version your radio came with before you start: it is your way back. It belongs to Guohetec, so it isn't here. The radio needs 11.0 V or more, on its battery or a supply.

Check the download first: `sha256sum -c SHA256SUMS` in its folder.

By USB stick, from the stock firmware (V3.6.0 or later) or any OpenPMR build:

1. Copy `FW-NEW.bin` to the top folder of a FAT32 stick of 8 GB or less. The stick that came with the radio works.
2. Turn the radio off, put the stick in the USB-A port, and turn the radio on.
3. Wait for "Finished.", then pull the stick out. The radio restarts. Don't leave the stick in, or the radio installs again at the next start.

From the stock firmware, turn the radio off and on once more before you use it. [The install notes](../install.md) have what to do if it fails.

By cable, only if the radio already runs OpenPMR: press "Update the radio" in the app, or run `pmr171 fw update FW-NEW.bin`. Update the app along with the radio.

## If you go back to an older build

To test.14: every setting starts at its default, TX lock among them, and test.14 then saves those over yours. Your channels and key slots stay. Save a backup in the app first (Settings › Back up), and check the TX lock and your settings afterwards. It has no Hold TUNE setting, and your choice is kept for when you come back. test.14's faults come back too: AM and the radio's own digital sends put out almost nothing, F1 on a USB keyboard transmits, and don't use USB I/Q as the TX audio or hold TUNE on 20 or 17 m with the radio's own tuner. This comes from the code, not from trying it. <!-- TX -->

To test.13 or older: the older build starts from your settings and key slots as they were before test.14 or test.15 first moved them. A TX lock you set since is gone, and a key you cleared since is back. Read [the steps in the test.14 notes](release-notes-test14.md#if-you-go-back-to-an-older-build) first. <!-- TX -->

## Going back to the stock firmware

Put your stock `FW-NEW.bin` on the stick and install it the same way. OpenPMR never writes where the stock firmware keeps its channels and settings, or the chip that holds the calibration, and never touches the updater the stick uses. [The install notes](../install.md#going-back-to-stock) say what each stock version keeps of your OpenPMR settings.

## Report a problem

Send a photo of the screen, what you did and what happened, the firmware name from the radio's About page, and the radio's model and hardware version.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

## Thanks

- Aram ([@aramder](https://github.com/aramder)): the [PMR-171 teardown](https://aramd.net/PMR-171-Teardown/), the bench measurements on a second radio and the code reviews. In this build Aram's bench and reviews found the AM, packet, keyboard and 60 m faults.
- [@IU1WXY](https://github.com/IU1WXY): tracing the stock firmware, and in this build fixes to receive, FT8, RTTY and channel loading, the emulator, and finding that RTTY with two stop bits was misread.

GPLv3 or later ([LICENSE](../../LICENSE)). The firmware's source is in this repository under `uhsdr/`.

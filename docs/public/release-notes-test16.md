# OpenPMR 1.0-beta1-test.16

Open firmware for the Guohetec PMR-171, with a companion app (Linux, and Windows to try). This is a test build. These notes list what changed since test.15. [CHANGELOG.md](../../CHANGELOG.md) has the longer list, and [the manual](../manual/README.md) explains the screens and settings.

Much of this has been tested on a computer only. It runs on the PMR-171 only.

## Read this before you update

- Make a backup in the app first: Read settings then Back up in Settings, and Read channels then Back up in Channels. Neither file holds your keys.
- From test.14 or older, put test.15 on first, or use a USB stick: this build is bigger, and test.14 and older can't write it over the cable. From test.13 or older, install test.15 and start it once before this one, or a stick install loses your settings and keys ([install notes](../install.md)).
- The desktop app of test.13 to test.15 doesn't wait for your yes before it writes some firmware files, an older version or the stock firmware among them. Update with the browser version, or with this version's app.
- If you go back to test.15 or test.14 later, a power set in watts becomes a power step that gives no more than those watts.
- After the update your power stays as it was until you next set it. A program that sends a power step (Hamlib does) ends your watts, and the step can be more power than you had. <!-- TX -->
- The radio's own digital sends now work with "TX audio from" on mic. Check your power before your first one. <!-- TX -->
- If you filled in a power table for 10 m, measure those points again. <!-- TX -->
- This build doesn't transmit on 10 m or 6 m until you turn on Settings › Transmit › 10 m and 6 m TX. The radio can send weaker signals away from your frequency there, so turn it on only for a dummy load or tests. <!-- TX -->
- TX lock is on if your radio has no TX lock setting saved. Hold PA to turn it off or on. <!-- TX -->
- From test.11 or test.12, read [the test.13 notes](release-notes-test13.md) too.

Before your first key-up, set a low power and use a band your antenna is matched on. <!-- TX -->

## The main changes

- **Power in watts.** The radio and the app show and set watts on the bands that have a power table. "5W" is what you set, "15W MAX" the most the band gives, and "about 5W" means the figure is a guess between measured bands. Other bands stay in steps. A new radio starts at 5 W. <!-- TX -->
- **The radio's own FT8, FT4, JS8, SSTV and Olivia sends work whatever "TX audio from" is set to,** and so do its new WSPR and Feld Hell sends. Up to test.15 they needed USB audio. <!-- TX -->
- **Plain DIGI sends the computer's sound.** DIG-U and DIG-L, which WSJT-X picks as `Data/Pkt`, used to key the radio and send nothing. The microphone is never sent there. With VOX on, any sound the computer plays to the radio can key it. <!-- TX -->
- **WSPR beacons** sent by the radio itself, at 0.2 to 5 W, for 1 to 24 hours, from the WSPR page's MENU or the app. It needs your call sign, grid and a set clock. PTT, any key or the dial ends it. <!-- TX -->
- **Feld Hell.** Pick it from the modes list, then send text from the app, a program or a stored A-CALL. <!-- TX -->
- **Channel lists by region:** 1,601 channels in 62 lists, built in. Hold BAND for the lists, and hold ◀ or ▶ to scan one. The app's Channels by region copies the ones you tick into empty places.
- **Going back keeps your settings and channels,** to test.15 or test.14 ([below](#going-back)). <!-- TX -->
- **Narrow FM on 10 m follows the power you set,** from the microphone too. Up to test.15 your voice went out at about 15 W or more at any step there. Measured by Aram. <!-- TX -->

## Other changes

### Transmit

- Hold TUNE for an outside tuner sends about 7 W, on 160 to 10 m and on both power ranges. It never goes over your power or Watt protection. <!-- TX -->
- If a steady carrier of about 3 W or more shows no power at the output for half a second, the radio stops sending and says so. <!-- TX -->
- On 17 and 12 m a steady carrier stays out of a small range of power where the radio also sent a signal at half your frequency. Set a power inside it and about 0.35 W goes out. SSB, AM, some digital modes and the radio's own tuner aren't covered, so use 13.8 V there. An outside tuner tuned with plain TUNE needs step 11 or more on 17 m, 10 on 12 m (in FM, 13 and 12). This is for board variant 2 on power range 1. Measured by Aram. <!-- TX -->
- AM follows the power in watts: your figure is the peak, and the carrier about a quarter of it. <!-- TX -->
- The TX compressor no longer weakens the radio's own digital sends. <!-- TX -->
- FreeDV goes out on the sideband you pick, and 700D works with other FreeDV programs. Older versions and this one can't hear each other in 700D. <!-- TX -->
- The TX timer also has 2, 3, 5 and 10 minutes. The default stays 60 s. <!-- TX -->
- If the firmware arrived incomplete, the radio says "TX off: firmware not complete". Receive and updating still work, so write it again. <!-- TX -->

### Channels, the app and the stock firmware

- "Load channel sets" is now "Clear channel sets". It takes out the sets earlier versions put in 801 to 1000, and leaves any you changed.
- A channel lost on its way to the app is asked for again, so it no longer goes missing from a backup.
- "100 % means 20 W", off by default, makes a program's 0 to 100 % mean 0.2 W for each percent. <!-- TX -->
- 4 m is in the BAND list in ITU Region 1. The Filters and Regional ranges don't transmit there. <!-- TX -->
- The app and `pmr171 fw update` can put the stock firmware back over the cable ([below](#going-back)).

## Tried on a radio

This exact file was run on my radio on 26 Dec 2026, receive only. The update from the build before it, over the cable, kept all 215 settings and all 177 channels, the seven decoders missed no audio, a saved setting came back after a restart, and the radio found its firmware complete. Nothing was transmitted with this file.

On my radio, on earlier builds of the same code, 25 Dec 2026, on an antenna through an outside tuner. The watts are the radio's own reading, which is lower than a wattmeter's there. <!-- TX -->

- The 7 W tuning carrier read 4.6 to 4.9 W on 40 m and 5.3 to 6.0 W on 20 m, with an SWR of 2.2 to 2.5 when the tuner had finished. <!-- TX -->
- FT8 stopped after 2.5 s read 1.9 to 2.5 W on 40 and 20 m. No whole FT8 message was sent, since the SWR stayed over 2. <!-- TX -->
- FM with 5.0 W set read 3.35 W on 160 m and 3.45 W on 80 m. On 40 m at step 14 the SWR trip ended each of three tries. <!-- TX -->
- Receive: seven decoders missed no audio, and settings and channels stayed through the update.

Not tried on a radio yet: the radio's own digital sends with "TX audio from" on mic, WSPR beacons and Feld Hell sends (tested on a computer only), plain DIGI, the channel lists, narrow FM on 10 m, installing this file from a USB stick, and going back to an older version or to the stock over the cable. <!-- TX -->

## Known not to work

- AM is weak on 6 m, and on any board but the PMR-171 with board variant 2. The lowest steps give very little on most bands. <!-- TX -->
- Transmitting on 2 m and 70 cm is refused. <!-- TX -->
- The radio's SWR reads high into a good load ([#150](https://github.com/picocryptfan/openpmr/issues/150)), and the watts come from one radio's curve. Trust an outside meter.
- On 10 m and 6 m the radio can send weaker signals away from your frequency, and a higher supply doesn't cure all of them ([known issues](../known-issues.md), 4 and 31). <!-- TX -->
- SSB is distorted at low power. <!-- TX -->
- If you press the mic's PTT just as a digital send ends, the radio may transmit. Letting go ends it. <!-- TX -->
- The KEYER app can't send yet.
- PSK31, APRS and NAVTEX haven't decoded a real signal yet.
- After a crash or a long stay in the updater, the receiver can go deaf. Turning it off and on with the POWER button has cured it.
- After a first install over the stock firmware, the radio can say "TX off: no calibration loaded". Turn it off and on again.

[Known issues](../known-issues.md) has more.

## What to test

Use a matched antenna or a dummy load, and keep the power low at first. <!-- TX -->

1. Watts: compare what you set with your outside meter on each band. <!-- TX -->
2. With "TX audio from" on mic, send FT8 and JS8 from the radio. Who decoded them? <!-- TX -->
3. Plain DIGI from a program such as WSJT-X: does it go out and get decoded? <!-- TX -->
4. A WSPR beacon: who heard it, and at what power? <!-- TX -->
5. The channel lists: are the frequencies right where you are?
6. Hold TUNE with an outside tuner: did it match, on which bands, and what did the screen say? <!-- TX -->

Send the band, mode, power, your meters' watts and SWR, and your supply voltage. If the radio refuses or trips, send the text it showed.

## Install or update

Have the stock `FW-NEW.bin` for the version your radio came with before you start: it is your way back, and it isn't here. The radio needs 11.0 V or more.

Check the download first: `sha256sum -c SHA256SUMS` in its folder.

By USB stick, from the stock firmware (V3.6.0 or later) or an OpenPMR build (from test.13 or older, see above first):

1. Copy `FW-NEW.bin` to the top folder of a FAT32 stick of 8 GB or less.
2. Turn the radio off, put the stick in the USB-A port, and turn the radio on.
3. Wait for "Finished.", then pull the stick out, or the radio installs again at the next start.

From the stock firmware, turn the radio off and on once more before you use it. [The install notes](../install.md) have what to do if it fails.

By cable, from OpenPMR test.15 on: press "Update the radio" in the app, or run `pmr171 fw update FW-NEW.bin`. Update the app along with the radio.

## Going back

To test.15 or test.14, save a backup in the app first. These come back on their safe choice: the radio's own tuner is off, 10 m and 6 m TX is off, "TX audio from" is the mic if it was USB I/Q, the TX timer is 60 s if it was longer, and the compressor is at 0 if it was OFF. Don't put the tuner, 10 m and 6 m TX, USB I/Q or the compressor's OFF back from a backup there. In test.14 a held TUNE uses the radio's own tuner, at 9 to 12 W on 20 and 17 m. Check TX lock and your settings afterwards ([known issues](../known-issues.md), 33). <!-- TX -->

To test.13 or older, read [the steps in the test.14 notes](release-notes-test14.md#if-you-go-back-to-an-older-build) first: a TX lock you set since is gone, and a key you cleared since is back. <!-- TX -->

To the stock firmware, install your stock file from a stick. The app and `pmr171 fw update` can also do it over the cable, with V3.7.2, V3.7.6 or V3.7.7; the radio asks on its own screen first. That hasn't been tried on a radio yet. Take the version your radio came with. OpenPMR's channels, settings and keys stay on the radio unless you choose to erase them ([install notes](../install.md#going-back-to-stock)).

## Report a problem

Send a photo of the screen, what you did and what happened, the firmware name from the radio's About page, and the radio's model and hardware version.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

## Thanks

- Aram ([@aramder](https://github.com/aramder)): the [PMR-171 teardown](https://aramd.net/PMR-171-Teardown/), the bench measurements and the code reviews.
- [@IU1WXY](https://github.com/IU1WXY): tracing the stock firmware, and in this build notes on its CAT commands.

GPLv3 or later ([LICENSE](../../LICENSE)). The firmware's source is in this repository under `uhsdr/`.

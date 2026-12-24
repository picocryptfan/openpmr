# OpenPMR 1.0-beta1-test.13 (draft)

> Draft, not a release. test.13 isn't out. The lines marked "to confirm" in the source of this page are settled on the day.

Open firmware for the Guohetec PMR-171, with a companion app that controls and updates the radio over its USB-C cable (Linux today). This is a test build. The last firmware was test.11: test.12 was the Linux app alone, so these notes list what changed in the radio since test.11. [CHANGELOG.md](../../CHANGELOG.md) has the longer list, and [the manual](../manual/README.md) explains the screens and settings.

Much of this has been tested on a computer only. "Tried on a radio" below lists what has been seen on one.

It runs on the PMR-171 only. The TBR-119 and Q900 don't have their tables yet.

## Read this before you update

- Write your settings down first. If you go back to test.11 later, expect it to start from its defaults, because this build stores more settings than test.11 can read. That comes from the code, not from trying it.
- Low steps can give more power than before. On 160, 80, 40, 20 and 17 m the radio no longer goes below the lowest step its own tuner can work with: step 8 on 160 m, 9 on 80 m, 14 on 40 and 20 m, 13 on 17 m. Those gave 4.3 to 6.3 W on my meter on 16 Dec 2026. If you had step 5 set, you now transmit at the higher one. To go down to step 1 again, turn on Low power (press PA for the Power panel, or Settings › Transmit). This applies to a PMR-171 with board variant 2 on power range 0, the one I measured. If the Power panel offers steps up to 30 outside FM, yours is variant 2. Other radios still go down to step 1. <!-- TX -->
- Power range 1 now reaches full power. Before, it stopped rising at step 12. A step from 13 to 25 that you set on such a radio, or saved in a channel, gives far more at the first key-up: in FM on 40 m my outside meter read 1.8 W at step 12 and 23 W at step 25. <!-- TX -->
- FM on 10 m from 28 MHz puts out about 15 W or more at any step. A second radio gave 14.7 W at step 1 and 16.9 W at step 25, and one other reading was 21 W at step 1. Use an antenna and a supply good for that, and check the SWR in USB first, where the steps work. <!-- TX -->
- The watt limit can't be turned off any more. There is one limit for every band, 1 to 50 W, and it starts at 20 W (Settings › Transmit › Watt protection). <!-- TX -->
- The Power meter scale you set for test.11 isn't kept. The meter has a new curve, and the scale starts again at 100 %. Leave it there unless an outside meter tells you otherwise. <!-- TX -->
- Holding TUNE now transmits and works the radio's own tuner. test.11 refused it. Its relays have moved on one radio, into a 50 ohm load. It hasn't matched an antenna yet, so leave TUNE alone if you use an external tuner. <!-- TX -->
- TX lock is on if your radio has no TX lock setting saved. Hold PA to turn it off or on. <!-- TX -->

Before your first key-up, turn on Low power, set a low step, and use a band your antenna is matched on. <!-- TX -->

## What works differently

| Key or control | In test.11 | Now |
|---|---|---|
| MENU, press | nothing on the main screen | the Apps grid |
| MENU, hold | the Apps grid | a list of what every key does |
| PTT key on the front panel | nothing | transmits while you hold it, like the mic's <!-- TX --> |
| Power key, short press | nothing | shows the next meter |
| `.`, hold | sent a carrier | nothing <!-- TX --> |
| TUNE, press | turned the radio's tuner on or off | the same, and with the tuner on, auto tune is set at SWR 2.0 <!-- TX --> |
| TUNE, hold | refused | starts a tune, or recalls a saved match <!-- TX --> |

- PTT stops whatever the radio is sending by itself: FT8, FT4, JS8, Olivia, APRS, SSTV, CW or keyed text, the beacon, A-CALL. That press doesn't transmit. Let go, then press again to talk. <!-- TX -->
- In a panel, the knob moves between rows and a press opens the row to change it. Hold the knob or MENU to go back. The Power panel now also has the SWR trip, the TX timer, the PA temperature limit and the tuner's settings.
- Channel mode shows what its keys do on the bottom line, and asks before it clears or replaces a channel. A/B takes you back to the VFO from anywhere in it.
- AM and FM are always on the MODE key. The switches that hid them are gone.
- A key you hold while the radio starts does nothing until you let go and press it again.
- CW transmits with the speaker off, so you hear no sidetone. It also goes out about 0.16 s behind your hand (see below). <!-- TX -->
- A refused key-up or a protection stays on the screen in red until you press a key or transmit again.

## What's new

### Transmit

- The power meter shows forward watts from a curve measured on one PMR-171. On that radio it was within -5 to +6 % of an outside meter from 1 W up, on nine bands. On test.11, at its usual scale, the meter read about 1 W at 23 to 25 W. <!-- TX -->
- While you transmit, the main screen shows the watts and SWR as text, for example "16.2 W SWR 1.3". The CW, RTTY, PSK, FT8, FT4, JS8 and FreeDV screens show the supply voltage, the tuner sign and a red TX. <!-- TX -->
- CW now has about the same power as FM. On a second radio at step 25 it went from 9.4, 4.0 and 9.2 W on 80, 40 and 20 m to 16.7, 18.7 and 15.1 W. <!-- TX -->
- In CW, what you key while the radio switches to transmit is sent late instead of lost, with your spacing. A single dit from a straight key now goes out. <!-- TX -->
- VOX works with sound from the computer (VOX is off until you turn it on). With VOX on, any sound over the level transmits, notification sounds too. VOX first waits for 3 s of quiet, and after a restart that cut a transmission short it stays locked until you turn it off and on. <!-- TX -->
- Power goes up to step 30 in every mode but FM, on board variant 2. Steps 26 to 30 show in red. They've been measured only on 40 m and 20 m, with an FM carrier at 13.8 V, before FM was held at 25. On that radio step 30 gave 23.3 W on 40 m and 18.9 W on 20 m, against 20.0 and 18.1 W at step 25, and every harmonic stayed at least 45 dB below the carrier. On other bands, and in the modes that have these steps now, they're untested, so please stay at 25 or below. Measured by @aramder ([#214](https://github.com/picocryptfan/openpmr/pull/214)). <!-- TX -->
- You can set power in watts instead of steps, for bands where you have filled in the radio's power table. Steps stay the default. <!-- TX -->
- Each channel has a TX off setting. It is off for every channel until you set it. <!-- TX -->

### Protections

- The PA temperature limit is a setting, 40 to 70 °C, and starts at 70. As the PA gets within 20 °C of the limit the power is capped at step 20, then 15, then 10. <!-- TX -->
- Long sending is limited over any 5 minutes. After about 2.5 minutes on the air the power is capped at step 10. After about 4 minutes the next key-up is refused until the radio has rested. These figures are cautious placeholders until the PA's heat has been measured. <!-- TX -->
- The SWR trip and the watt limit now add up time over the limit across key-ups, so short key-ups into a bad load can trip too. High reflected power with no forward power also counts as a fault. <!-- TX -->
- TUNE counts the same way: after 2 s in all into a bad SWR within 10 s, it trips. Short presses don't get around it. <!-- TX -->
- If the firmware stops for 1 s while transmitting, TX turns off and the radio restarts. Before, that could take about 32 s. <!-- TX -->
- After a trip, a Bluetooth mic has to be let go before it can transmit again, as the wired one does. <!-- TX -->
- The APRS beacon and JS8's automatic replies turn themselves off when one of their own transmissions trips or is refused. <!-- TX -->
- A false "no SWR reading" trip at the start of a key-up, seen on 17 m, is fixed. <!-- TX -->
- The SWR reading on 60, 30, 17, 12 and 10 m uses that band's own calibration from your radio. Before, it used a neighbouring band's, so the reading and the SWR trip could be off. If your radio's own value for one of these bands is missing, that band doesn't transmit and the radio says why. By @IU1WXY. <!-- TX -->

### The radio's own tuner

The tuner is off until you turn it on, and hasn't been tried on a radio. <!-- TX -->

- Hold TUNE and it searches the way the stock firmware does, at a power step measured for the band. The relays move only while the radio isn't transmitting. Matches are saved. <!-- TX -->
- With the tuner on, a transmission from the mic or the key that stays over SWR 2.0 starts a tune once you let go. You can change that SWR or turn it off. Transmissions started by a program, the app, a digital mode or the beacon never start a tune. <!-- TX -->
- A tune that needs more power than your watt limit doesn't start, and says how many watts it needs. <!-- TX -->
- While a relay's position isn't known, transmitting is refused with "TX off: tuner relays unknown". The radio keeps retrying, and the refusal lifts by itself. <!-- TX -->

### Digital modes

- You can write and send JS8 messages on the radio alone. On the JS8 screen press the knob, pick who it goes to, and type on the number keys with T9. MENU has ready answers such as SNR and 73. <!-- TX -->
- JS8 receives in every time slot. Before, it could miss every second one. It also finds more of the weak stations on a full band.
- JS8 messages show fewer "?". The radio now knows 15,600 of JS8Call's words and every grid square, and accented text goes out right.
- Each mode starts on its usual sideband: voice and SSTV on LSB below 10 MHz (USB on 60 m) and on USB above, RTTY on LSB from 160 m to 10 m and on USB from 6 m up, and the other digital modes on USB. In voice, a band change puts you on the new band's side. You can pick either side in every mode. For a digital mode your pick is kept, after you turn the radio off too. <!-- TX -->
- If you pick another mode after FT8 moved the dial, the radio stays on that frequency and says so. Before, it jumped back.
- FT8, FT4 and JS8 keep receiving after midnight UTC.
- The CW decoder reads strong stations. Before, one that came up after a quiet spell could be cut out as if it were static.
- With Crypt on, the radio refuses CW, RTTY, PSK and Olivia text typed in the app, because it would go out unencrypted. <!-- TX -->
- JS8's automatic replies go only to stations with a callsign, at most once in 5 minutes each. <!-- TX -->
- A-CALL now sends in RTTY and PSK31 too. Any key, the paddle, PTT or an app's Stop ends the whole run. <!-- TX -->
- FreeDV 1600 receives properly. Before, about a fifth of the bits came out wrong at any signal strength.

### Channels, settings and receive

- Every channel comes back in the mode it was saved in.
- The channels list (hold BAND) stays whole while it is open, and saves the frequency the radio is on now.
- The stock firmware's empty channels are no longer copied in as channels when the radio imports them.
- A radio that is always switched off at its supply, as in a truck, now keeps its settings. If a save fails, the radio tries again and says "Settings are not being saved".
- Holding A/B to copy the VFO no longer freezes the radio for 3 s.

### If the firmware crashes

If the firmware crashes three times in a row soon after starting, the radio opens its own updater, with TX off, and you can write a working file over USB without opening the case. The manual's [chapter 2](../manual/02-install-update-back.md) has the steps.

### The app

Most of this needs this build's app, not test.12's.

- A new layout for windows wider than a phone: the radio's screen and front panel at the top, and pages for FT8 and FT4, JS8, the text modes, CW and pictures. One button stops whatever the radio is sending. <!-- TX -->
- Your logger, WSJT-X, JS8Call or fldigi can use the radio through the app. In its settings, tick "Let other programs on this computer use the radio", then pick Hamlib's NET rigctl (model 2) on port 4532 in the other program. It covers frequency, mode, PTT, power, SWR and the S-meter, and doesn't switch split or the VFO. [Set-up](../rigctld.md). <!-- TX -->
- "Make an update stick", in the Linux desktop app, formats a USB stick and writes the firmware file to it. It asks before it formats. It hasn't been tried with a real stick.
- Before you install OpenPMR for the first time, the web app can save a radio's stock settings and all 1000 channels to a file. It can also put the channels and region back later.
- The app lists the tuner's saved matches and can clear them.
- "Save a report for the developers" writes a small text file about the last crash, restart and transmission. It holds no callsign, position, keys or calibration, and nothing is sent.
- When you load a settings file, the app leaves out rows whose words and values disagree, and asks for a separate tick before it turns on anything that can transmit by itself. A setting that has moved since the file was saved is left for you to set by hand. <!-- TX -->
- The app reconnects by itself when you plug the radio back in, and says in words why a key-up was refused.
- Once a day at most, the app asks GitHub whether there is newer firmware. This is on by default. Turn it off in Radio › Update.

### Programs that control the radio by CAT

- A program on Bluetooth can't control the radio or transmit until you allow it on the radio: RIGHT allows, LEFT refuses. This has been tested on a computer only. <!-- TX -->
- The command that made the radio ask isn't carried out and gets no answer, so the program may show a time-out. Send it again after you allow it.
- One yes covers a Bluetooth mic, a CAT program and a packet (KISS) program. The companion app has its own question, so you may be asked twice. <!-- TX -->
- Each new connection asks again, also after you walk out of range and back. After a no, or 60 s without an answer, the radio doesn't ask for 10 s.
- If a second Bluetooth device connects or leaves, the yes ends, and so does anything being sent over Bluetooth. <!-- TX -->
- Writing to a channel past 999 gets no answer, on USB and the serial port too. Before, it overwrote channel 999.
- Data sent quickly over USB is no longer dropped. Before, a PTT off could be lost that way. <!-- TX -->
- A key-up from a program ends when the USB cable is pulled, when the program closes the port (if it drops DTR), or 120 s after the program's last command, if it was still sending commands 10 s or more into the key-up. Otherwise the TX timer ends it, so leave the timer on. <!-- TX -->
- A key-up that was refused no longer leaves the radio believing the program holds PTT. Before, your next over with the mic could stay on after you let go. <!-- TX -->
- A frequency, band or mode set from the computer stops a running scan.
- The reference level command (0x23) now moves the spectrum and waterfall. In test.11 it did nothing.
- The command that reads and writes a channel (0x40 and 0x41) now has the transmit tone first, as the stock firmware does. Update the `pmr171` tool with the firmware. A channel that an older build wrote with two different tones has them swapped: write it again.
- Command 0x26 can set the FM tone burst, and the parameter report (0x2E) carries the scope span, the tones and the tone burst.
- An FT-817 program can no longer change the mode or write settings while transmitting. <!-- TX -->
- A transmit power calibration set by a program lasts until you turn the radio off. It is never saved. <!-- TX -->

## Tried on a radio

Nothing here was run on this exact build. <!-- to confirm at release -->

On my radio, receive only:

- 23 Dec 2026, an image with all of this build's changes: it installed and kept its settings over a restart. In 5 minutes each, FT8 decoded 421 messages on 20 m and 287 on 40 m. JS8 decoded 6 messages on 40 m in 5 minutes. Control over USB passed every check, by CAT, the app's link and Hamlib: frequency, mode, VFO and split, power step, levels, RIT and XIT, bad frames, and 10 minutes of meter readings with no gap over 0.6 s.
- 23 Dec 2026, an image from the day before: after deliberate crashes it opened its updater by itself and took new firmware over USB.
- 22 Dec 2026, builds before that: channels came back in their saved modes. FT8 decoded 107 messages on 40 m in just over 2 minutes. JS8 decoded 10 messages in 10 minutes and listed 36 of 39 slots.

On my radio, transmitting on 23 Dec 2026, in FM at step 1 with Low power on: <!-- TX -->

- About 30 key-ups of 3 s on 160, 80, 40, 20 and 17 m, from the app's link, CAT and Hamlib. Each one started and ended when told to. <!-- TX -->
- With TX lock on, a key-up from each of the three was refused. <!-- TX -->
- With the link or the port closed in the middle of a key-up, TX ended 0.1 s later. When the app's PTT message stopped coming, it ended after 1 s. <!-- TX -->
- The TX timer, set to 40 s, ended a key-up after 40.1 s. <!-- TX -->
- The radio showed about 10 mW, too little for an SWR reading. So this says nothing about power or how the signal sounds. <!-- TX -->

On my radio, transmitting on 24 Dec 2026, an image with all of this build's changes but the last fixes: <!-- TX -->

- 14 key-ups of 3 s in FM at step 1 on 160, 80, 40, 30, 20, 17, 15 and 12 m, from the app's link, CAT and Hamlib. Each one started and ended when told to, and with TX lock on all three were refused. <!-- TX -->
- A short CW text at step 1 on 40 and 10 m took 3.63 s to send, as worked out. <!-- TX -->
- FM at step 8 on 160 m for 3 s, about 5 W going by the 16 Dec table below: SWR 2.33, no trip. <!-- TX -->
- At step 11 on 40, 20 and 17 m my antenna wasn't matched: the radio read an SWR over 3, and my test script ended each key-up within 0.22 s, before the radio's own SWR trip acted. <!-- TX -->

On my radio, transmitting in FM on 16 Dec 2026: the power at each step on 160, 80, 40, 20 and 17 m, against an outside meter ([the table](../reports/power-steps-16dec.md)). The SWR trip stopped a tune on 12 m. <!-- TX -->

On a second radio with a 50 ohm load, on earlier builds up to 20 Dec 2026 ([#15](https://github.com/picocryptfan/openpmr/issues/15), [#130](https://github.com/picocryptfan/openpmr/pull/130), [#199](https://github.com/picocryptfan/openpmr/pull/199)): <!-- TX -->

- Step 25 gave 11.5 to 19.1 W with a USB tone on nine bands at 12.0 V, and 14.6 to 25.0 W at 14.8 V. Steps 1 to 5 gave under 0.4 W. <!-- TX -->
- The second harmonic at step 25 was 43.9 to 50.6 dB below the carrier on the bands measured. <!-- TX -->
- The watt limit, set at 21 W, tripped after about 1.3 s on 40 and 12 m at 13.8 V. <!-- TX -->
- With the supply cut during a 13 W transmission, the radio came back in receive with its settings unchanged. <!-- TX -->
- On 23 Dec 2026, on `master` as it was after batch 8 with the new SWR calibration (#406), measured by @aramder: in FM at step 15 and 12.0 V, 8.4 W on 20 m and 8.3 W on 17 m, with the radio showing SWR 1.48. On 10 m it showed 1.39. <!-- TX -->
- The same evening, CW on 30 m at step 25 and 14.8 V: 22.8 W, where it gave 11.5 to 12.9 W before. The second harmonic was 43.8 dB below the carrier (measured by @aramder). <!-- TX -->
- The same evening, holding TUNE ran the long search on 40 and 20 m: 6 to 11 short key-ups in 4 to 5 s, the tuner's relays moving between them, with no trip. One more try on 20 m was stopped by the tester, whose limit saw 10 W forward. <!-- TX -->

## Never tried on a radio

- The radio's own tuner matching an antenna, and auto tune. <!-- TX -->
- The front panel's PTT key, PTT stopping a send, and the late CW keying. <!-- TX -->
- VOX, power in watts, steps 26 to 30 in the modes that have them now, the limits on heat and long sending, and TX off for a channel. <!-- TX -->
- Sending JS8, from the radio or the app. <!-- TX -->
- A-CALL in RTTY and PSK31, and the question for a program on Bluetooth. <!-- TX -->
- Voice in SSB, listened to on another receiver. <!-- TX -->
- The app's new layout, its server for other programs, and putting stock channels back.

## Known not to work

- After crashes or a long stay in the updater, my radio's receiver went deaf twice: low noise on every band and no stations. Restarting didn't help. The second time, turning the radio off and on with the POWER button brought it back. The cause isn't known. This build holds the receive chip's control lines still and resets its clock chip at every start, which may or may not cure it.
- Transmitting on 2 m and 70 cm is refused. <!-- TX -->
- FM on 10 m from 28 MHz ignores the power step (see the top). <!-- TX -->
- Steps 1 to 6 gave no power on 40, 20 and 17 m, and power hardly rises above step 20. <!-- TX -->
- The radio's SWR reads high into a good load: 1.3 to 2.6 into 50 ohm on a second radio ([#150](https://github.com/picocryptfan/openpmr/issues/150)). On test.11 it showed nothing where an outside meter read 1.9. Trust an outside meter. <!-- TX -->
- The watts come from one radio's curve, so yours may differ. On 17 m at step 21 an outside meter showed a 33 W spike that the radio's meter missed. <!-- TX -->
- At full power on 13.8 V or more, the 20 W limit can trip in normal use. Lower the step or raise the limit. <!-- TX -->
- On 10 m the radio can also send a weaker signal at half your frequency, on 14.25 MHz when you're on 28.5. At 12.0 V it was 28 dB below the carrier in CW at 5.6 W and 36 dB below in FM with the wide deviation (5 kHz) at 6.1 W, and in that FM it was still there at 0.8 W. In USB with a steady tone it was 52 dB below at 6.3 W. From about 10 W up it was gone: CW and USB from step 15, FM from step 18. Voice in SSB hasn't been measured. FM on 40 and 20 m and CW on 15 m were clean. Measured by @aramder. <!-- TX -->
- SSB is distorted at low power steps. <!-- TX -->
- JS8Call drops a message this build sends with JS8's MSG command, because the check letters at the message's end are missing. That comes from JS8Call's own code, not from trying it on the air. It is fixed for the next build. <!-- TX -->
- The KEYER app records and plays received audio, but can't send yet. <!-- TX -->
- "Go back to the stock firmware" in the app refuses every file for now. Use the USB stick, below.
- The app's SWR sweep page can show only a made-up sweep or one saved as a CSV file. The radio can't send it a sweep yet.
- On a USB keyboard plugged into the radio, F1 transmits and F2 stops it. <!-- TX -->
- If you press the mic's PTT just as FT8 or another send ends, the radio may transmit instead of only stopping. Letting go ends it. <!-- TX -->
- PSK31, APRS and NAVTEX haven't decoded a real signal yet. Noise reduction hasn't been listened to, the S-meter hasn't been checked against a known signal, and some frequencies have birdies.
- A turn of the knob from the app failed once, and the app can lose control while it sends a key press.
- After a first install over the stock firmware, the radio can say "TX off: no calibration loaded" and forget its settings. Turn it off and on again.

[Known issues](../known-issues.md) has more, and [the manual's last chapter](../manual/10-what-it-doesnt-do-yet.md) lists what the firmware and the app don't do yet.

## What to test

Start in receive. These need no transmitting:

1. Your settings and channels after the update: is anything missing, or in the wrong mode?
2. The keys in the table above, the panels, and channel mode.
3. JS8 on 7.078 MHz and FT8 on 7.074 MHz.
4. The app's new layout, and your logger or WSJT-X through it. Tell me what doesn't fit or doesn't respond.

If you have an outside wattmeter, and an antenna matched on the band: <!-- TX -->

5. Turn on Low power and turn TX lock off. In FM, key for 3 s at steps 5, 10, 15, 20 and 25, and note the outside watts and the radio's each time. Stop at what your antenna, meter and supply are rated for. <!-- TX -->
6. Do the same in CW at step 25. <!-- TX -->
7. The front panel's PTT key: it should transmit while held and stop when you let go. <!-- TX -->
8. Start an FT8 CQ, then press PTT: it should stop, and not transmit until you press again. <!-- TX -->

Send the band, mode, step, both meters' watts and SWR, and your supply voltage. If the radio refuses or trips, send the text it showed.

## Install or update

You need the stock `FW-NEW.bin` for the version your radio came with before you start: it is your way back. It belongs to Guohetec, so it isn't here. The radio needs 11.0 V or more, on its battery or a supply.

Check the download first: `sha256sum -c SHA256SUMS` in its folder. <!-- to confirm at release: the SHA256SUMS lines -->

By USB stick, from the stock firmware (V3.6.0 or later) or any OpenPMR build:

1. Copy `FW-NEW.bin` to the top folder of a FAT32 stick of 8 GB or less. The stick that came with the radio works.
2. Turn the radio off, put the stick in the USB-A port, and turn the radio on.
3. Wait for "Finished.", then pull the stick out. The radio restarts. Don't leave the stick in, or the radio installs again at the next start.

From the stock firmware, turn the radio off and on once more before you use it. [docs/install.md](../install.md) has the error codes and what to do if it fails.

By cable, only if the radio already runs OpenPMR: press "Update the radio" in the app, or run `pmr171 fw update FW-NEW.bin`. The step from test.11 to this build hasn't been tried that way.

## Going back to the stock firmware

Put your stock `FW-NEW.bin` on the stick and install it the same way. OpenPMR never writes where the stock firmware keeps its channels and settings, or the chip that holds the calibration, and never touches the updater the stick uses. So the radio comes back as you left it. I did this on my radio on 7 Dec 2026, from an earlier build, and it matched the original backup byte for byte. If the radio won't start even with a stick, the [README](../../README.md#recovery-and-development-swd) has the way in through the debug port.

## Report a problem

Send a photo of the screen, what you did and what happened, the firmware name from the radio's About page, and the radio's model and hardware version.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

## Thanks

- Aram ([@aramder](https://github.com/aramder)): the [PMR-171 teardown](https://aramd.net/PMR-171-Teardown/), the bench measurements on a second radio, the code reviews, and in this build the watts and SWR shown while transmitting, FT8 and JS8 after midnight and the channel tone order.
- [@IU1WXY](https://github.com/IU1WXY): tracing the stock firmware, and in this build the CAT reference level, the FM tone burst, the parameter report and the SWR calibration on five bands.

GPLv3 or later ([LICENSE](../../LICENSE)). The firmware's source is in this repository under `uhsdr/`.

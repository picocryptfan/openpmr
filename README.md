# OpenPMR

Open-source firmware for the Guohetec PMR-171 HF/VHF/UHF transceiver, with a companion app that controls and updates the radio over its USB-C cable (Linux today). It is built on [UHSDR](https://github.com/df8oe/UHSDR). The Q900 and TBR-119 share the hardware family, and the firmware keeps its model-specific parts in tables keyed by model, so they can follow. Neither has been tried.

## Why I'm building it

I love this radio. It has a great deal of potential, and I'm disappointed in the direction the maker is taking it.

- The stock firmware is built on UHSDR, an open-source firmware, but its source has never been published. It has been poorly fixed and maintained.
- Some stock features have never worked and don't look like they will.
- Remote control of the stock radio is moving to the maker's server, behind a login. In OpenPMR, control stays between you and your radio.

The maker may not like this project. I think that in the end it will help them too, and I'd be glad to see that.

What I want to give the community, which has been patient with this platform for years:

- Fast, frequent support and updates, free.
- A companion app that makes the radio much simpler and more capable to use. I'm building it for the field: from a truck, on your back, controlled from a phone or tablet. The Linux app comes first.
- TX that isn't locked to a region, with the protections always on. Custom regions are coming.

OpenPMR will be buggy at first too. It relies on you: tell me what doesn't work and what you'd like to see, and I'll fix and release promptly.

## Status

These are early test builds. The latest firmware test build is 1.0-beta1-test.16 (see [CHANGELOG.md](CHANGELOG.md)), a testing pre-release. The firmware, the Linux app (`.deb` and AppImage), the tester zip and the source are on the [Releases](https://github.com/picocryptfan/openpmr/releases) page. It has run on two radios: mine for almost every test, and a second tester's, Aram's, mostly on a bench. The radio's power meter now shows forward watts from a curve measured on one PMR-171, so yours may differ, and its SWR reads high into a good load (see the known bugs). TX lock is on when your radio has no setting saved (Settings › Transmit › TX lock). <!-- TX -->

What test.16 changes, what to read before you update and what was tried on a radio are in its [release notes](docs/public/release-notes-test16.md). The older notes for [test.15](docs/public/release-notes-test15.md), [test.14](docs/public/release-notes-test14.md), [test.13](docs/public/release-notes-test13.md), [test.11](docs/public/release-notes-test11.md) and [test.10](docs/public/release-notes-test10.md) are kept. The manual, covering what the firmware and the apps do, don't do, and will do, is in [docs/manual/](docs/manual/README.md), with [known issues](docs/known-issues.md) and [the tester guide](docs/tester-guide.md) beside it.

## New in test.16

Since test.15. Most of it is tested on a computer only; the [release notes](docs/public/release-notes-test16.md) say what was tried on a radio and what to read before you update.

- You set transmit power in watts on the bands that have a power table. A new radio starts at 5 W. <!-- TX -->
- The radio's own FT8, FT4, JS8, SSTV, Olivia, WSPR and Feld Hell sends work whatever "TX audio from" is set to, and plain DIGI sends the computer's sound. <!-- TX -->
- The radio can send WSPR beacons by itself, and it sends Feld Hell. <!-- TX -->
- 62 built-in channel lists by region: CB, walkie-talkies, marine, weather, aviation and ham radio.
- Going back to test.15 or test.14 keeps your settings and channels, with a few transmit settings on their safe choice. <!-- TX -->
- Narrow FM on 10 m follows the power you set ([#318](https://github.com/picocryptfan/openpmr/pull/318)). <!-- TX -->

## New in test.15

Since test.14. Most of it is tested on a computer only; the [release notes](docs/public/release-notes-test15.md) say what was tried on a radio and what to read before you update.

- AM transmits at the power step you set. FM voice stays inside the deviation you set, and packets and APRS go out at the right width. <!-- TX -->
- The radio's own FT8, FT4, JS8, SSTV, Olivia and packet sends go out at full strength: in test.13 and test.14 they were far too weak. <!-- TX -->
- Hold TUNE can send about 7 W for an outside automatic tuner, and the radio's own tuner tunes at about 5 W or less. <!-- TX -->
- The Regional band plans are up to date, a USB keyboard has the stock's keys, and PSK31, CW, RTTY, NAVTEX, WSPR and APRS hear weaker stations. <!-- TX -->

## New in test.14

Since test.13. Most of it is tested on a computer only; the [release notes](docs/public/release-notes-test14.md) say what was tried on a radio and what to read before you update.

- Settings, key slots and channels in one new store on the chip, in two copies that take turns. The first start moves them in; going back to an older build starts from the old ones.
- The app controls more of the radio: the front panel's keys, Tune and Stop, VFOs, split, RIT, XIT, scan, preamp and the radio's receive audio. Its Stop now ends most of what it didn't start too. <!-- TX -->
- FT8, FT4, JS8 and APRS hear weaker stations. FT8 and FT4 lists come in two parts, and JS8 keeps close stations apart and follows up to 30 messages.

## New in test.13

Since test.11, the last firmware before it. Most of this is tested on a computer only; the [release notes](docs/public/release-notes-test13.md) say what was tried on a radio and what to read before you update.

- Transmit and protections: one watt limit on every band, always on; an SWR trip that counts time over its threshold; a PA temperature limit setting (40 to 70 C); forward watts from a curve measured on one radio, within -5 to +6 % of an outside meter from 1 W up on nine bands, not yet checked on a second radio; the output power and SWR as text on the main screen while you transmit; CW sent at the translate frequency, so its power no longer follows the pitch. <!-- TX -->
- Tuner: the stock firmware's short search as the default, and a tune at a power step measured for each band. The radio's own tuner is off by default. Its relays have moved on one radio, into a load (@aramder); it hasn't matched an antenna yet. <!-- TX -->
- Modes and screen: the sideband you pick for each digital mode kept over a power-off, the KEYER app (it can't send until clips can be recorded), and the Reference level setting moving the scope.
- More transmit: power in watts from the per-unit table (#66), steps 1 to 30 (#214), a limit on long sending and derating as the PA heats (#299), a stall guard that turns TX off and resets the radio (#238), tuner relay retries (#255), a TX off setting for each channel (#251). <!-- TX -->
- Channels and tuner: the recalled channel's mode (#98, #108), no channel settings applied while keyed (#260, #277), the channel programmer showing the step in effect (#319), auto tune at SWR 2 only from real readings (#135, #168, #233). <!-- TX -->
- The apps: a Hamlib rigctld server for WSJT-X, JS8Call and fldigi (#220, #250), a new layout for wide windows (#273 to #276, #278 to #280, #282, #285, #292) and a notice when new firmware is out (#286).
- Receive: JS8 decoding every slot and the PSK31 meter (#302, #305).
- Also on transmit: the drive following the step on board variants A 0 and 1 (#313), and the recommended sideband for each band and mode by default, shown on the digital modes' screens (#239). <!-- TX -->

## What works on the radio

Only what I have seen work on the radio:

- The screen, the spectrum and the waterfall. On 1 Dec 2026 the receive audio was clean. The S-meter read S6 on 40 m at night in the 2 Dec build.
- The Settings app (hold the knob or MENU for the Apps grid), with its help text for each setting. Some screens still have drawing faults (see below).
- The desktop app on Linux: connecting over USB-C, the radio's "allow control?" question, and control.
- Updating over the cable from the app (it backs up, writes, checks and restarts the radio, about 30 s after the radio's 5 s notice) and from the command line (`pmr171 fw update`), on 6 and 7 Dec 2026.
- Installing by USB stick, and going back to stock V3.7.2 by stick (checked byte for byte against the radio's original backup), on 7 Dec 2026.
- Seen on the merged test.10 build on 10 Dec 2026, receive only: every radio mode set and read back by CAT and by the link (14.200 and 3.503 MHz, 0 failures); the power step set from the link and read back; Handset volume 64, Frequency font gone; USB control back by itself with no question 4.8 s after a reset. The RTTY and FT8 decoders chosen from a client ran on an earlier build the same day.
- Seen before test.11, receive only: R/X's and SPLIT's short presses and their panels (radio-check-2); channel mode by CAT 0x42, all 1000 channels read at once and the stock firmware's channels imported (radio-check-5); the band list recalling a band's memory and a frequency jump keeping the mode (radio-check-10); the dial kept through a restart (radio-check-13); the linked view off by default (radio-check-14).
- On 16 Dec 2026, on an earlier build, FM into my antenna through the tuner: the power at every step on 160, 80, 40, 20 and 17 m, outside meter against the radio's reading ([docs/reports/power-steps-16dec.md](docs/reports/power-steps-16dec.md)). 10 m, 12 m, 60 m, 30 m and 15 m weren't measured. <!-- TX -->
- On 25 Dec 2026, on earlier builds of test.16's code, on an antenna through an outside tuner: the 7 W tuning carrier and FT8 stopped after 2.5 s on 40 and 20 m, and receive with no missed audio ([test.16 notes](docs/public/release-notes-test16.md#tried-on-a-radio)). <!-- TX -->
- On 25 Dec 2026, on earlier builds of test.15's code: AM, an FT8 send and a packet, on a second tester's bench ([test.15 notes](docs/public/release-notes-test15.md#tried-on-a-radio)). <!-- TX -->
- On 24 Dec 2026, on images of test.14's code, receive only: the move to the new settings store kept 209 settings and 35 channels, over the update and two restarts ([test.14 notes](docs/public/release-notes-test14.md#tried-on-a-radio)).
- On 23 and 24 Dec 2026, on images with test.13's changes: FT8 and JS8 decodes, control over USB by CAT, the app's link and Hamlib, and short low-power FM key-ups. The [release notes](docs/public/release-notes-test13.md#tried-on-a-radio) have each run. <!-- TX -->
- On 15 Dec 2026, on an earlier build of the same day: receive on 80 m and 20 m, one supply readout, the 3.2 kHz LSB filter, VFO B right, the scope and waterfall drawn, audio normal. FM on 40 m at step 25 gave 23 to 25 W on the tuner's meter, CW about 10 W. <!-- TX -->
- RF on 40 m in test.9, on 9 Dec 2026, at a low step and at full power, by the radio's own meter only.

## What doesn't work yet

- The radio's power and SWR readings: the watts shown come from a curve measured on one PMR-171 and aren't yet checked on a second, power flattens above step 20 and steps 1 to 6 give no power on some bands, and SWR reads high into a good load (see the known bugs). <!-- TX -->
- AM is measured on 20 and 80 m only, on a bench, and is weak on 6 m and on other board variants than 2. Steps 1 to 5 give very little on most bands. <!-- TX -->
- Transmitting while hopping is refused, and so are VHF and UHF TX. SSB with voice hasn't been measured at full power. <!-- TX -->
- The USB audio panel (hold RF): built, not tested with a PC.
- Power steps 1 to 6 give little or no power on 40, 20 and 17 m, and narrow FM on 10 m from 28 MHz can put out 14.7 to 21 W at step 1 in two readings (up to test.15; in test.15 with your voice from the microphone only. test.16 follows the power you set) (see [known issues](docs/known-issues.md), 2 and 4). <!-- TX -->
- The radio's own tuner hasn't matched an antenna on a radio yet. Its relays have moved on one, into a load.
- PSK31, APRS and NAVTEX chosen from a client showed no decode.

## Built, not yet checked on the radio

Written and tested on a computer, never tried on the radio. [docs/coverage.md](docs/coverage.md) lists every row and its state.

- New in test.16, tested on a computer only: the radio's own digital sends with "TX audio from" on mic, WSPR beacons, Feld Hell sends, plain DIGI, the built-in channel lists, narrow FM on 10 m, and going back to an older version or to the stock over the cable. <!-- TX -->
- New in test.15, tested on a computer: Hold TUNE for an outside tuner, the tune steps by power range, the USB keyboard's keys, and the stronger PSK31, CW, RTTY, NAVTEX, WSPR and APRS receive. <!-- TX -->
- New in test.14, built and tested on a computer: the app's front panel keys, Tune, VFOs, scan, preamp and receive audio, the wider Stop, the store's warning screens and Reset store, the new FT8, FT4, JS8 and APRS decoders, and CAT 0x61 to 0x63. <!-- TX -->
- New in test.13, built and tested on a computer (what has been seen on a radio is in the [release notes](docs/public/release-notes-test13.md)): one watt protection on every band, always on, 1 to 50 W, default 20 W; the PA temp limit setting (40 to 70 C); an SWR trip that counts weighted time over its threshold; every protection trip ending A-CALL and being pushed to the app; power range 1 running to step 25; the stock's short tuner search as the default (the tuner's relays have moved on one radio, into a load), and a tune that runs out of time keeps its best set; sideband free in every mode and kept over a power-off, RTTY and PSK on either sideband, plain DIGI and FreeDV with a side of their own, and more decoders on LSB; the watts shown from a curve measured on one PMR-171; output power and SWR as text on the main screen while transmitting; the KEYER app; CW power that no longer follows the pitch; the web app's stock-radio backup and SWR sweep view; the CAT channel tone order (TX tone first, as the stock has it). <!-- TX -->
- New in test.11, built and tested on a computer, not yet seen on the radio: the Power meter scale setting (Settings › Transmit); FM on 17 m to 10 m below 28 MHz no longer refused, FM on 10 m from 28 MHz with its sub-tone and its power from your radio's calibration, and DIGI under SSB's rules; the PA key's six-row panel and PA hold for TX lock; volume 0 mutes and AF hold brings it back; the tuning step starting at 100 Hz and a 50 Hz step; the BW key stepping through every width; FT8 and FT4 free text, directed CQs and compound calls; FT8, FT4, JS8, WSPR and Olivia on LSB as well as USB (USB was still the default then); OpenPMR's own CW, RTTY and PSK decoders; the receive filters following every way the dial moves; each mode's last frequency; Clock seconds and Daylight time; 1000 channels each with a power step, level and DCS; the app's control strip. CW now transmits (tried on 15 Dec, see What works). <!-- TX -->
- New in test.10, built and tested on a computer, not yet seen on the radio: on an HF key-up by the mic's PTT or the paddle the radio no longer raises PA9, as the newer stock firmware doesn't (a possible fix; whether it was one is not known); the PA key's panel sets the real power step (1 to 25; Range and Drive rows removed); Handset volume works (default 64, was 73); CW practice (receive only; key-ups are refused while it is on); the dBm display; Apps shown orders the Apps screen by use; PTT on RTS (off by default, through the same TX rules and protections); and a refused key-up keeps its first reason. <!-- TX -->
- New in test.10, seen on the radio (see What works): USB control with no question on the radio ("USB control", Allow by default, on USB only; Bluetooth and other links still ask; "Ask on the radio" brings the question back), every decoder chosen from a client by a Mode settings row, and the mode fixes by CAT and the link (AM, NFM, the USB/LSB side, DIGI-L).
- New in test.9: three apps. A-CALL sends a stored text in CW, RTTY or PSK31 from 8 slots, typed on the keypad. RADIO is the broadcast FM receiver (knob steps 100 kHz, seek, volume, 10 presets, no RDS). MUSIC plays Bluetooth music and ends when you key up. A-CALL's sending is TX. <!-- TX -->
- New in test.9: ABOUT's knob picks a line and a long one scrolls; Settings gains GPS, APRS beacon, KISS TNC, and Crypt and hopping, and UHSDR's old menu is out of the PMR-171 build; the PA temperature has a start-up row (ok, or failed in red); the battery voltage is coloured by level; JS8 CQ and HB lines are built as JS8Call's heartbeat frames; black boxes over the scope under a link panel are fixed.
- New in test.9: the GPS app's compass. The radio probes the three sensor modules the stock firmware knows and shows heading, pitch and roll; without a module it shows the GPS course when moving. I don't know yet whether my radio has the module.
- Decoders and modes: FT8, FT4, JS8, RTTY, PSK31, the CW decoder and keyer, Hellschreiber, NAVTEX, DSC, SSTV, WeFax. New in test.8: picking a mode turns its decoder on and tunes to its usual frequency (FT8 7.074 MHz, JS8 7.078 MHz, 70 cm FT8 432.174 MHz, and so on, by ITU region); the modes list gains FT4, Olivia, NAVTEX, DSC, Hellschreiber, APRS, SSTV and WeFax. JS8 free text now keeps its first word, as JS8Call does.
- Packet: a KISS TNC and APRS at 1200 baud. New in test.8: the APRS tile, receive only, a list of stations heard with distance and direction once the GPS has a fix. Mic-E, objects, items and weather positions aren't decoded yet.
- New apps and screens in test.8: the HFSS tile (frequency hopping: on or off, hop set, rate, key slot, sync; memories as a hop set and TX hops are still refused), the TEXT tile (opens the last text mode, CW, RTTY or PSK31), and FT8's BAND list (a pick tunes to the band's FT8 frequency, 70 cm excepted).
- The scope and waterfall are now drawn by OpenPMR's own code, not UHSDR's, and the edge labels and zoom come from the same model. On the computer's simulator the pictures match the old ones pixel for pixel; I haven't seen it on the radio, or measured the frame time.
- Settings: the Links and Radio groups (USB to the PC, RS-232 CAT, PTT by USB RTS, fan, tuner, low voltage cutoff) are in the Settings app, and since test.9 so are GPS, APRS beacon, KISS TNC, and Crypt and hopping.
- The model question at start-up: on a radio that isn't a PMR-171 the radio asks, and TX stays off unless you answer that you take the risk. My radio is a PMR-171, so I haven't seen it on any other model.
- Station aids: scanning, ATU control and the SWR sweep, GPS time and grid squares, satellite pass tracking with Doppler, logging and ADIF.
- Built-in channel lists by region (from test.16: CB, walkie-talkies, marine, weather, aviation and ham channels), channel backup and restore.
- Most of what transmits, including most of the protections' trips. The [release notes](docs/public/release-notes-test13.md#tried-on-a-radio) list the key-ups and trips that have been seen on a radio; 2 m and 70 cm are refused with a reason. <!-- TX -->
- The radio's own tuner: short TUNE switches it on and off, with the T icon (off grey, on white, matched green, a failed tune grey), and the start-up now runs the stock's tuner relay sequence. Holding TUNE starts a tune. The relays have moved on one radio, into a load; it hasn't matched an antenna yet. <!-- TX -->
- The FT8 screen's CQ (MENU calls, at most 5 calls, any key stops it). <!-- TX -->
- The S-meter on your radio's own calibration, which should fix the 15 to 20 dB it read high in test.6. I haven't checked it against a known signal. The red 0 to 25 W power bar while you transmit is also untested.
- The new ABOUT app (version, build, board, serial number, calibration source, licence) and GPS app (grid square, position, speed, heading, height, satellites, sunrise and sunset, compass). I don't know yet whether my radio has a GPS module fitted: without one the GPS app says "No GPS data".
- The battery voltage and seconds by the clock, the power key's short press, MENU and the knob press as separate keys, and noise reduction from the DSP panel and the NR key. These are built and tested on a computer, not yet seen on the radio.
- The SWR trip's lowest setting is 2, with no off. <!-- TX -->
- New in test.9, power as steps 1 to 25 as the stock firmware sets it, in place of UHSDR's five watt levels. A new setting starts at step 5 (from test.16 you set watts on bands with a power table, and a new radio starts at 5 W). Steps are not watts. From test.13 some boards go up to step 30 outside FM. <!-- TX -->
- The watt limit, the safeguard for those steps: from test.13 it is always on, with one limit for every band, 1 to 50 W, default 20 W (VHF and UHF stop at 6 W at most). Forward power over it for 25 readings in a row stops transmit, as the SWR trip does. <!-- TX -->
- New in test.9, a refused key-up says why (every TX rule and protection has its own text and a TX mark on the main screen); the wired mic PTT is read; the TX path switches by band as the stock does, and a key-up is refused while a band's values aren't known. HF drive values are filled in, VHF and UHF still refuse. <!-- TX -->
- The calibration read on radios whose calibration chip has no type byte, as mine. With no calibration, or a value out of range, the radio refuses to transmit and says "No calibration found: TX off".
- New in test.9, channels store a power step from 1 to 25 (older channels read as a step), the start-up checks come from our own table for each model, the mode set by CAT takes effect for USB, LSB and NFM and is ignored while keyed, and the TX IF comes from the radio's own calibration store. DMR is groundwork only, tested on a computer.

## In the works

The Settings app is still moving UHSDR's menu into it, and custom TX regions are to be built. After that, in rough order: Bluetooth and phone control, the LAN, more data modes (FreeDV, Olivia, FreeDATA), and an Android app. The aim is a radio you can run fully from a phone or laptop with no other software. [docs/coverage.md](docs/coverage.md) is that list, 77 rows, with what is planned and what is not (Winlink and VARA aren't planned, for example).

## What comes first

1. Checking the radio's power meter against an outside meter on more than one radio, and getting an SWR reading that matches an outside meter's. VHF and UHF TX come after. <!-- TX -->
2. Checking the repairs since test.6 on the radio: the S-meter against a known signal, the Apps grid, the DSP, the scope drawing.
3. A build testers can use with TX on.

## The hardware

I own one radio, and most OpenPMR tests so far are on it. A second PMR-171, with a board also marked "V4.2" and on stock V3.7.2, is in the project's tests, on a bench with a current-limited supply and a dummy load, and later an attenuator and a spectrum analyzer; it has run OpenPMR test.11 and master as well as the stock firmware. Mine:

- Guohetec PMR-171, main board marked "PMR-171 V4.2 GUOHE".
- The stock firmware's About screen calls it hardware V4.0. The stock firmware doesn't report the board's version correctly, so the number on screen may not match your board. If you've had your radio open, tell me the board's marking as well as what the About screen says.
- Stock firmware V3.7.2 when I got it.
- Processor: STM32H743IIT6 (Cortex-M7, 2 MB flash).

OpenPMR never touches the bootloader, the stock's own small program at the start of the flash that installs `FW-NEW.bin` from a USB stick. So the stick route back to stock stays the same on every radio. In theory any PMR-171, whatever its board version, should take OpenPMR and go back to stock without trouble, and so should Guohetec's other radios on this platform, the Q900 and TBR-119. That's theory until it's tested. OpenPMR's filter and power tables are only filled in for the PMR-171 so far, so on a Q900 or TBR-119 test receive only and keep TX Lock on.

Hardware compatibility tests on other radios are needed to be sure, and they help me develop for those radios properly. Two PMR-171s are in the tests so far, both boards marked V4.2, and I own one of them. Hardware donations or loans are welcome.

[docs/hardware-reference.md](docs/hardware-reference.md) has the board, the chips and the pins.

## Installing

Trying OpenPMR shouldn't cost you an evening of setting your radio up again. OpenPMR never writes the part of the radio's memory where the stock firmware keeps your channels and settings, or the chip that holds your radio's calibration. If you don't like it, put your stock firmware back by USB stick and the radio comes back as you left it, settings and all. I did this both ways on my own radio on 7 Dec 2026.

So before you start, keep a copy of the stock `FW-NEW.bin` for the version your radio runs now: that file is your way back. It belongs to Guohetec and isn't in these repositories. The web app can back up a stock radio's settings and channels over USB-C before you start, but it can't install over the stock firmware, so the first install is by USB stick. Once you're on OpenPMR, the app backs up the radio before every update.

Download the files from the [Releases](https://github.com/picocryptfan/openpmr/releases) page and read [docs/tester-guide.md](docs/tester-guide.md) first. Install over stock V3.6.0 or later. Power the radio from its battery or a 12 V supply; an update needs 11.0 V or more.

1. From the app, over the USB-C cable, once the radio runs OpenPMR (Linux for now): "Update the radio" backs the radio up, writes the new firmware, checks it and restarts the radio.
2. From the command line: `pmr171 fw update FW-NEW.bin` backs up first, then writes and checks. It carries on where it stopped if the cable comes out.
3. By USB stick, through the stock bootloader, as with stock updates. It's in the tester guide, and worked both ways on my radio on 7 Dec 2026.

The update never touches the bootloader, so the stick stays a way back to the stock firmware.

test.16 is bigger than the versions before it. From test.14 or older, put test.15 on first, or use a USB stick ([install notes](docs/install.md)).

### Recovery and development: SWD

I flash test builds and read the radio's state over SWD with an ST-Link V2, the common USB-stick kind (mine reports firmware V2J37S7), and openocd. It goes on the board's 5-pin header `P6` beside the MCU: pin 3 `SWDIO`, pin 4 `SWCLK`, pin 5 `GND`, and the board's `3V3` (pin 1 or 2) only as a sense line. Never power the radio from the probe; it runs on its own supply. Back up the whole flash before you write anything: it holds your radio's own data, and nobody else's backup can replace it. [docs/device-runs.md](docs/device-runs.md) has the steps and the guards, and `tools/swd/run.py` runs them.

[development/](development/README.md) has the list of hidden settings and a read-only hardware dump tool for other radios.

## Known bugs

The full list for test.16 is [docs/known-issues.md](docs/known-issues.md): 45 items, each with what to do and, where there is one, the pull request that fixes it. The list below is older and was checked against test.13; where the two disagree, known-issues.md is the newer.

- AM from test.15: weak on 6 m and on other board variants than 2, and not heard on a receiver. Steps 1 to 5 give very little on most bands. <!-- TX -->
- Going back from test.15 to test.14 starts every setting at its default. From test.16, going back to either keeps your settings, with a few transmit settings on their safe choice ([known issues](docs/known-issues.md), 33). Your channels stay. Make a backup in the app first. <!-- TX -->
- Going back to test.13 or older starts from your settings and key slots as they were before test.14 or later first moved them, so a TX lock set since is gone ([known issues](docs/known-issues.md), 33). <!-- TX -->

- Power per step (16 Dec 2026, FM, outside meter): steps 1 to 6 gave no power on 40, 20 and 17 m, power flattens above step 20, and 17 m step 21 read 33 W falling to 20 W. test.13 to test.15 raise the lowest step on some radios; test.16 doesn't (known issues, 2). <!-- TX -->
- The watts the radio shows come from a curve measured on one PMR-171, so yours may differ. In test.11 they read far low (23 to 25 W as about 1 W on 40 m, 15 Dec 2026). A Power meter scale set in test.11 isn't kept: it starts again at 100 %. <!-- TX -->
- The radio's SWR reads high into a good load: 1.3 to 2.6 into 50 ohm on a second radio ([#150](https://github.com/picocryptfan/openpmr/issues/150)). On test.11 it showed nothing where the tuner's meter read 1.9. Trust an outside meter. <!-- TX -->
- Up to test.15, narrow FM on 10 m from 28 MHz puts out about 15 W or more at any step (issue #15; in test.15 only your voice from the microphone). test.16 follows the power you set there ([#318](https://github.com/picocryptfan/openpmr/pull/318)), tested on a computer only. On 10 m and 6 m the radio can also send weaker signals away from your frequency, so this build refuses TX there until you turn on Settings › Transmit › 10 m and 6 m TX, for a dummy load or tests. Known issues, 4, has the figures. <!-- TX -->
- Holding keys 1 to 4 on the radio or on the app's front panel (the button held for half a second) sends a long press, and a long press on one of those keys starts that A-CALL slot. With the radio in CW, RTTY or PSK31 and the slot on with a text, it sends, after A-CALL's own TX check. Use short presses on keys 1 to 4 unless you mean to send. <!-- TX -->
- The first start after installing over the stock firmware could fail to set up OpenPMR's settings store: TX then said "TX off: no calibration loaded" and settings weren't kept. If it happens, turn the radio off and on again. This was fixed in test.10, after I saw it on test.9 installing through the debug port. An install started by power-on and one by USB stick over the stock haven't been tried since.
- The S-meter since test.7 uses the radio's own calibration, since test.6 read 15 to 20 dB high, and isn't yet checked against a known signal.
- Right after an update the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer.
- Noise reduction had no audible effect on the radio in test.6. since test.7 it turns on from the DSP panel and the NR key, and the noise blanker's default is stronger, but I haven't listened to it yet.
- On the Apps grid, the help line is cut off and the selected tile's small label is too faint to read in test.6. test.7 and test.8 number every tile and have fixes for the rest, not yet seen on the radio.
- The radio's own tuner: short TUNE switches it on and off, and holding TUNE recalls the band's stored match or starts a tune. Its relays have moved on one radio, into a load, but it hasn't matched an antenna yet. On HF, use an external tuner or a band your antenna already matches. A-CALL's slots start empty: you type the texts. <!-- TX -->
- The radio holds 15,600 of JS8Call's words and every grid square; any other word shows as "?" on the radio. The app shows every word.
- I looked for the extra memory chip (NOR flash) on the radio and found no chip answering. test.8 has a fix so the radio's BK4819 chip gets every setting even while the screen is drawing; on my radio a test build sent all of them on 20 m, 2 m and 70 cm (receive only).
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- Whether test.10's PA9 change fixed the current a tester's radio drew on HF with no power out is not known yet. 2 m and 70 cm are refused. <!-- TX -->
- A key-up in SSB may go out on the other sideband: it hasn't been checked on a receiver. <!-- TX -->
- A knob turn from the app failed in one case in radio-check-11, and its first turn failed on timing in radio-check-12. Control can end during a key press sent from the app.
- While muted, the app shows the volume as 0.
- A channel's power step can come back stale after an older build changes that channel's power to the same level or saves over it.
- The power, SWR and S-meter trims from your radio's calibration are shown read only, so a wrong imported trim can't be corrected from OpenPMR. Whether any trim on a tester's radio is wrong is not known. <!-- TX -->
- The Handset volume default changed from 73 to 64; a store that held 73 loads 64 once.
- I don't know whether my radio has the compass module, or the GPS app a module to read.

## Testing

Testers are welcome. [The tester guide](docs/tester-guide.md) has the first key-up steps and a "What to test" list. The most useful test if you have an outside wattmeter: on 40 m FM, TX lock off and Power set by on Steps (Settings › Transmit; Low power on, up to test.15), key for 3 s at steps 5, 10, 15 and 25 and note the outside watts against the radio's own reading; and CW at step 25. Without one, receive tests help too: FT8 on 7.074 MHz and JS8 on 7.078 MHz, recalled channels coming up in the right mode, and the S-meter against a known signal. Report the band, frequency, mode, power step, the meter's forward watts and SWR, which meter, and what the radio's own meter showed. Please don't key a transmitter on this firmware without being ready to stop it. <!-- TX -->

No radio at hand? [The emulator](tools/emulator/README.md) runs the firmware on a computer, with the screen, keys and knob in a browser page. It's for the menus and the drawing; it shows nothing about RF or transmitting.

## Report a problem

Send:

- a photo of the screen;
- what you did, what you expected, and what happened;
- the firmware name, from the radio's About page;
- the radio model and its hardware version.

Send it as a GitHub issue on this repository, post it in the OpenPMR group on Facebook, or join the SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50

## Contributors

OpenPMR is built by the people below. Each change in the [changelog](CHANGELOG.md) that came from one of them says so.

| Who | What they've done |
|---|---|
| Aram, [@aramder](https://github.com/aramder), co-maintainer | The public [PMR-171 teardown](https://aramd.net/PMR-171-Teardown/), which named the main chips and signal paths on the board. Bench measurements on a second radio: power, SWR, harmonics, supply current and the stock's CAT protocol. The watts and SWR shown while transmitting, FT8 and JS8 receive after midnight, the CAT channel tone order, the processor load counters, J-Link support in the debug tools, the contributing rules, and many code reviews. |
| [@IU1WXY](https://github.com/IU1WXY) | Traced much of the stock firmware V3.7.6: CAT 0x45, 0x49 and 0x66, the channel record, the step attenuator, the second BK4819, the microphone's keys, the PA bias and the DMR relay bits. Made the CAT reference level (0x23) and FM tone burst (0x26) work, and named the tones and span in the parameter report (0x2E). |

If you sent a fix, a finding or a test report and want your name here, say so in an issue.

The transmit findings Aram shared on 15 Dec 2026 are in `docs/reports/fw-re-intake.md`: the debug link kept alive through a key-up, the HF power transistors, the expander roles and the stock's CW offsets.

JS8 is built on [JS8Call](https://github.com/js8call/js8call) (© 2018 Jordan Sherer, GPLv3 or later): the radio uses its message formats and part of its word list, and the app carries the whole list.

## Licence and sources

GPLv3 or later ([LICENSE](LICENSE)), as the app and the UHSDR fork, [picocryptfan/pmr171-uhsdr](https://github.com/picocryptfan/pmr171-uhsdr) (GPLv3), which holds the radio's firmware code. This repository holds the app, the protocol, the tools and the docs. The stock firmware and SWD dumps of the radio are never in either repository, since they belong to Guohetec and hold a unit's own calibration.

JS8 is [JS8Call](https://github.com/js8call/js8call)'s mode (GPLv3). Its message formats, commands, codes and numbered word list come from JS8Call's own source, which this repository links to as `firmware/third_party/js8call`. The radio keeps some of those words. Which ones is chosen by `tools/js8/own_words.txt`, written for this project.

## Support

Kind words and feedback help most. We build this together, with time, talent and treasure. If you find it valuable, give back in any amount or way you see fit.

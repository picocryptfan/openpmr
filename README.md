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
- TX that isn't locked to a region. The TX range is a setting: a region's bands, what the filters cover (the default), or wide open. The protections stay on in all three. Custom regions are coming.

OpenPMR will be buggy at first too. It relies on you: tell me what doesn't work and what you'd like to see, and I'll fix and release promptly.

## Status

These are early test builds. The latest is 1.0-beta1-test.9 (see [CHANGELOG.md](CHANGELOG.md)), a testing pre-release: the firmware, the Linux app (`.deb` and AppImage), the tester zip and the source, on the [Releases](https://github.com/picocryptfan/openpmr/releases) page once it is published. It has run on one radio, mine. TX lock is on when your radio has no setting saved (Settings › Transmit).

TX-PENDING: where TX stands in test.9 and what the key-up tests showed

## What works on the radio

Only what I have seen work on the radio:

- The screen, the spectrum and the waterfall. On 1 Dec 2026 the receive audio was clean. The S-meter read S6 on 40 m at night in the 2 Dec build.
- The Settings app (hold the knob or MENU for the Apps grid), with its help text for each setting. Some screens still have drawing faults (see below).
- The desktop app on Linux: connecting over USB-C, the radio's "allow control?" question, and control.
- Updating over the cable from the app (it backs up, writes, checks and restarts the radio, about 30 s after the radio's 5 s notice) and from the command line (`pmr171 fw update`), on 6 and 7 Dec 2026.
- Installing by USB stick, and going back to stock V3.7.2 by stick (checked byte for byte against the radio's original backup), on 7 Dec 2026.

## Built, not yet checked on the radio

Written and tested on a computer, never tried on the radio. [docs/coverage.md](docs/coverage.md) lists every row and its state.

- Decoders and modes: FT8, FT4, JS8, RTTY, PSK31, the CW decoder and keyer, Hellschreiber, NAVTEX, DSC, SSTV, WeFax. New in test.8 and test.9: picking a mode turns its decoder on and tunes to its usual frequency (FT8 7.074 MHz, JS8 7.078 MHz, 70 cm FT8 432.174 MHz, and so on, by ITU region); the modes list gains FT4, Olivia, NAVTEX, DSC, Hellschreiber, APRS, SSTV and WeFax. JS8 free text keeps its first word, as JS8Call does, and CQ and HB lines go out as JS8Call's heartbeat frames (on a 332-line test set built from JS8Call's own code, every line builds as JS8Call builds it).
- Packet: a KISS TNC and APRS at 1200 baud. New in test.8: the APRS tile, receive only, a list of stations heard with distance and direction once the GPS has a fix. Mic-E, objects, items and weather positions aren't decoded yet.
- New apps and screens in test.8: the HFSS tile (frequency hopping: on or off, hop set, rate, key slot, sync; memories as a hop set and TX hops are still refused), the TEXT tile (opens the last text mode, CW, RTTY or PSK31), and FT8's BAND list (a pick tunes to the band's FT8 frequency, 70 cm excepted).
- The scope and waterfall are now drawn by OpenPMR's own code, not UHSDR's, and the edge labels and zoom come from the same model. On the computer's simulator the pictures match the old ones pixel for pixel; I haven't seen it on the radio, or measured the frame time.
- Settings: the Links and Radio groups (USB to the PC, RS-232 CAT, PTT by USB RTS, fan, tuner, low voltage cutoff) are now in the Settings app. Only Crypt and hopping is still UHSDR's menu.
- The model question at start-up: on a radio that isn't a PMR-171 the radio asks, and TX stays off unless you answer that you take the risk. My radio is a PMR-171, so I haven't seen it on any other model.
- Station aids: scanning, ATU control and the SWR sweep, GPS time and grid squares, satellite pass tracking with Doppler, logging and ADIF.
- Channel sets by region (CB, marine VHF, MURS, FRS/GMRS, calling channels), channel backup and restore.
TX-PENDING: what transmits and was keyed on the air in test.9, and the protections seen to trip
TX-PENDING: whether the radio's own tuner tunes, with the T icon (off grey, on white, matched green, a failed tune grey)
TX-PENDING: the carrier for tuning (hold `.`; any key, PTT or 30 s ends it) and the FT8 screen's CQ, as tested
- The S-meter on your radio's own calibration, which should fix the 15 to 20 dB it read high in test.6. I haven't checked it against a known signal. The red 0 to 25 W power bar while you transmit is also untested.
- The new ABOUT app (version, build, board, serial number, calibration source, licence) and GPS app (grid square, position, speed, heading, height, satellites, sunrise and sunset, compass). A GPS module is fitted on my radio and sends data (read over the debug port on test.8); I haven't read whether it has a position fix, so the app is still unchecked. Without a fix it says "No GPS data".
- New in test.9: UHSDR's own menu is gone (Settings and Apps replace it; Broadcast FM, the CW beacon and the Koch trainer are Settings rows), the battery voltage is coloured by level (red under 13.20 V, yellow under 14.00 V, green from there, on a 4-cell pack; the edges are from common Li-ion cell figures, not measured on this pack), and start-up shows a "PA temperature" row, ok or failed.
- The battery voltage and seconds by the clock, the power key's short press, MENU and the knob press as separate keys, and noise reduction from the DSP panel and the NR key. These are built and tested on a computer, not yet seen on the radio.
TX-PENDING: the SWR trip's lowest setting is 2, with no off, as tested
- The calibration read on radios whose calibration chip has no type byte, as mine. With no calibration, or a value out of range, the radio refuses to transmit and says "No calibration found: TX off".

## In the works

UHSDR's menu is gone from the radio; Crypt and hopping still has to move into the Settings app, and custom TX regions are to be built. After that, in rough order: Bluetooth and phone control, the LAN, more data modes (FreeDV, Olivia, FreeDATA), and an Android app. The aim is a radio you can run fully from a phone or laptop with no other software. [docs/coverage.md](docs/coverage.md) is that list, 77 rows, with what is planned and what is not (Winlink and VARA aren't planned, for example).

## What comes first

TX-PENDING: what comes first for TX after the key-up tests
1. More TX tests on the air, with me at the radio.
2. Checking the repairs since test.6 on the radio: the S-meter against a known signal, the Apps grid, the DSP, the scope drawing.
3. A build testers can use with TX on.

## The hardware

I own one radio, and every test so far is on it:

- Guohetec PMR-171, main board marked "PMR-171 V4.2 GUOHE".
- The stock firmware's About screen calls it hardware V4.0. The stock firmware doesn't report the board's version correctly, so the number on screen may not match your board. If you've had your radio open, tell me the board's marking as well as what the About screen says.
- Stock firmware V3.7.2 when I got it.
- Processor: STM32H743IIT6 (Cortex-M7, 2 MB flash).

OpenPMR never touches the bootloader, the stock's own small program at the start of the flash that installs `FW-NEW.bin` from a USB stick. So the stick route back to stock stays the same on every radio. In theory any PMR-171, whatever its board version, should take OpenPMR and go back to stock without trouble, and so should Guohetec's other radios on this platform, the Q900 and TBR-119. That's theory until it's tested. OpenPMR's filter and power tables are only filled in for the PMR-171 so far, so on a Q900 or TBR-119 test receive only and keep TX Lock on.

Hardware compatibility tests on other radios are needed to be sure, and they help me develop for those radios properly. I only own this one radio. Hardware donations or loans are welcome.

[docs/hardware-reference.md](docs/hardware-reference.md) has the board, the chips and the pins.

## Installing

Trying OpenPMR shouldn't cost you an evening of setting your radio up again. OpenPMR never writes the part of the radio's memory where the stock firmware keeps your channels and settings, or the chip that holds your radio's calibration. If you don't like it, put your stock firmware back by USB stick and the radio comes back as you left it, settings and all. I did this both ways on my own radio on 7 Dec 2026.

So before you start, keep a copy of the stock `FW-NEW.bin` for the version your radio runs now: that file is your way back. It belongs to Guohetec and isn't in these repositories. The app can't talk to a radio on the stock firmware yet, so the first install is by USB stick; backing up a stock radio from the app is in the works. Once you're on OpenPMR, the app backs up the radio before every update.

Download the files from the [Releases](https://github.com/picocryptfan/openpmr/releases) page and read [docs/tester-guide.md](docs/tester-guide.md) first. Install over stock V3.6.0 or later. Power the radio from its battery or a 12 V supply; an update needs 11.0 V or more.

1. From the app, over the USB-C cable, once the radio runs OpenPMR (Linux for now): "Update the radio" backs the radio up, writes the new firmware, checks it and restarts the radio.
2. From the command line: `pmr171 fw update FW-NEW.bin` backs up first, then writes and checks. It carries on where it stopped if the cable comes out.
3. By USB stick, through the stock bootloader, as with stock updates. It's in the tester guide, and worked both ways on my radio on 7 Dec 2026.

The update never touches the bootloader, so the stick stays a way back to the stock firmware.

### Recovery and development: SWD

I flash test builds and read the radio's state over SWD with an ST-Link V2, the common USB-stick kind (mine reports firmware V2J37S7), and openocd. It goes on the board's 5-pin header `P6` beside the MCU: pin 3 `SWDIO`, pin 4 `SWCLK`, pin 5 `GND`, and the board's `3V3` (pin 1 or 2) only as a sense line. Never power the radio from the probe; it runs on its own supply. Back up the whole flash before you write anything: it holds your radio's own data, and nobody else's backup can replace it. [docs/device-runs.md](docs/device-runs.md) has the steps and the guards, and `tools/swd/run.py` runs them.

## Known bugs

- The S-meter in test.9 uses the radio's own calibration, since test.6 read 15 to 20 dB high, and isn't yet checked against a known signal.
- Right after an update the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer.
- The app's firmware list wants a GitHub token before it shows releases, which a public repository shouldn't need.
- Noise reduction had no audible effect on the radio in test.6. test.9 turns it on from the DSP panel and the NR key, and the noise blanker's default is stronger, but I haven't listened to it yet.
- On the Apps grid, the help line is cut off and the selected tile's small label is too faint to read in test.6. test.9 numbers every tile and has fixes for the rest, not yet seen on the radio.
TX-PENDING: the known bug about the radio's own tuner, as the key-up tests leave it
- The JS8 word list is capped at 10,800 words, so a word outside it shows as "?". In my test text about 9.6% of words and 53% of lines showed one; grid squares were the worst, 97%. Whether to raise the cap waits on flash space.
- I looked for the extra memory chip (NOR flash) on the radio and found no chip answering. test.9 has a fix so the radio's BK4819 chip gets every setting even while the screen is drawing; on my radio a test build sent all of them on 20 m, 2 m and 70 cm (receive only).
- Crypt and hopping isn't in the Settings app yet.
- Some frequencies show birdies, and the waterfall shows marks while you tune.
TX-PENDING: the known bug that TX and JS8 have not been tried on the air, as the tests leave it (JS8 has never decoded a real signal on the radio either)
TX-PENDING: TX power outside the ham bands (CB, marine and the like), about 5 mW from UHSDR's old band table, and whether a fix is in
- The GPS module on my radio sends data, but whether it has a fix, and what the GPS app shows, isn't checked.

## Testing

Testers are welcome. The most useful things now: the S-meter against a known signal, FT8 on 7.074 MHz and JS8 on 7.078 MHz (the mode pick tunes there), the new APRS, HFSS and TEXT tiles, the scope and waterfall, the ABOUT and GPS apps, and the Apps grid and Settings screens. Please don't key a transmitter on this firmware without being ready to stop it. The tester guide has the first key-up steps. <!-- TX -->

## Report a problem

Send:

- a photo of the screen;
- what you did, what you expected, and what happened;
- the firmware name, from the radio's About page;
- the radio model and its hardware version.

Send it as a GitHub issue on this repository, post it in the OpenPMR group on Facebook, or join the SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50

## Licence and sources

GPLv3 or later ([LICENSE](LICENSE)), as the app and the UHSDR fork, [picocryptfan/pmr171-uhsdr](https://github.com/picocryptfan/pmr171-uhsdr) (GPLv3), which holds the radio's firmware code. This repository holds the app, the protocol, the tools and the docs. The stock firmware and SWD dumps of the radio are never in either repository, since they belong to Guohetec and hold a unit's own calibration.

## Support

Kind words and feedback help most. We build this together, with time, talent and treasure. If you find it valuable, give back in any amount or way you see fit.

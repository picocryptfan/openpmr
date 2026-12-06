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

These are early test builds. The latest is 1.0-beta1-test.6 (see [CHANGELOG.md](CHANGELOG.md)), and it has run on one radio, mine. There is no release yet. Nothing that transmits has been tried on this firmware, and the test builds ship with TX lock on (Settings › Transmit).

## What works on the radio

Only what I have seen work on the radio:

- The screen, the spectrum and the waterfall. On 1 Dec 2026 the receive audio was clean. The S-meter read S6 on 40 m at night in the 2 Dec build.
- The Settings app (hold the knob or MENU for the Apps grid), with its help text for each setting. Some screens still have drawing faults (see below).
- The desktop app on Linux: connecting over USB-C, the radio's "allow control?" question, and control.
- Updating over the cable, finished once from the command line (`pmr171 fw update`). The app's own update stalled on the last try, and that is on the repair list.

## Built, not yet checked on the radio

Written and tested on a computer, never tried on the radio. [docs/coverage.md](docs/coverage.md) lists every row and its state.

- Decoders and modes: FT8, FT4, JS8, RTTY, PSK31, the CW decoder and keyer, Hellschreiber, NAVTEX, DSC, SSTV, WeFax.
- Packet: a KISS TNC and APRS at 1200 baud.
- Station aids: scanning, ATU control and the SWR sweep, GPS time and grid squares, satellite pass tracking with Doppler, logging and ADIF.
- Channel sets by region (CB, marine VHF, MURS, FRS/GMRS, calling channels), channel backup and restore.
- Everything that transmits, including the protections' trips.
- Installing by USB stick and going back to stock by stick: both are in the tester guide, and neither has been tried without the SWD probe.

## In the works

The Settings app is still moving UHSDR's menu into it, and custom TX regions are to be built. After that, in rough order: Bluetooth and phone control, the LAN, more data modes (FreeDV, Olivia, Winlink, FreeDATA), and an Android app. The aim is a radio you can run fully from a phone or laptop with no other software. [docs/coverage.md](docs/coverage.md) is that list, 77 rows, with what is planned and what is not (DMR and VARA are closed, for example).

## What comes first

1. The repair list from the first test pass (S-meter reading 15 to 20 dB high, the app's update stalling, the Apps grid labels, the FM tone setting, the app's firmware list before the repositories are public).
2. The first TX tests, with me at the radio.
3. A build testers can use with TX on.

## How to try it

Read [docs/tester-guide.md](docs/tester-guide.md) first, and have the way back ready. It has the install by USB stick and by cable, and how to put the stock firmware back. The steps in short:

1. Charge the radio. Keep the stock `FW-NEW.bin` for your version. It belongs to Guohetec and is not in these repositories.
2. Make a backup (the app and `pmr171 fw backup` do it before an update).
3. Install by stick or by cable.

Install on a radio at stock V3.6.0 or later. The update never touches the bootloader, so the stick stays a way back to the stock firmware. [docs/install.md](docs/install.md) has the install notes.

## Known bugs

- The S-meter reads about 15 to 20 dB too high. It sits at S9 or over where the 2 Dec build read S6 on 40 m at night.
- Updating from the app can stall at "Waiting for the app". The command line (`pmr171 fw update`) finishes it.
- The app's firmware list shows no GitHub releases while the repositories are private, and doesn't say why.
- On the Apps grid, the big labels on tiles 3 and 4 run into each other, tiles 10 to 12 have no numbers, the help line is cut off, and the selected tile's small label is too faint to read.
- The FM receive tone setting: "no tone" should turn the tone off.
- Some Settings changes are waiting on build checks and are not in the build yet.
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- TX has never been keyed on this firmware, and JS8 has never decoded a real signal on the radio.

## Testing

Testers are welcome once the repositories are public. The most useful things now: the S-meter against a known signal, FT8 on 7.074 MHz and JS8 on 7.078 MHz, and the Apps grid and Settings screens. Please don't key a transmitter on this firmware without being ready to stop it.

## Report a problem

Send:

- a photo of the screen;
- what you did, what you expected, and what happened;
- the firmware name, from the radio's About page;
- the radio model and its hardware version.

Send it as a GitHub issue on this repository, or join the SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50

## Licence and sources

GPLv3 or later ([LICENSE](LICENSE)), as the app and the UHSDR fork, [picocryptfan/pmr171-uhsdr](https://github.com/picocryptfan/pmr171-uhsdr) (GPLv3), which holds the radio's firmware code. This repository holds the app, the protocol, the tools and the docs. The stock firmware and SWD dumps of the radio are never in either repository, since they belong to Guohetec and hold a unit's own calibration.

## Support

Kind words and feedback help most. We build this together, with time, talent and treasure. If you find it valuable, give back in any amount or way you see fit.

# OpenPMR 1.0-beta1-test.9

Open firmware for the Guohetec PMR-171, with a companion app that controls and updates the radio over its USB-C cable (Linux today). This is a test build, not a release, and it has run on one radio, mine. TX Lock is on when your radio has no TX Lock setting saved yet (Settings › Transmit).

[TX: filled in after the key-up test]

This text covers everything since the last published build, test.6. [CHANGELOG.md](../../CHANGELOG.md) has each build's own list.

## What it brings in

New in test.9, built and tested on a computer, not yet checked on the radio:

- Three apps. A-CALL sends a stored text in CW, RTTY or PSK31 from 8 slots, typed on the keypad; RADIO is the broadcast FM receiver (knob steps 100 kHz, seek, volume, 10 presets, no RDS); MUSIC plays Bluetooth music and ends when you key up. <!-- TX -->
- Power is a step from 1 to 25, as the stock firmware sets it, in place of UHSDR's five watt levels. A new setting starts at step 5, and the main screen shows it ("PA L 7"). Steps are not watts: none is measured yet. <!-- TX -->
- A watt limit, on by default and the safeguard for those steps: if the forward power stays over 21 W on HF (below 100 MHz) or 6 W on VHF and UHF for 25 readings in a row, transmit stops, as it does for the SWR trip. Both limits are settings, 1 to 50 W. <!-- TX -->
- A refused key-up says why. Every TX rule, protection and other refusal has its own text, and the main screen shows a TX mark. <!-- TX -->
- The wired mic PTT is read, the TX path switches by band as the stock firmware does, and a key-up is refused while a band's values aren't known. HF drive values are filled in; VHF and UHF still refuse. <!-- TX -->
- The GPS app has a compass: the radio probes the three sensor modules the stock firmware knows and shows heading, pitch and roll. Without a module it shows the GPS course when moving. I don't know yet if my radio has the module.
- ABOUT: the knob picks a line, and a long picked line scrolls.
- Settings: GPS, APRS beacon, KISS TNC, and Crypt and hopping are in the Settings app, and UHSDR's old menu is out of the build on the PMR-171. The web app shows every group the radio lists.
- Fixed: black boxes over the scope while a link panel was up, and four app screens redrawing over the key line.
- The PA temperature is read by OpenPMR's own code, with a start-up row (ok, or failed in red). The battery voltage is coloured by level. JS8 CQ and HB lines are built as JS8Call's heartbeat frames.

In test.8 (built and tested on a computer, not yet seen on the radio, except where marked):

- Picking a mode turns its decoder on and tunes to its usual frequency (FT8 7.074 MHz, JS8 7.078 MHz, FT8 on 70 cm 432.174 MHz, and so on by ITU region).
- New apps: FT8, TEXT, a frequency hopping screen, and APRS (receive only: stations heard, detail, messages).
- The scope and waterfall are drawn by OpenPMR's own code, about half the panel commands per frame.
- Settings: the Links and Radio groups are in the Settings app.
- The radio's own tuner: short TUNE turns it on and off, with a T on the main screen. <!-- TX -->
- The SWR trip's lowest setting is 2, with no off. <!-- TX -->
- On a radio whose saved model isn't a PMR-171, start-up asks whether it is one; a second question offers TX at your own risk. A PMR-171 is never asked.
- The BK4819 chip now gets every setting even while the screen is drawing, and JS8 free text keeps its first word.

In test.7:

- PTT, CAT and the app key up through the TX rules and the protections (SWR trip, PA temperature, supply, TX timer). <!-- TX -->
- The calibration is read on radios whose calibration chip has no type byte, with each value checked against a safe range. With none, or one out of range, the radio refuses to transmit and says "No calibration found: TX off".
- Holding `.` sends a carrier for tuning; any key, PTT or 30 s ends it. <!-- TX -->
- The FT8 screen calls CQ and answers by itself: at most 5 calls, any key stops it. <!-- TX -->
- The S-meter uses your radio's own calibration (it read 15 to 20 dB high in test.6), and a red 0 to 25 W power bar shows while you transmit. The battery voltage and seconds show by the clock.
- The power key's short press works; MENU and the knob press are separate keys. Noise reduction turns on from the DSP panel and the NR key.
- New apps: ABOUT and GPS. The app lists GitHub releases without a token.

## What works

Only what I have seen work on the radio:

- The screen, the spectrum and the waterfall. Receive on SSB, AM and FM.
- The Settings app, with help text for every setting (hold the knob or MENU for the Apps grid).
- The Linux app: connecting over USB-C, the radio's "allow control?" question, control and settings.
- Updating over the cable from the app and from `pmr171 fw update`, on 6 and 7 Dec 2026.
- Installing by USB stick, and going back to stock V3.7.2 by stick (checked byte for byte against the radio's original backup), on 7 Dec 2026.

## What doesn't work yet

- TX: see the line at the top. <!-- TX -->
- The radio's own tuner can't tune: its relays are untested, so holding TUNE says the tune is held off. <!-- TX -->
- Auto-call has no texts stored; you type them.
- Not built yet: Bluetooth and phone control, an Android app, Windows, the LAN, FreeDV, Olivia and the other fldigi modes, custom TX regions. [docs/coverage.md](../coverage.md) lists every row and its state.

## What isn't tested

Built and tested on a computer, never tried on the radio: everything marked "not yet checked" above, and FT8, FT4, JS8 on the radio itself, WSPR, Hellschreiber, NAVTEX and DSC receive, SSTV, weather fax, the CW decoder and keyer, APRS with a KISS TNC, satellite passes with Doppler, GPS time and grid squares, scanning, the SWR sweep and ATU control, CAT and Hamlib, encryption and frequency hopping, logging with ADIF, and channel sets for CB, marine, MURS and FRS/GMRS. Other models (Q900, TBR-119) have never been tried: on one, test receive only.

## Known bugs

- The S-meter isn't checked against a known signal yet.
- Right after an update the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer.
- Noise reduction had no audible effect in test.6. Since test.7 it turns on from the DSP panel and the NR key; I haven't listened to it yet.
- The JS8 word list is capped at 10,800 words, so a word outside it shows as "?" (9.6% of words in my test text; grid squares worst, 97%).
- I looked for the extra memory chip (NOR flash) and found no chip answering.
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- Outside the ham bands (CB, marine and the like), TX power is cut to about 5 mW, because UHSDR's old band table still sets the power there. This is from the code, not seen on the air; a fix is being built. <!-- TX -->
- JS8 has never decoded a real signal on the radio.
- I don't know whether the GPS app has a module to read on my radio.

## Install

Trying OpenPMR shouldn't cost you an evening of setting your radio up again. It never writes the part of the radio's memory where the stock firmware keeps your channels and settings, or the chip that holds your calibration, and never touches the bootloader. If you don't like it, put your stock firmware back by USB stick and the radio comes back as you left it. I did this both ways on my own radio on 7 Dec 2026.

Before you start, keep a copy of the stock `FW-NEW.bin` for the version your radio runs now: that file is your way back. It belongs to Guohetec and isn't in these repositories. Read [docs/tester-guide.md](../tester-guide.md) first. Install over stock V3.6.0 or later, with the radio on its battery or a 12 V supply (an update needs 11.0 V or more).

1. By USB stick, through the stock bootloader: the first install, and the way back to stock. The tester guide has the steps.
2. From the app, over the USB-C cable, once the radio runs OpenPMR (Linux for now): "Update the radio" backs up, writes, checks and restarts.
3. From the command line: `pmr171 fw update FW-NEW.bin`.

## Report a problem

Send a photo of the screen, what you did and what happened, the firmware name from the radio's About page, and the radio model and hardware version. Use a GitHub issue, the Facebook group, or the SimpleX group.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

GPLv3 or later ([LICENSE](../../LICENSE)). The firmware code is in [picocryptfan/pmr171-uhsdr](https://github.com/picocryptfan/pmr171-uhsdr).

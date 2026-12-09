# OpenPMR 1.0-beta1-test.9

Open firmware for the Guohetec PMR-171, with a companion app that controls and updates the radio over its USB-C cable (Linux today). This is a test build, not a release, and it has run on one radio, mine. TX Lock is on when your radio has no TX Lock setting saved yet (Settings › Transmit).

This text covers everything since the last published build, test.6. [CHANGELOG.md](../../CHANGELOG.md) has each build's own list.

## TX in this build

This is the first build that has put out RF, on HF only. What follows comes from test key-ups on 9 Dec 2026, on 40 m only, in FM and USB, with the antenna through the radio's tuner (there is no dummy load). They ran on test builds of this code made that day. The release build itself, on my radio on 9 Dec 2026, at 7.165 MHz and power step 12 for 2 s: 0.2 W in USB with a 1 kHz tone and 0.1 W in FM by the radio's own meter, SWR 1.9 and 2.3, and it unkeyed cleanly both times. The radio's meter reads in steps of 0.1 W.

- The TX intermediate frequency now comes from your radio's own calibration store. RF came out only with that value; a fixed 45 MHz gave none.
- At full power on 40 m (7.240 MHz, FM) the radio's own meter read about 1.2 to 1.3 W forward, SWR about 1.5. The stock firmware gave about 21 W at full power on this radio, on my meter (8 Dec 2026). That gap is a known bug, and I haven't found the cause. At the lowest steps the radio's meter reads nothing.
- Not checked yet: the radio's own power and SWR readings against an outside meter.
- Not yet tried: every other HF band, and 6 m USB below 60 MHz. That one keys only if the radio's store holds 6 m's values, and otherwise refuses with "TX values not known".
- Refused in this build, each with the reason the radio shows. 2 m and 70 cm: "TX off: V/UHF drive not known" (57). FM from 17 MHz up: "TX off: FM >17 MHz not known" (58). From 60 MHz up: "TX off: meter cal not known" (59). VHF and UHF are the next build's work.
- The SWR trip, the watt limit and TX Lock hold as before. TX Lock is on in a fresh install of this test build. To turn it off, open Settings › Transmit › TX lock on the radio, or change "TX lock" on the app's settings page ([docs/tester-guide.md](../tester-guide.md), "TX Lock is on").

Refusals 57 to 59 and the rules behind them are built and tested on a computer; they have not been seen on the radio.

## What it brings in

New in test.9, built and tested on a computer, not yet checked on the radio (except the TX key-ups above):

- Three apps. A-CALL sends a stored text in CW, RTTY or PSK31 from 8 slots, typed on the keypad; RADIO is the broadcast FM receiver (knob steps 100 kHz, seek, volume, 10 presets, no RDS); MUSIC plays Bluetooth music and ends when you key up. <!-- TX -->
- Power is a step from 1 to 25, as the stock firmware sets it, in place of UHSDR's five watt levels. A new setting starts at step 5, and the main screen shows it ("PA L 7"). Steps are not watts: the one reading so far is full power on 40 m (see TX in this build). <!-- TX -->
- A watt limit, on by default and the safeguard for those steps: if the forward power stays over 21 W on HF (below 100 MHz) or 6 W on VHF and UHF for 25 readings in a row, transmit stops, as it does for the SWR trip. Both limits are settings, 1 to 50 W. <!-- TX -->
- A refused key-up says why. Every TX rule, protection and other refusal has its own text, and the main screen shows a TX mark. <!-- TX -->
- The wired mic PTT is read, the TX path switches by band as the stock firmware does, and a key-up is refused while a band's values aren't known. HF drive values are filled in; VHF and UHF still refuse. <!-- TX -->
- The GPS app has a compass: the radio probes the three sensor modules the stock firmware knows and shows heading, pitch and roll. Without a module it shows the GPS course when moving. I don't know yet if my radio has the module.
- ABOUT: the knob picks a line, and a long picked line scrolls.
- Settings: GPS, APRS beacon, KISS TNC, and Crypt and hopping are in the Settings app, and UHSDR's old menu is out of the build on the PMR-171. The web app shows every group the radio lists.
- Fixed: black boxes over the scope while a link panel was up, and four app screens redrawing over the key line.
- The PA temperature is read by OpenPMR's own code, with a start-up row (ok, or failed in red). The battery voltage is coloured by level. JS8 CQ and HB lines are built as JS8Call's heartbeat frames.
- Channels store a power step from 1 to 25. Recalling a channel applies its step; a channel with no step keeps the main screen's. In the channel programmer the knob turns through "as VFO" and steps 1 to 25. A channel saved by an older build with a power level reads as a step: minimum and 1 W as step 1, low as 2, medium as 6, full as 25. An older build reads a step from this one as a level not above it (steps 3 to 5 as 2, 7 to 24 as 6). The web app's channel view, bulk edit and CSV carry the step, and a new channel made over the link starts with no extras from an old one.
- The start-up checks come from OpenPMR's own table for each model. The PMR-171 gets a "clock synth" row ("not found" in red) and a "TX calibration" row (ok, or red with the reason), and UHSDR's PA bias code is out of the build (it wrote nothing here). Start-up and other messages are drawn in OpenPMR's own font.
- Setting the mode by CAT: USB and LSB now take effect at any frequency (below 10 MHz the radio used to drop USB without saying), NFM takes effect, and a mode change is ignored while the radio is keyed.
- From 60 MHz up the key-up is refused unless the radio read that band's meter factor from its store (code 59). The factor read at start-up replaces one changed in UHSDR's menu.
- DMR: only groundwork on a computer so far (the packet layer and the call logic for the DMR module, tested there). Nothing to use yet.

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

- TX works on HF only, and on 40 m alone it is tried, at about 1.2 to 1.3 W at full power: see TX in this build. VHF and UHF are refused until the next build. <!-- TX -->
- The radio's own tuner can't tune: its relays are untested, so holding TUNE says the tune is held off. <!-- TX -->
- Auto-call has no texts stored; you type them.
- Not built yet: Bluetooth and phone control, an Android app, Windows, the LAN, FreeDV, Olivia and the other fldigi modes, custom TX regions. [docs/coverage.md](../coverage.md) lists every row and its state.

## What isn't tested

Built and tested on a computer, never tried on the radio: everything marked "not yet checked" above, and FT8, FT4, JS8 on the radio itself, WSPR, Hellschreiber, NAVTEX and DSC receive, SSTV, weather fax, the CW decoder and keyer, APRS with a KISS TNC, satellite passes with Doppler, GPS time and grid squares, scanning, the SWR sweep and ATU control, CAT and Hamlib, encryption and frequency hopping, logging with ADIF, and channel sets for CB, marine, MURS and FRS/GMRS. Other models (Q900, TBR-119) have never been tried: on one, test receive only.

## Known bugs

- The first start after installing over the stock firmware can fail to set up OpenPMR's settings store: TX then says "TX off: no calibration loaded" and settings aren't kept. Turn the radio off and on again. I've seen it after installing through the debug port; I don't know yet whether a USB stick install does it.
- The S-meter isn't checked against a known signal yet.
- Right after an update the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer.
- Noise reduction had no audible effect in test.6. Since test.7 it turns on from the DSP panel and the NR key; I haven't listened to it yet.
- The JS8 word list is capped at 10,800 words, so a word outside it shows as "?" (9.6% of words in my test text; grid squares worst, 97%).
- I looked for the extra memory chip (NOR flash) and found no chip answering.
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- Full power on 40 m is about 1.2 to 1.3 W by the radio's own meter, where the stock firmware gave about 21 W on my meter. Cause not found. <!-- TX -->
- The radio's own power and SWR readings haven't been checked against an outside meter. <!-- TX -->
- A key-up in SSB may go out on the other sideband: the sideband after the radio's mixing hasn't been checked on a receiver. <!-- TX -->
- Channel extras (power step, DCS, level) share a small area of the radio's memory. With all 1000 channels in use, a new extra is refused after 55 of them: the link answers "not stored", and the channel's own record is already written. Read from the code, not tried on the radio.
- A channel's power step can come back stale. If an older build changes a channel's power to the same level, or saves over it, the step this build stored stays, and this build shows it again.
- A mode set from the app's link (not CAT) is still dropped for FM when "FM on Mode" is off, and for AM when AM is off. WFM has no mode in this firmware.
- When start-up fails, the warning line is cut at 47 characters.
- JS8 has never decoded a real signal on the radio.
- I don't know whether the GPS app has a module to read on my radio.

## What to test

If you have an outside power or SWR meter, you can help with TX. Only HF is open, and only 40 m has been tried.

1. Turn TX Lock off (Settings › Transmit › TX lock) and set TX power to step 1.
2. Key up for a few seconds into your antenna. Go up one step at a time, and only while the SWR stays low.
3. Don't go above what your antenna and your meter are rated for.
4. Report the band, frequency, mode, power step, the meter's forward watts and SWR, which meter, and what the radio's own meter showed.

Send reports to GitHub, the SimpleX group or the Facebook group (links under Report a problem). A refusal is useful too: send the text the radio showed.

## Install

Trying OpenPMR shouldn't cost you an evening of setting your radio up again. It never writes the part of the radio's memory where the stock firmware keeps your channels and settings, or the chip that holds your calibration, and never touches the bootloader. If you don't like it, put your stock firmware back by USB stick and the radio comes back as you left it. I did this both ways on my own radio on 7 Dec 2026.

Before you start, keep a copy of the stock `FW-NEW.bin` for the version your radio runs now: that file is your way back. It belongs to Guohetec and isn't in these repositories. Read [docs/tester-guide.md](../tester-guide.md) first. Install over stock V3.6.0 or later, with the radio on its battery or a 12 V supply (an update needs 11.0 V or more).

1. By USB stick, through the stock bootloader: the first install, and the way back to stock. The tester guide has the steps.
2. From the app, over the USB-C cable, once the radio runs OpenPMR (Linux for now): "Update the radio" backs up, writes, checks and restarts.
3. From the command line: `pmr171 fw update FW-NEW.bin`.

After the first install over the stock firmware, turn the radio off and on once before you use it (see the known bugs).

## Report a problem

Send a photo of the screen, what you did and what happened, the firmware name from the radio's About page, and the radio model and hardware version. Use a GitHub issue, the Facebook group, or the SimpleX group.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

## Thanks

Thank you to Aram (aramder) for the public [PMR-171 teardown](https://aramd.net/PMR-171-Teardown/). Aram named the main chips and signal paths on the board, which filled several gaps in our hardware notes.

GPLv3 or later ([LICENSE](../../LICENSE)). The firmware code is in [picocryptfan/pmr171-uhsdr](https://github.com/picocryptfan/pmr171-uhsdr).

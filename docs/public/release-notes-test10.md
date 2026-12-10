# OpenPMR 1.0-beta1-test.10

Open firmware for the Guohetec PMR-171, with a companion app that controls and updates the radio over its USB-C cable (Linux today). This is a test build, not a release, and it has run on one radio, mine. TX Lock is on when your radio has no TX Lock setting saved yet (Settings › Transmit).

[CHANGELOG.md](../../CHANGELOG.md) has each build's own list. Everything in [test.9's notes](release-notes-test9.md) still applies unless this text says otherwise.

## Why this build

A tester's radio on test.9 drew current on HF with no power out: 0.3 to 2.9 A keyed in SSB, with 0 W on their outside meter, where the stock firmware draws about 4 A at 20 W on 40 m. The stock firmware V3.7.7 doesn't raise PA9 (the V/UHF transmit side's line) when the mic's PTT is pressed on HF. V3.7.2 did, and test.9 copied that. In test.10 an HF key-up by the mic's PTT or the paddle leaves PA9 low.

I don't know yet that this fixes it. It is tested on a computer only, and nothing has keyed on a radio with this build. That is what the testers' section below asks for. Until a tester reports power out, treat HF TX as unproven: keep key-ups to 2 or 3 seconds, and stop if the current climbs with nothing coming out, since that energy turns to heat inside the radio.

## What it brings in

- The PA9 change above. <!-- TX -->
- The PA key's panel sets the real power step: one row, "Power step", 1 to 25. Before, only the app, CAT and a channel could change it. A new setting still starts at step 5, which gives almost nothing even where TX works; step 25 is full. The Range and Drive rows are gone: OpenPMR has no power range, and the drive follows the stock firmware's rule at the step. <!-- TX -->
- USB control with no question on the radio. "USB control" (Settings › Links) is "Allow" by default, on the USB cable only; Bluetooth and the other links keep the question. Every TX rule still applies. After a restart the app opens the link and takes control again by itself. Set it to "Ask on the radio" to bring the question back. The status strip shows "USB CTL" or "BT CTL" while a client has control.
- Every decoder can be picked from the app or another client: a "Mode" settings row does what the Mode key does, and the web app has a "Decoder mode" list.
- Handset volume (Settings) works. Its default is 64, not 73, and a store with the old default loads 64 once.
- CW practice (Settings): in CW, in receive, the paddles sound a keyer at the sidetone pitch with no transmit. Key-ups are refused while it is on ("TX off: CW practice").
- Signal in dBm (Settings): the S label shows dBm, or dBm per Hz.
- Apps shown (Settings): "used ones first" orders the Apps screen by use, and keeps the order through a restart.
- PTT on RTS (Settings), off by default: the USB serial RTS line keys through the same TX rules and protections as CAT. The radio unkeys when RTS drops, the port closes or a link starts. <!-- TX -->
- Removed, because they drove nothing: Frequency font, and the PA panel's Range and Drive ([development/hidden-settings.md](../../development/hidden-settings.md) says why).

## What it fixes

- Setting the mode by CAT or the link: AM applies on both (it was dropped), NFM and the USB/LSB side follow one rule on both routes, and DIGI-L reads back as DIGI-L.
- A refused key-up keeps its first reason on the screen and the links, where a later check could replace it.

## What works

Only what I have seen work on the radio. The first four rows are from a check on 10 Dec 2026 of the merged build, receive only (no key-up):

- Every radio mode set and read back by CAT and by the link, at 14.200 and 3.503 MHz: 0 failures. WFM, PKT and DMR in CAT have no radio mode and are ignored.
- The power step set from the link and read back (5, 8, 5).
- The settings read back as expected: Handset volume 64, Frequency font gone, and Signal in dBm, CW practice, PTT on RTS and Apps shown at their defaults (off, off, off, all).
- USB control: after a reset the link was open again with control, no question, 4.8 s later.
- The RTTY and FT8 decoders chosen from a client (receive only, 10 Dec 2026, on an earlier build).
- The screen, the spectrum and the waterfall. Receive on SSB, AM and FM.
- The Settings app, with help text for every setting (hold the knob or MENU for the Apps grid).
- The Linux app: connecting over USB-C, control and settings; updating over the cable from the app and from `pmr171 fw update`, on 6 and 7 Dec 2026.
- Installing by USB stick, and going back to stock V3.7.2 by stick (checked byte for byte against the radio's original backup), on 7 Dec 2026.
- RF on 40 m in test.9, on 9 Dec 2026, at a low power step and at full power (see the known bugs for the full-power figure).

## What doesn't work yet

- HF TX power: see Why this build and the known bugs. <!-- TX -->
- CW never transmits: every CW key-up is refused. The keyer runs, and CW practice uses it in receive. <!-- TX -->
- FM with a sub-tone from 17 MHz (VHF and UHF) is refused, and transmitting while hopping is refused. <!-- TX -->
- VHF and UHF TX is refused: 2 m and 70 cm ("TX off: V/UHF drive not known"), FM from 17 MHz up, and from 60 MHz up unless the radio read that band's meter factor. <!-- TX -->
- The R/X and SPLIT keys do nothing, so RIT and split work only by CAT, and there is no XIT. The CTCSS and USB audio panels drive nothing yet; neither does the R/X long panel's repeater offset.
- The radio's own tuner can't tune: its relays are untested, so holding TUNE says the tune is held off. <!-- TX -->
- Not built yet: Bluetooth and phone control, an Android app, Windows, the LAN, FreeDV, Olivia and the other fldigi modes, custom TX regions. [docs/coverage.md](../coverage.md) lists every row and its state.

## What isn't tested

Built and tested on a computer, never tried on the radio: the PA9 change, the PA key's panel on the radio's own keys, the handset volume's sound, CW practice, the dBm display, the order from Apps shown, PTT on RTS, the first-reason rule for refusals, and, from earlier builds, FT4, JS8 on the radio itself, WSPR, Hellschreiber, NAVTEX and DSC receive, SSTV, weather fax, the CW decoder and keyer, APRS with a KISS TNC, satellite passes with Doppler, GPS time and grid squares, scanning, the SWR sweep and ATU control, encryption and frequency hopping, logging with ADIF, and channel sets for CB, marine, MURS and FRS/GMRS. PSK31, APRS and NAVTEX chosen from a client showed no decode. Other models (Q900, TBR-119) have never been tried: on one, test receive only.

## Known bugs

- HF transmit power is low or missing. In test.9 on my radio, full power on 40 m was about 1.2 to 1.3 W by the radio's own meter, where the stock firmware gave about 21 W on my meter. A tester saw 0 W on HF with 0.3 to 2.9 A drawn. test.10's PA9 change may fix the current with no power out; that is not known yet. A new setting starts at step 5, which gives almost nothing even where TX works. The radio's own power and SWR readings aren't checked against an outside meter. <!-- TX -->
- The power, SWR and S-meter trims from your radio's calibration are shown read only, so a wrong imported trim can't be corrected from OpenPMR. Whether any trim on a tester's radio is wrong is not known. <!-- TX -->
- The first start after installing over the stock firmware can fail to set up OpenPMR's settings store: TX then says "TX off: no calibration loaded" and settings aren't kept. Turn the radio off and on again. I've seen it after installing through the debug port; I don't know yet whether a USB stick install does it.
- The S-meter isn't checked against a known signal yet.
- Right after an update the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer.
- Noise reduction had no audible effect in test.6. Since test.7 it turns on from the DSP panel and the NR key; I haven't listened to it yet.
- The JS8 word list is capped at 10,800 words, so a word outside it shows as "?" (9.6% of words in my test text; grid squares worst, 97%).
- I looked for the extra memory chip (NOR flash) and found no chip answering.
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- A key-up in SSB may go out on the other sideband: the sideband after the radio's mixing hasn't been checked on a receiver. <!-- TX -->
- Channel extras (power step, DCS, level) share a small area of the radio's memory. With all 1000 channels in use, a new extra is refused after 55 of them: the link answers "not stored", and the channel's own record is already written. Read from the code, not tried on the radio.
- A channel's power step can come back stale. If an older build changes a channel's power to the same level, or saves over it, the step this build stored stays, and this build shows it again.
- A mode set from the app's link (not CAT) is still dropped for FM when "FM on Mode" is off, and for AM when AM is off. WFM has no mode in this firmware.
- When start-up fails, the warning line is cut at 47 characters.
- JS8 has never decoded a real signal on the radio.
- I don't know whether the GPS app has a module to read on my radio.

## What to test

You need a supply current meter (or a bench supply that shows current) and an outside wattmeter into your antenna, on 40 m. Keep each key-up to 2 or 3 seconds, and stop at once if the current climbs with no watts. Don't go above what your antenna and your meter are rated for.

1. Install test.10, turn TX Lock off (Settings › Transmit › TX lock), and tune to 40 m in USB.
2. Press the PA key and set Power step to 25. Note the step on the main screen ("PA L 25").
3. Key by the mic's PTT for 2 or 3 seconds. Note the supply current and the watts, and what the radio's own meter showed.
4. Do the same with the tuning carrier (hold `.`; any key, PTT or 30 s ends it).
5. Do the same keyed by CAT, or by the app.
6. Report the band, frequency, mode, step, supply current, watts and SWR, which meters, and the firmware name from the radio's About page. If a key-up is refused, send the text the radio showed.

Power out with a sensible current is the result I'm waiting for: it settles whether the PA9 change was the cause. A report of no change is as useful.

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

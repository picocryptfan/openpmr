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

These are early test builds. The latest is 1.0-beta1-test.10 (see [CHANGELOG.md](CHANGELOG.md)), a testing pre-release: the firmware, the Linux app (`.deb` and AppImage), the tester zip and the source, on the [Releases](https://github.com/picocryptfan/openpmr/releases) page. It has run on one radio, mine. test.10 carries a change that may fix the current an HF key-up drew with no power out on a tester's radio (see the known bugs); it hasn't keyed on a radio yet. In test.9 TX put out RF on HF only, on 40 m, at about 1.2 to 1.3 W at full power, so TX lock is on when your radio has no setting saved (Settings › Transmit › TX lock). <!-- TX -->

The release text for this build is [docs/public/release-notes-test10.md](docs/public/release-notes-test10.md); test.9's is [docs/public/release-notes-test9.md](docs/public/release-notes-test9.md).

## What works on the radio

Only what I have seen work on the radio:

- The screen, the spectrum and the waterfall. On 1 Dec 2026 the receive audio was clean. The S-meter read S6 on 40 m at night in the 2 Dec build.
- The Settings app (hold the knob or MENU for the Apps grid), with its help text for each setting. Some screens still have drawing faults (see below).
- The desktop app on Linux: connecting over USB-C, the radio's "allow control?" question, and control.
- Updating over the cable from the app (it backs up, writes, checks and restarts the radio, about 30 s after the radio's 5 s notice) and from the command line (`pmr171 fw update`), on 6 and 7 Dec 2026.
- Installing by USB stick, and going back to stock V3.7.2 by stick (checked byte for byte against the radio's original backup), on 7 Dec 2026.
- Seen on the merged test.10 build on 10 Dec 2026, receive only: every radio mode set and read back by CAT and by the link (14.200 and 3.503 MHz, 0 failures); the power step set from the link and read back; Handset volume 64, Frequency font gone; USB control back by itself with no question 4.8 s after a reset. The RTTY and FT8 decoders chosen from a client ran on an earlier build the same day.
- RF on 40 m in test.9, on 9 Dec 2026, at a low step and at full power (see the known bugs).
- Seen on builds of master after test.10 on 10 Dec 2026, receive only (radio-check-2 to -6; [docs/reports/](docs/reports/)): CAT 0x0B and 0x2D with live values, and the controls 0x10, 0x18, 0x19, 0x1A, 0x24, 0x26 and 0x2A set and read back; CAT 0x42 (VFO and channel mode) and 0x25 (spectrum layout); reading all 1000 channels at once over USB (in order, one CHAN_END); Import channels from a client (the question, then "Done"), which after the stock-import fix gave 34 channels in use, the same count as the stock's channel sector, all 34 in range with a valid mode; the SPLIT and R/X keys and their panels, read by the radio's state (not the screen); the clock's zone, daylight and seconds rows, read back by value (not the screen); a mode's moved frequency kept inside one session; 3 channels' power step kept when set over the link.
- Seen on builds of master after test.10 on 10 and 11 Dec 2026, receive only (radio-check-7 to -12): no band's saved frequency changed across two restarts, after the divide-by-four fix (radio-check-9, -10); FT8's moved frequency came back after a restart (radio-check-7); the speaker amp's bit reads on in receive (USB, FM); a frequency set by the app or CAT moves the band memory and keeps the mode, 14.360 MHz files under 20 m, and the band list recalls the band's memory (radio-check-9, -10); the same by Hamlib's rigctl: set and read frequency and mode (radio-check-12); the app's knob turns move their step count, the knob press picks from the band list, a key's reply carries its own key's number, and the first turn after connecting tunes (radio-check-9, -11, -12).

## What doesn't work yet

- HF TX power: low or missing. test.10's PA9 change may fix it; not tried on a radio. <!-- TX -->
- CW, FM with a sub-tone and DIGI key-ups are built the stock's way and have never been keyed; CW is refused while the exciter's path isn't known, and transmitting while hopping is refused. VHF and UHF TX is refused while its drive values are unconfirmed. <!-- TX -->
- The radio's own tuner can't tune yet (relays untested).
- PSK31, APRS and NAVTEX chosen from a client showed no decode.

## Built, not yet checked on the radio

Written and tested on a computer, never tried on the radio. [docs/coverage.md](docs/coverage.md) lists every row and its state.

- New in test.11, built and tested on a computer, not yet seen on the radio: the HF key-up copied from the stock firmware's code (exp 2 bits by band, the tuner strobe pulsed outside HF CW, no exp 1 bits 8 to 10 on a CAT or VOX key-up, the drive-steps gate retired with no value changed), and CW, FM sub-tone and DIGI key-ups; nothing has keyed with them, so whether the HF power problem is fixed is not known. <!-- TX -->
- New in test.11, built and tested on a computer, not yet seen on the radio: the new channel store layout (power step, level and DCS in the channel's own entry, so 1000 channels keep them; a channel and its extras stored together or not at all); the hop key slot matching the Keys screen's slot number (update both radios of a hop pair); the FM chip's close retry stopping after 20 failures; CAT 0x21 (the tuner); the web app's Run dialog for Import channels; `store-check` reading the new layout; long 1 to 4 starting an A-CALL slot; XIT shifting the transmit frequency; and the `.` key's "no DMR app yet" message.
- New in test.11, built and tested on a computer, not yet seen on the radio: the speaker amp switched off while keyed (not CW or DIGI), and on again at the unkey; on HF the filters, TX range, SWR trip and power by frequency going by the frequency in use; keypad entry's band move; the radio's own knob turn closing the linked view and tuning; and a non-zero RIT or XIT in the app's state frame.
- New in test.10, built and tested on a computer, not yet seen on the radio: on an HF key-up by the mic's PTT or the paddle the radio no longer raises PA9, as the newer stock firmware doesn't (the possible fix; nothing keyed on a radio with it yet); the PA key's panel sets the real power step (1 to 25; Range and Drive rows removed); Handset volume works (default 64, was 73); CW practice (receive only; key-ups are refused while it is on); the dBm display; Apps shown orders the Apps screen by use; PTT on RTS (off by default, through the same TX rules and protections); and a refused key-up keeps its first reason. <!-- TX -->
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
- Channel sets by region (CB, marine VHF, MURS, FRS/GMRS, calling channels), channel backup and restore.
- Everything that transmits, including the protections' trips. test.8 is built to key up through PTT, CAT and the app, with the SWR trip, PA temperature, supply and TX timer checks. In test key-ups on 9 Dec 2026 it put out RF on 40 m (FM and USB) and nowhere else: other HF bands aren't tried, and 2 m, 70 cm and FM from 17 MHz are refused with a reason. <!-- TX -->
- The radio's own tuner: short TUNE switches it on and off, with the T icon (off grey, on white, matched green, a failed tune grey), and the start-up now runs the stock's tuner relay sequence. Relays untested, so long TUNE says the tune is held off. <!-- TX -->
- The carrier for tuning (hold `.`; any key, PTT or 30 s ends it) and the FT8 screen's CQ (MENU calls, at most 5 calls, any key stops it). <!-- TX -->
- The S-meter on your radio's own calibration, which should fix the 15 to 20 dB it read high in test.6. I haven't checked it against a known signal. The red 0 to 25 W power bar while you transmit is also untested.
- The new ABOUT app (version, build, board, serial number, calibration source, licence) and GPS app (grid square, position, speed, heading, height, satellites, sunrise and sunset, compass). I don't know yet whether my radio has a GPS module fitted: without one the GPS app says "No GPS data".
- The battery voltage and seconds by the clock, the power key's short press, MENU and the knob press as separate keys, and noise reduction from the DSP panel and the NR key. These are built and tested on a computer, not yet seen on the radio.
- The SWR trip's lowest setting is 2, with no off. <!-- TX -->
- New in test.9, power as steps 1 to 25 as the stock firmware sets it, in place of UHSDR's five watt levels. A new setting starts at step 5. Steps are not watts: the one reading so far is full power on 40 m. <!-- TX -->
- New in test.9, a watt limit, on by default and the safeguard for those steps: forward power over 21 W on HF (below 100 MHz) or 6 W on VHF and UHF for 25 readings in a row stops transmit, as the SWR trip does. Both are settings, 1 to 50 W. <!-- TX -->
- New in test.9, a refused key-up says why (every TX rule and protection has its own text and a TX mark on the main screen); the wired mic PTT is read; the TX path switches by band as the stock does, and a key-up is refused while a band's values aren't known. HF drive values are filled in, VHF and UHF still refuse. RF has been seen on 40 m only. <!-- TX -->
- The calibration read on radios whose calibration chip has no type byte, as mine. With no calibration, or a value out of range, the radio refuses to transmit and says "No calibration found: TX off".
- New in test.9, channels store a power step from 1 to 25 (older channels read as a step), the start-up checks come from our own table for each model, the mode set by CAT takes effect for USB, LSB and NFM and is ignored while keyed, and the TX IF comes from the radio's own calibration store. DMR is groundwork only, tested on a computer.

## In the works

The Settings app is still moving UHSDR's menu into it, and custom TX regions are to be built. After that, in rough order: Bluetooth and phone control, the LAN, more data modes (FreeDV, Olivia, FreeDATA), and an Android app. The aim is a radio you can run fully from a phone or laptop with no other software. [docs/coverage.md](docs/coverage.md) is that list, 77 rows, with what is planned and what is not (Winlink and VARA aren't planned, for example).

## What comes first

1. Finding out whether test.10's PA9 change fixes the current with no power out on HF, then why full power on 40 m gave about 1.2 to 1.3 W in test.9 where the stock gave about 21 W, and checking the radio's power and SWR readings against an outside meter. VHF and UHF TX, CW TX and the R/X and SPLIT keys come after. <!-- TX -->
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

[development/](development/README.md) has the list of hidden settings and a read-only hardware dump tool for other radios.

## Known bugs

- The first start after installing over the stock firmware can fail to set up OpenPMR's settings store: TX then says "TX off: no calibration loaded" and settings aren't kept. Turn the radio off and on again. I've seen it after installing through the debug port; I don't know yet whether a USB stick install does it.
- The S-meter since test.7 uses the radio's own calibration, since test.6 read 15 to 20 dB high, and isn't yet checked against a known signal.
- Right after an update the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer.
- Noise reduction had no audible effect on the radio in test.6. since test.7 it turns on from the DSP panel and the NR key, and the noise blanker's default is stronger, but I haven't listened to it yet.
- On the Apps grid, the help line is cut off and the selected tile's small label is too faint to read in test.6. test.7 and test.8 number every tile and have fixes for the rest, not yet seen on the radio.
- The radio's own tuner can't tune yet: short TUNE switches it on and off, but the relays are untested, so holding TUNE says the tune is held off. On HF, use an external tuner or a band your antenna already matches. A-CALL's slots start empty: you type the texts. <!-- TX -->
- The JS8 word list is capped at 10,800 words, so a word outside it shows as "?". In my test text about 9.6% of words and 53% of lines showed one; grid squares were the worst, 97%. Whether to raise the cap waits on flash space.
- I looked for the extra memory chip (NOR flash) on the radio and found no chip answering. test.8 has a fix so the radio's BK4819 chip gets every setting even while the screen is drawing; on my radio a test build sent all of them on 20 m, 2 m and 70 cm (receive only).
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- HF transmit power is low or missing. In test.9, full power on 40 m was about 1.2 to 1.3 W by the radio's own meter, where the stock firmware gave about 21 W on my meter. A tester with a current meter and an outside wattmeter saw nothing on HF in USB, LSB and FM, while the radio drew 0.3 to 2.9 A keyed in SSB; the stock firmware draws about 4 A at 20 W on the same radio. test.10's PA9 change may fix the current with no power out: not known yet, since nothing has keyed on a radio with it. Until a tester reports power out, keep key-ups to 2 or 3 seconds and stop if the current climbs with nothing coming out: that energy turns to heat inside the radio. Also check the power step: a new setting starts at step 5, which gives almost nothing even where TX works; step 25 is full. Cause not found. Other HF bands aren't tried, 2 m and 70 cm are refused, and the radio's own power and SWR readings aren't checked against an outside meter. <!-- TX -->
- JS8 has never decoded a real signal on the radio.
- A key-up in SSB may go out on the other sideband: it hasn't been checked on a receiver. <!-- TX -->
- Channels imported from the stock firmware with test.10 or earlier were read shifted: run Settings › Import channels again (it replaces the whole channel list). An older build shows an empty channel list on a store this build moved to the new layout; nothing is lost, and this build shows the channels again.
- The PMR-171 kept the power step on 3 channels set over the link but dropped the power index and DCS (radio-check-6: CHAN_INFO lists neither for this model). Whether it should keep DCS is open. That radio's channel store moved to the new layout: it reads valid as layout 3 in radio-check-7 to -12.
- In test.10 and earlier the radio lost its last frequency at every restart: each band's stored frequency came back divided by four, and one outside its band was reset to the band's default. test.11 fixes it. A frequency already saved divided stays until you tune that band again.
- Leaving FT8 for LSB leaves the dial on FT8's frequency. A mode's kept frequency came back after a restart on my radio (radio-check-7).
- The app's first knob turn after it connects tunes now, but its reply takes about 140 ms (the rest 9 to 21 ms). I don't know the cause.
- The settings store on my radio: its sector 10 reads valid and sector 11 blank (radio-check-11 and -12). Nothing else has judged it.
- A channel's power step can come back stale after an older build changes that channel's power to the same level or saves over it.
- The power, SWR and S-meter trims from your radio's calibration are shown read only, so a wrong imported trim can't be corrected from OpenPMR. Whether any trim on a tester's radio is wrong is not known. <!-- TX -->
- The Handset volume default changed from 73 to 64; a store that held 73 loads 64 once.
- I don't know whether my radio has the compass module, or the GPS app a module to read.

## Testing

Testers are welcome. The most useful things now: the S-meter against a known signal, FT8 on 7.074 MHz and JS8 on 7.078 MHz (the mode pick tunes there), the new APRS, HFSS, TEXT, A-CALL, RADIO and MUSIC tiles, the GPS compass, the scope and waterfall, the ABOUT and GPS apps, and the Apps grid and Settings screens. If you have a supply current meter and an outside wattmeter, the most useful test is test.10's: on 40 m, TX lock off, Power step 25 on the PA key, key by the mic's PTT for 2 or 3 seconds and note the supply current and the watts; the same with the tuning carrier (hold `.`) and keyed by CAT. [docs/public/release-notes-test10.md](docs/public/release-notes-test10.md) has the steps. Otherwise, with an outside power or SWR meter: HF only, TX lock off, power step 1, then up one step at a time only while the SWR stays low, and no step above what your antenna and meter are rated for. Report the band, frequency, mode, power step, the meter's forward watts and SWR, which meter, and what the radio's own meter showed. Please don't key a transmitter on this firmware without being ready to stop it. The tester guide has the first key-up steps. <!-- TX -->

## Report a problem

Send:

- a photo of the screen;
- what you did, what you expected, and what happened;
- the firmware name, from the radio's About page;
- the radio model and its hardware version.

Send it as a GitHub issue on this repository, post it in the OpenPMR group on Facebook, or join the SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50

## Thanks

Thank you to Aram (aramder) for the public [PMR-171 teardown](https://aramd.net/PMR-171-Teardown/). Aram named the main chips and signal paths on the board, which filled several gaps in our hardware notes.

## Licence and sources

GPLv3 or later ([LICENSE](LICENSE)), as the app and the UHSDR fork, [picocryptfan/pmr171-uhsdr](https://github.com/picocryptfan/pmr171-uhsdr) (GPLv3), which holds the radio's firmware code. This repository holds the app, the protocol, the tools and the docs. The stock firmware and SWD dumps of the radio are never in either repository, since they belong to Guohetec and hold a unit's own calibration.

## Support

Kind words and feedback help most. We build this together, with time, talent and treasure. If you find it valuable, give back in any amount or way you see fit.

# OpenPMR 1.0-beta1-test.11

Open firmware for the Guohetec PMR-171, with a companion app that controls and updates the radio over its USB-C cable (Linux today). This is a test build, not a release, and it has run on one radio, mine. TX Lock is on when your radio has no TX Lock setting saved yet (Settings › Transmit).

[CHANGELOG.md](../../CHANGELOG.md) has each build's own list. Everything in [test.10's notes](release-notes-test10.md) still applies unless this text says otherwise.

## Why this build

On 15 Dec 2026 I keyed FM on 40 m at power step 25, into my antenna through the tuner, on a build from earlier that day. The tuner's meter read 23 to 25 W. The radio's own meter read about 1 W. In test.9 I read 1.2 to 1.3 W on the radio's meter, with no outside meter on it, so what test.9 really put out is not known.

The radio's meter uses the stock firmware's formula, and that formula can't read more than about 11.9 W. The watt limit and the SWR trip act on the same low reading, so at 23 to 25 W neither one acted. test.11 adds a Power meter scale setting, so you can set the radio's meter against an outside one. Until you do, treat the radio's own watts as far too low. The known issues say how to set it.

## Where it runs

The PMR-171 only. The model tables for the TBR-119 and Q900 haven't shipped yet; on either, test receive only.

## What it brings in

- Power meter scale (Settings › Transmit), 50 to 5000 %, default 100. It scales forward and reflected power before the watt limit and the SWR trip see them. <!-- TX -->
- CW transmits. CW key-ups are no longer refused, and the carrier sits where the stock firmware puts it. <!-- TX -->
- FM on 17 m, 15 m, 12 m and 10 m below 28 MHz is no longer refused. On 10 m from 28 MHz, FM sends its sub-tone and sets its power from your radio's calibration, as the stock firmware does. DIGI transmits under SSB's rules. <!-- TX -->
- R/X: a short press steps off, RIT, XIT, off; a long press opens the RIT and XIT panel (plus or minus 1200 Hz in 20 Hz steps). XIT moves the transmit frequency only, and every TX rule checks the moved frequency. <!-- TX -->
- SPLIT: a short press turns split on or off; a long press opens the CTCSS panel (TX tone, RX tone, Tone burst).
- The PA key's panel has six rows: Power step, Watt limit, HF watt limit, VHF/UHF watt limit, TX range and Tune power. Holding PA turns TX lock on or off. <!-- TX -->
- Volume 0 mutes, and holding AF brings the last volume back. Both states stay on the main screen until you change them.
- The tuning step starts at 100 Hz, and there is a 50 Hz step. The BW key steps through every width the mode allows, then Custom, then back to the narrowest.
- FT8 and FT4 send free text, directed CQs (CQ DX, CQ POTA) and compound calls (PJ4/K1ABC, /P, /R) right.
- FT8, FT4, JS8, WSPR and Olivia work on LSB as well as USB, receive and send. USB stays the default.
- The CW, RTTY and PSK decoders are OpenPMR's own code.
- Each mode remembers its last frequency. Clock seconds and Daylight time are in Settings.
- The app: the dial, Mode, Sideband, Filter, Power, the meters and Hold to transmit in one strip, at the top on a laptop and at the bottom on a phone.
- All 1000 channels can keep a power step, level and DCS. Before, only 55 could.

## What it fixes

- The web app and the desktop app start again. In test.10 a script error at load left every button doing nothing.
- One supply voltage on the main screen where there were two, VFO B's frequency, and the 1 Hz digit above 100 MHz.
- The receive filters follow the frequency on every way the dial moves, and a check puts the band path back if it was left behind.
- After a key-up the radio puts back its receive band lines. This is meant to end the dots on the waterfall near 7.149 MHz after a key-up. <!-- TX -->
- A frequency set by CAT while keyed no longer moves the transmit frequency. <!-- TX -->
- A knob turn from the app moves by every step it carries. Before, a fast turn moved one step.

## Tried on the radio

Each line names the check that ran it, all receive only unless it says TX:

- 15 Dec 2026, my test session: receive on 80 m and 20 m, one supply readout, the 3.2 kHz LSB filter, VFO B right, the scope and waterfall drawn, audio normal. FM on 40 m at step 25: 23 to 25 W on the tuner's meter, about 1 W on the radio's. CW at step 25: about 10 W. SWR 1.9 on the tuner's meter. <!-- TX -->
- R/X's short press and SPLIT's, and their panels opening and closing (radio-check-2 rows 2 to 4).
- Channel mode by CAT 0x42, all 1000 channels read at once, and importing the stock firmware's channels (radio-check-5 rows 2 to 4).
- A pick in the band list recalls the band's memory, and a frequency jump keeps the mode (radio-check-10 rows 2 and 4).
- The dial and each band's frequency kept through a restart (radio-check-13 row 2).
- The linked view off by default (radio-check-14 row 2).
- Receive with the speaker amplifier change in (radio-check-7 row 4).
- The app's knob turns (radio-check-11 row 2): one case failed (see the known issues).

## Not yet tried

Built and tested on a computer only: the Power meter scale, the PA panel's rows and PA hold, mute at volume 0, the 100 Hz start and 50 Hz step, the BW key, FM on 17 m to 10 m, DIGI's transmit, SSB transmit at full power, the receive band lines after a key-up, the band path check, FT8 and FT4 free text, LSB for the digital modes, the new decoders, the mode memory, the clock settings, 1000 channel extras, the big frequency above 100 MHz, and the app's strip with the radio. 2 m and 70 cm TX is still refused.

## Known issues

- The radio's power meter reads far below the real output: 23 to 25 W read as about 1 W on 40 m (15 Dec). So the watt limit and the SWR trip act on that low reading and don't protect you until the Power meter scale is set against an outside meter. To set it: on 40 m FM, with an outside wattmeter between the radio and the antenna, key for 3 s at steps 5, 10, 15 and 25, and note the outside watts and the radio's own reading each time. Divide outside by radio at each step. If the four agree within 10 %, set Settings › Transmit › Power meter scale to their mean times 100, to the nearest 10 (23 W against 1.0 W gives 2300), then key at step 25 again: the radio should read within 10 % of the outside meter. If they don't agree, one scale can't fix the reading: leave it at 100 and send me the four pairs. Once the scale is right the watt limit sees real watts, so check the HF watt limit against what you mean to run. <!-- TX -->
- The radio showed no SWR where the tuner's meter read 1.9. The scale doesn't change the SWR reading. Don't rely on the radio's SWR trip yet. <!-- TX -->
- CW gave about 10 W where FM gave 23 to 25 W at the same step on 40 m. Cause not found. <!-- TX -->
- FM from 28 MHz (10 m) can give far more power than a low power step asks for (issue #15). The radio's power loop there is steered by its forward reading, which reads far low, and from the code it can climb to the band's full level, about 20 W on 10 m, even at step 1. On 16 Dec 2026, on a later test build without the fix, FM at step 1 on 29.000 MHz put about 21 W into my antenna by an outside meter. On test.11, don't key FM from 28 MHz. Fixed in part in the next build: the loop stops at the step's share of the band's level, but a key-up still starts at the loop's lowest level, and on a tester's radio that gave more than 6.5 W at step 1 from the first cycle (issue #15). Until that is fixed too, expect several watts at any step on FM from 28 MHz, and from the code 6 m FM starts the same way. <!-- TX -->
- A high Power meter scale can trip the SWR protection falsely at low power. At a scale of 2300, noise at the radio's meter read as an SWR of 14 in the host tests, and that counts toward the SWR trip. A tester has seen it on a radio: on 16 Dec 2026, on test.11 with the scale at 5000, two 3 s FM key-ups at step 5 into a 50 ohm dummy load, on 80 and 40 m, both stopped on an SWR trip after about a second; the 40 m one's record showed SWR 14.00. If a low-power key-up stops on an SWR trip after you set the scale, set the scale back to 100 (the watt limit then acts on the low reading again, as above) and send me the readings. Fixed in the next build: the scale now applies after the meter's no-carrier and SWR floors. <!-- TX -->
- A recalled channel can come up in the wrong mode. Recalling a channel sets its mode before its frequency, and the LSB/USB auto-select then judges the side by the old dial, so it can refuse the saved mode and leave the old one on. For example, a 7.1 MHz LSB channel can come up in FM when you recall it from 2 m. A key-up on that channel goes out in whatever mode is on. This is from reading the code and the host tests; I haven't seen it on a radio. Not fixed in test.11. Until it is, check the mode on the screen after you recall a channel, before you key. <!-- TX -->
- Holding keys 1 to 4 on the app's front panel (the button held for half a second) sends a long press, and a long press on one of those keys starts that A-CALL slot. With the radio in CW, RTTY or PSK31 and the slot on with a text, it sends, after A-CALL's own TX check. Not fixed in test.11. Until it is, use short presses on keys 1 to 4 in the app. <!-- TX -->
- While you are keyed, turning the knob or pressing UP or DOWN on the channels changes the channel, and the radio retunes to it, frequency and mode, on the air. Not fixed in test.11. Until it is, don't turn the knob or press UP or DOWN while keyed. This is from reading the code and the host tests; I haven't seen it on a radio. <!-- TX -->
- SSB has not been measured at full power, and whether it goes out on the right sideband hasn't been checked on a receiver. <!-- TX -->
- Whether test.10's PA9 change fixed the current with no power out on a tester's radio is not known yet. <!-- TX -->
- A knob turn from the app: one case failed in radio-check-11, and in radio-check-12 the first turn failed on its timing. Control can end during a key press sent from the app.
- While muted, the app shows the volume as 0; the link has no mute state yet. Whether the two-part notice "TX off: hold PA. Muted: hold AF" fits on the screen hasn't been checked.
- The sideband you pick for each digital mode is lost at power-off.
- Within 12 kHz of a filter edge, the receive filter is chosen by the radio's internal oscillator frequency, not the signal's. Which one it should follow isn't settled.
- The power, SWR and S-meter trims from your radio's calibration are shown read only. <!-- TX -->
- The first start after installing over the stock firmware can fail to set up OpenPMR's settings store: TX then says "TX off: no calibration loaded" and settings aren't kept. Turn the radio off and on again.
- The S-meter isn't checked against a known signal. Noise reduction hasn't been listened to.
- JS8 has never decoded a real signal on the radio, and its word list is capped at 10,800 words.
- A channel's power step can come back stale after an older build changes or saves over that channel.
- Some frequencies show birdies. WFM has no mode. I don't know whether my radio has a GPS or compass module.

## What to test

You need an outside wattmeter into your antenna on 40 m, and a supply current meter if you have one. Keep each key-up to 3 seconds. Don't go above what your antenna and your meter are rated for.

1. Install test.11, turn TX Lock off (hold PA, or Settings › Transmit › TX lock), and tune to 40 m in FM.
2. Set the Power meter scale as the known issues say, and send me the four pairs of readings either way.
3. In CW at step 25, key for 3 s and note the outside watts.
4. Receive only: R/X and SPLIT, the BW key, the 50 Hz step, volume 0 and AF hold, and FT8 on 14.074 MHz until a free-text message or a "CQ DX" is listed.
5. Report the band, frequency, mode, step, watts and SWR on both meters, the supply current, and the firmware name from the radio's About page. If a key-up is refused, send the text the radio showed.

## Install

Before you start, keep a copy of the stock `FW-NEW.bin` for the version your radio runs now: that file is your way back. It belongs to Guohetec and isn't in these repositories. Read [docs/tester-guide.md](../tester-guide.md) first. Install over stock V3.6.0 or later, with the radio on its battery or a 12 V supply (an update needs 11.0 V or more).

Check the files first, in the folder you downloaded them to: `sha256sum -c SHA256SUMS`. The lines are:

```
11bf03664ccca392668445cd4b17dfa57cda961e42b8f36b69081f176192d0ba  FW-NEW.bin
eb962e4bb246ba5b101c9d17f93b63df84d633594537ad7eff0ab574be8a41f8  pmr171-open-source-6e0d073b9d.tar.gz
a0694ef1fd38998d94e8fbc74a34c714e7597acd8db0df483356c6c96cfee07a  pmr171-uhsdr-eaf48bce43.tar.gz
```

1. By USB stick, through the stock bootloader: the first install. [docs/install.md](../install.md) has the steps.
2. From the app, over the USB-C cable, once the radio runs OpenPMR (Linux for now): "Update the radio" backs up, writes, checks and restarts.
3. From the command line: `pmr171 fw update FW-NEW.bin`.

After the first install over the stock firmware, turn the radio off and on once before you use it.

## Going back to stock

OpenPMR never writes the part of the radio's memory where the stock firmware keeps your channels and settings, or the chip that holds your calibration, and never touches the bootloader. To go back, put your stock `FW-NEW.bin` on the stick and install it the same way ([docs/install.md](../install.md)). I did this on my own radio on 7 Dec 2026, checked byte for byte against the radio's original backup; it hasn't been repeated on test.11. If the radio won't start at all, the debug port route is in the [README](../../README.md#recovery-and-development-swd).

## Report a problem

Send a photo of the screen, what you did and what happened, the firmware name from the radio's About page, and the radio model and hardware version. Use a GitHub issue, the Facebook group, or the SimpleX group.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

## Thanks

Thank you to Aram (aramder) for the public [PMR-171 teardown](https://aramd.net/PMR-171-Teardown/), which named the main chips and signal paths on the board, and for the transmit findings from their own radio on 15 Dec 2026.

GPLv3 or later ([LICENSE](../../LICENSE)). The firmware code is in [picocryptfan/pmr171-uhsdr](https://github.com/picocryptfan/pmr171-uhsdr).

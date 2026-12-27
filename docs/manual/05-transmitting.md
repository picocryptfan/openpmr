# 5. Transmitting

Only your own settings restrict where the radio transmits: TX lock and the TX range. The protections in [chapter 6](06-protections.md) are always on. <!-- TX -->

All of this is built to transmit and has been tried on two radios. On 16 Dec 2026, a build after test.11 went out in FM and CW on every HF band from 160 m to 10 m on the first (What has been tried, below). The second keyed on HF on test.11 into a 50 ohm dummy load, without an outside wattmeter (issue #15). Treat your first key-up as the test. <!-- TX -->

## TX lock

With TX lock on, the radio won't transmit. The screen says "TX lock is on" when a key-up is refused.

- Settings › Transmit › TX lock, or hold PA on the main screen to switch it on or off.
- It is refused while the radio is transmitting. Change it between transmissions.
- It is off by default in a release. Test builds start with it on when no setting is saved. See [chapter 1](01-before-you-start.md).

<!-- TX -->
<!-- source: docs/tester-guide.md, docs/public/release-notes-test11.md, firmware/txrefuse/txrefuse.c -->

## TX range and region

The TX range has three choices, in Settings › Transmit and the PA key's Power panel:

| Choice | What it covers |
|---|---|
| Filters (the default) | What the radio's filters and power amplifier cover. |
| Regional | The selected region's bands, inside what the filters cover. |
| Wide open | Skips the filters' bound. |

Region (Settings › Transmit) is not set, IARU 1, IARU 2, IARU 3, Canada or United States. With Regional chosen and no region set, a key-up says "TX off: pick a region first". Custom regions are coming (README), and aren't built.

Which region to pick: Canada and the United States have their own. IARU 1 is Europe, Africa, the Middle East, Turkey, Russia, Central Asia and Mongolia. IARU 2 is the rest of the Americas, with Greenland and Hawaii. IARU 3 is the rest of Asia, with Iran, Australia and the Pacific islands.

60 m with Regional and Canada or the United States: the band from 5351.5 to 5366.5 kHz, and four channels. For voice on a channel, set USB and the dial to exactly 5330.5, 5346.5, 5371.5 or 5403.5 kHz. Data modes work in the band, with the dial from 5354.5 to 5363.5 kHz (FT8's 5357 is inside), and not on the channels. In the United States the limit from 5351.5 to 5366.5 kHz is 9.15 W ERP, and the radio doesn't hold its power to it. AM is refused on 60 m there: it is wider than the 2.8 kHz a signal may have. <!-- TX -->

The refusals read "TX off: outside the filters", "TX off: outside your TX range", "TX off: outside wide open" and "TX off: unknown TX range". The SWR trip and every other protection hold in all three choices. <!-- TX -->

On 10 m (28.0 to 29.7 MHz) and 6 m (50.0 to 54.0 MHz) the radio can send stray signals away from your frequency, so a key-up there is refused, in any mode, with "TX off: stray signals, 10/6/2 m". Settings › Transmit › 10 m and 6 m TX allows it, for a dummy load or tests; it is off by default, until a later build fixes the signals. 2 m (144 to 148 MHz) is refused with the same words, and that row doesn't change it. With split or XIT, the frequency that would go out counts, and with a transverter the one that leaves the radio, not the one on the dial. <!-- TX -->

Gap: the outer limits of Wide open ("TX off: outside wide open") aren't given in the sources for this draft.

<!-- source: docs/settings-app.md §1, firmware/txpolicy/txpolicy.c, firmware/txrefuse/txrefuse.c, README.md -->

4 m (70.0 to 70.5 MHz) shows in the BAND list when the region is ITU Region 1. Filters and Regional don't transmit there yet: its power, its SWR reading and which antenna socket it uses have not been measured on a radio.

## Power

- The power is a step from 1 to 30. The stock firmware sets 1 to 25, and step 25 is its full drive. Steps 26 to 30 are ours, and they show red wherever the step is shown (the main screen, the PA key's Power panel, Tune power). Set it in the PA key's Power panel: Settings › Transmit has no row for it. The panel and Tune power offer steps up to the radio's top for the mode: 30, or 25 in FM and on the board variants that stop at 25. The main screen shows "PA H" at that top and "PA L" below it.
- In AM the step or the watts you set are the peak power, which loud speech reaches. The carrier is about a quarter of it, so with no speech a meter reads about 1.4 W with 5 W set. On a band whose power table you filled in, AM in watts used a quarter of your figure's drive up to test.15 and now uses all of it. Worked out from watts measured in CW at 12.0 V on a second test radio, not measured in AM: about 0.3 to 1.3 W at step 10 and 3 to 5 W at step 25, by band. Steps 26 to 30 give AM no more than step 25 does. This needs the radio's built-in power table, which only the PMR-171 with board variant 2 has, on 160 to 10 m. On other boards, and on 6 m, there is no table and AM is weak: the carrier goes out at half of the step's drive, the speech on it is quiet, and by our sums a low step gives next to nothing, and distorted. Nobody has measured AM there. 2 m and 70 cm have no table either, and don't transmit yet. Up to test.14 AM ran at step 2 whatever step was set. <!-- TX -->
- The SWR trip and the watt limit see only what the radio's meter reads. In AM with no speech the meter reads the carrier, about a quarter of the power set. For the trip to act on a high SWR that lasts, the meter has to read about 0.25 W, so under about 1 W set, or a step that gives under 1 W in CW, is too low. Under that the radio can't see a bad antenna in the pauses. SSB has the same limit in its pauses. Watt protection goes by the average, not the peaks: an AM carrier of 5 W has speech peaks of about 20 W, so a limit just over 5 W doesn't trip. Check the SWR in CW or FM before you use AM or SSB. <!-- TX -->
- On voice, FreeDV, digital sound from a computer and the radio's own FT8, FT4, JS8, SSTV, Olivia and Hellschreiber, peaks are held to within 4 % of the step's amplitude, about 7 % over its power, by a limiter that turns the sound down smoothly instead of cutting it. On RTTY and PSK short peaks may reach 1.6 times, about 2.6 times its power for that moment. USB I/Q is held to the step at every moment. <!-- TX -->
- Compressor OFF, in the SSB panel from MODE hold, works as 0: no added gain, but peaks over the limit are still turned down, whatever the mic gain. Up to test.14 OFF took the limit away too. <!-- TX -->
- FT8, FT4, JS8, SSTV, Olivia, Hellschreiber and WSPR sent by the radio itself go out whatever "TX audio from" is set to: the radio makes their sound, and the microphone, the line in and the computer stay out of it. If a program or the app keys the radio while one of these sends is on the air, the rest of that transmission is silent unless "TX audio from" is on USB audio. The screen doesn't say so: key again to talk. In test.15 and before, these sends needed "TX audio from" on USB audio. Tested on a computer, not on a radio. <!-- TX -->
- An SSTV picture armed in the app waits up to 60 seconds for you to transmit, then it is dropped. The radio's own screen doesn't show that one is armed. The next key-up in USB or LSB sends the picture in place of your voice, whether it comes from PTT, the app or a program, or from VOX when "TX audio from" is on USB audio. After the picture, the rest of that transmission is silent: let go, then press again to talk. A KEYER clip and TUNE go out as they are and leave the picture armed. A picture armed while you are transmitting changes nothing in that transmission and waits for the next one. Tested on a computer, not on a radio. <!-- TX -->
- The compressor is for voice and for sound from a computer. FT8, FT4, JS8, SSTV, Olivia, Hellschreiber and WSPR sent by the radio itself go out at the power you set, whatever the compressor is set to. Tested on a computer, not on a radio. <!-- TX -->
- In plain DIGI (`DIGU` or `DIGL`; a program sees DIG-U and DIG-L) the radio sends the computer's sound over USB, on the side you picked, and never the microphone, also with "TX audio from" on mic, the setting a new radio starts with. Your setting stays as it is, and the microphone is back as soon as you leave DIGI. With "TX audio from" on line in or USB I/Q, DIGI sends that. If you key DIGI with the microphone's button and no program plays sound to the radio, it sends silence, and after the over the screen says "DIGI sends the PC's sound / No sound came over USB". The TX timer runs as in any other mode. FreeDV still takes the microphone when the setting is on mic. Whatever the source, DIGI has a fixed gain: the compressor, the TX bass, treble and EQ and the voice limit don't touch it. A tone from the computer at half of full scale or louder (-6 dBFS) gives the power you set, never more; quieter sound gives less. TUNE sends the same carrier as in USB. Up to test.15 plain DIGI keyed the radio and sent nothing. Tested on a computer, not on a radio. <!-- TX -->
- Steps are not watts, and the watts at a step differ by band and mode (What has been tried, below). The radio's own meter reads far off (see the next heading).
- Tune power (Settings › Transmit, and the Power panel) is the power of the tune carrier. It is kept as a step, 30 down to 1, or "as TX power", and shown as about what that step gives on the band you are on: "~3W". On another band the same step gives other watts, so look at it again after a band change. A band with no power table shows "step 6, not measured".
- Power is set in watts, from 0.1 to 20 W, where the radio has a power table for the band. Turn the Power row of the PA key's Power panel: it stops at 0.1, 0.2, 0.3, 0.5, 0.7, 1, 1.5, 2, 3, 4, 5, 6, 8, 10, 12, 15 and 20 W. On 17 m it passes over 0.5 to 3 W, where a stray signal at half the frequency was seen (#411). A new radio starts at 5 W. Settings › Transmit has the same power in Power in watts, by 0.5 W a turn. Built, not seen on a radio. <!-- TX -->
- On 17 m and 12 m the radio sends a signal at half your frequency over a small range of power (#411). A steady carrier now stays out of that range. In CW, FM, RTTY, plain DIGI and the radio's own digital sends (FT8, FT4, JS8, Olivia, Hellschreiber, a WSPR beacon, APRS, SSTV), a power inside it goes down to its lower edge, about 0.35 W on 17 m and 0.3 W on 12 m. In CW that is steps 9 and 10 on 17 m, up to about 4 W on a 12.0 V supply, and step 9 on 12 m, up to about 2 W. At 13.8 V the same steps give more. Each mode is judged by the drive it really gives, so the steps differ: 8 and 9 for RTTY, and 10 to 12 on 17 m or 10 and 11 on 12 m for FM. FT8 and the others in USB have 8 to 10 on 17 m and 8 and 9 on 12 m. The TX compressor's setting changes none of these. TUNE follows the mode you are in: steps 8 to 10 on 17 m and 8 and 9 on 12 m in USB and LSB, and in CW, FM and RTTY the steps those modes have. The screen shows the power in use first and the one you set in brackets: "0.4W (1)", or step "8 (9)". When the supply, read while you transmit on 17 m, stays over 13.6 V for a third of a second, the power you set comes back, in steps of 1 dB or less, in under a second and a half. That happens once in a transmission: if the supply then falls, the lower power is back at once and stays until you stop. On 12 m no supply brings it back yet. The radio never sends more than you set. <!-- TX -->
  - SSB and AM are not covered. Voice peaks pass through that range at any power above it, and a steady tone in USB gave the same signal as CW. A 13.8 V supply is what helps there: the worst points, read in CW, all passed at 13.8 V. PSK31 (its TUNE too), FreeDV and a computer's sound in USB or LSB aren't covered either, nor are the SWR sweep and the radio's own tuner, which on 17 m tunes at step 10, inside the range.
  - In the next build, 10 m has such a range from 29.0 to 29.7 MHz, near full power: CW steps 13 to 19, from about 5 to 14 W on a 12.0 V supply and up to 15 W at 13.8 V. A steady carrier set inside it goes out at about 3 to 5 W, and the screen says "4.8W (10)". No supply brings it back, since a higher one only moves the signal to a slightly higher power. To get more, move below 29.0 MHz, or set 20 W. FM has steps 14 to 22, RTTY 11 to 18, and FT8 and TUNE in USB 12 to 19. The outside tuner's carrier goes out at about 5 W there instead of 7 W. When you tune over 29.0 MHz while transmitting, the power goes down, and it stays down until you stop. Tried on one radio with CW, into a dummy load; the rest is tested on a computer.
  - Powers under the range are left alone. At 10 to 20 mW the signal was over the limit too, read on 15 and 10 m, and this doesn't make it better.
  - It works only on a PMR-171 with board variant 2 on power range 1 (the stock's 5 W choice), the one radio this was measured on, at 12.0 V and over. Under 12.0 V nothing was measured, and the range is kept as it is at 12.0 V.
  - The radio's own tuner, the outside tuner's carrier and the SWR sweep keep their own steps, because the radio's meter can't read an SWR at so little power. On 17 m the tuner's step on power range 1 is step 10, inside the range. The outside tuner's carrier can be inside it too. Tested on a computer.
  - Tuning an outside tuner with plain TUNE: in USB on 17 m, steps 8 to 10 now give only about 0.3 W, and on 12 m steps 8 and 9 do. Whether a tuner matches on that little isn't known. Set step 11 or more on 17 m (about 5 W) and step 10 or more on 12 m (about 2.6 W) first. In FM take step 13 on 17 m and 12 on 12 m. These are our own sums from the watts table, for power range 1, not read on a radio.
- The main screen, the Power panel, the channel editor and Settings use the same words. "5W" is the power set, "15W MAX" the most this band gives when you set more (Settings adds the figure you set: "15W MAX (20)"), "~3W" about what a saved step gives here, "5W (10)" 5 W in use while a protection holds back the 10 W you set, and "5W, no TX" a power this band and mode refuse. "step 5, not measured" means the band has no power table, so it stays in steps: 6 m, VHF, UHF and 27 MHz, and board variants nobody has measured. The main screen has less room and shows that step as "PA L 5". When its top line is full the AGC's word gives its place to the power, and "about 5W" is shortened to "~5W". With no room even then the power is left out: look in the Power panel.
- "about 5W" means the watts are a guess: between the bands, or on a band not measured at your power range. On power range 1 every band from 160 to 10 m is measured. On range 0, 60, 30, 15, 12 and 10 m aren't. The app says "about" too.
- To go on in steps, set Power set by (Settings › Transmit) to Steps. It changes what the knob sets and what the screens show, not the power in use.
- The power you set is the power you get, down to 0.1 W or step 1. When it is too low for the radio's meter, one line says so as you set it: "Under 0.9 W: no SWR trip or auto tune" or "Under 5.0 W: no auto tune". The figures depend on the band and on your radio. Under the first one the radio can't see a bad antenna, so check the SWR with more power first. The radio's own tune keeps its own power, whatever you set. After an update from a build with the Low power row, the power stays as it was until you next set it. <!-- TX -->
- A channel keeps its own power, in watts or as a step from 1 to 30. It doesn't keep a power level or DCS. In FM, or on a radio whose top is 25, a channel stored at 26 to 30 drives at 25.

Steps 26 to 30 go past the stock's full drive. Where the board's drive table allows it, each step above 25 adds drive by the same rule as the steps below it, and step 30 is 1.2 times step 25's drive. On a band where step 25 is already at the table's cap they add nothing. On the other board variants the radio holds the step at 25 and the screen shows "PA H 25 (30)" with the power marked modified. Which of these your radio does is not known from the code alone. The SWR trip, the watt protection, the PA temperature limit, the TX timer, TX lock and TX range read no step, so they hold at 26 to 30 as at any other. The stock's CAT apps set power with command 0x28 (0 to 100), and that reaches steps 1 to 25 only, so an app can't put the radio in the red steps by mistake; set 26 to 30 on the radio or in the OpenPMR app. They have been measured on one radio only, on 40 m and 20 m, with an FM carrier at 13.8 V, before FM was held at 25: 23.3 W on 40 m and 18.9 W on 20 m at step 30, against 20.0 and 18.1 W at step 25, with every harmonic at least 45 dB below the carrier. On other bands, and in the modes that have these steps now, they are untested. They wait on a harmonics check before 1.0. <!-- TX -->

Power range 1 now runs to step 25, the stock's full drive, as range 0 does (new in test.13). Before, a radio on range 1 stopped rising at step 12. Read this before you update: a range 1 radio left at step 13 to 25, a channel stored with such a step, or a tune set to "as TX power" gets the higher power at the first key-up. On 16 Dec 2026, FM into a tuned antenna on a test radio, the watt meter read 1.8 W at step 12 and 23 W at step 25 on 40 m, and 2 W and 22 W on 20 m (`docs/reports/power-steps-16dec.md`). Before your first key-up after this update, set the power step low, and use a load and a supply good for full power. Not tried on the radio. <!-- TX -->

New in test.13: a per-unit power table that turns a figure in watts into a drive step (pull request #53), one power setting in watts from that table (pull request #66), and 80 m held to about 20 W at the top step (pull request #50). <!-- TX -->

<!-- source: development/hidden-settings.md, docs/public/release-notes-test11.md, README.md, pull request #53 -->

## Power meter scale

The watts the radio shows come from a curve measured on one PMR-171, where they were within -5 to +6 % of an outside meter from 1 W up, on nine bands. It isn't checked on a second radio, so yours may differ. In test.11 the reading was far too low: 23 to 25 W on an outside meter showed as about 1 W. A scale you set for test.11 isn't kept, because it would multiply the new curve. The watt limit takes the larger of the shown watts and 14.12 times the stock's own reading (the stock firmware's own factor), so a scale set too high can make it act sooner, never later (`firmware/meters/meters.h`, `METERS_LIMIT_X100`). The scale never changes the SWR, so it doesn't change the SWR trip. <!-- TX -->

Power meter scale (Settings › Transmit) runs 50 to 5000 % and starts at 100. It is a trim on that curve: leave it at 100 unless an outside meter tells you otherwise. It scales the power the radio shows, and the shown watts the watt limit also reads. To set it, you need an outside wattmeter between the radio and the antenna:

1. On 40 m, in FM, with TX lock off and Power set by on Steps (Settings › Transmit), key up for 3 s at steps 5, 10, 15 and 25. Note the outside watts and the radio's reading each time.
2. Divide the outside watts by the radio's reading at each step.
3. If the four agree within 10 %, set Power meter scale to their mean times 100, to the nearest 10. 11.0 W against 10.0 W gives 110.
4. If they don't agree, leave it at 100 and report the pairs.

Don't go above what your antenna and your meter are rated for. <!-- TX -->

On test.11 a high scale had a side effect: it also lowered the floors under which the radio treats its readings as noise, so at low steps noise can read as a high SWR and trip the SWR protection, even into a good load. test.13 fixes it (pull request #30), built, not seen on a radio. <!-- TX -->

Known: the radio's SWR reads high into a good load, and on test.11 it showed none where an outside tuner's meter read 1.9. The scale doesn't change SWR. Don't rely on the radio's SWR trip yet, though it has been seen to act: on 40 and 20 m at an SWR over 3 (24 Dec 2026). In test.11, CW gave about 10 W where FM gave 23 to 25 W at the same step; test.13's CW has about the same power as FM (pull request #130). <!-- TX -->

New in test.13: the shown forward watts come from a curve measured on one PMR-171 (#198), and the power average restarts at each key-up (#163). The reflected reading has a fixed offset on HF, from what its detector reads at rest ([study](../reports/reflected-offset.md), #150). It isn't corrected yet. <!-- TX -->

<!-- source: README.md, docs/public/release-notes-test11.md -->

## How wide FM goes

The FM deviation setting, 2.5 or 5 kHz, is the most your signal moves: voice, sound over USB, a sub-tone, the tone burst and packets together stay inside it, whatever the mic gain and compressor are set to. Test.14 and before let loud speech past it. The exception is your voice from the microphone in narrow FM from 28 MHz up: another chip makes that FM, and whether it holds the limit is not known. By reading the code, your mic gain, EQ, compressor and the tone burst don't reach that chip either, while the sub-tone does. Worked out on a computer, not yet measured on a radio. <!-- TX -->

## Your first key-up

Never key up without an antenna or a dummy load connected. A dummy load rated for the power is the safest load for your first test. Use an antenna matched for the band, a clear frequency, and be ready to stop. <!-- TX -->

On test.13: <!-- TX -->

- Narrow FM on 10 m follows the power you set, from the microphone too, since #318. Tested on a computer, not on a radio, so have an antenna and a meter ready for the first key-up there. Up to test.15 your voice from the microphone put out about 15 W or more at any step there: 14.3 W at steps 1 and 5 and 16 W at step 25 on 28.500 MHz, measured by @aramder. The heat guard's lower step did nothing for it either. <!-- TX -->
- On 10 m, in any mode, the radio can also send weaker signals far from your frequency ([known issues](../known-issues.md), 4). In CW on 28.0 MHz at 12.0 V the one at half the frequency came at steps 8 to 9 and 13 to 14, and narrow FM now goes the same way as the other modes. On 6 m it sends some too. This build refuses TX on both unless you allow it: see TX range and region, above. <!-- TX -->
- Voice in narrow FM on 6 m still goes out by a chip of its own, which gives a few watts at any step. The watts shown on 6 m haven't been checked against an outside meter. <!-- TX -->
- The radio's own tuner refuses a tune in FM at 2.5 kHz deviation on 6 m, the band where that voice goes by its own chip. <!-- TX -->
- From test.15, packets, APRS beacons, sound over USB, line in and voice keyer clips in FM at 2.5 kHz deviation on 10 m and 6 m follow the power step, as other modes do. <!-- TX -->
- Holding keys 1 to 4, on the radio or on the app's front panel, starts that key's A-CALL slot, which can transmit. Don't hold them unless you mean to send. <!-- TX -->

1. In Settings › Transmit set Power set by to Steps, and in the PA key's Power panel set the power step to 1, set Tune power (Settings › Transmit) to step 1 (not "as TX power"), and switch the TX timer on at 40 to 60 s. Then turn TX lock off. On test.15 and older, step 1 is not low power in narrow FM from the microphone on 10 m: a first key-up there can be about 15 W. <!-- TX -->
2. Key up with PTT first, on a band your antenna matches. Watch the red power bar and your SWR meter. <!-- TX -->
3. Step the power up slowly. HF only. No step above what your antenna and meter are rated for. <!-- TX -->

Report the band, frequency, mode, power step and what your outside meters read.

<!-- source: docs/tester-guide.md, README.md, docs/reports/power-steps-16dec.md, issue #15, pull requests #36, #98, #81 -->

## Ways to key up

PTT on the mic, CAT and the app's Hold to transmit all key up through the same TX rules and protections. So do the other things that can key the radio on their own: VOX, when the TX audio source is USB audio (any sound from the PC over the VOX level keys it, notification sounds too: `firmware/vox/vox.h`), the CW beacon (sent by the typed-CW sender, `pmr171_cwtext_glue.c`), the APRS beacon, and the frames a link or a KISS TNC sends on FM at 1200 baud (`pmr171_aprs_glue.c`). The APRS beacon turns itself off when one of its own beacons trips a protection or the TX timer, is refused (by Crypt too, when it can't seal the beacon), or has TX drop under it: the APRS screen's beacon line says why, and nothing more is sent until you set APRS BEACON to an interval again. A CAT TX-off command or the Bluetooth mic's release during a beacon counts as TX dropping, so it turns the beacon off too. If the radio restarts during one of its own beacons (its stall guard or watchdog, for example), the beacon is off after the restart, the line says "Restarted in TX", and the setting is saved as off. A restart at any other time leaves the setting as it was, and so does one after the radio's memory lost its power. A trip or refused key-up from anything else (the mic, CAT, an app, TUNE), or a trip between beacons, leaves it on. JS8's automatic replies stop the same way when one of their own replies trips, is refused or has TX drop under it (a CAT TX-off command or the Bluetooth mic's release during a reply too), and a reply on the air stops with them; after a restart they are always off. Other key-ups and the app's own JS8 sends leave them on. The JS8 screen's bottom line says why when it isn't showing the selected message's full text, and they answer nothing until the app turns them on again (`pmr171_js8_glue.c`). Keep VOX off and the beacons off unless you mean to transmit. VOX has [its own section](#vox). A CAT frequency change while keyed doesn't move the transmit frequency. A CAT key-up ends when the link it came on goes: the USB cable pulled or the host suspending it, the app's link dropping, or the Bluetooth module disconnecting. A key-up that came on another link stays. A CAT key-up over USB, by the FT-817 command set (programs set up for an FT-817) or the PMR-171's own CAT (Hamlib's PMR-171 model), also ends 120 s after the computer's last CAT byte, once a byte has come 10 s or more into that key-up; bytes in its first 10 s, such as the TX status read Hamlib sends right after keying, don't count. With the TX timer on (40 to 60 s, 60 s by default), the TX timer always ends a CAT key-up first, as this rule's earliest end is 130 s in. With the TX timer off, the rule ends a CAT key-up 120 s after the last CAT byte that came 10 s or more after the key-up, and the radio shows "TX off: no CAT poll for 120 s": a program that polls while keyed must then poll at least every 120 s, and a key-up whose program sends nothing after its first 10 s holds until the program unkeys, its port closes (DTR falls) or the USB link goes. Each PTT on, a second one while keyed included, starts its own 10 s. A protection trip, the TX timer's included, ends the CAT key-up there, so the rule never ends a later key-up from the mic or anything else. A program that sends nothing while keyed, such as fldigi, isn't cut: the TX timer ends its key-up. That end locks VOX too, as a CAT TX-off does. The serial port has no line state to watch, so a key-up that came on it doesn't end when the cable goes (merged since test.11, tested on a computer; pull request #162). PTT by the virtual RTS line is off by default and goes through the same rules. Leave it off unless you need it: with it on, a program on the computer that raises the RTS line keys the radio, and some programs raise it as soon as they open the USB port. The wired mic PTT is read. <!-- TX -->

A key-up that is refused says why, with a TX mark on the main screen. A refused key-up keeps its first reason. <!-- TX -->

<!-- source: README.md, docs/public/release-notes-test11.md -->

## VOX

**First, keep the computer's own sounds off the radio's sound device.** With VOX on and TX audio from USB, or in plain DIGI also with TX audio from mic, whatever the computer plays there keys the radio and goes out on the air: a notification, a video, a call. Make another device the computer's default output, and pick the radio's only inside your radio program: <!-- TX -->

- **Linux:** open the desktop's sound settings and pick your speakers or headphones as the output device. In a terminal, on PipeWire or PulseAudio, `pactl list short sinks` lists the devices and `pactl set-default-sink NAME` picks the default. <!-- TX -->
- **Windows:** open Settings › System › Sound and pick your speakers or headphones as the output device. <!-- TX -->
- **Then, on both:** in your radio program's audio settings, pick the radio's USB audio as its output. Look at the computer's default output again after you plug the radio in, as a computer may switch to a new device. If the computer has no other output, turn its notification sounds off. <!-- TX -->

With VOX on (Settings › Transmit) and TX audio from USB, or in plain DIGI also with TX audio from mic, any sound from the computer over the VOX level keys the radio, notification sounds too. The radio unkeys about half a second after the sound stops. VOX is off by default. In earlier test builds it didn't work: in receive the radio never saw the computer's sound. It does now, tested on a computer, not yet on a radio. <!-- TX -->

If your program keys the radio itself, by CAT or the RTS line, keep VOX off. With both on, the end of the program's first transmission locks VOX. <!-- TX -->

What to expect: <!-- TX -->

- It takes about 60 ms of sound within 150 ms to key, so a single click doesn't. A steady send loses that much at its start, and what plays while the radio switches to transmit. Some notification sounds last long enough to key. <!-- TX -->
- When the radio starts, when USB comes back, when the mic, the front panel, TUNE or one of the radio's own sends (FT8, a beacon) ends a transmission, when the TX timer or a protection ends one that a CAT program or the app started, and when you change to a mode or TX audio source that sends the computer's sound, VOX waits until the sound has been quiet for 3 seconds in a row. Quiet just before counts too. A send begun during that wait isn't transmitted, and the screen says once "VOX waits for 3 s of quiet". A program that pauses for 3 seconds and then plays again does key the radio. <!-- TX -->
- A CAT program's TX-off, letting go of the app's Hold to transmit, or stopping a send from the app (FT8, JS8 or typed CW, for example) locks VOX if the radio is transmitting, or if VOX itself was transmitting within the last 10 seconds; at any other time it changes nothing. The 10 seconds are there because a stop may land in a pause between two words. Once locked, VOX doesn't key, whatever the computer plays. The screen says "VOX locked": turn VOX off, then on. <!-- TX -->
- Each of these messages shows once, for 1 second. After that, open Settings › Transmit: while VOX is locked, its row reads "on, locked". <!-- TX -->
- When a VOX key-up is refused, or its transmission is ended by a protection, the TX timer or a stop command, VOX is locked the same way, and quiet doesn't open it. With TX lock on, or on a frequency your settings don't let you transmit on, it says "TX is off: VOX locked". Fix that first. <!-- TX -->
- A restart that cut any transmission short, whatever keyed it, locks VOX the same way, and further restarts keep the lock. The lock is gone if the radio's memory loses its power or after a firmware update by the serial port. Then only the 3 seconds of quiet hold VOX. <!-- TX -->
- With the TX timer off or at 5 or 10 min, VOX stops after 3 minutes of sending, and waits for 3 seconds of quiet. A gap of 1.5 seconds or more starts the 3 minutes again; shorter ones count as sending. The screen says "VOX stopped after 3 min". A single send longer than that is cut. <!-- TX -->
- In CW, RTTY and PSK the radio doesn't send the computer's sound, so VOX doesn't key there (RTTY with the USB IQ source is the exception). When there is sound that would have keyed, the screen says once "No VOX in CW, RTTY or PSK". <!-- TX -->

### Set the VOX level

Do this once for each computer, and again when you change the program or its sound output. TX lock keeps the radio from transmitting while you try. <!-- TX -->

1. Stop all sound on the computer and turn TX lock on. Pick the mode you will send in (not CW, RTTY or PSK). Set TX audio to USB and VOX level to 10, wait 3 seconds, then turn VOX on. <!-- TX -->
2. Play your program's transmit sound. If VOX hears it, the screen says "TX is off: VOX locked". If it says nothing, raise the program's own output level or lower the VOX level. <!-- TX -->
3. Turn VOX off, then on. Do that after each try that locked it. <!-- TX -->
4. Play the sounds that must not key the radio, such as a notification. If one locks VOX, it still reaches the radio: send it to another sound device as above, turn it off in the computer's settings, or raise the VOX level and repeat step 2. <!-- TX -->
5. Stop all sound on the computer. Then turn VOX off, TX lock off, and VOX on. With the sound still playing, VOX on would key the radio at once. <!-- TX -->

The level is the sound's peak as a share of full scale: at 10, a peak over 10 % keys. At 100 nothing does. <!-- TX -->

Don't count on the computer's volume slider, or its mute. The radio offers the computer a USB volume control, and its value doesn't change what VOX hears or what is transmitted. On a computer that leaves the volume to that control, a notification keys the radio at full level however low the slider is. Which computers do that is not known, so try it in step 4 with the slider low. <!-- TX -->

## CW keying

After you press the key, the radio takes about 0.16 seconds to get its carrier up. That figure is from the waits in the code, not from a measurement. What you key in that time is kept and sent once the carrier is there. The whole transmission goes out about 0.16 seconds after your hand, every element whole, with your own spacing. This holds for a straight key and for paddles, and for a press while the radio returns to receive. <!-- TX -->

The CW delay you set (CW, TX-to-RX delay) counts from your last element, not from the radio's. The radio returns to receive when that delay is over and your last element has gone out. A space between words that is longer than both gives you receive between words. The space on the air can then differ from yours by up to about 0.04 seconds. <!-- TX -->

If the radio's tuner has to move a relay first, the transmission is late by that wait as well: up to about 1.2 seconds in all, so the carrier can go on that long after your hand stops. After such a wait the CW delay counts from the last element sent, and the next space you leave can go out shorter by the relay's wait. If you change band or VFO during the wait, what you keyed is dropped. It is also dropped if the radio can't transmit within about 1.4 seconds. The screen then says "TX off: busy, press again". <!-- TX -->

When a key-up is refused, or a protection or an app ends it, nothing you keyed before that is sent later. Press again. <!-- TX -->

The radio makes no sidetone in CW for now. If you listen to yourself on a second receiver, you hear your keying 0.16 seconds late, and paddles are hard to time by that sound. A keyer with its own tone gets around it. All of this came after test.11 and has been tested on a computer, not yet on the radio. <!-- TX -->

## The tune carrier

PTT here is the mic's PTT or the front panel's PTT key: they do the same. The panel's key is read about as fast as the radio's other keys, so a very short tap on it may do nothing. If you hold both, the radio takes it as let go when both are up. <!-- TX -->

Press PTT to stop anything the radio is sending by itself: FT8, FT4, JS8, Olivia, Hellschreiber, APRS, SSTV, CW, RTTY or PSK text, the CW beacon, A-CALL or a KEYER clip. It ends the whole send, also between two frames or calls. That press doesn't transmit, and the screen says "stopped: let go, then press to talk", until you press a key or talk. Let go, then press again to talk. A paddle in CW, and PTT from CAT or the app, stop the send and transmit at once. <!-- TX -->

A KISS frame still waiting for a clear channel isn't stopped: your press talks, and the frame goes out afterwards.

PTT stops TUNE, a tune and the SWR sweep the same way: let go, then press again to talk. PTT from a program (CAT, an FT-817 program, or RTS when you turned that on) stops a send too, and then the program is on the air, not you. Over TUNE, a tune or the sweep it does the same, and so does PTT from the app. If a check refuses that key-up, or it isn't on the air within a second, the radio drops the program's PTT and the program has to ask again.

PTT off from a program or the app ends TUNE, a tune and the SWR sweep too, whoever started them, and nothing transmits after it. Some programs send PTT off by themselves: JS8Call does when it disconnects from the radio. That ends your tune as well, so start it again with TUNE. <!-- TX -->

In RTTY and PSK, letting go of PTT ends TX, even while a keyer button's text is going out. PSK sends its closing tone first, a little over a second; let go in the first second or so and there is none. Text not sent when you let go is dropped. With a paddle or a keyer button there's nothing to let go: TX ends by itself when all the text is sent and you've keyed nothing for the break delay, or for a word gap and a half at your keyer speed if that's longer. Letters you key during the closing tone aren't lost: they go out right after it. To talk again during the closing tone, press PTT and hold it: you're on the air again when the tone ends.

Holding `.` no longer sends a carrier. Holding TUNE starts a tune, which does: see the next section. The dial doesn't move while a carrier is up. A tune and the sweep key more than once, and between two key-ups the knob, the app's knob and the satellite page can still move it, so leave them alone until it ends. <!-- TX -->

<!-- source: docs/tester-guide.md -->

## The radio's own tuner

A short press of TUNE switches the tuner on and off ("Tuner on", "Tuner off"). The T icon shows the state. Holding TUNE, from test.13, recalls the band's stored match if there is one (no carrier); otherwise it starts a tune at the band's tune step, or at the lowest power step when the band has none, and says which ("Tuning at tune step: TUNE stops" or "Tuning, lowest power: TUNE stops"). Any press of TUNE stops a tune, and so does PTT off from a program or the app. With the tuner on, Auto tune at SWR, once set, starts a tune the same way after a TX that reads above that SWR, and says "Auto tune at tune step: TUNE stops" or "Auto tune, lowest power: TUNE stops". On 23 Dec 2026 a long search moved the relays on a second radio, into a 50 ohm load on 40 and 20 m (measured by @aramder). It hasn't matched an antenna yet, so on HF use an external tuner or a band your antenna already matches. Builds up to test.11 hold the tune off and say "Tune held off: relays untested". <!-- TX -->

Hold TUNE on a supply of 13.8 V or less, whichever tuner you use. <!-- TX -->

The tune step goes by the board variant and the power range, and only steps worked out from readings on that kind of radio are used. A tune is sent in CW, so the watts below are CW's. Power range 1 is the stock's 5 W setting, 0 its 20 W setting. <!-- TX -->

| PMR-171, board variant 2 | 160 m | 80 m | 40 m | 30 m | 20 m | 17 m |
|---|---|---|---|---|---|---|
| Power range 0: step (watts, by our sums) | 7 (5.2 W) | 11 (5.3 W) | 12 (4.0 W) | lowest | 12 (4.9 W) | 11 (5.0 W) |
| Power range 1: step (watts, by our sums) | 10 (2.4 W) | lowest | 13 (4.2 W) | 10 (3.4 W) | lowest | 10 (2.7 W) |

The watts are our own sums from readings on two radios: range 0's from FM readings on my meter, range 1's from CW readings by @aramder. The two meters read about 1.4 apart, mine the higher, so don't compare the rows with each other. They haven't been checked in a tune. <!-- TX -->

On the other bands, on every other board variant, and when the radio can't read its power range, the tune runs at the lowest step. That is often too little to read an SWR. The tune then ends by itself after one reading, with the tuner bypassed and "Bypassed: low power". At a step from the table it ends the same way after ten such readings in a row at its start, which may happen on 40 m on range 0, and on 160 and 17 m on range 1. Use an external tuner there. In test.13 and test.14 the tune gave about 9 to 12 W on 20 and 17 m, on both power ranges, by our own sums. No harm was seen. On those builds, use an external tuner on these two bands and don't hold TUNE there. <!-- TX -->

While heat or long sending holds the power under the tune's step, no tune starts and no relay moves. The radio says "Tune: wait, PA cooling". Wait, then hold TUNE again. An automatic tune says it once, then starts by itself after a later transmission. A tune already running ends with "Power not lowest" when the hold comes, and an automatic tune is tried again after a later transmission. On a band whose power table you filled in, the tune runs at the tune step too, whatever power you set. Where that step gives more than your Watt protection by your table, the tune runs at the Watt protection's figure instead. Tested on a computer. <!-- TX -->

For an outside automatic tuner, set Hold TUNE in Settings › Radio to "Outside tuner" and switch the radio's own tuner off. Holding TUNE then sends a steady CW carrier while you hold it, for 3 s at most, so the outside tuner can match. The carrier is about 7 W: the same drive as 7 W set in watts in CW. Some outside tuners need 5 W or more to work. The carrier never goes over the power you set, so set 7 W or more, or a step that gives as much. It never goes over Watt protection either. When one of them holds it under 5.5 W, the screen says so as it starts: "Tune at 5W: set 7W or more" or "Tune at 5W: see Watt protection". "Tune at 3W: PA cooling" means the power is held down because the PA is hot or has been sending for long. For those 3 s the SWR trip acts only above 10; everything else that stops or refuses TX stays as it is. Let go and the carrier ends. The line then says "Tune 5 W: SWR 1.4", with the watts the radio's own meter read, or "SWR 6.0: no match, hold TUNE again". Leave 2 s between tries. The SWR is the last one read before the carrier ended. After three tries in a row without a match, the next one waits 30 s. "SWR not read" means the meter read too little forward power to tell: it isn't counted as a try. Letting go before an SWR was read is. <!-- TX -->

It works from 160 m to 10 m on a radio with board variant 2, on both power ranges, by the radio's built-in power table. That table comes from readings on two radios, and some bands are worked out from others, so the watts on your radio can differ. On a band whose power table you have filled in, your figures are used instead. On 10 m, switch on "10 m and 6 m TX" first. Anywhere else nothing is sent, and the screen says so, as in "No 7 W step known on 6 m: set the power and key CW". <!-- TX -->

The app's Tune button does the same: one click sends up to 3 s, and Stop ends it. So does a CAT program's long TUNE. With "Radio's tuner", the default, or with the radio's own tuner on, holding TUNE works as described above. Tested on a computer, not on the radio yet. <!-- TX -->

New in test.13, built: the tuner's bypass and sides follow the stock's wanted positions, not its latched copy (pull request #124); the relays driven in the radio's image (#113, in #133); tuning at the band's tune step (#133), by the TX frequency, with no key-up while a relay moves (#104, in #175); a tune's time stop keeping its best set (#138); auto tune starting only from a reading of at least 0.25 W forward (#135) and from SWR readings that stay high, not from one (#168); auto tune at SWR 2.0 by default, so a short TUNE press arms it, and never after a transmission keyed by CAT, the app, a digital mode or the beacon (a computer on the mic jack, keyed by its PTT line, counts as you), and the strip shows AT instead of T while auto tune is armed (#233); and the saved matches listed and cleared over the link (#115). <!-- TX -->

<!-- source: docs/tester-guide.md, README.md -->

With an outside automatic tuner, a band it hasn't matched yet may take two key-ups. The radio's SWR trip ends the first one while the tuner is still looking, after about 0.3 s on 20 m. Key again. On one radio on 24 Dec 2026, 40 and 20 m took two key-ups and 17 m took one. <!-- TX -->

## The SWR sweep's power

The sweep starts at the lowest power step. Where a point has too little power for an SWR, the sweep goes up one step at a time until it reads, and keeps that step for the rest of the sweep. On the bands with a tune step it can go up to that step, by the board variant and the power range: the table under [The radio's own tuner](#the-radios-own-tuner) has the steps and their watts. On the other bands, on every other board variant, and where a tune would go over your Watt protection, it stays at the lowest step and may show nothing. <!-- TX -->

It never goes over the step a CW transmission would use at that moment. In AM the sweep sends a plain carrier, as CW does, so it can send more than your own AM carrier, which is lower than CW's at the same step. Your own power step or your power in watts is the most it uses. A hot PA or a long time on the air holds the sweep down as well. The start says what it may use: "Up to 4 W, SWR trip 10", or "To step 13, SWR trip 10" where the watts aren't known. The top line shows the step it is on. <!-- TX -->

At the lowest step the SWR trip is off, so that a sweep can draw a bad antenna. Above it the trip is at 10:1, whatever you set: 25 readings in a row over 10 end the sweep with "SWR over 10 at 7.180: sweep ended". What it swept so far stays on the screen. <!-- TX -->

When a sweep ends, the bottom line says why: "Sweep done", or the reason it was refused or stopped, such as "TX lock is on". <!-- TX -->

If it ends with "No SWR read at step 5, 40m", nothing gave enough power for a reading. A live sweep ends by itself after one whole pass like that, with "No meter reading: sweep ended". When 5 is your own power step, raise it and sweep again. A sweep doesn't start while a tune runs: press TUNE to stop the tune first. The sweep going up in steps is tested on a computer, not yet on a radio. <!-- TX -->

## What has been tried

| What | State |
|---|---|
| FM and USB on 40 m | works, by the radio's own meter in test.9 (9 Dec 2026), and FM at step 25 on 15 Dec 2026 |
| CW | about 10 W at step 25 on an earlier build on 15 Dec 2026; with the change in test.13, 16.7, 18.7 and 15.1 W on 80, 40 and 20 m on a second radio <!-- TX --> |
| AM | measured on a bench on 25 Dec 2026, on an earlier build of test.15: a 4.4 W carrier and 14.3 W peaks at step 20 on 20 m, and a 0.28 W carrier at step 10 on 80 m. Not heard on a receiver. In test.14 and before it gave almost no power <!-- TX --> |
| SSB at full power | measured on a second test radio on 20 Dec 2026: 11.5 to 19.1 W at step 25 on nine HF bands at 12.0 V, USB with a tone; whether it goes out on the right sideband isn't checked on a receiver <!-- TX --> |
| FM and CW at step 25, 160 m to 10 m | works on a build after test.11 (16 Dec 2026), by an outside meter through an outside tuner: FM 14 to 27 W, CW 4 to 22 W. On 30 m and 15 m the tuner couldn't tune for CW, so those two CW readings may not be the radio's output <!-- TX --> |
| FM at about 3 to 5 W for 3 s through an outside automatic tuner | works on test.13 (24 Dec 2026), by the radio's own meter: 2.9 W on 40 m at step 14, 5.4 W on 20 m at step 14, 5.3 W on 17 m at step 13. On 40 and 20 m the SWR trip ended the first key-up <!-- TX --> |
| The sub-tone on 10 m from 28 MHz, DIGI | built, not checked <!-- TX --> |
| 2 m and 70 cm | refused with a reason; VHF and UHF TX come after the power meter work <!-- TX --> |
| Transmitting while hopping | refused <!-- TX --> |
| The tuner | built; its relays have moved on one radio, into a load, and it hasn't matched an antenna yet |
| FT8 sent by the radio | on a bench on 25 Dec 2026, on an earlier build: 2.5 W for 13 s at step 10 on 20 m, and it ended by itself. No station has been recorded decoding it <!-- TX --> |
| APRS and packet | on a bench on 25 Dec 2026, on an earlier build: 0.8 W at step 10. No station has been recorded decoding it <!-- TX --> |
| FT4, JS8 (from the app or the radio's own keys), WSPR, Olivia, Hellschreiber, A-CALL | built, not tried on air <!-- TX --> |

<!-- source: README.md, docs/public/release-notes-test11.md, docs/reports/power-run-16dec.md, docs/reports/tune-fm28.md, uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cat_glue.c -->

## State of each transmit feature

| Feature | State |
|---|---|
| TX lock, TX range, Region | built; whether they were seen on a radio is not known |
| Custom regions | later |
| Power as steps 1 to 25 | works in part: seen on 40 m FM, and SSB by step on nine HF bands on a second test radio; steps aren't watts |
| Power steps 26 to 30 | measured on 40 m and 20 m with a carrier; other bands and modes not tried on a radio <!-- TX --> |
| Power in watts | built, for bands whose power table you have filled in; not tried on a radio |
| Power meter scale | built; the watts come from a curve measured on one PMR-171, within -5 to +6 % of an outside meter there from 1 W up, and yours may differ |
| FM and CW on every HF ham band, 160 m to 10 m | works in part, 16 Dec 2026, by an outside meter; CW on 30 m and 15 m unclear |
| AM | works in part: measured on 20 and 80 m on a bench, on an earlier build <!-- TX --> |
| DIGI at full power | built, not measured |
| VHF and UHF TX | not yet: refused with a reason, after the power meter work |
| The radio's own tuner | built; its relays have moved on one radio, into a load, and it hasn't matched an antenna yet |
| The tune carrier | built |
| Transmitting while hopping | not yet: refused |
| A-CALL, FT8 CQ, PTT by RTS | built |

The full list of what is missing is in [chapter 10](10-what-it-doesnt-do-yet.md). <!-- TX -->

## When the start-up checks fail

- With no calibration found, or a calibration value out of range, the radio says "No calibration found: TX off" and won't transmit. A screen text reads "TX off: no calibration loaded".
- The first start after installing over stock could fail to set up OpenPMR's settings store, so TX said "TX off: no calibration loaded" and settings weren't kept. This was fixed in test.10. An install started by power-on and one by USB stick over the stock haven't been tried since. If you see it, turn the radio off and on again.
- "TX off: TX IF not known": your radio's own TX value is missing or out of range. It is never keyed on a guessed value.
- "TX off: model not known", "TX off: receive-only firmware", "TX off: V/UHF drive not known" and "TX off: meter cal not known": each says a value or the model isn't known, and the radio won't key up until it has the value.

<!-- source: docs/tester-guide.md, README.md, firmware/txrefuse/txrefuse.c, development/hidden-settings.md -->

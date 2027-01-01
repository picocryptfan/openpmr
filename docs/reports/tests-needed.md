# Tests we need, most important first

Updated 31 December 2026. This list is kept up to date: a test leaves it when it's done or when nothing waits on it any more, and the order changes when a release waits on something else. The numbers stay the same, so an old message still points to the right test.

You don't have to do them all, or in one sitting. Start at the top and stop when you like. One test done well helps more than five in a hurry.

## For a bench (@aramder's first)

| # | Test | Why we need it | What waits for it | Gear | Time |
|---|---|---|---|---|---|
| 1 | [Watts and heat on 2 m and 70 cm](#1-watts-and-heat-on-2-m-and-70-cm) | At 12.0 V test.19 has been read in FM at all four steps on 146.520, 446.000 and 449.900 MHz, and in CW up to step 9 ([the readings](vu-rows-1jan.md)). Nobody has read the CW and SSB steps over 9, FM steps 2 to 4 from 430 to 446 MHz, or anything over 12 V | the watts we tell people, and how long a key-up may last: **1.0** | attenuator or load for 20 W, power meter, analyzer, 12 to 13.8 V supply | 11 key-ups, 30 minutes |
| 2 | [SWR on HF into known loads](#2-swr-on-hf-into-known-loads) | The SWR reads 1.4 to 2.6 into a 50 ohm load. We have a better curve, and it needs a known mismatch | the SWR shown, when the SWR trip acts, the tuner: **1.0** | 2:1 and 3:1 loads, NanoVNA, power meter | 7 key-ups a band, 3 bands |
| 12 | [The tuner's two smallest coils](#12-the-tuners-two-smallest-coils) | One radio's two smallest coils do nothing. Is that one radio, or all of them? | how fine the own tuner can tune: **1.0** | test 2's bad load | 1 tune, with test 2 |
| 7 | [Stray signals on 10 m and 6 m](#7-stray-signals-on-10-m-and-6-m) | A line at half the carrier on 10 m, and one near the carrier on 6 m | both bands on by default: **1.0** if it can be solved, else after | spectrum analyzer | an evening |
| 8 | [Long sends and heat](#8-long-sends-and-heat) | WSPR sends for nearly two minutes. We want the real heat, not the radio's own sensor alone | long digital sends at more than 4 W: **1.0** | 50 W load, thermocouple on the PA | 3 long key-ups |
| 11 | [S-meter against a known signal](#11-s-meter-against-a-known-signal) | By the code ours reads 13 dB more than the stock's | the S-meter's figures: **1.0** | signal generator | receive only |
| 4 | [SWR protection on 70 cm and 2 m](#4-swr-protection-on-70-cm-and-2-m) | We've never seen the radio protect itself from a bad antenna on these bands | taking off the "experimental" mark. **1.0 doesn't wait for it**: the stock has no such protection there by its own manual, so ours is an extra | bad load, NanoVNA, probe | 8 key-ups, about an hour |
| 18 | [The packets' tones](#18-the-packets-tones) | Only if stations at a distance miss our beacons. On the bench our tones swung the signal less than a handheld's did, about 2.3 kHz against 2.9 | APRS on 2 m and 70 cm | spectrum analyzer, 40 dB attenuator | 3 packets |
| 16 | A last look at the transmit code | A second maintainer reads what changed in transmit before the tag | **1.0** itself | none | at the release candidate |

## For anyone with a PMR-171

| # | Test | Why we need it | What waits for it | Gear | Time |
|---|---|---|---|---|---|
| 17 | [APRS on 2 m or 70 cm](#17-aprs-on-2-m-or-70-cm) | One beacon was decoded on a bench, at close range (test.18, 146.520 MHz, 12.0 V). Nobody has told us of one heard at a distance | what we tell people about APRS on these bands | a digipeater or IGate in reach, or a second radio with an APRS decoder | 10 beacons, 30 minutes |
| 9 | [Voice and sideband](#9-voice-and-sideband) | Nobody has listened to our sideband on a second receiver and written down how it sounds | known issue 6: **1.0** | second receiver, microphone | 10 minutes |
| 13 | [Power on a second radio](#13-power-on-a-second-radio) | The watts are checked against a meter on one radio | true watts on every radio: **1.0** | power meter, 50 ohm load | 3 key-ups a band |
| 15 | [GPS with the older part](#15-gps-with-the-older-part) | Some radios have a cellular module with a GPS in it (Quectel MC25) in place of the plain receiver. One user's GPS came back with test.18; we'd like a few more | known on both kinds of radio: **1.0** | a radio with that part, its GPS antenna, open sky | 15 minutes, no transmitting |
| 14 | [Install and app on Windows](#14-install-and-app-on-windows) | We build on Linux and rarely see Windows | Windows files with **1.0** (Linux doesn't wait) | a Windows computer | 30 minutes, no transmitting |
| 10 | [ACC socket's PTT pin](#10-acc-sockets-ptt-pin) | Amplifiers are switched by it | a line in the manual: **1.0** | multimeter | 2 key-ups |

## Done, or not needed any more

- **3, the stock's stray signals in sideband: done** 31 December, thanks to @aramder. On 446.000 MHz the stock's strongest was +14.1 dBm, ours was +12.7 at most, so 70 cm sideband can open.
- **13 on the first radio: done** 31 December, thanks to @aramder. From 1.4 W up the watts were within 4 % on five bands and at most 11 % high on 80 m. On a 12.0 V supply, step 25 in FM gave 15.9 to 16.8 W on 30, 15 and 12 m, and 9.2 W on 80 m ([every figure](hf-watts-31dec.md)). The 50 ohm half of test 2 is done too.
- **5, the stock's SWR cut and scan: not needed.** Our sweep and our trip both work on a radio, and nothing we would change waits on the stock's times.
- **6, most power and heat on 2 m and 70 cm:** now part of test 1.
- **The first key-ups with the V/UHF switch:** users have done them on both bands. Test 1 keeps only what needs a meter.
- **Rows 8 and 9 of the tuner's sheet** (`tune-wire-bench.md`): not needed. Rows 6 and 7 go with test 2, on the same loads.

Being done on @picocryptfan's radio, so not on this list: power, tuner and SWR on 80, 40, 20 and 17 m, every receive test, and the ways to key over USB.

## Before every test

- Each key-up is your own choice. If something looks wrong, let go and tell us: that is a result too.
- Write down the firmware (About page), **the supply volts beside every watt figure**, and what was on the antenna port.
- Check the load with the NanoVNA **at the radio's end of the cable**, on the test's own frequency. Write down what it says.
- 3 seconds a key-up unless the test says otherwise, 30 seconds between them.
- Stop if the PA passes 50 °C, the supply falls under 11.5 V, or a carrier doesn't end when you let go.
- Never key into an open port.

**Making a known bad load**

- **2:1:** a T piece with two 50 ohm loads on it. Your attenuator can be one of the two. It then sees half the power.
- **2:1 to 3:1 from cable alone:** 10 to 20 m of thin coax (RG-58) with its far end shorted. The cable's own loss sets the SWR. On 70 cm about 15 m should come out near 2:1, and nearer 3:1 on 2 m. What the NanoVNA says is what counts. Anything from 1.8 to 3.2 will do.

## The tests, step by step

### 1. Watts and heat on 2 m and 70 cm

Test.18 or newer, 12.0 V, FM from the microphone, 50 ohm load or attenuator on the V/UHF port. 3 seconds each. The switch is Settings, Transmit, V/UHF transmit. No probe needed.

With test.19 or newer, where you pick the step on the Power panel:

1. FM, steps 2 to 4: 430.010, 432.500, 435.100 and 440.100 MHz, and steps 3 and 4 on 144.100 and 147.900 MHz (the rest was read on 1 January). The outside meter's watts beside the radio's own. At 430.010 and 440.100, also the strongest other line on the analyzer at step 4 (1 MHz RBW, as the stock was read). Your load has to take 15 W, or more on a higher supply.
2. The same top step at 13.8 V: 446.000 and 146.520 MHz. By our sums about 8 and 14 W.
3. CW, key down 3 seconds, at steps 12 and 15 (5 and 9 were read on one radio on 1 January; on another radio start with those): 144.300, 146.520, 430.010 and 446.000 MHz. By our sums 8 and 11 W on 2 m, and 5.5 and 7 W on 70 cm. Nobody has read SSB or CW over 5 W on 2 m or 4 W on 70 cm, so steps 12 and 15 matter most: the watts, and the strongest other line on the analyzer. Then two tones in USB at steps 9 and 15 on the same four, to see how wide the signal gets near the top.
4. Only if step 1 went well: 146.520 MHz, FM at step 4, one key-up of up to 2 minutes, with the TX timer set to 2 minutes. Write down the PA heat every 5 seconds. At 50 °C the power should go down by itself.
5. With the bench program, if you have it: nobody has read 11 of the FM chip's power settings on 2 m. On 146.520 MHz, the watts at register 0x36 = 0xFF84 to 0xFF87. The other seven, 0xFF89 to 0xFF8F, need a new bench image from us. Each one that gives a useful power becomes a step.

With test.18: "experimental" is done at four of them. Left is "full power", one reading each, at 12.0 and 13.8 V, and the long key-up.

Send us: the watts by both meters, and a photo of the last-transmission page after each key-up.

### 2. SWR on HF into known loads

FM carrier, 3 seconds, on 3.600, 7.100 and 14.200 MHz. Any build. The 50 ohm load is done.

1. 2:1 load: about 1, 2, 5 and 10 W.
2. 3:1 load, if you have one: 1, 2 and 5 W. The SWR trip may end these. The counts still tell us what we need.
3. With the same loads: rows 6 and 7 of `tune-wire-bench.md`, and test 12.

For each: true watts, the SWR on the radio's screen, both detectors' counts, and their counts at rest just before the key-up.

### 4. SWR protection on 70 cm and 2 m

What we want to know: when a third or a ninth of the power comes back, does the radio see it, and does it cut?

1. Put the good 50 ohm load on the V/UHF port. 446.000 MHz, FM.
2. Key 3 seconds at the lowest power, then once at the next level up. Note the true watts, and the forward and reflected counts.
3. Put the bad load on. Read it with the NanoVNA at 446.000 first.
4. Key the same two again. Note the same figures. If the screen says VSWR-HIGH, note how many milliseconds it took. That is a pass.
5. If the reflected count doesn't move at the lowest power, stop there and tell us.
6. The same on 146.520, with the bad load read again there.

The exact settings for the bench image are in the group's sheet (rows 13, 39 and 14). What we'd send back to you: the finished build with SWR protection set from your figures.

### 7. Stray signals on 10 m and 6 m

The findings so far are in [issue 411](https://github.com/picocryptfan/openpmr/issues/411). What is still open:

1. 29.3 to 29.7 MHz near full power, CW: which power settings keep the line at half the carrier 43 dB down, at 12.0 and 13.8 V.
2. 6 m, FM: the line near the carrier with each build we post for it.

### 8. Long sends and heat

1. A thermocouple on the PA's case or its heatsink, another on the outside of the radio.
2. Carrier into the 50 W load for 110 seconds at 5 and then 10 W on 14.100 MHz, cooling back to 30 °C between them.
3. Every 10 seconds: both temperatures, the radio's own PA reading, and the watts.
4. The same at 10 W on 3.600 MHz.

### 9. Voice and sideband

1. 7.150 MHz LSB and 14.200 MHz USB into the load, a second receiver near it.
2. Is it on the right sideband? Is the voice clear, and does it sound the same at 1 W and at 10 W?
3. A recording from the second receiver is the best answer you can send.

### 10. ACC socket's PTT pin

1. Multimeter between the ACC socket's PTT pin and ground. HF load on, lowest power.
2. Note the reading at rest and during one short key-up.
3. If it's easy, the same with the stock firmware.

### 11. S-meter against a known signal

Receive only.

1. Signal generator on the HF port, 7.100 MHz, -73 dBm. That is S9.
2. Note the S-meter in OpenPMR, with preamp and attenuator off. Then -93 and -53 dBm.
3. The same three with the stock firmware.
4. The V/UHF port, 146.520 and 446.000 MHz, FM 2.5 kHz, a 1 kHz tone at 1.5 kHz deviation: the S-meter at -73 dBm, and the lowest level at which you can still hear the tone clearly. Ours first, then the stock.
5. No signal, the port into 50 ohm: tune 146.440 to 146.560 MHz slowly. Is there a weak carrier every 40 kHz? We see them on one radio with a probe and a computer beside it, and don't know where they come from.

### 12. The tuner's two smallest coils

1. The bad load on the HF port. 14.200 MHz, about 5 W set.
2. Turn the radio's own tuner on and hold TUNE once.
3. Settings, Tuner state (read only): write down every line it shows. It names a coil that does nothing.

### 13. Power on a second radio

FM carrier, 3 seconds, 50 ohm load or a matched antenna.

1. Any HF band at 5, 10 and 20 W set: the outside meter's watts beside the radio's own. 80 m is the one we know least.
2. The same in CW on one band.
3. Tell us the board version (Apps, ABOUT, "Parts in this radio").

### 14. Install and app on Windows

1. Start the companion app from the release's folder with `start-windows.bat`. What does Windows say?
2. Connect the radio by USB. Does the app find it?
3. Settings: read them, and make a backup. Channels: the same.
4. The waterfall and the sound for ten minutes: any gaps?

### 15. GPS with the older part

For anyone whose GPS page says "No GPS data" on test.16 or older, and whose GPS worked on the stock firmware. It needs test.18.

1. GPS antenna plugged in, with a clear view of the sky. Turn the radio on.
2. Open Apps, GPS. Wait ten minutes. What does the first line say, and when did it change?
3. Is the time right, to the second, against a phone?
4. Is the grid square right? Don't send us your position: "right" or "wrong" is enough.
5. Turn the radio off and on. How long until the fix is back?

If your GPS page already shows numbers, your radio has the plain receiver. Steps 2 to 5 help there too, on any version.

### 17. APRS on 2 m or 70 cm

Does anyone decode it?

1. Set your call sign (Settings, Modes, Station call, grid) and let the GPS get a fix. Pick FM, 2.5 kHz, and your area's APRS frequency: 144.800 MHz in Europe, 144.390 MHz in North America. No map shows a beacon from another frequency.
2. Turn on Settings, Transmit, V/UHF transmit. Listen until the frequency is quiet.
3. Set APRS BEACON to its shortest interval, let one go out, and turn it off.
4. Look for your call on an APRS map site, or on the second radio. Write down yes or no, and the decoder's audio level if it gives one.
5. Do it ten times, a minute or more apart. Write down how many were seen.
6. Photograph Apps, ABOUT, last row, and send it with the numbers.
7. If none decode, send a recording of the second radio's sound.

### 18. The packets' tones

Only if the beacons of test 17 go unheard at a distance.

1. V/UHF port into the 40 dB attenuator and the analyzer. The V/UHF switch on, 146.520 MHz, FM 2.5 kHz.
2. Send a beacon, and note the deviation on the analyzer. Row B of `vu-chip-sound.md`, section 6, says what to set and what to expect.
3. With a probe on, read `pmr171_pktlast` after each packet: `run.py symbol pmr171_pktlast`.

## Sending results

Any of these is fine: a new [issue](https://github.com/picocryptfan/openpmr/issues), or a message where you got this link. A photo of the screen with a line of text is enough. Tell us the number of the test, the firmware, and what you saw. Say so if you want to be named in the release notes, or not.

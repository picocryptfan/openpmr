# Known issues

What you may meet on the way to 1.0, and what to do about it. An item that says "not confirmed" is a suspicion. Each item keeps its number from earlier lists, so gaps are things that have been fixed (the [changelog](../CHANGELOG.md) has them).

If you meet something that isn't here, [Report a problem](../README.md#report-a-problem) says what to send.

## Transmit

**4. Weaker signals away from your frequency on 10 m and 6 m, and at low power elsewhere.** The radio can send weaker signals far from where you are tuned: at a half, a third, a quarter or two thirds of your frequency, or close beside it on 6 m. Because of that, transmit on 10 m and 6 m is refused until you turn on Settings › Transmit › 10 m and 6 m TX, which is meant for a dummy load or tests. What was measured, on one radio into a dummy load: <!-- TX -->

- 10 m, CW: some power settings gave a signal less than 43 dB below the carrier (the worst, 24 dB), and it comes and goes between key-ups.
- 6 m, CW at 3.5 W: a signal at 49.950 MHz was 24.6 dB below a carrier on 50.100 MHz.
- 17 and 12 m, near 1 W at 12.0 V: a signal at half your frequency, about 26 to 37 dB below. On 17 m at 2.4 W it was 53 dB below.
- 15 m, steps 5 and 6 in CW: 26 to 38 dB under a carrier of 0.02 W or less, at every supply from 12.4 to 13.8 V. Use step 7 or more.

A 13.8 V supply helps with many of these, not all. On a PMR-171 with board variant 2 on power range 1, a steady carrier stays out of the worst power ranges on 17, 12 and 10 m (29.0 to 29.7 MHz), and goes out lower, with the screen saying so ([Transmitting](manual/05-transmitting.md#power-the-radio-holds-back-on-17-12-and-10-m)). SSB, AM, PSK31, a computer's sound, the SWR sweep, the radio's own tuner and a held TUNE for an outside tuner are not covered. A held TUNE on 17 or 12 m, or on 10 m from 29.0 to 29.7 MHz, may send the signal at half your frequency for up to 10 seconds. On 10 m from 29.0 MHz up, tune it just under 29.0 MHz instead, then go to your frequency and look at the SWR. On 12 m, on 13.8 V or less, 5 W under Settings › Radio › Outside tuner W keeps most of that carrier above the range (worked out, not yet tried). The stock firmware has a weaker signal of its own on 28.5 MHz; whether it has the others isn't known. Measured by @aramder; the figures are in [#411](https://github.com/picocryptfan/openpmr/issues/411). <!-- TX -->

With an outside tuner and plain TUNE on a supply around 12 V, set step 11 or more on 17 m and 10 or more on 12 m (13 and 12 in FM), since the steps under those now give about 0.3 W. <!-- TX -->

**31. Pairs of weaker signals close to your frequency.** A few kHz either side: on 6 m in CW at about 3.5 W, 35 to 44 dB below; on 20 m in CW, 40 dB below at 2 W and 56 dB below at 15 W. The cause isn't known. <!-- TX -->

**10. 2 m and 70 cm transmit only as an experiment.** It is off until you turn it on at the radio. All watts here are at 12 V. A full battery pack gives more, nearly twice as much on 2 m by our sums. You set the power in fixed steps: four in FM, up to about 10 W on 2 m and 7 W on 70 cm, and fifteen in SSB and CW, up to about 11 W on 2 m and 7 W on 70 cm. In SSB and CW nobody has measured the watts or the stray signals over 5 W on 2 m and 4 W on 70 cm yet. Step 1 of FM on 2 m sends next to nothing. The watts on the screen are the radio's own estimate: a user's radio showed 30 W on 2 m at 16.9 V, and no wattmeter has checked that yet. Over 25 W on 2 m, 14 W on 70 cm or a lower limit you set, FM comes down a step at a time and ends if the lowest is still over, and SSB and CW end. In CW dots a limit acts only at about twice its watts, by our sums. In SSB nothing stops short peaks. SWR protection isn't proven there: the radio watches the SWR, but the reading hasn't been checked against an outside meter, and in SSB and CW on 70 cm it rests on an estimate alone. If the radio's SWR detector reads low or has failed, it can go on sending into a bad antenna until the TX timer ends it. The stray signals from SSB on 2 m are about as strong as the stock firmware's, and a little stronger at the bottom of the band. On 70 cm they are a little weaker than the stock's strongest up to 4 W (step 9), and by our sums stronger above it. The strongest is about 100 MHz below the dial: with the dial from 430 to 435.3 MHz it falls where aircraft receive their landing guidance, so until it is measured use a dummy load there or stay low: step 9 or lower at 12 V, step 7 at 13.8 V and step 5 on a full pack at 16.8 V (the last two are worked out). FM and SSB share one power setting, and FM's lowest step there is already about 5.5 W, so look at the step after you change from FM or recall a channel. In FM from 430 to 435 MHz only one reading was made, at the lowest step, and it was the same as the stock's. Nobody has measured how fast the radio heats up at the top steps. APRS and 1200 baud packets go out in FM. One beacon was decoded by another receiver at close range on a test bench; we don't know yet how they do at a distance. Use an antenna under SWR 1.5 or a dummy load ([how to try it](manual/05-transmitting.md#2-m-and-70-cm-experimental)). <!-- TX -->

**41. The SWR sweep hasn't been compared with an analyzer.** It drew five HF bands whole on one radio. Going up further in power on a band that gives little is tested on a computer only. If a sweep has no dip where you expect one, check it with TUNE at two or three frequencies. <!-- TX -->

**5. The SWR reading is wrong at low power.** It can read 1.3 to 2.6 into a good 50 ohm load, most of all below about 3 W. The radio's own tuner already uses the right curve; the screen, the app and the trip don't yet. Part of the cause is a fixed offset on HF that isn't corrected ([study](reports/reflected-offset.md)). Trust an outside SWR meter. <!-- TX -->

**1. The power reading is from one radio's curve.** It is within -5 to +6 % of an outside meter from 1 W up on that radio. To check yours, set Power set by to Steps (Settings › Transmit), key 3 seconds each at steps 5, 10, 15 and 25, and send the pairs. <!-- TX -->

**2. Power steps don't go in even watts.** Steps 1 to 6 give little or no power on 40, 20 and 17 m, and the power flattens above about step 20. Power in watts follows each band's table where there is one. <!-- TX -->

**3. Steps 26 to 30 don't give more on every radio.** In FM on every board, and in every mode on boards other than variant 2, the radio transmits at step 25's power and the screen shows both, as in "PA H 25 (28)". <!-- TX -->

**6. SSB is distorted at low steps.** At step 10 the third-order products are 6 to 13 dB below each tone. SSB with voice hasn't been measured at full power, and which sideband goes out hasn't been checked on a receiver. <!-- TX -->

**7. At full drive on a 13.8 V or higher supply the watt limit can trip in normal use.** Seen at step 25 on 12 m (25.0 W). On 17 m at step 21 the radio's meter missed a 33 W spike. Lower the step. <!-- TX -->

**8. Heat and long-sending limits are placeholders.** Until the PA's heat has been measured, they may cut power or refuse a key-up sooner than needed. <!-- TX -->

**40. Wide FM may go over its deviation.** A steady 2200 Hz tone over USB read about 5.8 kHz where the setting is 5 (20 m, step 10, on a bench). The reading may be off by 1 kHz, so it isn't settled. <!-- TX -->

**39. The TX timer (60 s by default) cuts long sends.** The longer SSTV pictures (Martin M1, Scottie S1, PD120) and long Olivia or Hellschreiber texts take longer. Raise the timer first. <!-- TX -->

**38. 60 m in the United States.** The limit from 5351.5 to 5366.5 kHz is 9.15 W ERP, and the radio doesn't hold its power to it. Set a low enough power for your antenna. <!-- TX -->

**11. The radio's own tuner has matched only two bands on one radio.** Its quick search matched 40 and 20 m there with about 1.5 seconds of sending. On 80 m it found nothing better and left the tuner out. Other bands haven't been tried with it, and on 60, 6 and 4 m neither tuner may tune yet. An outside tuner that needs 5 W may not start on 160 m on a 13.8 V supply, where the carrier stops at about 4.4 W. It is off by default. Use an outside tuner, or a band your antenna already matches. Hold TUNE only on a supply of 13.8 V or less. With an outside automatic tuner on a band it hasn't matched, the radio's SWR trip may end the first key-up: let go and key again. <!-- TX -->

**12. A tune trips only over an SWR of 10.** Holding TUNE again and again at an SWR of 3 to 10 doesn't add up to a trip. Don't repeat TUNE into a bad load. <!-- TX -->

## Receive

**26. A deaf receiver after a crash or a long stay on the rescue screen.** The noise is low on every band and no station comes through. A restart or update doesn't help. Hold POWER for 3 seconds to switch off, then turn it on. Seen twice on one radio; the cause isn't proven. Tell us if it happens to you.

**20. Receive is not fully checked.** The S-meter isn't checked against a known signal, noise reduction hasn't been listened to, and some frequencies show birdies. Within 12 kHz of a filter edge the filter follows the radio's oscillator, not the signal.

## Digital modes

**21. Some decoders haven't read a real signal yet.** FT8, FT4, JS8, WSPR, WeFax, CW, PSK31, Olivia 8/250, NavTex, APRS, DSC on HF and SSTV (Scottie 1) have. RTTY, Hellschreiber and DSC on VHF are built and tested on made-up signals, not yet shown on the air ([chapter 7](manual/07-modes-and-apps.md#every-mode)). Of the radio's own digital sends, FT8 and a packet have been keyed on a bench, and no station has been recorded decoding one. <!-- TX -->

## The app, channels and keys

**24. The apps are Linux first.** Chromium, Chrome and Edge on Linux are what is tried; Firefox, Safari and phones are not, and the Windows builds haven't been tried. The app can't talk to a radio on the stock firmware, so the first install is by USB stick. Going back to stock from the app is built and not yet tried on a radio.

**19. Hamlib's own PMR-171 driver reads no S-meter, power or SWR.** Use the app's rigctld server with Hamlib model 2 ("NET rigctl") instead ([rigctld.md](rigctld.md)).

**18. The link can drop or a knob turn fail.** A knob turn from the app failed once, control can end during a key press sent from the app, and two link losses were seen once. The cause isn't known.

**23. The Settings screens have drawing faults,** the factory's calibration values can't be edited (your own corrections are in Settings › System), and the USB audio panel hasn't been tried with a computer.

**25. The About screen shows the board variant, not the marking on your board.** Whether your radio has a GPS or compass module isn't known; without one the GPS app says "No GPS data".

**42. In test.17 and test.18, GPS comes and goes on radios with the newer GPS part,** the cellular module that ABOUT › "Parts in this radio" names. The page may say "No fix, 14 sats", and for a second at a time the position can be far off. The radio loses characters from that part; your antenna isn't the cause. Test.19 has a change for it that nobody has tried on a radio with that part yet. In test.17 and test.18, don't let the APRS beacon use GPS: turn "GPS" off in Settings › Position and time, and type your call and 6-character grid in "Station call, grid". Radios with the older GPS receiver don't have this fault.

**16. A power step can come back stale** in a channel that an older version saved.

**15. A scan doesn't use a channel's own filter.** Until the scan ends, you hear each channel with the filter its mode last used. When the scan ends on a channel, that channel's filter comes on.

## Updating and going back

**33. Going back to an older version changes settings without saying so.** To test.15 or test.14, your settings, channels and protection limits stay, a power set in watts becomes a step that gives no more than those watts, and a few settings come back on their safe choice (the radio's own tuner off, 10 m and 6 m TX off, "TX audio from" mic instead of USB I/Q, the TX timer 60 s if longer, the compressor 0 instead of OFF). To test.13 or older, you start from the settings as they were before test.14 or later moved them, so TX lock may be off again and a cleared key back. Save a backup in the app first, and check TX lock and your settings afterwards. [The install notes](install.md) say more. <!-- TX -->

**17. "TX off: no calibration loaded" after the first install.** Turn the radio off and on. It was fixed, but a first install by USB stick over stock hasn't been checked since.

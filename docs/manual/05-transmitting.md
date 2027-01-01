# 5. Transmitting

Only your own settings restrict where the radio transmits: TX lock and the TX range. The protections in [chapter 6](06-protections.md) are always on. <!-- TX -->

The radio transmits on HF, and on 6 m once you allow it. 2 m and 70 cm (FM, SSB and CW) are an [experiment](#2-m-and-70-cm-experimental), off until you turn it on. FM and CW have been keyed on every HF ham band from 160 m to 10 m on a radio. Much of the rest is tested on a computer only, so treat your first key-up on a new mode or band as the test. <!-- TX -->

## Your first key-up

Never key up without an antenna or a dummy load connected. A dummy load rated for the power is the safest load for a first test. <!-- TX -->

1. Use an antenna matched for the band, or a dummy load, and a frequency nobody is using.
2. Check TX lock, TX range and Region (below).
3. Press PA and set Power to 2 W. If a line says "Under ... W: no SWR trip", turn up one stop. Leave the TX timer at 60 s.
4. Pick FM with MODE, so that holding PTT sends a steady carrier. Hold PTT for 2 or 3 seconds. The screen shows the power and the SWR, as in "2.0 W SWR 1.3". "SWR --" means there was too little to read.
5. If the SWR is over about 2, stop and fix the antenna or the feed line. The radio's own reading is not exact and can read high into a good load ([known issues](../known-issues.md)), so an outside meter is the one to trust.
6. Turn the power up slowly. Don't go past what your antenna and meter are rated for.

Holding keys 1 to 4 sends that key's A-CALL text on the air. Don't hold them unless you mean to send. <!-- TX -->

## TX lock

With TX lock on, the radio won't transmit, and the screen says "TX lock is on" when you try. Switch it in Settings › Transmit › TX lock, or hold PA on the main screen. You can't switch it while transmitting. It is off in a release. Test builds turn it on when no setting is saved. <!-- TX -->

## TX range and region

The TX range is in Settings › Transmit and on the PA key's Power panel.

| Choice | What it covers |
|---|---|
| Filters (the default) | What the radio's filters and power amplifier cover |
| Regional | The bands of your region, inside what the filters cover |
| Wide open | Skips the filters' limit |

Region (Settings › Transmit) is not set, IARU region 1, 2 or 3, Canada or United States. With Regional chosen and no region set, the radio says "TX off: pick a region first". IARU 1 is Europe, Africa, the Middle East, Turkey, Russia, Central Asia and Mongolia. IARU 2 is the rest of the Americas, with Greenland and Hawaii. IARU 3 is the rest of Asia, with Iran, Australia and the Pacific islands. The SWR trip and every other protection hold in all three choices. <!-- TX -->

The refusals read "TX off: outside the filters", "TX off: outside your TX range" and "TX off: outside wide open". With split or XIT on, the radio checks the frequency it would send on, not the one you listen on. With a transverter it checks the frequency that leaves the radio. <!-- TX -->

On 60 m with Regional and Canada or the United States, you get the band from 5351.5 to 5366.5 kHz and four channels. For voice on a channel, set USB and the dial to exactly 5330.5, 5346.5, 5371.5 or 5403.5 kHz. Data modes work in the band with the dial from 5354.5 to 5363.5 kHz (FT8's 5357 is inside), not on the channels. AM is refused there, since it is wider than 2.8 kHz. In the United States the limit from 5351.5 to 5366.5 kHz is 9.15 W ERP, and the radio doesn't hold its power to it. Set a low enough power for your antenna. <!-- TX -->

4 m (70.0 to 70.5 MHz) shows in the BAND list when the region is ITU Region 1. Filters and Regional don't transmit there. <!-- TX -->

### 10 m and 6 m: off until you allow them

On 10 m and 6 m the radio can send weaker signals away from your frequency. So a key-up there is refused, in any mode, with "TX off: stray signals, 10/6/2 m". Settings › Transmit › 10 m and 6 m TX allows it, for a dummy load or tests. It is off by default. <!-- TX -->

What has been measured, on one radio into a dummy load: <!-- TX -->

- At some power settings on 10 m a signal at half, a third, a quarter or two thirds of your frequency comes out, as close as 24 dB below the carrier. They come and go between key-ups.
- On 6 m in CW at 3.5 W a signal on 49.950 MHz was 24.6 dB below a carrier on 50.100 MHz.
- A supply of 13.8 V helps some of them, not all.

If you use these bands on the air, know that this is what may be going out. The figures are in [known issues](../known-issues.md) and [issue #411](https://github.com/picocryptfan/openpmr/issues/411). <!-- TX -->

### 2 m and 70 cm: experimental

FM, SSB, CW and APRS on 2 m and 70 cm are there to try, and they are off until you turn them on. No radio running OpenPMR has a record of a contact there yet. <!-- TX -->

What works once it's on, inside your TX range: <!-- TX -->

- FM from the microphone with the 2.5 kHz deviation, 144 to 148 MHz and 430 to 450 MHz. If you have set a sub-tone (CTCSS), it goes out under your voice. <!-- TX -->
- LSB and USB from the microphone, and CW, on the same frequencies. In SSB the screen shows an average, so it reads lower than your peaks. <!-- TX -->
- APRS beacons, and 1200 baud packets from a program by KISS or from the app, go out too, in FM with the 2.5 kHz deviation. On a test bench another receiver decoded one of our beacons at close range. We don't know yet how well they are heard at a distance, so if you try one, tell us either way. The screen stands still while a packet goes out, under 4 seconds. <!-- TX -->

What doesn't: AM, digital modes, FM with the 5 kHz deviation, sound from a program or the app, the voice keyer and the 1750 Hz tone burst. Each is refused, and the screen says why. <!-- TX -->

**Read this before you turn it on.** <!-- TX -->

- SWR protection isn't proven on these bands. The radio does watch the SWR and stops when it reads high, but nobody has checked that reading against an outside meter yet. The stock firmware has no SWR protection there at all. <!-- TX -->
- An SWR of 1.0 on the screen is no proof of a good antenna on these bands. If the part of the radio that reads the SWR has failed, it also shows about 1.0, and the SWR protection does not act. Check the antenna with an outside SWR meter made for the band. <!-- TX -->
- Use an antenna with an SWR under 1.5 on the frequency you try, or a dummy load made for it. <!-- TX -->
- Your radio may give more power than the one that was measured. The radio stops over 25 W on 2 m and over 14 W on 70 cm by its own estimate: in SSB and CW in about a second. In FM it goes down a step at a time first, so that can take up to about a second and a half. In CW dots the stops act late: the meter reads low there, so by our sums a radio could send about 50 W on 2 m or 30 W on 70 cm before they end it. A lower limit you set acts late too, at about twice its watts. Hold the key down once first and look at the watts. Each band has a watt limit of its own in Settings that you can set lower. In SSB the estimate goes by the average, so nothing stops short peaks: a radio with twice the power of the one measured could send peaks of about 20 W on 2 m. All of this is worked out on a computer, not measured. <!-- TX -->
- At the low steps, or if your radio gives much less power than the one measured, SSB may be too weak for the radio to see a bad antenna. <!-- TX -->
- In CW the radio judges the SWR from your dots and dashes, and takes the careful side. With the SWR trip at 3 it can stop from a true SWR of about 2.4. <!-- TX -->
- How well the radio sees a bad SWR in SSB and CW on 70 cm hasn't been measured at all. It goes by the figure it uses for FM there, which is an estimate too. <!-- TX -->
- The stray signals from SSB on 2 m are about as strong as the stock firmware's, and a little stronger at the bottom of the band. On 70 cm they are a little weaker than the stock's strongest, which was read with the dial at 446 MHz. That was read up to about 5 W on 2 m and 4 W on 70 cm (step 9), not at the steps over that. CW on 70 cm was read at step 9 and is about the same. <!-- TX -->
- **On 70 cm, SSB and CW also send a weak signal about 100 MHz below the dial, and it grows with the power.** With the dial from 430 to 435.3 MHz it falls between 330 and 335.4 MHz, which aircraft use for landing. We read 16 to 19 mW there at 4 W (step 9, 12 V). At 7 W (step 15) we expect 70 mW or more by our sums; nobody has measured it. The stock firmware sent 22 mW with the dial at 446 MHz, so outside that band; nobody has read the stock from 430 to 435.3 MHz. Until our upper steps are measured, use a dummy load there or stay low: step 9 or lower at 12 V, step 7 at 13.8 V and step 5 on a full pack at 16.8 V (the last two are worked out). FM and SSB share one power setting, and FM's lowest step there is already about 5.5 W, so look at the step after you change from FM or recall a channel. <!-- TX -->

To turn it on, open Settings › Transmit › V/UHF transmit at the radio and pick "experimental". A page asks if you are sure. Wait a second, then press ▶ on the radio itself. Any other key means no, the knob does nothing, and after 30 seconds the page goes away. It stays on when you switch the radio off and on again. Turning it off takes one press, and the app and other programs can turn it off too, never on. A backup or a reset doesn't turn it on. <!-- TX -->

#### Power steps on 2 m and 70 cm

On these bands you set the power in fixed steps, with the knob on the PA key's Power panel or from the app. The screen says "3 of 15". A step always sends the same setting to the transmitter. It doesn't follow the watts the radio shows, because those haven't been checked well enough there. When you turn V/UHF transmit on, both bands start at step 1, the lowest. <!-- TX -->

**SSB and CW:** fifteen steps, from next to nothing to all the radio can send. At 12 V we aim for these peaks: <!-- TX -->

- 2 m: 0.1, 0.5, 1, 1.5, 2, 2.5, 3, 4, 5, 6, 7, 8, 9, 10 and 11 W. <!-- TX -->
- 70 cm: 0.1, 0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5 and 7 W. <!-- TX -->

These come from our drive curves. **Over 5 W on 2 m and 4 W on 70 cm nobody has measured them yet:** neither the watts nor the stray signals. Each step gives more than the one before, but it may be off. Between 435 and 446 MHz a low step may give two or three times its watts. A wattmeter reading at those steps helps us a lot: tell us the step, the watts and the supply volts. At the top the amplifier is near its limit, so if somebody says your SSB sounds rough, go down a step or two. <!-- TX -->

**FM:** four steps, because the chip that makes FM has only a few fixed levels. At 12 V, on one radio: <!-- TX -->

| Where | Step 1 | Step 2 | Step 3 | Step 4 | The stock firmware |
|---|---|---|---|---|---|
| 144 to 148 MHz | next to nothing | 3.3 W | 8.6 W | 10.4 W | 11 W |
| 430 to 435 MHz | 5.5 W | 5.8 W, not read | 6.2 W, not read | 6.6 W, not read | 6.6 W |
| 435 to 440 MHz | 4.8 W | 5.4 W, not read | 6 W, not read | 6.7 W, not read | |
| 440 to 446 MHz | 3.5 W | 4.7 W | 5.8 W, not read | 6.8 W, not read | |
| 446 to 450 MHz | 1.5 to 2.1 W | 2.9 to 3.9 W | 5 to 5.7 W | 6.5 to 6.9 W | 6.5 to 6.7 W <!-- TX --> |

"Not read" means we worked it out from the levels beside it, and never above what the stock firmware sends there. <!-- TX -->

- Step 1 of FM on 2 m sends so little that nobody will hear you. Use step 2 or more, for APRS too. <!-- TX -->
- More volts give more power. At 13.8 V expect up to a third more, about 14 W on 2 m and up to 9 W on 70 cm at the top FM step. From a full battery pack, 16.8 V, it may be about 20 W on 2 m and 12 W on 70 cm. That is worked out, not measured. <!-- TX -->
- FM and the other modes share one power setting on each band. It is kept in watts at 12 V, so when you change the mode the number changes and the power stays about the same: step 8 in SSB is step 2 in FM on 2 m, and step 4 in FM there is step 14 in SSB, about 10 W. <!-- TX -->
- The watts the radio shows here are its own estimate, from one radio at 12 V, and it was checked only up to about 11.5 W on 2 m and 7 W on 70 cm. Above that the last-transmission page says "Power unchecked". Compare them with your own wattmeter, and set the band's [meter scale](#if-your-wattmeter-says-something-else-on-2-m-or-70-cm) if they differ. <!-- TX -->
- "2 m watt limit" and "70 cm watt limit" (Settings › Transmit) start at 25 W and 14 W, and you can set them lower. In FM, if the radio reads more than that it goes down one step at a time and keeps sending, and it stops only if the lowest step is still over. The next time you key it starts at the lower step, until you switch the radio off or set the limit or the meter scale again. In SSB and CW going over ends the transmission. If you had Watt protection under 20 W, it holds on a band until you set that band's own limit. <!-- TX -->
- A step held back shows as "2 (3)": step 3 is set and step 2 goes out. While you transmit the power can go down but never up: turn it up, and the new step counts from your next key-up. <!-- TX -->
- TUNE in SSB and CW is the exception to "always the same setting". It needs a steady carrier that the radio can read, so it sends at least 1.4 W on 2 m and 2.3 W on 70 cm, at step 1 too. From there it goes up until the radio reads the watts of your step, so at the top step TUNE sends full power. Pick a low step before you tune into an antenna you haven't checked. <!-- TX -->
- A watt limit under the lowest FM power at your frequency refuses the key-up, and the screen says how many watts it needs. On 2 m that goes by step 2, so a limit of 1 to 3 W refuses FM at step 1 too. <!-- TX -->
- If the radio's power meter has failed, or reads far too low, the radio doesn't notice in SSB, CW or the weakest FM steps, and then it doesn't see a bad SWR either. If the watts stay near zero while somebody hears you well, stop and tell us. <!-- TX -->
- A memory channel in use keeps its own power, also when you turn V/UHF transmit on. A channel made with the stock firmware at full power sends full power here too. And if it was on already when you updated from test.18, your old power setting carries over. Look at the step before you key. <!-- TX -->
- FM goes out above 3.3 W on 2 m, or above step 1 on 70 cm, only if the PA is at 45 °C or cooler when you key. At 50 °C it goes down to that lower step and stays there until you key again. So does two and a half minutes of sending within 5. It isn't lowered further: it goes on until the PA temp limit (70 °C unless you set it lower), and after four minutes of sending within 5 the next key-up waits. <!-- TX -->
- Nobody has measured how fast the radio heats up at the top steps. Keep the first ones short, into a dummy load made for the power or an antenna you know is good on that band. A bad antenna may not show: if the radio's reading is as low as we fear it could be, a true SWR of 5 reads about 2.8, under a trip set at 3. <!-- TX -->
- APRS and packets go out at 3.3 W at most on 2 m, and at step 1 on 70 cm. <!-- TX -->

To try it: <!-- TX -->

1. Set step 2 in FM, or a middle step in SSB and CW. Key for 3 seconds and let go. Say your call sign. <!-- TX -->
2. Look at the main screen while you key. A "~" in front of the watts and the SWR, as in "~4.8 W SWR ~1.3", means they are a guide, not a measurement. <!-- TX -->
3. Feel the back of the radio. If it gets hot, stop. If a message ends the transmission, read it before you key again. <!-- TX -->
4. Then try a little longer each time, and let it cool in between. <!-- TX -->

What to send us: open Apps › ABOUT, turn to the last row, "Last V/UHF transmission", and press the knob. Photograph that page. It shows the frequency with the power step ("step 2/4", or "step 15 to 14" if it went down on the way), the time on the air (with "a packet" after an APRS packet), the power and the most it read ("too short, try 3 s" if you let go before the meter had settled), the SWR, the supply, the PA's heat before it, at its most and 6 seconds after it, and what ended it. Tell us the antenna or dummy load you used, and what an outside meter said if you have one. The page is gone when the radio is switched off, so take the photo first. Post it in an [issue](https://github.com/picocryptfan/openpmr/issues). <!-- TX -->

## Power

Set the power on the PA key's Power panel. The knob sets watts on bands that have a power table: 0.1, 0.2, 0.3, 0.5, 0.7, 1, 1.5, 2, 3, 4, 5, 6, 8, 10, 12, 15 and 20 W. A new radio starts at 5 W. Settings › Transmit has the same figure as Power in watts, by 0.5 W a turn. <!-- TX -->

Where there is no table (6 m, VHF, UHF, 27 MHz and board variants nobody has measured) the power stays in steps from 1 to 30. To use steps everywhere, set Power set by (Settings › Transmit) to Steps. That changes what the knob sets and what the screens show, not the power in use. Steps are not watts: the watts at a step differ by band and mode. <!-- TX -->

What the screen shows:

| On screen | Meaning |
|---|---|
| 5W | The power you set |
| about 5W | A guess: between bands, or a band not measured at your power range |
| 15W MAX | The most this band gives, when you set more |
| 5W (10) | 5 W is in use while a protection holds back the 10 W you set |
| ~3W | About what a saved step gives on this band |
| 5W, no TX | This band and mode refuse the power |
| step 5, not measured, or PA L 5 | No power table for this band, so it stays in steps |

When the top line is full, "about 5W" shows as "~5W", or the power is left out and you read it on the Power panel.

- The radio never sends more than you set, and it goes down to 0.1 W or step 1.
- Very low power hides a bad antenna. When the power you set is too low for the radio's meter, a line says so as you set it, as in "Under 0.9 W: no SWR trip or auto tune". Check the SWR with more power first. <!-- TX -->
- A channel keeps its own power, in watts or as a step, set on the radio or in the app.
- Power steps go from 1 to 30. Steps 1 to 25 are the stock's. Steps 26 to 30 are ours and show in red. Past step 25 the radio adds drive only where its drive table allows it: on a board variant that can't, and in FM, it holds step 25, as in "PA H 25 (30)". Steps 26 to 30 have been measured on 40 and 20 m only, so check harmonics before you use them elsewhere. Programs using the stock CAT commands can't set them. <!-- TX -->
- Tune power (Settings › Transmit and the Power panel) is the power of the tune carrier: a step, or "as TX power".

### In AM, SSB and digital modes

- In AM the figure is the peak power that loud speech reaches. The carrier is about a quarter of it, so with no speech a meter reads about 1.4 W with 5 W set. On boards other than the PMR-171 with board variant 2, and on 6 m, AM is weak and has not been measured. <!-- TX -->
- The SWR trip and the watt limit see only what the meter reads, and in AM and SSB pauses that can be very little. Check the SWR in CW or FM before you use AM or SSB. <!-- TX -->
- On voice and on the radio's own digital sends, peaks are held close to the power you set by a limiter that turns the sound down smoothly. On RTTY and PSK, short peaks can reach about 2.6 times the power for a moment. <!-- TX -->
- The speech compressor is for voice and for sound from a computer. The radio's own digital sends ignore it. OFF means no added gain, and the peak limit still applies. <!-- TX -->
- The FM deviation setting, 2.5 or 5 kHz, is the most your signal moves, whatever the mic gain or compressor. The exception may be your voice from the microphone on 6 m in narrow FM, which a separate chip makes. <!-- TX -->

### Power the radio holds back on 17, 12 and 10 m

On some bands there is a range of power where the radio also sends a signal at half your frequency. A steady carrier (CW, FM, RTTY, plain DIGI and the radio's own digital sends) stays out of that range: set a power inside it and it goes out lower, and the screen says so, as in "0.4W (1)". <!-- TX -->

| Band | Range | Goes out at |
|---|---|---|
| 17 m | about 0.35 to 4 W | about 0.35 W; on a supply over 13.6 V your power comes back |
| 12 m | about 0.3 to 2 W | about 0.3 W |
| 10 m, 29.0 to 29.7 MHz | about 5 to 14 W (up to 15 W on 13.8 V) | about 3 to 5 W; set 20 W for more |

This is only for the PMR-171 with board variant 2 on power range 1 (the stock's 5 W choice), the one measured. It does not cover SSB, AM, PSK31, a computer's sound in USB or LSB, the SWR sweep, the radio's own tuner or a held TUNE for an outside tuner. Voice peaks pass through these ranges, so a 13.8 V supply is what helps there. The power meter can't read an SWR at such low power, so both ways of tuning and the sweep keep their own steps. Weaker signals at very low power on 10 and 15 m (steps 5 and 6) are not covered: use step 7 or more. <!-- TX -->

Holding TUNE for an outside tuner on 17 or 12 m, or on 10 m from 29.0 to 29.7 MHz, starts at about 1 W, which is inside the range, so for about a second, or as long as your tuner works at 1 W, the radio may also send a weaker signal at half your frequency. From 2.5 W up the carrier is held out of the range as any steady carrier is, and may go out lower than it was asked to. On 10 m from 29.0 MHz up, tune it just under 29.0 MHz instead, then go to your frequency and look at the SWR. Transmit on 10 m is off until you turn on Settings › Transmit › 10 m and 6 m TX, which is meant for a dummy load or tests. With Outside tuner W at 1 W all of it is inside the range. None of this has been tried on a radio yet. <!-- TX -->

If you tune an outside tuner with plain TUNE, set step 11 or more on 17 m and step 10 or more on 12 m first (13 and 12 in FM), since the steps under those give only about 0.3 W. <!-- TX -->

## The power and SWR readings

The watts come from a curve measured on one PMR-171, within -5 to +6 % of an outside meter from 1 W up on nine bands. It isn't checked on a second radio, so yours may differ. The SWR reading can be high into a good load. Don't rely on the radio's SWR trip alone. <!-- TX -->

Power meter scale (Settings › Transmit, 50 to 5000 %, default 100) trims the shown watts, which the watt limit also uses. Leave it at 100 unless an outside meter shows otherwise. To set it: <!-- TX -->

1. On 40 m in FM, with Power set by on Steps, key up for 3 seconds at steps 5, 10, 15 and 25, and note the outside meter and the radio each time.
2. Divide the outside watts by the radio's at each step.
3. If the four agree within 10 %, set the scale to their average times 100, to the nearest 10. Otherwise leave it at 100 and report the pairs.

The scale never changes the SWR, so it doesn't change the SWR trip. It is for HF and 6 m. <!-- TX -->

### If your wattmeter says something else on 2 m or 70 cm

The watts there come from one radio, and others differ: one user's shows about half as much again on 2 m as the radio we measured, and less on 70 cm. Each band has a scale of its own, "2 m meter scale" and "70 cm meter scale" (Settings › Transmit, 50 to 200 %). <!-- TX -->

1. With a wattmeter made for the band and a good antenna or dummy load, key FM for 3 seconds. Note the wattmeter and the radio. <!-- TX -->
2. Divide the wattmeter's watts by the radio's, times 100. 6 W on the wattmeter and 8 W on the radio is 75.
3. Set that as the band's scale. If you had set one already, set it back to 100 before you measure.

The watts on the screen then lose their "~", and the band's limit goes by them. The SWR keeps its "~": a scale doesn't change it. Set it only from a meter you trust. Too low a figure makes the radio think it sends less than it does. <!-- TX -->

## What keys the radio

The mic's PTT, the front panel's PTT key, a program's CAT command, the app's Hold to transmit and (if you switch it on) the USB RTS line all go through the same checks and protections. So does everything the radio sends by itself: <!-- TX -->

- A-CALL texts, typed CW, RTTY, PSK31 and Hellschreiber text, the KEYER's voice clips.
- FT8, FT4, JS8, SSTV, Olivia and the CW beacon.
- APRS beacons and KISS packets.
- WSPR beacons, if you start them ([chapter 7](07-modes-and-apps.md)).
- VOX (below). <!-- TX -->

A refused key-up shows a TX mark and the reason on the main screen. <!-- TX -->

Keep VOX off and the beacons off unless you mean to transmit. The APRS beacon turns itself off when one of its own sends is refused, tripped or cut off, and JS8's automatic replies stop the same way. Their screens say why. After a restart during one of them, they stay off. <!-- TX -->

If a program keys the radio by CAT over USB and then crashes or goes quiet, the TX timer ends the transmission. With the timer off, the radio stops 120 seconds after the program's last byte, once it has sent one 10 seconds or more into the key-up, and says "TX off: no CAT poll for 120 s". Pulling the USB cable also ends a CAT key-up. Leave PTT by RTS off unless you need it: some programs raise that line as soon as they open the port. <!-- TX -->

In CW, a program can also send text with the stock CAT command that sets the keyer speed (0x08), with the text behind the speed. The radio sends it once, at that speed. PTT off, pulling the cable or closing the port stops it. The radio gives the program the same answer whether it sends the text or not, and most refusals show nothing on the screen: not in CW, a character with no Morse code, a scan running, or something already transmitting. <!-- TX -->

The radio's own digital sends (FT8, FT4, JS8, WSPR, Olivia, SSTV, Hellschreiber) go out whatever "TX audio from" says, and your microphone stays out of them. If a program keys the radio while one is on the air, the rest of that transmission is silent unless "TX audio from" is USB audio. <!-- TX -->

### Sound from a computer

"TX audio from" (Settings › Transmit) is mic, line in left, line in right, USB audio or USB I/Q. A new radio starts on mic. For USB or LSB with a computer's program, set it to USB audio, and back to mic to talk. <!-- TX -->

Plain DIGI (DIG-U and DIG-L, which WSJT-X picks as `Data/Pkt`) sends the computer's sound over USB even when "TX audio from" is on mic, and never the microphone. A tone at half of full scale or louder (-6 dBFS) gives the power you set, never more. The compressor, tone controls and voice limit don't touch it. If you key DIGI with the mic and no program is playing, the radio sends silence and then says "DIGI sends the PC's sound / No sound came over USB". <!-- TX -->

### SSTV from the app

A picture armed in the app waits up to 60 seconds. Your next PTT in USB or LSB sends the picture in place of your voice. The radio's screen doesn't show that one is armed. After the picture the rest of that transmission is silent: let go and press again to talk. Raise the TX timer for the longer pictures (Martin M1, Scottie S1 and PD120 take about two minutes, and the default is 60 s). <!-- TX -->

## VOX

VOX is off by default. With it on, and "TX audio from" on USB audio (or in plain DIGI also on mic), any sound your computer plays on the radio's sound device keys the radio and goes out on the air: a notification, a video, a call. It unkeys about half a second after the sound stops. <!-- TX -->

Before you turn it on, make another device the computer's default output and pick the radio's only inside your radio program. On Linux pick your speakers in the desktop's sound settings, or `pactl set-default-sink NAME`. On Windows use Settings › System › Sound. Check again after you plug the radio in, since a computer may switch to a new device. <!-- TX -->

Set the level once for each computer (VOX level is the sound's peak as a share of full scale, default 10, and 100 never keys): <!-- TX -->

1. Stop all sound, turn TX lock on, pick the mode you will use (not CW, RTTY or PSK), set "TX audio from" to USB audio and VOX level to 10, wait 3 seconds, then turn VOX on.
2. Play your program's transmit sound. If VOX hears it, the screen says "TX is off: VOX locked". If nothing happens, raise the program's output level or lower the VOX level. Turn VOX off and on after each try that locked it.
3. Play the sounds that must not key the radio. If one locks VOX, move it to another device, silence it, or raise the VOX level.
4. Stop all sound, turn VOX off, TX lock off, then VOX on.

Don't count on the computer's volume slider or mute: the radio offers a USB volume control that doesn't change what VOX hears. <!-- TX -->

VOX locks, so that it won't key again, when a program or the app switches transmit off, when a protection or the TX timer ends a transmission, when a key-up is refused, or after a restart that cut a transmission short. The screen says "VOX locked" once, and Settings shows "on, locked". Turn VOX off and on. After a start, a USB reconnect or a change of mode it also waits for 3 seconds of quiet before it keys. It stops after 3 minutes of sending when the TX timer is off or longer than that. It doesn't key in CW, RTTY or PSK. <!-- TX -->

## CW keying

The radio takes a moment to get its carrier up. What you key in that time is kept and sent with your own spacing. The CW delay (CW, TX-to-RX delay) sets how long the radio waits after your last element before going back to receive. <!-- TX -->

- If the radio's tuner has to move a relay first, the transmission can be late by up to about 1.2 seconds.
- When a key-up is refused, or a protection ends it, what you keyed before is not sent later. Press again.
- With paddles, a quick tap of the other paddle in the gap after a dit or a dah counts. In iambic A and B, a squeeze let go in that gap sends one more element. In ultimatic it doesn't. A second tap of the same paddle, over before the gap ends, isn't sent.
- Keyer mode **bug** works like a mechanical bug: the dit paddle sends dits for as long as it's held, and the dah paddle is a hand key, so a dah is as long as you hold it. A dah you start inside a dit waits for that dit's gap and is then sent at its full length. With both paddles held, the dah wins.
- There is no CW sidetone yet. A keyer with its own tone gets around it.

The CW keyer's settings (speed, type, pitch, break-in) are on MODE › CW › ▶. These timings are tested on a computer, not on a radio. <!-- TX -->

## Setting up your voice

1. In USB or LSB, hold MODE for Mic gain and Compressor. FM and AM have their own Mic gain there. "TX audio from" must be mic, and Mic type (Settings › Transmit) must suit your microphone: electret or dynamic. <!-- TX -->
2. Key into a dummy load or a clear frequency and speak as you normally would, watching the watts. <!-- TX -->
3. If the watts barely move on speech, raise Mic gain. If the radio shows power when you're keyed and saying nothing, lower it. <!-- TX -->
4. Listen to yourself on a second receiver. If you sound rough, turn the compressor down or off and lower Mic gain. <!-- TX -->

The stock manual's figures for mic gain and compression are on a different scale, so don't copy them. OpenPMR starts at Mic gain 15 and compressor 2. TX bass, treble and EQ are in Settings › Transmit. No mic setting has been judged by ear on a radio yet. <!-- TX -->

## Working an FM repeater

A repeater listens on one frequency and sends on another, and often wants a sub-tone. You receive on its output and transmit on its input. OpenPMR transmits FM on 10 m and 6 m once you allow it ([above](#10-m-and-6-m-off-until-you-allow-them)), and on 2 m and 70 cm as an [experiment](#2-m-and-70-cm-experimental) you turn on yourself. Your sub-tone (CTCSS) goes out there too, but not the 1750 Hz tone burst. No repeater has been worked with OpenPMR in any record we have. <!-- TX -->

Take a repeater with output 29.660 MHz, input 29.560 MHz (100 kHz down) and an 88.5 Hz tone.

With a channel, which you keep:

1. Type 29660, press MENU, pick FM with MODE.
2. Save it to My channels ([chapter 3](03-keys-and-screens.md#make-and-name-a-channel)).
3. Press MENU on the channel. Set Offset to -100 kHz and TX tone to 88.5. Set RX tone only if the repeater sends one and you want to hear nothing else. <!-- TX -->

With the two VFOs, for one visit:

1. On VFO A type 29660 and pick FM.
2. Press A/B, type 29560 and pick FM. Press A/B to go back to 29660.
3. Press SPLIT. The screen says "Split on: TX on the other VFO". <!-- TX -->
4. Hold SPLIT for the CTCSS panel and set TX tone to 88.5. Some repeaters open on a 1750 Hz tone burst instead: set Tone burst. On 6 m it needs the 5 kHz deviation: in narrow FM the radio says "No tone burst here in narrow FM". <!-- TX -->

Set the squelch with RF. Built and tested on a computer; the tones and the offset haven't been seen on a radio. <!-- TX -->

<!-- source: firmware/chanui/chanui.c, uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uikeys_glue.c, docs/coverage.md -->

## Stopping a send

PTT stops anything the radio is sending by itself: FT8, FT4, JS8, Olivia, Hellschreiber, APRS, SSTV, CW, RTTY and PSK text, the CW beacon, A-CALL and KEYER clips. That press doesn't transmit: the screen says "stopped: let go, then press to talk". In CW, a paddle stops the send and transmits at once. PTT from a program or the app does the same. PTT also stops TUNE, a tune and the SWR sweep. PTT off from a program or the app ends those too, and some programs send it by themselves (JS8Call does when it disconnects). <!-- TX -->

A KISS packet already waiting for a clear channel isn't stopped, and goes out after you talk. <!-- TX -->

In RTTY and PSK, letting go of PTT ends the transmission, and text not yet sent is dropped. With a paddle or a keyer button, transmit ends by itself when the text is sent and you have stopped. The dial doesn't move while a carrier is up. <!-- TX -->

## The radio's own tuner

The radio's tuner is off by default. A short press of TUNE switches it on and off, and the T icon shows the state. Holding TUNE recalls the band's stored match, or starts a tune and says which step it uses. Any press of TUNE stops it. It has moved its relays on a radio into a dummy load but has not yet matched an antenna, so on HF use an external tuner, or a band your antenna already matches. <!-- TX -->

- With the tuner on, Auto tune at SWR (default 2.0) starts a tune after a transmission that reads above it. A transmission keyed by CAT, the app, a digital mode or a beacon never does.
- The tune uses a set step on the bands where it has one. Elsewhere it runs at the lowest step, which is often too little to read an SWR, and it ends with "Bypassed: low power". Use an external tuner there.
- While heat or long sending holds the power down, no tune starts: "Tune: wait, PA cooling".
- A tune trips only above an SWR of 10, so don't repeat it into a bad load.
- A coil whose relay reads open is left out of that tune. "Tuner state" in Settings names it, and the next tune tries it again.
- Keep the supply at 13.8 V or less when you hold TUNE. <!-- TX -->

With "Tuner search" on Quick, the default, the tuner reads your antenna without the tuner and then through two or three settings. From those it works out what the antenna is, and which setting matches it. It goes there, checks the SWR, and corrects itself if the reading says otherwise. By our sums that takes 4 to 5 settings and about 1.5 seconds. If the readings make no sense together, or there's no match after 14 settings, it goes on as Long does, within your "Tuner time limit". Quick has not matched an antenna on a radio yet. <!-- TX -->

On board variant 2 the radio's own tuner searches at about 1 W (2.2 W at most), and ends as soon as a reading there is good enough: an SWR of 2.0 or your "Tuner accepts SWR", whichever is lower, and 1.5 for Long. At 1 W the meter can't show an SWR under about 1.5, so a better match reads "under 1.5". When 1 W leaves it open, or other settings were tried since the best one, it reads the best settings again at up to 2.5 W by the radio's meter. It stays that low on purpose: an automatic tuner in your antenna line may start to move from about 3 W, and then nothing the radio read before holds. Switch such a tuner to bypass, or leave the radio's own tuner off. With "Tuner search" on Long, set "Tuner time limit" to 40 s. On another board variant it tunes at the lowest power step. <!-- TX -->

### An outside automatic tuner

Set Settings › Radio › Hold TUNE to "Outside tuner" and switch the radio's own tuner off. Holding TUNE then sends a steady carrier for 10 seconds at most, so your tuner can match. <!-- TX -->

- The carrier starts far under 1 W and goes up to about 1 W. If nothing happens there it goes to 2.5, 5 and then 7 W, about 0.6 seconds at each, so it reaches the most about 2 to 3 seconds after you press. It's never more than the power you set or your watt limit. If the SWR is already 2.0 or less at about 1 W, the carrier ends there.
- While the SWR moves, your tuner is working, and the power stays where it is. Keep holding TUNE.
- At an SWR of 2.0 or less the carrier ends by itself. If more power brings nothing, it ends after 3 to 5 seconds at the most power.
- To keep the power lower, set Settings › Radio › Outside tuner W to 1, 2.5 or 5 W. That is the most the carrier uses.
- The most it uses also falls as the supply rises, so that a bad antenna can't overload the final transistors:

| Supply | 160 m | 80 m | 40 m | 30 m | 20 m | 17 m | 15 m | 12 m | 10 m |
|---|---|---|---|---|---|---|---|---|---|
| 12.0 V | 5.5 W | 6.9 W | 7 W | 7 W | 7 W | 7 W | 7 W | 7 W | 7 W |
| 13.8 V | 4.4 W | 5.6 W | 7 W | 6.6 W | 5.9 W | 6.9 W | 6.7 W | 7 W | 6.2 W |
| 15.0 V | 3.8 W | 4.8 W | 6.2 W | 5.6 W | 5.0 W | 5.9 W | 5.7 W | 6.3 W | 5.3 W |

- Those watts are worked out, not measured. Over 15 V the carrier stays at about 1 W. If your tuner needs 5 W on 160 m, use a supply near 12 V.
- On a band with no watts table the power goes up a step at a time, and stops at the highest step that surely fits. By the steps read on one radio that is 3.6 to 4.9 W on 160, 80, 40, 20 and 17 m.
- On an antenna that reads over SWR 10, the SWR trip ends the carrier about a second after it starts to read. Your tuner may need more than one try.
- It may not tune on 60, 6 and 4 m yet. Full power hasn't been measured there, so it sends about 1 W, and it steps down when it reads over 2.2 W. It may end with "no power read".
- The screen says how far the power may go as you press, as in "Outside tuner: 1 W, then up to 5.6 W". It shows the power and the SWR while the carrier runs, and why it ended:
  - "Tuned: 5.0 W, SWR under 1.5" is a match. "Under" means no reflected power showed, so the SWR is that or better.
  - "No better: 6.6 W, SWR 2.4" means the SWR stayed between 2 and 3 with all the power it may use. Your tuner didn't start, or that is its best.
  - "No match" is an SWR over 3. "PA cooling" means a protection held the power down.
- After three tries in a row without a match, the next one waits 30 seconds. "No better" and a try with no reading count.
- While it runs, the SWR trip acts only above 10. Every other protection stays on.
- On another board variant, or with the power not in steps, it works as it did before: 3 seconds at most, at the power your own table gives.
- It works from 160 m to 10 m on board variant 2. On 10 m, allow 10 m and 6 m TX first.
- The app's Tune button and a CAT program's long TUNE do the same. <!-- TX -->

With some outside tuners a band they haven't matched yet takes two key-ups, since the radio's SWR trip can end the first one while the tuner is still looking. Key again. <!-- TX -->

## Changing frequency while transmitting

Each change of frequency while you transmit takes the radio off the air for a few thousandths of a second. <!-- TX -->

## The SWR sweep's power

Open VSWR and press MENU: the radio sweeps the band you are on and draws the SWR from one edge to the other, 25 points in about 3 seconds. MENU again stops it. The top shows the lowest SWR and its frequency, and the marker's. The two frequencies under the chart are where the sweep began and ended: when your TX range allows only part of the band, it sweeps and draws that part. The curve is drawn however high the SWR is: above 4 it runs along the top, and an SWR over 10 reads ">10". <!-- TX -->

You don't have to set anything first. The sweep uses its own power, about 5 W, whatever power you have set, and yours comes back after. It starts at the lowest step and goes up at the first point only until it can read an SWR. If the step measured for about 5 W gives too little on your antenna, a single sweep goes higher by what the meters read. Over about 6 W, forward or reflected, it comes down a step. Watt protection and a hot PA still hold it lower. The start says what it may use, and the top line shows the step. The SWR trip is off during a sweep and on again when it ends, and a sweep never transmits for more than 6 seconds. Every other protection stays on. A live sweep repeats until you stop it, so there the SWR trip acts at 10:1 above the lowest step and ends it. It never goes past the step measured for about 5 W, so on a band where a single sweep had to go higher it can end with "No meter reading". <!-- TX -->

The sweep reads the antenna by itself. With the built-in tuner on, its match is taken out before the sweep transmits and put back when it ends, so its relays click at both ends. "SWR doesn't change: curve not trusted" means every point read the same. A 100 ohm resistor or a very lossy cable can do that, and so can a fault. "Too little power to read SWR" means too little came out to read one. The sweep doesn't start with split on ("TX off: turn split off to sweep") or while a tune runs. When one ends early, the bottom line says why. <!-- TX -->

## When transmit is off

- "No calibration found: TX off" or "TX off: no calibration loaded": the radio found no calibration, or a value out of range. Turn it off and on. If it stays, see [chapter 9](09-troubleshooting.md).
- "TX off: TX IF not known", "TX off: model not known", "TX off: receive-only firmware", "TX off: meter cal not known": a value or the model isn't known, so the radio won't key.
- "TX off: firmware not complete": part of the firmware is missing or wrong. Receive and updating still work: write it again ([chapter 2](02-install-update-back.md)).
- "TX off: crashed, turn off and on": the radio restarted itself after a crash and won't transmit for 10 minutes.
- "TX off: set off for channel": you switched that channel's TX row off. <!-- TX -->

## What has been seen on a radio

| What | State |
|---|---|
| FM and CW on every HF ham band | seen, with an outside meter through an outside tuner; CW readings on 30 and 15 m are unclear <!-- TX --> |
| USB and LSB at full power | seen on nine HF bands; which sideband goes out not checked on a receiver <!-- TX --> |
| AM | power measured on a bench on 20 and 80 m; not heard on a receiver <!-- TX --> |
| FT8 and packet sends | measured on a bench; no station recorded decoding them <!-- TX --> |
| Outside tuner carrier | seen on 17, 20 and 40 m <!-- TX --> |
| The radio's own tuner | relays moved into a load; no antenna matched yet <!-- TX --> |
| Other sends (FT4, JS8, WSPR, Olivia, Hellschreiber, A-CALL) | built, not tried on the air <!-- TX --> |

Measurements are in the [reports](../reports/) and [known issues](../known-issues.md).

<!-- source: docs/tester-guide.md, README.md, CHANGELOG.md, firmware/txrefuse/txrefuse.c, firmware/txprotect/txprotect.h, firmware/settings/settings.c, firmware/wattset/wattset.h -->

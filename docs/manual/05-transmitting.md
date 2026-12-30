# 5. Transmitting

Only your own settings restrict where the radio transmits: TX lock and the TX range. The protections in [chapter 6](06-protections.md) are always on. <!-- TX -->

The radio transmits on HF, and on 6 m once you allow it. It doesn't transmit on 2 m or 70 cm yet. FM and CW have been keyed on every HF ham band from 160 m to 10 m on a radio. Much of the rest is tested on a computer only, so treat your first key-up on a new mode or band as the test. <!-- TX -->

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

### 2 m and 70 cm

2 m and 70 cm are receive only for now. A PTT on 2 m says "TX off: stray signals, 10/6/2 m", and no setting opens that band. On 70 cm the text says what stands in the way: "FM only on this band", "70 cm needs mic audio", "70 cm: narrow FM only" or "V/UHF drive not known". <!-- TX -->

<!-- V/UHF TX: fill in -->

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

The scale never changes the SWR, so it doesn't change the SWR trip. <!-- TX -->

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

A repeater listens on one frequency and sends on another, and often wants a sub-tone. You receive on its output and transmit on its input. OpenPMR transmits FM on 10 m and 6 m once you allow it ([above](#10-m-and-6-m-off-until-you-allow-them)), and not yet on 2 m or 70 cm, so there you can set a repeater up and listen. No repeater has been worked with OpenPMR in any record we have. <!-- TX -->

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

On board variant 2 the radio's own tuner searches at about 1 W (2.2 W at most). It then reads the best settings again at up to 5 W, and keeps one only if that SWR is good enough. An antenna that looks good by itself at 1 W gets one such reading too. At up to 5 W the meter can't show an SWR under about 1.5. With "Tuner accepts SWR" at 1.5, the long search therefore keeps a setting that shows no reflected power, if its SWR can be 1.6 at most. Set under about 1.7, either search may still find no match in its time. With "Tuner search" on Long, set "Tuner time limit" to 40 s. On another board variant it tunes at the lowest power step. <!-- TX -->

### An outside automatic tuner

Set Settings › Radio › Hold TUNE to "Outside tuner" and switch the radio's own tuner off. Holding TUNE then sends a steady carrier for 10 seconds at most, so your tuner can match. <!-- TX -->

- The carrier starts far under 1 W and goes up to about 1 W. If nothing happens there it goes to 2.5, 5 and then 7 W, about 0.6 seconds at each, so it reaches the most about 2 to 3 seconds after you press. It's never more than the power you set or your watt limit.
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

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

The refusals read "TX off: outside the filters", "TX off: outside your TX range", "TX off: outside wide open" and "TX off: unknown TX range". The SWR trip and every other protection hold in all three choices. <!-- TX -->

On 10 m (28.0 to 29.7 MHz) and 6 m (50.0 to 54.0 MHz) the radio can send stray signals away from your frequency, so a key-up there is refused, in any mode, with "TX off: stray signals, 10/6 m". Settings › Transmit › 10 m and 6 m TX allows it, for a dummy load or tests; it is off by default, until a later build fixes the signals. With it on, FM on 10 m puts out about 15 W or more at any step. With split or XIT, the frequency that would go out counts, and with a transverter the one that leaves the radio, not the one on the dial. <!-- TX -->

Gap: the outer limits of Wide open ("TX off: outside wide open") aren't given in the sources for this draft.

<!-- source: docs/settings-app.md §1, firmware/txpolicy/txpolicy.c, firmware/txrefuse/txrefuse.c, README.md -->

## Power

- The power is a step from 1 to 30. The stock firmware sets 1 to 25, and step 25 is its full drive. Steps 26 to 30 are ours, and they show red wherever the step is shown (the main screen, the PA key's Power panel, Tune power). A new setting starts at step 5. Set it in the PA key's Power panel: Settings › Transmit has no row for it. The panel and Tune power offer steps up to the radio's top for the mode: 30, or 25 in FM and on the board variants that stop at 25. The main screen shows "PA H" at that top and "PA L" below it.
- Steps are not watts, and the watts at a step differ by band and mode (What has been tried, below). The radio's own meter reads far off (see the next heading).
- Tune power (Settings › Transmit) is a step as well (30 down to 1), or "as TX power". It is the power of the tune carrier.
- UHSDR's five levels (full, 5 W, 2 W, 1 W, 0.5 W) are not shown. Watts come back once a measurement ties steps to watts.
- Under a certain step the radio's meter reads too little forward power for an SWR, so auto tune can't start either. The radio's power stops there: step 8 on 160 m, 9 on 80 m, 14 on 40 and 20 m, 13 on 17 m. The other bands aren't measured and go down to step 1. This holds only on the board it was measured on, a PMR-171 with board variant 2 on power range 0; every other radio goes down to step 1. Your Watt protection limit wins: where that step gave more than the limit on 16 Dec 2026, the radio uses the step you set. That is a limit under 6 W on 160 and 20 m, 5 W on 80 and 40 m, and 7 W on 17 m. A lower step from the panel, a channel, a CAT program or the app is kept as you set it, so each band uses its own lowest step, and the radio says so once a band. The app says why on its status line; a CAT program isn't told. With power in watts, the lowest is the same step's watts. The radio's own tune uses that step too, with Low power on or off. When the step gave more than your Watt protection limit, no tune starts, from the TUNE key or by itself, and the radio says what it needs, such as "Tune needs 5 W: see Watt protection". Your own sending goes on as before. If the saved step can't be read, or it was saved before the power was a step, the radio starts at step 1 with Low power on. If a saved Watt protection limit or Low power setting can't be read, Low power comes on too. If none of the saved settings can be read, the radio starts as a new one does, at step 5 with Low power off, so its first key-up on those five bands is at the tuner's lowest step: 4.3 to 6.3 W on the radio measured. Check Low power and the step before you key a radio that lost its settings. To go lower, turn on Low power in the Power panel or in Settings › Transmit. Under the tuner's lowest step the radio has no SWR reading and auto tune can't start. In AM with the power in steps the carrier always runs at step 2, so the same goes for AM. The step the app reads back is the one in use.
- A channel keeps its own power step, 1 to 30. It doesn't keep a power level or DCS. In FM, or on a radio whose top is 25, a channel stored at 26 to 30 drives at 25.

Steps 26 to 30 go past the stock's full drive. Where the board's drive table allows it, each step above 25 adds drive by the same rule as the steps below it, and step 30 is 1.2 times step 25's drive. On a band where step 25 is already at the table's cap they add nothing. On the other board variants the radio holds the step at 25 and the screen shows "PA H 25 (30)" with the power marked modified. Which of these your radio does is not known from the code alone. The SWR trip, the watt protection, the PA temperature limit, the TX timer, TX lock and TX range read no step, so they hold at 26 to 30 as at any other. The stock's CAT apps set power with command 0x28 (0 to 100), and that reaches steps 1 to 25 only, so an app can't put the radio in the red steps by mistake; set 26 to 30 on the radio or in the OpenPMR app. They have been measured on one radio only, on 40 m and 20 m, with an FM carrier at 13.8 V, before FM was held at 25: 23.3 W on 40 m and 18.9 W on 20 m at step 30, against 20.0 and 18.1 W at step 25, with every harmonic at least 45 dB below the carrier. On other bands, and in the modes that have these steps now, they are untested. They wait on a harmonics check before 1.0. <!-- TX -->

Power range 1 now runs to step 25, the stock's full drive, as range 0 does (merged after test.11, in the CHANGELOG's "Not released yet" section). Before, a radio on range 1 stopped rising at step 12. Read this before you update: a range 1 radio left at step 13 to 25, a channel stored with such a step, or a tune set to "as TX power" gets the higher power at the first key-up. On 16 Dec 2026, FM into a tuned antenna on a test radio, the watt meter read 1.8 W at step 12 and 23 W at step 25 on 40 m, and 2 W and 22 W on 20 m (`docs/reports/power-steps-16dec.md`). Before your first key-up after this update, set the power step low, and use a load and a supply good for full power. Not tried on the radio. <!-- TX -->

Since test.11: a per-unit power table that turns a figure in watts into a drive step (pull request #53), built. Coming, in open pull requests and not in any build: one power setting in watts, from that table (pull request #66), and 80 m held to about 20 W at the top step (pull request #50). <!-- TX -->

<!-- source: development/hidden-settings.md, docs/public/release-notes-test11.md, README.md, pull request #53 -->

## Power meter scale

On 15 Dec 2026, FM on 40 m at step 25 put 23 to 25 W into an antenna by an outside meter while the radio's own meter read about 1 W. The radio's meter reads far low. The watt limit does not wait for the scale: it takes the larger of the shown watts and 14.12 times the unscaled reading (the stock firmware's own factor), so at 100 % it already acts near the limit you set, even though the shown watts stay low. A scale set too high can make it act sooner, never later (`firmware/meters/meters.h`, `METERS_LIMIT_X100`; the code notes that the factor has not been measured on the PMR-171). A tester reported that on 40 m a 21 W limit tripped at about 22 W. The scale never changes the SWR, so it doesn't change the SWR trip. What it fixes is the radio's own power reading. <!-- TX -->

Power meter scale (Settings › Transmit) runs 50 to 5000 % and starts at 100. It scales the forward and reflected power the radio shows, and the shown watts the watt limit also reads. The SWR is the same at any scale. To set it, you need an outside wattmeter between the radio and the antenna:

1. On 40 m, in FM, with TX lock off and Low power on (Settings › Transmit), key up for 3 s at steps 5, 10, 15 and 25. Note the outside watts and the radio's reading each time.
2. Divide the outside watts by the radio's reading at each step.
3. If the four agree within 10 %, set Power meter scale to their mean times 100, to the nearest 10. 23 W against 1.0 W gives 2300.
4. If they don't agree, leave it at 100 and report the pairs.

Don't go above what your antenna and your meter are rated for. <!-- TX -->

On test.11 a high scale has a side effect: it also lowers the floors under which the radio treats its readings as noise, so at low steps noise can read as a high SWR and trip the SWR protection, even into a good load. The fix, pull request #30, is merged since test.11 and built, not seen on a radio. <!-- TX -->

Known: the radio showed no SWR where an outside tuner's meter read 1.9, and the scale doesn't change SWR. Don't rely on the radio's SWR trip yet. CW gave about 10 W where FM gave 23 to 25 W at the same step. The cause isn't found. <!-- TX -->

Coming, in open pull requests and not in any build: the HF correction curve for the forward meter (#107), the power average restarting at each key-up (#163), the shown forward watts worked from counts on a bench fit (#198), and a report on where the reflected offset on HF comes from (#150). <!-- TX -->

<!-- source: README.md, docs/public/release-notes-test11.md -->

## Your first key-up

Never key up without an antenna or a dummy load connected. A dummy load rated for the power is the safest load for your first test. Use an antenna matched for the band, a clear frequency, and be ready to stop. <!-- TX -->

On test.11: <!-- TX -->

- FM on 10 m follows the power step on the PMR-171 with pull request #318: it keys through the IF path like the other modes, and the direct path starts at 30 MHz. This is tested on a computer, not yet on a radio. Before it, a low step on 10 m FM could put out far more than it asks: step 1 gave about 21 W on 10 m FM on 16 Dec 2026, on a build after test.11 without the fix (`docs/reports/power-steps-16dec.md`), and 14.7 W on 28.500 MHz FM on 20 Dec 2026 (the test.12 release notes); both are in issue #15. Pull request #36, merged since test.11, fixes it only in part: the power loop stops at the step's share of the band's level, but a key-up still starts at the loop's lowest level, and on a tester's radio that gave more than 6.5 W at step 1 from the first cycle. Don't key FM on 6 m, the direct path, until that is fixed too: from the code, a key-up there starts the same way, so expect several watts at any step. <!-- TX -->
- A recalled channel can come up in another mode than the one saved. Check the mode on the screen before you transmit on a channel. It is fixed since test.11 (#98), not in that build: a channel comes back in its own saved mode. <!-- TX -->
- On test.11 a tune on FM from 28 MHz keys as plain FM, whichever tune it is: the tune carrier, the SWR sweep or the tuner. Pull request #191, merged since test.11 and not in that build, refuses every such tune ("TX off: FM direct path not known"); it is tested on a computer. With pull request #318 the direct path on the PMR-171 starts at 30 MHz, so an FM tune on 10 m keys at the tune level and the refusal covers 6 m; this is also tested on a computer only. <!-- TX -->
- Holding keys 1 to 4, on the radio or on the app's front panel, starts that key's A-CALL slot, which can transmit. Don't hold them unless you mean to send. <!-- TX -->

1. In the PA key's Power panel turn Low power on and set the power step to 1, set Tune power (Settings › Transmit) to step 1 (not "as TX power"), and switch the TX timer on at 40 to 60 s. Then turn TX lock off. Before pull request #318, step 1 was not low power in FM on 10 m: on a second test radio 10 m FM gave about 14.5 W at step 5 with the FM power loop already at its lowest level, and steps 1 and 2 used that same level. With #318, FM on 10 m goes through the IF path on the PMR-171 and follows the step. This is tested on a computer only, so have an antenna and a meter ready for the first 10 m FM key-up. <!-- TX -->
2. Key up with PTT first, on a band your antenna matches. Watch the red power bar and your SWR meter. <!-- TX -->
3. Step the power up slowly. HF only. No step above what your antenna and meter are rated for. <!-- TX -->

Report the band, frequency, mode, power step and what your outside meters read.

<!-- source: docs/tester-guide.md, README.md, docs/reports/power-steps-16dec.md, issue #15, pull requests #36, #98, #81 -->

## Ways to key up

PTT on the mic, CAT and the app's Hold to transmit all key up through the same TX rules and protections. So do the other things that can key the radio on their own: VOX, when the TX audio source is USB audio (any sound from the PC over the VOX level keys it, notification sounds too: `firmware/vox/vox.h`), the CW beacon (sent by the typed-CW sender, `pmr171_cwtext_glue.c`), the APRS beacon, and the frames a link or a KISS TNC sends on FM at 1200 baud (`pmr171_aprs_glue.c`). The APRS beacon turns itself off when one of its own beacons trips a protection or the TX timer, is refused (by Crypt too, when it can't seal the beacon), or has TX drop under it: the APRS screen's beacon line says why, and nothing more is sent until you set APRS BEACON to an interval again. A CAT TX-off command or the Bluetooth mic's release during a beacon counts as TX dropping, so it turns the beacon off too. If the radio restarts during one of its own beacons (its stall guard or watchdog, for example), the beacon is off after the restart, the line says "Restarted in TX", and the setting is saved as off. A restart at any other time leaves the setting as it was, and so does one after the radio's memory lost its power. A trip or refused key-up from anything else (the mic, CAT, an app, TUNE), or a trip between beacons, leaves it on. JS8's automatic replies stop the same way when one of their own replies trips, is refused or has TX drop under it (a CAT TX-off command or the Bluetooth mic's release during a reply too), and a reply on the air stops with them; after a restart they are always off. Other key-ups and the app's own JS8 sends leave them on. The JS8 screen's bottom line says why when it isn't showing the selected message's full text, and they answer nothing until the app turns them on again (`pmr171_js8_glue.c`). Keep VOX off and the beacons off unless you mean to transmit. VOX has [its own section](#vox). A CAT frequency change while keyed doesn't move the transmit frequency. A CAT key-up ends when the link it came on goes: the USB cable pulled or the host suspending it, the app's link dropping, or the Bluetooth module disconnecting. A key-up that came on another link stays. A CAT key-up over USB, by the FT-817 command set (programs set up for an FT-817) or the PMR-171's own CAT (Hamlib's PMR-171 model), also ends 120 s after the computer's last CAT byte, once a byte has come 10 s or more into that key-up; bytes in its first 10 s, such as the TX status read Hamlib sends right after keying, don't count. With the TX timer on (40 to 60 s, 60 s by default), the TX timer always ends a CAT key-up first, as this rule's earliest end is 130 s in. With the TX timer off, the rule ends a CAT key-up 120 s after the last CAT byte that came 10 s or more after the key-up, and the radio shows "TX off: no CAT poll for 120 s": a program that polls while keyed must then poll at least every 120 s, and a key-up whose program sends nothing after its first 10 s holds until the program unkeys, its port closes (DTR falls) or the USB link goes. Each PTT on, a second one while keyed included, starts its own 10 s. A protection trip, the TX timer's included, ends the CAT key-up there, so the rule never ends a later key-up from the mic or anything else. A program that sends nothing while keyed, such as fldigi, isn't cut: the TX timer ends its key-up. That end locks VOX too, as a CAT TX-off does. The serial port has no line state to watch, so a key-up that came on it doesn't end when the cable goes (merged since test.11, tested on a computer; pull request #162). PTT by the virtual RTS line is off by default and goes through the same rules. Leave it off unless you need it: with it on, a program on the computer that raises the RTS line keys the radio, and some programs raise it as soon as they open the USB port. The wired mic PTT is read. <!-- TX -->

A key-up that is refused says why, with a TX mark on the main screen. A refused key-up keeps its first reason. <!-- TX -->

<!-- source: README.md, docs/public/release-notes-test11.md -->

## VOX

**First, keep the computer's own sounds off the radio's sound device.** With VOX on and TX audio from USB, whatever the computer plays there keys the radio and goes out on the air: a notification, a video, a call. Make another device the computer's default output, and pick the radio's only inside your radio program: <!-- TX -->

- **Linux:** open the desktop's sound settings and pick your speakers or headphones as the output device. In a terminal, on PipeWire or PulseAudio, `pactl list short sinks` lists the devices and `pactl set-default-sink NAME` picks the default. <!-- TX -->
- **Windows:** open Settings › System › Sound and pick your speakers or headphones as the output device. <!-- TX -->
- **Then, on both:** in your radio program's audio settings, pick the radio's USB audio as its output. Look at the computer's default output again after you plug the radio in, as a computer may switch to a new device. If the computer has no other output, turn its notification sounds off. <!-- TX -->

With VOX on (Settings › Transmit) and TX audio from USB, any sound from the computer over the VOX level keys the radio, notification sounds too. The radio unkeys about half a second after the sound stops. VOX is off by default. In earlier test builds it didn't work: in receive the radio never saw the computer's sound. It does now, tested on a computer, not yet on a radio. <!-- TX -->

If your program keys the radio itself, by CAT or the RTS line, keep VOX off. With both on, the end of the program's first transmission locks VOX. <!-- TX -->

What to expect: <!-- TX -->

- It takes about 60 ms of sound within 150 ms to key, so a single click doesn't. A steady send loses that much at its start, and what plays while the radio switches to transmit. Some notification sounds last long enough to key. <!-- TX -->
- When the radio starts, when USB comes back, when the mic, the front panel, TUNE or one of the radio's own sends (FT8, a beacon) ends a transmission, when the TX timer or a protection ends one that a CAT program or the app started, and when you change to a mode or TX audio source that sends the computer's sound, VOX waits until the sound has been quiet for 3 seconds in a row. Quiet just before counts too. A send begun during that wait isn't transmitted, and the screen says once "VOX waits for 3 s of quiet". A program that pauses for 3 seconds and then plays again does key the radio. <!-- TX -->
- A CAT program's TX-off, letting go of the app's Hold to transmit, or stopping a send from the app (FT8, JS8 or typed CW, for example) locks VOX if the radio is transmitting, or if VOX itself was transmitting within the last 10 seconds; at any other time it changes nothing. The 10 seconds are there because a stop may land in a pause between two words. Once locked, VOX doesn't key, whatever the computer plays. The screen says "VOX locked": turn VOX off, then on. <!-- TX -->
- Each of these messages shows once, for 1 second. After that, open Settings › Transmit: while VOX is locked, its row reads "on, locked". <!-- TX -->
- When a VOX key-up is refused, or its transmission is ended by a protection, the TX timer or a stop command, VOX is locked the same way, and quiet doesn't open it. With TX lock on, or on a frequency your settings don't let you transmit on, it says "TX is off: VOX locked". Fix that first. <!-- TX -->
- A restart that cut any transmission short, whatever keyed it, locks VOX the same way, and further restarts keep the lock. The lock is gone if the radio's memory loses its power or after a firmware update by the serial port. Then only the 3 seconds of quiet hold VOX. <!-- TX -->
- With the TX timer off, VOX stops after 3 minutes of sending, and waits for 3 seconds of quiet. A gap of 1.5 seconds or more starts the 3 minutes again; shorter ones count as sending. The screen says "VOX stopped after 3 min". A single send longer than that is cut. <!-- TX -->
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

Press PTT to stop anything the radio is sending by itself: FT8, FT4, JS8, Olivia, APRS, SSTV, CW, RTTY or PSK text, the CW beacon, A-CALL or a KEYER clip. It ends the whole send, also between two frames or calls. That press doesn't transmit, and the screen says "stopped: let go, then press to talk", until you press a key or talk. Let go, then press again to talk. A paddle in CW, and PTT from CAT or the app, stop the send and transmit at once. <!-- TX -->

A KISS frame still waiting for a clear channel isn't stopped: your press talks, and the frame goes out afterwards.

PTT stops TUNE, a tune and the SWR sweep the same way: let go, then press again to talk. PTT from a program (CAT, an FT-817 program, or RTS when you turned that on) stops a send too, and then the program is on the air, not you. Over TUNE, a tune or the sweep it does the same, and so does PTT from the app. If a check refuses that key-up, or it isn't on the air within a second, the radio drops the program's PTT and the program has to ask again.

PTT off from a program or the app ends TUNE, a tune and the SWR sweep too, whoever started them, and nothing transmits after it. Some programs send PTT off by themselves: JS8Call does when it disconnects from the radio. That ends your tune as well, so start it again with TUNE. <!-- TX -->

In RTTY and PSK, letting go of PTT ends TX, even while a keyer button's text is going out. PSK sends its closing tone first, a little over a second; let go in the first second or so and there is none. Text not sent when you let go is dropped. With a paddle or a keyer button there's nothing to let go: TX ends by itself when all the text is sent and you've keyed nothing for the break delay, or for a word gap and a half at your keyer speed if that's longer. Letters you key during the closing tone aren't lost: they go out right after it. To talk again during the closing tone, press PTT and hold it: you're on the air again when the tone ends.

Holding `.` no longer sends a carrier. Holding TUNE starts a tune, which does: see the next section. The dial doesn't move while a carrier is up. A tune and the sweep key more than once, and between two key-ups the knob, the app's knob and the satellite page can still move it, so leave them alone until it ends. <!-- TX -->

<!-- source: docs/tester-guide.md -->

## The radio's own tuner

A short press of TUNE switches the tuner on and off ("Tuner on", "Tuner off"). The T icon shows the state. Holding TUNE, in builds after test.11, recalls the band's stored match if there is one (no carrier); otherwise it starts a tune at the band's tune step, or at the lowest power step when the band has none, and says which ("Tuning at tune step: TUNE stops" or "Tuning, lowest power: TUNE stops"). Any press of TUNE stops a tune, and so does PTT off from a program or the app. With the tuner on, Auto tune at SWR, once set, starts a tune the same way after a TX that reads above that SWR, and says "Auto tune at tune step: TUNE stops" or "Auto tune, lowest power: TUNE stops". On 23 Dec 2026 a long search moved the relays on a second radio, into a 50 ohm load on 40 and 20 m (measured by @aramder). It hasn't matched an antenna yet, so on HF use an external tuner or a band your antenna already matches. Builds up to test.11 hold the tune off and say "Tune held off: relays untested". <!-- TX -->

Since test.11, built: the tuner's bypass and sides follow the stock's wanted positions, not its latched copy (pull request #124); the relays driven in the radio's image (#113, in #133); tuning at the band's tune step (#133), by the TX frequency, with no key-up while a relay moves (#104, in #175); a tune's time stop keeping its best set (#138); auto tune starting only from a reading of at least 0.25 W forward (#135) and from SWR readings that stay high, not from one (#168); auto tune at SWR 2.0 by default, so a short TUNE press arms it, and never after a transmission keyed by CAT, the app, a digital mode or the beacon (a computer on the mic jack, keyed by its PTT line, counts as you), and the strip shows AT instead of T while auto tune is armed (#233); and the saved matches listed and cleared over the link (#115). <!-- TX -->

<!-- source: docs/tester-guide.md, README.md -->

## What has been tried

| What | State |
|---|---|
| FM and USB on 40 m | works, by the radio's own meter in test.9 (9 Dec 2026), and FM at step 25 on 15 Dec 2026 |
| CW | about 10 W at step 25 on an earlier build on 15 Dec 2026; test.11 no longer refuses CW key-ups and puts the carrier where the stock firmware does, not yet seen <!-- TX --> |
| SSB at full power | measured on a second test radio on 20 Dec 2026: 11.5 to 19.1 W at step 25 on nine HF bands at 12.0 V, USB with a tone; whether it goes out on the right sideband isn't checked on a receiver <!-- TX --> |
| FM and CW at step 25, 160 m to 10 m | works on a build after test.11 (16 Dec 2026), by an outside meter through an outside tuner: FM 14 to 27 W, CW 4 to 22 W. On 30 m and 15 m the tuner couldn't tune for CW, so those two CW readings may not be the radio's output <!-- TX --> |
| The sub-tone on 10 m from 28 MHz, DIGI | built, not checked <!-- TX --> |
| 2 m and 70 cm | refused with a reason; VHF and UHF TX come after the power meter work <!-- TX --> |
| Transmitting while hopping | refused <!-- TX --> |
| The tuner | built, relays driven in builds after test.11; no relay seen to move on a radio |
| FT8 and FT4, JS8 (from the app or the radio's own keys), WSPR, Olivia, A-CALL | built, not tried on air <!-- TX --> |

<!-- source: README.md, docs/public/release-notes-test11.md, docs/reports/power-run-16dec.md, docs/reports/tune-fm28.md, uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cat_glue.c -->

## State of each transmit feature

| Feature | State |
|---|---|
| TX lock, TX range, Region | built; whether they were seen on a radio is not known |
| Custom regions | later |
| Power as steps 1 to 25 | works in part: seen on 40 m FM, and SSB by step on nine HF bands on a second test radio; steps aren't watts |
| Power steps 26 to 30 | measured on 40 m and 20 m with a carrier; other bands and modes not tried on a radio <!-- TX --> |
| Power in watts | coming (#66) |
| Power meter scale | built; the radio's own meter still reads far low until you set it |
| FM and CW on every HF ham band, 160 m to 10 m | works in part, 16 Dec 2026, by an outside meter; CW on 30 m and 15 m unclear |
| AM, DIGI at full power | built, not measured |
| VHF and UHF TX | not yet: refused with a reason, after the power meter work |
| The radio's own tuner | built, not tried: relays driven, none seen to move on a radio |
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

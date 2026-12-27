# 6. Protections and their messages

The protections are always on, in all three TX ranges. A protection that trips unkeys the radio and turns the power amplifier off. The trip is held until you release PTT and no key request has come for 0.5 s. A refused key-up shows its reason, and a TX mark on the main screen. <!-- TX -->

A trip while keyed, and a refusal by the protections' own checks, are drawn on the screen as the short names in the second column of the firmware's table (VSWR-HIGH, TOT-TIMER, HIGH_TEMP, LOW_VOLTAGE, HIGH_VOLTAGE, NO TX: and a word). A trip is drawn once PTT is released, a refusal at the key-up, and either stays until you press a key or key up again, on the main screen as on any other; meanwhile the spectrum doesn't draw under it (`firmware/txprotect/txprotect.c` `txpr_text`, `pmr171_txprotect_glue.c`). The longer "TX off: ..." texts of these reasons are what the links and A-CALL's note are told; the screen doesn't draw them (`firmware/txrefuse/txrefuse.c`, the screen flag is 0). How the text is laid out on the screen is not checked in this draft.

Every limit is in a table keyed by the radio's model and board variant. The PMR-171's row is filled in. The TBR-119 and Q900 have none, so on them every key-up is refused (the text "TX off: no limits for model" is the one for a missing row), unless the start-up question is answered "is a PMR-171" or "TX at own risk" ([chapter 1](01-before-you-start.md)). Then the radio uses the PMR-171's tables and can transmit (`rfp_board_apply` in `firmware/rfpath/rfp_board.c`). The answer "no TX" leaves it receive only.

## The protections

| Protection | Acts when | Then | Screen text (links are told the text in brackets) |
|---|---|---|---|
| SWR trip | The SWR stays over your setting for 25 results in a row, or for 1250 ms of keyed time, weighted by the SWR over the setting squared (1 to 8 times), once at least 2 results in a row are over. A result under the setting, a tune or scan, and unkeyed time each fade the time by half of what passed. Setting 2 to 10, default 3. There is no off. A tune (TUNE held) trips only over an SWR of 10, however often you repeat it, so don't repeat TUNE into a bad load. | PA off, unkey, held until PTT is released. | VSWR-HIGH (TX off: SWR too high) |
| TX timer | You've keyed longer than the setting: 40 to 60 s, 2, 3, 5 or 10 min, or off. Some things stop sooner, however long the timer is: a tune (40 s at most), an SWR sweep, a KEYER clip and KISS packets (60 s), VOX and a Bluetooth mic's PTT (3 min). A CAT program that goes quiet is stopped 120 s after the last byte it sent, if that byte came 10 s or more into the transmission. | PA off, unkey. | TOT-TIMER (TX off: TX timer ran out) |
| PA temperature | The PA reaches your PA temp limit (Settings › Transmit, 40 to 70 °C, default 70, never past the model's row). A key-up is refused from the limit until 6 °C under it. From 20 °C under the limit the power is held to step 20 at most, from 15 °C under to step 15, from 10 °C under to step 10; it rises again in receive, 3 °C lower. At 5 °C under the limit, the power drops to step 1 for the rest of the key-up. An unknown or out-of-range PA reading refuses a key-up and trips while keyed. | PA off, unkey, held until PTT is released. | HIGH_TEMP (TX off: PA too hot) |
| Long sending | You've been keyed for half of the last 5 minutes: step 10 at most. For 80 % of them: the next key-up is refused until it is down to 60 %. These figures are placeholders until the PA's heat has been measured. | Less power, then a key-up is refused. | LONG TX: STEP 10 AT MOST, then NO TX: DUTY LIMIT, PA COOLING. In narrow FM from the mic on 6 m, VHF and UHF it says LONG TX: TAKE A BREAK SOON: there the step may not lower the power. |
| No power out | You send a steady carrier (CW with the key down, FM or TUNE) and the radio measures no power at its output for about half a second. A filter relay may be stuck, a cable inside may be broken, or the power meter may have failed: the radio can't tell which. It watches only where the built-in power table says the carrier should be 3 W or more, on HF, from about 11.5 V. **Under 3 W there is no such guard**, nor on a band where you filled in your own power table, nor in SSB, AM and the digital modes, nor in FM with the computer's I/Q as the source. There is no setting for it. | PA off, unkey, held until PTT is released. | TX OFF: NO POWER MEASURED (TX off: no power measured) |
| Supply low | The supply reads 5.50 V or less. It clears from 5.52 V. Not seen to act: on a tester's radio it restarted at 5.6 V at the supply, while its own reading was about 6.0 V. | A key-up is refused. | LOW_VOLTAGE (TX off: battery low) |
| Supply high | The supply reads 18.01 V or more on HF (below 100 MHz), 17.51 V or more on VHF and UHF. | A key-up is refused. | HIGH_VOLTAGE (TX off: supply too high) |
| Watt protection | Forward power stays over the limit for 25 results in a row, or for 1250 ms of keyed time, weighted by the forward power over the limit (1 to 8 times), once at least 2 results in a row are over. A result under the limit and unkeyed time each fade the time by half of what passed, so short key-ups over the limit add up. One limit for every band, 1 to 50 W, default 20 W, always on; VHF and UHF stop at 6 W at most. Seen acting on a second test radio on 20 Dec 2026: set at 21 W, it stopped step-25 key-ups on 40 m and 12 m at 13.8 V. | PA off, unkey. | WATT PROTECTION and the reading, with a second line, below (TX off: over the watt limit) |
| Audio clock | The audio clock stops for 100 ms while keyed. | PA off, unkey. | NO TX: AUDIO CLOCK (TX off: audio clock stopped) |
| No SWR result | Keyed, and no SWR result for 250 ms. | PA off, unkey. | NO TX: NO SWR READING (TX off: no SWR reading) |

The TX timer is also the limit for a computer program that keys over USB CAT and then crashes or closes. Unplugging the cable ends such a key-up, and so does closing the port, but not in CW, where the DTR line is the key, and not when the program never raised DTR. Then the radio stays keyed until a PTT off comes or the timer runs out, so leave the timer on, and set it longer than 60 s only for as long as you need it. <!-- TX -->

A long transmission heats the PA. Once 150 s of the last 5 minutes were keyed, the power is held at step 10 at most, and the screen says so. Letting go doesn't end that by itself: the hold stays until less than 150 s of the last 5 minutes were keyed. After 240 s the next key-up is refused until enough time has passed. A Bluetooth mic takes the TX timer's setting when the radio starts, so a change reaches it only after a restart. The PA temperature lowers the power too, and ends the transmission at its limit. How warm the PA gets in 2 to 10 minutes at a high power step has not been measured: start low and watch the temperature. <!-- TX -->

The supply limits only refuse a key-up. A supply reading outside them never trips while keyed: the low and high limits set the key-up refusal and nothing else. What can trip a key-up that is under way is the PA temperature, the SWR trip, the watt protection, the TX timer, the audio clock and the SWR result check (`txpr_tick` in `firmware/txprotect/txprotect.c`). There is nothing to test by running the supply outside its limits, and it isn't needed.

The numbers for the supply limits are the stock firmware's, read from its code. The high side's clear points are the project's own, mirrored from the low side. The stock firmware's band split is read as HF below 100 MHz (medium confidence in the source).

The watt protection's two lines, with the readings: "WATT PROTECTION: 27.3 W > 20 W", then "TX OFF: LOWER PWR OR RAISE LIMIT". The number is an example. On VHF and UHF a reading that isn't known passes for the first 5 s at the lowest step, with the SWR trip live, then trips ("WATT READING NOT KNOWN", "V/UHF: LOWEST STEP ONLY"). VHF and UHF key-ups are refused today, so this is built, not seen.

The radio's own power reading comes from a curve measured on one PMR-171, so yours may differ ([chapter 5](05-transmitting.md)). The watt protection and the SWR trip don't depend on it alone: the watt limit takes the larger of the shown watts and 14.12 times the stock's own reading, so it works with the scale at 100 %. The scale never changes the SWR. <!-- TX -->

Every protection trip ends an A-CALL run (a refused key-up and the TX timer end one too), and each trip tells the app's links the moment it happens: PTT off, with the trip's reason code, even when the same reason was told a moment before (merged since test.11, tested on a computer; pull requests #154 and #157). These are built and tested on a computer. On 16 Dec 2026, on a build after test.11, the SWR trip acted quickly on 60 m at an SWR of 4 by an outside meter. On 24 Dec 2026, on test.13 with the trip at 3, it acted on 40 and 20 m at an SWR over 3, after about 0.3 s on 20 m. <!-- TX -->

<!-- source: firmware/txprotect/txprotect.c, firmware/txprotect/txprotect.h, firmware/txrefuse/txrefuse.c, README.md, docs/public/release-notes-test11.md -->

## If the audio stops in receive

If the audio clock stops while you receive, the radio starts its audio again after a second. If the clock stays stopped for another second, or stops again after three such starts, the radio saves your settings and restarts itself once. Tested on a computer, not yet on a radio.

| Screen text | What it means |
|---|---|
| Restarted: the audio had stopped | The radio restarted itself to bring the audio back. If you hear the receiver, there is nothing to do. |
| No audio: turn the radio off and on | Starting the audio again didn't help, and the radio won't restart itself again for it. Turn it off with the power key, which saves your settings, and on again. |

It restarts itself for this again only once the audio has run for 10 minutes without a stop, and not in the first 10 minutes after a crash. With the supply at 5.50 V or less, or under your Low voltage cutoff when that is on, it restarts without saving: changes since the last save are lost.

<!-- source: firmware/uitime/audiostall.h, uhsdr/mchf-eclipse/drivers/ui/ui_driver.c (UiDriver_AudioStall, UiDriver_AudioSave) -->

## Key-up refusals from your TX settings

| Screen text | What it means |
|---|---|
| TX lock is on | TX lock is on. |
| TX off: outside the filters | The frequency is outside what the radio's filters and power amplifier cover. |
| TX off: pick a region first | The TX range is Regional and no region is set. |
| TX off: outside your TX range | The frequency is outside the selected region's bands. |
| TX off: outside wide open | The frequency is outside Wide open's limits. |
| TX off: unknown TX range, unknown region, this mode can't send | A setting holds a value the radio doesn't know. Set it again. |
| TX off: filter board unknown, no filter for this freq, filter mismatch, low-pass mismatch, band filter not set | The radio's band filters don't match what the frequency needs. |
| TX off: DMR TX not traced yet | DMR transmit isn't built. |
| TX off: receive-only firmware | This build can't transmit. |
| TX off: firmware not complete | Part of the firmware is missing or wrong: writing it from a USB stick stopped too early, or the file itself was cut short. Receive still works. Switch the radio off and on first. If it says so again, download the file again and write it again, by stick or by cable ([chapter 2](02-install-update-back.md)). |
| TX off: model not known | The radio's board isn't one the firmware knows. |
| TX off: no calibration loaded | The calibration wasn't found at start-up. |
| TX off: FM broadcast is open | The broadcast FM receiver is on. Close it. |
| TX off: can't tune that freq | The radio couldn't set that frequency. |
| TX off: TX is disabled | Transmit is switched off. |
| TX off: busy, press again | Another action was using the radio. |
| TX off: no TX while hopping | Hopping is on. |
| TX off: Crypt can't seal mode | The encryption can't be used in this mode. |
| TX off: TX switching failed, unkey failed, restart | The radio's switching didn't work. Turn the radio off and on. |
| TX off: TX IF not known | Your radio's TX value is missing or out of range. |
| TX off: V/UHF drive not known, FM direct path not known, meter cal not known | A value for this band isn't known yet. |
| TX off: FM IF path not known | FM below 30 MHz goes through the IF path, and how that path works on this board isn't known yet: on the PMR-171 it's known only for board variant A 2. |
| TX off: FM path changes here | You moved the dial across 30 MHz while keyed in FM. FM takes another path there, so TX stops; key again at the new frequency. |
| TX off: CW practice | CW practice is on. Key-ups are refused while it is. |
| TX off: stray signals, 10/6/2 m | The radio can send stray signals on 10 m, 6 m and 2 m ([chapter 5](05-transmitting.md), TX range and region). For a dummy load or tests, turn on Settings › Transmit › 10 m and 6 m TX. No setting turns 2 m on yet. |
| TX off: FM only on this band | This band sends in FM only. |
| TX off: 70 cm needs mic audio | 70 cm sends the microphone's sound only. Set the TX audio source to the microphone. |
| TX off: 70 cm: narrow FM only | 70 cm sends FM with the 2.5 kHz deviation only. Turn the 5 kHz deviation off. |
| TX off: set off for channel | The channel you are on has its TX row set to off in the channel programmer ([chapter 3](03-keys-and-screens.md), Channel mode). Turn the row on, pick another channel or go to the VFO. |
| NO TX: SETTING (TX off: SWR/timer/watt setting) | One of those settings is out of range. Set it again. |
| NO TX: PA TEMP, NO TX: BATTERY, NO TX: FREQ (TX off: PA temp unknown, battery unknown, TX frequency unknown) | The reading is missing or out of its range (PA -40 to 125 °C, supply 1.00 to 50.00 V). |
| TX off: TX values not known, TX path not known here | This band's TX switching values aren't known for this radio. |

A start-up row checks the PA temperature and shows ok, or failed in red.

Gap: the meaning column is written from the message table and the notes beside each reason. A few ("busy, press again", "TX switching failed") have no longer description in the sources. Check each on the radio.

<!-- source: firmware/txrefuse/txrefuse.c, firmware/txpolicy/txpolicy.h, firmware/txprotect/txprotect.h, README.md -->

## New in test.13

Since test.11 (built, not seen on a radio unless a line says so): <!-- TX -->

- Your voice from the microphone in narrow FM on 6 m goes out by a chip of its own, which has a power loop. The loop stops at each power step's share of the band's level (pull request #36, issue #15), but a key-up starts at the loop's lowest level, so expect a few watts at any step: 3.0 W at step 10 at first, on one radio. The watts shown on 6 m haven't been checked against an outside meter, in any mode. <!-- TX -->
- Up to test.15, voice in narrow FM from the microphone on 10 m went the same way, and its lowest level is about 14.5 W. So when the radio is hot, the heat guard's lower step does nothing there. The other protections read the real power on 10 m. With #318 10 m FM takes the same path as the other modes, and the step and the heat guard hold. Tested on a computer, not on a radio. <!-- TX -->
- The Power meter scale no longer lowers the noise floors, so a high scale no longer reads noise as a high SWR, and the watt limit stays at the stock's own factor at any scale (pull request #30). <!-- TX -->
- High reflected power with no forward power reads as a fault and counts toward the SWR trip (pull request #67). <!-- TX -->
- No false NO_SWR trip from the time before a key-up (pull request #86). <!-- TX -->
- The PA temperature limit as a setting, 40 to 70 °C, default 70 (pull request #48). <!-- TX -->
- One watt protection on every band, always on, one limit you set (1 to 50 W, default 20 W). The separate on/off and the VHF/UHF limit are gone. VHF and UHF keep a 6 W cap in the model table (pull requests #61 and #119). It acts near the limit you set at a scale of 100 %, as the watt limit takes the larger of the shown watts and 14.12 times the unscaled reading. <!-- TX -->
- The SWR trip also trips on weighted keyed time (pull request #118), so a high SWR trips sooner than 25 results. <!-- TX -->
- The watt protection trips on weighted keyed time the same way, so short key-ups over the limit add up and trip (issue #103). <!-- TX -->
- Until the V/UHF meter factor is measured, a watt reading that isn't known on V/UHF passes the watt protection at the lowest power step only, for 5 s from the key-up, while the SWR trip is on and the TX timer is on. The screen then shows "WATT READING NOT KNOWN / V/UHF: LOWEST STEP ONLY". After 5 s, at any other step, in a tune or an SWR sweep, an unknown reading trips as before. On HF an unknown reading still counts as over the limit (pull request #134). <!-- TX -->
- Range 1 runs to step 25, with the trips tested above step 12 (pull request #105). <!-- TX -->
- The text "PA TX Power Factor is 0" at the TX switch no longer holds the radio for 3 s (1 s in the menu): it shows on the message line instead. Before, that wait also held up the SWR, watt and temperature trips, the TX timer and the release of PTT (pull request #178). <!-- TX -->
- No SWR trip from the time before a VOX drive switches on (pull request #102). <!-- TX -->
- The power average restarts at each key-up, and a failed read is dropped (pull request #163). <!-- TX -->
- A limit on long sending, and power capped as the PA heats (pull request #299). Its figures are placeholders until the PA's heat has been measured. <!-- TX -->

<!-- source: pull requests #30, #36, #48, #67, #86, #102, #163, #299, docs/reports/power-run-16dec.md -->

## Later

There is no supply-current stop, and none is planned: no current can be read on the radio. The V/UHF key-up is still refused; the drive values for it are in pull request #333, not in any build. <!-- TX -->

State of the protections: SWR trip, TX timer, watt protection, PA temperature, supply limits, audio clock and no-SWR-result are built. The SWR trip acted on 60 m at an SWR of 4 on 16 Dec 2026, and on 40 and 20 m at an SWR over 3 on 24 Dec 2026 (seen, in part: the other protections weren't seen). <!-- TX -->

<!-- source: firmware/txprotect/txprotect.h, firmware/txprotect/txprotect.c, docs/reports/swr-trip-103.md, CHANGELOG.md, docs/reports/stable-plan.md, pull requests #48, #61, #102, #107, #118, #119, #134, #154, #157, #163, #178 -->

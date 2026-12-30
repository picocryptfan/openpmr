# 6. Protections and their messages

These watch the radio on every key-up. Lock and range settings are in [chapter 5](05-transmitting.md). When one acts, the radio stops transmitting and the screen says why. <!-- TX -->

## The protections

| Protection | When it acts | What the screen says |
|---|---|---|
| SWR trip | The SWR stays over your setting for a moment (2 to 10, default 3, never off). The higher the SWR, the sooner. A tune or sweep trips only over 10, so don't repeat TUNE into a bad load. <!-- TX --> | VSWR-HIGH, or TX off: SWR too high |
| TX timer | You've keyed longer than the setting: 40 to 60 s (default 60), 2, 3, 5 or 10 min, or off. <!-- TX --> | TOT-TIMER, or TX off: TX timer ran out |
| PA temperature | The PA reaches your PA temp limit (40 to 70 °C, default 70). Transmitting stops until the PA is 6 °C cooler. <!-- TX --> | HIGH_TEMP, or TX off: PA too hot |
| Long sending | You've been keyed for half of the last 5 minutes: about 4 W at most. For 80 % of them: the next key-up waits until that falls to 60 %. <!-- TX --> | LONG TX: 4 W AT MOST, then NO TX: DUTY LIMIT, PA COOLING |
| No power out | A steady carrier (CW with the key down, FM or TUNE) measures no power for half a second. A relay may be stuck, a cable broken or the meter failed. <!-- TX --> | TX OFF: NO POWER MEASURED |
| Watt protection | Forward power stays over your limit (1 to 50 W, default 20, always on; 6 W at most on VHF and UHF). <!-- TX --> | WATT PROTECTION with the reading, or TX off: over the watt limit |
| Supply | 5.5 V or less, or 18 V or more (17.5 V on VHF and UHF). It only refuses a key-up; it doesn't cut one off. <!-- TX --> | TX off: battery low, or TX off: supply too high |
| Audio clock, SWR reading | The audio clock stops, or no SWR result comes, while you're keyed. <!-- TX --> | NO TX: AUDIO CLOCK, or NO TX: NO SWR READING |

A trip holds until you let go of PTT, and then the next press transmits. The TX timer and the watt limit unkey too. <!-- TX -->

What to know:

- The TX timer is also what ends a program's key-up if it crashes or closes. Unplugging the cable ends it too, and so does closing the port, if that lowers the DTR line. In CW, where DTR is the key, that takes 15 seconds with DTR low and no CAT command. Some programs leave DTR up when they close, and some never raise it: then the timer is what ends it. So keep the timer on, and set it longer than 60 s only for as long as you need. A tune, a sweep, a KEYER clip and KISS packets stop sooner than the timer (60 s at most; a tune 40 s), and VOX and a Bluetooth mic stop after 3 minutes. <!-- TX -->
- A warm PA gets less power before it reaches the limit. "PA throttle from" (Settings › Transmit and the PA panel, 40 to 65 °C, default 50) sets where that starts: from there the radio gives 15 W at most, 5 °C on 10 W, 10 °C on 5 W, on every band. From 5 °C under the PA temp limit it gives the lowest step until you unkey, whatever the throttle is set to. At the defaults that is 50, 55, 60 and 65 °C. It comes back 3 °C lower. Below the throttle temperature heat holds nothing back, unless you set the throttle later than 5 °C under the limit: then the lowest step still comes there. With the throttle off, only the limit acts. <!-- TX -->
- The radio holds power by whole steps, so what goes out is up to a step under those figures: between about 13 and 15 W, 6.5 and 10 W, and 3 and 5 W on 80, 40, 20 and 17 m, by the built-in power table. A power you set under them isn't lowered, unless it is within a step of them. On a band with no power table the steps are 20, 15 and 10, and step 10 for long sending. <!-- TX -->
- FM on 10 m, where the radio's separate FM chip makes it, gives about 15 W at any step, so heat and long sending can't lower it. Only the stop at the PA temp limit protects it. <!-- TX -->
- Whatever holds the power under what you set is named beside it on the main screen, in the Power panel and in the app, in receive too: "hot 57C" is the PA's heat, "long TX" the long-sending rule, "watt limit" your Watt protection, "stray signal" a power the radio skips on this band, "low volts" the supply. <!-- TX -->
- Long transmissions heat the PA. How warm it gets in several minutes at high power has not been measured, so start low and watch the temperature. The long-sending figures are placeholders until then. <!-- TX -->
- No power out has no setting. It watches only where the built-in power table says the carrier should be 3 W or more, on HF, from about 11.5 V. Under 3 W, on a band where you filled in your own power table, and in SSB, AM and digital modes, there is no such guard. <!-- TX -->
- The watt limit uses the larger of the shown watts and the stock's own reading, so it still works if your power meter scale is off. The scale never changes the SWR trip. The watts come from a curve measured on one PMR-171. <!-- TX -->
- The SWR trip has been seen to act on 60 m at an SWR of 4, and on 40 and 20 m at an SWR over 3. The watt protection was seen at a 21 W limit on 40 and 12 m. The rest are built and tested on a computer. <!-- TX -->
- There is no supply-current stop, and none is planned: the radio can't read the current. <!-- TX -->

<!-- source: firmware/txprotect/txprotect.c, firmware/txprotect/txprotect.h, firmware/txrefuse/txrefuse.c, README.md, CHANGELOG.md -->

## Why a key-up is refused

| Screen text | What to do or what it means |
|---|---|
| TX lock is on | Turn TX lock off (Settings › Transmit, or hold PA). |
| TX off: outside the filters, outside your TX range, outside wide open | The frequency is outside what your TX range covers ([chapter 5](05-transmitting.md#tx-range-and-region)). |
| TX off: pick a region first | TX range is Regional and Region is not set. |
| TX off: stray signals, 10/6/2 m | TX on 10 m and 6 m is off until you allow it, and 2 m doesn't transmit yet. See [chapter 5](05-transmitting.md#10-m-and-6-m-off-until-you-allow-them). |
| TX off: FM only on this band, 70 cm needs mic audio, 70 cm: narrow FM only | 70 cm doesn't transmit yet. When it does, it will be FM only, from the microphone, with the 2.5 kHz deviation. No setting turns 2 m or 70 cm on yet. |
| TX off: meter not ready, wait | For the day 2 m or 70 cm transmits. The radio reads its power meter at rest first, about a second after you change to the band. Wait, then press again. If it stays, another transmitter may be near, or the meter may be faulty. |
| TX off: set off for channel | Turn the channel's TX row on, pick another channel or go to the VFO. |
| TX off: turn split off to sweep | The SWR sweep doesn't run with split on. |
| TX off: unknown TX range, unknown region, this mode can't send, NO TX: SETTING | A setting holds a value the radio doesn't know. Set it again. |
| TX off: FM broadcast is open | Close the broadcast FM receiver. |
| TX off: CW practice | Turn CW practice off. |
| TX off: no TX while hopping | Turn hopping off. |
| TX off: Crypt can't seal mode | Encryption can't be used in this mode. |
| TX off: FM IF path not known | FM below 30 MHz is known only on PMR-171 board variant A 2. |
| TX off: FM path changes here | While keyed in FM you tuned across 30 MHz, or between HF, 2 m and 70 cm. Key again. |
| TX off: DMR TX not traced yet | DMR transmit isn't built. |
| TX off: busy, press again | Something else was using the radio. Press again. |
| TX off: can't tune that freq | The radio couldn't set that frequency. |
| TX off: crashed, turn off and on | The radio restarted after a crash. Turn it off and on, or wait 10 minutes. |
| TX off: firmware not complete | Part of the firmware is missing or wrong. Turn the radio off and on. If it says so again, download the file again and write it ([chapter 2](02-install-update-back.md)). Receive still works. |
| TX off: no calibration loaded | The calibration wasn't found at start-up. Turn the radio off and on. |
| TX off: TX IF not known, model not known, meter cal not known, FM direct path not known, V/UHF drive not known | A value for your radio or this band is missing. The radio won't key on a guess. |
| TX off: filter board unknown, no filter for this freq, filter mismatch, low-pass mismatch, band filter not set | The radio's band filters don't match what the frequency needs. |
| TX off: TX switching failed, unkey failed, restart | The radio's switching didn't work. Turn it off and on. |
| TX off: no CAT poll for 120 s | A program keyed the radio and then went quiet. |
| NO TX: PA TEMP, NO TX: BATTERY, NO TX: FREQ | A reading is missing or out of range. |

The wording is from the firmware. A few of these have no longer explanation than this. If one surprises you, note it in your report ([chapter 9](09-troubleshooting.md)). <!-- TX -->

<!-- source: firmware/txrefuse/txrefuse.c, firmware/txpolicy/txpolicy.h, firmware/txprotect/txprotect.h -->

## If the audio stops in receive

If the audio clock stops while you receive, the radio starts its audio again after a second. If that doesn't help after a few tries, it saves your settings and restarts itself once.

| Screen text | What it means |
|---|---|
| Restarted: the audio had stopped | The radio restarted itself. If you hear the receiver, there is nothing to do. |
| No audio: turn the radio off and on | Restarting the audio didn't help. Turn it off with the power key, which saves your settings, and on again. |

With the supply at 5.5 V or less, or under your Low voltage cutoff, it restarts without saving, so changes since the last save are lost. Tested on a computer, not on a radio.

<!-- source: firmware/uitime/audiostall.h, uhsdr/mchf-eclipse/drivers/ui/ui_driver.c -->

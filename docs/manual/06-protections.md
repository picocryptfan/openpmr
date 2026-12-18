# 6. Protections and their messages

The protections are always on, in all three TX ranges. A protection that trips unkeys the radio and turns the power amplifier off. The trip is held until you release PTT and no key request has come for 0.5 s. A refused key-up shows its reason, and a TX mark on the main screen. <!-- TX -->

The texts below are the ones in the firmware's message tables. How they are laid out on the screen is not checked in this draft. The tables also hold a second, shorter name for each reason (for example VSWR-HIGH), which the link and the app may show.

Every limit is in a table keyed by the radio's model and board variant. The PMR-171's row is filled in. The TBR-119 and Q900 have none, so on them every key-up is refused (the text "TX off: no limits for model" is the one for a missing row).

## The protections

| Protection | Acts when | Then | Screen text |
|---|---|---|---|
| SWR trip | The SWR stays over your setting for 25 results in a row. Setting 2 to 10, default 3. There is no off. | PA off, unkey, held until PTT is released. | TX off: SWR too high (VSWR-HIGH) |
| TX timer | You've keyed longer than the setting, 40 to 60 s, or off. | PA off, unkey. | TX off: TX timer ran out (TOT-TIMER) |
| PA temperature | The PA reads 71 °C or more (over 70). It clears at 64 °C or less. | A key-up is refused. While keyed, the power goes to the lowest step. | TX off: PA too hot (HIGH_TEMP) |
| Supply low | The supply reads 5.50 V or less. It clears from 5.52 V. | A key-up is refused. | TX off: battery low (LOW_VOLTAGE) |
| Supply high | The supply reads 18.01 V or more on HF (below 100 MHz), 17.51 V or more on VHF and UHF. | A key-up is refused. | TX off: supply too high (HIGH_VOLTAGE) |
| Watt limit | Forward power stays over the limit for the same count of results in a row. HF 21 W, VHF/UHF 6 W (from 100 MHz), each 1 to 50 W, on by default. | PA off, unkey. | TX off: over the watt limit, with a second line. |
| Audio clock | The audio clock stops for 100 ms while keyed. | PA off, unkey. | TX off: audio clock stopped |
| No SWR result | Keyed, and no SWR result for 250 ms. | PA off, unkey. | TX off: no SWR reading |

Gap: the sources don't say whether a supply reading outside its limits also trips while keyed. Check on the radio.

The numbers for the supply limits are the stock firmware's, read from its code. The high side's clear points are the project's own, mirrored from the low side. The stock firmware's band split is read as HF below 100 MHz (medium confidence in the source).

The watt limit's second line, with the readings: "TX OFF: 24.3 W OVER 21 W HF", then "LOWER POWER OR WATT LIMIT OFF". The number is an example.

The SWR trip and the watt limit act on the radio's own meter, which reads far low until you set the Power meter scale ([chapter 5](05-transmitting.md)). Until then they don't protect you. <!-- TX -->

These are built and tested on a computer. On 16 Dec 2026, on a build after test.11, the SWR trip acted quickly on 60 m at an SWR of 4 by an outside meter. <!-- TX -->

<!-- source: firmware/txprotect/txprotect.c, firmware/txprotect/txprotect.h, firmware/txrefuse/txrefuse.c, README.md, docs/public/release-notes-test11.md -->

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
| TX off: V/UHF drive not known, FM >28 MHz not known, meter cal not known | A value for this band isn't known yet. |
| TX off: CW practice | CW practice is on. Key-ups are refused while it is. |
| TX off: SWR/timer/watt setting | One of those settings is out of range. Set it again. |
| TX off: PA temp unknown, battery unknown, TX frequency unknown | The reading is missing or out of its range (PA -40 to 125 °C, supply 1.00 to 50.00 V). |
| TX off: TX values not known, TX path not known here | This band's TX switching values aren't known for this radio. |

A start-up row checks the PA temperature and shows ok, or failed in red.

Gap: the meaning column is written from the message table and the notes beside each reason. A few ("busy, press again", "TX switching failed") have no longer description in the sources. Check each on the radio.

<!-- source: firmware/txrefuse/txrefuse.c, firmware/txpolicy/txpolicy.h, firmware/txprotect/txprotect.h, README.md -->

## Fixed after test.11

These are merged and come in the next build: <!-- TX -->

- FM on 10 m from 28 MHz: the power loop stops at each power step's share of the band's level (pull request #36, issue #15), but a key-up still starts at the loop's lowest level, so expect several watts at any step until that is fixed too. <!-- TX -->
- The Power meter scale no longer lowers the noise floors, so a high scale no longer reads noise as a high SWR, and the watt limit stays at the stock's own factor at any scale (pull request #30). <!-- TX -->
- High reflected power with no forward power reads as a fault and counts toward the SWR trip (pull request #67). <!-- TX -->
- No false NO_SWR trip from the time before a key-up (pull request #86). <!-- TX -->
- The PA temperature limit as a setting (pull request #48), below. <!-- TX -->

<!-- source: pull requests #30, #36, #48, #67, #86, docs/reports/power-run-16dec.md -->

## Coming

- One watt protection on every band, always on, with one limit you set (1 to 50 W, default 21 W). The separate on/off and the VHF/UHF limit go away. VHF and UHF keep a 6 W cap in the model table. Pull request #61, open. It acts on real watts only once the Power meter scale is set. Not in any build yet. <!-- TX -->
- The PA temperature limit as a setting: 40 to 70 °C, default 70, never past the model's row. At the limit the PA turns off and the radio unkeys, held until PTT is released. A key-up is refused from the limit until 6 °C under it, and at 5 °C under the limit the power drops to step 1 for the rest of the key-up. An unknown or out-of-range PA reading refuses key-up, and trips while keyed. With the default 70 it acts at 70, not 71. Pull request #48, merged after test.11: in the next build, not in test.11. <!-- TX -->

<!-- source: pull request #61, pull request #48 -->

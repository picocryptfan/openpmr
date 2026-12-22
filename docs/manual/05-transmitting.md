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

Gap: the outer limits of Wide open ("TX off: outside wide open") aren't given in the sources for this draft.

<!-- source: docs/settings-app.md §1, firmware/txpolicy/txpolicy.c, firmware/txrefuse/txrefuse.c, README.md -->

## Power

- The power is a step from 1 to 30. The stock firmware sets 1 to 25, and step 25 is its full drive. Steps 26 to 30 are ours, and they show red wherever the step is shown (the main screen, the PA key's Power panel, Tune power). A new setting starts at step 5. Set it in the PA key's Power panel: Settings › Transmit has no row for it. The panel and Tune power offer steps up to the radio's top for the mode: 30, or 25 in FM and on the board variants that stop at 25. The main screen shows "PA H" at that top and "PA L" below it.
- Steps are not watts, and the watts at a step differ by band and mode (What has been tried, below). The radio's own meter reads far off (see the next heading).
- Tune power (Settings › Transmit) is a step as well (30 down to 1), or "as TX power". It is the power of the tune carrier.
- UHSDR's five levels (full, 5 W, 2 W, 1 W, 0.5 W) are not shown. Watts come back once a measurement ties steps to watts.
- A channel keeps its own power step, level and DCS. A channel's step runs 1 to 30. In FM, or on a radio whose top is 25, a channel stored at 26 to 30 drives at 25.

Steps 26 to 30 go past the stock's full drive. Where the board's drive table allows it, each step above 25 adds drive by the same rule as the steps below it, and step 30 is 1.2 times step 25's drive. On a band where step 25 is already at the table's cap they add nothing. On the other board variants the radio holds the step at 25 and the screen shows "PA H 25 (30)" with the power marked modified. Which of these your radio does is not known from the code alone. The SWR trip, the watt protection, the PA temperature limit, the TX timer, TX lock and TX range read no step, so they hold at 26 to 30 as at any other. The stock's CAT apps set power with command 0x28 (0 to 100), and that reaches steps 1 to 25 only, so an app can't put the radio in the red steps by mistake; set 26 to 30 on the radio or in the OpenPMR app. No wattage is known for these steps, and they have not been tried on a radio. They wait on a harmonics check before 1.0. <!-- TX -->

Power range 1 now runs to step 25, the stock's full drive, as range 0 does (merged after test.11, in the CHANGELOG's "Not released yet" section). Before, a radio on range 1 stopped rising at step 12. Read this before you update: a range 1 radio left at step 13 to 25, a channel stored with such a step, or a tune set to "as TX power" gets the higher power at the first key-up. On 16 Dec 2026, FM into a tuned antenna on a test radio, the watt meter read 1.8 W at step 12 and 23 W at step 25 on 40 m, and 2 W and 22 W on 20 m (`docs/reports/power-steps-16dec.md`). Before your first key-up after this update, set the power step low, and use a load and a supply good for full power. Not tried on the radio. <!-- TX -->

Since test.11: a per-unit power table that turns a figure in watts into a drive step (pull request #53), built. Coming, in open pull requests and not in any build: one power setting in watts, from that table (pull request #66), and 80 m held to about 20 W at the top step (pull request #50). <!-- TX -->

<!-- source: development/hidden-settings.md, docs/public/release-notes-test11.md, README.md, pull request #53 -->

## Power meter scale

On 15 Dec 2026, FM on 40 m at step 25 put 23 to 25 W into an antenna by an outside meter while the radio's own meter read about 1 W. The radio's meter reads far low. The watt limit does not wait for the scale: it takes the larger of the shown watts and 14.12 times the unscaled reading (the stock firmware's own factor), so at 100 % it already acts near the limit you set, even though the shown watts stay low. A scale set too high can make it act sooner, never later (`firmware/meters/meters.h`, `METERS_LIMIT_X100`; the code notes that the factor has not been measured on the PMR-171). A tester reported that on 40 m a 21 W limit tripped at about 22 W. The scale never changes the SWR, so it doesn't change the SWR trip. What it fixes is the radio's own power reading. <!-- TX -->

Power meter scale (Settings › Transmit) runs 50 to 5000 % and starts at 100. It scales the forward and reflected power the radio shows, and the shown watts the watt limit also reads. The SWR is the same at any scale. To set it, you need an outside wattmeter between the radio and the antenna:

1. On 40 m, in FM, with TX lock off, key up for 3 s at steps 5, 10, 15 and 25. Note the outside watts and the radio's reading each time.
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

- Don't key FM on 10 m from 28 MHz up. There a low step can put out far more than it asks: step 1 gave 21 W on 10 m FM on 16 Dec 2026, on a build after test.11 without the fix (`docs/reports/power-steps-16dec.md`), and 14.7 W on 28.500 MHz FM on 20 Dec 2026 (the test.12 release notes). Both are in issue #15. Pull request #36, merged since test.11, fixes it only in part: the power loop stops at the step's share of the band's level, but a key-up still starts at the loop's lowest level, and on a tester's radio that gave more than 6.5 W at step 1 from the first cycle. Until that is fixed too, expect several watts at any step on FM from 28 MHz; from the code, 6 m FM starts the same way. <!-- TX -->
- A recalled channel can come up in another mode than the one saved. Check the mode on the screen before you transmit on a channel. Pull request #98, open, fixes it. <!-- TX -->
- On test.11 a tune on FM from 28 MHz keys as plain FM, whichever tune it is: the tune carrier, the SWR sweep or the tuner. Pull request #191, merged since test.11 and not in that build, refuses every such tune ("TX off: FM >28 MHz not known"); it is tested on a computer. <!-- TX -->
- Holding keys 1 to 4, on the radio or on the app's front panel, starts that key's A-CALL slot, which can transmit. Don't hold them unless you mean to send. <!-- TX -->

1. Set the power step to 1 in the PA key's Power panel, set Tune power (Settings › Transmit) to step 1 (not "as TX power"), and switch the TX timer on at 40 to 60 s. Then turn TX lock off. Step 1 is not low power in FM on 10 m: on a second test radio 10 m FM gave about 14.5 W at step 5 with the FM power loop already at its lowest level, and steps 1 and 2 use that same level, so a first 10 m FM key-up can be about 15 W: have an antenna and a meter ready for that. <!-- TX -->
2. Key up with PTT first, on a band your antenna matches. Watch the red power bar and your SWR meter. <!-- TX -->
3. Step the power up slowly. HF only. No step above what your antenna and meter are rated for. <!-- TX -->

Report the band, frequency, mode, power step and what your outside meters read.

<!-- source: docs/tester-guide.md, README.md, docs/reports/power-steps-16dec.md, issue #15, pull requests #36, #98, #81 -->

## Ways to key up

PTT on the mic, CAT and the app's Hold to transmit all key up through the same TX rules and protections. So do the other things that can key the radio on their own: VOX, when the TX audio source is USB audio (any sound from the PC over the threshold keys it; after a refused or ended key-up it stays locked until VOX is turned off and on: `firmware/vox/vox.h`), the CW beacon (sent by the typed-CW sender, `pmr171_cwtext_glue.c`), the APRS beacon, and the frames a link or a KISS TNC sends on FM at 1200 baud (`pmr171_aprs_glue.c`). Keep VOX off and the beacons off unless you mean to transmit. A CAT frequency change while keyed doesn't move the transmit frequency. A CAT key-up ends when the link it came on goes: the USB cable pulled or the host suspending it, the app's link dropping, or the Bluetooth module disconnecting. A key-up that came on another link stays. The serial port has no line state to watch, so a key-up that came on it doesn't end when the cable goes (merged since test.11, tested on a computer; pull request #162). PTT by the virtual RTS line is off by default and goes through the same rules. Leave it off unless you need it: with it on, a program on the computer that raises the RTS line keys the radio, and some programs raise it as soon as they open the USB port. The wired mic PTT is read. <!-- TX -->

A key-up that is refused says why, with a TX mark on the main screen. A refused key-up keeps its first reason. <!-- TX -->

<!-- source: README.md, docs/public/release-notes-test11.md -->

## The tune carrier

Hold `.` to send a carrier for tuning. Any key, PTT or 30 seconds ends it, whatever the TX timer is set to. It refuses while a tune or an SWR sweep runs. <!-- TX -->

<!-- source: docs/tester-guide.md -->

## The radio's own tuner

A short press of TUNE switches the tuner on and off ("Tuner on", "Tuner off"). The T icon shows the state. Holding TUNE says "Tune held off: relays untested" and sends nothing. The tuner's relays haven't been tested, so on HF use an external tuner or a band your antenna already matches. <!-- TX -->

Since test.11, built: the tuner's bypass and sides follow the stock's wanted positions, not its latched copy (pull request #124). Coming, in open pull requests and not in any build: driving the relays in the radio's image (#113), tuning by the TX frequency with no key-up while a relay moves (#104), tuning at the band's readable power step (#133), a tune's time stop keeping its best set (#138), auto tune starting only from a reading of at least 0.25 W forward (#135), auto tune at SWR 2.0 by default, so a short TUNE press arms it, and never after a transmission keyed by CAT, the app, a digital mode or the beacon; a computer on the mic jack, keyed by its PTT line, counts as you, and the strip shows AT instead of T while auto tune is armed (#233) and the saved matches listed and cleared over the link (#115). <!-- TX -->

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
| The tuner | relays untested; held off |
| FT8 and FT4, JS8, WSPR, Olivia, A-CALL | built, not tried on air <!-- TX --> |

<!-- source: README.md, docs/public/release-notes-test11.md, docs/reports/power-run-16dec.md, docs/reports/tune-fm28.md, uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cat_glue.c -->

## State of each transmit feature

| Feature | State |
|---|---|
| TX lock, TX range, Region | built; whether they were seen on a radio is not known |
| Custom regions | later |
| Power as steps 1 to 25 | works in part: seen on 40 m FM, and SSB by step on nine HF bands on a second test radio; steps aren't watts |
| Power steps 26 to 30 | built, not tried on a radio <!-- TX --> |
| Power in watts | coming (#66) |
| Power meter scale | built; the radio's own meter still reads far low until you set it |
| FM and CW on every HF ham band, 160 m to 10 m | works in part, 16 Dec 2026, by an outside meter; CW on 30 m and 15 m unclear |
| AM, DIGI at full power | built, not measured |
| VHF and UHF TX | not yet: refused with a reason, after the power meter work |
| The radio's own tuner | not yet: relays untested, tunes held off |
| The tune carrier | built |
| Transmitting while hopping | not yet: refused |
| A-CALL, FT8 CQ, PTT by RTS | built |

The full list of what is missing is in [chapter 10](10-what-it-doesnt-do-yet.md). <!-- TX -->

## When the start-up checks fail

- With no calibration found, or a calibration value out of range, the radio says "No calibration found: TX off" and won't transmit. A screen text reads "TX off: no calibration loaded".
- The first start after installing over stock can fail to set up OpenPMR's settings store. TX then says "TX off: no calibration loaded" and settings aren't kept. Turn the radio off and on again. Whether a USB stick install does this is not known.
- "TX off: TX IF not known": your radio's own TX value is missing or out of range. It is never keyed on a guessed value.
- "TX off: model not known", "TX off: receive-only firmware", "TX off: V/UHF drive not known" and "TX off: meter cal not known": each says a value or the model isn't known, and the radio won't key up until it has the value.

<!-- source: docs/tester-guide.md, README.md, firmware/txrefuse/txrefuse.c, development/hidden-settings.md -->

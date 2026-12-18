# 5. Transmitting

Only your own settings restrict where the radio transmits: TX lock and the TX range. The protections in [chapter 6](06-protections.md) are always on. <!-- TX -->

All of this is built to transmit and has been tried on one radio. On 16 Dec 2026, a build after test.11 went out in FM and CW on every HF band from 160 m to 10 m (What has been tried, below). Treat your first key-up as the test. <!-- TX -->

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

- The power is a step from 1 to 25, as the stock firmware sets it. Step 25 is full drive. A new setting starts at step 5. Set it with the PA key's Power panel or Settings › Transmit.
- Steps are not watts, and the watts at a step differ by band and mode (What has been tried, below). The radio's own meter reads far off (see the next heading).
- Tune power (Settings › Transmit) is a step as well, or "keep current". It is the power of the tune carrier.
- UHSDR's five levels (full, 5 W, 2 W, 1 W, 0.5 W) are not shown. Watts come back once a measurement ties steps to watts.
- A channel keeps its own power step, level and DCS.

In the next build: a per-unit power table that turns a figure in watts into a drive step (pull request #53, merged after test.11). Coming: one power setting in watts, from that table (pull request #66), and 80 m held to about 20 W at the top step (pull request #50), both open. <!-- TX -->

<!-- source: development/hidden-settings.md, docs/public/release-notes-test11.md, README.md, pull request #53 -->

## Power meter scale

On 15 Dec 2026, FM on 40 m at step 25 put 23 to 25 W into an antenna by an outside meter while the radio's own meter read about 1 W. The radio's meter reads far low, and the watt limit and the SWR trip act on that low reading. So they don't protect you until the Power meter scale is set. <!-- TX -->

Power meter scale (Settings › Transmit) runs 50 to 5000 % and starts at 100. It scales forward and reflected power before the watt limit and the SWR trip see them. To set it, you need an outside wattmeter between the radio and the antenna:

1. On 40 m, in FM, with TX lock off, key up for 3 s at steps 5, 10, 15 and 25. Note the outside watts and the radio's reading each time.
2. Divide the outside watts by the radio's reading at each step.
3. If the four agree within 10 %, set Power meter scale to their mean times 100, to the nearest 10. 23 W against 1.0 W gives 2300.
4. If they don't agree, leave it at 100 and report the pairs.

Don't go above what your antenna and your meter are rated for. <!-- TX -->

On test.11 a high scale has a side effect: it also lowers the floors under which the radio treats its readings as noise, so at low steps noise can read as a high SWR and trip the SWR protection, even into a good load. The fix, pull request #30, is in the next build. <!-- TX -->

Known: the radio showed no SWR where an outside tuner's meter read 1.9, and the scale doesn't change SWR. Don't rely on the radio's SWR trip yet. CW gave about 10 W where FM gave 23 to 25 W at the same step. The cause isn't found. <!-- TX -->

<!-- source: README.md, docs/public/release-notes-test11.md -->

## Your first key-up

Never key up without an antenna or a dummy load connected. A dummy load rated for the power is the safest load for your first test. Use an antenna matched for the band, a clear frequency, and be ready to stop. <!-- TX -->

On test.11: <!-- TX -->

- Don't key FM on 10 m from 28 MHz up. There a low step can put out far more than it asks: step 1 gave about 21 W on 10 m FM on 16 Dec 2026, on a build after test.11 without the fix (issue #15). Pull request #36, in the next build, fixes it only in part: the power loop stops at the step's share of the band's level, but a key-up still starts at the loop's lowest level, and on a tester's radio that gave more than 6.5 W at step 1 from the first cycle. Until that is fixed too, expect several watts at any step on FM from 28 MHz; from the code, 6 m FM starts the same way. <!-- TX -->
- A recalled channel can come up in another mode than the one saved. Check the mode on the screen before you transmit on a channel. Pull request #98, open, fixes it. <!-- TX -->
- Holding keys 1 to 4, on the radio or on the app's front panel, starts that key's A-CALL slot, which can transmit. Don't hold them unless you mean to send. <!-- TX -->

1. In Settings › Transmit, set TX power and tune power to their lowest step (not "keep current"), and switch the TX timer on at 40 to 60 s. Then turn TX lock off. <!-- TX -->
2. Key up with PTT first, on a band your antenna matches. Watch the red power bar and your SWR meter. <!-- TX -->
3. Step the power up slowly. HF only. No step above what your antenna and meter are rated for. <!-- TX -->

Report the band, frequency, mode, power step and what your outside meters read.

<!-- source: docs/tester-guide.md, README.md, docs/reports/power-steps-16dec.md, issue #15, pull requests #36, #98, #81 -->

## Ways to key up

PTT on the mic, CAT and the app's Hold to transmit all key up through the same TX rules and protections. A CAT frequency change while keyed doesn't move the transmit frequency. PTT by the virtual RTS line is off by default and goes through the same rules. Leave it off unless you need it: with it on, a program on the computer that raises the RTS line keys the radio, and some programs raise it as soon as they open the USB port. The wired mic PTT is read. <!-- TX -->

A key-up that is refused says why, with a TX mark on the main screen. A refused key-up keeps its first reason. <!-- TX -->

<!-- source: README.md, docs/public/release-notes-test11.md -->

## The tune carrier

Hold `.` to send a carrier for tuning. Any key, PTT or 30 seconds ends it, whatever the TX timer is set to. It refuses while a tune or an SWR sweep runs. <!-- TX -->

<!-- source: docs/tester-guide.md -->

## The radio's own tuner

A short press of TUNE switches the tuner on and off ("Tuner on", "Tuner off"). The T icon shows the state. Holding TUNE says "Tune held off: relays untested" and sends nothing. The tuner's relays haven't been tested, so on HF use an external tuner or a band your antenna already matches. <!-- TX -->

<!-- source: docs/tester-guide.md, README.md -->

## What has been tried

| What | State |
|---|---|
| FM and USB on 40 m | works, by the radio's own meter in test.9 (9 Dec 2026), and FM at step 25 on 15 Dec 2026 |
| CW | about 10 W at step 25 on an earlier build on 15 Dec 2026; test.11 no longer refuses CW key-ups and puts the carrier where the stock firmware does, not yet seen <!-- TX --> |
| SSB at full power | not measured; whether it goes out on the right sideband isn't checked on a receiver <!-- TX --> |
| FM and CW at step 25, 160 m to 10 m | works on a build after test.11 (16 Dec 2026), by an outside meter through an outside tuner: FM 14 to 27 W, CW 4 to 22 W. On 30 m and 15 m the tuner couldn't tune for CW, so those two CW readings may not be the radio's output <!-- TX --> |
| The sub-tone on 10 m from 28 MHz, DIGI | built, not checked <!-- TX --> |
| 2 m and 70 cm | refused with a reason; VHF and UHF TX come after the power meter work <!-- TX --> |
| Transmitting while hopping | refused <!-- TX --> |
| The tuner | relays untested; held off |
| FT8 and FT4, JS8, WSPR, Olivia, A-CALL | built, not tried on air <!-- TX --> |

<!-- source: README.md, docs/public/release-notes-test11.md, docs/reports/power-run-16dec.md -->

## When the start-up checks fail

- With no calibration found, or a calibration value out of range, the radio says "No calibration found: TX off" and won't transmit. A screen text reads "TX off: no calibration loaded".
- The first start after installing over stock can fail to set up OpenPMR's settings store. TX then says "TX off: no calibration loaded" and settings aren't kept. Turn the radio off and on again. Whether a USB stick install does this is not known.
- "TX off: TX IF not known": your radio's own TX value is missing or out of range. It is never keyed on a guessed value.
- "TX off: model not known", "TX off: receive-only firmware", "TX off: V/UHF drive not known" and "TX off: meter cal not known": each says a value or the model isn't known, and the radio won't key up until it has the value.

<!-- source: docs/tester-guide.md, README.md, firmware/txrefuse/txrefuse.c, development/hidden-settings.md -->

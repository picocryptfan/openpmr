# swr-rest: the reflected detector's rest off the HF SWR

29 Dec 2026, branch `swr-rest` from a89c75f78. Host tests only, no radio, nothing keyed. Known issue 5 (audit 7, B6), after the study in [reflected-offset.md](reflected-offset.md). The mend is behind `PMR171_SWR_REST` (`firmware/meters/meters.h`), 0 in every build, so known issue 5 stays as it is.

## 1. The study against today's code

- Still true: the curve, the 0.05 W and 0.08 W floors, the 10 % and 5 % share and its sawtooth, so the SWR table for a 24 mW rest and a perfect load; the rest count as the cause; the record's SWR as the highest result of the rise.
- Changed by #406: reflected takes the factor of the stock's band at the TX frequency. The study's "within 0.6 dB across four bands" came from test.11's factors; for today's it is not known.
- Changed since: the shown forward watts come from the counts curve, so "7 to 13 times below true" is no longer on the screen. The SWR still uses the stock's own watts, in which every threshold here is given ("stock W").
- Changed since: the record has the counts at rest, first and steady (TXL4). The trip's keyed time and the automatic tune both ignore results under 0.25 stock W, so the rise's 2.0 to 2.6 (0.08 to 0.11 stock W) no longer adds up over short key-ups. The 25 results in a row still count them.

## 2. The choice: option A, bounded

Option C alone leaves the shown SWR wrong and takes results away from the trip. Option A as the study has it (the rest off at every power) lowers real mismatches too. So:

1. What comes off is fixed: the watts of 68 counts, the highest rest recorded. The count read before a key-up only says whether to correct, never how much, so a rest read wrong can't take more off.
2. It fades to nothing at 0.08 stock W of reflected (118 counts), where the code already says reflected power is seen. From there up the reading is master's, bit for bit.
3. It acts only with forward at 12 x 0.08 stock W x the coupling factor or more. Under that a rest could hide a real SWR well over 1.5, and the reading stays master's.
4. It never raises a reading.

What master shows and what this shows, rest 68, by the forward detector's bench fit for both detectors ("same" is bit for bit):

| True W | Good load, factor 100 | Good load, factor 70 | True 1.5, 100 | True 2.0, 100 | True 3.0, 100 | True 10, 100 |
|---|---|---|---|---|---|---|
| 0.5 | 2.71, same | 1.62, same | 2.71, same | 2.71, same | 2.79, same | 8.68, same |
| 1 | 1.80, same | 1.51, same | 1.80, same | 1.80, same | 2.88, same | 8.80, same |
| 2 | 1.16, same | 1.11 to 1.00 | 1.16, same | 1.76, same | 2.90, same | 8.67, same |
| 3 | 1.39, same | 1.49 to 1.00 | 1.40, same | 1.77, same | 2.88, same | 8.53, same |
| 5 | 1.03 to 1.00 | 1.38 to 1.00 | 1.39 to 1.38 | 1.75, same | 2.84, same | 8.42, same |
| 10 | 1.40 to 1.00 | 1.27 to 1.00 | 1.38, same | 1.70, same | 2.75, same | 8.17, same |
| 20 | 1.28 to 1.00 | 1.19 to 1.00 | 1.34, same | 1.64, same | 2.66, same | 7.95, same |

The whole sweep (0.5 to 20 W, SWR 1 to 10, factors 50 to 150, rests of 45 to 72, moving up or down between the rest and the key-up) is `build/test_swr_rest table` and runs as a test.

- **The trip is never later.** Over 6.1 million pairs of counts, factors, nulls and trims, the highest SWR this lowers is 1.58, and the trip can't be set under 2. This needs no assumption about the detectors. Two copies of the TX protection in step, thresholds 2 to 10: 421 SWR trips, each on the same tick.
- **What is shown low:** in the sweep a real 1.4 can read 1.00 (at 1.5 W, 1.50 on master), and nothing over 1.7 changes. This assumes the reflected detector follows the forward one's fit, which is not measured, and at these counts it is under the fit's own range (0.65 to 16.2 W). The bench row settles it.
- **Not cured:** a good load under the least forward power, between 1.5 and 2 W true at factor 70 and between 4 and 5 W at 100, still reads up to 2.7. The study's two repeated readings (0.137 and 0.398 stock W forward, 24 mW reflected) are both under it.
- A finding, on master too: by the same fit a true 2.0 reads 1.5 to 1.8 from 1 to 20 W (factors 70 and 100), so a trip set at 2 would not act on it. That is the study's option E, not touched here.

## 3. Who takes the number

The shown SWR, the links, CAT, the trip (the larger of the two trims' readings), TUNE's own limit (10), the automatic tune, the tuner's search and the SWR sweep all take the corrected watts, from one place (`meters_power_scaled`). There is no SWR fold-back in `txprotect`. The 0.25 and 0.08 W gates, the no-forward fault, the carrier guard, the watt limit and the FM power loop read forward or the raw counts and don't change. The record's SWR is still the highest of the rise, so it can still say 2.6: read the screen, or the steady counts.

## 4. A real rest

Ten results (about 0.5 s) after an unkey say nothing; then ten in a row, both detectors between 41 and 72 counts (45 to 68 recorded, 4 of noise either side). Any result outside, or failing reads, takes it back until the next ten. No rest, a reflected count under 41 while keyed, another model, V/UHF or receive: master's reading. Power from outside that lifts a rest inside the range can't be told from a rest, and changes nothing that comes off. Each is a test.

## 5. Low power

A tune carrier of 0.17 stock W shows what it shows today, bit for bit, and never a 1.0 made here. Under 0.08 stock W the screen shows no SWR, as today. Master's own sawtooth dips near 1.0 at some powers; that is not changed under the least forward.

## 6. The bench row for Aram (it alone switches this on)

1. Image: this branch with the 0 of `PMR171_SWR_REST` in `meters.h` made 1. Dummy load on HF, ham bands, each key-up with Aram's own yes. FM carrier, 3 s.
2. Receive for 10 s on 80, 40, 20 and 15 m: the record's "now" counts. Pass: both detectors 41 to 72.
3. 50 ohm, about 1, 2, 5, 10 and 20 W: the screen's SWR and the record's steady counts. Pass: 1.2 or less from 5 W up, and reflected within 4 counts of rest at every power.
4. Straight after the 20 W key-ups: rest again. Pass: 41 to 72 within 0.5 s of the unkey.
5. Key again 0.3 s and then 3 s after an unkey at 10 W. Pass: the same SWR within 0.1.
6. Only with Aram's own yes: a known 2:1 load at 3, 5 and 10 W. Pass: reflected 118 counts or more each time, and an SWR no lower than the same counts give on master.
7. Reflected under 118 counts in 6, or rising with forward in 3: it stays off.

## 7. Tests and commits

- e939a202b the switch, the correction and the tests; 69968e839 a division by 0 taken out and three gaps in the tests closed.
- On 69968e839: `test_swr_rest` 10371028 checks, 0 failed; `test_meters` and `test_meters_glue` at 0 and at 1, `test_txprotect`, `test_swrsweep` 972, `test_tuner` 428610, `test_txcarrier`, `test_eepromcal`, `test_tune_glue`: 0 failed. The glue's new check, with the switch at 0: a good load still shows over 1.2.
- Broken copies of the guards: 34, all caught. The first run let four through: one guard was not needed (removed), three needed a test (added).
- At 0, the four firmware objects that take in `meters.h` are the same bytes as master's from the ARM compiler (link-time optimization and debug data off). At 1 they compile; `meters.c` grows by 516 bytes. ARM syntax check, normal, receive-only and development: 0 errors.
- V/UHF: with 2 m's row, 70 cm's or none, every result is master's bit for bit, and no rest is learned there.
- Not run: the full host suite, a firmware build (queued), a radio.

Defaults chosen: 68, 41 and 72 counts, 12 times, ten and ten results. How long the detectors take to fall after an unkey is not known; row 4 reads it.

Next: the build queue's result; then the bench row. Nothing else is left on this branch.

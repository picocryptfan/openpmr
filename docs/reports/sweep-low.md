# sweep-low: three bands gave no chart in the SWR sweep

30 Dec 2026, branch `sweep-low` from 411417515. Code 710266aec, more tests ff43238bc and e0f22a289, changelog and manual 184c99924. Host tests only: no radio, nothing keyed. The run of 29 Dec is in local logs; its antenna's figures are not given here.

**For the transmit reviewer**
1. **Looser:** a sweep of one pass may key steps over the table's step for about 5 W, up to step 25, with the SWR trip off as before (section 3). What holds it is the meters.
2. **Tighter:** any point that reads over 6 W, forward or reflected, takes the power a step down for good. That also covers the table's own steps, and a live sweep.
3. Not proved: that the reflected detector follows the forward one's bench curve; how a step grows into a bad match; anything on a radio.
4. `swrsweep.c` (`may_rise`, `again`, the two rules in `PH_DWELL`), `pmr171_swrsweep_glue.c` (Start), `Pmr171Tuner_SweepMost`, `meters_real_w`.

## 1. Why 0.35 W and not 5
- **The figure is not real watts (high).** The sweep works in the stock's own watts, which its SWR formula needs. They read about a fourteenth of the real ones (`METERS_LIMIT_X100`, 14.12). So 0.35 is about 5 W, and 0.2 about 2.8.
- **Two ways agree.** On the five bands that came out, the raw counts by Aram's bench curve (`meter-fit.md`) give about 2 to 5 W, and 14.12 times the stock's watts gives about 3 to 5.5. The curve is another radio's.
- So on those bands it isn't the ramp, the averaging, the detector's lag or CW against FM: the power was what the table says, within what the meter can tell.
- **On the three empty bands the power really was low (high):** about 0.3 to 0.7 W by the same curve, steady from point to point.
- **Those three rows were never read on power range 0.** `wattstab_data.h` marks 30, 15, 12 and 10 m on range 0 as worked out: they are range 1's steps, from another radio. Every band that came out has a row read on range 0.
- At these steps the amplifier is only starting to conduct. From one step to the next the counts went from rest to clearly over it, so a row a few steps out gives a tenth of the power.
- **Not known:** how much is the row and how much the antenna's match, since a mismatch changes what the amplifier gives. What settles it: a radio on range 0 into 50 ohms, CW, steps 11, 13 and 16 on 30, 15 and 12 m, with an outside meter. Aram's radio on range 0 would do. The mend doesn't depend on it.

## 2. Is the same true elsewhere
- **Watts shown and Watt protection:** no. The first come from the counts curve; the second takes the larger of 14.12 times the stock's watts and the curve.
- **TUNE (the radio's tuner):** its steps come from readings on each range. On range 0 it has none on 60, 30, 15, 12 and 10 m, so there it keys step 1, too little to read. Known before; not changed.
- **The carrier for an outside tuner:** without your own power table it says "No 7 W step known" on 30, 15 and 12 m, so it sends nothing too low. Not changed.
- **Power set in watts:** yes, on range 0 on 30, 15, 12, 10 and 60 m. It uses the same rows, so at low settings less may go out than was set, perhaps too little to start an outside tuner. The watts shown while sending are measured. Not changed: the reading in section 1 mends the rows.

## 3. The mend
- Up to the table's step nothing changes: a step at a time at the first point, until the stock's watts read 0.25 (about 3.5 W real) forward or reflected.
- **Past it,** in a sweep of one pass only, a step more needs all of these: the forward detector over its rest (100 counts), forward and reflected both under 3.5 W real, no held PA, and the step known to the table and outside any stray-signal range at both ends of the band.
- **Never past step 25,** where the stock sweeps on range 1. On range 0 it is that range's own calibration at full, not compared with range 1's here. The 80 m drive cap stays.
- **Over 6 W real,** forward or reflected, at any point: a step down, that point read again, and no step up after it.
- One step gives at most twice the last from 2 W up (`tools/watts/readings.txt`), so the climb can touch about 7 W for one reading, some 70 ms, before it comes down.
- A low Watt protection: past the table's step only under half of it, and down a step over it.
- An open or a short: reflected counts as forward does, so the climb ends at the same power.
- A dead forward detector, or watts that fail to read: never past the table's step. 6 m and other models, where the table knows nothing, stay at step 1.
- Live sweep: keeps to the table's step, since it has no end of its own. On such a band it still ends with "No meter reading".
- **Time:** 3.1 s keyed with 11 steps, as before; 3.9 s with all 24. From the model at the pace of 29 Dec. The limit stays 6 s.

## 4. The least forward stays 0.15
Worked out with the bench curve for both detectors and one trim for both, 43 % (Aram's, published):

| Real W | Stock W | True 1.0 reads | True 2.0 reads |
|---|---|---|---|
| 0.5 | 0.07 | 3.5 to 3.7 | 3.5 to 3.7 |
| 1 | 0.12 | 1.8 to 1.9 | 1.8 to 1.9 |
| 1.5 | 0.17 | 1.4 to 1.5 | 1.7 to 1.8 |
| 3 | 0.29 | 1.4 | 1.7 to 1.8 |

At SWR 2 the error is 0.2 to 0.3 low from 1.5 W up, and no less at 5 W. Under about 1.2 W real, what an SWR of 2 sends back doesn't lift the reflected detector off its rest: a perfect load and a 2.0 give the same counts. Taking the rest off can't tell them apart either. So the stock's 0.05 W is not safe to copy, and more power is the only honest way.

## 5. Tests
- On e0f22a289, 0 failed: `test_swrsweep`, `test_tuneoff`, `test_tuner_glue`, `test_meters_glue`, `test_meters`, `test_pwrfloor_glue`. On 710266aec, 0 failed: `test_swr_rest`, `test_meters_rest`, `test_txprotect`, `test_pwrcap_glue`, `test_swrchart`, `test_keygate_glue`, `test_tune_glue`, `test_vumode_pre`, `test_txcarrier`; and on e0f22a289 nine more that build the meters or this glue.
- `test_low` runs the old limits first: 25 points unread. With the climb all 25 read, at SWR 1 to 9.
- Broken copies: 21, all caught, each on a whole copy whose own tests passed: ten of the engine, three of the sweep's glue, six of the step's top, two of the meters' feed. Two (reflected left out, and a climb where the table knows nothing) were missed at first and have a test now.
- ARM syntax: 21 files, 0 errors, on 710266aec; only tests and docs changed since.
- Not run: the full suite, the panel simulator (its sweep feed changed by one line). The firmware build is in the queue.

## Next
1. The transmit review, the merge check, then one run on the radio with the owner's yes: the three bands first. The run's script holds each band to the dry run's step and one more, and reads the old image's layout: it needs a new layout and the new limit (step 25, 6 W) before that.
2. A finding, not changed: on range 1 the climb can stop inside a stray-signal range within the table's steps (17 m step 10), as before.
3. Out of date: `sweep-fix.md` section 5 (its "about 5 W by itself" is now the table's step, then the meters).

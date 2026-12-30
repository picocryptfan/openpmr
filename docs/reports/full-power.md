# full-power: the watts set are the watts that go out

Branch `full-power`, from `stock-day`. State: all five items are written and tested on a computer (`aaf0388fc`, with stock-day of 30 Dec merged in twice: 4 and 73 commits, one conflict, in `meters.c`, both sides kept), the ARM syntax check over the firmware ends with 0 errors. **Nothing here has been on a radio**, no firmware is built, and the drawn screens weren't looked at. The third review's findings are mended in `stock-day-mend-3` (last section); where a section below says otherwise, that one holds.

## 1. The 80 m drive limit is out
- `EEPROMCAL_CAP_80M`, its table and `eepromcal_drive_cap` are gone: 80 m has its step's whole drive, in every mode.
- The watts table is made again. Sets A and B were read under the limit, so `gen_table.py` moves their 80 m steps to the drive they had (x 0.7262). 5 W on 80 m, range 0, is position 7.8 (was 10.8), 20 W 14.8 or near it. Range 0's readings over 23 W are left out: with them the 20 W figure itself fell by a whole step.
- Range 1 has no 80 m reading over the old limit's drive (14.4 W at 12.0 V, 17.1 W at 13.8 V): a higher figure there gives that as its most, and a step over 18 shows too few watts. One reading at steps 20 and 25 on such a radio settles it.
- **The tuner's own step on 80 m, range 0, was found under the limit**: 11 is 8 now, the same drive (about 5.3 W by the sum). At 11 a tune would have gone out at about 9 W.

## 2. The heat rule and its two settings
- "PA throttle from" (store id 637), 40 to 65 C and off, default 50, beside "PA temp limit" (878) in Settings, in the Power panel, over the link and in the app's rows. Off is stored as 66, one past the top as the TX timer does it, not 0: a list with a gap from 0 to 40 would need code of its own in the knob, the link and the app. A stored value that is neither is the default, never off.
- 15 W at most from the throttle, 10 W from 5 C on, 5 W from 10 C on, back 3 C lower: 50, 55 and 60 at the defaults. In watts on every band, not steps (was steps 20, 15 and 10, which on 80 m held nothing until 60 C).
- **The step-down to the lowest step** is 5 C under the limit with any throttle, one set at the limit or over too, and not at all with the throttle off: a PA then goes from full power straight to the stop at the limit.
- Unchanged: transmit stops at the limit, until 6 C under it; an unknown reading refuses the key-up and keeps the hold; the long-sending rule.
- Tested: every PA temperature from -20 to 71 C under every limit from 40 to 70 and every throttle, off and a bad value.

## 3. A held power says so and why
- `Pmr171EepromCal_HeldBy` is the one place that decides it. It speaks for the power now, and in receive for the next key-up.
- Main screen: "PA 9W (20) hot 57C", in amber; with no room for the words, the figure in amber alone. Power panel: ", hot 57C" after the figure. App: "Held back to 9.1 W: the PA is at 57 °C." under the power box.
- The words: hot (the PA's heat), long TX (the long-sending rule), watt limit (Watt protection set lower), stray signal (a carrier waiting at a drive window's edge), low volts (the supply sets the most there is).
- Over the link: two bytes at the end of STATE, sent only while something holds (`docs/protocol.md`). The watts in use in STATE are the held ones now, in receive too. No new message, capability or refusal number.
- Not covered: a tune's, a sweep's and a beacon's own power (they have their own words), and the Settings list's power row.

## 4. The shown watts on power range 0
- `(0.452 + 0.002268 x (count - 62))^2` W, fitted to the 16 Dec wattmeter table and the 30 Dec counts. The 16 Dec counts weren't kept: they are worked back from its forward watts. At the steps read on both days the counts agree within 11 %.
- Error from 1 W up, against the curve used until now (range 1's):

| Band | Readings | New | From 5 W up | Until now |
|---|---|---|---|---|
| 80 m | 19 | -8 to +4 % | -6 to +2 % | -27 to -14 % |
| 40 m | 18 | -11 to +4 % | -6 to +2 % | -30 to -14 % |
| 20 m | 17 | -9 to +15 % | -4 to +15 % | -27 to -6 % |
| 17 m | 17 | -3 to +8 % | -3 to +7 % | -21 to -10 % |

- 71 readings, 4.2 % rms, with the full power rows of 30 Dec 04:33Z too: the constants stayed as they were. The +15 % is one reading, 20 m step 14 on 30 Dec against 5.4 W on 16 Dec. 160 m is left out: its counts can't be worked back without a reading there. The other bands weren't read. The scale stays the user's trim on top.
- What reads what: SWR, the SWR trip, the sweep and the tuner: the stock's watts, unchanged. The watt limit: the larger of the stock's line and range 1's curve, unchanged to the digit (`limit_w`); by the new curve 25 W on 80 m would trip the 25 W default at a power the stock gives. The screen, CAT, the app and FM's power loop with power in watts (`loop_fit_w`): the new curve. The sweep's own watt guard (`meters_real_w`): the new curve too, so it acts sooner.
- The curve goes by the power range setting. Whether the range or the radio makes the difference is not known: a radio moved to the other range may read wrong.

## 5. The tuner and the sweep on 80 m
- `test_tuner`: the tune steps of range 0 give 4.0 to 6.0 W by the watts table at 13.8 V on 160, 80, 40, 20 and 17 m, and 80 m's 5.3 W by the wattmeter's readings. The sweep takes the tune's step there (`test_tuner_glue`).

## The tests that changed with the rule
- `test_wattstab`: range 1's most on 80 m stands at position 18.1, where its readings end. The 60 m comparison at 13.8 V allows 0.28 dB for 0.2: 80 m's positions are smaller by 0.7262 and still kept to 0.1, so that rounding weighs more. **For the second reader**: this is a wider bound.
- `test_tuner`, `test_tuner_glue`: 80 m's tune step 8 for 11. `test_txprotect`: a limit of 50 with the throttle at 50 no longer has a lowest step at 45.
- Undone or broken once, each in a copy: 18 of 18 caught: the rule and its rounding (5), the rows (3), the meter (2), the tuner step, the two bytes of STATE, the five reasons, and the held watts over the link.

## What else lowers the drive (read in the code, not tried)
All of these now have a word (item 3), but for the last two points:
- The long-sending rule, 50 % of 300 s keyed: step 10.
- The lowest step near the PA limit.
- Watt protection set under the power set: the power is held to it.
- 17 and 12 m, and 10 m over 29 MHz: a steady carrier waits at a drive window's lower edge ("0.3W (1)").
- The supply, range 1 only: a lower most by the table ("MAX").
- FM's top is step 25 where the others have 30. A frequency moved while keyed never raises the drive. A tune, a sweep and a beacon have a step of their own. `swrm.high_vswr_detected` keeps the tuner's floor from raising the step.
- Not looked at: what a power set over the link or CAT does beyond these.

## The third review's findings (`stock-day-mend-3`)
1. **The move of 178 and 379** (4d0d10905) runs after the stored settings are read, and only when the EEPROM image passed its check. `test_usercal` makes the start from the source's own order of calls; `test_cplload_glue` has the check on all zeros and a cut read. Load defaults keeps the import's two values (tested), so it makes no correction.
2. **80 m's own points** (4a6b9c04d) are marked "measure again" with bits of their own in the same word, on a radio that has 10 m's mark too.
3. **Peek list**: `held_was`, and by a read of the source two more with no line since 9fef6d851: `bc_wait`, `bc_up`, `bc_if` (CAT's broadcast seek) and `raw_rest_f`, `raw_rest_r`. The tool itself needs an image and wasn't run.
4. **Heat and long sending hold watts** (767463eef): the highest whole step that gives no more than the figure, by the band's curve, range, supply and the user's own points. Where no watts are known, V/UHF too: steps 20, 15 and 10 as before. `test_pwrcap_glue` keys every band, range, mode and table at both supplies. By the table, CW at 13.8 V, W (step):

| Held to | 80 m | 40 m | 20 m | 17 m |
|---|---|---|---|---|
| 15 W, range 0 | 14.5 (12) | 14.4 (17) | 14.3 (15) | 15.0 (14) |
| 10 W | 7.7 (9) | 9.2 (15) | 8.8 (13) | 8.6 (12) |
| 5 W | 3.3 (7) | 4.2 (12) | 3.7 (11) | 5.0 (11) |
| 4 W, long sending | 3.3 (7) | 2.8 (11) | 3.7 (11) | 2.6 (10) |
   - Range 1 on the same bands: 13.3 to 15.0 W, 6.5 to 10.0, 4.1 to 4.3 and 2.6 to 2.9. A whole step is coarse, so 3 W set under the 4 W hold can go out as 2.6 W, and says so. The figure to the tenth would need the hold inside the drive's own sum.
   - A tune's own step can be over the 5 or 4 W hold: from 60 C, or after long sending, "Tune: wait, PA cooling" comes on 80 m too, as it did on 40 m. 10 m FM by the BK4819 can't be lowered: no "hot" word there now, but the figure still reads "15W (16)" as before (an older test asks for it).
5. **The last steps on 80 m, range 0**: over the row's end (23 W, position 16.6) the shown watts go on to the 27 W read in FM at step 25 on 16 Dec, the higher of the two runs, and stay there. Chosen over a cap at the last known position, which would be a drive limit on 80 m again. No drive comes from it: the most by watts stays 23 W. What CW gives past that drive isn't known.
6. Goes with 4: `test_txprotect` has the lowest step 5 C under the limit under every pair of settings. 7. **Bug keyer** (4af46bc58): a dash whose count a stop took closes by itself; `test_cwkeep` stops it at every ms of the closing edge.

Each mend undone or broken once in a copy: 19 of 21 caught; the other two copies did not compile and are broken another way since (the result is in the pull request). `test_pwrwords` does not build on `stock-day` either: its rule looks for `char pw[24];`, the main view has 40.
## Next
1. A second reader: this changes transmit.
2. The drawn screens: `PMR171_SIM_HELD=57` in front of a `tools/panelsim` main scene draws a hot PA's words; `tools/panelsim/check.py` for the rest (the Power panel has a row more).
3. A firmware build, then the radio run (what it must show is in the hand-back of the job and below).
4. On the radio, power range 0, 13.8 V, SWR under 2, PA under 50 C: 5, 10, 15 and 20 W on 80, 40, 20 and 17 m each give that on a wattmeter within about 15 %, the screen within the errors in the table above, and no word beside the figure. With the throttle at 40 and a PA over it: the held watts, "hot" and the degrees, on the screen and in the app; with it off: none.

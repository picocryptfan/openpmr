# vu-drive: 2 m and 70 cm, from the bench image to the release firmware

25 Dec 2026, branch `vu-drive` from `5641d58e6`. No radio was used for this job. The readings are @aramder's bench run of 25 Dec on one PMR-171, board variant 2, at 12.0 V into a load and an analyzer. **Every V/UHF key-up is still refused**: `PMR171_VU_CONFIRM` is 0, and three more holds stay behind it.

## 1. What sets the power

| | 2 m | 70 cm |
|---|---|---|
| The stock's power setting | changes nothing: about 11.3 W at every setting | moves the watts by about 14 % |
| The BK4819's level (register 0x36) | already 0, the least, in the stock's own shadow on the bench unit | sets the watts: levels 0 to 3 gave 2.2, 3.9, 5.7 and 6.9 W at 446 MHz |
| DAC channel 1 | at a quarter, a half and all of it: 10.4, 10.8 and 11.4 W, so not the control | not varied |
| DAC channel 2 | never varied | never varied |

- In the stock's code neither the level nor channel 2 follows the power step: both come from the unit's own calibration for the band (`vu-trace.md`, read in code). So the stock has no low power on 2 m to copy.
- On 2 m the level can't go lower. What is left is channel 2 under the unit's own value, or 0x36's gain bits under the ones the stock writes. **Which of the two sets 2 m's power is not known.** Rows 1 to 4 below settle it.
- 70 cm falls 5.7 dB from 430 to 450 MHz at one level: 5.5, 2.2 and 1.5 W at 430, 446 and 450 MHz at level 0. So one level a step can't work there, and the rule has to follow the meter. 5.5 W is also the least it gives at 430 MHz today, whatever the step.

## 2. The false SWR on 2 m
- Cause, by calculation: above 60 MHz the meter used the HF curve with no coupling. That curve reads the forward side far too low there, and turns the reflected detector's rest into watts. With reflected at rest, some forward counts read over 4.0 at every band trim from 20 to 100 % (`test_meters`). 5.37 fits a forward of about 0.09 W on that curve.
- Not known: whether the 5.37 came from the rise of the key-up or lasted all of it. The forward milliwatts of that key-up's record would tell. The mend covers both.
- Mend: both detectors' rest comes off before anything is worked out, and reflected up to 66 counts reads as none. A real mismatch still reads: 3:1 reads 3.0, everything back reads the most, and reflected with no forward is a fault.
- HF is unchanged. Its own offset (`reflected-offset.md`) is still the owner's choice.

## 3. The meter above 60 MHz
- `meters_vu_band` (`firmware/meters/meters.c`) is a table by model id and board variant: 51 counts a watt on 2 m and 30 on 70 cm, over a rest of 60. The four readings in the test come back within 3 %. The meter, the watt limit, the SWR trip and the key-up's record all take the same figure. The user's Power meter scale isn't applied there.
- Only the PMR-171 of variant 2 has rows, for 144-148 and 430-450 MHz, which is what the bench read. Another model, another variant, a board not known or another V/UHF frequency has none: its limit reads as over, and its key-up is refused.
- Refusal 59 now asks this table above 60 MHz. It still refuses both bands, because the reflected side's counts a watt aren't measured (0).
- Not known: 2 m under 10.4 W, 70 cm over 6.9 W, and the counts at 430 and 450 MHz.

## 4. The drive rule
- `txc_vu_*` (`firmware/txcarrier/txcarrier.c`): the power step sets a target in watts, 1 W at step 1 to 5 W at step 25, and 26 to 30 stay at 5 W. With power set in watts, the target is that, 5 W at most.
- Each key-up starts at level 0. It climbs one level after two meter results in a row that leave room for it, never over the unit's own level, which the radio reads from its own calibration. It drops a level at 10 % over the target, and doesn't try that level again until a higher step is set.
- At 6 W it drops to 0 for the rest of the key-up. Watt protection keeps its own 6 W cap and still ends the key-up.
- 2 m has a row marked "control not known", so it stays refused (57) with the switch on, until rows 1 to 4 give it one.
- The one switch is `PMR171_VU_CONFIRM`, off. With it on, `Pmr171TxSwitch_VuKeyed` lets the carrier step run in FM made by the BK4819, and nothing else.

## 5. Bench rows, least power first
Same bench, limits and stops as the bench sheet: a load checked at both bands, 12.0 V, @aramder there and saying yes to each key-up, 1 s on 2 m and 3 s on 70 cm, 30 s between, 6 W cap. For each: watts, both meter counts, supply amps, second and third harmonic. Rows 1 to 4 need two new knobs in the bench image, both only downward: channel 2 as a share of the unit's own value, and 0x36's gain bits.

| Row | Set | Passes when |
|---|---|---|
| 1 | 2 m, channel 1 at a quarter, level 0, channel 2 at a quarter | one clean carrier or none; no harmonic over the stock's by 3 dB, in dBm |
| 2 | the same, channel 2 at a half, then three quarters. Stop at 6 W | the watts rise with it: channel 2 is the control. Still about 10 W at a quarter: it is not |
| 3 | only if row 2 says no: channel 2 at the unit's own, the gain bits at their least, then one up | the watts fall under 6 W: the gain bits are the control |
| 4 | the control found, five values from the least to 5 W, at 144.010, 146.520 and 147.990 | watts and counts on one line, within 10 %; if not, the 2 m row needs a curve |
| 5 | 70 cm, level 0, 430.010, 446.000 and 449.990 | counts give the analyzer's watts within 10 % at all three |
| 6 | 70 cm at 446.000, level 0, into a known 3:1 (a 3 dB pad rated for 10 W, its far end open, checked on a VNA) | the reflected count is well over 66: it gives the counts a watt. If it stays at rest, no SWR trip can work there, and the band stays shut |
| 7 | row 6 on 2 m, at 2 W or less by row 4's control | as row 6 |
| 8 | after a TX review, the switch on: 70 cm at steps 1, 13 and 25 at the three frequencies | at or under 1.1 times the target, or level 0's own watts; never 6 W |
| 9 | the SWR trip at 2, on row 6's load, step 1; then the TX timer | each ends the key-up |

## 6. Before the switch goes on
1. #333 first: FM only on V/UHF (70), and the check of our computed drive against the stock's. The two branches touch the same lines of the switch and carrier glue.
2. From the bench branch: the carrier taken down first at the unkey, and tried again when the BK4819 doesn't answer. This branch doesn't have either.
3. Rows 1 to 7, the reflected figures in the table, a TX review, then rows 8 and 9.
4. For the owner: at 430 MHz 70 cm gives about 5.5 W at every step unless channel 2 can lower it too. Row 2's knob, tried on 70 cm, would tell.

## Tests
- On `910bada6e`, 0 failed: the 60 host tests that use a changed file, `test_unknown_board` (254,795 checks) among them. `test_txc_glue` again with the V/UHF case the next commit adds.
- With the meter's mend undone in a copy, `test_meters` and `test_meters_glue` fail: the key-up's record reads SWR 14.00 with reflected at rest.
- The firmware's syntax with the ARM compiler, on `910bada6e`: 167 files, 0 errors.
- Not run: a firmware build, the full suite, panelsim, anything on a radio. No test covers the switch glue's `VuKeyed` with the confirm switch on.

## Next
Write rows 1 to 4's two knobs into the bench image, or merge #333 here first and then the two parts of section 6, item 2.

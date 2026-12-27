# tune-seven, tune-watts: Hold TUNE's carrier for an outside tuner at 7 W (25 Dec 2026)

Branch `tune-seven`. By whole steps: 95ae29b07. In watts (this report): code cb9fc419e, docs 75d157ec7. No radio, USB port or probe used. Needs a transmit review.

**20 and 17 m now get 7.0 W**, where whole steps left them at 4.9 and 5.0. The watts are the built-in table's; none was read with this carrier.

## 1. What goes out, no power table of the user's (watts in CW; the place between steps where 7.0 W falls)
| Band | Range 0 before | Range 0 now | Range 1 before | Range 1 now, 12.4 / 13.9 V |
|---|---|---|---|---|
| 160 m | step 8, 7.0 W | 7.0 W, 8.0 | refused | 7.0 W, 14.5 / 14.4 |
| 80 m | refused | 7.0 W, 12.0 | refused | 7.0 W, 16.2 / 15.9 |
| 60 m | refused | 7.0 W, 8.7 | refused | 7.0 W, 11.3 / 11.1 |
| 40 m | step 14, 6.8 W | 7.0 W, 13.9 | refused | 7.0 W, 14.8 / 14.6 |
| 30 m | refused | 7.0 W, 12.1 | refused | 7.0 W, 12.1 / 12.0 |
| 20 m | step 12, 4.9 W | 7.0 W, 12.4 | refused | 7.0 W, 12.4 / 12.2 |
| 17 m | step 11, 5.0 W | 7.0 W, 11.6 | refused | 7.0 W, 12.3 / 12.3 |
| 15 m | refused | 7.0 W, 13.2 | refused | 7.0 W, 13.1 / 13.0 |
| 12 m | refused | 7.0 W, 12.7 | refused | 7.0 W, 12.6 / 12.6 |
| 10 m, its TX row on | refused | 7.0 W, 13.1 | refused | 7.0 W, 13.1 / 13.0 |

- 6 m, V/UHF and other board variants: refused as before (135). A user's own table: 7.0 W by its points, or the band's most. Range 0's 60, 30, 15, 12 and 10 m are worked out from range 1's readings (`wattstab.h`).
- The way: the carrier is TUNE at the power set, with 7.0 W in place of the user's figure while it is on. `tx_factor` works out both 7.0 W's drive and the power set's, in CW, and takes the lower.

## 2. The limits
- **The power set** caps it, in watts or steps, never raised to the tuner's floor. 7 W set is now enough (it took up to 8.1). At 5 W the line says "Tune at 5W: set 7W or more".
- **Watt protection** now holds it, where it refused with 133: at 5 W there, 5.0 W goes out and the line says "see Watt protection". My choice, as a power set in watts does.
- **Heat and long sending**: their step caps it, before the key-up and in it ("Tune at 3W: PA cooling").
- **80 m's drive cap** is in the same path as for a set 7.0 W. **10 and 6 m**: the TX row's check comes first, as before.
- **Window guard** (range 1): 7.0 W is above both windows at 12.4 and 13.9 V. By the bench radio's drive (0.0099 a step) it is 0.121 to 0.122 on 17 m (window 0.079 to 0.109) and about 0.125 on 12 m (0.079 to 0.099). A lower power set that falls inside goes to the edge, and up again as the supply clears it, as a CW key-up does.
- Unchanged: the raised trip, 3 s, 3 tries, 30 s, detail codes, the radio's own tune, the meter's watt trip.
- **Reflected power** (a sum, not a reading): a shown SWR of 10 is a real 15 or so, 77 % back, 5.4 W of 7. The loss in the RD15HVF1 pair at that match was not measured. It is keyed 9 s in each 43.

## 3. After it, and what an app reads
- Nothing of it is stored. The level and the TUNE power row are as they were after: done, let go, a trip, PTT, a link's stop, a refusal, power-off, a moved dial, SysTick's cut, the tuner switched on, a stuck unkey. A level the heat lowered during the carrier is put back at its end, before a power-off's save. A lost link ends it by the same stop.
- A power the user or an app sets during the carrier now stays set, as in a TUNE at the power set (by reading the code). Before, it was lost at the end.
- STATE's `power_step` and `power_dw` stay the power set (before, `power_step` was the carrier's step); `drive_dw` is the carrier's watts. TUNER_STATE is unchanged. `outside_tune.py` still passes, by reading it: the step equals the one set, and 7 W is under its 8. I did not run it.

## 4. Tests
- On 75d157ec7, 0 failed: test_pwrcap_glue 1,227,807 checks, test_tuner_glue 12,804, test_pwrfloor_glue 1,729,700, test_tuner 428,610, test_tuneoff 1,222, test_settings, test_oproto, test_tune_glue, test_meters_glue, test_txprotect, test_rmsteps_glue; web 928 of 928. `armsyn.sh` plain, dev and rx: 755 files, 0 errors (the build's own JS8 table in place). No firmware build, no full host suite.
- New in test_pwrcap_glue, on the firmware's own code: 10,758 carriers over both ranges, 10 bands, every mode, 4 supplies, 5 protections and 12 powers set, with and without a user's table. Each drive is, bit for bit, what 7.0 W set gives in CW, or the power set's own where that is less. The whole grid (75,264) passed once before the last two test cases went in; the suite gives this test 60 s, so it takes one in seven.
- 25 limits undone once each in a copy, all caught by a failing run. Two needed a second try: one copy didn't compile, and one changed nothing (30 less step 0 is the same level).
- Found by it and mended: asked for from FM on 10 m, the start's line took the FM chip's 15 W. Two old assertions changed: a weak step's line is now "Tune at 5W: set 7W or more" when the power set holds it.

## Next
The transmit review, then a firmware build (none queued). On the radio: this carrier's watts on 160, 40, 20 and 17 m.

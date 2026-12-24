# tune-swr-low: our SWR trip stopped the owner's outside-ATU tune on 12 m

Brief `~/.local/state/openpmr/briefs/tune-swr-low.md`. Docs only: no clear bug was found, so no code, build or host test. No radio.

The case (`steptable-readings.txt` line 79): 16 Dec 17:45:02Z, 12 m 24.940 MHz, tune carrier at step 15, image TXL2 (internal tuner off). Ours: SWR 5.30, forward 0.17 W, reflected 0.077 W, flags 0x104 (VSWR_HIGH). Trip setting 3:1. The owner's meter: SWR 3. Its watts at 12 m were not recorded.

## 1. Why forward read 0.17 W
- What ours sets: the carrier (`RadioManagement_Tune`, `radio_management.c:784-797`) swaps in `ts.tune_power_level` unless it is `PA_LEVEL_TUNE_KEEP_CURRENT`. That value is the default (`ui_configuration.c:307`), so the carrier runs at the user's step, 15 here. Whether this radio's setting was changed: not known (config row 313). Nothing in txprotect lowers it: `power_min` only drops the level for a hot PA (`txprotect.c:171`, `txpr_step`), with no soft start.
- Drive by mode: in FM the tune tone goes through the FM modulator at full deviation (`tx_processor.c:365`, FM gain 0.875), the same drive as the FM carrier rows in `power-steps-16dec.md`. In USB it is a 750 Hz tone (two tones if `tune_tone_mode` is TWO), and in CW a carrier. Which mode the radio was in at 17:45: not recorded.
- The stock's carrier (`docs/stock-firmware.md` l.51-52, `tuner-plan.md` row 7): it saves the mode and level, sets CW, steps down once from FULL, and swaps in the VSWR scan's own power level. swr-power (unmerged) reads that as the band's full drive. Ours keeps the current mode and the user's step. Our internal tuner's long TUNE uses the lowest step (`pmr171_tuner_glue.c:294`).
- Our forward meter reads about 1/15 to 1/20 of the owner's meter from step 10 up (`power-steps-16dec.md`). At that ratio 0.17 W would be about 2.5-3.4 W real. That is an inference: 12 m was never measured, and the ratio does not hold steady across bands.
- Step 15 read 0.36-0.97 W on ours on the five bands measured (5.5-17 W on the owner's meter). 12 m read 0.17 W. The cause is not known. Possible causes: 12 m's drive at step 15 (never measured; on 10 m the step does not set the drive at all), the PA into a 3:1 load, or the meter's 12 m response. A reading of the owner's meter in watts at 12 m, step 15, into the tuned antenna would settle it.
- Verdict: the carrier ran at the power the code gives it (step 15, the user's own level). No wrong-power bug was found.

## 2. How far our SWR is to be trusted at 0.17 W
- The maths (`meters.c:106-115`): forward 0.17 W is above the 0.08 W floor, so the SWR is worked out. Before that, 0.1 x forward comes off reflected. The 0.077 W shown is after that cut, so the reflected path read about 0.094 W before it. 0.077/0.165 gives 5.30, matching the reading with forward rounded.
- The detector's rest level: #67 (fix-67-1) found both detectors resting at about 62 counts with no RF. That reads 0.081 W reflected at coupling 121. Round 1 said our 0.094 W raw reflected was close to that rest level; round 2 (below) read 12 m's stored coupling and found that the rest level does not explain the reading. Limits: the rest level was not measured on 12 m, and it is not confirmed that the image read was the one used that day (`SWR_COUPLING_DEFAULT` 100; `eepromcal_cpl_factor` per band). The key-up record's raw counts (meter-users item 2) were not in the reading.
- Scale: forward reads about 1/15-1/20 of the owner's meter. The reflected path's own scale was never measured. A ratio of two uncalibrated readings near the rest level carries both errors.
- Round 2, Aram's figures (group, 17 Dec): 62 counts read 0.050 W at coupling 100, 0.081 W at 121 and about 0.094 W at 127, so all of the 12 m reflected reading is rest level only if 12 m's factor is near 127. 12 m's stored factor was read over SWD, read only (`run.py symbol` on `swrm.coupling_calc`, band 6, which covers 16-32 MHz; the txrows-followup ELF, its `pmr171_diag` magic matched). Correction, 23 Dec 2026: that slot held 15 m's factor (id 96), which our meter then used on 12 m too; 12 m's own is id 91 (`stock-cpl.md`). The conclusion below stands. The value is kept out of this report, which is public. At that factor, by Aram's three points, the rest level does not explain the reflected reading, before or after the cut (no share is given: with the points it would narrow down the factor). So rest level does not explain the 12 m reading: most of the reflected reading was above it. Limits: a 62-count rest level at 12 m and that law at this factor were not measured, and it is not confirmed that the image read is the TXL2 image.
- What the data shows: on the tuned antenna our SWR read 1.0-2.6 (`power-steps-16dec.md`, findings) where the owner's meter showed a match. At 12 m ours read 5.30 against the owner's 3.
- Error at 0.17 W: no bound can be worked out from the data. It is at least the 1.0-2.6 spread seen on matched loads. Round 2 shows the reflected reading was not the detector's rest level alone, with the limits above. What would settle it: the raw counts of a carrier at this level into a known load (Aram's dummy load), with no RF for the rest level, on the same coupling.
- Even an exact meter may have tripped here. The trip counts a reading over the setting (`swr_over`: over when above 3.0) 25 times in a row. The owner's meter read 3 against a 3:1 setting, and that meter's resolution is not known.

## 3. What the trip could do near the floor while an outside ATU is tuned
Every option keeps the watt limit, the PA temperature trip and the stall watchdogs. #68's rules stand: no reading ends a tune, NaN counts as over, a match is at most 95 % of the trip. Nothing below treats an unread or floor reading as good.
- A. No change. Full protection. Outside-ATU tuning near 3:1 at low power keeps tripping while our meter reads high.
- B. The owner raises VSWR-THRESHOLD (2-10, item 16810) for the tune, then sets it back. No code. The PA is guarded only at the higher figure for that time, and it relies on the owner remembering to set it back.
- C. A tune carrier at the lowest step gets its own threshold, for example the maximum 10, only while `ts.tune` is set and the level is the lowest. That keeps a trip at 10:1 and NaN as over, and tunes at the least power. The cost: forward at the lowest step may sit at or under the 0.05/0.08 W floors (steps 1-6 read 0.01 W on 40-17 m), so the SWR may not be worked out at all. That needs #67's floor rule checked first, and the owner's word.
- D. Raise the carrier to a fixed higher step, so forward is further from the floor. The reading becomes more trustworthy, at the cost of more power into a mismatch. The owner's rule (CLAUDE.local §7) bars higher power until the tuner saves tunes under 2:1.
- F (Aram's). A tune carrier does not judge SWR while forward is under a set floor. Under it the result neither counts toward the trip nor clears its count, and it is not a match. The trip still acts once forward is over the floor, and the watt, temperature and stall trips act throughout. #68 holds: under the floor counts as no reading, so the internal tuner's tune ends (`TUN_RES_NO_READING`) and never stores a match there; NaN still counts as over. The cost: a real mismatch under the floor goes unseen by the SWR trip, with the PA at that low power for the 30 s carrier limit. The floor has to be set from measured readings, not this report.
- E. Fix the meter (scale, reflected coupling, rest-level offset). The real cure for A-D, but it waits on Aram's review, so not touched here.
- Recommendation: B for now (no code, the owner's own choice), and E for the cause. C or F only with the owner's yes, after E.

## 4. Fix
None. The carrier power follows the code's design (`KEEP_CURRENT` gives the user's step). The trip acted on a reading over its setting. The doubt is the meter's accuracy near its floor, and that waits on Aram (brief item 4).

## Needs the owner
1. Option B, C, F or none for tuning an outside ATU. If nothing is said: none, and B stays the owner's to do by hand.
2. The mode used for the 12 m tune and the owner's meter watts, if known (settles section 1).

## Needs Aram
1. Raw forward and reflected counts with no RF (the rest level) and into his dummy load at low steps on HF, coupling noted. Ask in the group (bounds section 2's error).

## Open questions
- The key-ups went from 103 to 109 during the one 15 s carrier (line 79) because the owner keyed (the owner confirmed it on 16 Dec). Each key-up starts the SWR count over (`txprotect.c:60-62`), so each trip came from 25 readings over 3:1 within a single key-up.
- link.py hung after the radio reported PTT off. Not traced here.

## Record
- Branch `tune-swr-low` from master d0d49621. Docs only. No tests run (no code changed).
- Round 2: one read-only SWD read of 12 m's coupling factor (no write, halt or key-up). The value was printed only as the fit above, and the run's record was deleted.

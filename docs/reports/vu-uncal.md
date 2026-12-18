# vu-uncal: an unknown V/UHF watt reading at the lowest step

17 Dec 2026. Brief: `~/.local/state/openpmr/briefs/vu-uncal.md` (local). Branch `vu-uncal` from master f8543685. No radio, no key-up.

## Result
The watt protection now lets an unknown (NaN) V/UHF reading pass, but only when every condition below holds. Anything else trips after 25 results, as before. In practice the pass is likely to stay closed until the V/UHF meter factor is measured, because the SWR trip probably has no live reading on V/UHF at the lowest step (see Finding).

Conditions for the pass (`firmware/txprotect/txprotect.c`, the watt block):
- the forward reading is NaN (the V/UHF factor `limit_x100[1]` is 0) and the TX frequency is at or above `vu_from_hz` (100 MHz). 6 m, HF and a frequency of 0 never pass;
- the power is at the lowest step: `ts.power_level == RadioManagement_PowerLevelMin()` in the glue, with tune's level counted as the level then in use;
- the SWR trip is on (threshold 2-10) and outside the scan and tune;
- the SWR trip is live: the result's SWR comes from a forward of at least 0.08 W in the stock's own watts (`METERS_SWR_FWD_MIN_W`, the floor where the meter computes the SWR from the two detectors; `meters_t.trip_swr_live`);
- the TX timer is on (40-60 s; off closes the pass).
- What stays on: the SWR count, the timer, the PA temperature, the watchdogs and the battery bounds (each one tested with the pass open). A known reading over the 6 W cap still trips at the lowest step.
- `PMR171_VU_CONFIRM` stays 0, and holds b, c, d and e of the assessment are untouched, so V/UHF TX stays refused by those holds.

## Finding: the SWR trip on V/UHF with an uncalibrated factor
- It reads the same two inputs as on HF (ADC3 inputs 1 and 2), on HF's curve, with a coupling of x1 (no coupling band above 60 MHz, `pmr171_meters_glue.c`). It does not use the watt factor, so its value is never NaN for that reason.
- Its floors are in the stock's own watts F. Under 0.05 W it reads 1.0 ("no carrier") unless the fault rule fires (reflected of 0.08 W or more, raw), which reads as the maximum and trips. From 0.05 to 0.08 W it keeps the last SWR. At 0.08 W and above it computes the SWR. Master has no 0.25 W floor. PR #118 adds one (0.25 W in F), but only for its weighted time; its count still works from 0.08 W up.
- What the inputs read on V/UHF at the lowest step: not known. No keyed V/UHF reading is on record.
- From the stock's code (stock-meter.md line 8, roles inferred), the stock shows V/UHF watts as F x 88 (k 100) or F x 176 (k 200), against F x 14.12 on HF. If our F behaves the same way, the 0.08 floor sits at about 7 W or 14 W on V/UHF. That is above the 6 W cap and far above the lowest step's drive (UHSDR's 0.5 W placeholder, assessment gate g). In that case the SWR reads 1.0 or the kept value, the trip can't see a mismatch, and the pass stays closed by the `swr_live` condition. Confidence: medium (the roles are inferred, nothing measured).
- So I wrote the pass to open only when the SWR trip is live, rather than hard-closing it. If the coordinator wants it shut outright until a reading exists, that takes a flag in the txprotect row.

## On screen
- While the pass holds during a TX, it shows (proposed): `WATT READING NOT KNOWN` / `V/UHF: LOWEST STEP ONLY`. This is two red lines through `UiDriver_ShowTxProtect`, the same style as the watt trip. It is redrawn every 900 ms so the 1 s note doesn't clear it, and it clears at unkey. How often the main loop calls the tick was not measured.
- A watt trip on an unknown reading now shows `WATT READING NOT KNOWN > 6 W` / `TX OFF: V/UHF CAP, LOWER POWER` instead of `99.9 W`. On HF the same first line is used with the HF second line. Each line is at most 32 characters (tested). The stored reading is `TXPR_WATT_READ_NONE` (0xffff).
- The NaN reading reaches no other text: the meter and the links show `pwr.fwd_w`, which is never NaN. Panelsim stubs `Pmr171TxProtect_Tick` (it returns NULL), so no scene shows either text.

## Commits
- 8f22c9a5: the code and the tests (test_txprotect `test_vu_uncal`, test_meters live checks). The new tests use fields master lacks, so they don't build on master. On master an unknown V/UHF reading trips at 25 results, and the closed-pass cases still check that.

- ab81610e: the `meters.h` field moved after `vu`, away from #118's line.

## Conflicts with PR #118 (swr-trip)
- At 8f22c9a5, `git merge-tree` against origin/swr-trip found one conflict, in `meters.h` (both add a field after `trip_swr, trip_fwd_w`). At ab81610e it finds none. All seven shared files auto-merge: txprotect.c/.h, meters.c/.h, test_txprotect.c and both glue files. Both PRs change the input struct in the txprotect glue and the watt block's neighbourhood, so a review of whichever merges second should reread the watt block.

## Tests (ab81610e)
- Host: test_txprotect, test_meters, test_eepromcal, test_rtsrule, test_txcarrier, test_txchain: 0 failures each (the same on 8f22c9a5).
- `tools/build-uhsdr.sh firmware-pmr171`: rc=0, 0 errors on 8f22c9a5 (265 s). On ab81610e: rc=0, 0 errors (276 s), with the layout, eeprom, nor and legacy checks ok.
- Panelsim: not run. No scene shows either text (the tick is stubbed), and no call was added to a file panelsim links (`Pmr171Meters_SwrLive` is called only from the txprotect glue, which panelsim stubs).
- Docs now out of date: `docs/reports/power-limit.md` names the 99.9 W text (a past report, left as it is). The local `vu-tx-assess.md` gate h is out of date too.

## Fix round 1 (review of 18 Dec 2026, `review-133-134`)
Merged origin/master first (clean, STATUS.md only; 1 merge commit). Code: 057ae5ca.
- Finding 2 (the pass followed NaN, not "uncalibrated"): `txpr_in_t.vu_uncal` added, set by the glue from
  `meters_vu_uncal()` (the row's `limit_x100[1]` is 0); the pass needs it. With the factor known, a NaN counts as over again,
  as before. No row: false, so no pass. Test: `test_vu_uncal` case 7 (factor known, NaN at the lowest step trips) failed
  without the check (2 failures at test_txprotect.c:564-565), passes with it; a known 10 W trips at 6 W with the factor
  known or not; `test_meters` checks `meters_vu_uncal` on the row, on a copy with the factor set, and on NULL.
- Finding 3 (outside the steps, `PowerLevelMin` is UHSDR's last level): `txpr_lowest_step(level, steps)` is true only at
  step 1 of the step table (level 24 of 25); the glue passes `RadioManagement_PowerStepSet() != 0` as "in steps". Any level
  outside the steps fails it, so a NaN there trips with "WATT READING NOT KNOWN > 6 W / TX OFF: V/UHF CAP, LOWER POWER".
  Test: `txpr_lowest_step` for every level in and out of steps, and the refusal text outside the steps. The function is
  new, so there is no run of it before the fix; the old check sat in the glue, which no host test reaches.
- Finding 1 (step 1 may not bound V/UHF power) stands: the owner accepted it with the rule for #134. The first V/UHF
  key-up still wants a dummy load and an external meter.
- Tests (057ae5ca): test_txprotect 0 failed, test_meters 0 failures. `tools/build-uhsdr.sh firmware-pmr171` on 057ae5ca: rc=0, 0 errors (318 s), flash guard, layout, legacy, eeprom, nor and bool order checks ok.
- Not changed: the tuner and SWR sweep glue still compare with `PowerLevelMin()` for their own lowest-step checks.

## Fix round 2 (Aram's review of d61540f5, 18 Dec 2026)
Merged origin/master first (7cf47464: 14 commits, docs only, no conflicts). Code: 88aba2f7.
- Point 1 (the pass needed `swr_live`, whose 0.08 W floor is about 7 or 14 W by the stock's V/UHF scale, over the 6 W
  cap): `swr_live` is out of `txpr_in_t` and of the pass. While the V/UHF factor is not known, at step 1 of the steps,
  on V/UHF, with the SWR trip and the TX timer on and outside the scan and tuner, an unknown reading passes for
  `TXPR_WATT_PASS_MS` (5000) from the key-up, counted in full dt; then the key-up trips with "WATT READING NOT KNOWN > 6 W /
  TX OFF: WATT PROTECTION", whatever the results since. The warning shows for the whole pass, as before. Each key-up has
  its own 5 s. The 5 s figure is ours, to settle with Aram and the owner.
- Point 2 (plain TUNE): `txpr_in_t.tune`, set by the glue from `ts.tune`, closes the pass as the scan and tuner do.
- Point 3 (HF NaN said "LOWER PWR OR RAISE LIMIT"): a NaN trip on HF, or at the pass's end, says "TX OFF: WATT
  PROTECTION". A NaN above step 1 on V/UHF keeps "V/UHF CAP, LOWER POWER" (step 1 is where the pass is).
- "At once" in the tests means no pass: a NaN outside the pass still trips on the SWR trip's count of results, as before.
- Tests (88aba2f7): `test_vu_uncal` now checks the pass holds at 4.99 s and trips at 5 s; trips at 5 s with known
  readings after the pass opened; two 4 s key-ups both pass; TUNE (case 1, in place of the `swr_live` case) trips;
  HF NaN text; a known factor trips a NaN on the count. The old 40 s TX timer check under a NaN pass went: a pass
  can't reach 40 s now; `test_timer` still covers the timer. Not run on the old code: the new tests use the new inputs.
  test_txprotect 0 failed, test_meters 0 failures; `tools/build-uhsdr.sh firmware-pmr171` rc=0, 0 errors, 36 warnings (136 s).
- Left: `Pmr171Meters_SwrLive()` and `meters.trip_swr_live` stay (tested in test_meters), unused by txprotect now.

## Next
- Draft PR #134 (fix round 2 at 88aba2f7). Waits on the coordinator's review and merge check, and on @picocryptfan's approval (protections path). Open: the 5 s figure, for Aram and the owner.

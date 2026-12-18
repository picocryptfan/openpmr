# fm-10m: can the FM power loop on 10 m pass the step's target? (issue #15)

Brief `docs/briefs/fm-10m.md`, rescoped by the coordinator on 16 Dec (the report's mode is uncertain and not taken as evidence; then the meter-scale finding and the owner's 16 Dec power run). Branch `fm-10m`, base `0cf143e1`. No radio runs.

Brief against the code: the glue is `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txcarrier_glue.c` (not `drivers/ui/pmr171/`); `docs/reports/txc-fm-digi-3.md` and `power-steps-3.md` don't exist, so `txc-fm-digi.md` and `power-steps.md` were read.

## Answer: yes, from the code alone
- The loop covers FM (2.5 kHz deviation) keyed on the HF path from 28 MHz (`txc_fm_hi`, `Pmr171TxSwitch_HfKeyed`): 10 m, and 6 m where the HF path keys it. Power there is only BK4819 0x36's low 3 bits, `level x P / 100`, the band's calibrated level 0-7; P starts at 10 (level 0) and the loop trims it once per forward result (`Pmr171Meters_Read` -> `Pmr171TxCarrier_Reading`).
- Its only bound below P 100 (the band's full level) is the meter. Two ways past the target:
  1. The meter shows a forward reading under 0.05 W as 0.01 W (`meters_power_scaled`). The loop measures that as 0.01 x 16 x 30 / 34 = 0.14 W, over its 0.1 hold, so "no carrier seen" counts as under target and P climbs 1 per result to 100. Test: stock copy, meter blind, step 1 ends at P 100, the full level (made-up plant: 10 W).
  2. A meter reading low by more than the loop's x 14.1 settles past the target: the loop stops when reading x 14.1 is near target. Tests: meter 23x low (the 40 m figure, `tx-meter.md`), step 5 settles past 1.2 x 4 W; meter 100x low, step 1 settles at 5 W (made-up plant).
- The coordinator's finding, confirmed: the loop took the meter's scaled watts (`pmr171_meters_glue.c:109`, scale setting 876) and still applied x 14.1 (`txcarrier.c:34-37`), so any scale but x1 moved the loop (set to the 40 m figure, about 14 times under each target). The stock-meter job (draft PR #21) found the stock's loop, shown watts and over-power cut all take 14.12 x F, F the curve x the band's forward trim.
- Whether any of this happened on the tester's radio is not known: the mode is uncertain, and 10 m's meter error and each level's watts are not measured.
- Check against the owner's run (16 Dec, `docs/reports/power-run-16dec.md`, FM step 25, 10 m 19 W, scale x1): the model gives 16-24 W at step 25 when 10 m's meter reads as the loop's x 14.1 assumes, so the data fits a 10 m meter error near 14 (11-17 keeps 19 W inside the loop's 20 %). Test below.

## Fix (`52a1c2f4`, `fc747983`, `3cd835f7`)
- `txc_fmpl_next` (`firmware/txcarrier/`), which the glue now calls instead of `txc_fmpl_step`; the stock copy is unchanged and keeps its tests.
  - P never passes `txc_fmpl_cap(step)` = max(10, 100 x step / 25): steps 1-2 stay at level 0, step 25 may reach the full level; a step lowered while keyed drops P to the new cap at the next result.
  - The loop takes `meters_t.loop_fwd_w`, the forward at scale x1 with the forward trim (the stock's F), worked out in `meters_feed_pwr_trip` whatever the scale; x 14.12 stays. A "watts" mode tried in `fc747983` (the scaled watts, no x 14.12) was replaced in `3cd835f7` on the stock-meter finding; the panelsim stub is back as on master.
- Defaults chosen:
  - The cap is linear in P (the step's share of the band's level). It bounds the 0x36 level whatever the meter reads; it bounds watts only as far as the levels' watts follow P, which is not measured.
  - The brief's "a reading under the floor never below target" was tried in `52a1c2f4` and dropped in `fc747983`: at x1 the loop must climb from level 0, whose reading on 10 m is not known, and a hold there could keep every step at level 0 (the owner's 19 W shows the climb works today). A blind meter now climbs to the step's cap and no further.
- Where the loop's measure is right, every step whose target is reachable under its cap moves on the same results as the stock's loop (test below).

## Tests (host, `test_txcarrier`, linked with `meters.c` for the real formula; `firmware/Makefile` adds `$(MTR)`, `-Imeters`, `-lm`)
- Reproduction on the stock copy: no-carrier value measures over 0.1; blind meter climbs to P 100 at step 1; 23x and 100x low settle past target.
- Must hold: band levels 0-7 plus a fine plant, steps 0-26, meter x1, x14.1, 23, 100, 1000, blind, P never over the cap, steps 1-2 never off level 0, blind at the cap. Step lowered keyed, NaN, stale.
- Must move: meter right at x1, steps 3-25 settle within 20 % and match the stock's loop result for result; x1, 23x low, step 25 climbs past P 50; step 25 at 10 m's x 14.1: 16-24 W.
- `test_meters`: the loop's forward equals the x1 F at scales 50, 100, 2300, 5000 and trims 100, 150.
- Before the fix: mutant without the cap 3 FAIL in `test_txcarrier` (1275 runs over the cap, 63 off level 0; on `fc747983`); mutant feeding the loop the scaled watts 1 FAIL in `test_meters` (6 of 8). With the fix: `txcarrier: ok`, `meters: ok (0 failures)`.

## Radio rows (the owner; 29.600 MHz FM, lowest power, one key-up each, the outside meter)
1. This branch's build, step 1, PTT 2 s: outside meter watts and `run.py diag`'s key-up line (peak forward). Settles what level 0 gives on 10 m.
2. test.11, same settings: the same two readings. Settles whether test.11 climbed (watts well above row 1) or not.

## Checks
- `git merge origin/master` at `54458372`: 49 commits, no conflicts, none in this job's files.
- Host `make check test` on `54458372` (code as `13ce033b`) under the build lock: passed, 0 FAIL lines, no make error; `txcarrier: ok`, `meters: ok (0 failures)`. Two earlier unlocked runs were stopped as superseded.
- `tools/build-uhsdr.sh firmware-pmr171` on `13ce033b`: started detached, pid 1858960, log `build/fm-10m-job/build-54458372.log`; still queued behind other jobs' builds at 04:33 UTC, result not known.
- Not run: `tools/panelsim/check.py` (the stub is back as on master), `pytest tools/txtick`.
- Draft PR #36. Issue #15 comment posted (no tester named).

## Docs made out of date
- `docs/reports/txc-fm-digi.md` § txc-fm-digi-2 describes the unguarded loop as what ships.

Next: read the build log above (rc, warnings, flash size line); then the panelsim check and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`, then radio rows 1-2.

## Fix round (16 Dec 2026, aramder's review of PR #36)
1. Cap by the step in effect: `txc_fmpl_held(p, set, now, ...)` caps at `txc_fmpl_cap` of the lower of `RadioManagement_PowerStepSet()` and `RadioManagement_PowerStep()`; the loop's target stays the step set (the review named only the cap). The glue calls it. Commit 6cb773f5. Test: `test_txc_glue`, step set 25 in effect 1, meter blind: P 100 (cap 10) with the old glue line, at the cap with the fix; `test_txcarrier` checks `txc_fmpl_held` directly.
2. The glue line is now covered: `test_txc_glue` keys FM on 28.5 MHz and feeds `Pmr171TxCarrier_Reading` 200 blind readings at steps 1, 10 and 25-held-to-1. With the unguarded `txc_fmpl_step` there all three fail (P 100); with the fix all pass. Commit 6cb773f5.
3. Middle steps under target (step 10, 3.75 W for 8 W in the test's made-up 8-level plant): not changed, answered on the PR. The cap is linear in P and `txc_fm_pa36` truncates level x P / 100, so step 10 can reach level bits 2 of 7. How 10 m's W follows the 0x36 level bits is not known (not measured), so any other cap curve would be a guess; a cap high enough for step 10 to reach 8 W in that plant (bits 5, P 72) would let a blind meter take step 10 there too. What would settle it: the W at each 0x36 level on 10 m, on an outside meter, then a per-band table keyed by model.
- Merge of origin/master: 17a4715b, 74 commits, no conflicts. Issue #15 stays open.
- Tests on 17a4715b: `test_txcarrier` and `test_txc_glue` pass (run alone while working). Full host suite and `tools/build-uhsdr.sh`: not run yet; at 06:44 UTC the run (pid 2010948, its own process group) had waited 8 min on the build lock, which another job holds.
- Next: when pid 2010948 ends, read `build/fix-fm-10m-tests.log` and `build/fix-fm-10m-build-*.log` in the worktree (`/home/user/Work/pmr171-wt/fix-fm-10m-logs/run.log` has the exit codes), and put the counts here.

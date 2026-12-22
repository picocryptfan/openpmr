# range1-hold: power range 1 runs to the stock's full drive (issue #15)

Branch `range1-hold` on #61 (`watt-protect`, d2c21a69). Code commit 9f6e275e. No radio, no key-up.

## What the stock does
- From issue #15, comment 7798502500 (stock V3.7.2 code and RAM on a tester's radio): with variant 2 the drive is row / 100 x 0.55 x S1 / 10 on range 1 (`0x08045d86`-`0x08045de8`), capped at 0.55 (`0x08045d3e`). CAT 0x28 sets S1 = d0 / 10, clamped to 0-10 (`0x08058416`), so S1 10 gives row x 0.55, as S0 20 on range 0. The front panel's path (`0x08056a3a`) wasn't checked by the commenter.
- Our own notes disagree in part: `hf-review.md` finding 1 says the stock's saved S1 (id 584) holds 0-5, reached 10 only through CAT 0x28, and that the stock's menu handler wasn't traced; `pa-study.md` gives S1 0-10. So full drive on range 1 through CAT is checked; through the stock's front panel it is not known. The hold at 12 came from that finding 1.
- The comment's figures fit the hold: a row of 40 gives 0.0968 at step 11 and 0.1056 at 12-25, as `pmr171_txlast` read.

## Changes (9f6e275e)
1. `eepromcal_hfp_stepmax(1)` is 25 (was 12), so `eepromcal_hfp_step` and `eepromcal_hfp_factor` take steps 13-25 on range 1: variant 2 gives row x 0.55 x step / 25, as range 0. Variant 3 and up: k = step x 10 / 25 now reaches 10 (B[i][9]); which B entry the stock reads on range 1 (k from `0x08048dd8`) was not compared.
2. `cat_power_step` held range 1 at 12 as well (a second copy of the hold); it now runs to 25 (d0 100 gives step 25).
3. Every trip is unchanged: the watt protection, SWR trip and the rest don't read the step or the range. The stock's range-1 DAC cap of 200 above band index 3 is already in `txsw_stock_drive` (`test_txswitch.c:427`).

## The range in one place: not done here
Three places today, as the comment found: `pmr171_txcal.range` (from the EEPROM, sets the drive), the `pmr171_pwr_range` static in `pmr171_cat_glue.c` (RAM, 0 at start, 0x28's scale, stepped by 0x2C), and `ts.power_level == PA_LEVEL_FULL` (CAT status bit 5). Why not here: in the stock, 0x2C changes the range the drive uses and with it the pre-PA bias entry (id 478 or 479, `0x0804caec`) and the trim set. Tying 0x2C to `pmr171_txcal.range` would let CAT change the TX bias path, which nobody has compared with our code. With the hold gone, 0x28's two scales give the same step to within rounding (d0 / 5 x 25 / 20 against d0 / 10 x 25 / 10), so the split no longer changes the drive. Bit 5 could follow `pmr171_txcal.range` on its own (the stock clears it on range 1, `0x08053116`, not re-checked by the commenter); left for a review.

## Tests (on 9f6e275e)
- Changed expectations, each with its reason beside it: `test_eepromcal` (range 1 at steps 13-25, FULL, `stepmax(1)`, variant 3 at step 25) and `test_cat` (`cat_power_step(1, 100)` is 25).
- New: `test_eepromcal` range-1 radio with a row of 40 (the issue's 0.0968 and 0.1056, then rising at every step to row x 0.55 at 25); `test_txprotect` `test_range1_above12`: at each step 13-25 on range 1 the drive is above step 12's, and the 21 W watt trip and the SWR trip act on 40 m. The Makefile links eepromcal into `test_txprotect` for it.
- Built against d2c21a69's `eepromcal.c/.h` and `cat_dispatch.c/.h` with the new tests: `test_eepromcal` exit 1 (46 FAIL lines), `test_txprotect` exit 1 (18), `test_cat` exit 1 (2).
- Pass on 9f6e275e: test_eepromcal, test_txprotect, test_cat, test_catmode, test_txchain, test_txswitch, test_keyup_ops, test_rfp_startup, test_fmchip, test_fmapp, test_txsweep, test_power. There is no `test_pwrtab` in the tree; `test_power` ran in its place. No full suite.
- Build: `tools/build-uhsdr.sh firmware-pmr171` not run: a merge check was running at the end (17 Dec 2026), and the brief says heavy runs wait for it. The build is owed.

## Docs made out of date
`hf-review.md` finding 1 and `hf-power.md` finding 1 (range 1 held at S1 5) are superseded by this report.

## First radio try (not run here; Aram's ask)
1. A radio whose power range is 1 (id 12, `ts+0x128`), this build installed, the HF port into a 50 ohm dummy load with a watt meter; watt protection at 21 W, SWR trip at 3. Each key-up with its maintainer's OK.
2. 40 m, 7.200 MHz, FM, step 12: key 2-3 s; note the output and `pmr171_txlast`'s drive (row / 100 x 0.55 x 12 / 25).
3. Step 13, then one step at a time: the drive should rise by row / 100 x 0.55 / 25 a step. Stop at the dummy load's rating or before the supply's current limit (a 3 A limit browned a radio out once).
4. The watt trip doesn't act on the shown watts alone. It takes the larger of 14.12 x F and the shown forward watts (`firmware/meters/meters.c:224-229`; 14.12 is `METERS_LIMIT_X100` 1412, `meters.h:72`), F being the forward reading at meter scale 100 % with the forward trim. From `run.py diag`'s last key-up lines: F = peak forward x 100 / meter scale %, so at meter scale 100 % the trip reads 14.12 x the peak forward. Where the two neighbouring bands' trims differ, the trip takes the larger, so it can read a little higher. Set the watt limit just under 14.12 x F of a key-up already seen and key the next step: the watt trip should end the key-up within 25 readings.

## Review round 1 (Aram, on 97dfb73e)
1. The size of the jump: in `CHANGELOG.md` (Not released yet), with the readings from `docs/reports/power-steps-16dec.md` (on master, not on this branch): 40 m 1.8 W at step 12, 23 W at step 25; 20 m 2 W and 22 W (22 falling to 21 during the key-up). The radio there was not held at 12 (its readings rise past step 12), and power-steps.md names it variant 2, whose range 1 drive is now range 0's. There are no release notes for the next build yet; whoever writes them takes this line.
2. `test_txcarrier` (921a62a0): for steps 1-25 on range 1, the step in effect (`eepromcal_hfp_step`) is the step set, and with fm-10m's loop (#36) the cap and where the loop settles are 10, 10, 12, 16 ... 48 (12) ... 96, 100 (25) %. This branch has no #36, so the cap checks use weak references and run once master is merged in; here they print a note. Checked by hand against master's `txcarrier.c` (07961821): 0 failures; with d2c21a69's `eepromcal.c` (the hold), 39 (steps 13-25, three checks each).
3. 14.12: in master's code since meter-users (`firmware/meters/meters.h:76` on 07961821, `METERS_LIMIT_X100 1412u`). It is the stock's own factor, 16 x 30 / 34, read in the stock code (`docs/reports/stock-meter.md`, `0x0804f364`); nothing from this unit's calibration goes into it. Step 4 above gives the formula.
- Not done (follow-ups, not in the brief): the comments at `radio_management.c:702`, `test_cat.c` and `eepromcal.h`; `txprotect` not seeing the step; #66's saved points. Merging master stays with the coordinator, before any radio image of this branch.

## Review round 1 follow-ups (12e79281)
- Stale comments: `radio_management.c:702` (the step in effect, now eepromcal_hfp_stepmax: 25 on ranges 0 and 1), `test_cat.c:608`; `eepromcal.h:291-295`: on variants 0-2 step 25 is row x 0.55 on both ranges, on variant 3 and up it is B[i][9] on range 1 and B[i][19] on range 0 (`eepromcal_hfp_factor`, k = s x sdiv / 25).
- txprotect and the step: no protection needs it. `txpr_in_t` (`txprotect.h:87-106`) has no step; the SWR trip counts results over the threshold (`txprotect.c:134-136`), the watt trip forward watts over `txpr_watt_limit` (`txprotect.c:139-151`), the PA heat sets `power_min` (`txprotect.c:163-169`) and `txpr_step` sets the lowest level, whatever the step. The range-1 hold was never in txprotect: it was `eepromcal_hfp_stepmax` and `cat_power_step`, both gone here. `test_range1_above12` now checks the drive at steps 13-25 and each trip once, with that reason in its comment (same assertions).
- #66 (open, `pwr-watts` at d429ca71): `pwrtab` limits a point's step by the model's 25 (`pwrtab.c:143`, `:190`), not the range, so a range-1 radio on a #66 image could save points at steps 13-25 measured at step 12's drive. None of the 5 tags holds `firmware/pwrtab`, so no release wrote such points. Whichever of #66 and #105 merges second needs a one-time drop of range-1 points above step 12, by a store marker as `txpr_power_store_step` does; not done here (another branch).
- Tests on 12e79281: test_cat, test_txprotect, test_eepromcal, test_txcarrier pass. Build `firmware-pmr171` on 12e79281 started 10:50 UTC, log `~/.cache/openpmr-jobs/fix-105-2/build-12e79281.log`; result not known at hand-back.
- Next: Aram's re-review; the #66 marker above; master merged in before any radio image.

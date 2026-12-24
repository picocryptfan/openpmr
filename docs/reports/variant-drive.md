# variant-drive: the HF drive and the step on board variants A 0 and 1 (22 Dec 2026)

Brief: `variant-drive` (power-path-review H1). Branch `variant-drive` off master 9dbee000. No radio, no key-up. Not seen on an A 0 or A 1 radio: none is here, and none is known to be in use.

## H1: confirmed in the code, not reachable on a radio today
- Confirmed: on master `eepromcal_hfp_factor` (`firmware/eepromcal/eepromcal.c`, base lines 620-626) gave row / 100 x 0.55 on A 0 and 1 at every step; only A 2 multiplied by step / 25. The host test printed, band 3, row 70, range 0: A 0 and A 1 0.3850 at steps 1, 2, 12 and 25 (commit f16710bc, 10 failures).
- No other path makes the step act on A 0/1: the step reaches the HF drive only through that factor (`Pmr171EepromCal_HfFactor`, `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_eepromcal_glue.c` :109-131, and `pwrtab_drive` through `factor_at`, `firmware/pwrtab/pwrtab.c` :171-183). The docs name no DAC or bias line set by the step: the bias DAC (`eepromcal_bias_dac`) takes the band, not the step, and `docs/reports/hf-power.md` gives the stock's rule as the row alone on A 0-2 with S taken on A 2 alone (the same in `eepromcal.h`'s rule comment).
- Not reachable today, so no effect on air: our firmware keys HF only on a known board, and `rfp_board_rows` (`firmware/rfpath/rfp_board.c` :7-8) has one row, the PMR-171 on A 2. A 1 (expander inputs 2) and A 3 match no row, so the board stays unknown and `eepromcal_hfp_path` refuses the key-up ("TX values not known"). A 0 is never decoded: `rfp_variant_a_from_inputs` (`firmware/rfpath/rfpath.c` :34-44) maps inputs 0-2 to A 2, 3 and 1 and refuses 3, where the stock keeps its saved value.
- So the review's findings about A 0/1 (AM's step 2, the hot-PA step 1, #299's caps, the tune step, #66's watts) describe a latent fault: it would have gone live the day a board row for A 0 or A 1 is added. None of them falls away; none acts today.

## Fix (the rule in the table by model and variant)
- efd0d1b6: `hfp_rows` in `eepromcal.c` now holds the rule by model and a range of variant A: PMR-171 A 0-2 row / 100 x 0.55 x step / 25, A 3 and up B's column as before. A range, since `EEPROMCAL_ANY_VARIANT` is 0, the same as A 0. The `variant <= 2` and `variant == 2` tests are gone from `eepromcal_hfp_factor`.
- Rule chosen: the A 2 rule, as the brief asks. The stock and the docs show no rule for A 0/1 but "row, no S", which is the fault itself. At step 25 the factor equals today's (row x 0.55); at every step below it is lower; it is never higher. On A 0/1 that is less drive than the stock gives at the same step.
- A 2 and A 3 unchanged (the test's printed figures and every existing A 2 and A 3 check the same).

## Tests (host only; firmware/test)
- f16710bc (test first, code unchanged): test_eepromcal FAIL, 10 failures, all in the new checks: A 0/1 at steps 1, 2 and 12 equal to the top.
- efd0d1b6 (fix): test_eepromcal 1 failure, line 599, an older check that A 1 at step 1 is capped at 0.55 (row 250): it pinned the old rule. 09704bfd checks the cap on A 1 at step 25 instead and adds step 1 at 0.055: the cap stays checked on A 1. Named here as a changed assertion for the coordinator's review.
- 09704bfd: test_eepromcal ok (0 failures); prints A 0-2 0.0154, 0.0308, 0.1848, 0.3850 at steps 1, 2, 12, 25; A 3 0.0660, 0.0660, 0.1100, 0.1705.
- efd0d1b6: test_pwrtab ok (0), test_txprotect ok (0), test_txsweep 0 failures (160374 checks). 09704bfd: test_vupower ok (it stubs the factor).
- The step caps at A 0-2: hot-PA hold and tune step 1: 0.0154 (was 0.3850 on A 0/1); AM step 2: 0.0308 (was 0.3850).

## Build
- b6b7f5c5 (code as 09704bfd): `tools/build-uhsdr.sh firmware-pmr171` rc=0, errors=0, 36 warnings (none in eepromcal), flash guard 59 checks 0 failed, every ELF check and negative test ok. No merge check was running at its start.

## Not known
- Whether any A 0 or A 1 unit (stock "HW: V3.0") is in use, and whether such a board sets power some other way in hardware: no A 0/1 board or schematic is here.

## Docs made out of date
- `docs/reports/hf-power.md` and `docs/hardware-reference.md` describe the stock's rule (still right for the stock); `eepromcal.h`'s comment now says ours scales A 0 and 1 too.

Next: the coordinator's merge check; nothing left in this job.

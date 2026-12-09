# power-steps: the power setting as steps 1-20 (9 Dec 2026)

Brief `docs/briefs/power-steps.md`. Running record; checks and Next at the end.

## Done
- Host (main): `eepromcal_hfp_step(step, range)` holds the step to 20 (range 0) or 10 (range 1), `eepromcal_hfp_stepmax`; `eepromcal_hfp_factor` takes our step: A 2 row/100 x 0.55 x step/20, capped 0.55. `cat_power_step` (0x28). STATE/STATE_SET step (1.6). Tune power row as steps. `mv_fmt_pstep`.

## Next
- Fork: steps table, fold-back to step 1, CAT, link, main view; web app; panelsim scene; docs; checks.

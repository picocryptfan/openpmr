# Power steps 26 to 30 (steps-30)

Brief: `steps-30.md` (21 Dec 2026). Branch `steps-30`, from master `55747a5f`. No radio was used; the step 26-30 figures are untested on a radio and wait on a harmonics check before they ship in 1.0.

## What changed

- `bcfef158` Steps 1-30. `PMR171_POWER_STEPS` and `TXPR_POWER_STEPS` are 30; the level is still `steps - step`, so step 30 is level 0, step 1 level 29, and "as TX power" for tune is 30 (`PA_LEVEL_TUNE_KEEP_CURRENT`). The levels table has 30 entries. The power key, the PA panel's Power step row (1-30) and the Tune power rows (PA panel and Settings, 30 to 1 and "as TX power") all reach 30.
- Drive (`eepromcal.c`): new `eepromcal_hfp_top(range, variant)` and `eepromcal_hfp_step_v`, a table keyed by variant A. On A 2 the stock's rule goes on past 25 by the same formula, row / 100 x 0.55 x step / 25, still capped at 0.55, so step 30 is 1.2 times step 25's drive where the cap allows. On A 0 and 1 the drive is the row alone (the step never changed it), and on A 3 and up table B's columns end at the stock's top: those variants hold 26-30 at 25, and the screen shows the held step as "PA H 25 (30)" with the power marked modified. A step past 30 is refused, as past 25 was before. The glue (`Pmr171EepromCal_StepInEffect`, `Pmr171EepromCal_HfFactor`) passes the board's variant.
- FM power loop on 10 m and 6 m (`txcarrier.c`): steps 26-30 take step 25's target (20 W, the end of the stock's 0-20 W setting) and cap (100 %, the band's full level). Before, a step above 25 had no target and the loop lowered the drive.
- Red: `mv_pstep_red(step)` (`mainview.c`), above 25. The main screen's PA item, the PA panel's Power step and Tune power values, and the Settings Tune power value draw red above 25; 1-25 keep their colours.
- Saved settings: marker `EEPROM_PMR171_PWR_STEPS` 3 means steps 1-30. A store from the 1-25 builds (marker 2) loads with the same steps: each level 5 up, its 25 (step 1, or tune "as TX power") becomes 30. The older stores (markers 0 and 1) land on the same steps as before. A fresh store is still step 5.
- `fd2bae0b` Host tests: checks that held the old top at 25 (the drive rule refusing 26, the FM loop's cap at 26, the PA panel holding at 25, the tune lists) now name 30 and 31.
- `2ac51342` The link's STATE_SET step is held to 1-25 by `OPROTO_CHAN_STEP_MAX`, the protocol's own range.

## Choices (defaults I picked)

- CAT 0x28 (`cat_power_step`) stays 1-25, unchanged: it maps the stock's drive scale, whose top is step 25. Hamlib's driver sets no power.
- The link (oproto STATE_SET) stays 1-25 as well: the app shows no red, so a step above 25 is set only on the radio. The STATE it sends can report 26-30.
- Channels keep steps 1-25 (`OPROTO_CHAN_STEP_MAX`, `chanui`): a channel's step is a link protocol value.
- Tune power goes to 30 too (its list is indexed by level, so it had to change), drawn red above 25.
- The watts table (`pwrtab`, "Point step") stays 1-25: its points and the watts mode end at the stock's top, so the watts mode never picks a step above 25. The meter's watts reading does not depend on the step.
- Variants A 0, 1 and 3 and up hold at 25 (above). Any band on A 2 whose row is 100 or more is already at the 0.55 cap at step 25, so 26-30 add nothing there; whether this radio's rows are under 100 is not known here.

## Protections at 26-30

The SWR trip, the watt protection, the PA temperature limit and its fold-back, the TX timer, TX lock and TX range read no step (the fold-back goes to `RadioManagement_PowerLevelMin()`, now level 29, step 1). New host test `test_step30`: step 30 folds back to step 1 and returns, and the SWR trip and the watt protection trip at step 30. The watt protection's default is 25 W; step 25 on 40 m read about 24 W at the sitting, so steps above 25 there may trip it until the user raises the limit (not measured).

## Tests (host, on `2ac51342`)

test_txprotect ok (0 failed), test_eepromcal ok, test_mainview 0 failed, test_txcarrier ok, test_settings 6433349 checks 0 failed, test_uikeys 11143 checks 0 failed, test_cat passed, test_oproto 0 failed, test_pwrtab ok, test_chanui 0 failed, test_vupower ok, test_setstate_glue ok, test_tune_glue 0 failed, test_txc_glue ok. The new checks were not run against the base commit, so whether each failed before the change is not checked. No full suite (merge-check queue).

Firmware build: ok, see Build below.

## Build

`tools/build-uhsdr.sh firmware-pmr171` on `2ac51342`, 02:07-02:23 UTC (13 min waiting on a merge check's lock): rc=0, 129 s, 36 warnings, 0 errors; flash guard 59 checks 0 failed, layout ok (bank 1 98136 B free), legacy, EEPROM, pins, NOR and bool order checks ok. Warnings not compared with the base.

## Docs made out of date

Name steps 1-25 (by a search for "1-25", not read through): `docs/manual/03-keys-and-screens.md`, `docs/manual/04-settings.md`, `docs/settings-app.md`, `docs/stock-firmware.md` (the stock, likely right as is), `docs/reports/power-steps.md`. `docs/protocol.md`'s 1-25 for the link stays right.

## Next

Harmonics check (Aram) at steps 26-30 before 1.0; a radio run of steps 26-30 on 40 m and 20 m with the owner watching.

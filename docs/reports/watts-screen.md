# Power in watts on the radio's screens

For the TX review. Branch `watts-screen`, from `watts-power` (a1dab6d76). No radio was used and nothing was keyed. Short paths: `F` is `firmware/`, `P` is `uhsdr/mchf-eclipse/drivers/pmr171/`.

## What changes the drive
1. **Keyed as set** (bc0269f65). `pmr171_low_power` is 1 by default, and `pwr_form` (`P/pmr171_eepromcal_glue.c`), where every power set by hand, an app or CAT ends up, sets it to 1. The Low power row is gone.
2. **First start after the update:** a stored 0 keeps each band's power raised as before, until the power is next set. A stored 1, or no value, is keyed as set.
3. **Hold TUNE** keeps the band's own tune step on both power ranges, however little is set (4c7f00055, cf63f98a9). `Pmr171Tuner_TuneFloor`; the table's watts there are still checked against Watt protection.
4. **The knob, the POWER key and the channel editor** go by watt stops, 0.1 to 20 W (cf63f98a9). Passed over: 0.5 to 3 W on 17 m (#411), and under 15 W for FM on 10 m. From the lowest, the POWER key goes round to the band's most in one press.
5. **A new radio** starts at 5 W, or at step 5 on a board with no table.
6. **"Power set by"** (id 1015: 0 Watts, 1 Steps) changes the screens and the knob, not the drive.
7. **The low line**, `Pmr171Tuner_PowerNote`, and its two limits for the link, `Pmr171Tuner_PowerLimits(hz, &trip_dw, &tune_dw)`: 0.1 W, by band and mode, 0 not known.

## The words, by state (1c07176b5; it changes words only, no drive)
| State | Main screen | Power panel | Channel editor | Settings, Power in watts |
|---|---|---|---|---|
| 5 W set | PA 5W | 5W | 5W | 5W |
| 20 W set, the band gives 15 | PA 15W MAX | 15W MAX | 15W MAX | 15W MAX (20) |
| 10 W set, held at 5 | PA 5W (10) | 5W (10) | not held: 10W | 5W (10) |
| a saved step, about 3 W | PA ~3W | ~3W | ~3W | steps, ~3W |
| 5 W set, FM on 10 m | PA 5W, no TX | 5W, no TX | 5W, no TX | 5W, no TX |
| step 5, no table | PA L 5 | step 5, not measured | step 5, not measured | steps |
| 5 W set, no table, step 14 in use | STEP 14, NOT MEASURED | step 14, not measured | step 14, not measured | 5W, and a line why |
| Power set by Steps | PA L 5 | Power step 5 | step 5 | steps |

- The POWER key shows its result on the main screen. A refusal, or the low line, goes on the note line.
- Tune power is stored as a step. It shows "~3W", "step 6, not measured", or the number alone in steps. The manual says so.
- The low line reads "Under 0.9 W: no SWR trip or auto tune" or "Under 5.0 W: no auto tune", the same in the panel, the POWER key, CAT 0x28 and Settings.
- Before 1c07176b5, 5 W set and then FM on 10 m showed as a plain step though a key-up was refused, and Settings showed "20.0 W" where the panel said "15W MAX".

## Found, not fixed
- The top line's room and `wattmain`: done in watts-about, below.
- "calibration not read" is too long for the panel's row, by the row's width in `wattstep`; that state was not drawn. "uncalibrated" would fit. It is in `Pmr171EepromCal_NoWatts`, in a file `watts-fix` has.
- A channel under 1 W on a band with the user's own table reads "0.5W", though its key-up is refused.
- `voice-limiter` adds three of the same simulator stand-ins (`Pmr171Keys_TuneHeld`, `Pmr171EepromCal_StepDw`, `Pmr171TxProtect_DriveMs`): whichever merges second must drop its copies.

## Tests
- 31 test programs built and run on the firmware code of 1c07176b5: all pass. New: `test_pwrwords` (the main screen, panel and Settings columns above, cut from the glues' own text), the panel's hooks in `test_uikeys`, the channel editor's in `test_chanui`. `test_pwrfloor_glue`: 541,426 checks.
- `test_chs2` alone, on 4a2929745: 151,405 checks, 0 failed, about 3.5 minutes. This job changed nothing it is built from.
- 48 rules undone one at a time in a copy: 44 made their test fail. Four did not, all in `test_pwrfloor_glue`, which `watts-fix` has:
  - `wattset_next`'s 1 W limit on the user's own table;
  - the same limit in `Pmr171EepromCal_ChanTurn`;
  - `Pmr171EepromCal_KeyedDw` when Watt protection is turned down after the power was set;
  - `Pmr171EepromCal_PwrNext` handing back a refused stop, so that the reason is shown.
- `armsyn.sh` since 4a2929745, on the code of 1c07176b5: 27 files, 0 errors.
- Panelsim on bb8a41f6a: it builds, and ten scenes pass (`main`, `palow`, three `pafloor`, five `watt`). The scenes' watts are made up. The whole check: see Next.

## Pictures (on the owner's computer, `/home/user/.cache/tmp/watts3/pictures/`)
`wattpa.png` (the panel at 5 W), `wattlow.png` (0.5 W and its line), `wattmax.png` (20 W asked, 15 given). Also `wattstep.png`, `palow.png` and `wattmain.png`.

## Next
1. The whole panelsim check, started on 4c38f2b89 at 01:43 UTC on 25 Dec: `/home/user/.cache/tmp/watts3/simall.log`, last line. Edit nothing in this worktree until it ends.
2. The build, not queued: `fw watts-screen test_wattset test_pwrfloor_glue test_pwrwords test_settings test_uikeys test_chanui test_chanui_keyed test_tuner_glue test_meters_glue test_mainview test_rmsteps_glue test_banddrive test_uiapps test_fmapp test_menuwalk`.
3. "uncalibrated", in the panel's row.
4. `web/settings-table.js` has no id 1015 on this branch: the app job's.

## watts-about (branch `watts-about`, code at d6baeaae8)
From this branch, with `watts-table` (3a98b453c) and `watts-fix` (809178816) merged in. No radio, nothing keyed.
- **Step beside the watts, down only** (9c52778ac, now `watts-fix`'s line): `wattset_step_under` skipped bands that can't give the figure. With 60 m's row as it was in 9247732a3, ending at step 14.5 on range 1, the step kept beside 18.4 W was 18, and `test_wattset` failed 1,668 checks. The row in 3a98b453c ends at 25, so a made-up short row holds the rule now.
- **"about 5W"**: `wattstab_measured(model, variant, hz)` has the ten bands' edges by board, whatever the region. 60 m is 5.3305 to 5.4065 MHz, `txpolicy`'s row, my choice. Outside them the main screen, Power panel, Settings and channel editor say "about 5W", "about 15W MAX" or "about 5W (10)"; a step stays "~3W". The drive, CAT and Hamlib don't use it. The help says the owner's words, and "No table: steps." after them.
- **XIT and split:** XIT is added in receive (keyed, the dial has it). The channel editor asks for the channel's own TX frequency.
- **Redraw:** turning the dial didn't redraw the top line, so `Pmr171MainView_TunerIcon`, run by the tuner's tick, draws it when the dial goes over an edge.
- **Top line:** the power was never drawn on it. The line holds a fixed number of items, `STRIP_MAX` 11, and the glue adds 13, so the power (12th) and Crypt's last receive (13th) were dropped whatever the room. It is 13 now, and `test_pwrwords`' build counts them. The AGC word goes when the power needs its place, and stays when that wouldn't help. "about" becomes "~" when it is too long: beside "3.2k" with no clock it is, so the main screen says "PA ~5W". NR and NB still come before the power.
- **`wattmain`:** both were wrong. The screen, as above; and the scene set the power directly, after which nothing drew the top line. It draws it now as a power set on the radio does. `wattnear` and `wattnearp` turn the dial over 20 m's edge.
- **The four rules:** three now fail their test when undone. The fourth, `wattset_next`'s 1 W limit, can't: undone, the stops stay the same in every case tested. That it stops at 1 W is tested.
- **Rules undone in a copy:** 20 in all, 19 caught, that one not. 16 of them ran before the last two merges.
- **Tests on 7a998065c:** `test_wattstab` 0 failures, `test_pwrfloor_glue` 652,605 checks, `test_pwrcap_glue` 1,004,754, `test_pwrwords` 52, `test_settings` 6,446,871, all 0 failed; 13 scenes ok; `armsyn.sh` since 1c07176b5, 22 files, 0 errors. `test_wattset` had 1 failure there, in this job's own new check; d6baeaae8 changes that test alone, and it has 0 on it. The whole panelsim check was not run.
- **For the app's job:** `Pmr171EepromCal_PwrRead()` is 1 inside a measured band, 0 for "about". STATE doesn't carry it, so the app doesn't say "about" yet. `web/settings-table.js` needs the new help.
- **Open:** on range 0, 60, 30, 15, 12 and 10 m have no readings of their own (30, 15, 12 and 10 m use range 1's), yet they show "5W": the flag goes by board, as the brief asks. With the clock shown the top line has less room; not drawn here.
- **Build line:** `fw watts-about test_wattset test_wattstab test_pwrfloor_glue test_pwrcap_glue test_pwrwords test_settings test_uikeys test_chanui test_chanui_keyed test_tuner_glue test_mainview`. Not queued.

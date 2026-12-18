# pa-temp-limit: the PA temperature limit as a setting (16 Dec 2026)

Brief: `docs/briefs/pa-temp-limit.md`. Branch `pa-temp-limit`. No radio runs, no TX.

## Done
- `72c41a7e` the setting and its protection:
  - PA TEMP LIMIT, store id 878 (`EEPROM_PMR171_PA_TEMP_LIMIT`, `EEPROM_FIRST_UNUSED` 879; 877 left for `tuner-stock-search`), 40-70 C, default 70. Settings row "PA temp limit" in Transmit, right after the two watt limits; it reaches the menu, the link and the apps through the settings table, as the SWR trip's row does (get and set in `pmr171_uiapps_glue.c`, the store descriptor in `ui_configuration.c`, a panelsim stub).
  - `firmware/txprotect`: the row's `temp_on_c`/`temp_off_c` (71/64) become `temp_limit_max_c` 70 (the setting's ceiling on this model), `temp_clear_k` 6 and `temp_drop_k` 5. The limit in use is the setting, never past the row's ceiling; a setting outside 40-70 refuses key-up (NO TX: SETTING) and the row's ceiling acts meanwhile.
  - Keyed at the limit: latched HIGH_TEMP, PA off and unkey, held until PTT is released (the SWR trip's latch). Key-up refused from the limit until the limit less 6 (64 at 70). Keyed at the limit less 5 (65 at 70): the lowest step for the rest of the key-up (Q7). An unknown or out-of-range reading refuses key-up, as before, and now trips while keyed (NO TX: PA TEMP).
  - One source: `meters.c`'s 70/64 and `meters_temp_high()` had no caller in the firmware (`grep` over `firmware/`, `uhsdr/`, `tools/`); removed with their three asserts in `test_meters.c`. Their cases (refuse, clear point) are now in `test_txprotect.c`.
- `51908e3d` web app: the bad-setting text names the PA temperature limit.
- `a80e991c` docs: `docs/settings-app.md` row, `development/hidden-settings.md` (range stops at 70, why).

## Tests (host, `firmware/test/test_txprotect.c`)
Each new test fails with its edit taken out (mutation run, `build/pa-mut.py`, not committed):
| Test | Edit taken out | Fails |
|---|---|---|
| refuse at the limit (70; 50; 40) | `>= tlim` back to `> tlim` | 14 |
| clear at the clear point (64; 44 at 50) | clear point back to a fixed 64 | 1 |
| unknown refuses | the NO_TEMP reason | 7 |
| unknown while keyed trips | the keyed `!temp_ok` trip | 3 |
| never past the model row (a row at 60, setting 70) | the clamp to the row | 1 |
| out-of-range setting refused (39, 71, 0) | `!tlim_ok` in BAD_SETTING | 3 |
| keyed at the limit unkeys and latches | the keyed HIGH_TEMP latch | 5 |
| drop to step 1 at the limit less 5 (65; 45 at 50) | the drop point back to the limit | 3 |
| an old store loads 70 (the descriptor's default, id 878, the glue's start value) | the descriptor's default | 1 |

Changed to the new behaviour (the brief's): `test_temp` (69 allowed, 70 refused; before 70 allowed, 71 refused) and `test_step_down` (65 keyed drops; before 71 keyed dropped and never unkeyed). `test_meters_fed` reads the limit from the new row fields. `test_hop.c` and `test_rtsrule.c` feed `.temp_limit_c = 70` (a new input; without it their key-ups are refused as a bad setting).

Results: see "Final checks".

## Choices
- "At the limit" read as the brief says: refuse and trip at 70 with the default, one degree under today's 71 and under `thermal-review` section 4's "trips from 71 in whole degrees". The coordinator may want that settled; it is one comparison in `txprotect.c`.
- The trip's reason is HIGH_TEMP (unknown reading: NO_TEMP), the texts the stock names. Help text: "At this, transmit stops. 5 C under it, power drops to step 1. Key-up again from 6 C under it." STYLE.md not re-read for this one line.
- README and CHANGELOG not touched: they describe released builds; the next release's notes should name the setting.

## Final checks
- Merge of `origin/master` (0e3bd8f1): 18 commits, no conflicts; store id 878 still free on master.
- On 0e3bd8f1: `test_txprotect`, `test_settings`, `test_meters`, `test_hop`, `test_rtsrule` each 0 failed (run one by one, no lock). Web tests (`node --test`, on `a80e991c`): 302 of 302 passed.
- Full host suite (`make check test` under the build lock): started 16 Dec, pid 1875422, log `build/pa-temp-limit-tests.log`; still queued on the build lock when the call budget ran out, so no result. It runs on the worktree's tree when it gets the lock, which is 0e3bd8f1.
- `tools/build-uhsdr.sh`: not run (budget).

## Next
Done: code, tests, docs, merge, draft pull request. Left: read `build/pa-temp-limit-tests.log` once pid 1875422 ends (last line, FAIL count), then run `tools/build-uhsdr.sh` once on this branch. Radio (the owner there): receive only, set the limit under the PA's reading and check key-up is refused with HIGH_TEMP; then a key-up the owner allows.

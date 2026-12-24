# settings-app-fix (22 Dec 2026, known issue 23)

Branch `settings-app-fix`, base `31aa94b3` (master, #287 merged). No radio.

## Done
- `9679bc946`: the USB audio panel (hold RF) was already wired, by dead-keys (`c30c9cb73`): Format sets Settings' USB to the PC (id 436, `pmr171_usb_sdr`, read by `audio_driver.c` each block); the second row sets Settings' Line in gain (id 79) through the link's setter. Since usb-gain-fix (`fc92b5100`) that row is the line in jack's gain alone, and a turn with USB audio as the TX source is refused, so its label "USB/line in gain" promised a level it no longer sets. Renamed "Line in gain". Test: `test_uikeys` checks the label; it failed first (`test_uikeys.c:944`, 1 of 11125), then passed.
- `1d278c2c2`: panelsim scene `setwalk`: from the groups list, every Settings group in turn, each of its rows one turn at a time (each page and its scroll), then back to the groups. The covered-text, band and lost-text checks span the whole walk, so any overdraw, stale text or clipped row on any page fails it. Not run: see Not done.
- `e412c026f` (docs): README, manual chapters 3, 9 and 10 said the USB audio panel drives nothing; now "built, not tested with a PC". `development/hidden-settings.md`: the row's new name. Nothing hidden.

## Not done
- panelsim was not run: a merge check (check-337) ran the whole job, and heavy runs wait for none. So no drawing fault is pinned or fixed here, and no screenshot was taken. The last panelsim run on record, check-287 at `3155ab50` (22 Dec 06:22 UTC), passed, set scenes included. Which screens showed faults on a radio is recorded only as test.6's Apps grid help line cut off (manual chapter 9); later builds have not been looked at on a radio.
- Next: `cd ~/Work/pmr171-wt/settings-app-fix && ~/Work/.venv/bin/python -I tools/panelsim/check.py` once no merge check runs; then look at `build/panelsim/setwalk.png` and each error the walk lists, and fix each with the walk failing first.
- Freq. calibration row: left to #188. Calibration trims: left read only.

## Tests (run again on this report's commit)
test_uikeys 11125 checks 0 failed; test_uikeys_rxonly 11125/0; test_uiapps 67762/0; test_settings 6433457/0; test_menuwalk ok. panelsim: not run. Firmware build: queued (`fw settings-app-fix`), result not known at hand-back.

## Known issue 23, new text
"The Settings app had drawing faults on a radio in test.6 (the Apps grid's help line cut off); later builds have not been looked at on a radio. panelsim's walk of every Settings page (`setwalk`) is built, its first run pending. The USB audio panel is built, not tested with a PC. The Freq. calibration row shows but does nothing: #188 hides it. The calibration trims are read only."

Docs made out of date: `docs/coverage.md` rows remote (Settings app) and USB audio still say the panel's rows drive nothing.

## panelsim-338-339 (22 Dec 2026)
- `f9674870e` (docs): `docs/coverage.md`, the USB audio row: the panel is built, not tested with a PC (Format sets USB to the PC, Line in gain sets the line in jack's gain), in place of "drive nothing".
- panelsim run 1, on `f9674870e` (17:53 UTC): the main build failed, so -9 of 141 scenes passed (every main scene unrun). Cause, this branch's: `setwalk`'s opening brace sat inside its comment (`sim_main.c:1123`, -Wmisleading-indentation), so the `if` guarded one call and the walk's loop ran in every set scene.
- `81ebd1bb4`: the comment moved above the `if`, the brace on its own line. Not run again: a firmware build from the build queue (`build-uhsdr.sh`) started during the job, and one heavy run at a time. Whether setwalk finds drawing faults is not known.
- Next: once no merge check or firmware build runs, `cd ~/Work/pmr171-wt/settings-app-fix && ~/Work/.venv/bin/python -I tools/panelsim/check.py`; then fix each fault setwalk lists.

## fix-338 (22 Dec 2026)
- The fault: panelsim 140/141, `setwalk: sim failed: record full`. The record is one in-memory buffer per scene, `rec[24u << 20]` in `tools/panelsim/main/sim_main.c`, unchanged since panelsim began (`033ae96a2`), written out at the scene's end and decoded whole by check.py. A set scene alone records 5.4 to 7.3 MB (apps grid and the settings app opening, from the last run's `.rec` files), and the walk adds every group's page and every row's turn, so the one scene passed 24 MB. Its full size was not measured (the sim stops at the limit).
- Chosen: split the walk, not raise the limit. Each scene stays a size check.py already decodes, the parts run in parallel like other scenes, and the limit keeps guarding every other scene.
- `945d2c405`: `setwalk` became `setwalk1` to `setwalk4` (`SETWALK_PARTS`, one define in sim_main.c that check.py reads). Part k walks groups k*ST_GROUPS/4 to (k+1)*ST_GROUPS/4 in table order, the same keys per group and row as before, so the four together read every row of every group, and a new group falls into the last part. A part name out of range fails the scene. Superseded by `946095590` below.
- Run on `1d6f919e` (19:19 UTC): 141/144; setwalk1, setwalk2 and setwalk4 still filled the record (one group alone, index 10, filled it).
- `946095590`: each part is an even share of the walk's rows in table order, `SETWALK_PARTS` 10 (a part may start or end inside a group; every row walked with the same keys as before; names past 9 work). Each part records 15.5 to 18.9 MB, the largest 75% of the record. `0c0469870`: the comment gives that size. Whole panelsim on `0c0469870`: 150/150.

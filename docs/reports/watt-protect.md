# watt-protect: one watt protection on every band, always on (16 Dec 2026)

Brief: `docs/briefs/watt-protect.md`. Design: `docs/reports/power-watts.md` §2 and §5 job 3 (branch `power-watts`), the owner's answers Q4-Q6.

## Start
- Branched from `origin/pa-temp-limit` (2a5d1bd6), then merged `origin/meter-users` (c3afc6b3): 82b830bd, no conflicts.

## Done (code: b8c083eb)
1. One setting, 1-50 W, default 21 W, every band: settings row 673 "Watt protection" (the old HF limit's id, so an old store loads with its HF value). Rows 672 (on/off) and 674 (VHF/UHF limit) removed from the settings table, the store (`ui_configuration.[ch]`), the glue and the PA key panel (`uikeys`: 6 rows to 4). Recorded in `development/hidden-settings.md` §2.
2. Always on: the trip runs on every SWR result, no on/off and no frequency needed. 25 results in a row over: PA off and unkey, the SWR trip's latch, never a cut-back (`firmware/txprotect`).
3. Message: "WATT PROTECTION: 24.3 W > 21 W" / "TX OFF: LOWER POWER OR LIMIT" (the V/UHF cap: "TX OFF: V/UHF CAP, LOWER POWER"); short text "TX OFF: WATT PROTECTION".
4. K in the model table: `meters_board_t.limit_x100` (1412 on the PMR-171) and `limit_measured` (0: not measured, until tx-plan rows 5-9). The reading stays meter-users' larger of K x F and the shown watts.
5. Q6: `txpr_board_t.vu_watt_cap_w` = 6 on the PMR-171; `txpr_watt_limit()` gives the setting, at or under the cap from 100 MHz. The link's `tx_state.watt_limit` uses it too.

## Defaults I chose (not in the brief)
- Frequency unknown (0) while keyed: the V/UHF cap applies too (acts sooner, never later).
- A setting out of range while keyed (key-up is refused with it, as before): the protection acts at 1 W.
- No model row: the limit is 1 W (key-up is refused there anyway).
- 672 and 674 are left unused in the store, never reused.

## Tests (host, on b8c083eb; each new check fails with its edit taken out)
- test_txprotect: one figure on 160-6 m (11 bands), always on; V/UHF at or under 6 W for every setting 1-50 and at an unknown frequency; NaN trips; out-of-range while keyed acts at 1 W. Edit out: cap 46 FAIL lines, every band 6, NaN 1.
- test_meters: K from the row (1412, not measured); at scale 50 the limit reads K x F, above the shown watts. Edit out (shown only): 4 FAIL lines.
- test_settings: one row on id 673 beside the SWR trip, 672 and 674 no row's; TX row count 14 to 12. Edit out (674): 3 FAIL lines.
- test_uikeys, test_rtsrule, test_hop: pass. test_rtsrule's fixture now sets the store's default 21 W (a zero setting is refused, as a store never holds).
- Results: txprotect 0 failed, meters 0 failures, settings 6426289 checks 0 failed, uikeys 11045 checks 0 failed, rtsrule 0 failed, hop 77 checks 0 failed.
- Full host suite: not run (the coordinator's change of brief: the merge-check queue runs it).
- `tools/build-uhsdr.sh firmware-pmr171`: NOT run. Started 07:12 UTC, it waited on the shared build lock for about 7 minutes without starting; I stopped it (the coordinator: leave nothing waiting on the lock), so the firmware build of this branch is not known.

## Docs made out of date
- `docs/settings-app.md`: updated (one row). Older reports and briefs (power-limit, keys-ind, tx-plan) describe the old three settings; left as history.
- CHANGELOG and release notes: not changed.

## Radio for the owner
1. tx-plan row 10: watt protection at 10 W, step 25: it must unkey within 25 results, with the message above. Needs the owner there (TX).

## Not known
- The real K: 14.12 is the stock's figure; 15 Dec's reading puts the real ratio near 23 (power-watts.md §2). Rows 5-9 settle it.

## Next
- `git merge origin/master` on d0d9c7f0: already up to date. Draft PR opened.
- Next step: `tools/build-uhsdr.sh firmware-pmr171` on this branch, then the full host suite (merge-check queue).

## Fix round (16 Dec 2026; review by aramder on 1863fbb1, brief fix-watt-61)
1. Trip message (27a1abdb): "TX OFF: LOWER PWR OR RAISE LIMIT" (32 characters, the line's limit) in place of "LOWER POWER OR LIMIT", which read as "lower the limit". Test: `test_txprotect` checks both messages and a new HF widest-message check (raise, not "OR LIMIT", two 32-character lines); 4 checks fail with the old `txprotect.c`.
2. Web app (27a1abdb): the refusal reads "over the watt limit: lower the power or raise the watt limit" (it said turn the limit off); the TX panel shows a limit of 0 as "not known" (0 is the glue's no-model-row value, never off). `web/test/oproto.test.js` updated to the new texts: 22 pass.
3. Help (27a1abdb): "Always on: over this, TX stops. Set Power meter scale first, or it may act higher. VHF/UHF: 6 W at most." The help comes from the radio's settings table only; the web app has no copy. Test: `test_settings` checks it names Power meter scale (and the help-fit check: a longer first wording took 4 lines and failed).
4. The figure: `docs/reports/meter-users.md` (from the 15 Dec reading, about 1 W shown at 23-25 W real, ratio near 23) puts a 21 W limit near 34 W real at the meter's default; at a ratio of 25, 21 / 14.12 x 25 = 37 W (arithmetic). So about 34 to 37 W real until the scale is set; on this unit the highest reading so far is 27 W (80 m, `pa-safety.md`), so it would not act yet.
5. Release notes (857b698f, own commit): a "Not released yet" section in `CHANGELOG.md` saying the protection is always on, no off, needs the scale set. Public text: waits for the owner's OK.
- Not changed (follow-up, as the review asks): `Pmr171Meters_Read` returning 0 on a failed ADC read; tests for frequency 0 keyed and exactly 100 MHz, and the count reset at key-up. Conflicts with #38 and #53: not merged here; the coordinator brings #61 up to date after they merge.
- Tests on 27a1abdb: test_txprotect 0 failed, test_settings 0 failed (6426290 checks), web oproto 22 pass. Firmware build on 27a1abdb (`tools/build-uhsdr.sh firmware-pmr171`, 158 s): compiles, rc=0, 0 errors, 36 warnings; the layout check FAILS: bank 1 has 64496 B free, under its 65536 minimum. This round adds about 22 B of text; whether 1863fbb1 passed is not known (its build never ran). Not fixed here (outside the review).
- Next: the coordinator decides how to free bank 1 space (or whether #38/#53 change it) and runs the build again; the owner's OK for the CHANGELOG line (857b698f).
- Second round (16 Dec 2026, brief watt-61-followups): merged `origin/pa-temp-limit` at 66ffc7f3 (46fcf975, no conflicts); on 46fcf975 the rows check reports 0 failing, test_fmapp ok, test_settings 0 failed (6426290 checks).
- Follow-up tests (d2b4a70d, test only, 0 B of firmware): keyed at frequency 0 trips at the 6 W V/UHF cap; keyed at exactly 100 MHz takes the cap, 99999999 Hz the HF limit; 24 over, unkey, key, 24 over does not trip, the 25th does. Each fails with its mutation: the `freq_hz != 0` guard put back (1 failed), `>` at 100 MHz (1), no count reset at key-up (2). test_txprotect 0 failed on d2b4a70d.
- Not changed: `Pmr171Meters_Read` returning 0 on a failed ADC read (on master; the battery, PA temperature and key reads share it, and `meters.h` documents 0 as the failure value). A fix is a choice for the coordinator: a failed forward or reflected read fed to the trips as NaN (counts as over, so 25 failed reads in a row would unkey), in the uhsdr glue, which needs a firmware build while bank 1 is under its floor.

## Master merged in (17 Dec 2026, brief merge-61)
- Merge 2d05b9f6: `origin/master` (193 commits) into the branch; 6 files conflicted. meters.h, meters.c: master's `limit_x100[2]` (HF, V/UHF; V/UHF 0, not known, reads NaN, counted as over) kept, with #61's `limit_measured` beside it (row: `{ METERS_LIMIT_X100, 0 }, 0`). settings.h: master's power-table rows kept, #61's one `ST_R_WATT` in place of the three. test_settings: TX rows 16 (master's 18, less #61's two). test_meters: both checks kept, #61's K check on `limit_x100[0]`. hidden-settings.md: both entries.
- Tests on 2d05b9f6 (host): txprotect, meters, settings (6433141 checks), uikeys and rx-only (11110), menuwalk, rtsrule, txrefuse, pwrtab, oproto, eepromcal, txcarrier, fmapp, uimodes and rx-only, hop, hopsync, hoprun, acall_glue, uiapps, setstate_glue: 0 failed. web oproto.test.js 22 pass. `test_run.py -k "diag_knob or watt"` 3 passed; the whole file stopped by its 200 s timeout at 21% (0 failed so far) while a merge check ran. Firmware build: not run (the coordinator queues it).
- Next: the coordinator's merge check on 2d05b9f6 (or later); Aram's re-read.

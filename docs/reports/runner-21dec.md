# runner-21dec: one runner for the 21 Dec sitting

Brief `runner-21dec` (coordinator's state folder). Branch `runner-21dec` from `origin/sitting-21dec` (81b4d3d2). No radio, no SWD, no firmware build.

## Merged
- cfd86e6a: `origin/hf-rows-hz` (#197, 75c42f11) into `sitting-21dec`. Conflicts: `tools/swd/txrows.py` (5 sections) and `tools/swd/test_run.py` (3), as the brief said. Kept both: #197's `xit` field, the dial and mode in the key-up poll, the settings bytes in the state read, the ratio at x1 (meter scale); #198's curve fields, `row.txl_n` (TXL3's 20 words), the curve/peak ratio kinds. The peak (stock watts) branch of `ratio_lines` now reads #197's x1 ratios. In the test file `tx_rig`'s curve meter scale is `curve_scale` (the TXL word's stays `scale`, #197's), and `test_tx_row_curve_scale_advice` runs with `scale=100` so its stock-watts case keeps 370.

## Fixes, one commit each (all in `tools/swd/txrows.py` and `tools/swd/test_run.py`)
1. 077446b8, Aram's review of #198 (point 2, with point 3): the curve's fields and the meter scale are optional in `need_fields`, so the dry runs (shared by the HF rows) pass on an image without the marker. A watts row (not HF) refuses only where the image has setting 988 (the curve) but no `pmr171_meter_curve_live`. Test: `test_tx_row_curve_marker_needed_only_for_the_curve_advice` (dry run without the marker: exit 0; 988 without the marker: refused; 988 with it: runs).
2. fda2c16c, #199 point (a): row 19 keys at step 14 (`SWR_TRIP_STEP`; the step is Aram's reading of the tune table, not checked by this job). Before the trip counts, the row checks the peak forward in the stock's watts (meter scale taken out) against 250 mW (`swr_time_fwd_mw`); under it the row fails with "the trip can't count this result, not counted". Test: `test_tx_row_19_counts_the_trip_only_over_the_forward_floor`.
3. 612672a7, #199 point (b): row 10 needs only 673 at 10 W (master's `firmware/settings/settings.c:167-169`: 673 "Watt protection", 1-50 W; 672 and 674 gone). Its flag (bit 2) is master's `METERS_TXL_WATT` (`firmware/meters/meters.h:131`). The row has no step of its own: `--step N` is required, named by the owner, and refused above `hfrows.max_step("40m")` (22, the 21 W stop); the row prints the 40 m table's watts at N. Whether N is one the sitting's ladder measured at 12-18 W is the owner's call; the runner does not read the ladder's records for it. Tests: the row-10 cases of `test_tx_row_guards_refuse_before_any_key_up` (no `--step`; `--step 23`), and the three row-10 tests now at step 20; the 672 case is gone with the setting.
4. 95b1a67b, #199 point (c): on an image with the curve, rows 5-8 advise no scale. The owner's notes add "ratio owner / shown forward"; `ratio_lines` prints each row's ratio and meter scale and "the shown watts within 10 % of the owner's meter at 100 %: yes/no", then "scale: none to save on an image with the curve". Test: `test_tx_row_curve_scale_advice` (its curve case no longer accepts the trim advice).

## Which open PR each belongs to afterwards
- The merge cfd86e6a and fixes 1 and 4: #198 (meter-fit), once #197 is in master.
- Fixes 2 and 3: #197 (hf-rows-hz), the runner's rows.
- The plan: #199 (`sitting-plan-2`, 3380090d).

## The plan (#199, 3380090d)
Runner path, Aram's points, supply voltage with every row, PA row warm or skipped, the curve settled by one outside reading at 10 W or more, the exact `run.py symbol` command. Two images stay: `pmr171_tuner_on` starts at 0 (`pmr171_tuner_glue.c:48`) and a tune's start sets bypass (`:359`), but the path when the tuner is switched off was not traced.

## Tests
On 5018149a (16:01-16:06 UTC 20 Dec, through `tools/capped.sh`, no merge check running): `test_run.py -k "tx_row or
scale"` 89 passed, 302 deselected; `test_hfrows.py` 97 passed. `test_txrows*.py` does not exist.

## fix-runner-1: the failing tests (20 Dec, brief `fix-runner-1`)
Run on c21cab9f's code (14:39-14:45 UTC): `test_run.py -k "tx_row or scale"` 9 failed, 79 passed. Causes:
1. Six row-10 tests: `run.py tx-row 10` printed nothing (the row died before its first line); the cause is item 7.
2. `test_tx_row_10_reads_the_watt_setting_by_id` asserted "Watt limit (setting 672)", the old behaviour 612672a7
   removed: that line is dropped.
3. `test_tx_row_still_keyed_at_the_rows_key_time`: its stand-in row lacked the merge cfd86e6a's `row.txl_n`; it now
   has `txl_n=15`. Its second fault is item 12.
4. `test_tx_row_dry_run_caches_the_fields` and test_hfrows.py's `test_second_dry_run_uses_the_cache`: cause 077446b8
   (optional fields never cached), fixed in item 6. The curve-marker test's third-case failure seen with the trial
   change has the same output as item 11's; whether the cache also played a part then was not checked.

### fix-runner-1, second part (coordinator's decisions)
6. e019ed32 (item 4): `resolve` caches an OPTIONAL field gdb answers "No symbol" for, as null in
   `fields-<sha256>.json` (keyed by the ELF's hash like the found ones); a "not located in memory" answer or a gdb
   disagreement is still never cached. `test_tx_row_curve_marker_needed_only_for_the_curve_advice` gives its two
   setting-988 cases a fresh rows folder each, so the cases are independent; what each case checks is unchanged.
7. 14d2d482 (item 1, cause 612672a7): `run.py` runs under `python3 -I`, which leaves `tools/swd` off `sys.path`, so
   row 10's `import hfrows` raised before the row's first line. It now loads `hfrows.py` by path, as `main()` loads it
   for `hf`. Every row-10 refusal is unchanged (no `--step`, a step over 22, no setting 673, 673 not at 10 W).
   Found by reading: `python3 -I` drops the script's folder; not yet confirmed by a test run.
8. Test run on 14d2d482 (15:12-15:17 UTC): not valid. pytest stopped on `OSError(28, 'No space left on device')`
   (INTERNALERROR) after 4 failed, 54 passed, 1 error; `/home` had 200 MB free (100 %) at 15:17 UTC. test_hfrows.py
   did not run; the waiting run was stopped. Neither file has a valid result on this branch's code.

## fix-runner-2 (20 Dec, brief `fix-runner-2`)
9. 1532194c (the field lookup): checked with gdb on image S (15:38-15:42 UTC): `'pmr171_uikeys_glue.c'::st` is
   `uint8_t` (`info variables ^st$`: the APRS glue's 1-byte st, the JS8 glue's `struct js8_station st`, the uikeys
   glue's `uk_state_t st`); gdb gives `'st.lto_priv.N'` no type ("has unknown type"), so a member path on it never
   resolves as the brief has it. Code differs from the brief: a file-static field that misses gets its file's declared
   type from `info variables` (asked in the same gdb run), then its member path by a cast on each NAME or
   NAME.lto_priv.N; it is found only on the one whose symbol-table size is that type's (544: `st.lto_priv.0`, 0x220,
   not the 0x1410 one); none or two: not found, with the reason; cached by SHA-256 as before. Test (not run yet):
   `test_tx_row_file_static_found_among_its_lto_statics` (right first, last, none, two).
10. The two failing tests (curve marker, still keyed): not traced; no test or dry run ran in this job: a merge check
   held the machine from before 15:34 UTC to at least 15:50 UTC, with another queued, and the budget ran out.

## fix-runner-3 (20 Dec, brief `fix-runner-3`)
Both remaining failures are test faults; no runner code changed, no refusal or assertion weakened. Both are test-only
changes outside fix-runner-1's rule (neither expects behaviour a fix changed): the coordinator to confirm them.
11. 272764f7, `test_tx_row_curve_marker_needed_only_for_the_curve_advice`: the third case asserts "marker" is not in
   stdout, and the runner prints the row file's path, under pytest's folder `test_tx_row_curve_marker_neede0` (the
   test's own name). The step-1 record in the output is the one `tx_rig` writes into that rows folder
   (`confirm=True`), not one from outside it. The check now strips `rig.tmp` from stdout first, so any "marker" the
   runner writes still fails it. Run alone (`-x -q`): failed on that line before, passed after.
12. 5018149a, `test_tx_row_still_keyed_at_the_rows_key_time`: `keyup` calls `txl_state(rd, txl, row.txl_n)` (the
   three-argument call came with 6d4c9b8a, meter-fit-4); the stand-in `state(rd, txl)` took two, so a TypeError at
   txrows.py:1019. The stand-in now takes `n=None`; its assertions are unchanged. Before: failed; after: passed.

## Next
Nothing owed by this branch's tests (Tests above, on 5018149a). The coordinator: confirm items 11-12's test changes.

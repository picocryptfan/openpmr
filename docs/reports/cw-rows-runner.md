# cw-rows-runner: runner rows for the sitting's CW block (18 Dec 2026)

Brief `~/.local/state/openpmr/briefs/cw-rows-runner.md`. Branch `sitting-runner-1`, code commits 5c1ec8b4 and c53fc6a1 (tests' band-list text), on f4c4267f. No radio, no key-up, no PR.

## What changed (`tools/swd/txrows.py`, 5c1ec8b4)
- Rows 30-53 in ROWS. Numbers 1-23 are the tx-plan's (22 is PR #73's), so none of 30-53 clashes; no branch on origin has a row above 23 (checked over every remote branch's `txrows.py`).
- A new read, `ts.cw_offset_mode` (the index into `radio_management.c`'s CW mode table, 0-8 as the menu shows it). A row that names an offset mode refuses on a mismatch, as the pitch already did; every CW row writes the pitch and offset mode it read into its row file.
- A row on the owner's dial (`hz=None, band=...`): any dial in the row's band, refused outside it; the row then holds that dial through the key-up as the fixed rows do. An FM row of a CW-against-FM pair also refuses unless its dial is the one its CW row passed on (the newest passed file of that row).
- Bands added to `TX_BANDS`: 80 m 3.500-3.800 MHz, 12 m 24.890-24.990 MHz, 10 m 28.000-29.700 MHz (the parts all three IARU regions share).
- The SWR gate above step 1 now finds the band from the row's band; rows 52 and 53 (step 1 on 12 m and 80 m) join rows 2-4 as the step-1 rows, so the step-5 rows on those bands have one.
- Owner notes: `--rx-hz HZ` (a second receiver's reading; the file gets it and its offset from the dial) and `--tone none|HZ` (the speaker during the key-down; the file gets it and its offset from the pitch read), beside `--owner-watts` and `--note`. Each row prints the notes it asks for after the unkey.

## The rows
Each: `run.py tx-row N ELF --antenna "40 m, ATU" --owner-watching` (the owner keys; `--key-by coordinator --owner-ok` for the coordinator's key-up). The prompt names what to set; the runner reads it and refuses on a mismatch; it waits for the owner's key-up, reads keyed, waits for the unkey. Then, no radio: `run.py tx-row N <the asks> --row-file FILE`.

| Row | Source | Settings checked | Owner sets first | Owner reports after |
|---|---|---|---|---|
| 30-32 | #130 row 1 (and row 2) | CW, 7.030 MHz, offset 0, step 5, pitch 400 / 750 / 1500 | the same | watts, `--rx-hz`, `--tone` |
| 33-35 | #130 row 1 (and row 2) | the same at step 25 | the same | watts, `--rx-hz`, `--tone` |
| 36, 37 | #130 row 1, FM beside | FM, 7.030 MHz, step 5 / 25 | the same | watts, `--rx-hz` |
| 38-40 | #130 row 3 | CW, 7.030 MHz, step 25, pitch 750, offset 6 / 7 / 8 | the same | watts, `--rx-hz` |
| 41 | #130 row 4 | CW, 7.030 MHz, TUNE's step 5 | CW, then TUNE | watts, `--rx-hz` |
| 42, 43 | #130 row 5 | CW, step 5, offset 0 / 3, a 40 m dial | zero-beat a known carrier | `--rx-hz`, `--note` (the known carrier, the screen) |
| 44, 45 | CW against FM, 40 m | CW, then FM on 44's dial, step 5 | a 40 m dial | watts (45 prints the ratio to 44) |
| 46, 47 | CW against FM, 12 m | the same in 12 m | a 12 m dial | watts |
| 48, 49 | CW against FM, 80 m | the same in 80 m | an 80 m dial | watts |
| 50, 51 | fm-10m | FM, 29.600 MHz, step 1, key-ups 1 and 2 | the same | watts |
| 52, 53 | step 1 before 46-49 | FM, step 1, a 12 m / 80 m dial | the dial | nothing (our SWR) |

Order: a step-1 row on the same band and antenna (2-4 on 40 m, 52 on 12 m, 53 on 80 m), passed within 30 min with the same ELF, before any row above step 1, as before.

## Defaults chosen
- FM rows 36 and 37 at 7.030 MHz: #130's radio rows name "40 m, 7.030 MHz" for the block, and FM "beside them".
- The CW-against-FM dials and #130 row 5's dial are the owner's (no frequency is named in the sitting-prep line or the report), checked by band and, for the FM row, against its CW row.
- One runner row per key-up setting: #130's rows hold several key-ups each, and every runner row keys once.

## Findings for the sitting
- #130 row 2 (the speaker tone) cannot be read on the cw-fix image: `docs/reports/cw-fix.md` on cw-fix, line 50 (row 6), says the speaker amp is off in CW TX there. Rows 30-35 ask `--tone` anyway; expect "none".
- Row 37 (FM step 25 on 40 m): the sitting-prep report (block A) says step 25 FM on 40 m trips at the 21 W default watt limit.
- On 12 m and 80 m, a step-1 row under the meter's floor has no row 23 to confirm (row 23 is 40 m); the way on is `--swr-skip-owner` with the owner watching.
- fm-10m's image (test.11 `fw.1.elf`) has `pmr171_txlast` and `pmr171_expanders` (nm), so the rows can run on it; its `ts.cw_offset_mode` read is not needed for FM rows.

## Tests (commit 5c1ec8b4)
- New in `tools/swd/test_run.py`: one test per new row (24: prompt and set line, the pitch and offset read back, the dial, the asks line, the owner notes written), 11 refusals of a wrong setting (offset, pitch, dial, band, mode, no paired row), the pair's dial and the band's step-1 row, 2 owner-note refusals: 38 pass.
- `pytest tools/swd -q -o tmp_path_retention_policy=none` on 5c1ec8b4: 2 failed, 476 passed. Both failures were `test_tx_row_dial_moved_while_keyed_stops_the_row` cases whose expected message lists the bands "(40 m, 20 m, 2 m)"; the band list grew on purpose, so c53fc6a1 updates only that text (the assertion is unchanged otherwise; the coordinator may want to look). On c53fc6a1 those tests and the step-or-frequency tests: 10 passed. The full suite was not run again on c53fc6a1.
- Dry runs on c53fc6a1, rows 30-53, with the stand-in openocd and `~/Work/pmr171-wt/cw-fix/build/uhsdr/fw-i40h7-pmr171.elf` (built 05:39 local, after cw-fix HEAD 0f2787e7 at 05:02): all 24 exit 0; `ts.cw_offset_mode` found at 0x24016336, 1 byte. Logs and the fields cache in `~/.cache/openpmr-jobs/cw-rows-runner/`.

## Docs made out of date
- `swr_skip`'s docstring still says "row 2, 3 or 4"; the messages name the band's own rows.
- `docs/device-runs.md` (TX rows) and `docs/reports/tx-plan.md` list rows 1-23 only.

## Next
Done. The full `pytest tools/swd` on c53fc6a1 is owed (the merge-check queue or the coordinator); then the rows go in `docs/device-runs.md` and the tx-plan list.

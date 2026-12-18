# sitting-fix-1: review-sitting-1's findings on the sitting runner (18 Dec 2026)

Branch `sitting-fix-1` from `origin/sitting-runner-1` at f4c4267f. Code in 5186aa6e, doc in 59402337. No radio, no key-up, no PR.

## Findings, changes and tests
- M1. `swr_confirm` now first reads `above_swr`: the newest row above step 1 on this band into this antenna, with this ELF and under 30 min old (`base_reason`), that holds an SWR reading (ours when "SWR valid: yes", the owner's when typed, the worse of the two). Over SWR_CONFIRM_MAX (2.0, the limit the gate already uses) it refuses; otherwise it writes "SWR above step 1: ...". It runs before `--swr-skip-owner`, so the owner's word never covers a high reading above step 1. `checks()` fails any row with a valid SWR over 2.0, except a row whose own check is the SWR trip (row 19, `trip` reason 1).
  - Brief vs code: the brief says "newest passed row", but with the new limit in `checks()` a row that reads 2.8 fails, so the gate takes failed rows' readings too (passed or not). Stricter, not looser.
  - A high reading stops higher rows on that band and antenna until it is 30 min old (the gate's age limit): a later step-1 row doesn't clear it, and rows above step 1 can't key past it.
  - Tests: `test_tx_row_swr_a_higher_rows_reading_gates_the_next` (row 6 at 2.80, failed or passed: row 7 refused; at 1.30: row 7 keys), `test_tx_row_swr_over_the_limit_fails_the_row_and_stops_the_next` (row 6 reads 2.80 in the record: exit 3, then row 7 refused), `test_tx_row_swr_a_higher_rows_reading_not_skipped`, `test_tx_row_swr_above_step_1_only_on_this_band_and_antenna` (in-process: another band, antenna, ELF or an aged row doesn't gate; ROWS has no row off 40 m, so the band case moves row 6 to 20 m in the test's own copy).
- L1. The reflected (meter scale, no curve) is also set against the raw forward at x1 (reflected x 100 / scale > raw), in `checks()`'s "SWR valid" and in `confirm_reason`. The old forward comparison stays. Test: `test_tx_row_more_reflected_than_the_raw_forward` (gate refuses a step-1 file with 0.15 W reflected and 0.100 W raw; a record with the same reads "SWR valid: no").
- L2. Setting 876 is retired; the meter scale is 988 (`firmware/settings/settings.c`:175, 50-5000 %). Comments and `scale_lines`'s text say 988; nothing read 876. `docs/device-runs.md` row 8 too. Test: the scale test's expected text now says 988.
- L3. `"factor 115" not in text` is now `"factor 116" not in text` (the unmasked print starts "factor 116012").
- L4. `test_tx_row_swr_gate_floor_on_the_raw_forward`: a step-1 file at 5.00 W x1 with raw 50 mW gives "forward too low ... raw forward 0.050 W".
- L5. 672 has no replacement: the watt protection is always on (`development/hidden-settings.md`:56, `settings.c`:167). `RETIRED_SETTINGS` names it; row 10 now prints "setting 672 is not in this image, not checked: ..." on an image without it, and any other needed id an image lacks refuses the row (before, only the highest id was checked). Test: `test_tx_row_10_reads_the_watt_setting_by_id` gained that line.

## Before the fix
The new and changed tests were run against f4c4267f's `txrows.py` with the new tests: the M1 and L5 tests failed there (seen in the output; the full list of failures was not kept).

## Tests
- Selected tests on 5186aa6e: 17 passed.
- `pytest tools/swd -q`: 448 passed on 5186aa6e (11 min 6 s; log `~/.cache/openpmr-jobs/sitting-fix-1/suite-1.log`).

## Next
- Read the full suite's result and record it here.

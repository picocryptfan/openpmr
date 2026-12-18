# sitting-fix-2: review-sitting-2's findings on the sitting runner (18 Dec 2026)

Branch sitting-fix-2 from sitting-runner-1 at 77f61a81. Code and tests: 34212116 (tools/swd/txrows.py, tools/swd/test_run.py).

## Status: tests NOT run on 34212116
The tx-row tests were not run on this commit: the job ran out of its call budget. One early run went on the source
change with the old tests (its result was not read); it was stopped. Nothing here is checked by a test run yet.

## Findings, changes, tests
- M1: on the owner's dial, guards now refuses unless the SWR gate's row file (the one swr_confirm or swr_skip used)
  records a dial within SWR_DIAL_SHARE = 0.5 % of the dial read (17.5 kHz on 80 m, 35 kHz on 40 m, 125 kHz on
  12 m). Why 0.5 %: an antenna's SWR moves with the distance from its match in proportion to the frequency, so one
  share holds on every band; a new step-1 key-up costs 3 s at step 1, so the window is kept tight. A gate file with
  no dial refuses. Fixed-frequency rows are unchanged. Test: test_tx_row_owner_dial_gate_counts_only_near_its_dial.
  The fixtures tx_rig and cw_rig now write the dial line in their step-1 files, as do_row does.
- M2: rows 54-55 refuse unless nm finds drive_caps, the table #50 adds (firmware/eepromcal/eepromcal.c on
  origin/cap-80m; not on 77f61a81). Not known: whether the built image keeps this static const table as a
  symbol (no cap-80m ELF was on disk to check). If it doesn't, rows 54-55 refuse on the right image too: safe, but
  blocked. Test: test_tx_row_80m_cap_rows_need_the_cap_image.
- M3: rows 58-61 refuse with RELAY_BLOCK: they need the image built with -DPMR171_TUNER_RELAYS, after tuner-plan
  row 2 (the relay test) passed, and no read tells that image apart: its relay code (grp, latch) is static, and no
  build file defines the flag. Test: test_tx_row_tuner_rows_refuse_without_the_relay_image.
- L1: off_row moved to module level; refuse_watch reads the step and dial in every poll and follows a key-up to
  its unkey with a hold+60 s cap. Test: test_tx_row_pa_temp_refusal_key_up_followed_to_its_unkey.
- L2: row 57 refuses before the watch unless the PA temperature at the last key-up's unkey (pmr171_txlast word
  13, low half) is known and at or over setting 878 read back. That reading is the last key-up's, of unknown age;
  the PA cools after it, so the owner's note of the screen still settles it. No live PA temperature is read: that
  needs meters_t's layout. Test: test_tx_row_pa_temp_refusal_needs_the_pa_at_the_limit.
- L3: row 57's end asks the owner to set the limit back. Test: test_tx_row_pa_temp_refusal_asks_for_the_limit_back.
- L4: off 40 m, a step-1 row under the floor no longer points to row 23: the refusal says no row confirms at a
  higher step there. Test: test_tx_row_under_the_floor_off_40m_names_no_row_23.
- L5: same_as takes the newest row that counts by base_reason (antenna, passed, age, ELF). Test:
  test_tx_row_same_as_needs_a_row_that_counts.
- L6: rows 58, 60, 61 need_in {569: (2, 25)}, as the review gives it (the 2 is the review's, not checked here).
  Test: test_tx_row_long_tune_hold_bounds_setting_569.

## Next
Run, in the worktree, with no merge check running: TMPDIR=$HOME/.cache/tmp python3 -m pytest tools/swd -q
-o tmp_path_retention_policy=none. Fix what fails (the new tests have never run; existing row 57 tests now need
pa_rig's temp=48 default, which the commit adds). Then record the counts here.

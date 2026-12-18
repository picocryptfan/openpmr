# sitting-fix-2: review-sitting-2's findings on the sitting runner (18 Dec 2026)

Branch sitting-fix-2 from sitting-runner-1 at 77f61a81. Code and tests: 34212116 (tools/swd/txrows.py, tools/swd/test_run.py).

## Status: the 13 tx-row failures fixed on 0433f54c; the full tools/swd suite not run yet
fix-sitting-4 ran `pytest tools/swd/test_run.py -k "tx_row or setting_text_units"` on the tree committed as
0433f54c (run before the commit, no change after): 168 passed, 301 deselected (365 s). fix-sitting-3's run on
64f35d17 had 13 failed. Changes (0433f54c):
- Rows 54-55 (the test was wrong): r2_rig sets the stand-in gdb's drive_caps answer to "optimized out" for
  them; test_tx_row_80m_cap_rows_need_the_cap_image keeps the refusal on an image without drive_caps.
- Row 55 then printed 21 lines (the runner's limit is 20, docs/device-runs.md): M2's "drive_caps: in this
  image" line now goes to the row file only (txrows.py), and its test reads it there.
- Rows 58-61 (the coordinator: M3's block stays): unblocked(rig) runs them on a copy of run.py and txrows.py
  with blocked=RELAY_BLOCK replaced by None (3 places, asserted). The per-row refusal test already existed:
  test_tx_row_tuner_rows_refuse_without_the_relay_image[58-61], naming the relay image and tuner-plan row 2.
  Behind the block they also needed setting 569 (review-sitting-2 L6): r2_rig adds a stand-in entry (value
  10), and the set-first line for 58, 60 and 61 now starts "Setting 569 2 s to 25 s; " (seconds: the coordinator added 569 to the units table at the merge).
- Dial gate (the test was wrong; the code refuses): the second run reused the rig after the first refused
  run, and refused on "the radio reads keyed before the row" before the dial check. The test now resets
  the rig (cw_rig again), then asserts exit 2, "row-53-... has no dial" and no "keys now"; it passes.
- Open, not changed: setting_text prints setting 569 in W (SETTING_UNITS has no 569 entry, default W);
  whether 569 is in watts is not known: its definition in the firmware settles it.

## Findings, changes, tests
- M1: on the owner's dial, guards now refuses unless the SWR gate's row file (the one swr_confirm or swr_skip used)
  records a dial within SWR_DIAL_SHARE = 0.5 % of the dial read (17.5 kHz on 80 m, 35 kHz on 40 m, 125 kHz on
  12 m). Why 0.5 %: an antenna's SWR moves with the distance from its match in proportion to the frequency, so one
  share holds on every band; a new step-1 key-up costs 3 s at step 1, so the window is kept tight. A gate file with
  no dial refuses. Fixed-frequency rows are unchanged. Test: test_tx_row_owner_dial_gate_counts_only_near_its_dial.
  The fixtures tx_rig and cw_rig now write the dial line in their step-1 files, as do_row does.
- M2: rows 54-55 refuse unless the image's debug info names drive_caps, the table #50 adds
  (firmware/eepromcal/eepromcal.c on cap-80m). First by nm (34212116); fix-sitting-3 (64f35d17) found that wrong:
  LTO folds the table, so nm has no drive_caps in cap-80m's ELF and the rows would refuse on the right image. Now
  txrows.has_symbol runs gdb's `info address drive_caps`: "is optimized out" on cap-80m's ELF, "No symbol" on
  cw-fix's; any other answer refuses. Tests: test_tx_row_80m_cap_rows_need_the_cap_image,
  test_tx_row_80m_cap_rows_read_the_cap_from_debug_info (stand-in gdb), test_tx_row_80m_cap_check_on_real_images
  (both ELFs under ~/Work/pmr171-wt; skipped where missing; the cw-fix case goes wrong if that ELF is rebuilt
  with #50).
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
With no merge check running (`pgrep -f tools/merge-check.sh`), in the worktree on 0433f54c:
TMPDIR=$HOME/.cache/tmp python3 -m pytest tools/swd -q -o tmp_path_retention_policy=none (owed: fix-sitting-4's
call budget ran out), record the counts here, then the coordinator opens the PR. Logs: ~/.cache/tmp/fix-sitting-4/.

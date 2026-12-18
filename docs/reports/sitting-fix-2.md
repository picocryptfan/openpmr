# sitting-fix-2: review-sitting-2's findings on the sitting runner (18 Dec 2026)

Branch sitting-fix-2 from sitting-runner-1 at 77f61a81. Code and tests: 34212116 (tools/swd/txrows.py, tools/swd/test_run.py).

## Status: 13 tx-row tests fail on 64f35d17; full suite not run
fix-sitting-3 ran `pytest tools/swd/test_run.py -k "tx_row or setting_text_units"` on 64f35d17 (M2's gdb
check): 155 passed, 13 failed, 301 deselected (362 s, beside a merge check). The full tools/swd suite was not
run: the job's call budget ran out. Failures:
- rows2_prompt_check_and_record[54, 55] and rows2_refuses_a_wrong_setting[54, 55]: the test is wrong. r2_rig's
  image has no drive_caps, so M2 refuses first, as meant. Fix: r2_rig sets STANDIN_GDB_INFO to
  'Symbol "drive_caps" is optimized out.' for rows 54-55.
- rows2_prompt_check_and_record[58-61] and rows2_refuses_a_wrong_setting[58 x2, 59, 60]: M3's RELAY_BLOCK
  refuses these rows on every image, as meant, so tests that run them through can't pass. Not settled whether
  they become refusal tests or the runner gets a marker check (the coordinator's call).
- owner_dial_gate_counts_only_near_its_dial: its second step (a step-1 file with no dial line) did not refuse;
  the gate passed with SWR 1.10 from row 53. Not known yet whether the test or guards is wrong: step1_file's
  default content and which file the gate picks need reading.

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
In the worktree: fix the three failure groups above (54-55 in r2_rig; 58-61 after the coordinator decides; read
step1_file and guards for the dial gate), commit, then with no merge check running (`pgrep -f
tools/merge-check.sh`): TMPDIR=$HOME/.cache/tmp python3 -m pytest tools/swd -q -o tmp_path_retention_policy=none,
and record the counts here. Log of fix-sitting-3's run: ~/.cache/tmp/fix-sitting-3/k1.log.

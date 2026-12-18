# sitting-fix-3: review-sitting-3's findings (fix-sitting-5, 18 Dec 2026)

Branch `sitting-fix-3` from `origin/sitting-runner-1` at f5807f8f. No radio, no key-up, no PR.

## Done
- 4d42434f (txrows.py, test_run.py): the fixes and their tests.
  - M-a: row 62, step 1, FM on the owner's 40 m dial (as rows 52-53), in CONFIRM_ROWS. The dial-window refusal names the step-1 row that can key on this dial ("key up at step 1 on this dial first (row 62)"), or says none can.
  - L-a: row 63, step 1, FM at 7.030 MHz, in CONFIRM_ROWS. The 0.5 percent dial window moved after the dial check and applies to every gated row, fixed-frequency rows too, so rows 11-15 and 30-41 (all at 7.030 MHz) need row 63's reading, not only 37-40. Rows at 7.165 MHz pass against rows 2-4 as before. The swr_skip gate file is held to the same window.
  - L-c: off_row takes a set of causes already failed (dial, keyed frequency, step); refuse_watch's keyed loop passes one, so each cause fails once. keyup's loop is unchanged.
  - L-d: has_symbol caches gdb's yes or no by the ELF's SHA-256 (first 16 hex) in rows_dir (`sym-<hash>-<sym>.json`); a refusal is never cached.
  - L-b: no live temp_c read exists in txrows.py or run.py, so row 57 is left as the report says.
- 9df4b876 (test_run.py): fixtures. tx_rig's step-1 file is row 2 at 7165000 Hz (the only dial it keys on), or row 63 at 7030000 Hz for a 7.030 MHz rig. step1_file writes "dial 7165000 Hz" for rows 2-4 and 23 unless told otherwise. CW_ROWS gives rows 30-41 row 63's file and rows 42-45 row 62's; rows 62 and 63 joined the CW block's prompt test. Four expected texts changed from "(row 2, 3 or 4)" to "(row 2, 3, 4, 62 or 63)" (confirm_names lists the new rows).

## Tests that fail without the fix (txrows.py at f5807f8f, the new tests): 5 failed
- test_tx_row_40m_gate_needs_a_step1_row_near_the_dial[44-62-2-5] (M-a), [37-63-5-25] and [31-63-2-5] (L-a): the block, then the step-1 row's run clearing it.
- test_tx_row_pa_temp_watch_fails_once_per_cause (L-c): the keyed-frequency fail line occurs once in the row file.
- test_tx_row_80m_cap_rows_read_the_cap_from_debug_info (L-d): a second row on the same ELF runs no gdb. It now deletes the cache before its "gdb gave no answer" step; that assertion is kept.

## Test counts
- On 9df4b876, `pytest tools/swd/test_run.py -k tx_row`: 173 passed, 302 deselected in 381.34s (0:06:21). 
- An earlier run on 4d42434f had 10 failures: 9 from fixtures with no dial line or the old row list (fixed in 9df4b876), and test_tx_row_ratios_need_the_raw_forward with an IndexError whose cause is not known; it passed on its rerun.
- The full `pytest tools/swd` is the coordinator's, after the merge (brief).

## Defaults chosen
- Row numbers 62 and 63, both FM. The window on fixed rows is wider than the brief's "rows 37-40": rows 11-15, 30-36 and 41 have the same flaw, and a fix for 37-40 alone would need a special case.

## Docs made out of date
- Any sitting or testing list naming rows 2-4 as the only 40 m step-1 rows: rows 62 (owner's dial) and 63 (7.030 MHz) now come before rows 42-45 and 11-15, 30-41. Which docs say so was not checked.

## Budget
- 31 calls against the brief's 30: the last went to landing this report after a formatting error in call 30.

## Next
- Coordinator: merge into sitting-runner-1, run the full tools/swd suite, add rows 62 and 63 to the sitting's order.

# fix-6-2: store-review-1-0's findings on #6

Brief: fix-6-2 (17 Dec 2026). Base 33aab1b4. Findings from `docs/reports/store-review-1-0.md` (PR #114).

## Commits
- ddb8dfd0: test_chs2 cases for findings 1-6 (`./build/test_chs2 fix62` runs them alone), with stubs for the two new calls. On this commit: 17974 checks, 6 failed (lines 783, 785, 786, 803, 806, 831: findings 1, 2 and 4).
- edcc0cb4: the fix in `chanstore/chs2.c`, `chs2.h` and `pmr171_chan_glue.c`. Same run: 0 failed.
- 56bfdfe5: test_chan_glue `case_reset_damaged`. Built against the glue of 33aab1b4 it fails (11/12); on 56bfdfe5 12/12.

## Findings
1. Fixed. `header_kind` gives `H_NOHDR` when word 0 is unreadable, non-blank without our magic, or fails its CRC, and the sector holds an entry past word 0 whose CRC checks (CHS2 or CHS1 sizes). The header goes last and the log after it, so a cut copy never holds one. `H_NOHDR` sets `damaged` whatever the other sector holds: its generation can't be read, so it is never taken as the older copy. Tests: the CHS1 + gen 1 case and the two-copy case from the report, each checking `damaged`, no migration, nothing erased by `chs2_service`.
   Default chosen: a blank word 0 stays `H_NONE` (the test model's erase cut). A real erase cut that leaves word 0 unreadable over intact entries further on would show "STORE DAMAGED"; not modelled, not known how often. Reset store then keeps the good copy (4).
2. Fixed, as the brief set it: a note, TX stays on. `scan_log` counts a run of bad words with a good entry after it (`chs2_lost`); the glue shows "SAVE LOST: OLDER VALUE USED" once at boot unless a read-only note wins. A power cut's torn last save is not counted: the next save first writes a one-word `T_GAP` entry (type 7) naming the bad words before it; a program that fails in use is marked the same way. Older builds skip a `T_GAP` word as a bad entry. Tests: the report's sequence (id 1000 older value, id 1002 new, `chs2_lost == 1`), and a cut with the torn word read and unreadable, then two saves and boots, `chs2_lost == 0`.
   The note does not name the setting: an unreadable entry's ids can't be read. Whether a readable entry's id should be named is the owner's call.
3. Answered with a test, no code change: each entry of 6 pairs lands whole, so a cut save of 12 settings leaves the first 6 new and the rest old (`t_batch_cut`). Whether any two settings must change together: not checked.
4. Fixed: `chs2_reset_sectors` names the damaged sectors; Reset store erases only those when the other holds a good copy (ours or CHS1, so test.11's channels stay), otherwise both as before. A closed store that isn't damaged (three faults) erases both as before. The report's reason holds: after 1 the store stops instead of rolling back, and keeping the good copy loses less than erasing both. The confirm screen's words: not checked (no string found next to `Pmr171Chan_ResetStore`'s caller in `pmr171_uiapps_glue.c`).
5. Answered with a test, no change: `t_wear` builds t_full's store and makes 10,000 one-entry saves: 156 erases (one per 64 saves), checked at 333 at most. The 10,000-cycle figure in `flash-design.md` stays a guess.
6. Fixed: `CHECK(outside == 0)` at the end of `main`, and in the `damaged` and `fix62` runs.
7. Aram's follow-ups: not in this job. A failed append now marks its words (2), but a torn word that reads all ones is still taken as free space.

## Tests on 56bfdfe5
test_chs2 `fix62` 17974 checks 0 failed, `damaged` 1090 checks 0 failed; test_chan_glue 12/12; test_flash_store 49/49; test_chanstore 0 failed; test_fault 8/8; test_save_result.sh ok. Full test_chs2: see Next.

## Docs made out of date
`docs/flash-design.md` doesn't describe `T_GAP` or the `H_NOHDR` rule.

## Next
Done: findings 1-6, the PR comment on #6 (issuecomment-7804275817). Left, owed because merge checks held the machine from before 11:17 UTC to this hand-back: on 56bfdfe5 or later, `cd firmware && make build/test_chs2 && timeout 900 ./build/test_chs2` (when `pgrep -f 'tools/merge-chec[k].sh'` prints nothing), then `tools/build-uhsdr.sh firmware-pmr171` started detached. Not known yet: whether the cut sweeps (`t_migrate_cuts`, `t_copy_cuts`) still give 0 bad with the `H_NOHDR` rule.

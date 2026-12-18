# tx-rows: one runner call per TX radio row (16 Dec 2026)

Brief `docs/briefs/tx-rows.md`. Branch `tx-rows`. No radio run, no key-up, no write in this job.

## Done
- `8b57696d`: `run.py tx-row N ELF` (`tools/swd/txrows.py`, a 7-line hook in `run.py`'s `main`), one call per row of `tx-plan.md` § 2. It never keys and never writes: every session it sends is checked against `run.py`'s read forms. Rows 1-19 served; 20 and 21 refused (the stock firmware runs: our ELF's symbols don't apply, and the stock's power setting address is not known until job G).
- Guards, all before any key-up is asked for, each refusing with exit 2: the phone guard (`--phone SERIAL --app PACKAGE`: focus and no call, by `adb`, at the start and again just before the key-up); the probe guards; the power step read back from `ts.power_level` equal to the row's step; `ts.txrx_mode` 0 and `pmr171_txlast` not keyed; the dial (`df.tune_new`) equal to the row's frequency and inside the bands the rows use; the mode; the CW pitch for rows 14-15; the coordinator's key-up only at step 1 with `--owner-ok`; row 2 only at `--swd-khz 1000`; an image without `pmr171_txlast` refused.
- Per row: `diag` before, keyed and after (with the expander lines and each record's full text) into `build/tx-rows/row-NN-<stamp>.txt`; the key-up and unkey seen from `pmr171_txlast` (its count and keyed flag), polled with the expander shadow; the checks (row 5's exp 2 after the unkey, 10's watt limit flag, 11 and 13's exp 0 bit 3 keyed, 18's TX timer trip and no key-up again for 10 s, 19's SWR trip).
- The owner's meter after the row, no radio: `--owner-watts W --row-file FILE` adds the ratio; row 9 checks 10 %; row 8 works out the four ratios of rows 5-8 and the plan's scale; row 16 compares with row 12.
- Stand-in openocd: `mdb ADDR N` now prints N bytes (it printed one), and `persist` words change across sessions (a key-up seen over several polls).
- Tests: 22 new in `tools/swd/test_run.py` (the full flow; 13 guard refusals, each checked to send no poll; the phone guard both ways; the coordinator's step and no key-up; watt limit, timer and re-key; exp 0 bit 3; the owner's watts and ratios; row 1; the gdb cache). All passed on the first run after one test fix: the test's own poll check matched the state read (its shape was the same with no fields); it now looks for the poll's exact list.
- Docs: `docs/device-runs.md` § TX rows, each row with what it settles.

## Defaults I chose
- Field addresses from the ELF's debug info by `gdb` (no fork change): about 1 min 42 s on `fw-i40h7-pmr171-rx.elf` on this PC (measured 16 Dec 2026), so they are cached per ELF hash; `--dry-run` fills the cache before the owner is there.
- Bands: 7.000-7.200, 14.000-14.350, 144-146 MHz, the parts of 40 m, 20 m and 2 m allocated in all three IARU regions; the rows only use these. The dial must also equal the row's frequency exactly.
- Waits: key-up `--wait` 120 s (cap 600); unkey the row's hold plus 60 s; polls every 0.5 s.
- Row 18's trip window 38-42 s; row 3's key-up by CAT and 4's by the mic as the plan says; row 4 at 7.165 MHz (the plan's default, the row names none).
- The scale in row 8 is the plan's formula (mean of owner / peak forward, x 100, to 10), printed only: whether `peak forward` is already scaled is not known here, and job A decides which readers take the scale before anything is saved.

## Not known, and what would settle it
- `df.tune_new` taken as Hz: `pmr171_cat_glue.c:240-250` writes the CAT's frequency into it, but its unit was not checked on the radio. Row 2's state read settles it.
- The link's `sub[]` and CDC send state (row 2) and the tuner latch and PTT source bits (rows 3-4) have no global symbol I found; `--extra SYM` reads any once job E names them.

## Checks
- `tools/capped.sh python3 -I -m pytest -q -o tmp_path_retention_policy=failed tools/swd` on `8b57696d`: 367 passed (22 new), 9 min 48 s.
- `git merge origin/master` (`9bffa30e`): 8 commits, no conflicts, nothing under `tools/swd` changed by it (`git diff 9bffa30e~1 9bffa30e -- tools/swd` empty); the suite was not run again on the merge.

## Needs the owner at the radio
1. Per image, before the session: `run.py tx-row 1 ELF --dry-run` (fills the field cache, about 2 min).
2. Row 1 (no key-up), then row 2 with `--swd-khz 1000`: its state read shows whether the dial word reads in Hz.
3. Each key-up row: the coordinator runs `run.py tx-row N ELF`, the owner keys when it prints `the owner keys now`; then `--owner-watts` for rows 5-9, 12-17.

## Next
- The coordinator's review and merge of the draft PR. Then job E's symbols for row 2's link reads (`--extra`).

## Fix round (16 Dec 2026, the co-maintainer's review of #34)

Merge: `origin/master` merged at ae5e480e (116 commits new to the branch, the merge included), no conflicts. Fix 316aca4a, docs f6962faa.
1. Warnings late: `Row.add(..., show=True)` prints at once; the end prints only the row file's path. An SWD read that fails while keyed prints "the SWD read failed while keyed: unkey now". Tests: `test_tx_row_shown_lines_print_at_once`, `test_tx_row_keyed_off_the_row_says_unkey_now`.
2. Key-up line: names the frequency, mode, step, longest key time (the row's hold), the antenna and the row's own setting ("set first: ..."); `set:` prints before the key-up. `--antenna TEXT` is new, with no default: a key-up row refuses without it. Tests: the owner and coordinator line tests, `test_tx_row_key_up_needs_the_antenna`.
3. Exit codes: a failed check exits 3 (run.py's code for a failed check), with a "result:" line; the keyed `diag` read failing, the step at the peak not the row's, the watt limit not acting, no timer trip, a re-key, exp 0 bit 3 or exp 2 not as the row needs all count. Still keyed past the cap: exit 3 (was 4). Test: `test_tx_row_failed_checks_exit_3`, the timer test's re-key case.
4. Frequency and split: keyed, the TX frequency in `pmr171_txlast` (from `RadioManagement_GetTXDialFrequency`, split-aware) must be the row's, and the step read in each poll must be the row's, or "unkey now" prints at once and the row fails. Split (`ts.vfo_mem_mode` bit 0x80, `VFO_MEM_MODE_SPLIT`) is read before the key-up and refuses when on or not read. Tests: `test_tx_row_keyed_off_the_row_says_unkey_now`, two guard cases.
5. TUNE: row 16 reads `ts.tune_power_level`, unless it is 25 (`PA_LEVEL_TUNE_KEEP_CURRENT` on the PMR-171), then `ts.power_level`. Tests: `test_tx_row_tune_reads_the_tune_power_level`, a guard case.
- The stand-in openocd's per-session lists (`persist`) now serve byte reads too. A fields cache made before this round is made again (one gdb run per image).
- Against the old `txrows.py`, the five new tests fail: the print test on the missing print, the others on exit codes and on the missing `--antenna` option.
- Not done, the review's follow-ups: an antenna and SWR confirmation before the higher steps, row 8's scale when one is saved, `--probe-type` from #45 passed to the nested rows, `txrows.py` in CODEOWNERS.
- Not known: whether the step at the peak reads the row's step on row 10 when the watt limit acts (it is checked; a failure there is a finding for the device run).
- Tests on 316aca4a: tx-row tests 30 passed; full host suite not run yet: started detached (pid 2032581, log `build/fix-tx-rows-tests.log`), still waiting on the build lock at 2026-12-16 07:02 UTC, held by another job.
- Next: when pid 2032581 ends, read the log's last line; a pass or a failure goes on this line, then the coordinator's merge check.

## Update for #30 (meter-users), 16 Dec 2026
- Merged `origin/meter-users` at c3afc6b3 (#30's head, approved, not merged yet): 11 commits, no conflicts, merge 319d0f73. #34 now holds #30 and merges after it.
- With #30, 23 of the 30 tx-row tests failed: #30 makes `pmr171_txlast` 15 words with magic TXL2, and the tx-row fixture still wrote a 14-word TXL1 record, which `txrows.py`'s `txl_state` (through `run.TXL_MAGIC`, now TXL2) refused. `run.py diag` at c3afc6b3 already reads TXL2 and still accepts TXL1.
- Fix af504509: the fixture writes TXL2 with a 15th word (raw counts 0), and the SWD-read-fails test uses TXL2. No change to `txrows.py`.
- Tests on af504509: the 30 `test_tx_row_*` tests and `test_diag_txlast` in `tools/swd/test_run.py`, 31 passed. Full host suite not run (the merge-check queue does).
- #30 merged to master as 95c774a2; merged `origin/master` into #34 (update-34, 17 Dec 2026), merge c3719f7c. One conflict, `tools/swd/test_run.py`: both sides only added tests at the same place (master the `--probe-type` J-Link tests); the resolution keeps both, no line of either side dropped. `pmr171_txlast` did not change between c3afc6b3 and master, so no further fix for #30.
- Tests on c3719f7c: the 30 `test_tx_row_*`, `test_diag_txlast` and the 8 `test_probe_type_*` tests in `tools/swd/test_run.py`, 39 passed. Full host suite not run (the merge-check queue does).
- Next: the coordinator's merge check on #34, then the merge.

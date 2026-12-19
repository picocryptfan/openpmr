# txrows-followup: PR #34's review follow-ups (16 Dec 2026)

Branch `txrows-followup`, stacked on `tx-rows` (PR #34, which holds #30) and `feat-swd-jlink` (PR #45, merged in at 6561aaf7 for `--probe-type`: one conflict, `tools/swd/test_run.py`, where both add tests at the end; both blocks kept). It holds #34, #30 and #45 until they merge. Nothing under `uhsdr/` changed, so no firmware build.

## The four follow-ups (aramder's first review of #34), code in d02ced60, docs in 05af31ea
1. Antenna and SWR before the higher steps. A key-up row above step 1 now refuses, before any SWD session, until the newest step-1 key-up (row 2, 3 or 4) into the same `--antenna` text on the same band has a valid SWR (flag 8 clear, not 0), no failed check, and SWR at most 2.0. The row prints that reading before the key-up line. Each key-up row's file now holds `antenna: TEXT` and `SWR valid: yes|no`. Test: `test_tx_row_higher_step_needs_swr_at_step_1` (fails on the old txrows.py).
2. Row 8's scale with one already saved. The key-up record's peak forward is the meter's, times the meter scale saved then (word 10's high half, `meter scale %`). The ratio was owner / that, so with a scale saved the "scale" printed was relative to the old one: the fixture's own record had 2300 % saved and the row printed 2300, where the right figure is 52900. Each row file now holds `meter scale %: N`; `--owner-watts` adds `ratio owner / forward at x1 (meter scale N %)`; rows 5-8's ratios and the scale use that, and a scale outside setting 876's 50-5000 % says "not saved". Test: `test_tx_row_ratios_at_x1_with_a_saved_scale` (scales 200 and 2300; fails on the old code).
3. `--probe-type` / `--probe-serial` to the nested rows. tx-row takes both, sets the probe for its own sessions and passes them to every nested `run.py` row. `run.set_probe` (from #45) replaced `OPENOCD_CFG[0:2]` on every call, so a second call (each nested row calls it) left the J-Link's `transport select swd` doubled, or, with the ST-Link default, stlink.cfg in front of it. It now replaces the words the last call put there (`PROBE_N`). Test: `test_tx_row_probe_type_reaches_the_nested_rows` (every openocd argv starts with the J-Link's words once; fails on the old code). This `set_probe` change touches #45's lines: whichever of #45 and this merges second keeps it.
4. CODEOWNERS: `txrows.py` beside `run.py` is the maintainers' call (brief): proposed in the pull request, not made.

## Test changes (fixture, no assertion weakened)
- `tx_rig` gained `scale` (default 2300, as before) and `confirm` (default on: writes a step-1 row file with SWR 1.10 into "dummy load", which rows above step 1 now need).
- `test_tx_row_owner_watts_and_ratios` now runs at `scale=100`: its expected 2300 is right only with no scale saved (item 2). Its row-file count went from 5 to 6 (tx_rig's step-1 file).

## Defaults chosen
- SWR limit 2.0 before steps above 1 (`SWR_CONFIRM_MAX`); confirming rows 2, 3, 4 (`CONFIRM_ROWS`); no age limit on that reading (it is printed with its file name, so the person sees its time). The owner may want other figures.

## Tests on d02ced60
`tools/swd/test_run.py -k "tx_row or txlast or probe"`: 45 passed (the tx-row tests, `test_diag_txlast`, #45's probe tests, the 4 new ones). Full host suite left to the merge-check queue.

## Second review (aramder), code in 6fadc4aa
1. "still keyed ... unkey now" now prints once, KEY_GRACE_S (2 s, a default chosen here: the release and one poll) after the row's key time: its hold, or the end of its trip window where it has one (row 18: 42 s, the TX timer's latest trip, so 44 s). The row then waits for the unkey as before, up to hold + 60 s. Test: `test_tx_row_still_keyed_at_the_rows_key_time` (fails on 6664d673).
2. XIT: a key-up row refuses while R/X has XIT picked (`'pmr171_uikeys_glue.c'::st.rx.sel` = 2, a new field) or the field can't be read, as for split. RIT is no guard: uikeys.h says RIT moves receive only (`ts.rit_value`). Tests: two rows in `test_tx_row_guards_refuse_before_any_key_up` (fail on 6664d673); `test_tx_row_rit_is_no_guard`. The gdb expression for a file's static is checked only against the stand-in gdb: no built ELF was at hand.
3. Row 10 reads setting 673 (and 672 where the image has it) by id: gdb prints `ConfigEntryInfo` (the RAM value the store loads) and `st_table` (its label and range), cached by the ELF's hash; the row shows and checks each value before the key-up, named as the image names it ("HF watt limit" before #61, "Watt protection" after), and refuses when it isn't 10 W (and on). Tests: `test_tx_row_10_reads_the_watt_setting_by_id`, three guard rows (fail on 6664d673). Not checked on a real ELF either.
- Fixture: tx_rig gained `xit`, `tables` and `watt` (default 1 and 10 W, so row 10's earlier tests pass its new guard); the stand-in gdb answers `print NAME` from STANDIN_GDB_PRINT. No assertion weakened.
- Out of date: `docs/device-runs.md` row 10 still says "watt limit on, HF 10 W" (not changed here).
- Tests on 6fadc4aa: tools/swd/test_run.py -k "tx_row or txlast or probe": 53 passed, 290 deselected in 146.87s (0:02:26)

## Next
Draft pull request open; the coordinator's merge check runs the full suite.

## ELF check (16 Dec 2026, against real ELFs, no target, host `gdb` 'auto' arch read both ARM ELFs fine)
Ran the runner's own `txrows.resolve` and `txrows.settings_by_id` (not a stand-in) on each ELF, then the same expressions by hand. No lookup needed a live target: addresses, types and tables are all in the file. No fix needed; no code change.
- Before #61, `tx-meter-b3c983f6.elf`: XIT field `print/x &('pmr171_uikeys_glue.c'::st.rx.sel)` answers `0x2400bccc`, `sizeof` 1 (the runner got (604028108, 1)). `ptype st.rx` is `{uint8_t sel; int16_t rit; int16_t xit;}` and `uikeys.h` has `UK_RX_XIT = 2`, so the byte read and the compare to 2 are right.
- Before #61, setting 673: `ConfigEntryInfo` row `id = 673, val_ptr = 0x24000324 <pmr171_watt_w>`; `st_table` row `key = 673 ... lo = 1, hi = 50 ... label "HF watt limit"`. The runner got (0x24000324, "HF watt limit", 1, 50). `pmr171_watt_w` is `uint8_t[2]` and the descriptor points at its first byte; the runner reads one byte there, which is what the store loads for 673.
- Before #61, setting 672: `id = 672, val_ptr = 0x24000326 <pmr171_watt_on>` (uint8_t), `st_table` `label "Watt limit"`, `lo = 0, hi = 1`. The runner got (0x24000326, "Watt limit", 0, 1), shown on/off, as the row needs it.
- After #61, `integration-1/.../fw-i40h7-pmr171.elf`: XIT answers `0x240240b0`, size 1, same struct type (`sel` first, `uint8_t`).
- After #61, setting 673: `id = 673, val_ptr = 0x240006d4 <pmr171_watt_w>` (now a single `uint8_t`), `st_table` `label "Watt protection"`, `lo = 1, hi = 50`. The runner got (0x240006d4, "Watt protection", 1, 50).
- After #61, setting 672 is in neither table (`pmr171_watt_on` has no symbol), so the runner leaves it out and the row checks 673 only, as the code intends.
- Not known: that the live values read through these addresses are right on a running radio (no probe used); and the host gdb's time on each ELF (both finished inside the 280 s cap, not timed).

## Gates (review of #141, section 3; 18 Dec 2026), code in d098eee2
- Merge: origin/master (199 commits) in 3d3b976c; one conflict, `tools/swd/test_run.py` at its end (master's side empty there), kept ours.
- `--swr-skip-owner`: refused without `--owner-watching` (argparse, and again in `swr_skip`). It skips only the SWR gate of the first row above step 1 keyed after the newest step-1 row (2, 3 or 4) into this antenna on this band; a row file above step 1 on that band with a `keyed: key-up` line, started at or after that step-1 row, uses it up, so every later row keeps its gate. A refused or unkeyed attempt doesn't use it up. The key-up count check now runs with the skip too.
- Defaults chosen: the step-1 row must still count apart from its SWR (antenna, passed, under 30 min, same ELF, a key-up count; `base_reason`, split out of `confirm_reason`). When that row has an SWR reading the skip doesn't apply and the normal gate runs (an SWR over 2.0 still refuses).
- Dial: every poll in `keyup` reads `df.tune_new`; while keyed (the key-up poll and the keyed loop), a dial off the row's frequency, outside TX_BANDS or not read fails the row with an unkey-now line and ends it (exit 3, no wait for the unkey). The polls before the key-up don't check it (not named by the review).
- Tests: `test_tx_row_swr_skip_on_the_owners_word` rewritten to the new rule (it asserted the old one: skip with no step-1 row, and no key-up count check); new `..._with_a_reading_keeps_the_gate`, `test_tx_row_dial_moved_while_keyed_stops_the_row` (2 cases). Not run on the base commit, so failing there is not shown.
- Tests on d098eee2: `test_run.py -k tx_row` 70 passed, 0 failed (336 s); the full file not run (a merge check was running).

## Gates, round 2 (review-70; 18 Dec 2026), code in 9eeed05b, tests fixed in 43279c7c
- M1: `swr_skip` marks the row; at the state read a skipped row is refused unless the radio's key-up count equals the step-1 row's ("it keyed since, so the skip is used"). Any key-up since the step-1 row, with a row file or none, uses the skip up. The row-file check stays as well.
- M2: every keyed poll (the key-up poll and the keyed loop) checks the dial, the keyed frequency (`w[2]`) and the power step; one off the row fails it with "unkey now; the row stops here" and ends it (exit 3, no wait for the unkey). The key-up poll's frequency and step failures used to let the row go on; now they stop it.
- L1: the polls before the key-up check the dial and the step too ("do not key up; if keyed, unkey now; the row stops here").
- L3: the skip refuses when the step-1 row read more reflected than forward. Only that reason, as the brief names; "SWR not valid" and the meter-scale reasons still allow the skip (review's question, not settled).
- Tests: new `test_tx_row_step_or_frequency_off_the_row_stops_it` (5 cases), `..._swr_skip_once_by_the_radios_count`, `..._swr_skip_not_after_more_reflected`; `test_tx_row_dial_moved_while_keyed_stops_the_row` now 5 cases: key-up poll, keyed loop, before the key-up. The rig's read order: byte reads 0 state, 1 key-up poll; txlast words are read once more before the state read and by diag keyed, so with the default flags the keyed loop's first poll already reads unkeyed. The loop cases use flags (0,0,1,1,1,0,...), the pre-key ones a key-up one poll later.
- Fixture: `tx_rig`'s keyed frequency word is now the row's `hz` (was 7165000 always): `test_tx_row_exp0_bit3_keyed` (row 13, 7030000 Hz) stopped at the new frequency stop before its exp check. No assertion weakened or dropped.
- On the old txrows.py (63827014) with the new tests: 8 failed (the 5 step/frequency cases, the pre-key dial case, both skip tests); the dial cases at the key-up poll and in the loop passed there, since that code already checked them.
- Mutation: the keyed loop's check replaced by `if False:` makes 4 cases fail (both loop dial cases, the loop step and the loop frequency case); restored after.
- Tests on 43279c7c: `test_run.py -k tx_row` 80 passed, 0 failed (155 s), run with no merge check running. 9eeed05b's run had 11 failed (the tests' poll order and the fixture, fixed in 43279c7c; no code change).
- Next: the owner's question in review-70 I1 (once per step-1 key-up or once per session) and L3's other reasons; a review of 9eeed05b and 43279c7c.

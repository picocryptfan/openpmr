# hf-rows (job H): tx-row keys on every HF band, with a CW ladder (20 Dec 2026)

Brief `~/.local/state/openpmr/briefs/hf-rows.md`; plan `docs/reports/hf-tx-plan.md` (#189). Branch `hf-rows` from `txrows-followup` (#70, 6aa28663). No radio: host tests and `--dry-run` only.

## Commits
- 1826faca: master (942ad43f) merged in, 80 commits, no conflicts. Needed: #70's head reads only "TXL2", and today's images write "TXL3" (#159, the raw counts the brief's record asks for). The draft PR's base is `txrows-followup`, so its diff shows master's commits until #70 is brought level with master.
- 2c6eb456: `tools/swd/hfrows.py` (new), `tools/swd/test_hfrows.py` (new), `tools/swd/txrows.py` (a `hf` hook in `main`; `do_row` skips #70's row-2/23 SWR confirm for `hf` rows; four `%d` to `%s` for a row name). steptable.py was not copied: built on tx-row's own guards and key-up wait.

## What it does
`run.py tx-row hf BAND MODE ELF [--key-by coordinator --owner-ok] [--owner-watching] [--gate-step N]`: one key-up per call, the band's next step; it never keys and never writes. Then, no radio: `run.py tx-row hf BAND MODE ELF --owner-watts W --owner-swr S --volts-before V --volts-keyed V`; `--owner-stop` records the owner's stop. One CSV per band: `<runs>/hf-rows/<ELF SHA-256, 16>/hf-<band>.csv` (a new image starts each band again).
- Frequencies (choices; the dial guard takes exactly these, `TX_BANDS` replaced in the `hf` path only): CW / FM carrier: 160 m 1.825 / 1.910; 80 m 3.550 / 3.750; 60 m 5.3585 both (the channel's centre); 40 m 7.030 / 7.165 (tx-row's own); 30 m 10.120 both; 20 m 14.050 / 14.250; 17 m 18.085 / 18.140; 15 m 21.050 / 21.350; 12 m 24.905 / 24.960; 10 m 28.050 / 29.600 MHz.
- Sequence per band and mode: Bn.1 step 1; Bn.3 gate step 1 and the readable step (P16: 160 m 5, 80 m 6, 40 m 9, 20 and 17 m 10; other bands need `--gate-step 2-10`, kept in the CSV); Bn.4 ladder steps above the gate. Bn.2 (tune) is not in the runner.
- Ladder (measured bands): 1, 5, 10, 15, 20, 25, and every step from the lower of the plan's start and the brief's "last step under 10 W": 160 m 10-25; 80 m 10-17; 40 and 20 m 10, 15-22; 17 m 10-20. Never a step P16 puts at 21 W or more. Unmeasured bands: 5, 10, 15, 20, 25 after the gate, every step once the owner's meter read 1 W (the plan's choice), to 25. 10 m FM: one row, step 1, refused until 10 m CW's step 1 has the owner's readings.
- Key-ups 5 s; rest before each key-up after a band's first: 35 s from the last record (written after the unkey) and the PA, read live (`meters.temp_c`, `have_temp`), within 2 C of the band's first reading; polled up to 300 s, then refused.
- Who keys: the coordinator alone only at step 1 on 40, 160, 80, 20, 17 m, with `--owner-ok`; every other row needs `--owner-watching`, whoever keys; refused otherwise with one line. `--swr-skip-owner` is not taken by the `hf` rows: their gate is the owner's SWR meter.
- Stop rules (each ends the band, every mode; nothing of it keys again on this image): a trip flag (watt 2, SWR 4, heat 16) or reason; PA peak 60 C or more, or not known; PA rise more than twice the step before's; our valid SWR up 0.3 on the sequence's first valid one; a failed row check; a keyed row whose record could not be read; the owner's watts 21 W or more; the owner's SWR over 2.0, or up 0.3 on step 1's; keyed volts under 9 V or 1 V under step 1's; `--owner-stop`. Added from the plan: Bn.1 over 1 W.
- Record per step: UTC, unkey time, band, mode, block, step, Hz, who keyed, watching, gate, key-up count, ms keyed, our forward, reflected, SWR and its validity, flags, reason, PA at key-up / peak / unkey, raw counts at the peak, at rest, first, steady and now (TXL3), the owner's watts and SWR, volts before and keyed, the stop line, the row file.

## Defaults chosen (not in the brief)
- A PA rise under 1 C counts as 1 C for the "twice the step before's" rule (the reading is whole degrees); without it every 0 C step would stop the next.
- "Up 0.3" and "1 V under" stop at equality. Bn.3's step-1 key-up stands for the ladder's step 1.
- Left out from the plan's list: "under 7 % more watts on two steps" (P16 reads 0 W for steps 1-8 on 20 and 17 m, so it would stop every ladder there) and "a peak past 25 W" (the 21 W stop acts first).

## Tests (on the tree committed as 2c6eb456)
- `test_hfrows.py`: 41 passed (frequencies, ladders and the 21 W ceiling, sequences, gate step, who keys, each stop rule, the dry run, a keyed step 1 to its record, the readings, the stop, the dial guard). The first run failed one test of mine (it looked for a field name the dry run doesn't print), fixed in the test.
- `test_run.py -k tx_row`: 84 passed.
- Dry run after the commit, `tx-row hf 40m cw` on `pmr171-wt/ab-copy-keyed/build/uhsdr/fw-i40h7-pmr171.elf` (not built by this job; it has no "TXL3" string): sequence, who keys and fields printed, exit 0.

## Open: blocks the ladder at the sitting
- That dry run printed `pa_c not found, pa_ok not found`, while gdb asked directly, the same way, finds both (0x240246b8/2, 0x240246ad/1). Cause not known. Until it's found, the rest rule refuses every key-up after a band's first ("the PA temperature is not read live"): it fails safe, but only Bn.1 can run. The stand-in rig has no PA fields, so no host test covers the live read.

## Questions for the owner
1. An FM carrier on the 60 m channel (5.3585 MHz) and on 30 m: key them, or CW only there?
2. The frequencies above: keep them?

## Next
Find why `resolve()` drops the two PA fields (run it on that ELF, print gdb's parts 8 and 9), fix, add a rig test with the PA fields; then `tx-row hf BAND MODE ELF --dry-run` on the sitting's image for every band.

## hf-rows-2 (20 Dec 2026): the PA fields, stopped at the call budget
Brief `~/.local/state/openpmr/briefs/hf-rows-2.md`. No code changed: this report is the only commit. Same ELF as above (SHA-256 starts 34ba5947309a312d).
- Cached failure: `<rows-dir>/fields-34ba5947309a312d.json` from the 02:44 UTC dry run (`~/.cache/tmp/hf-rows/dry/`) holds `"pa_c": null, "pa_ok": null`. `resolve()` checks only the names in a cache (`set(FIELDS) <= set(c)`), so a stored None stays for good, as Aram's review suggested. But the cache doesn't explain it on its own: a dry run with a new, empty `--rows-dir` printed `pa_c not found, pa_ok not found` again, twice.
- What gdb answers inside the dry run (subprocess.run wrapped to print gdb's output; same 10 fields, same order): fields 0-7 give addresses; for both PA fields, `print/x &(...)` gives `Attempt to take address of value not located in memory.`, and `print sizeof(...)` gives 2 and 1.
- The same gdb (`/usr/bin/gdb`, the only one on PATH), with the same `-batch -nx -iex 'set debuginfod enabled off'` and the same `-ex` pairs, built from `txrows.FIELDS` plus `hfrows.PA_FIELDS` by a script outside run.py, on the same ELF, gives `$17 = 0x240246b8`, `$18 = 2`, `$19 = 0x240246ad`, `$20 = 1`. That happened on both runs, back to back. Neither run sets a cwd for gdb, and both pass PATH. Why the two gdb runs differ is not known yet: the wrapper printed only argv[:6], not the ELF argument at the end or the full environment.
- Not started (budget): brief items 1-5 (the fix and its rig test, `--hz` with a table of band edges, 60 m and 30 m CW only, the firmware build, the dry runs on every band) and the review's points 1-5 the coordinator forwarded (no record after a key-up stops the band; judge every key-up, requiring count c0+1; judge only a record taken after the unkey; refuse NaN and out-of-range readings; 10 m FM's step-1 "over 1 W" stop, and an image check for #36 and #191).

## Next (hf-rows-2)
1. Run gdb from inside `run.py tx-row hf 40m cw ELF --dry-run --rows-dir NEW` again, printing its full argv (ELF path included), cwd and environment. Diff them against the direct run's and find the difference that makes `'pmr171_meters_glue.c'::meters` "not located in memory".
2. Fix it in `resolve()`, and stop caching None (a failed field is looked up again next time). Add a rig test where the stand-in gdb first answers "not located in memory" and then an address. It fails before the fix.
3. Then the review's points 1-5, each with a host test, then brief items 2-5.

## hf-rows-3 (20 Dec 2026): the PA read found, and the review's points 1-5
Brief `~/.local/state/openpmr/briefs/hf-rows-3.md`. Code in 72f69769. No radio.
- Cause (item 1): not run.py. The argv run.py builds for gdb, run bare from a script with no run.py, fails the same way: both PA fields "Attempt to take address of value not located in memory." It depends on what gdb read first: the PA fields asked alone, first, or straight after the uikeys field are found (0x24024730/2 on the ELF below). Unqualified `meters` and `('pmr171_meters_glue.c'::meters)` fail even in a fresh gdb. The image is an LTO build (nm has `txc_tune_keyup.lto_priv.0`). Which debug entry gdb picks after reading the ts and df fields, and why the hf-rows-2 hand run found them (its argv wasn't kept), are not known.
- Fix: `resolve()` asks every field answered "not located in memory" again, in a gdb run of its own (`gdb_fields()`), and caches only found fields: a miss is looked up again next time.
- Review 1 (2a): a record line "keyed, no result read" goes on disk before the key-up and stops the band until the row replaces it; a row that ends before its key-up (count unchanged, no "keyed:" line) removes it.
- Review 2 and 3 (2b, 2c): `word_stops()`: count not c0 + 1 (fell, unchanged, or two key-ups), still keyed (flags bit 0), not TXL2/TXL3, another step or frequency: each a stop.
- Review 4 (2d): `fnum()` gives None for empty, unparsable, NaN or infinite; `answer_stops()` stops on any reading that isn't a number; `answer()` refuses readings outside 0-100 W, SWR 1-10, 0-20 V.
- Review 5 (2e): the 1 W rule tested `block == "Bn.1"`, and 10 m FM's block is "10 m FM row": it now covers both. Before every hf call but the owner's readings, the ELF must hold `txc_fmpl_held` (#36) and `txc_tune_keyup` or `txc_tune_keyup.lto_priv.N` (#191), in the symbols or debug names; else one line refuses.
- Defaults chosen: the reading ranges above; the image check by name in the ELF's bytes (LTO inlines `txc_fmpl_held`, so nm lacks it).
- Test change: `test_dial_guard_takes_only_the_test_frequencies` ran on SHIFT's counts, so its stand-in radio "keyed" though the row refused; it now uses counts that stay 0. Its assertions are unchanged. With SHIFT the new code stops the band (a count rose after a refused row), which I think is right.
- Tests: the 14 new or changed tests failed on the old code (13 s run). test_hfrows.py 54 passed on 72f69769. `test_run.py -k tx_row` 84 passed, on the uncommitted tree whose test_run, txrows and hfrows match 72f69769.
- Dry run: no firmware ELF is built in this worktree, so it ran on a copy of check-193's `fw-i40h7-pmr171.elf` (SHA-256 starts 2e82a728cad1d021), `tx-row hf 40m cw --dry-run`, exit 0: pa_c 0x24024730/2, pa_ok 0x24024725/1.
- Not done (not in this brief): the review's 6-9, the 2 s FM key time, Aram's 60 m and 30 m question.

## hf-rows-4 (20 Dec 2026): review points 6-9 on #196, and the 10 m FM key time
Brief `~/.local/state/openpmr/briefs/hf-rows-4.md`. Code in a4e55a4a. No radio.
- Point 5's rest: 10 m FM keys 2 s (`FM10_KEY_S`), as `docs/reports/fm-10m.md` line 33 says ("step 1, PTT 2 s"); every other HF row keeps 5 s. Test `test_10m_fm_keys_2_s_as_the_fm_10m_report_says`.
- Point 6: `txrows.keyup()` reads the mode in every poll, before and while keyed, also when the key-up is already over when it's first seen. A mode other than the row's fails the row ("the mode while keyed: ..."), so the HF record gets "a check of the row failed" and the band stops. Its test `test_a_mode_change_while_keyed_stops_the_band` FAILS on a4e55a4a: the stand-in served FM on the third mode read (openocd.log: 3 reads, values 2, 2, FM), yet the row passed. Whether the check or the test's stand-in is wrong is not known (out of calls).
- Point 7: "A peak past 25 W" (plan §3 stop rules) doesn't say which meter. The code stops on both, the owner's meter (`answer_stops`) and our record's peak forward (`keyup_stops`): the plan's own rule for open questions is that the stricter choice holds. Risk: our forward is scaled by a scale not yet set, so it may stop a band falsely. "Under 7 % more watts on two steps in a row": on the owner's watts, the mode's Bn.4 ladder records, each step under 1.07 times the one before; 0 W to 0 W is not under, so the floor doesn't stop a band. Not applied to our meter (choice, for the owner or Aram to settle).
- Point 8: a band's stops are read from every image's file (`runs/hf-rows/*/hf-BAND.csv`), so a rebuilt image keeps them; a stop still ends the band in every mode, and the code never clears one. A PA stop (peak 60 C or not known, PA at the key-up not known, the rise rule) on any band holds every band's next row until the live PA is within 2 C of that band's first reading: the plan's rest rule (§3 Bn.4, "until the PA is within 2 °C of the band's first reading"). A PA stop on a band with no first reading refuses every row (the plan gives no other temperature).
- Point 9: the owner types `--owner-swr not-readable` at any step 1 (Bn.1, gate step 1, ladder step 1); refused at other steps. It's never the base of the "up 0.3" rule: the base is the mode's first readable owner's SWR. `--swr-skip-owner` is unchanged.
- Tests on a4e55a4a: `test_run.py -k tx_row` 84 passed, 302 deselected; test_hfrows.py in the line below. The run of the new tests on the old code (4fb6f1e1) printed nothing, so "fails on the old code" is not shown for these five.
- Next: find why the mode test passes the row (keep the basetemp, read openocd.log's order of `mdb 0x24009394` against the keyed poll), fix, rerun the five new tests on 4fb6f1e1 (`git archive 4fb6f1e1 tools/swd` from the worktree root).
- test_hfrows.py on a4e55a4a: 1 failed, 58 passed in 42.53s; the failure is the mode test above.
- Follow-up (ff86df27): point 6's check was right, its test wrong: the stand-in served FM only from the poll after the unkey (session order: rest, diag, state, the key-up poll, diag keyed, the unkeyed poll); FM now comes on the key-up poll. On ff86df27: test_hfrows.py 59 passed, `test_run.py -k tx_row` 84 passed. The five new tests on 4fb6f1e1's hfrows.py and txrows.py stopped at collection (`ModuleNotFoundError: No module named 'stockaddrs'`), so failing on the old code is still not shown one by one.

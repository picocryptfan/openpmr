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

## Earlier sections, one line each
- Open (job H), the PA fields not found: found and fixed in hf-rows-3 (72f69769). Questions for the owner still open: an FM carrier on 60 m and 30 m, or CW only there; keep the frequencies above?
- hf-rows-2: the PA-field cause traced, no code. hf-rows-3 (72f69769): the PA read fixed, #196 review points 1-5. hf-rows-4 (a4e55a4a, ff86df27): points 6-9 and 10 m FM's 2 s key time.
- hf-rows-6 (8141d276, f04438dc): Aram's review at 18735df9: the uptime (`uwTick`) read for a reset at the key-up, unfinished lines settled on the next read, `--clear-stop`/`--correct`, the PA hold's end, the 7 % rule per mode, the heat guard as a PA stop, the key-time grace. Left then: points 4-6 and 8 (the owner's calls).

## hf-rows-9 (20 Dec 2026): Aram's review of #196 at fc2f43f4
Brief `~/.local/state/openpmr/briefs/hf-rows-9.md`. Code and tests in 6e4738d6 (`hfrows.py`, `test_hfrows.py`). No radio.
- Point 1: the uptime is checked after every row, not only when nothing was keyed. An uptime that went back stops the band ("the radio's uptime went back during the row, so it reset"), whatever the count; a row with no key prompt and a reset seen stops too, where before its line was dropped.
- Point 2: the record's readings are filled only when the count rose; else they stay empty (keyups keeps the count read). A cleared line is a step done only with a key-up read and no trip (flags 2, 4, 16 or a reason): a cleared SWR trip keys the same step again.
- Point 3: the row reads the band's files again after the rest and refuses ("while the row waited", nothing keyed) on a stop that came in; the pending line and the row's record go in with the file read again (`swap()`), and `rest()` settles unfinished lines the same way. An `--owner-stop` while a row is keyed goes on a line of its own, never on the row's unfinished line, which the row replaces.
- Point 4: `--correct --step N` refuses when step N has that reading in more than one block and asks for the new `--block Bn.1|Bn.3|Bn.4`.
- Not done: point 5 (the PA hold's base: the band's first reading, at both ends) and point 6 (who may clear or correct rests on `--owner-watching`; `--key-by` defaults to owner). Both change who decides or what the rest rule is, so they are the owner's call. Proposed for 6: `--clear-stop`/`--correct` refuse unless `--key-by owner` is typed, with no default.
- Not covered by a test: an `--owner-stop` given while the row is keyed, end to end (the unit test covers `answer()` and `swap()`). Not checked (Aram's note): whether gdb finds `uwTick` in a real image.
- Tests: the 6 new tests fail on fc2f43f4 (its hfrows.py in place; txrows.py unchanged) and pass on 6e4738d6. On 947e35ca (code as 6e4738d6): the 6 new tests, 6 passed, 67 deselected (exit 0). Owed: the full `test_hfrows.py` and `test_run.py -k tx_row` runs, held while the merge check of check-119 ran (from 08:56 UTC, one more queued).
- Next: the owner's calls on points 5 and 6; then `tx-row hf BAND MODE ELF --dry-run` on the sitting's image.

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

## hf-rows-6 (20 Dec 2026): Aram's re-review of #196 at 18735df9
Brief `~/.local/state/openpmr/briefs/hf-rows-6.md`. Code in 8141d276 (points 1-3) and f04438dc (4, 5, 7). No radio.
- Point 1: the runner now reads the HAL's uptime (`uwTick`) at the rest read and after the row. A row whose key prompt was shown, with no "keyed:" line and the count the same, stops the band unless the uptime rose too far for a reset since (`reset_seen()`). With no uptime read, or one too short to tell, it stops. Before: dropped, so the step was offered again.
- Point 2: an unfinished line on disk is no longer a stop by itself. The next row's first read checks it (`unfinished()`): its row file says keyed, or the count moved: stop. No key prompt in its row file: the line goes. Prompt shown and the same count: stop unless the uptime rules out a reset. The same rule after the row: an SWD drop before the prompt drops the pending line.
- Point 2: `--clear-stop` (band, mode, any image) and `--correct READING VALUE [--step N]`, each refused without `--owner-watching` and `--reason`. Clear prints each stop it clears and writes "UTC by the owner|coordinator, the owner watching: was: STOP; why: REASON" to the line's new `cleared` column. Correct keeps "old -> new" in `corrected` and adds any stop the new value breaks; it never removes one (that is `--clear-stop`). A cleared line with no key-up read is not a step done. Every stop refusal names the clear command.
- Point 3: a PA stop's hold over every band ends once the PA reads within 2 C of that band's first reading, live in the rest loop; the runner writes when in the stop line's `hold_end` column, and that stop never holds again. A PA stop with no first reading still holds and names `--clear-stop`; clearing it ends the hold.
- Point 4 (half): the 7 % rule's stop ends that mode's ladder only; the band's other mode goes on. Whether the rule itself is right near the top (160 m step 17, 20 m step 21, 17 m's last) is the owner's: not changed.
- Point 5 (half): a heat-guard trip (flags bit 16) is a PA stop ("PA heat guard"), so it holds every band. Not done: a band change keeps the rest and PA check only for a PA stop; a rule for a band with no first reading of its own is the owner's call.
- Point 7: a key-up past the row's key time plus `KEY_GRACE_S` (2 s) stops the band: over 7 s on 5 s rows, 4 s on 10 m FM's.
- Not done: point 6 (an owner-entered peak for the 25 W rule: a new reading, budget). Point 8 (rise 1 C then 3 C stops): a fix loosens a PA stop, and two existing test cases (2 C then 5 C; 0 C then 3 C) assert the current rule, so it waits for the owner. Proposed: count each whole-degree reading's 1 C uncertainty, stop only when the rise less 1 is over twice the step before's plus 1.
- Defaults chosen: the radio's and host's clocks at most 2 % apart (`TICK_TOL`); the reset rule's margins are the two reads' own durations. `unfinished()` reads row files as UTF-8. Aram's Windows test failure (a "§" in a row file) was not looked into.
- New CSV columns: rest_tick, cleared, corrected, hold_end (old files load; missing columns read empty).
- Tests: the 8 new tests fail on 18735df9 (its hfrows.py in place; txrows.py is unchanged): 5 for points 1-3, 3 for 4, 5 and 7. On f04438dc: test_hfrows.py 67 passed (exit 0); `test_run.py -k tx_row` 84 passed, 302 deselected (exit 0).
- Next: the owner's calls on points 4, 5, 6 and 8 above; then `tx-row hf BAND MODE ELF --dry-run` on the sitting's image, which also shows whether gdb finds `uwTick` there.

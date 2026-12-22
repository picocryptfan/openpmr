# pa-record-2: the supply before and during a key-up, on #159's record (TXL4)

Branch `pa-record-2` off master 9dbee000, worktree `~/Work/pmr171-wt/pa-record-2`. Replaces #71 (`pa-record`, beebd655). 22 Dec 2026.

## Done

- a21b121d: `meters.h` TXL4, 22 words: TXL3's 20 (#159), then word 20 `supply` (receive mean just before the key-up, low 16; keyed mean, high 16; 10 mV, 0 not read) and word 21 `supply_lo` (lowest keyed read, low 16; keyed reads counted, high 16). `meters_txlast_supply()`, `meters_t.bat_last`/`bat_reads`, and the glue's feed in `Pmr171Meters_Tick` are #71's code as it was. Readers: `run.py diag` reads 22 words when the symbol holds them and prints a supply line for TXL4 only; TXL3, TXL2 and TXL1 read as before; a TXL4 magic in a symbol under 22 words gives a line saying the ELF is not the image's. `txrows.py` takes TXL4 and TXL3 (the steady count) and probes 22, 20, 15 words.
- 674c724a: the new run.py tests' "no supply line" checks looked for the word "supply", which the pytest run folder's name (`test_diag_txlast_supply0`) holds; they now look for "key-up supply".

## Taken from #71, and dropped

- Taken: `meters_txlast_supply`, its receive mean (16 reads, then a 1/16 running mean, restarted at each key-up), the keyed mean and low, the 16-bit clamp, the two meters_t fields, the glue feed, and `test_txlast_supply` (now asserting TXL4, 22 words, supply at word 20, its low at 21).
- Dropped: #71's TXL3 magic and 17-word layout (it clashed with #159's TXL3, 20 words); its supply words at 15-16 (now 20-21); its run.py size probe of 17 then 15 words and its "magic must match size" rule (replaced by the 22, 20, 15 probe and the TXL4-in-a-small-symbol line); its `sizeof r == (WORDS + 5) * 4` check (master checks `offsetof(start_ms)`, kept).

## Tests changed, on purpose

- `test_meters.c` `test_txlast_raw`: its layout check asserted TXL3 and 20 words; now TXL4 and 22 words, `rest` at word 15 and `now` at 19 still checked.
- `test_run.py` `test_diag_txlast_raw`: a TXL3 record in a 39-word symbol now reads as `mdw ... 22` (was 20); all its record lines are unchanged, and it now also checks no supply line comes from TXL3.
- New: `test_txlast_supply` (C), `test_diag_txlast_supply`, `test_tx_row_curve_txl4` (txrows reads TXL4's steady count); `tx_rig` gained `txl4`.

## Tests (host, on a21b121d plus 674c724a's test-only fix)

- test_meters, test_eepromcal, test_txcarrier, test_txprotect, test_rtsrule, test_tune_glue: all pass (0 failures), on a21b121d's tree.
- test_run.py `-k 'txlast or tx_row or txrow or diag'`: on a21b121d 57 passed, 1 failed (test_diag_txlast_supply, the word check above); on 674c724a `-k test_diag_txlast`: 3 passed. The 57 others were not rerun on 674c724a (only test_run.py changed).
- Firmware build: not run and not queued (see Next).

## Chain check (`git merge-tree --write-tree`, a21b121d)

- Base 3155ab50: clean. Clean with #215, #288, #266, #94, #116 (run.py, test_run.py, steptable.py).
- Conflict in `pmr171_meters_glue.c` (`Pmr171Meters_Tick`) with every member touching meters: #163, #166, #169, #264, #251, #73, #260, #277, #208, #214, #66. The first is #163 (`meter-reads`, dbf7312a, approved by Aram at that head; #260 and #277 hold it). Not merged yet: out of calls.
- `tools/steptable.py` is not on master; it comes with #94 (8a2e639e, approved at that head). It reads 14 words and takes only TXL2 and TXL3 magics, so a TXL4 image's record reads as "not read" there. Not changed yet.
- #66's head moved during the job (203f59ae, then 145b00eb).

## Round 2 (draft PR #317; the coordinator's carry-on)

- dce6c165: merged #66's head 145b00eb (approved by Aram at that head; it holds all ten conflicting members, #163 to #214, checked with `merge-base --is-ancestor`). One conflict, `Pmr171Meters_Tick`: kept #163's `Pmr171Meters_ReadCount` and the `reads_seen` supply feed. Git placed `bat_last`/`bat_reads` below #163's failed-read return in `meters_feed_adc1` on its own.
- f0c7faa2: merged #94's head 8a2e639e (approved at that head), clean.
- 6ecf16fe: `steptable.py` `TXL_MAGICS` takes TXL4. `test_meters` checks that a failed pair (a failed battery read, or a good one beside a failed NTC read) doesn't reach `bat_last`/`bat_reads`. Changed on purpose: `test_link.py`'s not-read case listed TXL4; it now reads TXL4 like TXL2/TXL3, and the not-read list has TXL5 in its place.
- Merge-tree of 6ecf16fe: clean against base 3155ab50 and every chain member listed above.
- Tests on 6ecf16fe: test_meters, test_meters_glue, test_eepromcal, test_txcarrier, test_txprotect, test_rtsrule, test_tune_glue all 0 failures; test_link.py `-k txlast` 9 passed; test_run.py `-k 'txlast or tx_row or txrow or diag'` 58 passed.
- Firmware build queued after this report's commit: `fw pa-record-2 test_meters test_meters_glue test_txprotect`. Not run by this job.

## Next

1. The build queue's result for pa-record-2; then the coordinator's merge check.
2. Not in this job: `txrows.py` could stop a row on the keyed low under 11.5 V (the coordinator's TX rule); not asked, not done.

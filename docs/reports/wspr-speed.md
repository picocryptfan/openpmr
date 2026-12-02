# wspr-speed: the WSPR decode's whole time cut

Brief `docs/briefs/wspr-speed.md`, branch `wspr-speed` (main only, fork untouched), from master 6cc75db. No code from another project.

1. **`fine()`** (92dc044): the fine search's trials run on 16-sample blocks (the window mixed down once at a reference frequency and drift, phase-continuous, summed 16 at a time; a trial turns each block by its frequency difference and takes the tones as 16-point bins, with the block sum's tone gain undone): 39 of 48 trials, about 16 times cheaper each. The block grid is rebuilt only when a lag is off it (1 or 2 times a candidate); blocks sit in the coarse spectrogram's place, their tone table in `d->tmp`, so the arena is unchanged. The lag ±8 by 2 step stays on the samples, but as one sliding sum (each symbol's tone sums at the first lag, then 2 samples out and 2 in per lag): 9 trials for about the cost of 1. A pure block lag search was tried first: same calls, but the close pair's second-pass SNR moved 2 dB (VK2DEF -23 to -21, the first signal's subtraction 8 samples off), so it was dropped. Soft symbols still come from the full `fine()`. `WSPR_SLICE_FINE` 2 to 6.
2. **Next cost, the coarse columns** (same commit): one 512-point FFT a column instead of 17 direct 512-point sums; `WSPR_SLICE_COLS` 30 to 64. Done with item 1, before item 1 was timed alone.
3. **Speed settings** (9bfe73b): `struct wspr_rx` gains `cand_max` (32), `drift_max` (4 Hz) and `fano_cyc` (3000 a bit) beside `passes` (2), set at open; out of range counts as the bound. Tests: defaults; 1 candidate a pass tries 1 and gives 1 hit; 1 Fano cycle a bit decodes fewer than 3000 (4); drift 0 finds no 4 Hz drift; passes by the close pair test. `make -C firmware wspr-speed` (`test_wspr --speed`), 16 slots of 4 signals drifting -4 to +4 Hz, 8 at -28 dB and 8 at -26, host: defaults 64/64, 145 ms a slot; passes 1: 64/64, 99 ms (-32%; these signals are 45 Hz apart, the close pair is where a second pass pays); candidates 8: 64/64, 137 ms (-6%); drift 0: 29/64, 134 ms (-8%); Fano 300: 63/64, 128 ms (-12%).

Hits: every decode test's 24 hits printed (`WSPR_HITS=1 test_wspr`, added) before and after: same calls and SNR, Hz within 0.04, dt within 0.04 s, drift the same.

Host timing, the sliced decode test, base and new binaries alternated 3 times on a loaded machine: whole decode 359-383 ms (167 calls) before, 104-111 ms (83 calls) after; longest slice 2.7-3.5 ms before, 2.8-2.9 ms after. Longest by kind after, ms: spectra 2.5 (80 FFTs, unchanged), coarse 1.9, drift 1.7, fine 1.5, soft 1.2, hit 1.6. On wspr-glue's factor of 20 (a guess until the device run), about 2.2 s on the M7 against the 6 s.

Decode table (`wspr-table`, same seeds), 50% decoded before/after, dB: 1 pass -29.1/-29.1; 2 passes -29.0/-29.1; 2 passes with drift -29.0/-28.9. Cells change by at most one signal (drift row at -30 dB: 1/20 to 0/20; 2 passes -30 dB: 1/20 to 2/20); 0 false decodes. Time a slot 0.10-0.20 s after, 0.31-0.73 s before.

Tests on 9bfe73b: test_wspr 112 passed, 0 failed (108 before); arena 222 492 B (unchanged); `struct wspr_rx` about 20 B larger. `make check test` on 9bfe73b (after the merge-check lock): rc 0, no failure line (test_wspr 112/0, uikeys 9185/0).

Out of date: wspr-glue-2's slice counts and times (`WSPR_SLICE_FINE`, `WSPR_SLICE_COLS`).

Next: the device run in wspr-glue-2's report (`pmr171_wspr_time`) for the M7 factor; spectra at 80 FFTs is now the longest slice (64 would match the coarse); the arena high-water from wspr-glue-2.

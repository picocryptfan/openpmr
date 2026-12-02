# wspr-glue-2: WSPR's decode in short slices, its Modes row and dial, an SWD read of its timing

Brief `docs/briefs/wspr-glue-2.md`, branch `wspr-glue-2` here (from 2cae591) and in the fork (from e73b3a21).

1. **Short slices** (main 32c7bd1): `wspr_rx_step` now does a part of a pass's spectra or of one candidate a call, bounded by counts in `wspr.h`: 80 spectra, 30 coarse columns (17 bins each), 2 fine sync trials of a candidate's 48, 100 000 Fano cycles (Fano is now start, run and bits, so it resumes; `wspr_fano` wraps them). The drift search, the soft symbols and the hit (with its subtraction) are a slice each. test_wspr 108 passed, 0 failed (104 before): whole and sliced give the same 4 hits, and four new checks bound each slice's spectra, columns, fine trials and Fano cycles (`r->most`). The old check of "candidates + 2 or 3 calls" became "at least candidates + 2", since a candidate now takes about 35 calls. Host, this machine: before, the longest slice 85 to 94 ms of a 353 to 373 ms decode (7 calls); after, 2.0 to 2.4 ms of 291 to 325 ms (167 calls). Longest by kind, ms: spectra 2.0, coarse 2.4, drift 1.5, fine 2.3, soft 1.1, hit (subtraction) 1.4. A fine trial is 1.2 ms on the host, 48 a candidate: the fine search, not the coarse sums, is most of a candidate's time.

Next: item 2.

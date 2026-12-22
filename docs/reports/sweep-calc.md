# sweep-calc: return loss and the 2:1 and 1.5:1 bandwidths from a finished SWR sweep

Branch `sweep-calc`, from origin/master 4ba3bc82. Roadmap item 26 (the VSWR band scan). No radio, no firmware image build, no full suite. Written 19 Dec 2026.

## Done

1. Core `firmware/sweepcalc/` (`sweepcalc.c`, `sweepcalc.h`), C11, no heap; `firmware/test/test_sweepcalc.c`; Makefile: the `SWC` line, the test in `test`'s list and run list, its build rule. Commit 685a3240. `swrsweep` is unchanged.
   - `swc_return_loss(swr_x100, &db)`: `-20 log10((s-1)/(s+1))` in float. Not known for `SWS_UNREAD` (and a value under 1.00); `SWS_SWR_INF` gives 0 dB; SWR 1.00 gives the cap.
   - `swc_calc(swr, points, lo_hz, hi_hz, &r)`: takes the points as `swrsweep` stores them (SWR x100, `SWS_UNREAD`, `SWS_SWR_INF`) and places point i where `swrsweep` tunes it (its `point_hz`, rounded down). Gives the lowest point (index, Hz, SWR, return loss) and two bands around it: SWR at or under 2.0, and under 1.5, as the brief words them.
   - `swc_from_sweep(&sws, &r)`: the same from the engine, only while its array holds one whole pass (at least one pass finished and the next has not written a point: `idx` 0 or at the end). A live sweep stopped part-way mixes two passes, so it gives no result; the header says to copy the array when `sweeps` changes.
2. Not known, never a number: an edge that runs to the sweep's end is `SWC_EDGE_OPEN`; an unknown point next to the band is `SWC_EDGE_UNKNOWN` (the band is not joined across it); in both, `edge.hz` is the last point inside, a bound, and the bandwidth is not known. A sweep with no known point gives no result. A lowest point above the limit gives no band.

## Defaults I chose

- Return loss cap: SWR 1.00 reads 50 dB (`SWC_RL_CAP_DB`), flagged `SWC_RL_CAPPED`. The next reading the x100 values can hold, 1.01, is 46.06 dB, so the screen can show the cap as "over 46 dB".
- An outside point of `SWS_SWR_INF` puts the edge on the last point inside (the limit of linear interpolation toward an infinite SWR): the narrowest band the readings allow.
- The lowest point: the first one at the lowest known SWR, the same rule as `swrsweep`'s `best_update`. An infinite reading can be the lowest point when nothing else is known (0 dB, no band).
- Edges rounded to the nearest Hz, halves away from zero, in 64-bit integers.
- Makefile `check`: the core's `$(SWC)` is in its compile list (no `CFLAGS` change needed: the header sits beside the source, and `-Iswrsweep` is already there). `check` only compiles the cores; the merge check runs `make check test`, and `test` builds and runs `test_sweepcalc`. The test's rule adds `-Isweepcalc` in its recipe, as `test_txcarrier` and `test_menuwalk` do. `make check` passed after the submodules were set up.

## Tests on 685a3240

`test_sweepcalc`: 82 checks, 0 failed (return loss at 1.00, 1.01, 1.2, 1.5, 2.0, 2.2, 3.0, infinite and unknown; both edges found; an open edge; a run of unknown points; no known point; no band; an infinite neighbour; points exactly at 2.00 and 1.50; a tie; bad input; from the engine's struct). Each edge is worked by hand in the test's comments. `test_swrsweep`: 65 checks, 0 failed (its Makefile rule's neighbour changed). Both run through `tools/capped.sh`.

## Not done (not in this job)

The screen text and markers (they wait on #74), the link and the web app. Nothing calls the core yet.

## Next

Draft pull request #160 is open; next is the coordinator's merge check.

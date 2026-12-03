# sweep-head report

Fix (fork): the head's right-hand clear is split by row. Rows 16-28 (the marker line) from the marker's x, clamped to the end of "best SWR"; rows 29-51 (the SWR line) from the end of the left "at" line. The marker glyphs end above row 29, where the "at" cell starts, so at 3-digit MHz the two lines share columns (marker from x 165, "at" to x 189) without touching. Least change: no font or word changes, the mockup's words and fonts kept.
Axis: labels right-aligned at x 23 (was 20); "1.5" is 23 px in F10, so it reads in full; the grid stays at x 24. Mockup moved to 23 to match.
Scene: `vswr2m` now runs a finished sweep on 144-146 MHz (sim_sweep takes the band; 20 m unchanged).

Next: panelsim check.py, mockup render, ARM build and layout check.

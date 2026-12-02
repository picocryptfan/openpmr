# wspr-glue: WSPR receive on the radio, the decode timed on the M7

Brief `docs/briefs/wspr-glue.md`, branch `wspr-glue` here and in the fork. Running record; finished at the end.

1. Sliced decode, main: `wspr_rx_step` (tables, a pass's peaks, or one candidate a call; `wspr_rx_decode` loops it). test_wspr 104 passed, 0 failed (102 before; the sliced test gives the same 4 hits as one call, in candidates + 2 calls). Host: longest call 66 ms of 267 ms.

Next: the fork glue (mode 7 of id 523, arena, feed, timing struct), then the checks.

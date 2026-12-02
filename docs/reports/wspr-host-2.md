# wspr-host-2: WSPR types 2 and 3, drift search, second pass

Brief `docs/briefs/wspr-host-2.md`, branch `wspr-host-2` from master 3b8ea24. Host only: no fork, no device, no ARM build. Code commit fae9f95 (`firmware/wspr/`, `firmware/test/test_wspr.c`); all three items went into that one commit, written and tested together. test_wspr on fae9f95: 102 passed, 0 failed (79 before; 23 new).

1. Types 2 and 3 (`wspr_pack2`, `wspr_pack3`, `wspr_unpack_msg`): compound calls with a prefix of 1 to 3 characters, or a suffix of one letter or digit or two digits 10 to 99, numbered as WSJT-X does (a value of 32768 or more puts its 16th bit in the power field). Type 3 sends the call's 15-bit hash with a 4- or 6-character grid. The hash is Bob Jenkins' lookup3 `hashlittle` (public domain), initval 146, low 15 bits, run on the upper-cased call: our own code, checked against lookup3's four published vectors. Hand-made vectors: "PJ4/K1ABC 37" gives m = 277095 with the same n as K1ABC; "K1ABC/P"; "<K1ABC> FN42AX 37" gives n = 163802552. 10 compound calls make the round trip as type 2 and type 3. Refused: 12 bad compound calls, bad powers, and 4 bad grids or calls for type 3. `wspr_unpack` still takes type 1 only.
   Call hash table (`struct wspr_calls`, in `struct wspr_rx`, cleared when the receiver opens): **32 entries, 418 B**. A hash already in the table is updated; otherwise the oldest entry is replaced. It is filled from decoded type 1 and type 2 messages; a type 3 sender shows as `<CALL>`, or `<...>` when not heard (tested over the air: type 2, then type 3 named from it, plus an unknown one). The beacon (`wspr_bmsg_set`/`_next`): a plain call with a 4-character grid sends type 1 every slot. A 6-character grid alternates type 1 (first 4 characters) with type 3. A compound call alternates type 2 with type 3 (tested). A refused setting keeps the last good one.
2. Drift search, -4 to +4 Hz across the message (`WSPR_DRIFT_MAX`). It runs in the coarse search (whole Hz, with a 17-bin spectrogram), in the fine sync (+-0.75 Hz in 0.25 Hz steps) and in the demodulation: each symbol is mixed at f0 + drift/2 x (k - 81)/81, and the tone table no longer depends on f0. Test: 4 signals at -22 dB drifting -4, -1.5, +2.5 and +4 Hz all decode, each drift found exactly. `wspr_hit` gains `drift`, `type`, `call[13]` and `grid[7]`.
3. Second pass (`r->passes`, 2 by default): each decoded signal is subtracted from the window (phase-continuous tones; each symbol's complex amplitude is averaged over 7 symbols), then the band is searched again. There is no second pass when the first decoded nothing new. Test: a -24 dB signal 4 Hz from a -14 dB one decodes 1 of 2 with one pass and 2 of 2 with two.
4. Arena: **222 492 B** (217.3 KiB) of the 256 KiB, 7 920 B more than before (the coarse spectrogram widened from 11 to 17 bins). The checks against 256 KiB and the arena's high-water pass.

Decode table (`make -C firmware wspr-table`; 5 slots of 4 signals per cell, 1415-1600 Hz, dt -0.5 to +1.5 s, SNR in 2500 Hz, 0 false decodes in every row):

| SNR dB | -34 | -32 | -30 | -28 | -26 to -20 | 50% at | s a slot |
|---|---|---|---|---|---|---|---|
| 1 pass, no drift | 0/20 | 0/20 | 2/20 | 19/20 | 20/20 each | -29.1 | 0.48-0.53 |
| 2 passes, no drift | 0/20 | 0/20 | 1/20 | 19/20 | 20/20 each | -29.0 | 0.60-0.79 |
| 2 passes, drift -4 to +4 Hz | 0/20 | 0/20 | 1/20 | 19/20 | 20/20 each | -29.0 | 0.57-0.81 |

The 50% point is unchanged at about -29 dB: the second pass does not help signals 45 Hz apart, it helps close or overlapping ones (item 3). Drifting signals now decode as well as steady ones. The -30 to -31 dB target is **not reached**. In WSJT-X's wsprd that gain comes from block detection over 2 to 3 symbols and ordered-statistics decoding, which are not in this job. Host time (x86-64, -O2): 0.5 to 0.8 s a slot with 4 signals, 0.1 to 0.2 s on noise (0.25 s before). **Risk**: on the earlier 10 to 20 times guess for the M7, this is 5 to 16 s, past the 6 s between the window's end and the next slot. The M7 timing decides; `passes = 1`, a lighter fine search, or a second pass limited to near the subtracted signals cut the time.

Checks on 4174e37 (code as fae9f95): `make -s -C firmware check test` after the merge-check lock. Make exited 0; cores compile clean; every suite reports 0 failed (test_wspr 102 passed). No ARM build.

Licences: our own code. It follows the WSPR message format as K1JT's WSJT-X (GPLv3) defines it, and lookup3 (public domain). Nothing copied.

Next: the M7 timing of the decode, first, given the risk above; the fork glue (audio into `wspr_rx_feed`, the arena at boot); the screen; the beacon's TX through the TX check (`firmware/txpolicy/`), sending `wspr_bmsg_next` each slot; the web app; for -31 dB, block detection and ordered-statistics decoding.

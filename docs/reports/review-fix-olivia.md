# review-fix-olivia: the Olivia sender's review findings fixed (report, 3 Dec 2026)

Fork `review-fix-olivia` from olivia-tx 83d676fe; main from review-olivia-tx 7d8c0e19.

- Finding 1 (fixed): text with clear during a burst is taken as type-ahead; the cut burst's drop push stays pending (Poll pushes it with text waiting); the old sender is freed and the receiver back while text waits; a Send waits for the old sender and the silence to go before it claims. Case A in test_olivia_glue.
- Finding 2 (fixed): `ov_audio` 1 goes to 0 when TX is down with no burst running (text waiting or not), and `ov_cancel(false)` resets 1 to 0. Case B.
- Finding 3 (fixed): `ol_tx_encode` (firmware/olivia) encodes block b into `out[b & 1]` from the main loop (`ov_ahead` in Poll; blocks 0 and 1 before the key-up), so the interrupt's fill only shapes symbols. A block not encoded when its turn comes sets `starved`, fill returns 0 and Poll stops the burst as the app's Stop does (TX off, silence, drop push). Test: `case_starve`. Without `ahead` (the protocol vectors) fill encodes inline as before; run-olivia unchanged. The sender struct grows by 100 B (10 884 to 10 984).
- Cycle word: `pmr171_olivia_fill_cyc`, worst DWT cycles of one `Pmr171Olivia_TxFill` call, reset at each burst start (`--sym pmr171_olivia_fill_cyc`). DWT is enabled once at boot by pmr171_ft8_glue.c, as Feed's timing already uses.
- Host timing (reviewer's loop, 16 pairs, least of 5 runs a block, load average 3.5-8): before mean 4.0-6.2 us, worst 29.2 us, always at an Olivia block start; after mean 4.0-4.6 us, worst 9.1-13.8 us, no longer at block starts.
- Finding 4 (fixed): a panel key (`Pmr171Keys_Physical`) stops a send asked or on air as the app's Stop does; held type-ahead stays. `case_key`.
- Finding 5 (fixed): `ov_move` lets the claim go when `arena_take` fails after it; the receiver opens again. `case_take`.
- Finding 6 (fixed): `Pmr171CwText_Poll` keeps Olivia's push until a pass without a CW or RTTY/PSK push sends it. `case_olv_push` in test_cwtext_glue (fails on the old glue, passes now).
- Comment: a 255-character burst at 32/1000 is 53 blocks of 2.05 s, 1 min 49 s, not 3.5 minutes (OV_ROOM's comment).
- Checks on fork 8e57bb34, main 0e325cf2: test_olivia_glue 203 checks, 0 failed (156 before; A, B, starve, key, take added); test_cwtext_glue 322, 0 failed; rx-only 1, 0 failed; run-olivia (test_olivia) 57, 0 failed; `make -s -C firmware check` rc=0. Build `firmware-pmr171 rc=0 165s warnings=37 errors=0`; `layout: bank 1 831508 B used, 85996 B free`, layout ok; `pmr171_olivia_fill_cyc` in the ELF.
- Next: on the first key-up, read `pmr171_olivia_fill_cyc` over SWD after a burst (the block's budget is 0.67 ms, 320 000 cycles at 480 MHz). olivia-tx-2's send box can merge on this branch.

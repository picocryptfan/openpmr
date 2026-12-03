# review-fix-olivia: the Olivia sender's review findings fixed (report, 3 Dec 2026)

Fork `review-fix-olivia` from olivia-tx 83d676fe; main from review-olivia-tx 7d8c0e19.

- Finding 1 (fixed): text with clear during a burst is taken as type-ahead; the cut burst's drop push stays pending (Poll pushes it with text waiting); the old sender is freed and the receiver back while text waits; a Send waits for the old sender and the silence to go before it claims. Case A in test_olivia_glue.
- Finding 2 (fixed): `ov_audio` 1 goes to 0 when TX is down with no burst running (text waiting or not), and `ov_cancel(false)` resets 1 to 0. Case B.
- Next: item 2 (block encode ahead in Poll).

# tune-swr-accum: repeated short TUNE presses into a bad load (22 Dec 2026)

Branch `tune-swr-accum` (#324), on #208's approved head 1155b5d1, which already holds #232's 26281db6. Then branch `tune-swr-accum-2`, on #324's head ae1678ed7, for the owner's yes to question 99. No radio, no key-up.

## Question
Known issue 12 (#320's list): "Short TUNE presses repeated in a row don't add up to an SWR trip while the 2 s TUNE hold is on (from a code read of #208, not run)."

## Answer (tune-swr-accum, test only)
- Above the tune limit (SWR 10), and with no SWR reading, a run of short presses trips: #208's tune-fix-2 (0fbebe652) carries the hold's high-SWR time across TUNE key-ups with #232's rule.
- Between the SWR threshold (3) and the tune limit (10), short presses never tripped: each press got a fresh 2 s hold, as #208's test "eight 1.5 s TUNE key-ups at SWR 8 ... no trip" pinned.
- b6b357caf adds `test_tune_taps`: TUNE pressed 0.3 s every 0.5 s at SWR 14, 11 and unknown (NaN) trips, in keyed time at most twice one long press's plus 0.3 s.

## The change (tune-swr-accum-2, the owner's yes to question 99; reworked by fix-329)
The 2 s hold of plain TUNE at the lowest step (the panel's long-DOT carrier, `pmr171_uikeys_glue.c` near line 838) is no longer the first 2 s of each key-up only. In `txprotect`:
- each SWR result over the threshold (or unknown) adds its share of keyed time to a sliding window, under the forward floor too (the safe side);
- the hold lasts while the window holds no more than the budget, and at most the key-up's first budget ms (as #208 bounds it);
- past the budget in the window, the next result over the threshold with forward power over the floor trips;
- nothing gives time back sooner than the window drops it: not a match, not unkeyed time. A slot of the window drops when its newest time is a window old, so older time in that slot stays up to 1 s longer (the safe side);
- the budget and the window are in the PMR-171 row of the model table, `swr_tune_hold_ms` = `TXPR_TUNE_HOLD_MS` (2000) and `swr_tune_win_ms` = `TXPR_TUNE_WIN_MS` (10000), so the owner can change them (a budget of 0: no hold);
- during the hold, only a result under the threshold takes time off the normal SWR time (review-329, 2).
Our own tuner's tune (`swr_tune`) keeps its own limit and counts, unchanged. Normal key-ups keep #232's rule; its tests are untouched.

Which tunes get the hold (corrects the earlier "front-panel, CAT and link tunes all get it"): only plain TUNE, `ts.tune` set with our tuner not tuning. The CAT TUNE command (`pmr171_cat_glue.c:584`) and the panel's TUNE keys (`pmr171_uikeys_glue.c:956-957`) call `Pmr171Tuner_Key`, which starts our own tuner's tune (`swr_tune`, the `tune_count` path). The sweep keys `ts.tune` under `swr_scan` (no trip during the scan). `git grep` finds no link caller of `RadioManagement_Tune(true)`.

Known issue 12 in #320's list is fixed by this branch: a run of short presses into SWR 3 to 10 now trips. #320 is not edited here.

## Commits
- 464b2ee9b tests first; ea5dd0714 and 2707e6a4f the first rule (#232's half-speed give-back), which review-329 found never trips at about a third of the time keyed.
- 8b07a5c88 (fix-329) tests first, with the row's two fields. On it test_txprotect failed 24 checks: the window's runs, the 4 s and 7 s gaps, the matched presses, one result in three over, and SWR 4 during the hold taking SWR time off.
- c116526cc (fix-329) the window. test_txprotect: ok, 0 failed.

## How each review point is covered (fix-329)
- review-329, 1 and 4: presses of 0.3 s on / 0.7 s off, 0.3/1.2, 0.5/2.0 and 0.3/0.9 at SWR 3.1, 8 and 12 each trip, in the press that takes the window over 2 s (`test_tune_window`). 3.1, not 3: a reading of 3.0 is not over a threshold of 3.
- review-329, 3, and Aram's review of #329 (one result in three over kept the hold for the whole key-up): the hold ends at the key-up's 2 s, and a match gives nothing back. Readings 9, 1.3, 1.3 by turns trip by 2650 ms (review-329 gives about 2.6 s on the base); one result in three at SWR 3.1, 4, 6 and 9.9 trips within 7 s.
- review-329, 2: SWR 4 during the hold leaves the SWR time as it is; 1.3 takes time off.
- review-329, 5: the paragraph above. review-329, 6: the re-key check now says no hold is left and the first result trips (n == 1).

## Tests changed (the owner's yes to question 99 changes #208's behaviour)
- `test_tune_hold`: a re-key at once after the hold trips at its first result; 4 s unkeyed gives nothing back (the trip), 10 s gives a full hold.
- `test_tune_hold_keyups`: "eight 1.5 s TUNE key-ups at SWR 8, no trip" becomes: they trip at the 2nd key-up.
- `test_tune_hold_accum` (this branch's own): one long press at SWR 8 and 4 trips after the hold; taps and 1.5 s presses trip. Changed by fix-329, since a match no longer gives time back: a search 5.3 s after a press matched at 1.8 s now trips (it got its hold back before), and one 10.3 s after gets its hold; "twenty presses each matched after 0.5 s, no trip" becomes twenty matched after 0.3 s, 2 s apart (at most 1.75 s in any 10 s): no trip, and those matched after 0.5 s, 1.8 s apart: the trip. The 4 s gap now trips; 10 s gives the hold back, 7 s does not.
- New `test_tune_window`: the row's fields, the duty runs, one result in three, the hold leaving the SWR time.
- Every other test unchanged, `test_tune_taps` included.

## Checks on c116526cc
test_txprotect ok 0 failed; test_txpforce, test_rtsrule, test_hop (77), test_hopsync (56), test_hoprun (16), test_meters_glue, test_tune_glue, test_banddrive, test_bandfollow, test_keygate_glue (23), test_pttwait, test_swrsweep (315), test_tuner (1412), test_txchain (117 pairs), test_txmove, test_txrefuse, test_uikeys (11124): 0 failed. `txpr_t` and `txpr_board_t` changed; every test binary that includes txprotect.h, directly or through hop.h, swrsweep.h, tuner.h or txrefuse.h, built. Full host suite: not run (the merge-check queue runs it). Firmware build: queued in the coordinator's build queue, result not known here.

## Defaults chosen
- Budget 2 s in a 10 s window (the brief's figures), in the row. The window is kept in 11 slots of 1 s; a slot drops 10 s after its newest time.
- Past the budget the next timed result over the threshold trips at once, rather than handing over to the weighted trip (a long press at SWR 8 trips at its first result once the window holds more than 2 s; the time is not printed).
- A result under the forward floor fills the window (the safe side) but does not trip it alone; the normal count still takes it.
- For the owner: a match gives nothing back, so presses that each match after 0.5 s, 1.8 s apart, trip (over 2 s in 10 s). Whether that is what question 99 meant is the owner's call.

## Why a new branch
Aram approved #324 at ae1678ed7 (checked by the API before pushing). The brief does not say this change is worth that approval, so it went on `tune-swr-accum-2` (draft pull request based on `tune-swr-accum`), and #324's body and head are untouched. Folding it into #324 (a fast-forward of `tune-swr-accum` to this branch) dismisses Aram's approval: the coordinator's call.

## Next
The firmware build's result (queued by fix-329); the coordinator chooses between this draft and a push to #324; then #320's known issue 12 can be marked fixed. The change is tested on the host only; whether to try TUNE into a mismatched load on the radio is the owner's call.

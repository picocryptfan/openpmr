# tune-split: in split, a tune checks, tunes and saves for the TX frequency

Brief: `tune-split` (19 Dec 2026). Branch `tune-split`, made from `autotune-run` at 1b485efd. Fix: 78fb18f1.

## The claim, checked (at 1b485efd)
- `Pmr171Tuner_Tick` took `hz = df.tune_new` (pmr171_tuner_glue.c:282). In RX in split that is the RX VFO's dial (radio_management.c:1424, `SwitchTxRx` loads the RX VFO at the unkey).
- A tune starts only in RX (the auto trigger's `auto_pend` and TUNE's `start_req` both lead to `pend_start` in the RX branch), and calls `tun_start(&tn, hz)` (:293). `tun_start` (tuner.c:512) runs the TX check on `hz` (`port.check`, the glue's `check`: `Pmr171TxPolicy_CheckTx(hz, ...)`, :169-173), sets the tune's band from it, clears that band's match, and the result is stored to that band and written by `save_record`.
- The match recalled in RX (:345-349) and long TUNE's choice between recall and tune (`tun_key(..., df.tune_new)`, :232) also used the RX dial.
- The key-up itself (`RadioManagement_Tune` through `SwitchTxRx`) keys on the TX VFO in split (:1421).
- Not in split: `df.tune_new` is the dial in RX and in TX, so all of these agree.
- So the claim holds. One note: no build defines `PMR171_TUNER_RELAYS` today (git grep), so no firmware built now starts a tune (`TUN_RELAYS_ON` 0: "Tune held off"). The wrong frequency was in the recall (state only) and would have reached the TX check once the relays go on.

## The fix (78fb18f1)
- The glue takes the tune's frequency from `RadioManagement_GetTXDialFrequency()`, the source `Pmr171TxProtect_Tick` uses for the TX checks (pmr171_txprotect_glue.c:149): in RX in split, the TX VFO's dial for the current band; otherwise `df.tune_new`, as before. Changed in `Pmr171Tuner_Tick` (the TX check, the tune's band, the saved match, the recall in RX, the auto trigger's band in TX, which is `df.tune_new` there anyway) and `Pmr171Tuner_Key` (long TUNE's recall-or-tune choice).
- Not in split: the function returns `df.tune_new`, so nothing changes. `Pmr171Tuner_SimState` (panelsim) is left on `df.tune_new`.
- No TX range or TX lock rule changed: the tune is checked by the same `Pmr171TxPolicy_CheckTx`, now on the frequency the carrier keys on.

## Tests
- New: `test_tuner_glue` (firmware/test/test_tuner_glue.c, stubs in firmware/test/tunerglue_stub/, Makefile target and `make test` line). It builds the real glue with `PMR171_TUNER_RELAYS` on against stubs, with `RadioManagement_GetTXDialFrequency` and `RadioManagement_Tune` behaving as radio_management.c does in split.
- Checks, with RX at 7.1 MHz (40 m) and TX at 14.2 MHz (20 m) in split:
  - TUNE, with TX Lock refusing 14.2 MHz: every TX check is on 14.2 MHz, the tune is refused, no key-up.
  - TUNE, allowed: every TX check and the key-up on 14.2 MHz; the tune's band is 20 m; it finds a match, which is saved to 20 m's record; 40 m's stored match stays as it was.
  - Long TUNE with a stored match on 20 m: recalls it (no carrier).
  - Tuner switched on: 20 m's match is recalled.
  - Auto: the trigger counts in TX, then the tune after the unkey checks 14.2 MHz; refused there, no key-up.
  - Without split: the dial is checked, refused or tuned on 40 m, and 40 m's match is recalled.
- With the fix undone (the glue at 1b485efd, built with `make -B TUNG_SRC=<copy>`): 11 of 31 checks fail. With only :282 undone: 10 fail. With only :232 undone: 7 fail. Every split check above fails at least once; the no-split checks pass in all three.
- On 78fb18f1: test_tuner_glue 31 checks, 0 failed; test_tuner 957 checks, 0 failed. No full suite run (brief).

## Builds
- On 78fb18f1, through `tools/build-uhsdr.sh` (no merge check running): `firmware-pmr171` rc=0, 120 s, warnings=36, errors=0; `firmware-pmr171-rx` rc=0, 114 s, warnings=36, errors=0; every post-link check printed ok. The warning count was not compared with the base.

## Next
- Coordinator: review, then merge after `autotune-run` (#168) and `autotune-default` (#135), which this branch stacks on.

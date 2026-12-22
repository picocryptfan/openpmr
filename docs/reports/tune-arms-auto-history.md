# tune-arms-auto: earlier rounds

Moved from `docs/reports/tune-arms-auto.md` on 22 Dec 2026 to keep it within 80 lines.

## TX integration review 2: M1 and L3 (refusal-ends-tune, 22 Dec 2026)

- M1 confirmed: in P_KEY the engine waits up to TUN_PREP_MAX_MS (1 s) for TX while the glue asks
  RadioManagement_Tune(true) every tick, so a refusal that clears within 1 s (FM closed by the first ask,
  hop turned off) keyed the tune late. 2533b7b92: a refused key-up (TX not up after the ask, any reason) ends
  the tune at the next tick (tun_in_t.key_refused, TUN_RES_UNKEYED, no new end code); the user presses again.
  Test 43b5ab36b (test_tuner_glue): failed on 845499568 (asked 1, keyed 2), passes on 2533b7b92.
- test_tuner_glue did not build on this branch (b0142710): auto_source_held and relay-rest-hf outgrew its
  stubs. 845499568 adds them (stubs only).
- L3: a voice keyer clip (Pmr171Keyer_Holding) now never starts an auto tune (2533b7b92). Test 43b5ab36b
  (test_tune_glue) did not build before it (its keyer stub unused, -Werror), passes after. The Bluetooth mic
  and the link were held already: CatDriver_CatPttActive returns true for both (pmr171_cat_glue.c:896).
  Whether the operator's own Bluetooth mic should be held is not decided here.

## Aram's review at 140222183 (22 Dec 2026)

- Point 1: TX up and not the tune's (`tx && !ts.tune`: the dit paddle, an FT8, APRS or keyer hold, USB VOX) ends a
  pending tune ("Tune stopped") or a running one (TUN_RES_PTT), so Tune(true) never takes that TX over; the dit
  line is in .ptt (3ac2ba6de). Tests 4dbc2ae2e (test_tuner_glue, through the tick): 4 failed on 4dbc2ae2e, 0 on
  3ac2ba6de. The tune's own unkey sets RX and ts.tune in one call, so its gaps don't read as another TX.
- Point 3: panelsim builds the tuner glue (mainbuild.py:24): stubs for Pmr171Keyer_Holding, Board_DitLinePressed
  (ae4dd8741) and Pmr171TxSwitch_Ran (7a85add7d: the stall guard's, not on master, reached through
  txswitch_glue.h). panelsim (mainbuild.py --relays) on 7a85add7d: both elfs built; on ae4dd8741 its link failed on Pmr171TxSwitch_Ran.
- Point 5: the gate's comment in radio_management.c no longer says the tune asks again (3ac2ba6de).
- Not changed, open: point 2 (latch tx_by, allow only LINE/PADDLE), point 4's other tick tests (a held key-up
  with high SWR, a hold mid key-up; reset() turns auto off), point 6 (the armed state persists; the T icon),
  point 7 (the Bluetooth mic), point 9 (a computer on the mic jack counts as the operator).
- Tests on 7a85add7d: test_tuner_glue 82 checks, test_tuner 1428, test_keygate_glue 23, test_tune_glue: 0 failed.
- Firmware build on 7a85add7d (tools/build-uhsdr.sh firmware-pmr171): rc=0, errors=0, warnings=36.

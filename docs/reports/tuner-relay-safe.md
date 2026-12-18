# Tuner relay safety: Aram's review of 7f60b680 (fix-104-1)

PR #104, branch `tuner-relay-safe`. Code commit e0d68d06, on 2a0ca5aa (the coordinator's build fix). The relays stay off (`TUN_RELAYS_ON` 0) until this is in.

## Each point

1. Build: `rly_quiet()` before `tn`. Fixed by the coordinator in 2a0ca5aa, below `static tun_t tn;`. The firmware build of e0d68d06 is the check (Next).
2. The request doesn't stay set. `RadioManagement_HandlePttOnOff` (radio_management.c) now keeps `ts.ptt_req` while the tuner holds the key-up (`held`, from `Pmr171Tuner_KeyWaiting()`), so a held PTT, VOX, CAT, a key or an app keys once the relays are quiet. `Request_TxOff` still clears it (VOX, CAT release). The mic's PTT (`tx_by == TXSW_BY_LINE`) let go during the wait drops it. The wait has a limit, `tun_key_wait_ms()`: 2 x 20 relays x 10 ms + the settle (30 ms) + 200 ms spare, 630 ms by default. Past it `RadioManagement_TunerHoldsKeyUp` refuses with a new reason, `TXR_TUNER_WAIT` ("TX off: tuner relays busy", wire 62), clears the request and drops CAT's PTT, so CAT's keyed state matches the radio. A TUNE press during the wait (one call, nothing repeats it) is refused at once with that reason; the tuner's own key-up (`Pmr171Tuner_Busy()`) asks again by itself. Other key-ups: FT8 and JS8 wait on `.pending = ts.ptt_req` (pmr171_ft8_glue.c:327, pmr171_js8_glue.c:398); APRS gives up after `APRS_KEY_MS` 1000 ms (pmr171_aprs_glue.c:62), CW text after `CT_WAIT_MS` 1500 ms (pmr171_cwtext_glue.c:28), Olivia after `OV_WAIT_MS` 1500 ms (pmr171_olivia_glue.c:187): all longer than the 630 ms limit, so the tuner's refusal comes first and is the reason the record shows. The paddle (cw_gen.c:625) and the app's PTT go through `Request_TxOn` and the same kept request.
3. A match about to change. `tun_recall_due()` (firmware/tuner) is the tick's own recall test (tuner on or off, a new band, a recall asked, a dial move to another stored match); the tick and the key-up gate both call it (`recall_due()` in the glue), so CAT's band and PTT in one pass wait for the new match.
4. Blocked for good. `tun_rly_done()` counts failed writes in a row; after `TUN_RLY_TRIES` (3) every relay goes to the bypass (`TUN_RLY_FALLBACK`); if that fails too the planner stops (`TUN_RLY_DEAD`): no coil driven, nothing to move, so no key-up waits on it. A pulse that fails between releases that go out is still counted. The glue counts a step with no started expander as a failed write (it returned early before). The screen says it once ("Tuner relay failed: bypass" / "Tuner relays failed: off"), the status shows "Relay fault", and tunes, recalls and the auto tune are refused or stopped.
5. SWR sweep. `tun_recall_due()` is 0 during a sweep, so its dial moves recall nothing and its key-ups aren't held back.
6. A failed release counted as released. A release that fails keeps `hold` set: the coil is released again on the next step and the settle starts only from a release that went out.

## Tests (on e0d68d06)

test_tuner 1048 checks 0 failed; test_tune ok; test_txprotect ok; test_txrefuse ok; test_txchain 0 failed; new test_pttwait 0 failed.

- Point 6: the three new release checks fail against the old `tun_rly_done` (run with only that hunk taken out: 3 failed).
- Point 2: test_pttwait cuts `RadioManagement_TunerHoldsKeyUp` and the request block out of radio_management.c. Against 2a0ca5aa's file the build stops: the request's text isn't there.
- Points 3, 4 and the gate: new functions; their checks are in test_tuner.

Not run: panelsim (no stub changed), the full host suite (merge-check queue only).

## Defaults chosen

The 630 ms limit, `TUN_KEY_GAP_MS` 200 ms (a wait not asked about that long ended: the next ask starts a new one), `TUN_RLY_TRIES` 3, wire 62.

## Docs

docs/protocol.md gains reason 62.

## Next

Firmware build of e0d68d06 (pid and log in the hand-back). Then Aram's re-review.

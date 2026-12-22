# trip-push: every TX protection trip reported to the app when it happens (issue #155)

## Findings

1. Before the fix only TXPR_WATT_HIGH reached the links at the trip (`pmr171_txprotect_glue.c` trip branch,
   `Pmr171TxRefuse_Note(TXR_WATT_HIGH)`). Confidence: high (read the branch; the test below shows it).
2. No new codes were needed: PTT_STATE's third byte already has 33-47 for every `txpr_reason_t` (`txr_wire`,
   32 + reason), and the web app names them all (`web/oproto.js` TX_CHECKS_MORE 33-47). The Python app
   (`pmr171/pmr171/oproto.py`) only decodes the fields. Codes of the keyed trips: 33 SWR, 34 TX timer, 35 PA too
   hot, 40 PA temperature unknown, 43 audio clock stopped, 44 no SWR reading, 47 watt (pinned in the test).
3. The refusal glue's quiet time (1 s) would have kept a trip from listening links when a refusal with the same
   reason was told just before; a trip now always tells.

## Test before the fix (07a03880)

`firmware/test/test_txrefuse_glue.c` (new, `make -C firmware run-txrglue`): the real `pmr171_txrefuse_glue.c` and
the protection glue's trip branch, cut from `pmr171_txprotect_glue.c` by awk (the rule checks the cut found it).
Per keyed trip: pushed once, code = 32 + reason, listeners told, no second push, no screen text from the refusal
glue, trip count +1, `pmr171_txr_count`/`_last` moved for the watt trip only. Plus a trip 200 ms after a refusal
with the same reason, and a repeated refusal staying quiet. On 07a03880: 45 checks, 19 failed (the six non-watt
trips, three checks each, and the trip after a refusal). Watt passed.

## Fix (c89d7aac)

- `pmr171_txrefuse_glue.c/.h`: `Pmr171TxRefuse_Trip(txpr_reason)`. The watt trip goes through
  `Pmr171TxRefuse_Note` as before (counted); the others set the pending reason only, so `pmr171_txr_count` and
  `pmr171_txr_last` keep their meaning (refusals and the watt trip). A `fresh` flag makes the next tick tell
  every link even within the quiet time.
- `pmr171_txprotect_glue.c`: the trip branch calls `Pmr171TxRefuse_Trip((uint8_t)out.tripped)` for every trip,
  beside the trip count (#154); the branch runs once per trip (the latch).
- ACALL (#154) unchanged: it reads `pmr171_txpr_trip_count` first, and `pmr171_txr_count` moves as before.
- Docs (223d8c3a): `docs/protocol.md`, PTT_STATE's third byte: every keyed trip is pushed, once, and a trip is
  pushed even within the refusal's quiet second.

## Checks on c89d7aac

- `test_txrefuse_glue`: 45 checks, 0 failed (19 failed before, above).
- `test_acall_glue`: 163 checks, 0 failed. `test_txrefuse`: ok. `test_txchain`: 15 checks alone, 102 pairs, 0 failed.
- `tools/build-uhsdr.sh firmware-pmr171`: not run. It waited on a merge check (autotune-default, started 01:59 UTC) from 02:04
  to 02:17 UTC; the call budget ran out first, so I stopped it (its process group checked empty). Still owed.
- Not run: the full host suite (merge check's job), panelsim (it builds neither glue changed here), txtick (no such
  target in `firmware/Makefile`).

## Notes

- The Makefile edit was refused once by the permission check (a heredoc holding $< and $@, deleting nothing); redone with Edit.
- Not known: the radio's behaviour; no radio was used. A bench check: key into a short TX timer with a link open
  and see PTT_STATE off, reason 1, 34 arrive once.
Branch `trip-push` from `acall-trip` 7e29b794 (#154); pull request #157 (draft, base `acall-trip`).

## fix-157: review-157's two Lows

1. A Note could replace a trip (3febd3af). The trip shared the one `pending` slot with refusals, so a
   `Pmr171TxRefuse_Note` between the trip and that pass's tick dropped the trip's push. Can a Note run in an
   interrupt? Yes, in one build: with `PMR171_RX_ONLY`, `RadioManagement_Request_TxOn` notes `TXR_RX_ONLY`, and
   `cw_gen.c:625` calls it from the I2S callback (`CwGen_Process`, `audio_driver.c:3031`); the comment at
   `radio_management.c:2166-2168` says so. In the normal build, `Request_TxOn` notes nothing from an interrupt
   (`FmRefuse` runs only with IPSR 0). The other Note calls sit in `FmRefuse`, `Pmr171TxRecheck` and `SwitchTxRx`,
   whose callers are main-loop ticks and polls by their names; not traced further. Fix: the trip has a slot of
   its own (`tripped`); the tick drains both with interrupts off, pushes the trip first (always told), then the
   refusal under its quiet time. The watt trip still counts and sets `pmr171_txr_last`, now without the slot.
   Test before the fix: `test_txrefuse_glue`'s new case (a trip, then a Note, one tick) failed on 03c40146's glue,
   "pushed 1, first code 51 (want 2 pushes, 34 then 51)", 1 of 47 failed.
2. `docs/protocol.md` §3 (19f45f80): the push is at most once per trip; a full link buffer drops it and nothing
   retries.

Checks on 3febd3af: test_txrefuse_glue 47 checks, 0 failed; test_txrefuse ok; test_acall_glue 163 checks, 0 failed;
test_txchain 15 alone, 102 pairs, 0 failed. `tools/build-uhsdr.sh firmware-pmr171` on ab588170 (same code as
3febd3af), run once no merge check ran (02:26 UTC): rc=0, errors=0, warnings=36 (none in the txrefuse glue), its
layout, legacy, EEPROM, NOR and bool order checks ok.
Next: the coordinator's merge check and review of #157.

# acall-trip: does ACALL see every TX protection trip?

Brief: `~/.local/state/openpmr/briefs/acall-trip.md`. Branch `acall-trip`, from origin/master 3c85c3cc. No radio.

## Findings

1. Trips that can fire while keyed (`firmware/txprotect/txprotect.c` :130-177, `out->tripped`): TXPR_NO_CLOCK,
   TXPR_HIGH_TEMP, TXPR_NO_TEMP, TXPR_NO_SWR, TXPR_VSWR_HIGH, TXPR_WATT_HIGH, TXPR_TOT (the TX timer). The other
   reasons (voltage, model, band, setting, TX switching values) only refuse a key-up. `out->unkey` with no model row
   (`!b`) unkeys without a trip reason. Confidence: high (read the tick).
2. Only TXPR_WATT_HIGH moves `pmr171_txr_count` at the trip (`pmr171_txprotect_glue.c` :204-208, `Pmr171TxRefuse_Note`).
   The six others move it only if a key-up is asked and refused while the trip's latch holds (`radio_management.c` :1556).
   Confidence: high (every `Pmr171TxRefuse_Note` caller grepped).
3. So during an ACALL run, a TX timer, SWR, temperature, clock or SWR-watchdog trip takes TX down under the TEXT sender,
   whose tick notes a drop (`pmr171_cwtext_glue.c` :105-109), and ACALL ends as ACL_E_DROP with no reason shown,
   not as ACL_E_TXTIMER or ACL_E_TRIP. Whether a refused key-up can come first on the radio (it would then report the trip)
   is not known: it would need ACALL's poll to see the send as done before the drop, a timing only the radio shows.
4. Other users of `pmr171_txr_count`: `pmr171_txrefuse_glue.c` (counts, for SWD), `pmr171_acall_glue.c`, and the
   stubs in `tools/panelsim/main/stubs.c` and `firmware/test/test_acall_glue.c`. Nothing else reads it.

## Tests before any fix

`firmware/test/test_acall_glue.c`, new block "acall-trip": one run per keyed trip, the trip modelled as the glue takes it
(TX down, the sender's drop; the watt trip's refusal note). Run on the test commit: 127 checks, 12 failed.
Pass: TXPR_WATT_HIGH (ends ACL_E_TRIP, its text). Fail: TOT, VSWR_HIGH, HIGH_TEMP, NO_TEMP, NO_CLOCK, NO_SWR, each ended
as ACL_E_DROP (9) with no note (two checks each). TX ends in every case (the sender's queue cleared once).

## Fix (4d6c3ee1)

- `pmr171_txprotect_glue.c/.h`: `pmr171_txpr_trip_count` and `pmr171_txpr_trip_last` (the txpr_reason_t), set once per
  trip where the tick handles `out.tripped` (the latch is set once per trip, so it counts each trip once).
- `pmr171_acall_glue.c`: `send()` stores the trip count beside `txr_at`; the poll ends the run when either count moved,
  the reason taken from the trip when the trip count moved (txr_from_txpr), else from `pmr171_txr_last` as before.
  TXR_TOT ends as ACL_E_TXTIMER, the rest as ACL_E_TRIP, the reason's text as the note.
- `pmr171_txr_count` is unchanged: same writer, same meaning. `tools/panelsim/main/stubs.c` defines the two new
  counters, as it does `pmr171_txr_count` (panelsim builds the ACALL glue, not the protection glue).
- The test's trip model now counts the trip too, as the glue does after the fix. Its run on 4d6c3ee1: 127 checks, 0 failed.

## Checks on 4d6c3ee1

- `build/test_acall_glue`: 127 checks, 0 failed (before the fix, on 604430ff: 12 failed, above).
- `tools/build-uhsdr.sh firmware-pmr171`: rc=0, errors=0, warnings=36, none in the changed files; flash guard 59 checks, 0 failed.
- Not run: panelsim (heavy; its change is two variable definitions), the full host suite (merge check's job).

## Notes

- 604430ff put the report's first version in the same commit as the test; docs should have gone in a commit of their own.
- Not known: whether the radio ever reported these trips right before the fix through a refused key-up landing first
  (finding 3). The bench would show it with an ACALL run and a short TOT; no radio was used here.

## Pull request

Draft #154. It touches a CODEOWNERS path (`pmr171_tx*_glue.*`), so it needs the other maintainer's approval.

## Review-154 follow-up (fix-154-tests)

- Low 1, 2f63d2a2: `tools/txtick/check.py` pins the two trip stores in `Pmr171TxProtect_Tick` (each once, inside
  `if (out.tripped != TXPR_OK)`, under settled conditions, no top-level return before them); 7 new pytest rows.
  With the two lines deleted from the glue, txtick fails ("0 stores") and 19 of 53 rows fail; restored after.
- Low 2, e0d42263: test_acall_glue gains 6 rows for the poll's refusal path (TX lock, SWR, TX timer refused alone;
  three refusals beside a trip take the trip's reason). With line 284's `pmr171_txr_last` read replaced by TXR_NONE:
  163 checks, 4 failed; restored: 0 failed.
- 35018214 merges origin/master (11 commits, no conflicts). On it: test_acall_glue 163 checks, 0 failed;
  test_txprotect ok, 0 failed; txtick ok; pytest tools/txtick 53 passed; build-uhsdr.sh firmware-pmr171: firmware-pmr171 rc=0 138s warnings=36 errors=0.

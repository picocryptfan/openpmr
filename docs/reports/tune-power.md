# tune-power: tune at the band's readable step, relays moved only while unkeyed (17 Dec 2026)

Brief `~/.local/state/openpmr/briefs/tune-power.md` (the owner's yes, 17 Dec 2026, about 21:50 UTC). Branch `tune-power`, from `origin/relays-on` (PR #113, holding #104's driver fixes): the pull request contains #113.

## What changed (commit 2174fce5)
- Power. `tun_layout_t.tune_step[TUN_BANDS]` and `tun_tune_step()` (`firmware/tuner/tuner.c`): per band, the lowest step whose forward reading on our meter (`pmr171_txlast`, the bracketed figures) was 0.25 W (`TUN_MIN_CALC_W`) or more in `docs/reports/power-steps-16dec.md`: 160 m 8 (0.32 W), 80 m 9 (0.32), 40 m 14 (0.29), 20 m 14 (0.34), 17 m 13 (0.40). No data for 60, 30, 15, 12, 10, 6 and 4 m: those keep the lowest step (step 1), as before. The glue (`level_for`) sets `ts.tune_power_level` to that step's level (`PMR171_POWER_STEPS - step`), and only when the radio is in steps; on UHSDR's levels it stays `RadioManagement_PowerLevelMin()`. The engine's power check (`power_is_lowest`, name kept) now compares with that level.
- Relays. Before: a new set was switched in with the carrier on (`rly_step` allowed while keyed at the lowest step; the engine went straight to `P_SETTLE`). Now: each new set goes through `rekey()`: key off in the same tick the relays go out, `P_PREP` (the TX policy asked again), `P_KEY`, settle, dwell. The glue's `rly_step(!tx)` never pulses in TX, a tune's key-up included; it keys only once `rly_quiet()` (no relay to move, the settle since the last release). A set equal to the one in stays keyed.
- Time limit: the engine now ends the tune at `time_limit_ms` of the tune's whole time (`run_ms`, keyed or not) as well as at TOT's cap on the keyed time. Only tighter: without it the unkeyed gaps would let the glue's wall stop (limit + 3 s) end the tune first, as "Tune: time limit" with bypass, losing the best set.

## Table or ramp: the table
- The engine ends a tune on any unread dwell (#68's rule, "no carrier for nothing"); a ramp needs unread key-ups by design, against that rule.
- A ramp's cap must come from data, and the data cover the same five bands the table covers; elsewhere a ramp would need a cap not measured. The owner's words name a fixed step (40 m: step 14), which the table gives.
- Cost: the margins over 0.25 W are small (40 m 0.29 W) and were measured into a matched antenna; a tune into a mismatch, or a supply sag (the 16 Dec report saw 12.4-12.7 V keyed), may read under 0.25 W and end the tune "no reading", as today at step 1. Not tested on the radio.

## How long a tune takes now (from the code's timings; 10 ms ticks)
- Per relay moved: a pulse tick and a release tick, 20 ms (`tun_rly_step`). After the last release: 30 ms quiet (`TUN_SETTLE_DEFAULT_MS`) before the key-up, then 1 tick for the engine to see TX, 30 ms settle, then the dwell: at least 20 ms and two meter readings (the first dropped), at most 270 ms (`TUN_READ_WAIT_MS`).
- One reading after a move: 2n x 10 + 70 ms + the dwell (n relays moved; the key-up at 2n x 10 + 30 ms), against 2n x 10 + 30 ms + the dwell before: 40 ms more per reading, plus the TX/RX switch's own time, which is not measured. The meter's reading interval is not checked here, so the dwell's length in ms is not known.
- The tuner test's simulator (one reading per tick) needs 95 readings on average, 160 at most, for a matchable load. A tune still ends at the step limit (160) or the time limit (20 s default), whichever comes first.

## Protections
All stay on: the SWR trip and every txprotect trip or refusal (`tripped`), PTT, the stop key, the TX policy before each key-up (now each re-key too), TOT on the keyed time, the power check. One change of effect: a txprotect fold-back to the lowest step now ends the tune (power not the tune's step) instead of carrying on at step 1.

## Tests
- `firmware/test/test_tuner.c`: `test_tune_power` (13 frequencies and no tuner) and, in the 85-load simulator loop, "relays move only unkeyed" (no output asks for a relay move with the key on) and "a key-up per reading at most". With the old engine (in a copy: `rekey` back to `P_SETTLE`, `tun_tune_step` returning 1) 82 of 1239 checks failed: 77 "relays move only unkeyed", 5 "tune step".
- Two fixtures moved, no assertion changed: the round 2 event tick (`2 * per + per / 2` to `2 * (per + 1) + per / 2`) and the stops' tick (7 to 8). A reading after a move now takes one more keyed tick (the re-key), so the old ticks fell on a re-key, where an unkey is not yet a fault. Both pass on the old engine too. The coordinator may want to review these two.
- On 2174fce5: `test_tuner` 1239 checks, 0 failed (again on 416b76ef, docs only since). `tools/build-uhsdr.sh firmware-pmr171`: built, flash guard 59 checks 0 failed, layout, EEPROM, NOR, pins and bool-order checks and their negative tests passed. Panelsim tuner scenes: not run (call budget); owed.

## Findings (not changed)
- The glue's wall stop (`time_limit_ms + 3000`) counts relay busy time; the engine does not (dt 0 while busy). A tune moving many relays can still be stopped by the wall first, as before this change.
- Whether RF has fallen to zero by the next tick's relay pulse after `RadioManagement_Tune(false)` is not measured; `txrx_mode` is RX when the call returns.

## Next
- Owed: panelsim tuner scenes, `timeout 1500 python3 -I ~/.cache/openpmr-jobs/relays-on-2/run-scenes.py ~/Work/pmr171-wt/tune-power`, while no merge check runs. Then the radio: a tune at 40 m keys at step 14, relays click only between key-ups.

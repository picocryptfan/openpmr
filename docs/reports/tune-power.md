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
All stay on (the SWR trip only over its tune limit since fix-133-tune, below): every txprotect trip or refusal (`tripped`), PTT, the stop key, the TX policy before each key-up (now each re-key too), TOT on the keyed time, the power check. One change of effect: a txprotect fold-back to the lowest step now ends the tune (power not the tune's step) instead of carrying on at step 1.

## Tests
- `firmware/test/test_tuner.c`: `test_tune_power` (13 frequencies and no tuner) and, in the 85-load simulator loop, "relays move only unkeyed" (no output asks for a relay move with the key on) and "a key-up per reading at most". With the old engine (in a copy: `rekey` back to `P_SETTLE`, `tun_tune_step` returning 1) 82 of 1239 checks failed: 77 "relays move only unkeyed", 5 "tune step".
- Two fixtures moved, no assertion changed: the round 2 event tick (`2 * per + per / 2` to `2 * (per + 1) + per / 2`) and the stops' tick (7 to 8). A reading after a move now takes one more keyed tick (the re-key), so the old ticks fell on a re-key, where an unkey is not yet a fault. Both pass on the old engine too. The coordinator may want to review these two.
- On 2174fce5: `test_tuner` 1239 checks, 0 failed (again on 416b76ef, docs only since). `tools/build-uhsdr.sh firmware-pmr171`: built, flash guard 59 checks 0 failed, layout, EEPROM, NOR, pins and bool-order checks and their negative tests passed. Panelsim tuner scenes: not run (call budget); owed.

## fix-133-3: review-133-2's findings (19 Dec 2026)
- Done; the full section is in this file at 6b9ea276 (trimmed for length in fix-133-12).
## fix-133-4: review-133-2's L1 (19 Dec 2026, commits 5ecc5e56, 035ead07, 5bc0cc35)
- L1 fixed: while a tune ran, any key-up got the tune's SWR limit (10) and no SWR watchdog for up to about 1 s (P_PREP, P_KEY). New `txpr_in_t.tune_other`, set by the txprotect glue as `keyed && !ts.tune` (the tuner glue's own keyed is TX and ts.tune): such a key-up gets the user's SWR trip, the watchdog, the normal watt count and timer; the tune's three counts are kept, not reset or added to, ...
## fix-133-5: Aram's review of 4f2555d0 (19 Dec 2026)
- Point 1 (commit 26d7b8c0): during a tune, a result whose forward power is under 0.25 W (`TXPR_TUNE_FLOOR_W`, the tuner's `TUN_MIN_CALC_W`) neither adds to nor resets the tune's SWR and watt counts. Chosen over counting only the tuner's own results: it stays inside txprotect (no new glue input), and it keeps counting the results taken while a set settles, which are real power into the mismatch...
## fix-133-6: review-133-3's H1, M1 and Lows (19 Dec 2026, commits 33fc4728, 22662ac1)
- H1 (33fc4728): the factor checked: `trip_fwd_w` is the larger of the shown watts and 14.12 x the stock's (`firmware/meters/meters.c:248-252`, `METERS_LIMIT_X100` 1412 at `meters.h:78`); with Power meter scale unset the shown watts are the stock's (`meters.c:141`, the scale applied after), so `trip_fwd_w` is 14.12 x the shown. txprotect now gets the shown watts too (`txpr_in_t.shown_w`, the tu...
## Findings (not changed)
- The glue's wall stop (`time_limit_ms + 3000`) counts relay busy time; the engine does not (dt 0 while busy). A tune moving many relays can still be stopped by the wall first, as before this change.
## fix-133-10: no row in the band table tunes at step 1 (20 Dec 2026, commit 93513ed9)
- The owner's answer (20 Dec 2026): where the band table has no row, the tune runs at step 1 instead of being refused. `tun_start_check` no longer returns `TUN_RES_NO_STEP`; `tun_tune_step` already gave step 1 there, and the glue's `level_for` the lowest level. The TX policy (TX range, TX lock) is still asked first and again before each key-up; the tune's SWR limit of 10 and every protection ar...
## fix-133-11: the band table has no row, too little power (819921e5)
- Aram's review of #133 at e173f71c, point 2. Where the band table has no row (the tune keys at step 1), a dwell whose forward reading averages under `TUN_MIN_CALC_W` (0.25 W) ends the tune at once: `TUN_RES_LOW_POWER`, 19, "Too little power to tune" (24 characters; 18's text is 28), bypassed through `end_abort` as every abort, on the try path too. A dwell with no reading still ends as `TUN_RES...
## fix-133-12 (Aram's review at 819921e5; brief fix-133-12)
- e22078d6: master merged in (72 commits). One conflict, `docs/protocol.md`'s PTT_STATE reasons line (not the TUNER_STATE line the brief named): master's line kept, with this branch's reason 62 added after 61. test_tuner 1283/0 failed, test_tune_glue 0 failed on e22078d6.

## fix-133-13 (Aram's review at a74b47f1; 20 Dec 2026)
1. Frequency or band changed in a gap between a tune's key-ups (his point 1): the tune now ends, as he suggested, rather than re-reading the step. `tun_in_t` gains `hz`, the frequency a key-up would use; the glue passes `tx_hz()` in receive (0 while in TX), and `tun_tick` ends the tune with `TUN_RES_STOP` ("Tune stopped") when it differs from the tune's start, before the P_PREP policy check and the next key-up. Its step is a function of the frequency, so a changed step is covered too. No match is stored and the relays go to bypass, as for any stop. Test: test_tuner's "moved in a gap" (40 m to 80 m after the first key-up) failed on d8c6972c (a74b47f1 plus the field and the test): 954 key-up ticks after the change, the policy asked 159 more times; it passes on b5296a4e.
2. End reason 20 (point 2, commit d8c6972c): `TUNER_END_MAX` 20 in `oproto.py`; test_oproto.c sends and reads back 18 to 20 and refuses 21; the Python test's vectors and `vectors.json` regenerated (`tuner_state_end_top` now 20, `tuner_state_end` 21). The rule for `build/test_oproto` now lists `oproto/oproto.h`. A clean rebuild at a74b47f1 failed 2 checks (test_oproto.c:744 "tuner end 20" and bad payload vector 103). Why the last job saw 0 failed: the binary in `firmware/build` was dated 19 Dec 23:31 (machine time) and its rule did not list `oproto.h`, where 05ab032f raised the maximum, so make kept the old binary.
3. Not done (budget): his point 3 (the "Tuning, lowest power: TUNE stops" text in `tun_key_text`, and the tester guide's lines), point 4 (the Bypassed text's width, the panelsim check), point 5 (CHANGELOG's FM line, 2.5 kHz deviation only).
4. Firmware: `tools/build-uhsdr.sh firmware-pmr171` on b5296a4e: rc=0, 176 s, 36 warnings, 0 errors; flash guard 59 checks 0 failed; layout, EEPROM, pins, legacy and bool order checks ok (image fw-i40h7-pmr171.bin). Host tests from clean on b5296a4e: test_tuner 1294 checks 0 failed, test_tune_glue 0 failed, test_txprotect 0 failed, test_oproto 0 failed, test_meters 0 failures; pytest pmr171/tests/test_oproto.py 22 passed.

## fix-133-14 (Aram's review at a74b47f1, points 3 to 5; 20 Dec 2026)
1. Point 3 (commit 340900b2): holding TUNE now says the power, as the auto start does: "Tuning at tune step: TUNE stops", or "Tuning, lowest power: TUNE stops" where `level_for` gives the lowest (no measured step, or UHSDR's levels); the text is chosen in `Pmr171Tuner_Key`, and the engine's generic `tun_key_text` reads "Tuning: TUNE stops". Tester guide: on a band with no measured step the tuner tunes at step 1 and ends bypassed ("Too little power to tune") when the meter reads too little; holding TUNE recalls the band's stored match with no carrier, else starts a tune at the band's tune step. No test for the held-TUNE text: test_tune_glue does not cut out `Pmr171Tuner_Key` (budget).
2. Point 5 (340900b2): the CHANGELOG line says FM at 2.5 kHz deviation from 28 MHz (`txc_fm_hi`: `!in->fm_5k`), and that FM at 5 kHz deviation isn't refused by this check.
3. Point 4 not done: a merge check was running the whole job, so panelsim (a heavy run) waited. The longest reason by characters is "Bypassed: tune power not measured here" (38), then "Bypassed: too little power to tune" (34); neither rendered.
4. Firmware build and host tests not run on 340900b2: `tools/build-uhsdr.sh` waited on the merge check ("waiting: a merge check is running (at most 25 min)"), and the job's call budget ran out, so the run was stopped before its build or tests started.
5. Process: 340900b2 holds code and docs (tester guide, CHANGELOG) in one commit; already pushed, left as is.

## fix-133-15 (merge of master; 20 Dec 2026)
1. test_tune_glue failed to compile since 340900b2 (not 05ab032f or b5296a4e): it added a prototype of `level_for`, and the Makefile's awk cut from that line to the next `}`, which was `Pmr171Tuner_Key`'s body. 35c1b780 cuts only a line without `;` and checks for the definition's line.
2. Merge 6cda038b, 8 files in conflict, each resolved as below:
   - txprotect.h: both inputs (`shown_w`, the tune floor's; `swr_fwd_w`, master's SWR time floor) and both states (`tune_count`, `swr_dose_ms`).
   - txprotect.c row: master's 25, 1250 ms, 8, 250 mW, 6, then the branch's `swr_tune_max` 10.
   - txprotect.c watchdog: master's `gap`, with the branch's `tune_key` reset (master reset it in a tune through `swr_scan`).
   - txprotect.c scan and tune: the branch's tune count kept; the SWR time fades in the scan and in a tune, as on master, where `swr_scan` held the tune.
   - txprotect.c watt: master's vu-uncal pass, closed also while `swr_tune` (on master the tune was in `swr_scan`, which closed it); the branch's `tune_watt_count` and tune floor kept.
   - txprotect.c timer: master's pass time-out trip, then the branch's tune timer.
   - Glue: `Pmr171TxProtect_SwrResult(swr, fwd_w, fwd_x1_w, shown_w)` takes both: master's `trip_fwd_x1_w` (larger trim) for the SWR time, the branch's `pwr.fwd_x1_w` for the tune floor; the meters line, panelsim's stub and test_tune_glue follow.
   - test_txprotect.c: both sides' tests and calls; CHANGELOG: master's 25 W watt line, the branch's two tuner lines.
3. test_tune_glue after the merge (in 6cda038b): links txprotect.c (master's glue calls `txpr_lowest_step`), stubs `ts.power_level` and `Pmr171Meters_VuUncal`, and checks that both stock-watt readings are passed apart.
4. Tests from clean on 6cda038b: test_txprotect ok (0 failed), test_tuner 1294 checks 0 failed, test_tune_glue 0 failed, test_settings 6433173 checks 0 failed, test_fmapp ok, test_meters ok (0 failures), test_oproto 0 failed.
5. Point 4 still owed: a merge check was running, so panelsim waited.

## fix-133-16 (Aram's review of #133 at 31071126)

1. rlykeys: 33ce50b7. The scene compared long TUNE's text with the engine's "Tuning: TUNE stops"; it now wants the glue's "Tuning, lowest power: TUNE stops" (the sim has no measured step, so `level_for` gives the lowest). The "at tune step" variant is not drawn by any scene.
2. The "Bypassed" width: 7e93e903 (the walk, in the `set` scene), 9a6d9f3e (the texts). Not fitting: the row draws label, 8 px and value in 14 px bold at most 312 px (the value right-aligned, over the label when wider). "Bypassed: tune power not measured here" takes 438 px and "Bypassed: too little power to tune" 405, both past 312 (the label "Tuner state" takes the rest). Shortened in every copy: "Too little power to tune" is now "Low power" (tuner.c, test_tuner.c, oproto.h's comment, the tester guide, the CHANGELOG), and "Tune power not measured here" (never returned since fix-133-10) is "No tune step". The walk (`tuner_state_width_walk`, `set` scene) fails on these two ends past 312 px and lists every end's width in `build/panelsim/set.man`.
3. Still too wide, not changed (older texts, not this PR's, or also a spoken message): "Bypassed: no tune in FM from 28 MHz" (413 px; #191's, also test_tune_glue's `say`), "outside the tuner's range" (413), "no tuner on this model" (388), "TX not allowed here" (363), "protection tripped" (355), "bypass within limit" (363), "bad tuner setting" (346), "power not lowest" and "no forward power" (338), "radio left TX" (313). They overlap the label in the row. For the owner or Aram to decide: shorten them too, or let the row use the smaller font for the label.
4. Tests on 9a6d9f3e: panelsim 135/135 scenes pass (run 4, the whole set; 134/135 before, rlykeys the one that failed); test_tuner 1294 checks 0 failed; test_tune_glue 0 failed; test_oproto 0 failed (host builds in firmware/build, no merge check running).

## Next
The coordinator builds `tools/build-uhsdr.sh firmware-pmr171`; Aram re-reviews points 1 and 2 (the FM text and the older long texts in item 3 are open).

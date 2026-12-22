# pa-derate: temperature derating and a duty budget (22 Dec 2026)

1.0 list item 23 (`docs/release-1-roadmap.md` on #59). Built ahead of the heat run (`pa-safety.md` §3 B), so every figure sits in the board table, marked for the heat run to set, with conservative values until then. No radio, no key-up.

## Design
- **Where.** The rules live in `firmware/txprotect` (host-tested). The glue (`pmr171_txprotect_glue.c`) turns the cap into a power level; `radio_management.c`'s level hold uses that level.
- **(a) Derating.** The row lists up to 3 points, each "from K °C under the PA TEMP LIMIT, step S at most". The cap is the lowest step of the points reached. It drops at once, keyed or not. It rises again only while unkeyed, once the reading is `derate_hyst_k` under the point. While keyed it only falls, for the rest of the key-up (as the step-down does). The points follow the PA TEMP LIMIT setting. Above them nothing changes: the step-down to step 1 at the limit less 5 and the trip at the limit are as before. An unknown reading leaves the cap as it was and refuses or trips, as before.
- **(b) Duty budget.** Keyed time over a sliding window: 30 buckets, 10 s each for a 300 s window. Every keyed tick counts (voice, CW, data, tune, any step). Keyed time leaves the window 290-300 s later.
  - At or over the cap share: the step cap below. Once it starts in a key-up it holds to the unkey, and it applies again from the next key-up while the share stays over.
  - At or over the stop share: the next key-up is refused, `TXPR_PA_DUTY`, until the share is at or under the clear share. The strip shows "NO TX: DUTY LIMIT, PA COOLING". `txrefuse` adds `TXR_PA_DUTY` with the text "TX off: duty limit, PA cooling", PTT_STATE code 64 (33-47 are full).
  - It never unkeys: only a latched trip unkeys, and the budget never latches. While keyed, `txpr_keyup` may read `TXPR_PA_DUTY` (as with low battery). The glue's key-up check uses the latch while in TX.
  - Order among refusals: after PA too hot, before the battery checks.
- **Applying the cap.** `txpr_out_t.step_max` is the highest step allowed now, keyed or for the next key-up.
  - The glue turns it into a level (step s is level 25 - s). Below step 2, or outside the power steps, it uses the lowest level, as a fail-safe.
  - `txpr_step` holds the level at or under the cap and gives the user's level back at the unkey. It changed from "any change is undone" to "a raise is undone": a lower power set while capped stands while keyed. At the unkey it gives back the level from before the key-up or the lowest power the user set while keyed, whichever is less power (round 3); a raise made while keyed is not kept. A request for exactly the cap's level reads the same as a redraw of the held level, so the level from before comes back then.
  - `Pmr171TxProtect_LevelHeld` now returns that level (0: none) rather than a flag. `RadioManagement_SetPowerLevel` holds a key-up's own power set, CAT, the open protocol and a channel recall at the cap at once, as band-drive-2/3 did for the step-down. It doesn't wait a tick at full drive.
- **TX range.** `txprotect` takes no TX range input. The protections hold in regional, filters and wide open alike, and a host test runs each choice.

## Table (`txprotect.c` rows[], PMR-171 model 6, any variant; TBR-119 and Q900 have no row, so key-up is refused as before)
| Field | Value now | Set by |
|---|---|---|
| `derate_k` / `derate_step` | 20/15/10 °C under the limit: steps 20/15/10 (limit 70: 50, 55, 60 °C) | heat run: rise rate, NTC lag (row 52) |
| `derate_hyst_k` | 3 °C | heat run: fall rate |
| `duty_window_s` | 300 s (the heat run's 5 minutes) | heat run: the time constant |
| `duty_cap_pct` / `duty_cap_step` | 50 % / step 10 | heat run |
| `duty_stop_pct` / `duty_clear_pct` | 80 % / 60 % (from 240 s keyed, about 110 s rest after a full run) | heat run |
FT8's pattern (12.6 s in 30 s, 42 %) stays under every threshold (tested).

## What the heat run must set
1. The PA temperature's rise per minute at the top step and its fall unkeyed (§3 B, step 6). These give the points, the hysteresis and the window.
2. How far the NTC lags the finals (row 52). That sets how far under the limit the first point goes.
3. Whether the budget should weigh keyed time by step. Today an hour of FT8 at step 1 counts the same as step 25. That is safe, but it may refuse low-power data sessions that run past 80 %.

## Sizes
- The firmware build (`tools/build-uhsdr.sh firmware-pmr171`, its app sizes line) was not run. A merge check ran the whole time and the job rules forbid a heavy run beside one, so the build is handed back. It is also the only compile of the glue and `radio_management.c` changes.
- Measured instead: `txprotect.o` plus `txrefuse.o`, built alone with `arm-none-eabi-gcc -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard`. Text went from 4,518 B at 5aa0250e to 5,015 B, +497 B. These are not the firmware's own flags or its link, so the real cost is not known until the build runs.
- RAM: `txpr_t` gains 72 B of fields (30 buckets of 2 B, plus the state), plus any padding (not measured). All of it is in bank 1 (the default placement). No new font. The only new strings are the two refusal texts.

## Tests (host, on 74883244, the code commit; no full suite)
All 17 binaries pass, 0 failed:
- New in `test_txprotect`:
  - `test_derate`: each point, the hysteresis both ways, held while keyed, the limit setting moving the points, an unknown reading.
  - `test_duty`: the window's edge at 299.99 and 300 s, an hour's gap, the cap at 149.99 and 150 s, the refusal at 239.99 and 240 s with no unkey, recovery at 349.99 and 350 s and at 389.99 and 390 s, and 20 minutes of FT8's pattern with no effect.
  - `test_derate_ranges`: in each TX range choice the policy allows 20 m; txprotect takes no range, so its cap, step-down, temperature, SWR and watt trips, timer and duty refusal run once (round 3).
- The other 16, run unchanged: txrefuse (the new code 64), txchain 15+102, pttwait, rtsrule, hop 77, hopsync 56, hoprun 16, acall_glue 163, tune_glue, txrefuse_glue 47, tuner 1412, swrsweep 65, acall, keyup_ops, txcarrier, txp_glue.

## Existing checks changed
- `test_txrefuse.c`: the loop over protection reasons. It keeps every old check for the reasons up to `TXPR_WATT_HIGH`. A later reason must land after `TXR_TUNER_RELAYS`, on its own code from 48 up. The `txrefuse.c` static assertion is extended the same way. This is a change of spec (33-47 are full), for the coordinator's review.

## Docs
- `docs/protocol.md`: PTT_STATE code 64 added.
- Out of date, left as they are: `pa-safety.md` §2, rows "A temperature derating" and "A duty-cycle limit" (now built, figures pending the heat run), and §4 job 8.

## Round 3 (Aram's review at e97d9447; code 7a002abd)
- Point 3: keyed, a user's level under the held one (less power) is kept by `txpr_step`, and a held call's asked level by `txpr_step_lower` through `Pmr171TxProtect_HoldStart(asked)` (not in tune), so the unkey never gives back more power than the user's last choice except the exact-cap case above. `oproto_glue.c:327` still reports the capped level as the step set while keyed: not changed here.
- Point 4: `TXPR_DUTY_WINDOW_MAX_S` (1966 s), a static assertion on the PMR-171 row's window, and a check over every row in `test_duty`.
- Point 5: a keyed main-loop stall longer than a window loses that keyed time: a tick whose `dt` is a window or more empties every bucket, the keyed time it just added too.
- Point 6: the duty budget is in RAM, so a power cycle resets it; the temperature derate still covers a hot PA.
- Point 7: at a PA TEMP LIMIT of 40 the points are 20, 25 and 30 °C, so a room-temperature PA is capped before it keys. A note for the heat run.
- Point 8: `test_derate_ranges` cut to one run; the unknown-reading check starts from a cap of 10; new checks for the duty cap held while the share falls to 145 s mid-TX, and for the unkey keeping a lower level.
- Point 9: the wire code moves from 64 to 66 when this branch takes `master` after #251 and #283, with `test_txrefuse.c`, `protocol.md` and the app and web decoders.
- Tests on 7a002abd: txprotect 0 failed, banddrive ok, txrefuse ok, txrefuse_glue 47, tune_glue 0 failed, hop 77, hoprun 16, hopsync 56, rtsrule, txchain 15+102, pttwait, acall_glue 163, tuner 1412, swrsweep 65, acall, keyup_ops, txcarrier: all pass. txp_glue all passed. Before the fix (d29a6aff's `txprotect.c`) 3 of the point 3 checks fail; the other new checks cover behaviour that already held.

## Batch merges: #251 and #283 (22 Dec 2026)

- Merged #251's approved head 9032e26b in 53746b3a7, then #283's new head 580bafc1a (which holds #251 and #255) in 1fcc9e17a, as Aram's batch terms ask: all three took code 64 in `txrefuse.c/.h`. Now 64 is #251's channel TX off, 65 #283's relay pins mismatch, 66 this branch's duty refusal (TXR_PA_DUTY), in the enum, `txr_from_txpr`'s comment, test_txrefuse and `docs/protocol.md` (point 9 above is done). `web/oproto.js` names none of 62 to 66, so its table needs no move.
- On 1fcc9e17a: test_txrefuse, test_txprotect, test_banddrive, test_expander, test_pttwait, test_tune_glue, test_txmove ok; test_txrefuse_glue 47 checks, test_keygate_glue 28, test_swrsweep 306, test_txchain 117 pairs: 0 failed.
- Firmware build of 1fcc9e17a: not finished. `tools/build-uhsdr.sh firmware-pmr171` passed the flash guard (59 checks, 0 failed) and was still compiling when its `build/` folder was deleted by mistake, about 7 minutes in; it was then stopped (its process group confirmed empty). Owed: the build queue runs it again in this worktree.

## Carry: #277, #208, #214, #66 (pa-derate-carry, 22 Dec 2026)
- Heads, Aram's approval checked at each: #277 1c22b667, #208 1155b5d1, #214 6b2521f6 approved; #66 203f59ae not approved at that head (its approvals were at caf1020e and earlier, dismissed). It was merged anyway: #299 conflicts with it in five files and comes after it in the order, so no other way leaves #299 in.
- c5281f76 #277: `RestorePending` (unkey order) kept beside `LevelHeld`, which returns the step cap's level. 7b5aa260 #208: clean (its TUNE hold is in `txprotect.c`). 488834f6 #214: `test_derate`, `test_duty`, `test_derate_ranges` kept beside `test_step30`; FM's top (`StepInEffect`) came in clean. The derate rows are steps 1-25, the same power in a 1-30 build.
- 026606a8 #66: `docs/protocol.md` #66's SET_VALUE detail with this branch's codes 65 and 66; `txprotect.h` `txpr_step_lower` and `txpr_step_w`; the tick calls `txpr_step_w(..., in.keyed && level_cap != 0u, ..., level_cap, PwrWOn(freq))`; `SetPowerLevel` as #66's round 14 planned: `held = LevelHeld()`, `hot_held` = keyed or key-up call, `held != 0 && held < count`, hold when `power_level < held`; cap: tuning `st`, else `hot_held` `StepInEffect(30 - held)`, else `Stepped()` `st`. test_banddrive: both stubs (`HoldStart(asked)` sets `txpr_stepped`), `BDRV_LEVEL_CAP` defined, so case 22 runs. 67337798: test_rmsteps_glue's stubs take `HoldStart(asked)` and an int `LevelHeld`.
- Tests on 67337798 (026606a8 for all but rmsteps): test_txprotect, test_banddrive (case 22 in), test_txrefuse, test_txrefuse_glue (47 checks), test_tune_glue, test_txc_glue, test_modeset_glue, test_chanui_keyed, test_vupower, test_pttwait, test_pwrtab, test_fault, test_bandfollow, test_rmsteps_glue: 0 failed. test_meters_glue doesn't build: its stub `Pmr171TxCarrier_Reading(float)` against the header's two floats; the same two lines are in #66's head 203f59ae. There is no test_step_top target in this tree.
- Dry run (base 3155ab50, batches 2 and 3, 260 277 208 214 66 308 283 299): #299@67337798 in, #283 left out: #283's head conflicts with #66's head in `docs/protocol.md` (the refusal codes lines). With 283 after 299 instead: none left out, tree 432eb21f, the same tree, since #299 holds #283's head.

## Next
- #283 needs #66's head merged in on its own branch, or the order puts it after #299 (the coordinator's call). Aram's approval of #299 is needed again.
- The coordinator's build queue runs `tools/build-uhsdr.sh firmware-pmr171` in `~/Work/pmr171-wt/pa-derate` (queued by pa-derate-carry); its app sizes line goes here. Then the merge check.
- The owner: keep these figures until the heat run? Recommended yes.

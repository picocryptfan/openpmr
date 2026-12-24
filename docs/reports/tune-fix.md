# tune-fix: TUNE trips "NO TX: AUDIO CLOCK" at once; an SWR hold for an external tuner
Brief: `tune-fix` (21 Dec 2026). Branch `tune-fix` from master 55747a5f. Code commit d28db5c4. tune-fix-2 (22 Dec 2026): batch merges and the M1 fix,
0fbebe65.

## 1. Why TUNE latched TXPR_NO_CLOCK (reason 11)
Cause (read in code, reproduced by a host test; not yet confirmed on the radio):
- The main loop's 10 ms block takes `ms = HAL_GetTick()` at its start (`ui_driver.c` 8312), then runs `Pmr171SwrSweep_Tick(ms)` (8320) and
  `Pmr171Tuner_Tick(ms)` (8322) before `Pmr171TxProtect_Tick(ms)` (8341).
- The tuner's tune keys up inside its tick (`pmr171_tuner_glue.c` 449, `RadioManagement_Tune(true)`). The key-up runs the carrier sequence
  (`radio_management.c` 1719, `Pmr171TxCarrier_Key`), which holds the main loop 150 ms (`TXC_WAIT_MS`, `firmware/txcarrier/txcarrier.c` 265; 200 ms
  for FM from 28 MHz) with `HAL_Delay`.
- So in that pass the protection reads `ts.sysclock` 150 ms after `ms` was taken. The next pass starts a few ms later; its `dt` (`ms - last_ms`, glue
  149) is about 150 ms, but the clock was read only a few ms before, so it has not moved. `txpr_tick` adds that whole `dt` to `clock_still_ms`
  (`txprotect.c` 117-118), which passes `TXPR_CLOCK_STALL_MS` (100) while keyed (166-168): `TXPR_NO_CLOCK`, keyed about 0.2 s.
- This fits every fact in the brief: reason 11, keyed 0.2 s, in CW and USB alike, and the probe's clock moving 25-28 ticks every 250 ms (the clock
  never stopped). The mic PTT and the CW key key up from the main loop's first `RadioManagement_HandlePttOnOff` (before the block takes `ms`), so they
  don't trip.
- The audio stall check in the same block (`uitime_stall`, 8366) pairs the same early `ms` with a later clock read, so the next pass would also have
  read as a stall and called `Codec_RestartI2S` while keyed.

Fix (d28db5c4): the clock checks take the time where they read the clock.
- `pmr171_txprotect_glue.c` 148: `ms = HAL_GetTick();` at the top of `Pmr171TxProtect_Tick`, so `dt`, the TX timer, the SWR watchdog's drive time and
  the clock read share one time. The call in `ui_driver.c` (pinned by `tools/txtick`) is unchanged; `txtick` passes.
- `ui_driver.c` 8366: the stall check gets `HAL_GetTick()` in place of the block's `ms`.
- The check itself is unchanged: 100 ms still while keyed still trips.
- Which TUNE path the sitting's press took (the tuner's tune or plain TUNE from the keys) was not checked on the radio. Plain TUNE from
  `pmr171_uikeys_glue.c` 817 was not traced to see whether it keys inside the block; the fix covers it either way, as the time is now taken at the
  read.

Test that failed before: `firmware/test/test_tune_glue.c` `test_tick_timing`, which cuts the opening of `Pmr171TxProtect_Tick` out of the glue (new
`HEAD` cut in `firmware/Makefile`) and plays a key-up with a 150 ms wait inside the block. On the old glue: `tripped 11` (TXPR_NO_CLOCK) plus 2
follow-on failures; after: 0 failed, and a real 100 ms stall still trips in 10 passes.

## 2. SWR hold on low-power TUNE (the owner's yes, 21 Dec)
`firmware/txprotect/txprotect.h` 54-56 (`TXPR_TUNE_HOLD_MS`), `txprotect.c` 163-164 (`tune_hold`) and 236-245 (the normal trip's threshold is the tune
limit in the hold, `thr`; nothing else in `txprotect/` changed).
- When: plain TUNE (`ts.tune`), power at step 1 of the steps (`lowest_step`, the input fix-134-1 already uses), our own tuner not tuning
  (`!swr_tune`), and the key-up's first `TXPR_TUNE_HOLD_MS`.
- What: during the hold the normal SWR trip acts with the board's tune limit as its threshold (`swr_tune_max`, 10 on the PMR-171, or VSWR-THRESHOLD if
  higher): 25 in a row over it, or #232's weighted time over it (every result over since the time was last 0), carried across key-ups and fading
  unkeyed (tune-fix-2, M1). After the hold the normal trip at the user's threshold. The SWR watchdog, clock, watt, PA heat, TX timer and supply checks
  act as always.
- Hold 2000 ms: `TUN_TIME_MIN_MS`, the shortest tune time our tuner's settings allow. Facts behind it: the stock skips its SWR trip for the whole tune
  (`docs/stock-firmware.md`, Tuner, high for the code path); our tuner's tune runs up to 20 s by default under the same limit 10. How long an external
  tuner needs is not known; one constant changes it.
- Power: step 1 only. The tuner's own fallback is the lowest level (`level_for`), and the coordinator's own key-ups stay at the lowest power. Its
  watts on each band were not measured here.
- Each key-up of the tune carrier starts its own 2 s at the tune limit (`tx_ms` restarts), but not a fresh time over that limit: short TUNE key-ups
  into an open or shorted antenna add up as one long one (M1).

Compared with raising the user's SWR trip to 10 (the owner's 21 Dec test, where the external tuner then tuned quickly): during the hold this acts the
same as a trip at 10 (25 in a row over 10, or the time over 10), but only on the low-power tune carrier and only for 2 s of each key-up, and the
user's setting stays as it was for every normal key-up. Raising the setting applies to every key-up at any power until set back. A tuner that needs
more than 2 s per key-up would still trip after the hold; re-keying TUNE gives a new 2 s, not a fresh time.

Tests (`test_txprotect.c` `test_tune_hold`), 6 failed before the code: no trip for the hold at SWR 8; the normal trip right after it (18 ticks or
fewer); 25 over 10 still trip in the hold; a new key-up's own hold; PA heat and the clock still trip in the hold; a normal key-up and TUNE above step
1 trip at SWR 8 in 18 ticks (the normal speed, unchanged); our tuner's tune keeps its own limit. `test_tune_hold_keyups` (tune-fix-2), 2 failed on
3deecced before the fix, 0 after: five 1.5 s TUNE key-ups at SWR 14 (a result every 100 ms) trip; 0.4 s key-ups at NaN, 200 ms apart, trip by the 5th,
not at the 1st; 3 s unkeyed starts the time again; SWR 8 never trips.

## tune-fix-2: batch-ready (22 Dec 2026)
- Merged in, approved heads, as merge commits: #238 `stall-guard` 1ac43e7a (d080ef73; test_txprotect.c, both new tests kept; batch 1 in the base holds
  it), #232 `watt-weighted` 26281db6 (842ba623; txprotect.h, the hold time and #232's comment), #277 `recall-follow` 1c22b667 with #251 and #260 in it
  (3deecced; Makefile, the tune glue rule keeps `-DHEAD` and gains `txrefuse.c`). After them, each member of batches 2 and 3 on 3155ab50 merges with
  this branch without a conflict.
- L1: #214 (68c3fb90) already has 30 steps and a static assert at test_tune_glue.c:39: left there. #214 conflicts with #277 in
  `firmware/chanui/chanui.h`, not with this branch's own change.
- Dry run, base 3155ab50, batches 2 and 3, 260, 277, then 208: 41 in, none left out, head 17b21f4a.
- Checks on 0fbebe65: test_txprotect, test_tune_glue, test_swrsweep 0 failed; firmware build (`tools/build-uhsdr.sh firmware-pmr171`) ok, its layout,
  EEPROM and pin checks ok.
- On d28db5c4: test_rtsrule and test_settings 0 failed, `tools/txtick` ok; tune-text: `settings.c` 428 and 430 no longer say tunes are held off.

## Device steps (for the owner)
1. Flash this branch's image; CW, 40 m, 7.030 MHz, matched antenna, lowest step: TUNE keys, no "NO TX: AUDIO CLOCK".
2. Same in USB.
3. With the external tuner: TUNE at step 1, SWR trip at 3: the tuner searches 2 s without a trip.

## Next
A review of tune-fix-2; then the device steps.

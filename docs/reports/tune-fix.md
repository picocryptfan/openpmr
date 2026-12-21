# tune-fix: TUNE trips "NO TX: AUDIO CLOCK" at once; an SWR hold for an external tuner
Brief: `tune-fix` (21 Dec 2026). Branch `tune-fix` from master 55747a5f. Code commit d28db5c4.

## 1. Why TUNE latched TXPR_NO_CLOCK (reason 11)
Cause (read in code, reproduced by a host test; not yet confirmed on the radio):
- The main loop's 10 ms block takes `ms = HAL_GetTick()` at its start (`ui_driver.c` 8312), then runs
  `Pmr171SwrSweep_Tick(ms)` (8320) and `Pmr171Tuner_Tick(ms)` (8322) before `Pmr171TxProtect_Tick(ms)` (8341).
- The tuner's tune keys up inside its tick (`pmr171_tuner_glue.c` 449, `RadioManagement_Tune(true)`). The key-up
  runs the carrier sequence (`radio_management.c` 1719, `Pmr171TxCarrier_Key`), which holds the main loop
  150 ms (`TXC_WAIT_MS`, `firmware/txcarrier/txcarrier.c` 265; 200 ms for FM from 28 MHz) with `HAL_Delay`.
- So in that pass the protection reads `ts.sysclock` 150 ms after `ms` was taken. The next pass starts a few
  ms later; its `dt` (`ms - last_ms`, glue 149) is about 150 ms, but the clock was read only a few ms
  before, so it has not moved. `txpr_tick` adds that whole `dt` to `clock_still_ms` (`txprotect.c` 117-118),
  which passes `TXPR_CLOCK_STALL_MS` (100) while keyed (166-168): `TXPR_NO_CLOCK`, keyed about 0.2 s.
- This fits every fact in the brief: reason 11, keyed 0.2 s, in CW and USB alike, and the probe's clock
  moving 25-28 ticks every 250 ms (the clock never stopped). The mic PTT and the CW key key up from the
  main loop's first `RadioManagement_HandlePttOnOff` (before the block takes `ms`), so they don't trip.
- The audio stall check in the same block (`uitime_stall`, 8366) pairs the same early `ms` with a later
  clock read, so the next pass would also have read as a stall and called `Codec_RestartI2S` while keyed.

Fix (d28db5c4): the clock checks take the time where they read the clock.
- `pmr171_txprotect_glue.c` 148: `ms = HAL_GetTick();` at the top of `Pmr171TxProtect_Tick`, so `dt`, the
  TX timer, the SWR watchdog's drive time and the clock read share one time. The call in `ui_driver.c`
  (pinned by `tools/txtick`) is unchanged; `txtick` passes.
- `ui_driver.c` 8366: the stall check gets `HAL_GetTick()` in place of the block's `ms`.
- The check itself is unchanged: 100 ms still while keyed still trips.
- Which TUNE path the sitting's press took (the tuner's tune or plain TUNE from the keys) was not checked
  on the radio. Plain TUNE from `pmr171_uikeys_glue.c` 817 was not traced to see whether it keys inside
  the block; the fix covers it either way, as the time is now taken at the read.

Test that failed before: `firmware/test/test_tune_glue.c` `test_tick_timing`, which cuts the opening of
`Pmr171TxProtect_Tick` out of the glue (new `HEAD` cut in `firmware/Makefile`) and plays a key-up with a
150 ms wait inside the block. On the old glue: `tripped 11` (TXPR_NO_CLOCK) plus 2 follow-on failures; after: 0
failed, and a real 100 ms stall still trips in 10 passes.

## 2. SWR hold on low-power TUNE (the owner's yes, 21 Dec)
`firmware/txprotect/txprotect.h` 49, `txprotect.c` 132-133 and 203-216.
- When: plain TUNE (`ts.tune`), power at step 1 of the steps (`lowest_step`, the input fix-134-1 already
  uses), our own tuner not tuning (`!swr_tune`), and the key-up's first `TXPR_TUNE_HOLD_MS`.
- What: during the hold only readings over the board's tune limit count (`swr_tune_max`, 10 on the PMR-171,
  or VSWR-THRESHOLD if higher), 25 in a row trip; the SWR time fades. After the hold the normal trip,
  at its normal speed. The SWR watchdog, clock, watt, PA heat, TX timer and supply checks act as always.
- Hold 2000 ms: `TUN_TIME_MIN_MS`, the shortest tune time our tuner's settings allow. Facts behind it: the
  stock skips its SWR trip for the whole tune (`docs/stock-firmware.md`, Tuner, high for the code path);
  our tuner's tune runs up to 20 s by default under the same limit 10. How long an external tuner needs
  is not known; one constant changes it.
- Power: step 1 only. The tuner's own fallback is the lowest level (`level_for`), and the coordinator's
  own key-ups stay at the lowest power. Its watts on each band were not measured here.
- Each key-up of the tune carrier starts its own hold (the timer restarts per key-up, as `tx_ms` does).

Compared with raising the user's SWR trip to 10 (the owner's 21 Dec test, where the external tuner then
tuned quickly): during the hold this acts the same as a trip at 10 (25 readings in a row over 10), but
only on the low-power tune carrier and only for 2 s of each key-up, and the user's setting stays as it
was for every normal key-up. Raising the setting applies to every key-up at any power until set back.
A tuner that needs more than 2 s per key-up would still trip after the hold; re-keying TUNE gives a new hold.

Tests (`test_txprotect.c` `test_tune_hold`), 6 failed before the code: no trip for the hold at SWR 8;
the normal trip right after it (18 ticks or fewer); 25 over 10 still trip in the hold; a new key-up's
own hold; PA heat and the clock still trip in the hold; a normal key-up and TUNE above step 1 trip at
SWR 8 in 18 ticks (the normal speed, unchanged); our tuner's tune keeps its own limit.

## TX protection changes, line by line (`firmware/txprotect/`)
- `txprotect.h` 49-51: new `TXPR_TUNE_HOLD_MS 2000u`.
- `txprotect.c` 132-133: new `tune_hold` (plain TUNE, step 1, not our tuner's tune, keyed under the hold).
- `txprotect.c` 203-216: new branch after the tuner's tune branch: only over the tune limit counts; fade.
- Nothing else in `txprotect/` changed; the normal trip, the scan and the tuner's tune branch are as before.

## Checks on d28db5c4
- Host: test_txprotect 0 failed; test_tune_glue 0 failed; test_rtsrule 0 failed; `tools/txtick` ok. Draft PR #208.
- tune-text: `settings.c` 428 and 430 no longer say tunes are held off (code: `Pmr171Tuner_Key`, `tun_key` returns START when `TUN_RELAYS_ON`, `pmr171_tuner_glue.c:288-303`; auto trigger `:496-500`); test_settings 0 failed.
- Firmware build (`tools/build-uhsdr.sh firmware-pmr171`): not run. A merge check (check-198) held the
  build lock from 01:40 UTC; the build is owed.

## Device steps (for the owner)
1. Flash this branch's image; CW, 40 m, 7.030 MHz, matched antenna, lowest step: TUNE keys, no "NO TX: AUDIO CLOCK".
2. Same in USB.
3. With the external tuner: TUNE at step 1, SWR trip at 3: the tuner searches 2 s without a trip.

## Next
Run `tools/build-uhsdr.sh firmware-pmr171` once no merge check runs; then the device steps.

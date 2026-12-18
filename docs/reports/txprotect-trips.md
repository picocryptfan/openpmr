# Report: txprotect-trips (16 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/txprotect-trips.md`. Branch `txprotect-trips` from master 7fec6f55. No radio used.

## 1. False NO_SWR trip, 17 m step 17 (17:34:55Z): confirmed, fixed in 9f773277

Cause, from the code:
- `Pmr171TxProtect_Tick` runs from the main loop at most every 10 ms (`ui_driver.c`, the SysTick block) and passes `dt = ms - last_ms`, the whole time since its last tick.
- `txpr_tick` zeroes `swr_wait_ms` at the first keyed tick (`!p->was_keyed`), then adds that tick's full `dt_ms` to it (`txprotect.c`, the SWR result watchdog). So the time between the last unkeyed tick and the first keyed tick counts as keyed, though the key-up (`RadioManagement_SwitchTxRx`, run in the same loop pass, just before the tick) happened somewhere inside it.
- The record says 25 ms keyed (`keyed_ms`, the same SysTick `ms` as the tick). The trip needs 250 ms in `swr_wait_ms` (`TXPR_SWR_STALL_MS`), and nothing carries over from an earlier key-up. So the record proves the first keyed tick's `dt` was at least 225 ms. That most of it was before the drive went on is likely, not proven: logging the drive-on's SysTick in the key-up record would settle it.
- Not known: what made that gap 225 ms or more. The candidates in the code are the key-up's own steps (the TX switch's WAIT steps, `Codec_PrepareTx`, the audio mute busy-wait in `RadioManagement_SwitchTxRx`) and any other main-loop task in that pass. A SysTick stamp of the key-up's start and its drive-on in the `pmr171_txlast` record would settle it.

Fix:
- `Pmr171TxProtect_DriveOn()` (new, `pmr171_txprotect_glue.c`) takes `HAL_GetTick()` when the key-up's drive goes on, called in `RadioManagement_SwitchTxRx` right after step 10 (`DriveOps`). `ts.txrx_mode` turns TX a few assignments later, with no wait between them.
- The glue passes `pre_key_ms` (new `txpr_in_t` field): on the first keyed tick, the part of `dt` before the drive went on, from `txpr_pre_drive_ms()` (bb3fc95f, #86 review). A drive-on later than the tick's `ms` (the key-up ran in the same pass after `ms` was taken: VOX always, FT8 and APRS sometimes) passes all of `dt`; the time from `ms` to the drive-on then counts at the next tick (the safe side). A stale stamp from before the last tick passes 0. On 9f773277 a later stamp passed 0, so the false trip stayed for those key-ups.
- `txpr_tick` leaves `pre_key_ms` out of `swr_wait_ms` on the first keyed tick only. Every later keyed tick counts in full, and so does the time after drive-on, so a stall while keyed still counts in full. A `pre_key_ms` of 0 (not known) counts the whole `dt`, as before.
- Not changed: TOT's `tx_ms` still takes the first tick's full `dt` (at most that gap, on the safe side). The audio-clock watchdog counts unkeyed time by design.

Test that failed before the fix: `test_txprotect` `test_watchdogs`, "240 ms before the key-up, 15 ms keyed: no NO_SWR" (3 checks failed before the core change). Added with it: a stall after drive-on trips (250 of 300 ms), an unknown key-up time counts all of `dt`, and `pre_key_ms` on a later keyed tick is ignored.

bb3fc95f: `txpr_pre_drive_ms` checks and "245 ms pass, key-up after its ms, 10 ms keyed: no NO_SWR". Built against 9f773277's rule (a stamp outside the span gives 0), 5 checks fail.

## 2. No SWR trip at SWR 14, 10 m key-up 102 (about 17:42Z): corrected (#86 review)

The first version of this section said the tuner's SWR hold covered it. It can't have: `PMR171_TUNER_RELAYS` is defined nowhere in the tree, so `TUN_RELAYS_ON` is 0 (`pmr171_tuner_glue.c`). A tune starts only from `start_req` (set only on `TUN_KEY_START`, which `tun_key` gives only when `.allowed = TUN_RELAYS_ON`) or `auto_pend` (set to `TUN_RELAYS_ON`), so no tune ran, and `Pmr171Tuner_SwrHeld()` (`tun_swr_trip_held`: a tune running) stayed 0 in that image.

The record: keyed 2383 ms, ours fwd 1.10 W and rev 1.06 W, SWR 14.00, flags 0 (no SWR trip, no invalid SWR, no watt limit, no heat guard). The operator keyed a carrier to finish tuning the antenna. `fwd`, `rev` and `swr_x100` are each the key-up's peak (`meters_txlast_t`), not one moment, and 14.00 is the meter's cap.

What the code settles: the SWR trip needs `swr_trip_count` (25 on the PMR-171) results in a row over the threshold; one result at or under it zeroes the count, and each key-up starts it at 0 (`txpr_tick`). So, with the sweep's `swr_scan` off, key-up 102 had no run of 25 results in a row over the threshold. A mismatch that came and went while the antenna was being tuned fits that. The sweep would also stop the trip, but it moves the dial, which doesn't fit a carrier on one frequency.

Not known: the SWR over time inside the key-up, how many results it had, and the threshold set then. A per-key-up count of results and of the longest run over the threshold would settle it.

The window this leaves (a bad load unprotected until 25 results in a row, and the count cleared at each unkey) is on master, not caused by #86; Aram is opening an issue for it (not opened as of 16 Dec 2026 22:52 UTC). No fix here.

## 3. 40 m step 19 first try (16:59:05Z, PTT asked, no key-up counted)

Not traced: no budget left for it. Next step: read the key-up refusal chain in `RadioManagement_SwitchTxRx` (`Pmr171TxRefuse_Note` reasons) against the `pmr171_txlast` and refusal records of that try.

## Tests

9f773277: test_txprotect ok (0 failed); test_txchain 0 failed; test_keyup_ops ok; test_vupower ok; test_tune ok.
bb3fc95f: test_txprotect ok (0 failed); the other binaries that link txprotect.c: test_rtsrule 0 failed, test_hop 77/0, test_hopsync 56/0, test_hoprun 16/0. No test covers the glue (#86 review follow-up). Full host suite not run (brief).

## Build

`tools/build-uhsdr.sh firmware-pmr171` on 9f773277: rc=0, errors=0, 36 warnings (137 s); flash guard 59 checks, 0 failed; bank 1 806148 B used, 111356 B free; layout ok; bool order check 0 failing.

`tools/build-uhsdr.sh firmware-pmr171` on bb3fc95f: rc=0, errors=0, 36 warnings (162 s); flash guard 59 checks, 0 failed; bank 1 806148 B used, 111356 B free; layout ok; the eeprom, pins, nor, legacy and bool order negative tests ok. My call's `timeout 290` then cut the script off: whatever it runs after the bool order test did not run on bb3fc95f, so its result is not known.

## Defaults, dependencies, permissions

No new settings or defaults, no dependencies, no permission changes. Docs made out of date: `tuner.h`'s header comment ("the SWR trip stays armed (no scan flag)") contradicts its `tun_swr_trip_held` comment; not changed here.

## Next

Draft pull request open; the coordinator reviews and runs the merge check. Item 3 needs its own job. Follow-ups from the review: a host test of the glue (removing the `DriveOn` call or not passing `pre` fails nothing now); the drive-on SysTick in the key-up record; link Aram's issue on the trip window here when it exists. First: run `tools/build-uhsdr.sh firmware-pmr171` once more on bb3fc95f with no timeout, to finish its last checks.

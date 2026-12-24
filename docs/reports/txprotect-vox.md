# txprotect-vox: the SWR watchdog and a VOX key-up (17 Dec 2026)

The last case from Aram's #86 review. Branch `txprotect-vox`, from master at 244994ff.

## The fault
VOX keys up inside the 10 ms block, after `ui_driver.c` took the tick's `ms`. The first keyed tick then
leaves all of its `dt` out (the drive-on is after `ms`), but the time from `ms` to the drive-on fell in
the second keyed tick's `dt` and was counted as keyed. A switch of about 200 ms or more could add up to
a false NO_SWR.

## The fix (b733b0df)
- `txpr_in_t.pre_next_ms` (new): on the first keyed tick, the time from its `ms` to a later drive-on.
  `txpr_post_drive_ms(now_ms, drive_ms)` (new) gives it from the same SysTick stamps the glue already
  keeps; a drive-on at or before `ms`, or a stale stamp, gives 0.
- The core keeps it in `txpr_t.pre_carry_ms` and leaves it out of the second keyed tick's `dt` only
  (capped at that `dt`), then clears it. `pre_key_ms` and `pre_next_ms` on any later keyed tick are
  ignored, so a stall while keyed still counts in full.
- `dt_ms` itself is unchanged: only the SWR watchdog's count uses the carry. The TX timer, the audio
  clock watchdog, SWR, watts, PA temperature and supply keep their timing.
- The glue (`pmr171_txprotect_glue.c`) passes `pre_next_ms` beside `pre_key_ms`. PTT, CAT and the tune
  key up before the tick's `ms`, so their drive-on falls inside the span and `pre_next_ms` is 0.

## Tests (b733b0df)
- `test_txprotect`, new `test_vox`: the real core with the glue's stamps; VOX switch times 0, 50, 200
  and 400 ms, the next tick 10 ms after the drive-on, then every 10 ms. With results every 50 ms after
  the drive-on: no NO_SWR in 2 s. With no results: NO_SWR 250 to 260 ms after the drive-on. Plus the
  helper's edges (wrap) and two guards: a stall on the third keyed tick trips, and `pre_next_ms` on a
  later keyed tick is ignored.
- Before the fix (the same tests against the core with the carry set to 0, master's behaviour), 4 fail:
  50 ms switch tripped 200 ms after the drive-on, 200 ms after 50, 400 ms after 10 with results coming
  and with none. The 0 ms case passes on master too (its drive-on is inside the span).
- On b733b0df: test_txprotect 0 failed; test_txchain 15 checks, 102 pairs, 0 failed; test_rtsrule,
  test_hop (77), test_hoprun (16), test_hopsync (56), the other users of the core, 0 failed.

## A drive-on delay in the key-up record (TXL3, `origin/pa-record` at beebd655)
It fits without a new word. TXL3 has 17 read words, all in use, but some only in part: `temp_un` uses
its low 16 bits (the header says so), and `flags` uses bits 0-4 and 8-15. The delay from the key-up's
tick (`start_ms`) to `Pmr171TxProtect_DriveOn()` in ms would fit `temp_un`'s high 16 (up to 65 s). It
needs a new magic (TXL4) so `run.py diag` knows the half is filled, and the drive-on stamp passed to
the meters glue. Not changed here, as the brief says.

## Firmware
Not built. `tools/build-uhsdr.sh firmware-pmr171` on b733b0df was started detached at 06:18:57 UTC; it
waited on the build lock (another run held it) with an empty log until 06:25 UTC, past the job's call
budget, so it was stopped to leave nothing waiting on the lock. No result line and no bank 1 free.

## Next
Run `tools/build-uhsdr.sh firmware-pmr171` on this branch once the lock is free, and add its result line
and bank 1 free here.

## Batch carry (22 Dec 2026)
- 79ab6986: base 3155ab50 merged in; conflict in `txprotect.h`, both `hot_idle` and `pre_carry_ms` kept. Clean against every batch member afterwards. test_txprotect, test_txp_glue, test_vox_glue and test_vox_glue_rx pass on it.
- Dry run on base 3155ab50 (22 Dec 2026): batches 2 and 3, then #260 #277 #208 #214 #66 (145b00eb) #233 #102 #35 #27 #74 (b49d1b3f), each merged on the one before: 48 in, none left out (tree 3902e2bf).
- This push needs Aram's approval again.

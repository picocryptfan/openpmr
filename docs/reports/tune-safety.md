# tune-safety: points 3 to 5 of the review of PR #38 (16 Dec 2026)

Stacked on `tuner-stock-search` (PR #38): this branch holds #38 until #38 merges.
The review's points were checked in the code; all three were right and are fixed in 3dbf86df.

## Done (3dbf86df)
- Point 3, the margin over the SWR trip. Checked: `tun_accept_x100` gave 315 for the stock's search at
  the default limit 3, and `txprotect` trips when the SWR is over its threshold (`swr <= threshold` passes),
  default 3. Fix: `tun_cfg_t.trip_x100` (0: no cap, the engine's default); the accept limit of either search
  is never over it. The glue sets it from VSWR-THRESHOLD (`ts.vswr_protection_threshold`) each time it
  builds the config; a threshold out of 2-10 gives 2.00, the cautious side. `tun_cfg_check` refuses a trip
  outside 2.00-10.00. Bypass within the limit uses the same capped limit.
  Tests that failed before the fix: trip 3 caps the stock's 3.15 and ours at limit 5 to 3.00; trip 1.99
  refused; every set at 3.15 under trip 3 is not kept (3.00 is).
- Point 4, the dwell against the meter's rate. Checked: the dwell ended after 20 ms whatever came, and a
  dwell with no reading was judged unread. The meter's power result is an average of 5 ADC reads
  (`METERS_PWR_SAMPLES`); how often it comes was not traced here (the review says about 50 ms: not
  checked). Fix: in each dwell the first reading is dropped (it may average samples from before the
  settle's end); the dwell ends at `dwell_ms` with one counted reading at least, or unread after
  `TUN_READ_WAIT_MS` (250 ms, as `TXPR_SWR_STALL_MS`) more. With a reading every tick (the old tests) a step
  takes the same ticks as before. Tests that failed before: one reading per 50 ms, nothing for 40 ms of
  dwell, then 1.20 (dropped) and 5.00 (counted: bypass 5.00, the search goes on); no reading at all is
  judged unread only after the wait.
- Point 5, the relays at key-up. Checked: `tun_start` sets the first relay set, and on the same tick the
  engine went to P_KEY and asked for the key; the glue took `rly_busy()` before `apply()` put the new set
  in `rly.want`, so it keyed with relays still to move, and they then moved keyed. Fix: the engine asks
  for the key only on a tick after the one that sends the relays; the glue checks `rly_busy()` after
  `apply()`. Relays moving between sets during the tune, at the lowest power, are unchanged (as before).
  Test that failed before: both searches, with the relays elsewhere at start, never ask for the key on
  or before the tick that sends them.

## Bytes
- `tuner.o` alone, `arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -Os`: text 6502 to 6538 (+36). The glue's
  two lines are not measured alone. The firmware build's figures: see Tests.

## Fix round: review of PR #68 (c6c55625, 16 Dec 2026)
First `tuner-stock-search` took `master` (0500e137: conflicts in `ui_configuration.h`, store ids 877 tuner
search, 878 PA temp limit, first unused 879; `test_settings.c`'s id bound 879, rerere's resolution read
and kept; #53's ids are not on `master` yet), then this branch took it (55eef79b, no conflicts).
1. Blocking, trip read before it is set: `tun_cfg_default()` sets `trip_x100 = 0`. Test: the defaults
   from a struct of 0xA5 bytes pass `tun_cfg_check()` (before: trip 42405, refused).
2. No meter readings: the first dwell with no reading ends the tune, `TUN_RES_NO_READING`, bypassed.
   Test, both searches: keyed at most settle + dwell + 250 ms + 20 (before: stock 9910 ms, 33 readings;
   ours 20000 ms, 66). The old check "no reading at all: judged unread" now also wants the end.
3. A match is capped at 95 % of the trip (`TUN_TRIP_CAP_PCT`, `tun_trip_cap_x100()`), rounded down.
   Old trip checks now want 2.85 for trip 3 (were 3.00): sets at 2.86 out, 2.85 kept; new: trip 2, 1.90.
4. A recalled match over the cap stays out (bypassed, "no match"); under a higher trip it comes back.
   Test: stored at 2.90 with no trip, recalled under trip 3 (before: recalled) and trip 4.
All nine new or changed checks fail on 55eef79b's `tuner.c` (built in a job folder) and pass on c6c55625.
Report only, not changed:
- Long search time: the host engine, default settle 30 and dwell 20 ms, one reading per 50 ms, SWR 5,
  160 steps: 160 readings in 16030 ms keyed, ended by the step limit. Relay time per step is not
  modelled there, so the time on the radio is not known. The engine's own limit (20 s default) keeps the
  best match; the glue's wall watchdog at the limit + 3 s (23 s) sends the stop key, which bypasses it.
- "Setting relays": `pend_start` clears only on the stop key or `!rly_busy()` (glue lines 283-289), no
  time limit found; whether a stuck expander keeps `rly_busy()` set was not checked.
- Aram's note: when #27 and #69's conflicts are resolved, the key-up must stay `!rly_busy()`.

## Tests (c6c55625)
- `test_tuner` 931 checks, 0 failed; on 0500e137 also `test_fmapp` ok, `test_settings` 6426339, 0 failed.
  The full host suite was not run (the merge-check queue runs it).
- `tools/build-uhsdr.sh firmware-pmr171` on c6c55625: rc=0, 36 warnings, 0 errors; bank 1 807084 B used, 110420 B free; layout ok.

## Tests (3dbf86df)
- `test_tuner`: 926 checks, 0 failed (7 failed before the fix, the 7 new checks). Only `test_tuner`
  builds `tuner/tuner.c`. The full host suite was not run (the merge-check queue runs it).
- `tools/build-uhsdr.sh firmware-pmr171` on 3dbf86df: firmware-pmr171 rc=0 147s warnings=36 errors=0;layout: bank 1 851984 B used, 65520 B free; sectors 8-9 259571 B;layout FAIL: 65520 B free in bank 1 (image ends at 0x080f0010), under 65536;nor check negative test ok: names a write command in the list, norflash_sector_erase and an ungated Pmr171Nor_Xfer;

## Not changed, for the next review
- (The match at the trip's cap: fixed in c6c55625, point 3 above.)
- `tun_swr_trip_held` says the stock skips its SWR trip during the tune; whether `TXPR_SWR_STALL_MS`'s
  watchdog is held with it was not checked.
- The question in #38's report (an antenna at 2.9 stays bypassed under limit 3) is unchanged.

## Docs made out of date
- None found: `docs/settings-app.md` has no row for the dwell or the trip.

## Next
1. Aram re-approves #38 at 0500e137; #68's review again at c6c55625; the merge check once #38 merges.
2. At the radio, once tunes are allowed: the meter's real result rate, and a tune's readings per step.

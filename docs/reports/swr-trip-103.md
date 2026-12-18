# swr-trip-103: the SWR trip's timing (issue #103)

17 Dec 2026, branch `swr-trip`. Brief: `~/.local/state/openpmr/briefs/swr-trip-103.md`. No radio.

## What the manual specifies

From `PMR171Manual2_1updated2026.pdf` (local only), in our words; pages are the PDF's own page numbers.

- PDF p. 3: a built-in automatic tuner for 160 to 4 m, called fast. No matching range (the impedance or SWR it can match), no tune time.
- PDF p. 14: tuning steps: switch the meter to SWR, hold TUNE; the T turns green on a match, grey on a failure. A long press of `.` sends a 5 W CW carrier for an outside tuner or to read the SWR.
- PDF p. 18: VSWR-THRESHOLD is the SWR protection's trip point, with OFF meaning no limit; VSWR-TUNER is the SWR the tuner takes as matched. No default, range or time is given for either.
- PDF p. 41: do not transmit into an SWR above 1.5 on any band; V/UHF has no high-SWR protection.
- Not in the manual: the SWR the trip acts at by default, how long it waits, any duty-cycle or TX-time figure. No other manual for the PMR-171 is under `vendor/PMR-171/`.

## What the stock firmware does

- 25 SWR results in a row over VSWR-THRESHOLD turn the PA bias and TX enables off; the radio stays keyed with no output until PTT is released (`docs/stock-firmware.md`, SET › VSWR-THRESHOLD, high).
- One result per 6 main-loop ticks of about 10 ms, so about 1.5 s, longer when the loop runs late (`docs/stock-firmware.md`, SWR trip timing, from protect-trace-3: high for the 6, medium for the 10 ms). The settings row there gives an older estimate of at least about 2 s; the protect-trace-3 figure is the later reading.
- One good result clears the count; the trip clears at unkey; it is skipped while the scan's keyed flag is set, which covers the VSWR scan and the tune (`tuner-plan.md` rows 15 and 20, `stock-meter.md` § 3).
- The stock has no time-based or SWR-weighted rule that we have found.

## What ours did before this change

The stock's rule, plus unkey (`firmware/txprotect`, `txpr_tick`): 25 results in a row, about 1.25 s at 50 ms results, up to about 6.25 s at 250 ms; one good result or any unkey started it over.

## The choice

A mix of #103's options 1, 2 and 3, with the stock's count kept as a ceiling:

1. The stock's 25 results in a row still trips, unchanged. So at any SWR and any loop speed the trip comes no later than before this change or than the stock's rule.
2. It also trips on keyed time over the threshold (option 1). Each result over adds the keyed time since the previous result. At 1250 ms (the row's `swr_trip_ms`) it trips, once at least 2 results in a row are over, so one odd reading never trips.
3. The time is weighted by (SWR / threshold)^2, between 1 and 8 (option 3). At threshold 3 and 50 ms results: 3.05 trips at the 25th result, 3.5 at the 19th, 6 at the 7th, 8.5 and up (SWR 14 included) at the 4th, 200 ms.
4. It fades instead of clearing (option 2): a result under the threshold, the tune or scan, and unkeyed time each take it down by half the time passed. So 1.2 s over then 40 ms unkeyed leaves nearly all of it, while a near trip is gone after 2.5 s unkeyed.
5. The tune keeps its stand-aside: during `swr_scan` (the VSWR scan, and a tune through `Pmr171Tuner_SwrHeld`) nothing counts and nothing adds.

Option 4 (drop to the lowest step first) was left out, as the brief said. The watt limit still counts 25 in a row, as before: the brief keeps every other protection unchanged, so it is a follow-up if wanted.

Why a mix and not one option: the count alone lets a slow loop stretch it; time alone could act later than the stock when results come faster than 50 ms; without fading, short key-ups never add up; without weighting, SWR 14 gets the same 1.25 s as 3.1.

Defaults chosen (in the PMR-171's row, so other models can differ): trip time 1250 ms (today's 25 x 50 ms), weight cap 8, 2 results in a row before time can trip, fade at half the time passed. The fade rate and cap are choices, not from the manual or the stock; a radio test with an outside tuner would show whether they false-trip while tuning (not tested).

## Commits

- `cb1fa644`: `firmware/txprotect/txprotect.{c,h}` and `firmware/test/test_txprotect.c`.
- New `test_swr_time`, through the real `txpr_tick`. On master's `txprotect.c` 7 of its checks fail: short key-ups (3.05, 1.2 s each, 40 ms apart) trip at the second key-up (master: never in 20); SWR 14 trips at the 4th result (master: none in 24); one result never trips, the second in a row does; results 240 ms apart trip at the 6th (master: 25th); 60 ms results at 3.01 trip at the 21st (master: 25th); a faded spike still adds up; after a tune, SWR 14 trips at the 4th. Checks that pass on both: brief spikes (3.5 for 900 ms, 14 for 150 ms) don't trip and fade; 2.5 s unkeyed clears a near trip; 10 s of SWR 14 during a tune doesn't trip.
- Two old checks changed from SWR 14 to 3.5 (`test_swr`'s after-the-scan case, `test_rekey`'s trip). Both checked the 25-result count or the trip tick at SWR 14, which now trips at the 16th result at their 10 ms cadence. The checks themselves are unchanged; at 3.5 they test the same things. The coordinator may prefer another value.

## Tests on cb1fa644

test_txprotect ok (0 failed); test_hop 77 checks, 0 failed; test_hoprun 16, 0; test_hopsync 56, 0; test_rtsrule 0 failed. Panelsim not run: its stubs did not change. Full host suite not run (merge-check queue).

## Aram's review of #118 (swr-trip-2, `17b0bbb3`)

1. Low forward reads a false SWR: the weighted time now takes only results whose forward, in the stock's own watts (the meter's `fwd_x1_w`, the larger of the two trims, new `trip_fwd_x1_w` and `txpr_in_t.swr_fwd_w`), is at or over the row's floor, `swr_time_fwd_mw` 250. Under it a result neither adds nor takes off. Where 0.25 W comes from: UHSDR's `SWR_MIN_CALC_POWER` (`ui_driver.h`), under which UHSDR's meter keeps the old SWR; the stock's own floor is 0.08 W, where Aram's figures put a perfect load at SWR 6. Worked through `meters_power_scaled` with reflected at its 62-count rest level: at 330 forward counts (0.244 W, just under the floor) the meter reads 1.96 at coupling 100, 2.86 at 121, 3.26 at 127 and 6.70 at 150. So at couplings from about 125 up the rest level alone still reads over 3 there; the rest level while keyed into a good load is not measured.
2. A kept SWR counts as new: a kept one (0.05-0.08 W) is under the floor, so it adds nothing. The kept value surviving unkey still feeds the count in a row, as on master and in the stock (not changed).
3. No ceiling: the time is capped at `swr_trip_ms`, so it is gone after 2.5 s unkeyed.
4. Outside tuner, 1 s earlier at SWR 8.5 and up: not changed in code; a line for the release notes is in the reply on #118.
5. Test from the meter's counts: `test_swr_floor` in `test_txprotect.c`, through `meters_feed_pwr_trip` and `txpr_tick`.

Before the change (d32db757's `txprotect.c`, same test) 6 checks fail: SSB voice into a good load trips in syllable 2 at coupling 100 and syllable 1 at 121 (now: none in 30 s); one bad result then 1 s of kept SWR 14 trips in word 1 (now: none in 10); a bad load at 200 counts (0.137 W, under the floor) trips at the 4th result (now: the 25th, as master and the stock); the time is not capped (now: gone after 2.6 s unkeyed). Passing on both: a bad load at steady 800 counts trips at the same result (SWR 14: the 4th; SWR 3.33: the 21st).

The rule kept: the count in a row is unchanged, so no SWR trips later than on master or in the stock. Under the floor it trips later than d32db757 did (the 25th result, not the 4th): that is master's timing.

Tests on `17b0bbb3`: test_txprotect ok (0 failed), test_meters ok, test_rtsrule 0 failed, test_swrsweep 65 checks, 0 failed. Firmware not built (the coordinator queues it). Full host suite not run.

## Docs made out of date

`docs/reports/tuner-plan.md` row 20 (ours: about 1.25 s); `development/hidden-settings.md` VSWR-THRESHOLD row, if it describes ours; `docs/stock-firmware.md` row 122's "Ours" column could name the time rule. Not changed here.

## Master merged in after #61 (17 Dec 2026, brief merge-118)

- Merge 680f2f18 (origin/master 0de59b68): 4 files conflicted. txprotect.h: #61's watt comment and `vu_watt_cap_w` kept beside #118's SWR time text and its 3 row fields; `txpr_in_t` keeps `swr_fwd_w` with #61's one `watt_w` (no `watt_on`). txprotect.c: the row is `25, 1250, 8, 250, 6`. Glue: `.swr_fwd_w = fwd_x1_last` with #61's `.watt_w = pmr171_watt_w`. test_txprotect fixture: both `.watt_w` and `.swr_fwd_w`.
- e67f66cf: `test_swr_watt`: SWR 9 at 30 W trips on time at 4 results; under the floor the watt protection still trips at 25; both over under the floor trips at 25. Gating the watt trip on the floor fails it (1 failed).
- Host tests on e67f66cf: txprotect, txcarrier, meters, settings (6433141), uikeys (11110), rtsrule, txrefuse: 0 failed. Firmware build and panelsim: not run (the coordinator queues them).

## Next

After merge-118: the coordinator's firmware build and merge check on e67f66cf or later; Aram's re-review of #118.

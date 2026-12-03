# swr-sweep: the SWR sweep and its live mode

Branch `swr-sweep` (main and fork). Running record; written as the job goes.

1. Sweep engine, `firmware/swrsweep/` (C11), commit cc5910f. `test_swrsweep`: 65 checks, 0 failed; `test_txpolicy`, `test_txprotect` pass. Tick-driven (`sws_tick`), a port of two functions: the TX policy's key-up answer for a frequency, and the filter selection for it.
   - Stops, each tested: stop key, PTT, any txprotect trip or refusal other than SWR (temperature, battery, TOT, clock, unknowns), the policy refusing a point (asked before each point is tuned; refused point never tuned; points before it kept), keyed past TOT-TIMER (live included; TOT off: capped at 60 s keyed), power above the lowest step (at the key-up and while keyed), the radio leaving TX underneath. Forward under 0.25 W (`SWR_MIN_CALC_POWER`) marks the point unread, never a stop.
   - Key-up order: tune point 0 and ask for the lowest power unkeyed; key on the next tick only if the power is the lowest. `swr_scan` (txprotect's scan flag) is out exactly while keyed.
   - Filter edge: refused at the start, never split ("Crosses a filter edge"): every point's selection (band-pass entry and low-pass setting) must equal the first's, so no relay moves while keyed. The hardware-bound rows span several filters (2.7-5.2 MHz has two), so a row isn't enough.
   - Defaults: 59 points (one per 5 px of the mockup's 290-px curve; the mockup draws a continuous curve, so it has no count of its own), settle 10 ms (2-200), dwell 20 ms (5-500), forward and reflected averaged over the dwell, then UHSDR's formula. SWR kept x100 (0 unread, 0xFFFF reflected at or above forward). Best match: lowest read point, first on a tie, at each sweep's end and on a stop. Marker: an index, clamped.

Next: fork glue (item 2), panelsim scenes (item 3).

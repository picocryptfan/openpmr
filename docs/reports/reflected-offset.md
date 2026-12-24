# Reflected power offset on HF: where it comes from and how to correct it

On an HF key-up into a matched load, our reflected meter reads a fixed 22-25 mW at every power step. The key-up record's SWR is the highest result of the key-up, and it comes from the rise, when forward has just passed 0.08 W and the fixed reflected reading is large next to it. The cause is the reflected detector's rest count, which the bridge curve converts into watts. The fix (options in section 3) is the owner's choice.

## What was measured

Aram's radio ran test.11 on 80, 40, 20 and 15 m, with 2 s FM CAT key-ups at steps 1-25 into a 50 W dummy load. On a NanoVNA the load measures SWR 1.02-1.04, so true reflected power is about 0.1-0.15 % of forward. After each key-up, `pmr171_txlast` gave reflected 22-25 mW at every step, from about 0.3 mW to about 4 W true output. Forward sat at the 10 mW floor until true output passed somewhere between 0.16 and 0.6 W, then read 7-13 times below true. SWR was 1.0 whenever forward sat at the floor and 1.38-2.47 otherwise (issue #15, comment 7830956985).

A second run repeated single settings on the same load:

| Band, step | Keyed (s) | Forward (mW) | Reflected (mW) | Recorded SWR | SWR from forward and reflected peaks |
|---|---|---|---|---|---|
| 40 m, 12 | 0.84 / 2.83 | 137 / 138 | 24 / 24 | 2.54 / 2.14 (earlier 1.73, 1.78) | 1.75 |
| 80 m, 12 | 0.85 / 2.84 | 398 / 394 | 24 / 24 | 1.45 / 1.54 (earlier 1.91, 1.54) | 1.22 |
| 40 m, 10 | 0.83 / 2.83 | 67 / 67 | 25 / 25 | 1.0 / 1.0 | none (under 0.08 W) |

## Code read

Test.11's own sources are in its release tarballs (`6e0d073b`, an ancestor of master `3c85c3cc`). The relevant differences from master: test.11 applies the meter scale before the floors (master applies it after), it has no fix-67-1 fault rule, and its key-up record is TXL1, which has no counts. Master's TXL2 adds the two average counts at the forward peak. With the meter scale at x1, the arithmetic below is the same in both.

## 1. What the recorded reflected and SWR mean

Verified from code (`meters_txlast_reading`, `meters_power_scaled`, in test.11 and on master):

- `fwd_mw`, `rev_mw` and `swr_x100` are three separate running maxima over all meter results while keyed. No two of them come from the same moment. The step and DAC (and, on master, the counts) are taken at the forward peak.
- Forward under 0.05 W shows 0.01 W and SWR 1.0. Reflected is left as read in that region unless it is under 0.02 W. From 0.05 to 0.08 W the last SWR is kept. From 0.08 W up, 10 % of forward comes off reflected if that leaves anything, else 5 %, else nothing.
- A constant reflected reading R0 is therefore never reduced before forward reaches 0.08 W, and is reduced after it. `rev_mw` is the unreduced R0, taken before RF arrives (or across the whole key-up when forward never leaves the floor). That accounts for the flat 22-25 mW.

Here is SWR from the code's arithmetic with R0 = 24 mW and a perfect load, against forward as the meter reads it:

| Meter forward (W) | 0.08 | 0.10 | 0.15 | 0.20 | 0.25 | 0.30 | 0.40 | 0.50 | 1.0 | 2.0 |
|---|---|---|---|---|---|---|---|---|---|---|
| SWR | 2.62 | 2.20 | 1.65 | 1.33 | 1.55 | 1.42 | 1.22 | 1.56 | 1.37 | 1.25 |

The sawtooth comes from the branch changes at F = R0/0.1 and F = R0/0.05.

The second run confirms the ramp reading. From the peaks, 40 m step 12 works out to 1.75 (the 10 % branch) and 80 m step 12 to 1.22 (the 5 % branch), steady across repeats. These are the settled SWRs. The recorded SWR differs on each key-up and is always higher, and the code explains why: `swr_x100` keeps the highest result of the key-up, whatever forward was at the time. As forward rises through 0.08-0.11 W, each result reads 2.0-2.6. A recorded 2.54 corresponds to a result near 0.083 W. On 80 m the recorded 1.45-1.91 match results at 0.12-0.3 W on the way up. Whether a result falls near 0.08 W depends on timing, which is why repeats differ (inferred; the rise was not timed). The key-up's length does not matter: the peak comes in the first few results. At 40 m step 10, forward never got past 0.08 W, so no SWR was calculated. From 0.05 to 0.08 W the code keeps the last SWR, which was the 1.0 set at the floor, and that matches the 1.0 recorded.

This matters for anything that reads SWR result by result during the rise. On a matched load, the trip, the auto tune trigger and the shown SWR all see 2.0-2.6 for one or more results.

## 2. Where the 24 mW comes from

Reflected watts = curve(null_v + count x 2.5/4095) x 10^(c/10). Three terms feed into it:

| Source | What it does | How it scales |
|---|---|---|
| Detector rest count | With no RF, both detectors sit at roughly 61-65 counts (meters.h, measured in receive), above the curve's zero | Fixed in watts at every power and step |
| Sensor null | A voltage added to both detectors, which moves the curve's zero | Same on every band. A single setting for both detectors |
| Coupling factor | dB on reflected only, set per band from the TX frequency | Scales the rest reading by the band's factor |

The rest count is the root cause. The null and the factor only set how many milliwatts it becomes, and neither can create a reading with the count at zero. The data fits a fixed count: the reading is flat across steps 1-25 and varies by less than 0.6 dB across the four bands. This draft leaves out this unit's factors. The stock's 0.02 W reflected floor only applies while forward is at its own floor, and 24 mW sits just above it. Not verified: that the keyed rest count equals the receive one.

What the stock does, from IU1WXY's static read of a stock V3.7.6 image (pull request #150, comment 7838193813; not checked on a radio):

- It doesn't subtract the rest count. The meter tick and the tuner's SWR measure both pass the plain average count to the curve.
- The meter tick applies the null to both detectors and the per-band coupling to reflected only. The tuner's measure uses a null of 0.
- On band index 0-5 the tuner's measure reports every SWR under 1.5 as 1.1, which hides most of this offset there. A stock radio whose tuner doesn't show the problem is therefore no proof that its reflected reading is right.

A related missed-trip effect (verified arithmetic, inferred consequence): if the bridge leaks much less than 10 % of forward into reflected, the share subtraction under-reads real mismatches. A true 3:1 at 1 W meter forward reads 2.43, and a 4:1 reads 3.28. The offset pushes toward false trips at low forward, and the share pushes toward missed trips higher up. This assumes reflected is on forward's scale, which has not been tested.

## 3. Correction options

| Option | False-trip effect | Missed-trip risk |
|---|---|---|
| A. Subtract the rest count before the curve (the stock doesn't, see section 2), down to the curve's zero: live from the last unkeyed results, or stored per unit and band | Removes the offset at all powers, the rise included | Over-subtraction when the unkeyed count is raised (a nearby transmitter, rest count drift with heat, keyed rest different from unkeyed). Bound it by capping at a measured maximum |
| B. Reflected floor, in the stock's watts before the factor | Removes the offset under the floor | Hides real reflection at low forward: a 3:1 at 0.1 W meter forward reads about 25 mW. Only matters at low power. May need to be per unit |
| C. Keep the formula. Results under a minimum forward neither count toward the trip nor clear it (as tune-swr-low option F and the tuner's 0.25 W) | Removes the rise and low-forward readings | The trip cannot see a mismatch under the gate. A dead forward detector blinds it, so keep the no-forward fault rule and the watt limit |
| D. Blank results for the first part of a key-up or while forward rises | Removes the rise peaks only | The trip comes later by the blanking time |
| E. Replace the 10 %/5 % share with measured leakage | None on its own | Reduces the missed trips described in section 2 |

The options can be combined (A with C, for example). The key-up record could also keep the SWR at the forward peak next to its maximum, so that a bench read shows both.

Consumers, per master and the open PRs:

- SWR trip (`trip_swr`, threshold 2-10, default 3, 25 results in a row). At 3, the offset alone peaks under 2.7. At 2, the rise's one or two results over 2 won't make 25 in a row. Steady SWR stays over 2 while meter forward is between 0.08 and about 0.11 W, though, so a matched load at such a step would trip. #118's time weighting fades across key-ups and needs 2 results in a row over. Whether rise results across repeated short key-ups add up to a trip at threshold 2 has not been worked out.
- Auto tune at 2.0 (#135). The rise results over 2.0 come at 0.08-0.11 W, under the 0.25 W gate on #135's head, so they are ignored there. On master the auto trigger is off by default (`auto_x100` starts as `TUN_AUTO_OFF`). When it is turned on, the glue feeds `tun_auto_want` with `tun_swr_x100(rd_fwd, rd_rev)`. That returns `TUN_SWR_INF` for any reading under 0.25 W, so any low-forward reading, not only the rise, would set off a tune once per band (inferred from the code; not run). #135's 0.25 W gate covers this. At 0.25 W and up, the offset alone reads 1.58 or less. #135's own review lists a high first reading at 0.25 W or more during the rise as plausible but unchecked. With the offset alone, the table says no, but a real mismatch near 2.0 adds to it.
- Tune readings (#133 tunes at the lowest step reading 0.25 W or more). On a perfect load the offset alone gives 1.4-1.6, above TUN_GOOD 1.20 and close to the 1.5 VSWR-TUNER minimum.
- SWR sweep (0.25 W gate), the shown SWR, and txlast.

## 4. Bench measurements that decide

1. Rest counts unkeyed and keyed at step 1 on each band, cold and after 2 min at step 25, from an SWD read of `rev_count`/`fwd_count` on a master-based build. This decides A: live or stored, keyed against unkeyed, drift.
2. Reflected count across steps 1-25 on the matched load (TXL2 counts at the forward peak). Flat means little leakage, so the share over-corrects. A rise in step with forward means the leakage is real. This decides E and whether a floor must scale.
3. A known 2:1 load: the dummy load in series with a non-inductive 50 ohm resistor, or two 50 ohm loads in parallel, checked per band on the NanoVNA. Key at low and middle steps and record the peak and steady SWR and the trip at thresholds 2 and 3. This gives the missed-trip margin for each option.
4. Each result during the rise: repeated SWD reads of the live meter result (or a temporary result log) during a key-up, next to the txlast peak. This confirms the 0.08-0.11 W results and how many there are.
5. The RF rise against key-up on the scope through the 3 W feedthrough, with the logged supply current, to time the rise. Above 3 W, after the 40 dB attenuator arrives on 19 Dec.

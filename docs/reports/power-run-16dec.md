# power-run-16dec: TX power at step 25 on FM, every HF band (the owner's measurements)

Measured by the owner on 16 Dec 2026, about 03:40 UTC: FM, power step 25, the owner's own meter, through the owner's external tuner into the antenna. The external tuner can't tune below 5 W. The radio's image, per `STATUS.md`: the tx-meter image (`build/flash/tx-meter-b3c983f6.elf`), not read back this time. Our own meter's readings for these key-ups were not recorded.

| Band | Watts | The owner's note |
|---|---|---|
| 160 m | 14 | "86% efficient" |
| 80 m | 27 | |
| 60 m | 23 | SWR 4; our SWR protection tripped very quickly |
| 40 m | 23 | |
| 30 m | 20 | |
| 20 m | 21 | |
| 17 m | 22 | |
| 15 m | 20 | |
| 12 m | 19 | |
| 10 m | 19 | |

## What it shows

- TX works on every HF band from 160 m to 10 m at step 25, which agrees with the owner's report of the same day: TX on every band the filters allow.
- From 80 m to 10 m the power is 19-27 W. The stock's top power range is 20 W (`docs/stock-firmware.md`, the PA row). 80 m, at 27 W, is the highest.
- 160 m gives 14 W, the lowest. What the "86% efficient" note covers (the antenna or the tuner) is the owner's reading.
- On 60 m, at SWR 4, our SWR trip acted quickly, as it should.
- On 10 m, FM from 28 MHz sets power with the stock's loop (target step x 20/25 W, so 20 W at step 25): 19 W means the loop reaches about its target at the top step. Issue #15's low-step question stays with `fm-10m`.

## CW at step 25 (the owner, about 03:50 UTC, the same set-up)

| Band | FM (W) | CW (W) | The owner's note |
|---|---|---|---|
| 160 m | 14 | 12 | "86% eff" |
| 80 m | 27 | 22 | |
| 60 m | 23 | 17 | |
| 40 m | 23 | 9.3 | |
| 30 m | 20 | 5 | the external tuner couldn't tune it |
| 20 m | 21 | 15 | |
| 17 m | 22 | 18 | |
| 15 m | 20 | 4 | the external tuner couldn't tune it |
| 12 m | 19 | 7.6 | |
| 10 m | 19 | 14 | |

CW gives less than FM on every band, and far less on 40, 30, 15 and 12 m. On 30 and 15 m the external tuner couldn't tune (it needs about 5 W), so those two readings may not be the radio's output. The CW drive job (`cw-drive-2`) has these figures.

## The owner's direction (16 Dec 2026, about 03:50 UTC)

Asked whether step 25 should give about 20 W on every band, the owner said no for now: "We need to fix the power meter so we can properly measure the power steps. So we can get rid of the useless ones. Then we need some way to make sure we aren't overheating or over driving the pa, and figure out the real limit of the power of this radio without damaging it." Jobs: `meter-users` (running), the meter's scale next, then the steps; `pa-safety` (running) designs the PA protection and the safe way to find the limit.

## Open

- The per-step table on each band and our meter's scale: `docs/reports/tx-plan.md` (PR #17) rows 8-9.
- Whether step 25 should give about 20 W on every band: not for now (the owner, above).

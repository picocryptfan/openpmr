# vu-2m-next: 2 m by the IF path, the parts that wait on no bench row

27 Dec 2026, branch `vu-2m-next`, with the mends of its TX review. No radio was used and no firmware was built here. Nothing keys on 2 m or 70 cm: `PMR171_VU_CONFIRM` is 0, `TXC_VU_2M_READY` is 0 and the stray refusal (76) is on. This branch changes none of the three. DAC values are not in here.

## 1 and 5. The meter as a table, and all of 2 m's numbers in one file
- `firmware/meters/vu_bench.h` holds one block per oscillator level (the gain bits of the BK4819's `0x36`): the drive curve, the start, the last factor read, the band's two ends, the least watts, the meter's points and the word for `0x36`. `VU2M_GAIN` picks the block. A level nobody has read stops the build. A lower level also needs its word let through by `bk4819_tx_value_is_stock`, which refuses it today.
- The meter's points: 81, 134, 241 and 348 counts (27 Dec), then 599, 618 and 646 (25 Dec), straight lines between. The watts shown and the drive rule's aim use them. True watts against shown, before: 0.32 as 0.41, 1.16 as 1.45, 2.93 as 3.55, 4.94 as 5.65. Now each reads as itself.
- **The 6 W stop does not use the table, on purpose.** It takes the larger of the table and the old straight line, so it comes at the count it always came at (366 on 2 m, 240 on 70 cm): a true 5.34 W on this radio, 7.54 on one whose meter reads 1.5 dB low. On the table alone it would be 6.01 and 8.48. No code puts the second radio's stop at 6 W without stopping a good radio at 3.8 W. What holds that radio under 6 W is the aim (item 2).
- The same line decides from what power an SWR is worked out. With reflected just over its cut (66.5 counts) a good load reads over 2 up to 1.15 W, 0.91 before. It can only read higher than before, never lower.
- **A user's own watt limit under 6 W goes by the watts shown.** By the line a limit of 4 W ended key-ups at a true 3.4 W, with the meter showing less than the limit. Over 6 W by the stop's watts it trips whatever the limit.

## 2. The top follows the frequency, and the aim is 3.5 W
- The top gives 4.2 W by the curve at each frequency (3.9 W at 144.01, where the last factor read is the bound). At 4.5 W a radio 2 dB stronger whose meter reads 1.5 dB low went from 0.5 s over 6 W to 8.6 s, so that was taken back.
- Nothing aims over 3.5 W. It was 3.8 here first: if forward reads 1.5 times high after a step, 3.8 W reads as 5.7, over the 5.34 where the stop comes. 3.5 W reads as 5.25. If bench row N3 shows no high reading, 3.8 is fine.
- Settled true watts at 144.01, 146.52 and 147.99, step 25, this radio with a true meter: 2.80, 3.23 and 3.32 before, 3.49, 3.50 and 3.46 now.
- One 10 s FM key-up at step 25, the worst of six frequencies, by the review's model: most true watts, and in brackets the seconds over 6 W:

| meter | PA 0 dB | +1 | +2 | +3 |
|---|---|---|---|---|
| true, before | 3.4 | 3.5 | 3.5 | 4.2 |
| true, now | 3.5 | 3.5 | 3.5 | 3.5 |
| half, before | 4.2 | 5.3 | 6.6 (9.0) | 6.8 (9.3) |
| half, now | 4.2 | 5.3 | 6.7 (8.7) | 7.0 (9.0) |
| 1.5 dB low, before | 4.2 | 4.8 | 4.9 | 4.9 |
| 1.5 dB low, now | 4.2 | 5.0 | 4.9 | 5.0 |

- 200 random sessions of 5 FM key-ups a cell: a meter 1.5 dB low on a radio 3 dB stronger peaks at 7.2 W for 0.7 s (7.1 before). If forward reads high for 250 ms after every step, 1 % of key-ups end with 79 at 0 to +3 dB (1 to 2 % before).
- A keyed move lowers the factor to the top at the new frequency before the carrier moves.
- 5 W, or 4.5, needs to know how far other radios' meters are off: a second radio's counts beside an analyzer.

## 3. SSB, AM, CW and data
1. **The fault.** Under a third of the peak's drive the amplifier gives next to nothing, so quiet speech is lost. `txc_vue` puts the envelope through the inverse of the drive curve, last, after the limiters, so RTTY, PSK and CW are held to the same peak (nothing passes 1.037). AM's own map is a straight one on 2 m. On HF and 70 cm the call returns at once.
2. **A unit's curve** is the bench's, moved: watts = a x curve(d x factor). Only `d`, where the threshold sits, has to be learned. Each settled reading of a steady carrier (FM, TUNE) goes into one of 24 cells of 0.25 dB of factor, in RAM alone, brought to one frequency. With no reading the bench's curve is used as it is.
3. **The cells are dropped** when the fit misses them by over 0.7 dB each, or sits at the end of its 4 dB. That is asked at each key-up, before the carrier; its time on the radio is not known. Before, an old antenna's cells stayed until a restart.
4. **The peak** is always held where a radio 3 dB stronger stays under 6 W, whether it needs 3 dB less drive or gives 3 dB more. It was so only with nothing remembered: after FM, a meter that reads half on a radio that needs 3 dB less drive gave 6.2 W for a whole over. It costs this radio up to 1 dB after FM.

The review's table run again: two tones, by level alone, the fit's error and the third order under one tone:

| what taught it | before the mend | now |
|---|---|---|
| nothing | 0, 100 dB | 0, 98 dB |
| two FM key-ups, true meter | 0, 102 dB | 0, 92 dB |
| the same, then 2 or 8 on an antenna that reads half | +1.1 dB, 23 dB | 0, 92 dB |
| gain 2 dB down between key-ups | +1.0 dB, 24 dB | +0.7 dB, 29 dB |
| x0.6 at step 25, then x1.6 at step 1 | +3.1 dB, 16 dB | 0, 98 dB |
| +3 dB radio, meter stuck | +4.0 dB, 13 dB | dropped, 92 dB |
| meter 0.3 s late | -0.6 dB, 33 dB | -0.4 dB, 36 dB |
| slope x0.7 / x1.3 | 44 / 47 dB | 30 / 49 dB |

- Figures over about 45 only say the arithmetic is right. Of 400 radios with random faults 69 are off by over 1.5 dB (221 before), at worst -2.3 to +3.8 dB.
- Peak watts after FM, 150 random radios a cell, nine kinds of meter: 5.9 at most (7.2 before). This radio with a true meter: 2.8 W (3.0), and 2.2 with nothing remembered.
- **What the drop doesn't see:** an antenna that reads 0.7, not half. Two key-ups on a good one, then any number on that one: +1.0 dB and 25 dB, and it stays so, as the cells miss by under 0.7 dB. It is quality, never watts.
- The phase isn't in any of it, so **whether SSB on 2 m is good enough is not known**: bench row N7.

## 4. FM on 2 m with the computer's sound
The code has no refusal of its own for it: 80 and 81 are 70 cm's. With the switches on, FM keys by our own modulator from the microphone, USB sound or the radio's own packet, as one steady carrier, so the power rule is the same. Missing: its deviation and watts on the air (row N6). FT8 on 2 m is sideband, refused with 70 until `TXSW_VU_2M_OPEN` opens it, which waits on N7.

## 6. The first review's six guards
#452 has tests for all six (its report, Tests). Nothing added.

## Tests
- On `d39e1529c`: the 128 test programs whose sources or headers this branch touches, and `test_vu2m` and `test_txswitch_2m`, all built and passing; among the 128 `test_txcarrier`, `test_txc_glue`, `test_meters`, `test_meters_glue`, `test_txprotect`, `test_tune_glue`, `test_digsend`, `test_digitx`, `test_voicelim`, `test_fdvair`, `test_ambench`, `test_txpeak`. ARM syntax there: 45 files changed since the last check, 0 errors.
- This report first said "all pass" of nine tests by name, while `test_digsend` did not build: it had no stand-in for the new call. It has one now, and holds the scale it is given to what goes out.
- Other bands: the review's comparison run again, 400,000 key-ups each on 1.8 to 28, 28 to 54, 430 to 450 and 144 to 148 MHz, and 312,000 meter results each on 1.8 to 30, 50 to 54 and 430 to 450 MHz: the same hashes as before the branch.
- Undone one by one: the review's 91 changes, less five whose line is gone, and 21 for the mends. 13 are not caught, and by reading none of the 13 changes anything with today's numbers. The review's 15 real ones: 14 are caught, and the 15th's line (whether a key-up was taught) is gone with the mend of item 3.4.
- Older assertions changed: shown watts and the limit's are no longer one figure (`test_meters`, `test_meters_glue`); 3:1 on 2 m reads 3.0 to 3.2, as reflected is still on the line; the top's and the aim's figures, and speech after FM under its own top (`test_txcarrier`, `test_vu2m`); `test_ambench` counts 9 writes of the factor.
- Not run: the full suite, a firmware build, the screen check.

Next: a second look at the mends, a firmware build and the merge check; then the bench rows, which need a new bench image from N3 on.

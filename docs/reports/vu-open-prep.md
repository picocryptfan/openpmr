# vu-open-prep: opening 2 m and 70 cm is numbers and one switch

28 Dec 2026, branch `vu-open` from `vu-last-mends` (`9fc5068be`, #482), level with `master` at `2cf7d6199`. No radio, no probe, no firmware build. Transmit on 2 m and 70 cm is off: `PMR171_VU_OPEN` is 0. The list is [vu-open.md](vu-open.md), the texts [vu-open-words.md](vu-open-words.md).

## 1. The review of `vu-last-mends`
1. **What a key-up learns belongs to the curve** (`5b1e191e6`). `txc_vul_add` and `txc_vul_fit` compare `b->curve`. A narrow FM over under 432 MHz no longer throws away what the other sounds learned there, or the other way round. Test: `t_learned` in `test_vu70.c`.
2. **57 under 432 MHz, and the exp 7 code's tries** (`5b1e191e6`). `test_txrxswitch_on` is `test_txrxswitch` with the confirm switch on, where the check can fail. The unkey whose carrier-off is never heard now runs with 49 failed exp 7 tries too: the 50th goes out.
3. **Both buses dead, what a user sees:** nothing that tells them. By reading the code, not on a radio:
   - Keyed on 2 m or 70 cm with SPI2 and the Si5351's bus both dead, the unkey takes 1.11 s, and at 1.0 s the stall guard restarts the radio. The PA's key line, its bias and its drive go off at the restart. "CARRIER MAY STILL BE ON" was never drawn.
   - The radio then starts as from any restart: its start screens, then receive. **No reason is shown.** The words for a crash ("TX off: crashed, turn off and on") come only after the rescue has started the radio by itself, and "Restarted: the audio had stopped" only for that cause. TX isn't held either: the unkey's latched fault is in RAM and gone.
   - The record does tell: the app's "Save a report for the developers" holds the last end as a fault, exception 15 (the stall guard's mark), and where the code stood. A radio turned off first loses it.
   - Whether the carrier is still on then: the start's first write to the BK4819 is a soft reset, which ends it if SPI2 was only busy, as the restart clears that. If the bus itself is broken the write is lost without a word, and the BK4819 alone, with no PA behind it, may go on until the supply is off. How much that sends is not known.
   - Smallest mend, not made: the start after exception 15 says "Restarted: a send had hung" where the audio's line is, and holds TX until the next PTT press or 10 minutes. It would serve HF too. It needs its own review.
4. **67's row in the manual** names 30 MHz, 432 MHz and a move between HF, 2 m and 70 cm.
5. **5.4 W just above 440 MHz** (the review's smallest rule): in `txc_vu_next` behind `VU70_HOLD`, 0 as it ships. At 1 a level just under the least stays when the next would pass the 5 W top. Then level 0 stands at 2.7 to 3.0 W. `test_txcarrier_hold` runs it over 535 made-up radios, each with 8 level caps and 6 power steps. Row 42 decides it.

## 2. The switch and its tests (`41ad46c2f`)
- `firmware/meters/vu_open.h`: `PMR171_VU_OPEN`, 0 to 3, and the list of 14 numbers it waits on. The old switches follow it, and each can still be set alone in a test. `PMR171_VU_CONFIRM` is now a bit a band, so 2 m opens without 70 cm.
- Three constants got names: the BK4819's reflected line and least watts on 70 cm (`VU70_CHIP_REV_LINE`, `VU70_CHIP_LEAST_W`), which were bare numbers in two tables, and `VU70_HOLD`.
- With the switch at 1 or more, 2 m leaves the stray-signal refusal, so the row for 10 m and 6 m doesn't govern it.
- `test_vu_open0` to `3`: the switch at each step, on made-up numbers (`test/vu_made.inc`, which stops an ARM build). Which sounds are refused where and with which reason; then key-ups in FM at nine frequencies, three power steps and three radios (0.9 to 1.1 of the watts) through the drive rule, the meter's row and the protection together. Into 1.1:1 each settles between its least and 5.1 W; 3:1 and an open end trip; a 1 W limit ends it; a radio with three times the watts never goes on at 6 W; the TX timer ends it at 40 s.
- `test_vu_waits`: for each number on the list, a build with that one alone unread must stop and name it, and the step before must build.
- **Seen on the way:** at 449.990 the IF path's last factor read gives 2.64 W, under its 3 W least. Every step 3 key-up there ends with 79 on a radio like the bench's. Row 38 reads further up, or the least comes down with row 39.
- The walk is by the cores, with a made-up meter. The glue around them runs in `test_txrxswitch_open`, `test_vu2m`, `test_vu70g` and `test_vu70g2`. SSB, CW, AM and data are walked there and not in `test_vu_open`, which checks only that they are refused or let through.

## 3. Results
- On `5d3db254c`, whose code is `41ad46c2f`'s: 61 host test programs, those whose rule in the Makefile names a file this branch changes, with the glue tests around them and the new ones: all built and passed. `test_vu_waits`: 14 numbers, each stops its step. ARM syntax since `5d6b390af`: 38 files, 0 errors.
- Broken copies: 14 of 14 caught there: learning by the row (both places), 57's lock out of the glue, one try for the exp 7 code, the hold gone and the hold counted as too little, 70 cm open at step 1, its IF path or the modes at step 2, 2 m still shut at step 1, 70's words, no reflected line for the BK4819's row, the sweep open with the modes, and an unread number that builds.
- As it ships: the compiled code of `meters.c` and `txrefuse.c` is the same as on `9fc5068be` (gcc on a PC, -O2). `txswitch.c` differs by the bit a band, `txcarrier.c` by the learning and the hold.
- Not run: the full host suite, the panel simulator, a firmware build. The app's tests weren't touched.

## Next
The transmit review of `5b1e191e6` and `41ad46c2f`, the firmware build, the merge check, after #482. Then the bench's rows 13, 14 and 42, and step 1 or 2 by `vu-open.md` section 4.

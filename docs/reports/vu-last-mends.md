# vu-last-mends: the last code faults and tests before 2 m and 70 cm can transmit, still switched off

28 Dec 2026, branch `vu-last-mends`, from `vu-watts` (`421a031a4`, #472), with `master` (7 commits, no conflict) merged in `5d6b390af` once #472 was on it. No radio, no probe, no firmware build of mine. Every V/UHF transmit switch is as it was: `PMR171_VU_CONFIRM`, `TXC_VU_2M_READY`, `TXC_VU_70_IF_READY`, `TXSW_VU_2M_OPEN`, `TXSW_VU_70_OPEN` and `TXSW_VU_SWEEP_OPEN` are all 0.

## 1. The six points
1. **The five broken copies: the tests were already there.** The audit saw two of the five in #472; the other three are in the same commit, `65d811ce7`. I undid each of the five in a copy of this branch and all five are caught (section 4). Nothing added.
2. **The unkey's tries: mended** (`1ea9868f0`). When the BK4819 never hears V/UHF's carrier-off, that write has its 50 tries as before, then each of the three left gets one, as the main loop writes them again for 2 s. That is 54 lost writes and 49 ms of waits: 0.37 s if each runs to its 6 ms limit, where 201 writes could take 1.4 s. The stall guard restarts the radio at 1.0 s, and the warning "CARRIER MAY STILL BE ON" went with it. The Si5351 keeps its own tries: it is on another bus, and nobody writes it again.
   - Not changed: when the carrier-off is heard and the bus goes busy after it, the three writes keep 50 tries each. The carrier is off by then.
   - Not changed, and on HF too: three writes of 50 tries can take about 1.05 s, worked out from the same limits. HF has no such warning to lose.
3. **`early`: mended** (`6dc376f81`, a check more in `6a96a172d`). It is cleared when the key changes and at each new key-up. Before, a 2 m key-up shorter than one meter result, then HF, had HF's first result left out of the watt limit.
4. **Reason 67: already mended**, by `e5f0fe41b` in #452. FM keyed on HF and moved to 2 m or 70 cm says 67. Two checks hold it, and each fails when its line is taken out.
5. **430.010 MHz in narrow FM: narrow FM leaves the BK4819 under 432 MHz** (`1ea9868f0`). Section 2.
6. **Every keyed move, walked again:** section 3. It found one thing I had opened with point 5, mended in `90fde61b1`: a keyed move from HF in SSB, CW or data to under 432 MHz was refused by the PA switch alone. The carrier now refuses every move between HF and 2 m or 70 cm as well, in every mode.

## 2. Narrow FM under 432 MHz
- The BK4819's lowest level gave 5.45 W at 430.010, over the band's 5 W top, and nothing lower exists. At 1.23 times the watts (the stock's FM at 13.8 V over 12.0 V) that is 6.7 W: over the 6 W stop from the first moment.
- **Now:** under 432 MHz narrow FM goes by the IF path, on the numbers the other sounds already have there. While `TXC_VU_70_IF_READY` is 0 it is refused there (57, "V/UHF drive not known"), and so is every other sound, which would have been 70, 80 or 81.
- **432 MHz is worked out, not read:** a straight line in log watts between 430.010 (5.45 W) and 446.000 (2.13 W) gives 4.85 W there, and 5.97 W at 1.23 times. It is one constant, `VU70_HZ_CHIP` in `vu_bench.h`; a test holds it to those two readings and to the 5 and 6 W limits.
- **What it costs:** if narrow FM by the BK4819 opens first, 430 to 432 MHz stays shut. Once the IF path is ready it gives 3 to 3.5 W there, and its image is 22 to 24 dB down, which the BK4819's own FM doesn't have. A radio that needs 20 % more drive ends with 79 there.
- **What it doesn't settle:** a radio that gives 1.2 times the watts and is at 13.8 V too would give 7.2 W at 432 by the same line. How far radios differ is not known.
- **Also seen:** the rule itself can settle over 5 W elsewhere. Where level 0 reads just under the 3 W least, level 1 is the next and gives up to 5.4 W. By the line that is just above 440 MHz. It is under the 6 W stop, and the screen says "3 to 5W" there. Not changed.
- As it ships, one word can differ: on a radio whose TX IF was never imported, narrow FM under 432 MHz says 56 where it said 57. Both refuse.

## 3. Every keyed move
**How a frequency moves while keyed.** The dial, a FT-817 set and a channel step all set the dial, and the main loop moves it by one function, `RadioManagement_ChangeFrequency`. A set by the link or by the stock's CAT is dropped while keyed. So the walk is by place, not by way.

**The walk** (`walk.c`, the glue itself and the PA switch's own rule, every switch on in that program alone): one jump or up to 40 dial steps; the power changed before or after the move; results late or none; one move in 20 with a lost write. Radios 0.8 to 1.2 of the drive and 0.85 to 1.23 of the watts. The watts between the frequencies read are drawn, not read. Most watts at any moment:

| From, to | Narrow FM | Wide FM | SSB, CW peaks | What happens |
|---|---|---|---|---|
| 2 m to 2 m | 4.9 | 4.4 | 5.0 | goes on |
| 70 cm under 432, the same | 3.9 | 4.1 | 5.2 | goes on |
| 70 cm from 432, the same | 5.96 | 3.9 | 4.9 | goes on |
| 70 cm under 432 to over it | 4.0 | 3.7 | 5.2 | narrow FM ends, 67; the rest goes on |
| 70 cm over 432 to under it | 5.96 | 3.9 | 5.2 | the same |
| 2 m to 70 cm | 4.6 | 4.7 | 5.0 | ends; FM says 67 |
| 70 cm to 2 m | 5.96 | 4.0 | 5.2 | the same |
| 2 m or 70 cm to HF or 6 m | 4.8, 5.96 | 4.7, 4.6 | 5.0, 5.2 | the same |
| HF or 6 m to 2 m or 70 cm | - | - | - | the same; HF's own watts not looked at |

- On `90fde61b1`: 443,034 moves, none over 6 W, none that went on where it should have ended. AM and data were not walked: they use the rule SSB and CW do.
- Where a move ends the key-up, the figure is what went out before it; no frequency is written at the new place.
- **5.96 W is at 432.000**, level 0 on the radio with 1.23 times the watts. The same walk on `421a031a4` gives **6.70 W** at 430.003 (179,126 moves, 12 of its rows over 6 W).

## 4. Tests
- On `5d6b390af`: 25 host programs, every one that builds from a file this branch changes and those around them: all passed. ARM syntax there: 10 files, 0 errors.
- **Broken copies: 17 of 17 caught** on `90fde61b1`: the review's five; the tries (all of them again, one for the Si5351 too, one for every write); `early` never cleared, not by the next key-up, not by the key's change; 67 not from HF (its whole line, as the new lock now covers half of it), 67 not said; the new lock gone; the edge at 431 MHz, the BK4819 again under it, no row there.
- **Old against new** (`421a031a4` and `90fde61b1`, the last review's 150,000 random key-ups a line, one hash over every write, answer and factor), moves off a band left out: as it ships, the confirm switch let through, and everything ready, all equal outside 430 to 432 MHz. With 430 to 432 in, it differs, as meant.
- **Checks changed, because point 5 changes what they said:** the BK4819's keyed moves in `test_txc_glue.c` go to 432.010 where they went to 430.010, with 4.85 W for 5.45; the paths at 430.010 in it and in `test_txrxswitch.c` expect the IF path; a Watt protection limit there needs 3 W where it needed 6.
- Not run: the full host suite, the panel simulator, a firmware build.

## 5. What still waits on the bench
| Reading | Row | What it decides |
|---|---|---|
| The BK4819's level 0 in narrow FM at 432.010, 433, 435 and 440 MHz, at 12.0 and 13.8 V | none asked for yet | `VU70_HZ_CHIP`: moved, or gone |
| The IF path at 430.010 and from 433 to 446 MHz | 36 and 37 | 3 W under 432, and the gap above it |
| Reflected's counts a watt | 13 | both leasts, the SWR trip, 59 |

## Next
The TX review of `1ea9868f0` and `90fde61b1`, the firmware build, the merge check. The words of 70, 80 and 81, and the manual's 70 cm lines, change when a band opens; they should then say that 430 to 432 MHz is shut in narrow FM, if it still is.

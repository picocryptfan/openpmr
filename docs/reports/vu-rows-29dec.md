# Rows 45 and 46, the stock's watts by voltage, and 70 cm FM made ready but for row 13
29 Dec 2026, branch `vu-70fm-open` from `master` at bfdb8ee96. No radio, nothing keyed by this job, no firmware build. The rows and the stock visit were run by @aramder's side on 28 Dec on one PMR-171, variant 2, into about 40 dB and an analyzer; dBm at the radio's port. "Worked out" is arithmetic. `PMR171_VU_OPEN` stays 0: neither band transmits.

## 1. The rows
| Row | Read, 12.0 V | Bar | Result |
|---|---|---|---|
| 45, 449.990, level 1 | 2.921 W, 2nd harmonic -19.6 dBm, 3rd -21.8 | strays no stronger than the stock's -11.0, at the level the radio settles on | **passed.** A key-up settles here with a least of 1.5 to 2.92 W |
| 45, level 2 | 5.021 W, -15.9 | the same, for a least over 2.92 W | passed |
| 45, level 3 | 6.528 W, -13.0; the strongest other line -17.8 | not used: over the 6 W stop | under the stock's too |
| 46, 442.000, level 1 | 4.695 W, -15.9 | 4.87 W or less | **passed by 0.16 dB: `VU70_HOLD` 0** |

- **How sure row 46 is:** one key-up. The radio's own meter agrees (202 counts, 4.73 W by its line), and the same level read on two days differed by 0.1 dB at most (446.000 and 449.990, levels 0 and 1). A second radio isn't covered. It matters little: a key-up reaches level 1 at 442.000 only with a least over about 3.0 W (level 0 there, worked out), and row 13 should give 2.3. **A repeat isn't needed.**
- **Level 1 is 2.0 times level 0 at 449.990,** where the drive rule's comment has 1.81 at most (`TXC_VU_UP`, 1.85). Worked out from 435 to 450 MHz, on this radio and on one with 1.23 times the watts, and for a least up to 3.2 W: never over 5.9 W. For the transmit review.
- **435.000 on a high supply:** 5.36 W was read at 13.8 V. If ours rises to 14.8 V as the stock does, that is 5.9 to 6.05 W: at 14.8 V a key-up at the very edge could end at the 6 W stop. O7 at 14.8 V too settles it.

## 2. The stock's watts by voltage (narrow FM, 72 key-ups, 1 s in)
| MHz | 12.0 V | 13.8 V | 14.4 V | 14.8 V |
|---|---|---|---|---|
| 144.100 to 147.900 | 11.1 to 11.2 | 14.9 to 15.0 | 16.2 to 16.4 | 17.3 to 17.4 |
| 430.100 | 6.6 to 6.7 | 8.4 | 9.1 | 9.5 |
| 446.000 | 6.7 | 8.2 | 8.8 | 8.9 to 9.1 |
| 449.900 | 6.5 | 7.9 | 8.2 to 8.3 | 8.6 |

- **The tops agreed for later** (2 m 15 W, 70 cm 8 W, once the SWR trip is proven): the stock at 13.8 V, within half a watt. Above that the stock goes on, to 2.4 W more on 2 m and 1.5 W on 70 cm at 14.8 V.
- **Under today's 6 W limit** 70 cm FM gives 2.7 to 4.8 W at full power at 12.0 V (worked out between the readings), where the stock gives 6.5 to 6.7: 1.4 to 4 dB less.
- **Question 210's bar** (our strongest stray no stronger than the stock's strongest, same band and mode), 70 cm FM: ours -15.4 dBm (435.000, 4.76 W), the stock's -11.0 at 12.0 V and -10.0 at 14.8 V (446.000). **Met by 4 dB.** On 2 m the stock's FM gives -5.0 at 12.0 V and -1.9 at 14.8 V. The code keeps 70 cm's -11.0, the stricter.
- **The stock in sideband on 446.000 is still not settled:** its dial came and went between -15 and +38 dBm, and nobody checked that the tone reached the modulator. The line at 99.9 MHz was -1.6 at most, against +18.1 before. `VU70_SB_STOCK_DBM` stays unread, and 70 cm sideband shut.

## 3. What is in the code now
- **`5ab968720` and `d8d333f98`, numbers:** the edge at 435 MHz with 4.763 W read there; `VU70_HOLD` 0, confirmed; strays -15.4 (435.000), -20.1 (440.000), -19.6 (449.990). The watts table has 435.000, 440.000 and 449.990's level 1.
- **Left out of that table, against the brief:** 442.000's level 1 and 449.990's levels 2 and 3. No key-up settles there with the least row 13 should give, and the screen would have offered 5.0 W at 449.990 where 2.9 goes out. `test_txcarrier` now holds the table to what the drive rule settles at.
- **The switch refuses bit 1 for row 13 alone.** `test_vu_waits` holds the exact list: `VU70_CHIP_REV_LINE`, `VU70_CHIP_LEAST_W`, and 449.990's stray signal as long as the least stands at 3.0. With a made-up row 13 (24, 30 or 40 counts a watt) and every other number the file's own, bit 1 builds and its key-ups pass on the watts read.
- **`3095986a7`, the tests that hold the shipped image's answers** have bit 1's beside them. `test_txrefuse` needed none: its words are the same at bit 1. The words with 435 MHz are in [vu-70fm-words.md](vu-70fm-words.md).

**At 0, on `d8d333f98`, it was master's but for numbers nothing reads (now: section 6).** ARM compiler, make's own flags without link-time optimisation, the five firmware objects that take in a changed header: `meters`, `txswitch`, `txrefuse` and `txpolicy` have the same code and data. `txcarrier` differs in its two tables and in the three functions that walk the watts table, which is three rows longer. With the switch at 0 a key-up is refused, and the watts on the screens answered, before that table is asked (`Pmr171TxSwitch_VuLeastW` is 0). From 432 to 435 MHz the path told for narrow FM is now the IF one, as it was under 432: by reading its callers, they ask it for 10 m, for HF's watts table, or while keyed. The cores give the same answer to 774,009 questions (100 to 530 MHz every 5 kHz, nine sounds).

## 4. The radio's own rest (`3eb95b833`, `3602979d2`)
A review found that the meter took 60 counts off both detectors on every radio. One resting at 48 would have tripped at 2 only from SWR 3.3. Now:
- **Each radio reads its own rest** in receive on the band: ten results after an unkey, a band change or the start say nothing (about 0.5 s), then the mean of twenty is the rest (about 1 s), again and again. A short unkey keeps the last one. A keyed result is moved by the difference, so the cuts (66, 72), 2 m's table and the watts all stand on it. In receive nothing moves.
- **Refused, code 85, "TX off: meter not ready, wait":** no rest on this band yet (about 1.5 s after a band change), the means of a run's two halves over 8 counts apart, the run's mean outside 45 to 68, or one result 15 counts outside that. Means are judged, not results: one radio's results at rest go from 43 to 68 by noise alone (707 read, spread 4), and single results judged so would have refused much of the time. That window is what two radios have read at rest on HF: a dead detector is under it, and it bounds what power from outside can lift. A wider one has no reading behind it.
- **At most 4 counts over the lowest rest since the start come off,** as a rest lifted by a nearby transmitter would hide a bad SWR. A rest that truly rises by 10 still reads as none.
- **A key-up with no rest,** which nothing lets through, reads against 45: too much reflected, never too little.

The real SWR the trip acts from, the lowest and highest over rests of 45 to 68, at the least watts row 13 can give (30 counts, 2.31 W; in brackets 21 counts, 3.3 W to 40.5 counts, 1.71 W). Worked out; `test_meters t` prints it:

| Reflected's rest while keyed, beside receive's | Trip at 2 | Trip at 3 |
|---|---|---|
| the same | 2.02 (2.02) | 3.00 (3.00) |
| 4 counts lower | 2.32 to 2.50 (2.28 to 2.52) | 3.24 to 3.78 (3.18 to 3.88) |
| 8 lower | 2.74 to 2.94 (2.70 to 2.96) | 3.78 to 4.38 (3.68 to 4.52) |
| 4 higher | 1.52 to 1.72 (1.48 to 1.74) | 2.36 to 2.78 (2.30 to 2.88) |
| 8 higher | 1.00 to 1.24: a good load ends | 1.98 to 2.36 (1.92 to 2.44) |

**Not known: whether the rest is the same while keyed.** The code can't see a difference: lower, the trip comes late, as in the table; higher, good loads end. **The reading that shows it,** on 446.000: `run.py diag` after a 3 s key-up into the good load, reflected's half of "steady" less reflected's half of "rest". At SWR 1.05 and 3 W only 0.05 counts are real, so all of it is the rest's own move. For forward: levels 0 and 1 with the analyzer's watts, the straight line back to 0 W, less "rest". Three key-ups can't tell two counts from the noise: ten on each radio, against 100 results in receive (`pmr171_txlast` word 19, every 50 ms). The bench's 35 keyed pairs in hand read 60.6 on average. Two counts or less: nothing to do. More: a fixed number for it before bit 1.
Also not known: whether the rest drifts with warmth, and whether a radio that rests elsewhere has the same counts a watt.

**The review's other findings**
- **2, the screen's watts above 12.8 V:** in words, for the manual on the day ([vu-70fm-words.md](vu-70fm-words.md)). The supply isn't in the watts table, and only 435.000 has been read at another voltage.
- **3, `08acb5e8d`:** the 6 W stop says "TX OFF: OVER THE V/UHF LIMIT", true at the edge too.
- **4, `20cdb0e3c`:** an own send in FM reads "70 cm needs mic audio" from 430 to 450 MHz. "FM only" told someone already in FM nothing.
- **Region, `3eb95b833`:** 70 cm FM with no ITU region is refused, "pick a region first": the PA word is another there, and nobody has read its watts.
- The review's patch is in, `37f3bf344`.

## 5. Row 13, and the last hour
**It must read,** on 446.000, own FM, into the known bad load: "rest" and "steady", both detectors, at levels 0 and 1, and the SWR a VNA shows at the radio's end. Into the good load reflected stays near its rest. At 3:1, with detectors alike, 16 counts over it, then 30; at 2:1, 7, then 13.
1. `VU70_CHIP_REV_LINE` = 30 x (reflected less its rest) / ((forward less its rest) x rho²), rho = (SWR - 1) / (SWR + 1), **all from the same key-up**: into the bad load the watts may not be the good load's. Both levels agree within a tenth, or it is read again; and it is worked out from their difference too, 30 x (r1 - r0) / ((f1 - f0) x rho²), where a wrong rest drops out. The build takes 21 to 40.5.
2. `VU70_CHIP_LEAST_W` = 63 / that number, and a tenth more: 30 gives 2.31 W. Under 23.7 counts it passes 2.92 W, and the build stops until `VU70_FM_449_DBM` is -15.9 and its watts 5.02.
3. `PMR171_VU_OPEN` 1. `rm -f build/test_*` first: some test programs aren't rebuilt when only the switch's header changes. Then `make run-vuopen run-vu70 run-vu2m` and the tests of section 6.
4. The words, the transmit review, the build, the merge check. Unmerged until O1 to O3 pass on its own image. **O3 at trip 3 too, with a load over 3.1; O7 at 14.4 and 14.8 V too** ([vu-open.md](vu-open.md)).

**Asked for in the same sitting, one short key-up each:** level 0 at 442.000; 435.000, level 0, at 14.8 V.

## 6. Results
On `3602979d2`. After it the rest is judged by means (a second reader's finding): the nine test programs that use the meter passed again, ARM syntax 56 files, 0 errors; the rest waits for the merge check.
- `make run-vuopen run-vu70 run-vu2m` and 24 more programs that use a changed file: 27 of 27 passed. `test_usbctl` on the refusals 9 passed (a sandbox with no devices), `web/test/oproto.test.js` 23 passed. ARM syntax, normal and receive-only: 48 files each, 0 errors.
- **At 0, beside master (bfdb8ee96):** the real glue at 1,754 frequencies in 15 sounds, by six ways: every key-up and every reason the same. One answer differs: an own send in FM from 430 to 432 MHz (70, now 80). 790,933 meter results, HF keyed and not, V/UHF in receive: bit for bit the same. The 6 W stop's new line shows only while keyed on V/UHF, or with the frequency unknown.
- **Broken copies:** 29 guards undone once each, all caught; the first run let three by, and their tests were mended.
- **Tests changed because the answers did:** `test_vu_open` (70 to 80 for the computer's FM under 435 MHz), three texts in `test_txprotect`, and the tests that key V/UHF read a rest and pick a region first.
- **Not run:** the full host suite, the panel simulator, a firmware build. No new static variable: the rest is in `meters`, listed already.
- **Not known:** row 13; ours at 14.8 V; level 0 at 442.000; how far a second radio is from this one.

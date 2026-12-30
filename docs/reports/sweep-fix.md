# sweep-fix: the SWR sweep as the stock's

29 Dec 2026, branch `sweep-fix` (#526) from ebec911f7, master 911b0d812 merged in (docs only, no conflict). Last code commit 568166dd1. Host tests only: no radio, nothing keyed.

**For the transmit reviewer**
1. A keyed move of the dial (knob, program, app, sweep) now restarts the BK4819's transmit with the drive at 0, about 3 to 4 ms off the air plus the bus writes; the main loop, so every protection, stands still for it (section 2). `txcarrier.c`, `pmr171_txcarrier_glue.c`, `pmr171_pll_glue.c`.
2. **Looser:** a sweep of one pass runs with the SWR trip off, at up to about 5 W, so a bad antenna shows its whole band. What holds it: its own step, checked every pass, and 6 s keyed. The trip is back as soon as the sweep's carrier is gone (section 3). `swrsweep.c`, `pmr171_swrsweep_glue.c`.
3. **Looser:** the sweep's power is its own, whatever the user set, Low power too; Watt protection and a held PA still bound it (section 5).
4. **New power** in a sweep on 30, 15, 12 and 10 m, by the watts table, not a meter.
5. A live sweep keeps the trip, 10:1 over the lowest step. Heat, supply, the TX timer, TX lock, the TX range, split, any key and PTT act in both.
6. The built-in tuner's relays go to the bypass before the key-up and back after the unkey; none moves in TX (section 6). `pmr171_tuner_glue.c`, `sweep_relays`.
7. The least forward power for an SWR is lower than UHSDR's 0.25 W where the detector's rest allows, 0.15 W at least (section 5).
8. Not known: the PA's current and drain voltage into an open or a short (section 3), and whether the curve is right on a radio (section 8).

## 1. The cause, and the wait
- **Ours, before (high).** A keyed move wrote the Si5351 and the BK4819's 0x38 and 0x39, nothing else. The stock never moves without its transmit-on after them (0x30 to 0 and back; `stock-sweep.md` section 1, on its own branch). On HF only the BK4819 moves the carrier, so ours most likely stayed on the first point. **Not proved** on a radio.
- **The wait is 150 microseconds (high; read a second time, by itself).** V3.7.2's transmit-on calls `0x08093c88` with 150 at `0x0805f52a`. That routine counts n times the word at `0x24079198` on SysTick. The word's one writer is `0x08093c68`, called at `0x0802fd40` with 400, and it sets SysTick to the processor clock (its control's bit 2). PLL1 is 16 MHz / 8 x 400 / 2 = 400 MHz, undivided. The millisecond routine `0x08093cc8` is the same one with 1000, n times; the transmit-on doesn't call it. V3.7.7 calls the same kind of routine with 150 (`0x0805f678`) and, in FM by the chip, 200 (`0x0805f6b6`).

## 2. The move (6526c70b8)
- 0x30 to 0, the Si5351, 0x38/0x39, then the stock's transmit-on with 150 µs (`TXC_MOVE_OFF_US`; FM by the chip 200). Every keyed move: knob, program, app, sweep.
- The I/Q drive is 0 around it. **Before: 2 ms**, because sound already made is up to two blocks from the converter (1.33 ms) and `HAL_Delay` counts whole ms. **After: nothing** (it was 10 ms): the stock waits nothing there, and the returned drive reaches the converter 0.7 to 1.3 ms later by itself. The chip's lock time is not known.
- About 3 to 4 ms without drive a move by these figures, plus the bus writes. It was about 162 ms.
- The main loop stands still for it, so no protection acts in it, and no drive goes out. A write that never goes out leaves the drive at 0 and the caller unkeys.

## 3. The whole band, whatever the SWR (370cc3115, 088d0ff63)
- **Aram's reason, answered.** The trip in a sweep over step 1 was our own reviewer's finding and the coordinator's decision (`sweep-power-2`, 24 Dec), not a request in #407; no word on the sweep is in Aram's reviews there. Aram's recorded point (on #160 and #166) is that a higher step with the trip held needs the keyed time looked at, about 26 s then. The answer is the limit below, so it doesn't stand against this.
- **The trip is off during a sweep of one pass** (`swr_scan`), only while the sweep's own carrier is up (`Pmr171SwrSweep_Scan` asks `ts.tune`), so it is back at once however the sweep ends.
- **Two limits of its own.** Power: any level but the sweep's own ends it, checked every pass. Time: 6 s keyed (`SWS_PASS_MS`), then "Took too long: sweep ended".
- **A live sweep keeps the trip** at 10:1 over the lowest step: it has no end of its own.
- Unchanged: heat, supply, the TX timer, TX lock, the TX range, the watt limit, split, any key or PTT, a failed move.
- Over 10 reads ">10" and draws along the top. A point with too little forward but real reflected power is over 10, not unread. Reflected power that reads also stops the climb.
- The chart, the two frequencies under it and the marker go by the range swept (568166dd1): with a TX range narrower than the band they went by the band's edges, so the marker's SWR was another frequency's. A sweep of another band isn't drawn under this band's name. The app's CSV and saved sweeps hold each point's own frequency, so old ones read as before.
- A flat curve is drawn too; the head says "not trusted" and the bottom line "SWR doesn't change: curve not trusted". No line of advice (the owner, 29 Dec).
### What the PA sees at worst
- **By the code:** into an open or a short, at most the step for about 5 W, for 6 s at most (about 3 s expected), after the climb from step 1.
- **Known:** nearly all of that power comes back, and what the PA draws turns to heat. The PA is an RD06HHF1 driving two RD15HVF1. Their datasheets give 48 W of dissipation each for the RD15HVF1 at a 25 °C case and survival of a 20:1 load at 15 W and 15.2 V (`pa-study.md` section 3). The most a whole radio drew in the key-ups logged at 12.0 V is 2.8 A, 34 W, or about 200 J in 6 s. In the sweeps of 29 Dec (about 5 to 6 s keyed, SWR about 2.6 as shown) the PA read 24 to 25 °C (160 m's record; the others not looked at). By its code the stock sweeps at full drive with its trip skipped, about 4.3 s.
- **Not known:** the current at the 5 W step into an open or a short, the drain voltage then, whether a true open is worse than 20:1, and how far the sensor lags the transistor. Aram's bench supply and a deliberate mismatch at step 1, then up, would settle it.

## 4. Time and points
- 25 points, both edges. One result a point, a whole average of 5 reads all begun after the move and its 10 ms settle: as many reads as the stock's.
- One is enough by the runs of 29 Dec: in all five that could show it, the first result after a power step (counts up by a quarter to a half) was within 3 % of the later mean, and never more than 1 % under it. After a move the drive comes from 0, which those runs don't show.
- **Keyed 2.3 s with no climb, 3.1 s with the longest climb seen (11 steps),** plus the key-up's 0.15 s: under the stock's 4.2 to 4.5 s. From a model at the pace of 29 Dec (84 to 87 ms a point), not timed.

## 5. Power, the least forward, the flat guard
As before (05854022b, ed2222d7d): about 5 W by itself, whatever is set, held by Watt protection and a hot PA. The least honest forward is 7 times the reflected reading at rest, held between 0.15 and 0.25 W; a good load then reads 1.64 at most. The flat guard needs a band 2 % wide, every point over 1.80 and five parts within 6 %. The no-power guard passes over reads in the 10 ms after a move.

## 6. The built-in tuner out of line (047e5424c, eeac86f68)
- **The stock** bypasses its tuner before a sweep when it's in (`0x08056d80`). Ours read the antenna through the match.
- **Now:** at a sweep's start the tuner's tick notes where the relays are and sends them to the bypass, only those that differ. The key-up waits until they are there and settled (30 ms). After any end, once out of TX, they go back where they were. The match, its slot, the stored matches and the setting are never touched.
- **Never in TX:** the tick pulses no relay in TX. PTT right after a sweep waits for the match to go back, as it does for any relay move; a TUNE press in that time is refused, as before.
- **Time:** two passes a relay and the settle, before and after: 0.7 s for all 20 at the 17 ms a pass of 29 Dec, worked out, not timed. The longest wait before a sweep gives up unkeyed went from 0.5 to 2 s.
- **Told honestly:** while out, the T isn't green, the status says "Out for the SWR sweep", the links hear "bypassed", and the meter drops the match's trim.
- **Auto tune** starts nothing from a sweep, nor from a transmission that cut one short while the relays were out.
- **A relay that fails:** the planner goes to the bypass for good, as before. The tuner is then told as bypassed, also after a later band change, which used to say matched. Relays given up on the way out: the key-up check refuses the sweep.
- **Two sweeps back to back** (found in review, ee7384166): a second one started in the pass the first ended, the tuner turned off or its match cleared meanwhile, put the old match back in. Its test failed twice without the mend.
- **Power-off:** the relays aren't pulsed on the way down. The start-up sequence sets every one, then the match is recalled. A power-off that doesn't go down puts them back.

## 7. Tests
On 143f3d48b, 0 failed: `test_swrchart` (new: 581 checks; 257 fail on the old page), `test_uiapps`, `test_tuneoff`, `test_tuner_glue`, `test_swrsweep`; ARM syntax 10 files, 0 errors. Before that, on eeac86f68, 15 host tests, 0 failed: `test_swrsweep`, `test_tuneoff`, `test_tuner_glue`, `test_tune_glue`, `test_keygate_glue`, `test_pwrfloor_glue`, `test_pwrcap_glue`, `test_pttwait`, `test_txc_glue`, `test_txcarrier`, `test_vu70g`, `test_vu70g2`, `test_meters_glue`, `test_txprotect`, `test_spur`.

- Tuner: 15 ends (done, MENU, PTT, a hot PA, low supply, a lost carrier, TX lock, 6 s, the live trip, power-off, a refused key-up, and four while the relays move), two sweeps in a row, turned off or cleared during one, failed relays three ways.
- Broken copies: 28, all caught: 15 for the tuner, 13 for the sweep and the move. A 16th showed a condition that did nothing; it is out.
- ARM syntax check since ebec911f7: 33 files, 0 errors, on eeac86f68.
- Panel simulator on eeac86f68: 271 of 271 scenes, a new one of a bad antenna among them (`vswrbad`: 2.6 at the dip, over 10 at the edges, drawn from edge to edge, the high part along the top). Used: the third run (19:59 to 20:08 UTC, its wait for a turn included), alone, in an emptied folder, every file newer than its start. Two runs before it were on at once in one folder (a stop that left the first going), so neither counts.
- Not run: the full suite. The firmware build (`firmware-pmr171` and `-rx`) is in the build queue.

Expectation changed because the behaviour did: `test_txc_glue`'s V/UHF move check now expects no drive (it was the lowered drive) before the first write. A long single sweep ends at 6 s, not the TX timer. The slow-pass reading test sets its own time limit.

## 8. What the radio run must show
1. 40 m, then 80 m, one press of MENU: the counts change from point to point and the dip is where the antenna has it. The same sweep twice gives the same curve.
2. TUNE at the first, a middle and the last frequency: each point's SWR matches its own key-up.
3. The time of a band, the watts on an outside meter, the PA's temperature, the user's power back after.
4. A bad antenna: the whole band drawn, no trip. TUNE right after it into the same: the trip acts.
5. Turn the knob while TUNE is on: no trip.
6. The built-in tuner on with a match: its relays click before and after, the curve is the antenna's, and the match is back (the T green, the same SWR as before).

## Next
1. The merge check: the full suite, the panel simulator and the firmware build on the last commit; then the radio run. `docs/briefs/key-up-wait.md`, `docs/briefs/sweep-app.md`.
2. Left from the review: a key-up asked for in the one pass before the sweep's own goes out at the bypass; a move's write that never goes out is tried 50 times (about 350 ms) before the unkey.

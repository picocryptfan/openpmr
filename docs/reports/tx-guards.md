# Two protections: no power out, and no climb without a reading (25 Dec 2026)

Branch `tx-guards`, from `batch-12`. Code and tests on a computer only: no radio, no key-up, no firmware build. Code: fa6595570, a804628d9; merge of the newer `batch-12`: 5ae97cf82; the tuner test's stand-ins: 5d89a3be4. The review's changes: "After the review".

## No power out (code 77)
- A steady carrier that should give a clear forward reading, and neither detector shows power for half a second (500 ms and 5 results in a row, from the first such result): TX ends by the path every trip uses.
- Words: "TX OFF: NO POWER MEASURED / FILTER, CABLE OR METER FAULT?" on the screen, "TX off: no power measured" for the links (PTT_STATE 77), reason 17 in the trip's record.
- Steady carrier: CW with the key down, FM, TUNE, the tuner's and the sweep's carriers; not FM with USB I/Q, nor TUNE with a digital codec on. One audio block with CW's carrier off starts the time again, so keying never adds up.
- No power: the raw forward count, averaged over a result, is under 100 (about 0.18 W; at rest it is 45 to 68). The band's trim doesn't count.
- **It starts to watch at 3 W**, by the built-in table at the drive in effect (a drive held down by a protection counts as it is). **Under 3 W there is no guard.** The default 5 W is watched. The manual says both.
- In steps, at 12.0 V: CW from step 6 to 13, TUNE from 6 to 13, FM from 7 to 15, by band and power range. 80 m starts last on power range 1: CW and TUNE 13, FM 15.
- Nothing is watched in SSB, AM and the digital modes, on V/UHF, on a board, range or band with no built-in table, on a band with the user's own table, with the calibration not loaded, with the receive supply under 11.5 V or the running average under 11.0 V, in a receive-only image, or on the carrier for an outside tuner.
- Reflected power seen: left to the SWR trip in TUNE, a tune or a sweep, and wherever the SWR trip counts the result. Else, in CW and FM, it is no excuse.
- A blocked signal and a dead forward detector read the same (the detector's rest level), so the words name both. A detector whose reads fail is told apart already: "NO SWR READING".
- No setting turns it off: the SWR, watt and heat trips have none either. Only the TX timer has an off.
- It is checked last, so every other trip keeps its order and words.

## 10 m FM doesn't climb without a reading
- Forward under the meter's floor: the loop may lower its level, never raise it. The first real reading lets it climb as before. The stock climbs there.
- A normal key-up starts at the same level 0 as before. Level 0 gave 14.5 to 14.7 W on the one radio measured (`fm10-power.md`), far over the floor, so the hold shouldn't be met there.
- If the first results do read under the floor, each used to add 1 to the loop's level and now adds 0. The climb adds 2 per result later, about 54 ms each (11 to 100 in 2.4 s, same report), so each such result costs about 27 ms. How many a radio has: not known; the last key-up's record (`first`) shows it.
- 10 m FM is watched by the first protection too, at every step, because its lowest level gives 14.5 W.

## Tests
- On a804628d9: 17 host tests passed (txcarrier, txrefuse, txprotect, meters, txc_glue, meters_glue, pwrfloor_glue, pwrcap_glue, cplload_glue, txpforce, txrefuse_glue, tuneoff, banddrive, bandfollow, fault, acall_glue, chanui_keyed), `web/test/oproto.test.js` 23 of 23, ARM syntax check 172 files, 0 with errors. `test_tune_glue` didn't build there; with its stand-ins added it passes. The full suite and the simulator: not run.
- 19 rules undone once each. 18 were caught by a failing test. The 19th, a second check of the calibration, changed nothing because `wset_in` already refuses it, so it was taken out.
- Changed on purpose in `test_txc_glue`: its blind-meter rows wanted the level at the cap. They now want it held at the start, then at the cap once a reading comes.
- Main loop: one table lookup per full result while a carrier is steady, 2.3 us on this computer with other jobs running. The radio's own time: not measured.

## Bench rows for @aramder (HF port, 50 ohm dummy load, each key-up with their OK)
Write down for each: the mode, the step, the power range, stopped or not, the forward count, the supply volts. Every row but 1 is at 3 W or more by the table, so the guard is watching and "no stop" says something.
1. Receive, no key-up: forward and reflected rest counts (the record's `now` word). Expected: under 100.
2. CW key down 3 s at step 15 on 160, 80, 60, 40, 30, 20, 17, 15 and 12 m. Expected: no stop.
3. CW key down 3 s at step 13 on 80 and 40 m, just over the line. Expected: no stop, and a count far over 100.
4. FM 3 s at step 16 and TUNE 3 s at step 15 on 40 and 80 m. Expected: no stop.
5. CW text at 12 and 35 WPM, 20 s each, step 15 on 40 m. Expected: no stop.
6. FM with USB I/Q as the source, the program silent, 5 s at step 16 on 40 m. Expected: no stop. This is a mode the guard must leave alone.
7. "10 m and 6 m TX" on: FM on 28.5 MHz for 5 s at steps 1, 10 and 25. Expected: no stop, and the watts as in `fm10-power.md`. Write down the record's `first` word.
8. Row 2 on 40 m with the supply at 11.6 V. Expected: no stop.
None makes the protection act: that needs the signal blocked inside the radio, or a forced case in a development build, which isn't written.

## Not sure
- 10 m FM's 14.5 W comes from one radio. One whose lowest level gives under about 0.18 W there would be stopped after half a second. Row 7 on a second radio settles it.

## After the review
Host tests only: no radio, no key-up, no firmware build.
- **High, the line for "no power" (79c03848c).** It was judged after the band's trim, so on a band trimmed to 40 % half a watt read as none. Now the raw count and the 3 W line above.
- The test: `firmware/test/data/carrier-164.txt`, 164 recorded key-ups from two radios, counts and table watts only. Each is run as CW, TUNE and FM: 389 of 492 are watched, 0 stopped. The same watts with a detector at rest: all 389 stopped.
- Left out of it: two empty records, and one key-up of 82 s whose count peaked at 1693 and was at rest (57) in its last 8 results, at a drive the table puts at 20 W or more. The record doesn't hold the mode. Speech that ended fits it; a steady carrier that lost its power would too, and the guard would stop that one. Which it was is not known.
- **Medium, FM with USB I/Q (79c03848c).** Not steady any more. TUNE in FM ignores the I/Q, so it stays watched.
- **TUNE with FreeDV on (79c03848c).** By the code it is no carrier: `TxProcessor_Run` takes the codec's branch before any other, so the tune tone goes through FreeDV's coder, and nothing is sent until more than a frame is waiting. RTTY and PSK send their own signal too. So TUNE with a codec on isn't watched. That TUNE gives no plain carrier there is as before, not changed here.
- **Finding 7 (754741daa).** Reflected power excused the reading in every mode. The review's mend as written took the SWR trip's words in CW where only reflected power is read (a test row caught it), so results the SWR trip counts itself stay its own.
- **Tools (031595014).** `usbctl` has words for 77; `steptable.py` names reasons 16 and 17, and a test compares its list with the firmware's.
- **The five undone rules.** 14.5 W only while the chip's loop runs: 28.5 MHz by the IF path has no least watts, and FM there at a low step isn't stopped (what `packet-bench-2` needs). A CW gap at each of a result's five reads. `CwTx` noting a gap. The fresh start at a key-up (ff06ae0b2). The lower of two trims is gone with the trim.
- 15 changes undone once each, every new rule among them: each is caught by a failing test.
- `test_tune_glue` didn't build from fa6595570 to a804628d9; 5d89a3be4 mended it. It builds and passes on the last merge.
- **Merge 3b00c4eea** (`batch-12` at 7fcf1cf32): no text conflict, one in meaning: `wset_in` now takes the frequency, so `CarrierW` passes it. 4 m has no table, so it isn't watched.
- On 3b00c4eea: 21 host tests pass, ARM syntax check 187 files, 0 with errors, for the normal image and the receive-only one. The commit after it changes a comment only. The two tools' new tests passed on 031595014. Full suite, simulator, firmware build: not run.
- **For `batch-12a`:** 10 m FM's hold stands alone (its 54e654d65, taken back in 13f41cefe; the review found it right). The no-power trip does not: `Pmr171EepromCal_CarrierW` uses `wset_in`, `wattset_on_table` and `Pmr171Meters_RxVolts`, which that branch lacks. With that one function written on its table, the rest (fa6595570, 5d89a3be4, 031595014, 79c03848c, 754741daa, ff06ae0b2, 46fe90f6f) needs nothing of the watts screens (by a search of that branch, not built there). 031595014 alone fails its test there: reason 17 comes with fa6595570.

## Next
The build queue line, not queued: `fwrx tx-guards test_txprotect test_txcarrier test_txc_glue test_meters_glue test_pwrfloor_glue test_txrefuse test_tune_glue`. Then the merge check's full suite and the simulator.

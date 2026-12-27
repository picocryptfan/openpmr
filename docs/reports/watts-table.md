# watts-table: the built-in power table (25 Dec 2026)

Job 1 of setting power in watts, with the low steps (commit 7c06280d1) and the 60 m slot (commit 19841dc2d) as measured. Nothing uses it yet but its test, so nothing changes on the air. No radio was used.

## What is there
- `tools/watts/readings.txt`: the published readings (Aram's CW steps in #411, comments 8048458735 and 8051079556, and those of 25 Dec at 5.3585 MHz, with the drive of each; the FM steps in `power-steps-16dec.md`). `tools/watts/gen_table.py` makes `firmware/wattstab/wattstab_data.h` from it; its header says how each row is worked out.
- `firmware/wattstab/`: `wattstab_drive` (watts to a position), `wattstab_watts` (a position to watts), by model, board variant, power range, band index, supply volts and mode. A position is a CW step with a decimal, at most 25.
- 13 figures a band, 0.1 to 20 W, and the band's top. Range 1 has a row for 12.0 V and one for 13.8 V, read off between; range 0 has one. Only the PMR-171, board variant 2, 160 to 10 m has a table; the rest answer "none".
- Watts are the peak in SSB and AM, the carrier in the others. Levels by `tx-power-b.md`: CW 1, FM 0.875, SSB, digital and tune 1.037, AM 0.976.
- The power range is a setting (store id 12: 5 W is 1, 20 W is 0), not a kind of radio. The two ranges here come from two radios, each read on one range only. Whether the range or the radio makes the difference isn't known: one radio read at one step on 160 m on each range settles it.

## 60 m has two slots
- On the ALL band plan 5.3320 MHz is in the 80 m slot (3.5 to 5.3515 MHz) and 5.3585 MHz in the 60 m slot. On the three ITU plans both are in the 60 m slot (5.332 to 5.405 MHz).
- The power steps give the same drive in both, but the 80 m slot's cap (0.7262, `drive_caps` in `eepromcal.c`) isn't in the 60 m slot. The second channel of the TX record's DAC word is 4.8 % higher in the 60 m slot on this radio: `txsw_stock_drive` works it out from the radio's own calibration. Those entries are each radio's own, so another range 1 radio's two slots may differ by another amount.
- **The readings** (Aram, 25 Dec 01:24 to 01:47 UTC, CW, 12.0 V, 5.3585 MHz): step 5 0.303 W, 7 1.123, 8 2.071, 9 3.431, 10 4.77, 13 10.33, 16 13.61, 20 15.97, 25 17.57. At 5.3320 MHz, step 11: 1.519 W, drive 0.079; no 80 m figure moved for it.
- At one drive the 60 m slot gives more than 5.3320 MHz does, most at low drive: 1.65 dB at 0.050, 1.35 at 0.079, 0.96 at 0.099, about 0.1 at 0.180.
- **The row at 12.0 V** is those readings, from 0.3 W to the top, 17.57 W at step 25. Only 0.1 and 0.2 W are not read: 5.3320 MHz's curve, moved onto step 5. What changed, with the watts the readings give at each position:

| Asked | Before | Now | 13.8 V, before | 13.8 V, now |
|---|---|---|---|---|
| 1 W | 6.8: 1.00 W | 6.7: 0.95 W | 6.8 | 6.7 |
| 5 W | 10.1: 4.91 W | 10.0: 4.77 W | 10.0 | 9.9 |
| 10 W | 12.0: 8.16 W | 12.7: 9.64 W | 11.8 | 12.4 |
| 15 W | 14.5, its end: 11.9 W | 17.5: 14.5 W | 14.0 | 15.2 |

- At the table's figures from 0.5 W up the readings give at most 0.26 dB less than asked, and never more.
- **13.8 V is not measured in the 60 m slot.** Its watts are the 12.0 V ones with 80 m's gain at the same drive. 80 m's drive ends at 0.180, so over position 18 its last gain is held (0.75 dB); the top is then 20.87 W. The other bands gained 0.7 to 1.0 dB at step 25, so up to about 0.2 dB more than asked may come out there. Read since (set E, @aramder, 25 Dec 2026, #406): 10.83 W at step 13, where the table says 11.70, and 21.52 W at step 25, where it says 20.87, 0.13 dB over. Both inside that, so the table stays.
- **Range 0 is not measured on 60 m.** Its row is its 80 m row, drive for drive (each position times 0.7262, within the rounding to 0.1 step), up to 23 W at 16.6; no figure moved. That is the best guess because the two internal levels are the same in both slots on the one range 0 radio known. Its 40 m would ask for more drive at every figure. One key-up at 5.3585 MHz on a range 0 radio, with its drive, settles it.

## The low steps and "never more than asked"
- Every range 1 reading from 0.1 W up (128, both supplies): asked for its watts, the table never takes more than the step it was read at. Rounding to the nearest 0.1 step, as before, could give up to 0.25 dB more. Now they round down, and are lowered where the straight line between two figures would pass over a reading.
- What that costs, by the readings: at most 0.57 dB less than asked at any figure (20 m, 0.2 W), but for 80 m at 0.1 W.
- Range 0's readings have one digit under 10 W and whole watts over it, so half a digit is let by there. It never takes more drive than range 1 at 12.0 V (tested to 11 W).
- 160 m, step 8: 1.107 W read, 1.14 W by the table.
- The 73 key-ups of 20 Dec from 1 W up: -0.71 to +0.68 dB, rms 0.24 (the old table, by the same sum: -0.71 to +0.56, 0.21). The five under 1 W: +0.31 to +1.14 dB, so less came out than the table says.
- A 13th figure, 17 W, was added so the lines near the tops fit. It takes no flash: it uses a spare byte.

## How far off the old table was
Its watts less the new reading, in dB. Minus means more came out than it said. Steps under 0.1 W are left out.
- 160 m: step 4 -0.09, 6 +0.03, 8 +0.25, 9 +0.20.
- 80 m: step 6 +0.31, 8 +0.17, 9 +0.23.
- 60 m, the 5.3320 MHz readings by their drive: steps 7 to 10 +0.05 to +0.38, 13 to 16 -0.02 to +0.11, 20 and 25 -0.22 and -0.20. In the 80 m slot: -0.21 to +0.41.
- 40 m: step 8 +0.07, 9 -0.33. 30 m: step 8 -0.72, 9 -0.77.
- 20 m: step 8 -0.88, 9 -1.04. 17 m: step 8 +0.24, 9 -0.21.
- 15 m: step 8 -0.38, 9 -0.42. 12 m: step 8 -0.19, 9 -0.71.
- 10 m: step 8 -0.28, 9 -0.65.
So reading off across a gap of three steps (7 to 10) was good to about 1 dB. From 30 m up it mostly said too little.

## Tests (`firmware/test/test_wattstab.c`, on commit 19841dc2d)
- All pass, 0 failures, and a rebuild from the readings is the committed file. The table is 480 bytes, as before. No firmware build, no compile for the radio and no full suite were run on this commit.
- New bounds: the counts (128 readings held, 123 within 0.6 dB), 60 m's tops and end, its 12.0 V figures against all nine readings (at most 1.2 % more drive between figures, 5 % less), its 13.8 V gain against 80 m's.
- Undone one at a time in a copy, each made the test fail: the old counts, the two old tops and the old end; the row with step 10 only; the row by 5.3320 MHz's readings; 5.3320 MHz's shape not moved; 13.8 V without its gain, or with it by step; 80 m not held to 5.3320 MHz; no hold at the readings; range 0's 60 m without the cap, or from 40 m; and eight of the row's figures moved by 2 to 6 positions of 0.1, up and down.
- The generator lost the rules that only filled the gaps (40 m's shape, an end under step 25). It made the same table with and without them.

## For job 2 (`watts-power`)
- The 80 m positions have the 0.7262 cap in them: the drive must go on applying it, once. The 60 m slot has none.
- The table holds no limits: 13.8 V tops and range 0's reach over 21 W, so the hold and the protections stay on top of it.
- While `pmr171_txcal.ok` is 0 the range isn't read: pass 0xFF, so no watts are shown. Call it from the main loop only. Narrow FM on 10 m gives about 14.5 W whatever is asked, and 10 m varies across the band (+1.1 dB at 28.0 MHz, -1.6 dB at 28.5).
- Next: a review of 7c06280d1, a9a809fb5 and 19841dc2d. Build, not queued: `fw watts-table test_wattstab test_pwrtab`.

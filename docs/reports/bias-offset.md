# bias-offset: more pre-PA bias on 10 and 17 m, off by default (25 Dec 2026)

A key-up on 10 or 17 m can send a signal at half its own frequency, in windows of drive (#411). On Aram's bench, raising the pre-PA bias toward the radio's own 80 m value left one weaker window of the three, by 17 to 23 dB. This adds the firmware's way to do that, with nothing switched on. No bias value of any radio is in the code, the tests or here. Branch `bias-offset`, from `batch-12b`. No radio was used.

## What is there
- The rule (`txsw_drive_bias`, `firmware/txswitch`): on a table's bands the HF step channel (channel 2) keys at a percentage of the way from the band's own value to the unit's own 80 m value, both worked out from its calibration. Never below the band's own, never above 80 m's, twice the band's own, or the stock's cap for the band. Twice is the stock's own doubling, under 10.1 MHz: without it one wrong 80 m trim, still one the loader takes, carried a made-up unit's 10 m to 4.4 times its own value (the review's finding).
- The table: PMR-171, board variant 2, power range 1, 17 m and 10 m, one line each, both at 0 percent. At 0 every band writes what it wrote before. No reading exists for another variant or for range 0, so they have no row.
- It goes by the stock's band index, as the bias itself does, so a move inside the band keeps the key-up's value. The two indexes reach past the ham bands: 18.07 to 21.0 and 28 to 50 MHz on the ALL list, 16.2 to 19.6 and 28 to 39.9 MHz on the ITU lists.
- 80 m's value not higher, 80 m's part of the calibration missing, or the variant not known: the band's own. A calibration that refuses a key-up today still refuses it.
- The bench image, `tools/build-uhsdr.sh firmware-pmr171-devbias`: Settings › Transmit has the row "10 and 17 m bias" (off, half, full). Off is the table alone. It is in RAM, off at every start, read at the key-up, and can't be changed while keyed. The version reads "dev-bias-" and the commit.
- Every other build lacks the row. `check-pmr171-layout.sh` fails any other image that has it, and `release-files.sh`, `tester-zip.sh` and `publish-firmware.sh` refuse the bench file. The update tools, the app and the web page refuse it by its text on the branch `vubench-refusals` (`tools/test-images.txt`, the one list), not on this one. When the two meet, the list's check replaces this branch's line in each of the three scripts.
- The row's key is 0x1000 + 64 (`codes.md`).

## Heat
Read on one radio (Aram's, range 1) at 12.0 V: 0.3 A more half way and 0.75 A more at 80 m's value with the drive at the bottom of the ramp, and 0.3 to 0.5 A more at its top, at similar output. The top of the ramp was step 18 on 10 m and step 13 on 17 m. Step 25 was not read with more bias.

Extra heat, taking the same extra current at every voltage (13.8 and 15 V are arithmetic, not readings):

| Extra current | 12.0 V | 13.8 V | 15 V | 3 s | 60 s | 110 s (WSPR) |
|---|---|---|---|---|---|---|
| 0.3 A (half, little drive) | 3.6 W | 4.1 W | 4.5 W | 11 to 14 J | 216 to 270 J | 396 to 495 J |
| 0.5 A (top of the ramp, the most read) | 6.0 W | 6.9 W | 7.5 W | 18 to 22 J | 360 to 450 J | 660 to 825 J |
| 0.75 A (full, little drive) | 9.0 W | 10.4 W | 11.3 W | 27 to 34 J | 540 to 675 J | 990 to 1238 J |

- Beside today's loss at 12.0 V: about 11 W keyed with almost no output (1.33 A on 15 and 20 m less 0.38 A in receive, #15), and about 30 W at step 25 (4.0 to 4.3 A for 14 to 16 W). So full bias adds about 80 percent at low power and 12 to 20 percent at the top.
- A WSPR send of 1 W sits at the low end, where the extra is largest: up to about 1 kJ more in 110 s.
- Inside the transistors, by the datasheets in `thermal-review.md`: 9 to 11.3 W more is 41 to 51 °C over the case if one RD06HHF1 takes it all, 12 to 15 °C if the RD15HVF1 pair shares it. Which stage channel 2 feeds is not known.
- If the RD06HHF1 took all of the standing current, today's too, the case would have to stay under 58, 44 and 35 °C at 12.0, 13.8 and 15 V for its 150 °C at full, and under 83, 72 and 66 °C at half. So in that worst case the 70 °C limit does not cover full bias at any of the three, nor half at 15 V. Shared by the pair, it covers both with room.
- The temperature limit still ends TX at its setting, 70 °C at most. Its earlier step-downs help less here: a lower step cuts the drive, not the standing current.
- At step 25, 4.3 A and 0.5 A more is 4.8 A at 12.0 V.

The review doubts that the 0.75 A is standing current: more bias on 80 m drew only 0.09 A more than 15 and 20 m with almost no output (#15). The first bench row, with no drive, settles it.

Not known: how fast the PA warms in 60 or 110 s, how far its sensor is from the transistors, the current at 13.8 and 15 V, the split between the stages, and all of it on another radio. A thermocouple on the case over 60 s, with the supply current each second, settles the first two; the same at each voltage, the third.

## The step and watts tables
- No watts were read with more bias at steps 9 to 14. "Similar output" is for the top of the ramp.
- The nearest reading: the 60 m slot runs channel 2 at 4.8 percent more than the 80 m slot, and gives 1.65 dB more at a drive of 0.050, 1.35 at 0.079, 0.96 at 0.099 and about 0.1 at 0.180 (`watts-table.md`). Steps 9 to 14 on 10 and 17 m are drives of 0.079 to 0.139. So expect more watts than the table says, most at the low steps. How many dB at half or full is not known.
- To read again at the chosen percentage before it goes in: range 1's 17 m and 10 m rows in `tools/watts/readings.txt`, sets A (12.0 V) and B (13.8 V), every step from 5 to 25; range 1's tune step on both bands, chosen for about 5 W or less; narrow FM on 10 m by the direct path; and the watts passed over on 17 m, because the windows move.
- Watt protection takes the forward meter's reading, never the table: `txprotect` includes none of the watts files, and the test now fails if it does. It trips at its setting whatever the table says. A setting of a few watts can give more than was asked until the rows are read again, up to that limit.

## Tests, on the commit named in the hand-back
- `test_biasoff`: 8 models, 6 variants, both ranges, 16 band indexes and 4 settings of the row over 60 made-up calibrations. Outside the table the same words as `txsw_drive_cal`; inside, channel 1 the same and channel 2 between the band's own and 80 m's. Run with the table as it is, and with 30 and 100 percent in it.
- `test_biasoff` also has a made-up unit with every 80 m trim from 103 to 220 in turn, the others right: full stays at twice the band's own. The rule before this mend fails it, and so do two other broken caps.
- `test_txrxswitch_dev`: the whole key-up and unkey through the glue, off, half and full, on variant 2, on another variant and on range 0. The unkey is the same, step for step, and a change while keyed moves nothing.
- `test_biasrow`: the row, its words and its key. `test_keyup_ops`: the recorded key-ups still match.
- 18 broken copies of the rule and the glue were each caught.
- The rows check (`tools/settings-rows-check.py`) fails on store id 995, #318's, on `batch-12b` before this too.

## Before any band has more than 0
The TX review is done (its one finding on the rule is the cap at twice). Still to come: Aram's bench rows, the watts read again, and the owner's yes.

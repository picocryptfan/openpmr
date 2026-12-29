# Bench rows 30, 36 to 38 and 40 to 44 (28 Dec 2026): what they open on 2 m and 70 cm
29 Dec 2026. Reading and arithmetic only: no radio, nothing keyed, no code. The rows were run by @aramder's side on one PMR-171, variant 2, on bench image 64d772279, at 12.0 V into about 40 dB and an analyzer. dBm at the radio's port. "Worked out" is arithmetic on readings, not a reading. The code named is `master` at 166f47df1, where both bands are shut.

## How far each is
| | State | What is left |
|---|---|---|
| **70 cm FM, 435 to 450 MHz, about 3 to 5 W** | nearest | row 13 (reflected) and four short key-ups, all on today's bench image; then numbers, a transmit review and the proof rows O1 to O3 |
| **2 m FM** | row 30 failed: no low power that way | either one more try at low power (section 2, never really made), or the stock's way at about 9 W, which needs reflected on 2 m, the SWR trip seen to act there, and a limit of its own over 6 W |
| **2 m sideband** | waits | a stray signal 1.8 dB too strong at the bottom of the band, the driver's bias (section 4), reflected (row 14) |
| **70 cm sideband** | waits | the stock's own figure, reflected (row 39), two tones, more of the drive curve |

## 1. The rows against their own bars
| Row | Bar | Worst reading | Result |
|---|---|---|---|
| 36, 70 cm weak end | none over 1 W | 0.224, 0.231, 0.651 W; worked out before as 0.23, 0.23, 0.65 | passed |
| 37, between 430 and 446 MHz | nothing over 430.010 at the same drive (1.35, 2.57, 4.11 W) | 433.000: 3.51 W beside 4.11. It falls evenly up the band | passed |
| 38, 449.990 | none set | 2.83 and 3.51 W | read: 3.5 W is within reach at the top end |
| 40, 13.8 V over 12.0 V | 1.23 times | 1.11, at 430.010 and 4.2 W | passed |
| 41, the meter's first moment | - | first 250 ms 1 % under the last | no high start: the 250 ms wait stands, and could be shorter |
| 42, 70 cm FM, least power | 6 W stop | 5.27 W at 432.010, 4.76 at 435.000, 3.50 at 440.000; at 13.8 V 6.18, 5.36, 3.69 | the band's low end is too strong: section 3 |
| 43, two tones on 2 m | third order 25 dB, peak under 4.2 W, strays to +4.8 dBm | 27.1 and 32.1 dB; 0.48 and 2.29 W; +3.7 and +4.7 dBm | passed, the strays by 0.1 dB, which is less than two runs differ by (0.5) |
| 44, 2 m's two ends | +4.8 dBm | 144.010: **+6.6** at 1.33 W, +3.4 at 3.66 W; 147.990: +3.3, +1.1 | **failed at one point of four** |
| 30, 2 m FM, less bias | three steps from 0.5 to 5 W | 8.54 W with the bias knob at its least | **failed**: it isn't a power control |

- **Row 43's strays may read low.** At the higher step the wide sweep shows the dial at +29.1 dBm where the tones' peak is +33.6: two sweeps missed the peak by 4.5 dB, and can miss a stray's too. A zero span on the line settles it.
- **Three weak key-ups on 146.520** (0.002, 0.05, 0.33 W): strongest stray -5.9, +0.5, +3.4 dBm, all under +4.8. **Our key-down is clean:** each stray line steps up once and stays flat (within 0.8 dB), on both bands.
- **Why 144.010 is worse at less power.** The line is the oscillator, 49.95 MHz over the dial, and what leaks into the amplifier hardly changes with our power. Near 1 W the amplifier is steep (1 dB more drive gives 2 to 3 dB more power), which lifts a weak line beside the carrier; when it is nearly full it holds weak lines down. Fitted at 1.2 W, that alone gives 146.520's line within 0.3 dB down to 0.05 W. The bottom end adds 2.1 dB, evenly with frequency (0.83 dB a MHz).

## 2. 2 m FM
- **What sets the power by the BK4819's own FM.** The two bias channels, the register's bias byte and the driver's bias from none to full don't: 8.5 to 11.4 W. The register's gain steps do: nothing, 8.9 W, 10.4 W. The stock changes none of them with its power setting: it moves only the sideband path's drive, and its FM gave 11.41 and 11.42 W at its lowest and highest setting.
- **One control was never tried, though we wrote that it was.** Row 11a asked for the register's seven finer levels at the gain step that gives nothing. The image holds the level to the unit's own, and on 2 m that is 0 (the stock's own copy of the register, read on this radio). So all seven key-ups were the same one. `txcarrier.c`'s comment "at any level: no power control" rests on them. At that gain step with the stock's full bias 14 mW came out, so the threshold is close. Row 48 asks it; it needs a new bench image.
- **If row 48 gives 1 to 5 W,** 2 m FM opens as 70 cm does, under today's 6 W limit. Its strays should be the chip's own: row 30 read the second harmonic at -9.8 dBm, the stock's is -5.0.
- **If not, the stock's way** (question 195). What our firmware needs:
  1. A step of its own in `PMR171_VU_OPEN`, and a row for narrow FM from the microphone, its level fixed: today's loop would climb on a unit whose own level isn't 0.
  2. The lower gain step, 8.9 W, which the release's BK4819 driver refuses today. By the stock's rise (1.33 times at 13.8 V) it is 11.9 W at 13.8 V and 14.1 at 15.0; the stock's own step with full bias is 15.2 and 18.0, over the 15 W limit (worked out).
  3. A limit for each band. The 6 W stop, the top and the watt protection's cap are one number for both today (question 196).
  4. The first moment of the meter: row 30's forward count peaked at 1.98 times what it settled at. The allowance is 1.8 (`TXPR_EARLY_HIGH`), from an earlier 1.76.
  5. Reflected on 2 m (row 14), then the SWR trip seen to act at 9 W into 3:1, on an image that keys 2 m for longer than 1 s.
  6. Watts and strays at 144.010, 146.520 and 147.990 at that setting, and the PA's temperature over minutes: it draws 3.4 A for 9 W out.
- **A correction to the sheet:** row 30's note says watt protection ended the RF after 58 ms at 8.93 W. That was the bench's own guard. Row 30 ran about 770 ms.

## 3. 70 cm FM (step 1)
Strays pass everywhere read: the second harmonic is -13.1 to -20.1 dBm in row 42, the stock's strongest -11.0. At 449.990 and 1.43 W nothing stands over the floor (-22).

| MHz, 12.0 V | Lowest level | One up | Two up | Three up (the stock's) |
|---|---|---|---|---|
| 432.010 / 433.000 | 5.27 / 5.12 W | over 6, worked out | - | - |
| 435.000 | **4.76** | over 6, worked out | - | - |
| 440.000 | **3.50** | 5.3 to 6.3, worked out | - | - |
| 442.000 | 3.0, worked out | 4.8 to 5.4, worked out | - | - |
| 446.000 | 2.13 to 2.18 | **3.95** | 5.71 | 6.86 (8.4 on the stock at 13.8 V) |
| 449.990 | 1.43 to 1.46 | 2.6, worked out | 3.8 to 4.4, worked out | 4.6 to 6.0, worked out |

Bold is the most under the 5 W top. With an 8 W limit all of 430 to 450 MHz fits (430.010: 5.45 W, 6.7 at 1.23 times), and at 13.8 V the stock's own level goes over it near 446 MHz.

**What a normal image needs before `PMR171_VU_OPEN` may be 1:**
1. `VU70_HZ_CHIP` and `VU70_EDGE_HZ` 435000000, `VU70_EDGE_W` 4.763: ready. At 433.000 the build stops (5.12 x 1.23 is over 6). So 430 to 435 MHz stays shut, Europe's FM calling frequency 433.500 with it, until the limit goes up.
2. `VU70_CHIP_REV_LINE` from row 13. The build takes 21 to 40 counts a watt.
3. `VU70_CHIP_LEAST_W`: 63 divided by that number, and a tenth more. 2.3 W if both detectors read alike.
4. `VU70_HOLD`: 0 if the least comes out under 2.7 W, or if row 46 reads 4.87 W or less; else 1.
5. Strays: at the edge -15.4 dBm (4.76 W), above it -20.1 (440.000; the list's 4.85 W becomes 3.50), 446.000 stays. **449.990 is owed** at the level the radio settles on, the first at or over the least (row 45).
6. The least watts read (435.000, 440.000, and row 45's) into `vu_chip_w`. Without them a watt limit of 3 to 4.8 W lets a key-up start and then ends it.
7. The switch to 1, the six tests that hold the shipped image's answers, and the words of `vu-open-words.md` with 435 MHz.
8. A transmit review, both builds, the merge check. The pull request stays unmerged until O1 to O3 pass on its own image, then O4 to O7 and a second radio.
9. "Refuses a power step over 1 on 70 cm" needs no new image: the level byte sets the same thing at step 1, as row 3 did. Rows 45 and 46 use it.

## 4. 2 m sideband (step 2): waits
- **Not as it is:** the build stops on 144.010's +6.6 dBm, as it should. **Not with a power limit:** speech passes through 1 W on its way to any peak. **Not with a frequency limit:** two tones meet +4.8 only from about 146.4 MHz up (worked out), and sideband lives near 144.200, where the same two tones would give about +6.6.
- **Found on the way, before this step may open: the driver's bias.** Every 2 m row by this path was read with it at a quarter of the unit's own (the bench image's rest). A release writes all of it (`drive_put`). So the drive curve, the starting drive, the strays and rows 43 and 44 aren't those of the radio that would ship. At one drive full bias gave 14 mW where a quarter gave nothing, so expect more watts than the curve says. Nothing is out with it: 2 m is shut. I found no review that names it.
- **The size of the mend:** 1.8 dB. First a reading: 144.010 with a half and all of the bias, on today's image (row 47). If the line falls to +4.8, the release keeps its bias and the curve is read again. If not, the release gets the quarter (a small change with its tests), and the stock is read at 144.200 with the same two tones, since its +4.8 dBm is one tone at 146.520 alone. The oscillator below the dial is no cure I expect: its worst line moves towards the filter's pass band at the bottom (not read).

## 5. 70 cm sideband (step 4): waits
- **Ours, strongest stray:** +9.0 dBm at 2.6 W and +12.7 at 4.1 (430.010), +11.8 at 3.5 W (433.000), +10.7 at 3.0 (435.000), +8.4 at 2.4 (437.500), +7.4 at 1.9 (440.000), +8.4 at 2.8 and +10.3 at 3.5 (449.990). It is twice the TX IF under the dial, or the image under about 2 W.
- **The stock's** isn't settled: +6.8, +12.6, +18.1 and +18.1 dBm in four single sweeps with its carrier full. At +12.7 or more ours passes as the build asks it, up to 4.1 W; at +6.8 only to about 0.9 W.
- **Code it needs besides:** as built, from 430 to 446 MHz the drive ends where 440.000 gives 1.9 W and 443.000 1.4, under the least, so key-ups there end as too weak. Row 37's readings go in as curves, and 435.000 to 443.000 needs a few stronger ones.

## 6. The next rows
One sitting on today's image, about 25 key-ups, in this order: 45 (449.990, three levels), 46 (442.000), 13 (reflected by FM), 39 (by the sideband path), 14 (2 m), 47 (bias). 13, 39, 14 and 47 need @aramder's own yes. After it: the stock's sideband on both bands; and a new image for row 48 and two tones at 144.200 and 446.000. That image, once it has `master`, needs `PMR171_VU_CONFIRM` 3, `PMR171_VU_FM_IF` 1 and `PMR171_VU_SB_SOUND` 1.

**Not known:** whether the finer levels give a power control on 2 m. What more bias does to the oscillator's line: two effects pull opposite ways. Reflected on either band. The stock's strays at 144 MHz, and on 70 cm in sideband as a steady figure. The PA's heat on 2 m over minutes. How far a second radio is from this one.

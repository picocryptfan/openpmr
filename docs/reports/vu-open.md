# vu-open: what opening transmit on 2 m and 70 cm takes, written while it is off

28 Dec 2026, branch `vu-open` (#484). No radio, no probe. As it ships `PMR171_VU_OPEN` is 0 and no V/UHF key-up goes through. The words that change on the day are in [vu-open-words.md](vu-open-words.md); how it was first built is in [vu-open-prep.md](vu-open-prep.md), whose three steps this replaces.

## 1. The one switch
`PMR171_VU_OPEN` in `firmware/meters/vu_open.h` is a sum, a bit a step. No bit waits on another, and any sum opens the rows of its bits and nothing else.

| Bit | What keys | By | What it sets |
|---|---|---|---|
| 0 | nothing | - | as it ships |
| 1 | 70 cm: narrow FM from the microphone, from `VU70_HZ_CHIP` to 450 MHz | the BK4819's own FM | `TXC_VU_70_CHIP_READY`, 70 cm's bit of `PMR171_VU_CONFIRM` |
| 2 | 2 m: LSB and USB from the microphone, and TUNE in them | the IF path | `TXC_VU_2M_READY`, `TXSW_VU_2M_OPEN`, 2 m's bit, 2 m out of the stray-signal refusal |
| 4 | 70 cm: the same | the IF path | `TXC_VU_70_IF_READY`, `TXSW_VU_70_OPEN`, 70 cm's bit |

**In no step:**
- **FM by the IF path:** `PMR171_VU_FM_IF`, 0. Its stray signals are 6 to 8 dB over the stock's in FM on 2 m at 2 to 3.5 W, and 17 dB or more over on 70 cm. The cost: no FM on 2 m, and on 70 cm none with the 5 kHz deviation, from the computer, the voice keyer, APRS or packets, or from 430 MHz to `VU70_HZ_CHIP`.
- **CW, AM and data:** nobody has read the stock's stray signals in them. Sideband from the computer, a program, the voice keyer or the radio's own tones counts as data here: `PMR171_VU_SB_SOUND`, 0. That is this job's choice, for the coordinator to change if it should open with sideband.
- **The higher limits (2 m 15 W, 70 cm 8 W):** `TXC_VU_CAP_W` and `vu_watt_cap_w` are one figure for both bands, so each needs its own first, after the SWR trip has been seen to act on both (question 196). The 6 W stop is unchanged.
- **The SWR sweep** on both bands: `TXSW_VU_SWEEP_OPEN`. It keys with the SWR trip at 10.

## 2. What the build waits for
Numbers in `firmware/meters/vu_bench.h`, lists in `vu_open.h`. The bench reads, a job works the number out, the transmit review checks it. Rows are the bench sheet's (`vu-bench-rows.md`, branch `vu-bench-10`).

| Bit | Number, today | Row | Wrong high | Wrong low |
|---|---|---|---|---|
| 1 | `VU70_CHIP_REV_LINE`, 0 counts a watt | 13 | SWR reads low: **the trip comes late or never** | good antennas trip |
| 1 | `VU70_CHIP_LEAST_W`, 3.0 W | 13, worked out | over 2.92 W 449.990 settles at level 2, 5.02 W: the build stops there until its stray signal is typed in | **SWR 2 doesn't show at the least power** |
| 1 | `VU70_HZ_CHIP`, 435000000 Hz: in | 42 | a stretch stays shut that needn't | its lowest level is over 5 W there: key-ups end at the 6 W stop |
| 1 | `VU70_HOLD`, 0: confirmed | 46 | 1 for nothing: 2.7 to 3 W stands, SWR 2 shows from about 2.1 | level 0 just under the least: level 1 follows, 4.7 W at 442 MHz (read) |
| 1 | `VU70_EDGE_W`, 4.763 W: level 0 at `VU70_HZ_CHIP` itself: in | 42 | a stretch stays shut that needn't | key-ups at the edge end at the 6 W stop at 13.8 V |
| 1 | `VU70_EDGE_HZ`, 435000000 Hz, in: the frequency `VU70_EDGE_W` and `VU70_FM_EDGE_DBM` were read at, typed in digits | 42 | the build stops unless it is `VU70_HZ_CHIP` | the same |
| 2 | `VU2M_REV_LINE`, 0 counts a watt | 14 | as bit 1's | as bit 1's |
| 2 | `VU2M_LEAST_W`, 2.0 W | 14, worked out | 79 ("too little power here") where the drive is short | as bit 1's |
| 2 | `VU2M_TONES_READ`, 0 | 43 | sideband opens unseen | - |
| 4 | `VU70_REV_LINE`, 0 counts a watt | 39 | as bit 1's | as bit 1's |
| 4 | `VU70_LEAST_W`, 3.0 W | 39, worked out | 449.990 gives 2.64 W at the last factor read: every key-up there ends with 79 | as bit 1's |
| 4 | `VU70_LOW_READ`, 0 | 36 | the start is too strong | a slower climb |
| 4 | `VU70_MID_READ`, 0 | 37 | over the aim until the meter turns it down | 79 between 430 and 446 MHz |
| 4 | `VU70_SUPPLY_READ`, 0 | 40 | over 1.23 times: the first moment can pass 5 W | none |
| 4 | `VU70_SETTLE`, 250 ms: the meter's wait and the drive rule's, one number | 41 | a slower climb | power turned down on a high reading, SWR read low that long |
| 4 | `VU70_TONES_READ`, 0 | G | sideband opens unseen | - |

- **It also stops on a number out of reason:** reflected under 0.7 or over 1.35 times forward's counts a watt (two detectors alike give 1.3 at most); under 7 counts back at SWR 2 and the least watts, since the meter reads 6 as none; a least of 4 W or more; `VU70_HZ_CHIP` not between 430 and 446 MHz; 1.23 times `VU70_EDGE_W` at 6 W or more; `VU70_HZ_CHIP` moved without its watts read again; a settle time not between 100 and 1000 ms. A wrong number inside those bounds still builds: the review and O1 to O3 are what is left for it. Reflected at half of forward's counts a watt stops the build: every least would double, which the 6 W stop has no room for. On a radio whose reflected detector reads as its forward one, any number inside them still trips on a 3:1.
- **A number the bench confirms as it stands** keeps its row in the list, with a 1 at its end, and the row and date beside it in `vu_bench.h`.

**The stray signals each step rests on,** dBm at the port of one radio on one bench, ours against the stock's strongest on that band in that mode. Each is the analyzer's figure with its 40 dB attenuator added back, never dBc, and the sweep's file is named beside it in `vu_bench.h` as it is typed in, so the reviewer can open it; the files behind the figures already there aren't named in this repository. The build stops where ours is over, where either isn't read, and where ours is more than 20 dB under the stock's: that is the 40 dB forgotten or dBc typed in, before it is a clean radio. A wrong sign, or the highest of several sweeps that scatter, still passes: the review looks at the sweeps. `test_vu_waits` holds the two stock figures already read a second time. The watts are checked too: sideband needs a row on each band at 3.5 W or more, the most a key-up aims at, and no row of narrow FM is under its least.

| Bit | Name | Row, watts | Ours | Stock's |
|---|---|---|---|---|
| 1 | `VU70_FM_EDGE_DBM` | 42, at `VU70_HZ_CHIP` itself, 4.763 | -15.4 | -11.0 (446.000, 6.8 W) |
| 1 | `VU70_FM_LOW_DBM` | 42, 440.000, 3.50 | -20.1 | -11.0 |
| 1 | `VU70_FM_446_DBM` | 3, 446.000, 3.95 | -17.1 | -11.0 |
| 1 | `VU70_FM_449_DBM` | 45, 449.990, 2.92, where a least of 1.5 to 2.92 W settles (level 2, for a least over that: -15.9 at 5.02) | -19.6 | -11.0 |
| 2 | `VU2M_SB_WEAK_DBM` | the three key-ups asked after row 42, 146.520, 0.32 | **not read** | +4.8 (146.520 USB) |
| 2 | `VU2M_SB_1W_DBM`, `VU2M_SB_3W_DBM`, `VU2M_SB_5W_DBM` | 27 and 28 Dec, 146.520, 1.18, 2.99, 5.03 | +4.5, +2.5, -2.5 | +4.8 |
| 2 | `VU2M_SB_LO_1W_DBM`, `VU2M_SB_LO_3W_DBM` | 44, 144.010, 1.2 and 3 | **not read** | +4.8 |
| 2 | `VU2M_SB_HI_1W_DBM`, `VU2M_SB_HI_3W_DBM` | 44, 147.990, 1.2 and 3 | **not read** | +4.8 |
| 4 | `VU70_SB_430_DBM`, `VU70_SB_446_DBM`, `VU70_SB_449_DBM` | 26, 2.57, 2.72, 2.64 | +9.0, +8.4, +8.7 | **not read**: row C |
| 4 | `VU70_SB_430_4W_DBM`, `VU70_SB_446_4W_DBM` | 26, 430.010 at 4.11, 446.000 at 4.16 | +12.7, +12.7 | **not read** |

- 0.3 dB at 1.18 W is less than two runs of one line differ by (0.5 dB). Bit 4 aims at 3.5 W, and nothing was read between 2.7 and 4.1 W, so +12.7 is what the stock's has to reach.

## 3. What the build doesn't wait for
| What | Where | Row | What it decides |
|---|---|---|---|
| 2 m FM by the BK4819 itself | `vu_chip_w` (`txcarrier.c`, 0 W) and a row of its own in `vu_bands` | 30, 31 | a cleaner 2 m FM. At 9 to 11 W it needs the higher limits first (question 195) |
| 70 cm's top end | `VU70_DRIVE_C`, `VU70_LAST_C` | 38 | the least at 449.990 (section 2) |
| Each band's most power | `vu_tops`, `TXC_VU_TOP_W` 5, `TXC_VUF_AIM_W` 3.5, `TXC_VUF_TOP_W` 4.2, `TXC_VU_CAP_W` 6, `vu_watt_cap_w` 6, and curves past 5 W | the stock's and ours at 12.0 to 15.0 V | too high: over what the PA or a supply can give; too low: less than the stock |

## 4. The order on the day
1. The step's numbers and stray signals go into `vu_bench.h`, with their rows. `make run-vuopen` in `firmware`: the made-up numbers still pass, a step that has all its own is keyed on them, and one that hasn't lists what it waits on.
2. `PMR171_VU_OPEN` up by the step's bit. `test_vu_open_own` then runs the switch as it stands on the file's own numbers. In a copy with made-up numbers typed in, `make run-vuopen` passed with bit 1 and with bit 2. With bit 1 nothing fails since 29 Dec 2026: the tests of the image as shipped hold bit 1's answers beside today's ([vu-rows-29dec.md](vu-rows-29dec.md)). Before that, what told of the image as shipped failed: `test_keyup_ops`, `test_meters`, `test_txrefuse`, `test_txswitch_2m`, `test_txswitch_70`, `test_unknown_board`; with bit 2 also `test_spur`, `test_linktxoff_glue`, `test_tuneoff`, `test_txp_glue`, `test_txpolicy`. Those are changed to the new step, never dropped. With bit 4 the review tried it: `run-vuopen` passes, and seven programs fail, all on what the shipped image says: `test_keyup_ops`, `test_txp_glue`, `test_txpolicy`, `test_txrefuse`, `test_txswitch_2m`, `test_txswitch_70` and `test_unknown_board` (its shipped-image part alone: an unknown board is still refused). Eight others didn't build in that copy, with the switch at 0 either, for want of libraries.
3. The words (vu-open-words.md), the transmit review, the firmware build and its merge check.
4. **The step's own pull request stays unmerged until O1 to O3 have passed on the image of its own head.** They are the first proof that the SWR trip acts. O3 failing means the step goes back to off.
5. The rest of section 5, then the second radio. The next step only after they pass.

## 5. What a radio must show
**On the bench, into the load, a yes to each key-up:**

| Row | Do | Pass |
|---|---|---|
| O1 | Before any RF: a PTT in each sound the step leaves shut, on both bands; with bit 1 narrow FM at 430.010 too | each refused with its own words, no RF |
| O2 | The step's own sound (sideband: TUNE) at its two ends and middle, the least and the most watts, 3 s | within 10 % of the watts on the screen, never 6 W, no trip |
| O3 | The 3:1 with the SWR trip at 2, at the least watts, then at the most, in the step's own mode; then the trip at 3, the default, with a load over 3.1 on the VNA (a 3:1 itself may not trip) | each trips within 1 s, and the PA is off. **Fails: back to off** |
| O4 | Watt protection at 2 W, then a key-up that needs more | refused, "watt limit 2W, needs 3W" on 70 cm |
| O5 | The TX timer at 40 s, 70 cm, the PA's temperature written down | ends at 40 s |
| O6 | Keyed, the dial across `VU70_HZ_CHIP` (bit 1) and to the other band | the key-up ends |
| O7 | 13.8 V: O2 at the frequency that gives the most (`VU70_HZ_CHIP`, 430.010 or 147.990). For bit 1 also 14.4 and 14.8 V at 435.000 | under 6 W, and the key-up goes on. If it ends, the edge goes up to 436 or 437 MHz, with its own watts and stray signal read |
| O8 | Bits 2 and 4: speech, 3 s, with the wide sweep | no line stronger than the stock's strongest on that band |

**Then on a second radio, on an antenna that reads under 2:** O1, O2 at the least watts, and one contact or a second receiver that hears a clean signal on each band. How far two radios differ is not known, and this is the first row that shows it.

## 6. What was tested, with the switch at 0 in the image
- `test_vu_open0` to `7`, `test_vu_ways0` to `7`: every sum of the bits, on made-up numbers. Every 5 kHz from 100 to 530 MHz in nine sounds by the cores; then PTT, paddle, CAT and the FT-817, VOX, keyboard, a link's or the radio's own send, TUNE, split (which a shift uses), XIT and keyed moves, 15 sounds at 21 frequencies, through the fork's own key-up text and the whole carrier glue. A scan and a channel set the dial and the sound, and are walked as that, not by their own code. 29 of 29 broken copies were caught (`6b29e9b7a`).
- **The radio's own digital sends** (FT8, JS8, WSPR, SSTV, Olivia, Hell) are known as such before the key-up's checks, not after them: in sideband on 2 m and 70 cm they are refused with 80 before PA9 moves, and their own pre-checks (`Pmr171TxCarrier_OwnNo`) say so before a send starts. The walk asks for them as the radio does, by `Pmr171Ft8_OwnKeyUp`, so it sees when the flag is set. From 1.8 to 54 MHz the same walk finds each key-up in USB and LSB answered alike with and without a send, and the pre-check always silent.
- **The 1750 Hz burst** starts nothing where the BK4819 makes the FM (6 m in narrow FM, 70 cm at bit 1), and says "No tone burst here in narrow FM". It was silent there before, with nothing shown.
- **A bit lifts "values not known" on its own band alone** (`txsw_missing`).
- **The second review's mends (28 Dec):** 24 of 24 broken copies caught, each mend undone alone. WSPR's and A-CALL's pre-checks for Hell got their tests from the third review.
- **The third review's mends (29 Dec):** SSTV asks the band's own rule first, so with the switch at 0 it says 76's words on 2 m and 70's on 70 cm. A picture armed on HF and then tuned to where sideband is the microphone's alone is dropped with "SSTV dropped: mic only here", so the microphone keys; while the band is shut to every sound it stays armed, as before. A PTT within the main loop's one pass after the dial moved can still be refused once with 80. `VU70_EDGE_HZ`, the two tighter bounds and 449.990 on bit 1's list are in section 2. 11 of 11 broken copies caught, each mend undone alone (`feec58e82`).
- **Still builds with a wrong number:** a wrong sign, the highest of several sweeps that scatter, and 70 cm's stock typed in too high. The review looks at the sweeps.
- **449.990 settles at level 1,** 2.92 W, with a least of 1.5 to 2.92 W (row 45, `test_txcarrier`).

## 7. The bench image after its next merge of master
Today's bench image isn't touched. Once its branch takes this one in, 70 cm is refused there (57), and so are FM by the IF path (70) and sideband from the computer (80): rows 14, 36 to 41, 43 and 44 can't key. It then needs three switches in its build: `PMR171_VU_CONFIRM` 3, `PMR171_VU_FM_IF` 1 and `PMR171_VU_SB_SOUND` 1. Two files conflict in that merge (the review's trial). They belong to the bench image alone, never to a release.

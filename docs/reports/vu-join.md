# vu-join: one branch for 2 m and 70 cm transmit, still switched off

26 Dec 2026, branch `vu-join` from `bc1c3dd6e`. No radio, no key-up. **Every V/UHF key-up is still refused**: `PMR171_VU_CONFIRM` is 0 and each hold behind it is as it was. All six parts of the job are in, and the TX review's points (part 7). What is left is the bench's (Next, at the end).

**1. `vu-drive`, in `6b2231fe4`**: merged without a conflict: the drive rule, the meter's table by band, the false SWR's mend (`vu-drive.md`).

## 2. #333 (`vu-pra`), in `93d572367`
- The drive factor by power step on 2 m and 70 cm, FM only, and no drive for a board, band or mode with no row.
- Refusal 70 (V/UHF in a mode other than FM) and 71 (the SWR sweep with split on), in the firmware, the web app and `protocol.md`.
- Every TX pre-check asks at the frequency the key-up will use (split's TX VFO, then XIT): the keyer, CW text and beacon, RTTY and PSK text, Olivia, FT8, JS8, TUNE, A-CALL, Bluetooth and the link.
- The tuner's power-off while keyed unkeys first, then puts the user's mode back. The digital mode box does nothing while keyed.
Master's form kept, where both had one: the wire codes (65 and 66 as on master, 70 and 71 before 72), and CW's and Olivia's sideband rule and Crypt check. `RadioManagement_SetBandPowerFactor`'s V/UHF branch takes the frequency master's 10 m window takes, with XIT.

Left out: `txsw_vu_ref` and `txsw_vu_ref_match`, their test and `docs/reports/vu-pra.md`: a table of one unit's keyed values, which nothing in the firmware called.

## 3. The unkey, in `f9098da57`
- On 2 m and 70 cm the carrier goes down before anything else at the unkey, and before the receive tune changes the path. HF's unkey is unchanged. Left as it is after the review: a failed write during a V/UHF *key-up* refuses only that key-up.
- When the BK4819 didn't hear that write, it is tried again once a main loop turn for 2 s, then the receive writes follow. After 2 s the screen says "CARRIER MAY STILL BE ON, TAKE THE SUPPLY OFF", and says it again to the restart. Key-ups stay refused until a restart either way, as before.

## 4. What the bench found on the meter, in `cc733f7f9`
**The first 250 ms on 2 m.** The forward detector reads up to 1.8 times too high at first, so the SWR reads low. `settle_ms` in the meter's table: 250 on 2 m, 0 on 70 cm. For a result with any read from that time, the watt limit takes it at its reading divided by 1.8. Still over the limit, it counts as over. Else it counts as nothing. So 10 W on 2 m trips in short key-ups too, unless the pauses between them are about 1 s or more, and 5 W doesn't. The SWR trip takes it only where it is over. No SWR is shown or kept in the key-up's record. The drive rule stays at its lowest level until then (`27f4d85ce`).

**The false SWR at low power.** Reflected still counts from 66 up, over the full rest, so nothing real reads lower than it did. New: from 66 to 72 counts the average of the last 8 keyed results (about 0.4 s) decides, for both sides. A steady one reads whole from the first result, and one dip under the cut no longer clears it. From 72 counts up one result is enough. The first result of a key-up is an average of one, so a noisy one can read SWR 2 and more there. Under 72 counts nothing is shown or recorded until 4 results are in. The trip takes them all.

- On 70 cm a good load reads 1.0 at 2 and 5 W, and a true 3:1 about 3 at 2 and 5 W. At 1 W it does so only when the detector rests near 60 or higher: with the rest at 56 a true 3:1 reads 1.0 for as long as the key-up lasts.
- **What the detector can't show:** at 1 W on 70 cm an SWR from 2 to 2.6 is under the cut, as before. The screen said 1.0 there; now it shows no SWR. The trip can't act on it.

### The least power at which SWR 2 shows
From the counts, through the firmware's own `meters_power_vu`. SWR 2 is a ninth of the power reflected. The cut is 66 counts, and the detector rests anywhere from 56 to 64. **Reflected's counts a watt aren't measured on either band.** The table takes them as forward's; if they are half of that, every figure doubles.

| | 2 m | 70 cm |
|---|---|---|
| SWR 2 is sure to show something, within 8 results (about 0.4 s) | 1.8 W | **3.0 W** |
| The same in one result | 2.8 W | 4.8 W |
| A true SWR 2 at 3 W reads | 1.8 to 2.2 | 1.0 to 2.4 |
| A true SWR 2 at 5 W reads | 1.9 to 2.1 | 1.8 to 2.2 |

- So 70 cm doesn't settle under 3 W, nor 2 m under 2 W (part 7). 5 W is the first round step where one result is enough. Even there a reading of 1.8 can be a true 2: read under 1.8 for "under 2".

## 5. The modes, in `096e02582`
- One table by model, band and mode, `vu_modes` in `txswitch.c`: FM only on both bands. To open a mode, add it to its band's row, with its case in `test_txswitch`. Its drive has its own row (`eepromcal_vup_factor`), and three texts say "FM only".
- `Pmr171TxPolicy_CheckTx` asks it last, so the key-up and every sender's check get refusal 70 from there. The chain's, the link's and Bluetooth's own questions are gone. FT8, JS8 and the sweep's whole span still ask before a run starts, from the same table.
- What changes: off FM on 2 m or 70 cm the radio now says 70 before 57 and the checks between them. The protection's and TX lock's reasons still come first. A keyed move from HF onto 2 m in such a mode unkeys and moves on, as before, and the link now hears why.
- TUNE and the tuner key CW, so on 2 m and 70 cm they are refused with 70 even from FM, as they were at the key-up before. For the bench plan.
**As shipped, nothing is driven.** `test_unknown_board` now also keys this unit from all 26 sources, in 7 modes and the 3 TX ranges, every 500 kHz over 144-148 and 430-450 MHz: 27,300 presses, each refused with 57 or 70, with no pin, DAC, expander, relay, bias, codec or carrier write. Turning the switch on makes it fail.

## 6. The I/Q balance, in `c7a069ef6`
- The release had no allowance for the balance in the drive factor, and a tune put off by the 50 ms rule brings the new band's balance in after the factor was set, on HF too. So the balance could raise one side over the factor: 4.7% inside the points, without limit above 29.65 MHz.
- Now transmit's balance carries its own allowance: I to Q in the same ratio, neither ever over 1. So no balance, early or late, puts a tone over the factor. With no row set nothing changes. With a row at the end of its range about 9% less power goes out.
- Transmit above the highest point that is set holds that point's value, whichever it is: with only 80 m and 40 m set, 20 m takes 40 m's. Between the points it is UHSDR's line.
- **Receive is unchanged on every band, 6 m, 2 m and 70 cm too.** Its two rows are 80 m and 10 m, and someone may have set them by ear on 6 m with UHSDR's line. Holding could make that worse.
- Left: below the lowest point set, UHSDR's line still runs on. With only 10 m's two points set, 80 m gets a poor balance, but no more drive.

## 7. The TX review's points
| Point | Commit | What changed |
|---|---|---|
| M1 | `e8e1be761` | The app's PTT counted XIT twice, on HF too: within twice the XIT of a band edge it was refused. The merge brought it in; no release has it. `test_vfoctl_glue` now runs the check through the key-up's own sum, at 20 m's edges, on both VFOs and in split |
| S2, S3 | `94ddf19fa` | Part 4's rules for a key-up's first results |
| S4 | `e4e46097b` | V/UHF only: when the BK4819 doesn't hear the first carrier-off, PA9 goes low before the other tries |
| S1 | `9c815f005` | The least watts, below |
| Can wait 1 | `ad91dfc34` | Feld Hell's two checks ask at the key-up's frequency |

**The least watts (S1).** One number in the band's table, `least_w` in `txcarrier.c`: 3 W on 70 cm, 2 W on 2 m. Both wait on the bench (reflected's counts a watt).
- A step or a power hold that asks for less is raised to it. A level that reads under it is left for the next one, which can't reach 6 W from there. So step 1 at 446 MHz gives about 3.9 W, not 2.2.
- When no level up to the unit's own gives it, or no power is read, TX stops after 8 results (about 0.4 s, 0.65 s on 2 m, 1.1 s at most). The screen says "TX OFF: TOO LITTLE POWER HERE, A BAD SWR WOULD NOT SHOW", and the link gets 79. It can't be known before the key-up.
- The Power row says "step 5, ~3W MIN": what the last key-up within 500 kHz settled at, or the rule's aim before one. While V/UHF is refused the row is as it was. The app still gets no watts for V/UHF.

**Room in flash.** `cbf8b1531` moves JS8's receive decoder, the satellite sums and the sunrise sum to sectors 8-11. The ARM compiler gives 15.8 KB for them. By the last image's own calls none is reached from an interrupt, reaches the store's writes or has its address taken. The build failed its layout check before, with 61,604 B free in bank 1 for 65,536.

## Tests
- On `9c815f005`: 89 host tests that use a changed file, 0 failed; the 90th, `test_spur`, didn't link and passes on `e93f4b5c8` with its two stand-ins. The tests changed after that ran again on their own commits.
- 37 undone forms of the review's points, in a copy: all 37 caught, the last 4 on `23b682e3e`. The first job's 35 were caught on `27f4d85ce`.
- On `23b682e3e`: the ARM compiler, syntax only, 51 files each for plain, dev and receive-only, 0 with errors. `tools/layout-negtest/bank2-negtest.sh` on `cbf8b1531`: 57 of 57.
- `tools/panelsim/check.py` on `23b682e3e`: 273 of 273 scenes pass. `web/test/oproto.test.js` and the tools' tests of the refusal words and trip names: 0 failed.
- Not run: a firmware build (so the layout check on the image isn't known yet), the full suite, anything on a radio.

## Next
1. The bench: the reflected counts a watt on both bands, 2 m's power control, and what a key-up under 3 W on 70 cm is allowed for.
2. The build with its layout check, and a second look by the TX review at part 7. `least_w` follows the bench's reflected figure: if that is half of forward's, both numbers double.
3. Then the drive's numbers, and `PMR171_VU_CONFIRM` last.

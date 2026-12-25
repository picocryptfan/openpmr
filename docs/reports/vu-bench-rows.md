# V/UHF bench rows (25 Dec 2026)

**For rows 7 on: the image of commit 57d63f343 of branch `vu-bench`, sha256 `8995a92ef6150b56e2c85b0f829b0e5e63089e077a56fd941795e534999011a1`, built with `tools/build-uhsdr.sh firmware-pmr171-vubench`.** Its start-up screen shows 57d63f343; its firmware is that of 2331c2eec, and only this sheet changed after it. A TX review has read 3e713ef63 and 2331c2eec (25 Dec 2026): no value of the four bytes gives more drive than the image of rows 1 to 6. Rows 1 to 4 and 6 were passed on 25 Dec 2026 with the image of 9f549835f, sha256 `e51729c8d7a8d25a8ca49fb737f0b17aa186c9e4bbe7731059e892021b94fee5`. The report is `vu-bench.md` beside this file.

New in this image: two bytes in `pmr171_vub_knobs` that only lower the drive, the watts and counts at the highest SWR in the key-up's record, and no more false SWR from a reflected detector at rest. `pa_level` and `ch1_shift` work as before.

**2 m gives 10 to 11 W with the two new bytes at rest, whatever `ch1_shift` is (row 2). Set `ch2_pct` or `gain` before a 2 m key-up that is meant to be lower, and read it back.**

For @aramder's bench only: PMR-171, board variant 2, the V/UHF port into about 40 dB and the spectrum analyzer, 12.0 V, @aramder there and saying yes to each key-up. Ham bands only: 144.010 to 147.990 and 430.010 to 449.990 MHz.

The firmware holds these by itself: FM only, step 1 only, 2 m off after 1 s, 70 cm off after 3 s (both from the key-up; the RF starts at least 0.2 s into it), 30 s between key-ups. A press at the radio (panel or mic PTT) during the 30 s starts the wait over, so a held one can't key by itself when it ends; a refused press over CAT doesn't (seen on the bench, 25 Dec 2026). A key-up in the wait is refused as "busy" (51). Watt protection acts at 6 W on both bands, and the setting can't raise that.

The image goes on by probe only. Never copy it to a stick: the tools that make a stick refuse it, but the radio's own loader takes any file named `FW-NEW.bin` without a look.

## Before anything is keyed: write each answer down
- [ ] Supply at 12.0 V, its cut-off (over-current protection) at about 5.5 A and its current limit above that. A current limit under the cut-off folds the voltage back first and can restart the radio while it's keyed. The stock drew up to 4.58 A. Unkey if the supply reads under 11.5 V.
- [ ] The load's SWR, measured at the radio's end of the cable at 146 MHz and at 440 MHz. The image can't be relied on to see a bad load, so this is the only check of it.
- [ ] The attenuator's rating covers 12 W for 3 s, at 146 and 440 MHz. It read SWR 1.05 and 1.06 there on 25 Dec; its 50 W is the seller's figure.
- [ ] The Watt protection setting, written down: the cap is the smaller of it and 6 W.
- [ ] The attenuator's cable is on the V/UHF port. The dummy load is on the HF port: this image keys HF as usual.
- [ ] VOX off, and no microphone plugged in. So the key-up comes over USB.
- [ ] The analyzer shows the whole span up to the third harmonic, and somebody can reach the supply's switch.

## Before the first key-up, in receive
1. The start-up screen has the amber line "V/UHF bench: keys 2 m and 70 cm", and its version is "V/UHF bench" and a commit. Write the commit down. If either is missing, stop.
2. The list above is all ticked.
3. SWR trip on at 2, TX timer on, power step 1, mode FM, TUNE not used.
4. FM deviation at 2.5 kHz and the sound source set to the microphone, with none plugged in. With 5 kHz, or sound from USB or line in, the key-up is refused with 58.
5. Over SWD, read `pmr171_vub_check[0]` (146.52 MHz) and `[1]` (446 MHz). Byte 15 is 1, and bytes 16 and 17 are the ones given for the band and the range (byte 10).

   The three values are in the group, not here.

   Any other value: stop. The firmware refuses the key-up too (57).
6. `pmr171_vub_knobs` reads FF 02 64 FF. Set its bytes in receive only, with one-byte writes: a 32-bit write changes all four. Each is taken at the next key-up and stays until it's written again or the radio restarts. The addresses come from your own build's ELF: `pmr171_vub_knobs`, `pmr171_vub_check`, `pmr171_vub_timer`, `pmr171_txlast`.

   | Byte | Name | At a start | What it does |
   |---|---|---|---|
   | 0 | `pa_level` | FF | as before: 1 to 7 raises the BK4819's level from 0, never past the unit's own; anything else is 0 |
   | 1 | `ch1_shift` | 02 | as before, 2 m only: 2 is a quarter on channel 1, 1 a half, 0 all of it; anything else counts as 2 |
   | 2 | `ch2_pct` | 64 (100 %) | channel 2 as a percentage of the unit's own value, 0 to 100, rounded down. Both bands |
   | 3 | `gain` | FF | the gain bits of the BK4819's register 0x36, 0 to 7, 0 the least. A number over the bits it has today (2 on this unit) changes nothing; FF leaves them alone. Both bands |

   A `ch2_pct` over 100, or a `gain` that is neither 0 to 7 nor FF, refuses the V/UHF key-up with 42 ("SWR/timer/watt setting"). Taking it as 100 % would key at full power on a row meant to be low. HF looks at none of the four.

   No value of the two new bytes gives a higher number on channel 2 or in 0x36 than the image of rows 1 to 6 wrote: checked for all 256 of each, on both bands. Whether a lower number always gives fewer watts is not known; rows 7 to 9 are there to find out. Each is written once in a key-up, already lowered. 0x36 goes out before the BK4819's carrier and before either DAC; channel 2 is the last write, as in the stock's order. PA9 goes high before both, as before, with the two DACs at 0.

   **Show that the radio sees your writes, with no RF:** write `gain` 08 and key on 446.000. It must be refused with 42. Then write the row's bytes. The bytes sit in cached memory, so a read-back alone shows the memory and not what the core reads. Do this before row 7 and again before row 10. After each key-up, the high half of word 8 of `pmr171_txlast` is channel 2 as it was keyed.
7. A key-up at 144.000 MHz is refused with 57, and one in USB at 146.520 with 70. Nothing on the analyzer in either.

## Before every key-up
Read back, and go on only if all are right: the four bytes of `pmr171_vub_knobs` are the row's; in `pmr171_vub_timer`, `rest_ms` (bytes 4 to 7) is 0 and `cut` (byte 8) is 0; DOR1 and DOR2 are 0 in receive.

After every key-up, read 52 words from `pmr171_txlast` before the next one. Word 6 is the highest SWR times 100. Words 46, 47 and 48 are forward mW, reflected mW and the raw counts (forward in the low half, reflected in the high half) of the result that gave it. Words 49 to 51 are the same three for the last result. 10 mW forward and 1 mW reflected mean none.

## Rows, one key-up each
For each: watts, supply amps, ADC3 inputs 1 and 2 keyed, DOR1 and DOR2 keyed, the carrier's frequency, the second and third harmonic, how long the RF lasted, and the words on the screen if it ended early.

### Passed on 25 Dec 2026, not to be run again
1. **Passed.** 70 cm, 446.000, at rest: 2.18 W, one carrier, off by itself after 2.81 s. Second and third harmonic at the analyzer's floor, at most -17.5 and -18 dBm.
2. **Passed.** 2 m, 146.520, `ch1_shift` 2, 1 and 0: 10.44, 10.79 and 11.41 W. Second harmonic -6.3, -5.9 and -5.2 dBm, third -27.4, -25.3 and -22.4. Watt protection ended each after 0.65 to 0.74 s. So channel 1 is not the control. At 2 the record had an SWR of 5.37 into a good load: the false SWR, mended in this image.
3. **Passed.** 70 cm, 446.000, `pa_level` 1, 2 and 3: 3.95, 5.71 and 6.86 W. Second harmonic -17.1, -14.1 and -13.9 dBm, third not over the noise, about -30. Watt protection ended the last after 1.19 s.
4. **Passed.** Band ends, at rest: 10.44 W at 144.010, 10.45 W at 147.990, 5.47 W at 430.010, 1.46 W at 449.990. 144.000, 148.000, 430.000 and 450.000 were refused.
6. **Passed.** A second press 21.3 s after a key-up was refused as busy.

### Still open
5. The first part **passed** on 25 Dec 2026: the dial does nothing while keyed, turned by hand, set over CAT or over the link, and the key-up runs to its timer. A PTT held over CAT past the end of the 30 s keyed nothing either. Left: turn the dial while keyed on 446.000, stop a second before the 3 s are up, and look whether the frequency moves after the unkey. It should not: clicks made while keyed are dropped.

### New rows, least power first
The bytes are hexadecimal, `ch2_pct` in the rows is in per cent: 25 is byte 19, 50 is byte 32, 75 is byte 4B, 100 is byte 64. 25 typed as a byte would be 37 %.

Set only the bytes named; the others are at rest (FF 02 64 FF), and the radio restarts after each row. For rows 7 to 11, stop at a second carrier, a harmonic over the stock's by more than 3 dB in dBm, or 6 W.

7. 70 cm, 446.000, `ch2_pct` 75 (byte 4B), then 50 (32), then 25 (19): from what is known, down. At 100 it gave 2.18 W (row 1). Then the same three at 430.010, where 100 gave 5.47 W. Pass: one clean carrier or none at each, and never more watts than at 100. It shows what channel 2 does while the power is low, and whether 430 MHz can go under 5.5 W. Stop if a lower number gives more watts, and wait for our answer before rows 8 to 10.
8. 2 m, 146.520, `ch2_pct` 25 (byte 19). Watt protection can't end a 2 m key-up under about 9.4 W before the 1 s limit does, here and in rows 9 to 11: from 6 W up only the analyzer shows it. Pass: one clean carrier or none. Stop at 6 W or if Watt protection ends it, and go to row 10: channel 2 is not the control.
9. Only if row 8 was under 6 W: 2 m, 146.520, `ch2_pct` 50 (byte 32), then 75 (4B). Pass: the watts rise with it, so channel 2 is the control. Stop at the first one that reaches 6 W.
10. Only if row 8 stopped at 6 W: 2 m, 146.520, `ch2_pct` 100 (byte 64), `gain` 0, then 1. 2 is what it has today, 10.44 W. Pass: under 6 W, so the gain bits are the control. Stop at 6 W; if both reach it, neither is, and 2 m stays shut.
11. The control found, five values from the least that gives a carrier up to 5 W, each written down in per cent and as its byte, at 146.520, then at 144.010 and 147.990. Pass: `(count - 60) / 51` gives the analyzer's watts within 10 % at each. If not, 2 m needs a curve: write the pairs down. Stop at 5 W by the analyzer. With `gain` there may be fewer than five values. The count here and in rows 12 and 13 is word 17 of `pmr171_txlast`, the mean of the last 8 results; words 49 to 51 can hold a read from after the cut.
12. 70 cm, at rest, 449.990, 446.000, then 430.010. Pass: `(count - 60) / 30` gives the analyzer's watts within 10 % at all three. The watts are row 4's; this row is for the counts. Stop at 6 W.
13. 70 cm, 446.000, at rest, into a known 3:1: a 3 dB pad rated for 10 W or more, its far end open, checked on a VNA at 446 MHz first. For this row and the next that pad takes the place of the load, so there is no analyzer. One key-up. The SWR trip is at 2 for this row and the next: at 3, a true 3:1 reads 3.0 at best and may never trip. Check the 3:1 at the radio's end of the same cable, and lay a short pick-up wire near the pad for the analyzer, so a second carrier would show. Pass: the high half of word 17 (reflected) is well over what the same key-up gave into the good load; about 76 if both detectors read alike. From 67 to 72, write it down and ask. "VSWR-HIGH" ending it is a pass too: write down the time. Stop, and don't try more power, if the count stays at 66 or under (no SWR trip can work there, and the band stays shut), or if the supply draws over 4 A.
14. Row 13 on 2 m at 146.520, with row 11's control at 2 W or less and the pad checked at 146 MHz. **First key the same bytes into the good load and read 2 W or less on the analyzer. Then, with no restart and no write, put the pad in its place, read the four bytes back and key once.** After any restart, take the pad off and start this row again: at rest 2 m gives 10 to 11 W, and nothing can be counted on to trip there. Leave it out if row 11 found nothing that low. Pass and stop as in row 13.

What could set 2 m's watts in this image: channel 2 (rows 8 and 9) or the gain bits (row 10). It is not channel 1 (row 2), and the BK4819's level is already the lowest. On the stock the power setting did not.

Harmonics: the stock read -47.0 dBc (second) and -64.3 (third) on 2 m, -51.7 and -69.9 on 70 cm. Those are against the stock's carrier: 11.4 W is +40.6 dBm, so -6.4 and -23.7 dBm on 2 m; on 70 cm take the stock's watts of that key-up. Write ours beside them, in dBm. Expander 2 keyed should read bit 3 on 2 m and bit 4 on 70 cm, as the stock did.

Watts from the counts: (count - 60) / 30 on 70 cm, (count - 60) / 51 on 2 m. The second is from 10.4 W up only. The watts on the radio's screen now come from the same two lines, so they are as good as those are.

## Reflected power is not protected yet
Nothing has measured the reflected detector on V/UHF. The image reads it at the forward side's counts a watt, which is a stand-in, so nothing here can be trusted to trip on a bad load. Watt protection reads the forward side only, and acts about 0.65 s into 2 m's 1 s. So the load check is the only real guard: the load must be on and right before every key-up.

**The false SWR** of row 2 is mended here, by the same change as on the branch `vu-drive` (910bada6e), put in by hand. The rest of both detectors comes off first, and a reflected count of 66 or less reads as none. Leave the SWR trip on. If "VSWR-HIGH" still ends a key-up into the good load, read words 46 to 48. Forward under about 1000 mW with a reflected count just over 66 can be the detector's noise: at that little power a few counts make a high SWR. Write it down and go on only once we have looked. A reflected count well over 66 is not that: check the load.

## Later, once the reflected side is measured and the firmware has been reviewed again
15. Watts and counts by step, from step 1 up, stopping at 6 W.
16. The SWR trip and the TX timer, each made to act. Row 13's pad with the trip at 2 is the plan for the first.

## Stop, and say so in the group
- No carrier, or a carrier on another frequency. Rows 7 to 10 may give no carrier at a low setting: write that down and go on.
- "TX off: TX switching failed", then every key-up refused with "unkey failed, restart" (55): a write to the BK4819 did not go out. It can happen with nothing broken. Restart the radio, set the knobs again, and try once more; a second time, stop.
- RF lasts past the limit, or anything is left on after the unkey. Take the supply off if RF doesn't stop.
- Over 15 W, the supply over 5 A, or 2 m's RF still there 1.1 s after its start.
- "CARRIER MAY STILL BE ON, TAKE THE SUPPLY OFF": the BK4819 did not take its off command for 2 s. The PA is off, and how strong the rest is at the port is not known. Take the supply off, and write down what the analyzer showed. A restart is not a way out: the BK4819 keeps its state through one until our start-up's soft reset reaches it, over the same bus whose writes just failed.
- PA temperature 50 C or more, or the supply under 11.5 V.
- A row's DAC values differ from the ones in the group (channel 2: that value times `ch2_pct` over 100, rounded down), or a harmonic is stronger than the stock's by more than 3 dB, in dBm.
- The radio restarts by itself. On any restart while keyed, watch the analyzer: if a carrier stays, take the supply off.

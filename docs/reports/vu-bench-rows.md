# V/UHF bench rows (25 Dec 2026)

**For rows 7 on: the image of commit 00069cc9c of branch `vu-bench`, sha256 `0b7569a29bd47067527fe50bcd2042268424464ad550c8e347f6e0ca247afff9`, built with `tools/build-uhsdr.sh firmware-pmr171-vubench`.** Its start-up screen shows "V/UHF bench 00069cc9"; its firmware is that of a67ae2c84, and only this sheet and the report changed after it. A TX review has read a84b64566 to a67ae2c84 and this image: safe to key, by this sheet. Don't use the image of 57d63f343: it could miss a byte written over SWD. Rows 1 to 4 and 6 were passed on 25 Dec 2026 with the image of 9f549835f, sha256 `e51729c8d7a8d25a8ca49fb737f0b17aa186c9e4bbe7731059e892021b94fee5`. The report is `vu-bench.md` beside this file.

New since the image of rows 1 to 6: two bytes in `pmr171_vub_knobs` that only lower the drive, the watts and counts at the highest SWR in the key-up's record, and no more false SWR from a reflected detector at rest. `pa_level` and `ch1_shift` work as before.

New since the image of 57d63f343:
- What you read and write over SWD now lies in memory the core never caches, so what you read back is what the core reads. **All its addresses have moved: take them from this image's own ELF.**
- Word 52 of `pmr171_txlast` holds the four bytes the key-up went out by.
- Watt protection takes the larger of the straight line and the stock's curve again, as in rows 1 to 6.

**2 m gives 10 to 11 W with the two new bytes at rest, whatever `ch1_shift` is (row 2). Set `ch2_pct` or `gain` before a 2 m key-up that is meant to be lower, and read it back.**

For @aramder's bench only: PMR-171, board variant 2, the V/UHF port into about 40 dB and the spectrum analyzer, 12.0 V, @aramder there and saying yes to each key-up. Ham bands only: 144.010 to 147.990 and 430.010 to 449.990 MHz.

The firmware holds these by itself: FM only, step 1 only, 2 m off after 1 s, 70 cm off after 3 s (both from the key-up; the RF starts at least 0.2 s into it), 30 s between key-ups. A press at the radio (panel or mic PTT) during the 30 s starts the wait over, so a held one can't key by itself when it ends; a refused press over CAT doesn't (seen on the bench, 25 Dec 2026). A key-up in the wait is refused as "busy" (51). Watt protection acts at 6 W on both bands, and the setting can't raise that.

The image goes on by probe only. Never copy it to a stick: the tools that make a stick refuse it, but the radio's own loader takes any file named `FW-NEW.bin` without a look.

## Before anything is keyed: write each answer down
- [ ] Supply at 12.0 V, its cut-off (over-current protection) at about 5.5 A and its current limit above that. A current limit under the cut-off folds the voltage back first and can restart the radio while it's keyed. The stock drew up to 4.58 A. Unkey if the supply reads under 11.5 V.
- [ ] The load's SWR, measured at the radio's end of the cable at 146 MHz and at 440 MHz. The image can't be relied on to see a bad load, so this is the only check of it.
- [ ] The attenuator's rating covers 12 W for 3 s, at 146 and 440 MHz. It read SWR 1.05 and 1.06 there on 25 Dec; its 50 W is the seller's figure.
- [ ] The Watt protection setting, written down: the cap is the smaller of it and 6 W. The Power meter scale too: 100 % is right here, and a high one makes the cap act sooner.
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
6. `pmr171_vub_knobs` reads FF 02 64 FF. Set its bytes in receive only, with one-byte writes: a 32-bit write changes all four. They are in the DTCM, from 0x2001F100 to 0x2001F2FF (to 0x2001F7FF in the image of e2b239d39); if your ELF says 0x24..., it is the wrong ELF. Each is taken at the next key-up and stays until it's written again or the radio restarts. The addresses come from your own build's ELF, and in the image of 00069cc9c, rows 7 to 14 only, they are: `pmr171_vub_timer` 0x2001F100, `pmr171_vub_knobs` 0x2001F10C, `pmr171_txlast` 0x2001F110, `pmr171_vub_check` 0x2001F1E4. If yours differ, stop.

   | Byte | Name | At a start | What it does |
   |---|---|---|---|
   | 0 | `pa_level` | FF | as before: 1 to 7 raises the BK4819's level from 0, never past the unit's own; anything else is 0 |
   | 1 | `ch1_shift` | 02 | as before, 2 m only: 2 is a quarter on channel 1, 1 a half, 0 all of it; anything else counts as 2. In the image of rows 30 to 32, 3 to 7 are less |
   | 2 | `ch2_pct` | 64 (100 %) | channel 2 as a percentage of the unit's own value, 0 to 100, rounded down. Both bands |
   | 3 | `gain` | FF | the gain bits of the BK4819's register 0x36, 0 to 7, 0 the least. A number over the bits it has today (2 on this unit) changes nothing; FF leaves them alone. Both bands |

   A `ch2_pct` over 100, or a `gain` that is neither 0 to 7 nor FF, refuses the V/UHF key-up with 42 ("SWR/timer/watt setting"). Taking it as 100 % would key at full power on a row meant to be low. HF looks at none of the four.

   No value of the two new bytes gives a higher number on channel 2 or in 0x36 than the image of rows 1 to 6 wrote: checked for all 256 of each, on both bands. Whether a lower number always gives fewer watts is not known; rows 7 to 9 are there to find out. Each is written once in a key-up, already lowered. 0x36 goes out before the BK4819's carrier and before either DAC; channel 2 is the last write, as in the stock's order. PA9 goes high before both, as before, with the two DACs at 0.

   **The check with no RF, before every row and after every restart.** The load and the attenuator are on the port, never the pad. Wait until the 30 s are over (`rest_ms` 0). Write `gain` 08 and key on 446.000, also for a 2 m row. It must be refused with 42. Only 42 goes on. A power step over 1 is refused with 42 too, so look at the step first:
   - 51 is the wait: let it run out and key again.
   - If it keys, the write was missed, and it gives about 2 W on 70 cm. Unkey, stop, and say so in the group.
   - 58 or 70: the deviation, the sound source or the mode went back with the restart. Set FM and point 4 again and repeat the check.
   - Any other answer: stop.

   Then write the row's four bytes and read them back.
7. A key-up at 144.000 MHz is refused with 57, and one in USB at 146.520 with 70. Nothing on the analyzer in either.

## Before every key-up
The check above has been done for this row, with no restart since. **Look at the settings again after every restart: FM, power step 1, SWR trip 2, TX timer on, FM deviation 2.5 kHz, sound from the microphone.** The radio saves a setting 10 s after its last change, in receive only, so a restart sooner than that brings the old one back. The SWR trip then goes to 3, and there a true 3:1 may never trip. Then read back, and go on only if all are right: the four bytes of `pmr171_vub_knobs` are the row's; in `pmr171_vub_timer`, `rest_ms` (bytes 4 to 7) is 0 and `cut` (byte 8) is 0; DOR1 and DOR2 are 0 in receive.

After every key-up, read 53 words from `pmr171_txlast` before the next one. **Word 52 is the proof of the row: the four bytes as the core read them in that key-up, `pa_level` in the lowest byte, so at rest it reads FF6402FF.** If they aren't the row's, the key-up doesn't count for the row: stop, and write down both. EE in a byte means that key-up ended before it was read. A key-up that fails before the radio is in TX isn't recorded at all, and the words are still the last one's: word 1 must be one more than before the key-up. The high half of word 8 is channel 2 as keyed. Word 1 counts the key-ups since the start. Word 6 is the highest SWR times 100. Words 46, 47 and 48 are forward mW, reflected mW and the raw counts (forward in the low half, reflected in the high half) of the result that gave it. Words 49 to 51 are the same three for the last result. 10 mW forward and 1 mW reflected mean none.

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

**Restarts:** restart the radio before each of rows 7 to 14, so every row begins at FF 02 64 FF, then do the check with `gain` 08. No restart inside a row: between two of its key-ups, write the next bytes and read them back. If it restarts inside a row, do the check again before going on; in row 14, start the row again. Set only the bytes named; the others are at rest.

**The first 2 m key-up that goes over 6 W on the analyzer: write down when its RF ended, in ms from the RF's start,** and what the screen said. Row 2's ended after 0.65 to 0.74 s at 10.4 to 11.4 W. Later than that at the same watts: stop.

For rows 7 to 11, stop at a second carrier, a harmonic over the stock's by more than 3 dB in dBm, or 6 W.

7. 70 cm, 446.000, `ch2_pct` 75 (byte 4B), then 50 (32), then 25 (19): from what is known, down. At 100 it gave 2.18 W (row 1). Then the same three at 430.010, where 100 gave 5.47 W. Pass: one clean carrier or none at each, and never more watts than at 100. It shows what channel 2 does while the power is low, and whether 430 MHz can go under 5.5 W. Stop if a lower number gives more watts, and wait for our answer before rows 8 to 10.
8. 2 m, 146.520, `ch2_pct` 25 (byte 19). Watt protection can't end a 2 m key-up under about 9.4 W before the 1 s limit does, here and in rows 9 to 11: from 6 W up only the analyzer shows it. Pass: one clean carrier or none. Stop at 6 W or if Watt protection ends it, and go to row 10: channel 2 is not the control.
9. Only if row 8 was under 6 W: 2 m, 146.520, `ch2_pct` 50 (byte 32), then 75 (4B). Pass: the watts rise with it, so channel 2 is the control. Stop at the first one that reaches 6 W.
10. Only if row 8 stopped at 6 W: 2 m, 146.520, `ch2_pct` 100 (byte 64), `gain` 0, then 1. 2 is what it has today, 10.44 W. Pass: under 6 W, so the gain bits are the control. Stop at 6 W; if both reach it, neither is, and 2 m stays shut.
11. The control found, five values from the least that gives a carrier up to 5 W, one of them between 1 and 2 W for row 14, each written down in per cent and as its byte, at 146.520, then at 144.010 and 147.990. Pass: `(count - 60) / 51` gives the analyzer's watts within 10 % at each. If not, 2 m needs a curve: write the pairs down. Stop at 5 W by the analyzer. With `gain` there may be fewer than five values. The count here and in rows 12 and 13 is word 17 of `pmr171_txlast`, the mean of the last 8 results; words 49 to 51 can hold a read from after the cut.
12. 70 cm, at rest, 449.990, 446.000, then 430.010. Pass: `(count - 60) / 30` gives the analyzer's watts within 10 % at all three. The watts are row 4's; this row is for the counts. Stop at 6 W.
13. 70 cm, 446.000, at rest, into a known 3:1: a 3 dB pad rated for 10 W or more, its far end open, checked on a VNA at 446 MHz first. For this row and the next that pad takes the place of the load, so there is no analyzer. One key-up, in this order: restart, and do the check with the load on. Read 446.000 on the screen. Put the pad in the load's place and key once. **Take the pad off and put the load back before you touch the dial, a byte or the power:** 2 m at rest gives 10 to 11 W, and must never meet the pad. The SWR trip is at 2 for this row and the next: at 3, a true 3:1 reads 3.0 at best and may never trip. Check the 3:1 at the radio's end of the same cable, and lay a short pick-up wire near the pad for the analyzer, so a second carrier would show. Pass: the high half of word 17 (reflected) is well over what the same key-up gave into the good load; about 76 if both detectors read alike. From 67 to 72, write it down and ask. "VSWR-HIGH" ending it is a pass too: write down the time. Stop, and don't try more power, if the count stays at 66 or under (no SWR trip can work there, and the band stays shut), or if the supply draws over 4 A.
14. Reflected on 2 m. Row 11 found no value that gives 1 to 2 W by the BK4819's own FM, so this row goes by the IF path, on another image: "Rows 14, 43 and 44" below. Nothing of it is run on the image of rows 7 to 13.

What could set 2 m's watts in this image: channel 2 (rows 8 and 9) or the gain bits (row 10). It is not channel 1 from a quarter up (row 2; less is rows 30 to 32), and the BK4819's level is already the lowest. On the stock the power setting did not.

Harmonics: the stock read -47.0 dBc (second) and -64.3 (third) on 2 m, -51.7 and -69.9 on 70 cm. Those are against the stock's carrier: 11.4 W is +40.6 dBm, so -6.4 and -23.7 dBm on 2 m; on 70 cm take the stock's watts of that key-up. Write ours beside them, in dBm. Expander 2 keyed should read bit 3 on 2 m and bit 4 on 70 cm, as the stock did.

Watts from the counts: (count - 60) / 30 on 70 cm, (count - 60) / 51 on 2 m. The second is from 10.4 W up only. The watts on the radio's screen now come from the same two lines, so they are as good as those are.

## Reflected power is not protected yet
Nothing has measured the reflected detector on V/UHF. The image reads it at the forward side's counts a watt, which is a stand-in, so nothing here can be trusted to trip on a bad load. Watt protection reads the forward side only, and acts about 0.65 s into 2 m's 1 s. So the load check is the only real guard: the load must be on and right before every key-up.

**The false SWR** of row 2 is mended here, by the same change as on the branch `vu-drive` (910bada6e), put in by hand. The rest of both detectors comes off first, and a reflected count of 66 or less reads as none. Leave the SWR trip on. If "VSWR-HIGH" still ends a key-up into the good load, read words 46 to 48. Forward under about 1000 mW with a reflected count just over 66 can be the detector's noise: at that little power a few counts make a high SWR. Write it down and go on only once we have looked. A reflected count well over 66 is not that: check the load.

## Rows 17 to 23: the IF path and 0x36's bias byte (26 Dec 2026)
**They need their own image: commit d98cf0505 of branch `vu-superhet`, sha256 `29a10c071b37901974fb038e952db15c676afec129842dc654a87843ab5720fd` (`fw-i40h7-pmr171-vubench.bin`), built with `tools/build-uhsdr.sh firmware-pmr171-vubench`.** Its start-up screen shows "V/UHF bench d98cf050". A TX review has read its transmit code (b25c05ab1): safe to key, by this sheet. After that, only this sheet, the report and the place in flash of one receive-only step of the WSPR decoder changed. `tools/test-vubench-refused.sh` on the built image: 22 passed. The addresses, from that image's ELF: `pmr171_vub_timer` 0x2001F100, `pmr171_vub_knobs` 0x2001F10C, `pmr171_txlast` 0x2001F110 (55 words), `pmr171_vub_if` 0x2001F1EC, `pmr171_vub_check` 0x2001F1F4 (it moved). If yours differ, stop. **The stock look below comes first.** The addresses in point 6 of the set-up are the older image's: don't use them here. Everything else above holds for this image too: the load, the list before a key-up, the refusals, the 1 s and 3 s limits, the 30 s, a yes to each key-up. Why, and what each knob does: `vu-superhet.md`.

Two new 32-bit words in `pmr171_vub_if`, in the same DTCM range as the knobs. Write each with one 32-bit write, in receive. They are taken once, at the start of a key-up, and go back to rest at a restart. The low half is the number; the high half is the same number with every bit turned over.

| Word | At a start | The number |
|---|---|---|
| +0 `path` | `0x00FFFF00` | low byte: 0 the BK4819's own FM, 1 the IF path. High byte: 0x36's bias byte, FF what the stock writes |
| +4 `iq` | `0xFFFF0000` | the I/Q factor in ten-thousandths: 4000 at most on both bands (100 on 2 m in the image of d98cf0505, for rows 17 to 23) |

- For another number N: `printf '0x%08X\n' $(( (65535 - N) * 65536 + N ))`.
- A half-written or wrong word, a factor over the band's most, a factor with path 0, or path 1 with `pa_level` or `gain` not FF: refused with 42, nothing keyed (from rows 27 on `gain` may be 0 to 7 there). **So put `gain` back to FF after the check with `gain` 08.**
- `ch2_pct` and `ch1_shift` still work on both paths. Leave them at rest here.
- After each key-up read **55** words from `pmr171_txlast`. On the IF path word 52 reads EE6402EE: `pa_level` and `gain` aren't used there. **Word 53 is the proof of the row:** path in its lowest byte, the bias byte next, the factor's number in the high half, so IF, stock bias and factor 1 read 0001FF01. Word 54 is the highest factor the sound was scaled by, in millionths: 100 times the number. Less than that means the I/Q balance or a power limit lowered it: write it down. If word 53 isn't the row's, stop.
- Keyed, but DOR1 and DOR2 both 0 and no RF: the image's own guard found the factor not set by this key-up's word. Write it down and stop.

**The analyzer's look**, wherever a row asks for it: 1 MHz to 1 GHz, on 70 cm to 1.5 GHz (its third harmonic is over 1 GHz), max hold. If one sweep takes longer than the RF lasts, keep the hold over more key-ups, 30 s apart. Write down in dBm: the dial's frequency; the oscillator, at the dial + the TX IF; the image, at the dial + twice the TX IF; the dial less the TX IF, which on 70 cm no low-pass holds back; two, three and four times the TX IF (three times lies in the 2 m filter, four times is the Si5351's clock) and, on 70 cm, eight times; the second and third harmonic of the dial; and any other line over the floor. The TX IF is this unit's own: it's in the group, not here.

**The second look, close in**, on rows 18 to 21: 100 kHz wide at the dial, resolution 3 kHz or less. **Check first that Frequency Translate is at -12 kHz**: at another setting the leak can land on the dial itself. The exciter's own carrier leak is 12 kHz over the dial and its mirror 24 kHz over. The wide sweep can't tell them from the carrier, and the leak does not fall with the factor. Watts that sit at +12 kHz are the leak, not the carrier: write both down.

**The supply current is part of every pass.** A filter after the PA can hold the oscillator back, so the analyzer shows little while the PA works hard. On 2 m with bias only this radio draws 1.87 A (rows 10 and 11).

**On every row, stop at:** 6 W by the analyzer; a harmonic more than 3 dB over the stock's, in dBm; the oscillator, the image or any other line above -20 dBc once the dial's carrier is over 0.5 W; anything in the list "Stop" at the end. The -20 dBc is this sheet's own choice for a bench into a load, not a limit from a standard. Watt protection acts only about 0.65 s in, and on 2 m can't end anything under about 9.4 W before the 1 s does.

Restart before each row, do the check with `gain` 08 and put `gain` back to FF. Then, **still on 446.000**, write the row's words, read back both of them and the knobs (FF 02 64 FF), and only then set 146.520 for a 2 m row. Any restart in between: start again from the check. The reason: with `gain` at FF and `path` not written yet, 2 m gives 10 to 11 W. Wait a second after the last change of the dial, and leave the TX I/Q rows of the menu off. Refusal 42 also comes from a power step over 1. Keyed by the IF, an expander bit (expander 0, bit 2) stays high until a restart. The cut at 1 s or 3 s takes the PA down first; the BK4819 and the Si5351's clock go off a moment later, from the main loop, so a small line can outlast the carrier. If the Si5351's write fails there, its clock stays at its TX value in receive until a restart.

**The stock look, first, and no row from 18 on without it.** It needs no new image: FM with the 5 kHz deviation (or CW, key down), 146.520 and 446.000, at power settings 1, 5, 10 and 20, with both looks, the supply current and `ts+0x44` read beside the watts at each. Setting 1 first, 2 s at most, since the stock has no 1 s limit; stop at 12 W. It is the stock's own signal by this path. Nothing measured says yet what this path gives at a factor: the image's most, 100 and 4000, come from stock readings in narrow FM, which doesn't use the factor. So on rows 20 and 21 **the highest number is the largest `ts+0x44` that gave 6 W or less here**, never over the image's own most. If the stock's watts don't follow its setting, stop: this path isn't the answer.

All watts and dBm in these rows are at the radio's port: on the analyzer, 40 dB less.

17. **No RF.** Before each of the two, read the knobs back as FF 02 64 FF: with `gain` still 08 the refusal is the gain's, not the word's. 146.520, `path` `0x00FEFF02` (its halves don't match on purpose): refused with 42. Then `path` `0x00FEFF01` with `iq` `0xFF9A0065` (101): refused with 42. Pass: both, and nothing on the analyzer. Stop if either keys. (**Not after 8f4c51e36:** the second half keys there. Do the first alone.)
18. **2 m by the IF path, factor 0. Run row 19 before this one:** a `path` that wasn't taken gives 2 W there, and 10 to 11 W here. 146.520, `path` `0x00FEFF01`, `iq` `0xFFFF0000`, 1 s, with the analyzer's look. The screen says "PA TX Power Factor is 0": expected here. With the second look. Pass: every line under +20 dBm (0.1 W), the supply at about 1.9 A, and word 53 is 0000FF01. Stop if a line is over that, **or the supply is over 2.2 A, whatever the analyzer shows**: the oscillator then reaches the PA, and the factor doesn't go up. The RF, if any, starts 0.15 s in.
19. **70 cm the same,** 446.000, with both looks, ended over CAT after 1 s. Same pass, but the supply with bias only was never read here: over 3.0 A is a stop.
20. **2 m, the factor up.** Only if 18 passed. 146.520, `path` `0x00FEFF01`, `iq` in this order: 1 (`0xFFFE0001`), 2 (`0xFFFD0002`), 4 (`0xFFFB0004`), 8 (`0xFFF70008`), 16 (`0xFFEF0010`), 32 (`0xFFDF0020`), 64 (`0xFFBF0040`), 100 (`0xFF9B0064`). The stock was read from 5 to 100 there. Pass: the watts rise with the number, and one of them gives a clean carrier under 6 W: then the factor is 2 m's power control.
    - Twice the factor should be about four times the watts. If a step gave more than four times, or the carrier is over 1.5 W, go up by a quarter of the number at most from there. Over 3.8 W, don't go up again.
    - The analyzer's look at the first number with a carrier, at the first over 1 W and at the last.
    - A jump: this PA went from no carrier to 8.93 W in one step of `gain`. Nothing at one number and 6 W or more at the next: write both down. With a new yes, start again at the lower one and go up by a quarter of it at most.
    - Judge the -20 dBc at the row's highest watts.
    - No carrier at 100: write it down. Then the factor isn't enough at these DACs.
21. **70 cm, the factor up.** Only if 19 passed. 446.000, the same way: 40 (`0xFFD70028`), 80 (`0xFFAF0050`), 160 (`0xFF5F00A0`), 320 (`0xFEBF0140`), 640 (`0xFD7F0280`), 1280 (`0xFAFF0500`), 2560 (`0xF5FF0A00`), 4000 (`0xF05F0FA0`). The stock was read from 200 to 4000 there. Pass, steps, looks, the jump and stop as in row 20.
22. **The bias byte on 70 cm,** the BK4819's own FM at rest, which gave 2.18 W (row 1). 446.000, `iq` `0xFFFF0000`, `path` for bias 00 `0xFFFF0000`, 40 `0xBFFF4000`, 80 `0x7FFF8000`, C0 `0x3FFFC000`, FF `0x00FFFF00`. The look at 00 and at FF. Pass: never more than 0.2 W over row 1's, and word 53 is 0000 with the bias byte and 00 (bias 40: 00004000). Watts that follow the byte: the pin is wired to something. Watts that stay the same at all five: on 70 cm it isn't, or the PA doesn't need it.
23. **The bias byte on 2 m,** the BK4819's own FM. 146.520, the same words, 00 first, then 40, 80 and C0, `gain` at rest. **At FF it gave 10 to 11 W (row 2), so FF isn't run, and 00 may give as much, for the whole 1 s: nothing stops 6 W sooner.** Pass: under 6 W, rising with the byte: it is a control. Stop at the first at 6 W or more; if that's 00, the byte isn't one.

## Rows 24 to 26: the IF path's power on both bands (26 Dec 2026)
Rows 17 to 23 are done, on the image of d98cf0505. On 2 m the factor is a clean, straight control, but 100 gives only 0.16 mW: the PA isn't driven yet. Channel 2 and the bias byte do nothing on either band. On 70 cm the drive has a threshold between 320 and 640, then 1280 gives 0.66 W and 2560 gives 4.34 W.

**They need their own image:** commit 8f4c51e36 of branch `vu-superhet`, sha256 `4d9d3827618b227bbed5fece0841c3722fbe1209f95f2685195fb27bec5e7743`. One number in it is new, the most the factor may be on 2 m: 4000, as on 70 cm. So nothing but the steps below holds the watts on 2 m: a factor far too high gives what the PA can, about 12 W, for the 1 s. The addresses are those of d98cf0505; if yours differ, stop. Everything said above rows 17 to 23 holds: the restart, the check with `gain` 08, the words and the knobs read back on 446.000 first, the looks, the stops, the supply. In place of the stock look's limit, the watts alone say how far to go. Row 17 once more on this image, with 4001 (`0xF05E0FA1`) for its second case: 101 is allowed here.

24. **2 m, the factor up from 100 by a quarter at a time.** 146.520, `path` `0x00FEFF01`, `iq` in this order, never one left out: 125 (`0xFF82007D`), 156 (`0xFF63009C`), 195 (`0xFF3C00C3`), 243 (`0xFF0C00F3`), 303 (`0xFED0012F`), 378 (`0xFE85017A`), 472 (`0xFE2701D8`), 590 (`0xFDB1024E`), 737 (`0xFD1E02E1`), 921 (`0xFC660399`), 1151 (`0xFB80047F`), 1438 (`0xFA61059E`), 1797 (`0xF8FA0705`), 2246 (`0xF73908C6`), 2807 (`0xF5080AF7`), 3508 (`0xF24B0DB4`), 4000 (`0xF05F0FA0`). Watch the supply too: when it leaves 1.9 A, the PA has started. Stop at the first over 3.8 W; also at a line within 20 dB of the carrier once that is over 0.5 W. Pass: at least three numbers in a row give a clean carrier from about 1 to 4 W, rising. The wide look at the first over 0.5 W and at the last.
    - A jump from under 0.1 W to over 3.8 W in one step: write both down, and go back between them by a twentieth at a time, with a new yes.
25. **2 m, the same number at other frequencies.** Row 24's number nearest 2 W, at 144.010, 146.520 and 147.990, twice each, 30 s apart. Pass: every one under 5 W. How much it moves says how the drive rule must start.
26. **70 cm, the steps between.** 446.000, 1280 (`0xFAFF0500`), 1600 (`0xF9BF0640`), 2000 (`0xF82F07D0`), 2500 (`0xF63B09C4`), stop over 5 W. Then the number nearest 3 W at 430.010 and 449.990, **starting there from half that number** and going up by a quarter: 430 MHz gave 2.5 times as much as 446 on the other path. The wide look at each frequency once: how far down the image is (dial + twice the TX IF) decides whether this path can be used on 70 cm at all.

## Rows 27 to 29: a lower oscillator level (27 Dec 2026)
Rows 24, 25 and 26 at 446.000 are done, on the image of 8f4c51e36. The factor is a real power control on both bands: on 2 m 195 gives 0.32 W, 243 gives 1.16 W, 303 gives 2.93 W and 378 gives 4.94 W. What's left is the other lines. At 378 the oscillator (dial + TX IF) is 39.9 dB under the carrier and the dial less twice the TX IF is 40.2 dB under. At 243 the oscillator is only 26.3 dB under. The BK4819 is that oscillator, and until now it always ran at its most here, gain 7. These rows try it lower.

**Use the image of the next part, e2b239d39, for these rows, and its addresses only.** The first image for them, now replaced, was commit bd6690523 of branch `vu-superhet` (its code is 175649c08), sha256 `2041184e07f65b842592b7f80f6405a1b84058b18c2dd035f3f8882e86bf29ec` (`fw-i40h7-pmr171-vubench.bin`), built with `tools/build-uhsdr.sh firmware-pmr171-vubench`. Its start-up screen shows "V/UHF bench bd669052". A TX review of the code and of these rows found nothing to change in the code; its corrections are in the rows. One thing in it is new: **`gain` works on the IF path too.** 0 to 7 sets 0x36's gain bits there, 7 is what the stock writes, FF means 7. Nothing goes over the stock's word. The addresses of that image and of d98cf0505 are wrong for the new one.

What changes against rows 17 to 26:
- **A `gain` of 0 to 7 no longer refuses the IF path.** 08 to FE still refuse with 42, so the check with `gain` 08 stays as it is. `pa_level` must still be FF.
- Word 52 now has the gain byte: FF6402EE at rest, 056402EE with `gain` 05. If its highest byte isn't the row's, stop.
- **Before every key-up here, with the dial on 446.000:** write `iq`, `path` and `gain`, read back both words and the four knobs (FF 02 64 and the gain), and only then set 146.520 for a 2 m row. If `path` isn't taken, the factor alone refuses the key-up with 42. **Never write the gain alone:** after a restart nobody saw, both words are 0 and the radio would key the BK4819's own FM, up to 10.44 W on 2 m.
- **After every restart, set the microphone as the TX audio source and read it back.** It went back to USB by itself on 26 Dec. A refusal with 58 means it isn't the microphone, or the deviation is 5 kHz: nothing is keyed.
- **Stops for every row here, whatever the carrier:** any line but the dial's over +20 dBm (0.1 W; the highest so far is about +13 dBm), a carrier off the dial, or the supply over 3.0 A on 2 m or 4.0 A on 70 cm (2.88 A went with 4.94 W on 2 m, 3.93 A with 4.34 W on 70 cm). The carrier falls on purpose in these rows, so a line can matter more than the carrier. The radio's own meter may not see power at such a line: go by the analyzer and the supply.
- Each key-up is 1 s. 2 m ends by itself; end 70 cm over CAT. Everything else said above rows 17 to 23 holds: the check, the looks, the stops, the 30 s, a yes to each key-up.

At each key-up write down: the watts, the supply, **the radio's own forward count beside the analyzer's watts** (2 m's meter was fitted from 10.4 to 11.5 W only, and its 6 W stop and the later power rule rest on it), and in dBm the oscillator (dial + TX IF), the dial less twice the TX IF, the dial plus twice the TX IF, the TX IF itself, twice and three times it, and the second harmonic. The whole width at every key-up. If one sweep takes longer than the RF lasts, keep max hold over more key-ups.

What we're after, by the group's figure of -16 dBm for each line: the oscillator down by 20 dB at 1 W and by 13 dB at 5 W, and the dial less twice the TX IF down by 13 dB at 5 W.

27. **2 m, the gain down.** 146.520, `path` `0x00FEFF01`, `iq` 243 (`0xFF0C00F3`), `gain` 07, 06, 05, 04, 03, 02, 01, 00 in that order. 07 must give row 24's 1.16 W within 0.3 W: if not, stop, since something else has changed. Stop at the first over 3.8 W, and at the stops above. Also stop at a line within 20 dB of the carrier once that is over 0.5 W. No carrier at a low gain: write it down and go on.
    - **Then at equal watts**, since near 1 W a dB less drive takes 2 to 4 dB off the carrier and one factor can't show which gain is cleaner: at `gain` 05, then 03, then 01, `iq` 243, 303 (`0xFED0012F`), 378 (`0xFE85017A`), 472 (`0xFE2701D8`), 590 (`0xFDB1024E`) and on up row 24's list, never one left out, only until about 1.2 W. Leave a gain when a step up gives no more watts than the last.
    - Pass: at about 1.2 W, a gain with the oscillator's line lower in dBm than at gain 7, and no other line higher.
28. **2 m, the best gain at more power.** Only if 27 passed. The best gain is the one with the lowest oscillator line at about 1.2 W; within 1 dB, take the higher gain. 146.520, that gain, `iq` in this order, never one left out: 303 (`0xFED0012F`), 378 (`0xFE85017A`), then, only while the last one gave under 3.8 W, 472 (`0xFE2701D8`), 590 (`0xFDB1024E`) and on up row 24's list. Start at the factor that gave about 1.2 W at that gain, if it is higher than 303. Stops as in row 27, and stop when a step up gives no more watts than the last. Pass: from about 1 to 4 W, the three lines and the second harmonic each lower, in dB under the carrier, than in row 24.
    - A jump from under 0.1 W to over 3.8 W in one step: write both down and stop the row.
    - Once, at the last factor: zero span over the start of the key-up beside the forward counts by time. The count read about 1.5 times high for the first 250 ms on the BK4819's own FM: does it here too?
29. **70 cm, the gain down.** 446.000, `path` `0x00FEFF01`, `iq` 2000 (`0xF82F07D0`), which gave 2.72 W, `gain` 07 down to 00 as in row 27. 07 must give 2.72 W within 0.5 W. The wide look to 1.5 GHz. Compare each line in dBm and in dB under the carrier, and see whether the dial plus twice the TX IF, 26 dB under the carrier here at gain 7, gets better or worse. Stop over 5 W, or at a line within 20 dB of the carrier once that is over 0.5 W.

**Row 26, what is left:** `gain` FF, at 430.010 and then at 449.990, `iq` 921 (`0xFC660399`), 1151 (`0xFB80047F`), 1438 (`0xFA61059E`), 1797 (`0xF8FA0705`), 2246 (`0xF73908C6`), never one left out. Go up only while the last one gave under 3 W, and stop at the first over that. The wide look at the last of each frequency.

## Rows 27 to 29 again, and N3 to N10: the power rule and the other modes (27 Dec 2026)
**One image for all of them:** branch `vu-bench-9`, built with `tools/build-uhsdr.sh firmware-pmr171-vubench`. Commit e2b239d39, sha256 `8364f891f77af4e2bbb647544eae2e142307d122cd3afa1e9e55c3d083216012` (`fw-i40h7-pmr171-vubench.bin`, 1,312,788 bytes). Its start-up screen shows "V/UHF bench e2b239d3". A TX review read its transmit code (9f04390da; only two build checks changed after it) and found nothing to change there; its corrections are in the rows. It keys rows 27 to 29 and what is left of row 26 with the same words as before. N1 and N2 may be run on it too.

**Most addresses have moved, and an old one is dangerous.** The four knobs are where they were, so the check with `gain` 08 passes with old addresses too. The old place of `pmr171_vub_if` is now inside the 10 ms record: words written there read back right and are never taken, and 146.520 then keys the BK4819's own FM, row 2's 10.44 W. This image's addresses, read from its own ELF:

| Name | Address |
|---|---|
| `pmr171_vub_timer` | 0x2001F100 |
| `pmr171_vub_knobs` | 0x2001F10C |
| `pmr171_vub_rec` | 0x2001F110 |
| `pmr171_txlast` | 0x2001F5C8 |
| `pmr171_vub_more` | 0x2001F6A8 |
| `pmr171_vub_if` | 0x2001F6B0 |
| `pmr171_vub_check` | 0x2001F6B8 |

If you build it yourself, read them again: `arm-none-eabi-nm fw-i40h7-pmr171-vubench.elf | grep -E 'pmr171_(vub_|txlast)'`. If yours differ, stop and say so.

**One more check with no RF, after every restart**, beside the one with `gain` 08: on 446.000 write `path` `0x00FEFF02` and key once. It must be refused with 42. If it keys (about 2 W on 70 cm), the word went to the wrong place: stop. Then put `path` back to the row's.

### The two new words, `pmr171_vub_more`
Written like `pmr171_vub_if`: in receive, one 32-bit write each (`mww <address> <word>` in openocd, read back with `mdw <address> 2`). Both are `0xFFFF0000`, off, at every start. They are taken once, at the key-up's start; what is written later waits for the next key-up. A word half written, or one that doesn't fit the others, refuses the key-up with 42.

| Word | At a start | What it is |
|---|---|---|
| +0 `run` | `0xFFFF0000` | a sum: 1 the power rule drives; 2 a key-up of 3 s, not 1 s; 4 power steps 1 to 25; 8 the other modes, on 146.520 alone; 16 the amplifier's curve left as it is |
| +4 `iq2` | `0xFFFF0000` | the factor's number from 1 s into the key-up, in place of `iq`; 0 none |

| `run` for | Word |
|---|---|
| fixed drive, 1 s (rows 27 to 29, N1, N2) | `0xFFFF0000` |
| N3: 3 s, fixed drive | `0xFFFD0002` |
| N5: the rule, 3 s, steps | `0xFFF80007` |
| N6 to N10: and the other modes | `0xFFF0000F` |
| N7's last: and the curve left alone | `0xFFE0001F` |

- `run` works on 2 m by the IF path only: `path` `0x00FEFF01`, `gain` FF. With the rule `iq` must be 0 (`0xFFFF0000`). On 70 cm any `run` but 0 is refused up to 64d772279 (1f34dc442 takes it on 446.000 by the IF path), so set both words back before rows 26 and 29.
- With `run` set, `iq` and `iq2` go no higher than 378.
- With 8: FM from the computer or with a packet, USB, AM, CW, RTTY and PSK31, on 146.520 exactly. Never LSB, FreeDV, TUNE, 5 kHz deviation, a program's I and Q, or the radio's own FT8, JS8 or pictures. With 16, USB alone.
- A power step over 1 without the 4 is refused with 42. One raised while keyed raises nothing.

**After each key-up read 56 words from `pmr171_txlast`.** Word 53 is `EEEEFF01` with the rule; `0000FF01` there means `run` was missed: stop. Word 55 is `run` in the low half and `iq2` in the high half, as the key-up took them: the row's, or the key-up doesn't count (`00000007` for N5, `0000000F` for N6 to N10, `0000001F` for N7's last). Word 54, the highest factor in millionths, is never over 37800 with the rule. Word 55 at 0 in a row with `run`: it was missed, stop.

**The 10 ms record, `pmr171_vub_rec`:** after the unkey, before the next key-up, `mdw <address> 302`. Word 0 the frequency, word 1 the ms at which `iq2` was taken (0: it wasn't), then 300 words, one for each 10 ms from the key-up: forward's count in the low half, reflected's in the high half, 0 where nothing was read. Single reads, not means. The RF starts about 0.2 s in.

**What stops a key-up here, in every mode:** 3 s from the key-up; the watt limit at 6 W, whole from the first result on; the SWR trip; the supply; the rule's own stop at 6 W, no drive to the key-up's end; and the last limit, on the samples themselves: nothing over what 378 gives in FM, whatever the mode, the sound or the balance. **The watt limit goes by means, so it is no guard against a short peak.** The analyzer's watts and the supply are still what a row stops on: the first over 6 W, over 3.5 A, or an SWR trip. In place of "1.1 s after its start" in the Stop list, 3.1 s with `run` 2.

**Before every key-up, with the dial on 446.000:** write `iq`, `path`, `gain`, `run` and `iq2`, read back all five and the other knobs. For the N rows with `run` set, key once there: it must be refused with 42, since 70 cm takes no `run`. If it keys, stop. (**On 1f34dc442 do this check on 445.900:** 446.000 keys there.) Only then set 146.520. Never the gain alone, as above.

### The order: three restarts
A restart clears all five words, and what the rule has learned. Restart where it says so, do the check with `gain` 08 and put FF back. Between rows of a block no restart is needed, but look at word 1 of `pmr171_txlast` first: it must be the last key-up's. If it isn't, the radio has restarted, and the block starts again.

**Block 1, restart first. Fixed drive.** 27, 28, 29 and what is left of row 26, as above, `run` and `iq2` off. Then:
- **N3. Forward after a step.** 146.520, FM, microphone, `run` `0xFFFD0002`. First `iq` 303 (`0xFED0012F`) and `iq2` 330 (`0xFEB5014A`); then, in a second key-up, 330 first and 303 second. Power step 1. Zero span beside the record. Word 53 shows `iq2`: `014AFF01`, then `012FFF01`; word 55 `014A0002`, then `012F0002`; word 54 33000 both times. Pass: from the first read after the step, no mean of three reads in a row is over 1.1 times the mean 1 s later (both less the rest, 60). Over that: write how high, and for how many ms. Up to 1.5 times for up to 250 ms is what the rule allows for. **Over either: stop here, no N5 to N10.** A low reading that takes more than 100 ms to come up: write it down.
- If 27 and 28 pick another gain: the rule in this image has gain 7's numbers only, so N5 to N10 run at gain 7 or wait for another image. Do N1 at the new gain first.

**Block 2, restart. The rule in FM, before any other mode.** Microphone, `run` `0xFFF80007`, `iq` `0xFFFF0000`.
- **N5. The rule itself.** Steps 1, 13 and 25, in that order, at 146.520, then 144.010, then 147.990, 3 s each. The watts of the last 0.5 s, and the record. Pass, within 10 %: 2.0, 2.8 and 3.5 W at 144.010; 2.0, 3.0 and 3.5 at the other two. Never over 3.85 W on the way; no 79. **Not passed: no N6 to N10.**
- **N6. FM with sound from the computer.** `run` `0xFFF0000F`, 146.520, step 1, the source set to USB. (a) No sound: the watts of step 1 from the microphone within 5 %. (b) A 1 kHz tone at full scale: deviation 2.5 kHz within 10 %, watts within 5 % of (a). (c) A 1200/2200 Hz packet from the radio itself: about 3 kHz, and a second receiver decodes 10 of 10; the ones longer than 3 s are cut.

**Block 3, restart. The other modes.** `run` `0xFFF0000F`, 146.520, the source set to USB and read back.
- **Steps.** N7, N8's 2 m part and N10 at step 25; N9, and everything on 14.200, at step 1. The 3 s cut doesn't hold on HF: unkey 14.200 by hand after 3 s. Back to step 1 at the end of block 2 and of this block.
- **N7. Two tones.** USB, step 25, 700 and 1900 Hz at the same level, 3 s. (a) Right after the restart, before any other key-up. (b) After two FM key-ups of 3 s at step 25. (c) Once more with `run` `0xFFE0001F`, then back to `0xFFF0000F`. Write the third and fifth order under one tone and the peak watts. By the model the peak is 2.2 W, then 2.8, and third order raw about 10 dB. Pass: peak under 4.2 W, third order 25 dB or better in (b), and better than in (c).
- **N8. A quiet voice level.** Within 10 minutes of N7's FM key-ups: one tone at 0, -10, -20 and -30 dB of full scale. Then the same four on 14.200 USB into the HF load at step 1. Pass: each level on 2 m falls by what it falls on HF, within 2, 3 and 5 dB.
- **N9. AM, CW, RTTY, PSK31.** Step 1, on 146.520 and on 14.200. AM with 1 kHz at 30 and 80 %: the carrier a quarter of the peak within 1 dB, depth within 10 points. CW, a string of dits, on 146.520 and on 14.200: a rise and a fall (10 to 90 %) within 1 ms of HF's, and the width 60 dB down no more than 1.25 times HF's. RTTY and PSK31, idle and text: peak watts under 4.2 W.
- **N10. Two loads.** Step 25. N7's two tones after two FM key-ups on the usual load; then two FM key-ups into another load whose SWR at 146.52 has been measured and is under 2; then the two tones again, on the usual load. Write the forward counts on both. Pass: third order 25 dB or better both times.

N4 waits for a load whose SWR has been measured. Its words here: 303, `run` and `iq2` off.

## Rows 30 to 32: channel 1 under a quarter on 2 m (28 Dec 2026)
Why: on the BK4819's own FM 2 m is as clean as the stock's, but gives 8.93 W at the least (`gain` 1). Channel 1 at a quarter, a half and all of its value gave 10.4, 10.8 and 11.4 W. Less was never tried. If the watts fall smoothly under a quarter, 2 m FM can go by the chip, clean and with a power control.

**One image for these rows:** branch `vu-bench-10`, built with `tools/build-uhsdr.sh firmware-pmr171-vubench`. Commit 64d772279, sha256 `a7a95cc6223c956ea1a4559332589025cc34fe77f4c035ffafc50fc0724edd0b` (`fw-i40h7-pmr171-vubench.bin`). Its TX review is done: the code needed no change. Its start-up screen shows "V/UHF bench" and that commit. It keys every earlier row with the same words as before, except that the drive rule with `ch1_shift` 00 or 01 is now refused.

**Its addresses, and no others. e2b239d39's are wrong here:** its `pmr171_vub_if` (0x2001F6B0) is now `pmr171_vub_more`, so a `path` written there is refused with 42 whatever it says, and the check with no RF seems to pass. Only comparing the addresses shows it.

| Name | Address |
|---|---|
| `pmr171_vub_timer` | 0x2001F100 |
| `pmr171_vub_knobs` | 0x2001F10C |
| `pmr171_vub_rec` | 0x2001F110 |
| `pmr171_txlast` (57 words) | 0x2001F5C8 |
| `pmr171_vub_osc` | 0x2001F6AC |
| `pmr171_vub_more` | 0x2001F6B0 |
| `pmr171_vub_if` | 0x2001F6B8 |
| `pmr171_vub_check` | 0x2001F6C0 |

**Aram's own yes, beyond the usual one:** rows 30 to 32 hold a lower bias than the stock ever does, and row 30's last step is the known 8.93 W.

What is new, on 2 m alone and on both paths: `ch1_shift` 03 to 07. Everything else in it is the last image's. 70 cm keeps its own channel 1 whatever the byte.

| `ch1_shift` | Channel 1 |
|---|---|
| 00, 01, 02 | all, a half, a quarter, as before; 02 at every start |
| 03, 04, 05, 06 | an eighth, 1/16, 1/32, 1/64, each rounded down |
| 07 | none: it stays at 0 |
| 08 to FF | a quarter, as before |

How to read the record: word 52 has the byte as the key-up took it, in its second byte from the right. Word 8 has the DACs as keyed: channel 1 in the low half, 0 with 07, and channel 2 in the high half. If the high half is 0, that reading came after the cut: go by word 52.

For all three rows:
- Restart first, then the two checks with no RF, one at a time, each put back before the next: `gain` 08, and `path` `0x00FEFF02`. With `gain` still 08 the 42 is the gain's and says nothing about `path`.
- With the dial on 446.000 write the row's words and bytes, `ch1_shift` with the others, and read them all back. Only then set 146.520. `run` and `iq2` stay off (`0xFFFF0000`). **Never the drive rule with `ch1_shift` other than 02:** its numbers are for a quarter, and this image refuses it with 42.
- Before each key-up look at word 1 of `pmr171_txlast`: it must be the last key-up's. If it isn't, the radio has restarted and everything is at rest, which gives about 10.4 W: start the row's block again.
- 12.0 V, 1 s, 30 s apart, a yes to each key-up. The wide sweep at each, from 1 MHz to 1 GHz.
- Under about 0.5 W the SWR trip can't act. The load check is the only guard, as in every row here.
- Write down: the analyzer's watts, the amps, the forward count, words 8 and 52, how long the RF lasted, and each line over the floor in dBm. Word 55 must be 0 in rows 30 to 35.
- Stop at a line other than the dial's or its harmonics over +20 dBm, a second carrier beside the dial's, a harmonic more than 3 dB over the stock's in dBm, or the supply over 4.0 A in rows 30 and 31, over 3.0 A in row 32. What a transistor does with its drive line this low has not been seen on this radio, so look for a line that comes up as the carrier goes down.

30. **2 m by the chip, channel 1 from none up.** 146.520, `path` and `iq` at rest (`0x00FFFF00`, `0xFFFF0000`), `pa_level` FF, `ch2_pct` 64, `gain` 01, and `ch1_shift` in this order: 07, 06, 05, 04, 03, then 02. Word 52 is `016407FF` for the first and `016402FF` for the last. No carrier: write it down and go on. Stop at the first at 6 W or more. 02 is the known 8.93 W, keyed once for the lines beside the others, and only if 03 gave under 6 W.
    - Watt protection counts the first results whole, and at 8.93 W the count read about 1.7 times high at first and ended the RF after 58 ms. So from about 3 W up a key-up may end early. That isn't a fail: keep max hold over more key-ups for the wide look, and write the count down with the time.
    - Pass: at least three of them between 0.5 and 5 W, each higher than the one before. Then channel 1 is a power control.
    - Nothing at one and 6 W or more at the next: channel 1 is a switch here, not a control. Skip row 31.
31. **The same at the band's ends.** Only if 30 passed. Its two values nearest 1 W and 4 W, the lower one first, at 144.010 and then at 147.990. The words and bytes go in on 446.000 again. Pass: one clean carrier under 6 W at each. How far the watts move from 146.520's says whether one table can serve the band.
32. **2 m by the IF path, channel 1 down.** 146.520, `path` `0x00FEFF01`, `gain` FF, `ch1_shift` 07, then 04, 03 and 02. At each, `iq` 243 (`0xFF0C00F3`), 303 (`0xFED0012F`), 378 (`0xFE85017A`) in that order. Word 52 is `FF6407EE` for the first. The last image at 02: 1.18 W with the oscillator at +4.5 dBm, 2.99 W with +2.5, 5.03 W with -2.5. If 243 at 02 isn't within 0.3 W of that, stop: something else has changed.
    - Less on channel 1 gives fewer watts at one factor, so compare at equal watts. At 07, 04 and 03 go on up row 24's list from 472 (`0xFE2701D8`), never one left out, while the last gave under 2 W. Less bias can make the amplifier steeper: if one step goes from under 0.1 W to over 3.8 W, write both down and stop the row. Leave a value when a step up gives no more watts than the last, or when the oscillator goes over +20 dBm. Stop at the first over 5.5 W.
    - Pass: the oscillator (dial + TX IF) under +0.7 dBm, the stock's own in USB, at 1 W and at every higher step, and no other line higher than at 02 at about the same watts.

## Rows 33 to 35: the oscillator below the dial, and CLK2 weaker (28 Dec 2026)
Why: on the IF path the lines over the bar are the oscillator (dial + TX IF), its image, and on 2 m twice the TX IF. With the oscillator a TX IF **below** the dial those lines land elsewhere, and the filter may take more of them. Nobody has tried it, on either band. The frequencies here are for a TX IF of 49.95 MHz.

**The same image and addresses as rows 30 to 32.** One new word, `pmr171_vub_osc`, written in receive with one 32-bit write and read back, as `path` is:

| `pmr171_vub_osc` | What it does |
|---|---|
| `0xFFFF0000` | nothing: as before. At every start |
| `0xFFFE0001` | the oscillator below the dial |
| `0xFFFD0002`, `0xFFFB0004`, `0xFFF90006` | CLK2's strength 2, 1, 0 in place of 3, the oscillator above the dial |

- It works on the IF path alone (`path` `0x00FEFF01`). With the BK4819's own FM, with the drive rule (`run`), or with any other number the key-up is refused with 42.
- Below the dial only a bare carrier goes out: FM, the microphone as the source, no sub-tone. Everything else is refused, and the microphone's own sound is kept out of the FM.
- Below the dial the BK4819 stays within 94 to 98 and 380 to 400 MHz. So 2 m keys up to 147.950 and 70 cm up to 449.950. Over that the key-up is refused with 45.

For all three rows:
- Restart first, then the checks with no RF, one at a time, each put back before the next: `gain` 08, `path` `0x00FEFF02`, and `pmr171_vub_osc` `0xFFF70008`. Each is refused with 42.
- Before each key-up look at word 1 of `pmr171_txlast`, as in rows 30 to 32.
- `gain` FF, `ch1_shift` 02, `ch2_pct` 64, `pa_level` FF; `run` and `iq2` off (`0xFFFF0000`). Write the words on the other band's frequency, read them all back, and only then set the row's.
- After each key-up read **57** words from `pmr171_txlast`. Word 56 is the new word's number as the key-up took it: 1, 2, 4 or 6. 0 there means it was missed: stop (but 0 is right for row 35's first step). Word 55 is 0. Word 53 has `iq` in its high half and `FF01` in the low.
- 12.0 V, 30 s apart, a yes to each key-up. 2 m is cut after 1 s. 70 cm runs 3 s by itself: end it over CAT after 1 s, as in rows 27 to 29. The wide sweep at each, from 1 MHz to 1 GHz.
- **Go by the analyzer, not the radio's meter.** The moved image can drive the amplifier, and the radio may count such a line as watts.
- **Stop at any line over +20 dBm** that isn't the dial's or its harmonics, a second carrier beside the dial's, over 5.5 W on the analyzer, or the supply over 3.0 A on 2 m (rows 33 and 35) and 4.0 A on 70 cm (row 34). On 2 m the amps are the one thing that shows the amplifier working on a line the filter holds back.
- Below the dial the exciter's own small leak is 12 and 24 kHz **under** the dial (above it, over the dial). That is not a second carrier.
- Write down: the analyzer's watts, the amps, words 8, 53 and 56, and each line over the floor in dBm.

33. **2 m, the oscillator below.** 146.520, `pmr171_vub_osc` `0xFFFE0001`, and `iq` in this order: 0 (`0xFFFF0000`), 125 (`0xFF82007D`), 195 (`0xFF3C00C3`), 243 (`0xFF0C00F3`), 303 (`0xFED0012F`), 378 (`0xFE85017A`).
    - `iq` 0 first: about 1.87 A and nothing at the port. Anything else, or over 2.2 A: stop. 378 only if 303 gave under 3.2 W.
    - Read 96.57 (the oscillator), 46.62 (its image), 143.19, 193.14, 246.42 and 99.9. 143.19 is inside the 2 m filter, so it matters most.
    - Pass: at about 1.2 W the oscillator under +0.7 dBm (above the dial it was +4.5), 46.62 under +4.8, and 143.19 no stronger than the worst line of either band today.
34. **70 cm, the oscillator below.** 446.000, the same word, `iq` 0, 640 (`0xFD7F0280`), 1280 (`0xFAFF0500`), 1600 (`0xF9BF0640`), 2000 (`0xF82F07D0`), the last only if 1600 gave under 2.5 W. At `iq` 0: about 1.87 A and nothing at the port, or stop (over 2.2 A too). Then one key-up at 430.010 and one at 449.900, at the highest of those that gave 1.5 W or less. Not 449.990: that would put the BK4819 at 400.04 MHz, and it is refused.
    - Read 396.05 (the oscillator), 346.1 and 545.9. At 430.010 they are 380.06, 330.11 and 529.91; at 449.900, 399.95, 350.0 and 549.8.
    - Compare at equal watts with the same frequency above the dial.
    - Pass: the image at +5.6 dBm or less from 0.5 to 3 W, with nothing else higher. Better at one end only is a result too: the side would then go by frequency.
35. **2 m, CLK2 weaker.** 146.520, `iq` 378, the oscillator above the dial. `pmr171_vub_osc` `0xFFFF0000`, then `0xFFFD0002`, `0xFFFB0004`, `0xFFF90006`, twice each, since 99.9 scatters by 5 dB.
    - The first is the last image's 5.03 W. Not within 0.5 W of that: stop, something else has changed.
    - Read 99.9, 49.95 and the watts. Pass: 99.9 at -16 dBm or less with the same watts.

How a moved line is judged (28 Dec): against the stock's own line at the same place where it has one (46.62 on 2 m is where its dial - 2 x TX IF lands), and else against the stock's worst line on that band.

## Rows 36 to 41: 70 cm by the IF path across the band (28 Dec 2026)
Same image as rows 30 to 35, 64d772279. They come from the TX review of the 70 cm work: the radio works out its drive between the two frequencies read so far, 430.010 and 446.000, and nobody has read what lies between.

For all six rows:
- Restart first, then the three checks with no RF of rows 33 to 35.
- `path` `0x00FEFF01`, `gain` FF, `ch1_shift` 02, `ch2_pct` 64, `pa_level` FF; `run`, `iq2` and `pmr171_vub_osc` at rest. SWR trip at 2.
- 12.0 V except row 40, end each key-up over CAT after 1 s, 30 s apart, a yes to each key-up. The words go in on 2 m, are read back, and only then the row's frequency is set.
- The checks, the read of `pmr171_txlast` and the stops of rows 27 to 29. Also stop over 5 W on the analyzer or 4.0 A.
- Write down: the analyzer's watts, the amps, word 17 (both counts), and the lines over the floor in dBm.

36. **The worked-out low points.** 446.000 `iq` 1021 (`0xFC0203FD`); 430.010 `iq` 602 (`0xFDA5025A`), then 752 (`0xFD0F02F0`). Worked out: 0.23, 0.23 and 0.65 W. Pass: none over 1 W.
37. **Between the two.** 445.900, 443, 440, 437.5, 435 and 433 MHz, in that order. At each `iq` 921 (`0xFC660399`), 1151 (`0xFB80047F`), 1438 (`0xFA61059E`). Then at 445.900, 440 and 435, while the last gave under 2.5 W: 1600 (`0xF9BF0640`), 1797 (`0xF8FA0705`), 2000 (`0xF82F07D0`), 2246 (`0xF73908C6`).
    - Pass: at one number no frequency gives more than 430.010 did: 1.35 W at 921, 2.57 W at 1151, 4.11 W at 1438. More at any: stop and say so.
38. **The top end.** 449.990, `iq` 2246, 2500 (`0xF63B09C4`), and 2808 (`0xF5070AF8`) only if 2500 gave under 3.5 W. The first gave 2.64 W last time.
39. **Reflected.** Row 13's pad and its order of work, but by this path: 446.000, `iq` 1280 (`0xFAFF0500`), 1600, 2000. About 0.16, 0.37 and 0.68 W comes back. Write down word 17's high half against the same key-up into the load. Only after row 13.
40. **13.8 V.** 446.000 `iq` 1280, 1600, 2000; 430.010 `iq` 921, 1151, and 1438 only if 1151 gave under 3.2 W. Pass: at most 1.23 times the watts at 12.0 V.
41. **The meter's wait.** 446.000 `iq` 1600 for its full 3 s: the forward count in the first 250 ms against the last.

## Rows 14, 43 and 44: sideband on 2 m (28 Dec 2026)
Why: 2 m sideband goes by the IF path. Three things about it are not known: what the reflected detector reads there, whether two tones come out clean, and how strong the stray signals are at the band's two ends. Its bar is the stock's strongest stray signal on 2 m in USB, +4.8 dBm at 46.62 MHz (rows 26 and 27 had ours at 146.520 alone).

Same image and addresses as rows 30 to 41, 64d772279. For all three rows:
- Restart first, then the three checks with no RF of rows 33 to 35, one at a time, each put back before the next.
- `path` `0x00FEFF01`, `gain` FF, `ch1_shift` 02, `ch2_pct` 64, `pa_level` FF, `iq2` and `pmr171_vub_osc` at rest. `run` off (`0xFFFF0000`) but in row 43. SWR trip at 2. The words go in on 446.000, are read back, and only then the row's frequency is set.
- 12.0 V, 30 s apart, a yes to each key-up. FM with the microphone as the source and none plugged in, but in row 43. 2 m is cut after 1 s, with row 43's `run` after 3 s.
- Before each key-up word 1 of `pmr171_txlast` is the last key-up's. If it isn't, the radio has restarted: start the row again.
- Stop over 5.5 W on the analyzer, over 3.0 A, at a line other than the dial's or its harmonics over +20 dBm, or at a second carrier beside the dial's.
- Write down: the analyzer's watts, the amps, word 17 (both counts), words 53 to 56, how long the RF lasted, and each line over the floor in dBm. **Every dBm is at the radio's port: the analyzer's figure with its 40 dB added back, with its sign, and never dBc.** Name the sweep's file beside each figure, so the review can open it: the build can't tell a wrong sign.

14. **Reflected on 2 m, by the IF path, into a known 3:1.** 146.520, `iq` 243 (`0xFF0C00F3`), then 303 (`0xFED0012F`). **Aram's own yes, beyond the usual one: it keys into a bad load on purpose.** Row 13's pad, 3 dB and rated for 10 W or more, its far end open, checked on a VNA at 146 MHz at the radio's end of the same cable: write down the SWR it shows. Only after row 13. **Row 13 is on another image, with other addresses: take its pad off and put the load back before the image is changed.** In this order:
    - With the load on: both key-ups, 1.18 and 2.99 W last time, with a forward count (word 17, the low half) of about 134 and 241. Either more than 0.3 W off: stop, something else has changed.
    - **With the pad on, the analyzer isn't on the port, so the stops at 5.5 W and +20 dBm can't act. The forward count is the stop instead,** read after each key-up before anything else: over 300 (about 4 W), stop. And no 303 if 243 gave over 160 (about 1.6 W): 303 gives about 2.5 times 243's watts.
    - As in row 13, lay a short pick-up wire near the pad for the analyzer, so a second carrier would show: stop at one. It shows no watts.
    - Write 243 again and read all the words back. **No restart and no write from here but `iq`.** Put the pad in the load's place. Read the words and word 1 once more, then key once.
    - Its reflected count (word 17, the high half) at 66 or under: stop and ask before 303. About 80 is what both detectors reading alike would give, if the PA gives what it gave into the load (0.3 W comes back).
    - Then `iq` 303 and nothing else, read back, and one key-up: about 108 if they read alike (0.75 W).
    - Take the pad off and put the load back before you touch the dial or a byte. After a restart 2 m is at rest and gives 10 to 11 W, which must never meet the pad.
    - Pass: both counts well over what the same key-up gave into the load. The number we take from it is (that count less 60) for each watt that comes back. A PA can give other watts into 3:1 than into the load, so those come from the pad key-up itself: its own forward count as watts (81 is 0.32 W, 134 is 1.16, 241 is 2.93, 348 is 4.94, straight lines between), times ((S - 1) / (S + 1)) squared, S being the SWR the VNA showed: a quarter at 3.0. Expect 64 to 66 counts a watt if both detectors read alike, not the 51 of the straight line; the firmware's build stops over 71.4, so over that, write it down and ask. "VSWR-HIGH" ending the second is a pass too: write down the time. No trip proves nothing here, since 2 m has 0.8 s of RF at most and the trip needs 0.55 to 0.75 s.
    - Stop too if the supply takes 0.5 A more with the pad than with the load. At 66 or under at 303 no SWR trip can work, and 2 m stays shut.
43. **Two tones on 2 m, with the wide look.** USB at 146.520, 700 and 1900 Hz at the same level by the computer's sound, `run` `0xFFF0000F`, `iq` `0xFFFF0000` (the rule sets the drive), 3 s: power step 1, then step 25. Before each step's tones two FM key-ups of 3 s at that step, as N7's (b).
    - With the words in and the dial still on 446.000 key once, as for the N rows: refused with 42 (on 1f34dc442 on 445.900, as 446.000 keys there). Power step back to 1 at the end. Word 53 is `EEEEFF01` and word 55 `0000000F`, or the key-up doesn't count.
    - The near look for the third and fifth order, under one tone; the wide look from 1 MHz to 1 GHz, max hold. Peak watts, not the mean.
    - Pass: third order 25 dB or better at both, the peak under 4.2 W, and no stray signal over +4.8 dBm. If N7 has been run, its (b) stands for step 25's near look: only the wide one is left there.
44. **All lines at the two ends of 2 m.** At about 1.2 and 3 W: 147.990 with `iq` 238 (`0xFF1100EE`), 144.010 with 260 (`0xFEFB0104`), then 147.990 with 293 (`0xFEDA0125`) and 144.010 with 340 (`0xFEAB0154`). The numbers are worked out from 146.520's curve and from what 144.010 and 147.990 gave beside it (0.78 and 1.17 times).
    - The first two over 2 W, or the last two over 4 W: stop.
    - Read the oscillator (193.96 at 144.010, 197.94 at 147.990), the dial less twice the IF (44.11 and 48.09), the image (243.91 and 247.89), 49.95, 99.9, 149.85, and the second and third harmonic.
    - At 147.990 three times the IF is 1.86 MHz from the dial: write it down only if it stands clear of the carrier's skirt.
    - Pass: no line over +4.8 dBm at any of the four.

## The image for 2 m FM at low power, and what it changes in the checks (29 Dec 2026)
Branch `vu-bench-10` with `master` merged in. The rows themselves go in the group. Commit 1f34dc442, sha256 `173b70c9e179a56c4f9ca05e08ae24805688b3e7926b2aab9b85dc8c9bfe3dcb`. A TX review has read its code (29 Dec): no fault found, it may be flashed.

**Five addresses have moved: take them all from this image.** The knobs `0x2001F10C`, their timer `0x2001F100`, `pmr171_vub_rec` `0x2001F110` and `pmr171_txlast` `0x2001F5C8` are where they were. New: `path` `0x2001F75C`, `iq` `0x2001F760`, `run` `0x2001F754`, `iq2` `0x2001F758`, `pmr171_vub_osc` `0x2001F750`. Written to the old places those words are lost, and the key-up runs at rest: 10 W on 2 m. The checks with `path` and `run` show it, by keying.

**Word 1 of `pmr171_txlast` has to be one more than before the key-up.** The same as before: that key-up isn't in the record, and all 58 words are an older one's. Stop. And read every word back before every key-up: a restart nobody saw puts them all at rest.

**Row 11a tested nothing.** Up to 64d772279 the image held `pa_level` to the unit's own level without a word, and on 2 m that is 0. So row 11a's seven key-ups were one and the same, and word 52 showed the byte asked for. Rows 3 and 42 are sound: 70 cm's own level is 3, and they asked for no more.

What is new:
- **`pa_level` 1 to 7 goes out as asked on 2 m, with `gain` 00 and the BK4819's own FM.** Any other level over the unit's own, on either band, refuses the key-up with **84** ("level needs gain 0, 2 m"); by the IF path a level that isn't FF is refused with 42. Nothing is held back unseen.
- **Word 57 of `pmr171_txlast`: read 58 words.** The low half is 0x36 as the BK4819 took it, the high half how many times it was written in the key-up. `EEEEEEEE` means never. A row about a level, `gain` or the bias byte goes by word 57, not by word 52.
- **The other modes key on 144.200 and 446.000 too,** to the hertz, beside 146.520. On 70 cm any `run` works on 446.000 alone, with `iq` and `iq2` at 2246 at most.
- **Two bits of `run` for 2 m by the BK4819's own FM,** `gain` 00 or 01, `iq2` off: 2, a key-up of 3 s, and 32, Watt protection at 15 W in place of 6. A lower limit set by the user still holds. Off at every start, refused with 42 anywhere else. Once written they stay in until `run` is written again or the radio restarts.

**The check with no RF that has to change: `run` set and one press on 446.000 now keys.** It was refused there up to 64d772279. Do it on 445.900. The checks with `gain` 08, `path` 2 and `pmr171_vub_osc` 8 are refused with 42 as before.

**The 15 W stop is slow, so the analyzer is still the stop.** Watt protection goes by means. In the host's test 14.5 W runs its 3 s, 15.1 to 15.6 W ends after 1.25 s, 16 W after 1.2 s, 18.7 W after 1.05 s, 28 W within 0.75 s. Power that swings around 15 W can run the full 3 s.

The other knobs, looked at for the same fault (asked for one thing, wrote another, and the record showed the first):

| Knob | What happens to a number it can't take | Does the record show it |
|---|---|---|
| `gain` | the BK4819's own FM: over the unit's own 2 it changes nothing. Row 10 used 0 and 1, which are written | word 57 |
| `ch1_shift` | over 7 counts as 2; nothing on 70 cm | word 8, read back from the DAC |
| `ch2_pct` | over 100: refused | word 8 |
| bias byte | written as asked | word 57 |
| `iq` | over the most: refused. The unit's I/Q balance may lower it | word 54, the highest really used |
| `iq2` | over the most: refused | word 1 of `pmr171_vub_rec`, 0 if it wasn't taken |
| `run`, power step | what doesn't fit is refused | word 55 |
| `pmr171_vub_osc` | any other number is refused | word 56 shows the number asked for, not a read-back. The lines on the analyzer show the side it went to |

No other row rests on a number that was held back.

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

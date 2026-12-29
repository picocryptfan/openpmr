# vu-bench-10: channel 1 under a quarter on 2 m, and the oscillator below the dial

Bench only, on Aram's radio, never a release and never merged into `master` (`docs/reports/vu-bench.md`). No firmware was built, no radio and no probe were used. From `vu-bench-9` (20263178f). Part 1 is fd6510b7d, with its tests on that commit. Part 2 is at the end.

## What changed (fd6510b7d)
- `ch1_shift` on 2 m, both paths: 3 to 6 give an eighth to 1/64 of the unit's own channel 1, 7 gives 0. 0, 1 and 2 are as before, 2 at every start, and 8 to 255 still count as 2. 70 cm keeps its own channel 1 whatever the byte.
- It is one function, `vub_ch1`. The knob is read once in a key-up and applied to each of the ramp's three writes, so none is over the last image's.
- The record needed no new word. Word 8 is read back from the DACs, channel 1 in its low half, and word 52 has the byte. Word 8 is taken at a reading: one that lands between the 1 s cut and the unkey can hold 0 for both. Its high half is then 0 too, and word 52 counts.
- Rows 30 to 32 are in `vu-bench-rows.md`. Their commit, sha256 and addresses wait for the build.

## Does anything take channel 1 as a sign of TX? (read before the change)
- No. Its value is read back in two places, the key-up's record (`pmr171_meters_glue.c`) and the TX state sent over the link (`pmr171_oproto_glue.c`), and neither decides anything.
- What says "keyed" is the switch's own latch, `ts.txrx_mode` and PA9.
- The unkey writes both DACs 0, then the pins low, whatever the key-up wrote. The SysTick cut does the pins, then both DACs. Neither looks at the value.
- The guard for a missing carrier is off on V/UHF, so channel 1 at 0 with no RF runs to the 1 s limit and raises no fault.
- The drive rule (`run` 1) does not look at `ch1_shift`, and its numbers are for a quarter. With less it would climb further and could keep the higher factor for the next key-up. The image's most, 378, still holds, so about 5 W at a quarter. The sheet says never to use the two together; from part 2 on the code refuses it.

## N5: why 144.010 went over at step 25
- The bench: 3.722 W at the highest, 3.261 W at the end, for an aim of 3.5 W.
- What the code does: a result over 1.1 times the aim (3.85 W by the radio's meter) sends the factor back to the last one that read under. The next step up is then halfway between the two. Anything from 3.18 W up, by the meter, is left alone. A peak, then an end about 7 % under, is that path.
- The likely reason for the peak is the last step's size. The rule uses the drive curve read at 146.520. Once the meter reads over 2.93 W it takes the curve's flat stretch, 1.2 dB of power for a dB of drive, where the stretch below has 2.1. If the amplifier at 144.010 is still on its steep part there, a step meant for 3.5 W goes past it.
- Checked with the real rule and made-up radios: one that gives 0.89 W at factor 243 (row 25 read 0.91) and whose meter reads 3 % high goes 2.38, 2.99, 3.75, 2.99, 3.35 W, and its last half second is 3.22 W. That is within 1.5 % of both numbers.
- Not proven: the same made-up radio gives 2.34 W at step 12, where the bench read 2.68. Watts that rise by themselves while keyed are not ruled out. The 10 ms record of that key-up would settle it: three levels, the middle one highest, or a slow rise.
- **Not mended.** The key-up passed N5 and stayed under the row's 3.85 W. In 30,800 made-up radios the meter never read over 3.99 W at this step. The size of a step is in the release's own rule (`txc_vuf_next`), whose tables in `vu-2m-next.md` would all have to be run again, so it isn't small. The mend to try there: take the steeper stretch until the meter is well past the bend.

## Tests, on fd6510b7d, 0 failed
- `test_vubench` 3,313,248 checks, with made-up meter numbers 1,265,247, off 1,012; `test_vub_txc`; `test_vub_meters`, both; `test_meters_glue`.
- New: every byte on both bands, both paths and both ranges: the ramp's three writes, none over the last image's, the record's byte, a write while keyed, the cut and the unkey ending at 0. Word 8, with power and with none.
- 9 broken copies, all caught by a failing check.
- `test_vub_txc` has no line for this: it runs the carrier glue, which never touches a DAC.
- ARM syntax: 16 files, 0 errors, with the bench flags and with a release's.

## Not checked
- The link, the layout check and `tools/test-vubench-refused.sh` on the image: they need the build. The full host suite.
- What the amplifier does with channel 1 this low. Rows 30 and 32 stop on any other line over +20 dBm for that.

## Free words after part 1 (part 2 took word 56 and 8 bytes of the probe's memory)
- `pmr171_txlast`: 56 words, all used. A new one goes on the end, word 56 on. In word 53 bits 1 to 7 are always 0, in word 55 bits 5 to 15.
- `pmr171_vub_more.run`: bits 5 to 15, refused today. `iq2`: 379 and up, refused.
- `pmr171_vub_if.path`: its low byte from 2 up, refused. `iq`: over 4000, refused.
- `pmr171_vub_knobs`: `gain` 8 to 254 and `ch2_pct` 101 to 255 are refused, and the sheet's check uses `gain` 08. `ch1_shift` 8 to 255 counts as 2 and `pa_level` 8 to 254 as 0: a mistyped one keys, so they are a poor place for a new knob.
- The probe's memory (0x2001F100 to 0x2001F7FF): 1,624 of 1,792 bytes used by the sizes of what is in it, so 42 words free.

## Part 2 (dd0b9e33f; tests also b7de6ce01, 9d420f109): the oscillator below the dial, CLK2 weaker, the rule's refusals
- One new word, `pmr171_vub_osc`, number and complement as `path`. Bit 0: the BK4819 at the dial less the TX IF. Bits 1 and 2: how far under 3 CLK2's strength is. 0 at every start: the same writes as before. Path 1 only, both bands.
- Any other value, or a word half written, is never used and the key-up is refused with 42. The brief says "checked as `path` is" and "any other value is 0"; this meets both, and a mistyped word can't key the wrong side unseen.
- Below the dial only the bare carrier: other modes are refused with 70, other sources, a packet and a sub-tone with 58, a tune too. Only the sub-tone needed a new line. The microphone can't be refused while keyed, so its sound and the tone burst are set to 0 just before the FM. That is five lines in `tx_processor.c`, bench image only.
- The BK4819's bounds, 94 to 98 and 380 to 400 MHz, are asked before the key-up, at step 8 and at a keyed move. Past them: refused with 45, nothing written. With a TX IF of 49.95 the row at 449.990 would be 400.04, so the sheet has 449.900.
- **Receive never writes the BK4819's frequency**: it stays where the last key-up left it. So the unkey writes the usual words (dial + TX IF) with the carrier off, before receive comes on. It goes by what the key-up took, not the word of now, also in the main loop's later tries.
- A failed write unkeys and latches, as on every V/UHF key-up: each write in turn, both bands. CLK2's strength goes out in its one write, never at 3 first, and the unkey turns CLK2 off.
- The drive rule with `ch1_shift` other than 2, or with the new word not 0: refused with 42. `ch1_shift` is read again at the DACs; one written in between gives no drive. 8 to 255 count as 2 elsewhere, but with the rule they are refused too.
- Record: word 56, the word's number as the key-up took it. Rows 33 to 35 are in the sheet.

### Tests, on 9d420f109, 0 failed
- `test_vubench` 4,120,365 checks, with made-up meter numbers 2,072,364, off 1,012; `test_vub_cal` 151 and 156; `test_vub_meters`, both; `test_vub_txc`; `test_meters_glue`; `test_txcarrier`; `test_txc_glue`; `test_txrxswitch` 1,149; `test_si5351`; new `test_fmdev_vub` 32.
- New, `test/vub_osc.h`: every number of the word; each bit wrong; eight values at six dials, with every other write of the key-up and the unkey the same as with 0; the bounds to 10 Hz; a keyed move; HF after it; each write failing.
- One test caught a real fault before the first commit: the later tries after a lost unkey put back the dial's own frequency once the words were at rest.
- 21 broken copies: 20 caught by a failing check. The other takes `txc_key_under` out of the normal unkey, where the key-up's own words still answer, so it changes nothing there.
- ARM syntax on b7de6ce01: 19 files, 0 errors, with the bench flags; the same files with a release's flags before the first commit. After it only `test/vub_osc.h` changed.

### For the TX review
1. `txc_bk_hz` and `under_ok` (`txcarrier.c`): the bounds, and that nothing else asks where the BK4819 is.
2. `txc_unkey`'s two new writes, and `txc_key_under` in `Pmr171TxCarrier_Unkey` and `_LeftTick`.
3. `vub_osc_set`, the last check in `vub_if_read`, and the late one in `Pmr171TxSwitch_DriveOps`.
4. `Pmr171VuBench_Bare` in the audio interrupt: it reads `vub_if_now`, which the key-up fills in the main loop.
5. `run` 2 (3 s on 2 m) is allowed with the new word. The sheet doesn't use it.
6. What the amplifier does with the moved image is not known. Rows 33 and 34 start at `iq` 0 and stop at +20 dBm for that.

## Next
The TX review of fd6510b7d and dd0b9e33f and of rows 30 to 35. Then the build, which runs the link, the layout check and `tools/test-vubench-refused.sh`: none of them has run. Then the sheet's commit, sha256 and addresses. The full host suite has not run.

**29 Dec 2026, vu-bench-11.** `master` merged in (bfa51515f), then the parts for 2 m FM at low power and two tones at 144.200 and 446.000 (822c9efc4), and the 15 W stop made quicker. The sheet has what changed and which row rested on a held-back number (11a). 39 broken copies, one guard undone in each: all failed their test, one of them by a crash of the test. With the bench switch off, 67 of 70 changed objects are byte for byte those of `master` 5615ee904, and the other 3 differ only in the build time, the commit id and a number in a name the compiler makes up. Next: the build, then a TX review of bfa51515f to the image, then the rows.

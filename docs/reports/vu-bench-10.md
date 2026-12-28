# vu-bench-10: channel 1 under a quarter on 2 m

Bench only, on Aram's radio, never a release and never merged into `master` (`docs/reports/vu-bench.md`). No firmware was built, no radio and no probe were used. From `vu-bench-9` (20263178f). Tests and ARM syntax on fd6510b7d; after it only documents changed.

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
- The drive rule (`run` 1) does not look at `ch1_shift`, and its numbers are for a quarter. With less it would climb further and could keep the higher factor for the next key-up. The image's most, 378, still holds, so about 5 W at a quarter. The sheet says never to use the two together; the code does not refuse it.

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

## Free for the stray lines' knobs
- `pmr171_txlast`: 56 words, all used. A new one goes on the end, word 56 on. In word 53 bits 1 to 7 are always 0, in word 55 bits 5 to 15.
- `pmr171_vub_more.run`: bits 5 to 15, refused today. `iq2`: 379 and up, refused.
- `pmr171_vub_if.path`: its low byte from 2 up, refused. `iq`: over 4000, refused.
- `pmr171_vub_knobs`: `gain` 8 to 254 and `ch2_pct` 101 to 255 are refused, and the sheet's check uses `gain` 08. `ch1_shift` 8 to 255 counts as 2 and `pa_level` 8 to 254 as 0: a mistyped one keys, so they are a poor place for a new knob.
- The probe's memory (0x2001F100 to 0x2001F7FF): 1,624 of 1,792 bytes used by the sizes of what is in it, so 42 words free.

## Next
The TX review of fd6510b7d and of rows 30 to 32, then the build, then the sheet's commit, sha256 and addresses. The reviewer first: `vub_ch1`; that the ramp and the knob are read once in `Pmr171TxSwitch_DriveOps`; the drive rule beside `ch1_shift` (a line on the sheet, or a refusal); and row 30's order and stops.

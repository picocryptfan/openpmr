# vu-bench: a bench-only image that may key 2 m and 70 cm

Briefs: `vu-bench`, `vu-bench-2`, `vu-bench-3` and `vu-bench-4` (25 Dec 2026). Branch `vu-bench`, from `batch-12a` at `b7e8a5950`. Bench only: never merged as it is, no pull request. Jobs 1 to 4 used no radio. @aramder keyed the image of `9f549835f` on 25 Dec 2026 (`vu-bench-rows.md`). The image with the changes of vu-bench-6 and vu-bench-7 is built from `00069cc9c` and reviewed: safe to key, by `vu-bench-rows.md`.

G is `uhsdr/mchf-eclipse/drivers/pmr171/`, RM is `uhsdr/mchf-eclipse/drivers/ui/radio_management.c`.

## Done by this job (vu-bench-4)
- `2aa7e8270`: the carrier, 0x36, the order, the meter and their tests (the four sections below).
- `test_spur` did not build on this branch: #333's new checks had no stand-ins in it. `734a319b2` adds them, one file, for #333 to take.

## The carrier on V/UHF (bench image only)
- `Pmr171TxCarrier_Key` now runs step 8 when `Pmr171VuBench_Keyed` (G/pmr171_txswitch_glue.c) says the switch keyed a V/UHF path at that very frequency, it is not cut, and the band still opens. Expander 7 bits 11, 12 and 15 are written with it. In every other build it is the HF test as before: `test_vubench_off` forces the switch keyed on both bands and sees no write.
- The BK4819's own FM only. FM with the 5 kHz deviation, USB or line-in sound, a packet or a clip, and TUNE are refused there with 58, because the IF way always writes 0xFFB8 to 0x36, over any level set for the bench. A unit's factory deviation can be 5 kHz, so the bench sheet sets 2.5.
- A failed write in step 8 unkeys, and on V/UHF it also latches: no key-up on any band until a restart (55). A BK4819 write is skipped, and so fails, when the display is drawing on the same bus, so this can happen with nothing broken. On HF a failed key-up write unkeys only, as before.

## The order, and the stock's
From `docs/hardware-reference.md` ("TX/RX sequence") and `tx-carrier.md`, both read from the stock's code, not traced on a keyed V/UHF radio:
- Key-up: DACs 0, audio, source code 7, PA9 high, the frequency set with TX (step 8, 200 ms inside it), codec to TX, DAC 1, DAC 2. Ours is the same on V/UHF, checked in the test.
- Unkey: DACs 0, the receive frequency set (Si5351, receive tune, BK4819 to receive), DACs 0, PA9 low with expander 2 bits 3 and 4. Ours adds one write on V/UHF: 0x30 = 0 straight after the first DACs 0, so the carrier is down before the receive tune changes the path. The stock writes that value too, but after the tune.
- Where the stock differs: V3.7.2 raises PA9 at the mic's PTT itself, before any check. Ours never does. Its trip leaves the radio keyed; ours unkeys.
- Not known: the stock's real order and times on V/UHF, since nothing has traced them keyed.

## 0x36
- It starts at level 0 on V/UHF. `pmr171_vub_knobs.pa_level` sets 1-7 at the key-up, never over the band's own level from the unit's calibration, which is the most the stock's code writes there on that unit. Anything else is 0. A band with no level held is refused (58). Nothing rewrites it while keyed.
- Level 0 writes 0xFF90. Its gain bits, 0x10, are the stock's shadow on 2 m (0x10); on 70 cm the stock's 0x13 is level 3, so ours starts three levels lower. This takes the shadow to leave out the bias byte and the enable bit, which the readings don't say.
- The stock's steps of 0x10-0x12 in the first second of some key-ups don't fit `vu-trace.md`, which has it write the band's level at once. What moves it is not known.

## What else can set the 2 m watts
The stock's 2 m output did not follow its power setting, and ours keys 2 m with the same DAC values and the same 0x36, so about the same 11 W is likely, and not known. What the image has:
- DAC 1: `ch1_shift` 1 or 2 halves it once or twice, on 2 m only. It is 2, a quarter, at every start; only a 1 or a 0 written there gives more, and any other value counts as 2 (from vu-bench-10 on, 3 to 6 halve it that many times and 7 is none). 70 cm always has the unit's own value.
- 0x36: already at its lowest. If the unit's own level there is 0, as the shadow says, the knob does nothing on 2 m.
- DAC 2: a share of the unit's own value (`ch2_pct`, vu-bench-6). Its effect is not known.
- The I/Q factor: the stock's followed the setting and the watts did not, so not that.

## The meter
- Two of the four numbers are in: 51 counts a watt on 2 m and 30 on 70 cm, over a rest of 60. The other two, the SWR coupling, stay 0: reflected stayed at its rest on both bands, so nothing has measured it. So the steps stay shut (step 1 only) and 2 m keeps its 1 s.
- The macros were a factor on the stock's curve, after the unit's own forward trim. The readings are raw counts, and what that trim is on V/UHF is not known, so the macros are now counts a watt (`VUB_2M_COUNTS_W`, `VUB_70_COUNTS_W`) and Watt protection takes `vub_watts`. All nine readings used in the test come back within 3 %.
- Not known: 2 m under 11.4 W, 70 cm under 5 W or over 6.8 W, any reflected power.
- Watt protection now acts on V/UHF, at its fixed 6 W cap (the setting can't raise it). At 650 counts on 2 m the test unkeys 650 ms after the drive goes on. The stock's 70 cm on range 0, 6.8 W, is over it too.
- SWR, and the watts on the screen: from the same straight lines since vu-bench-6. The reflected side is read at forward's counts a watt, a stand-in until rows 13 and 14.

## The cut from SysTick
As before (`Pmr171VuBench_Tick`): PA9 and both DACs low at once, the main loop asked for the unkey. New: step 8 looks before each write, so none begins after the cut, and a cut is not a fault. The BK4819's own carrier goes down with the main loop's unkey, not in SysTick, which can't use its bus. The test cuts at each of the 53 places of a key-up on both bands (the first two come before its first step), and at every place of the unkey.

## What the bench image does (switch on)
- Opens FM at 144.010-147.990 and 430.010-449.990 MHz, on model 6, variant 2, when the unit's computed DAC values equal the stock's keyed ones for its range. Everything else on V/UHF: 57, other modes 70. HF as before.
- 2 m is cut at 1 s, 70 cm at 3 s, from the key-up; about 0.2 s of that passes before the drive. The next V/UHF key-up waits 30 s, also after a start; PTT held starts the wait over (51). No move while keyed there, and no FM power loop.

## Harmonics
The low-pass relays are HF's: above 108 MHz the stock leaves them and so do we. What is left to differ from the stock is the drive, 0x36 above all; expander 2's rule is confirmed (bit 3 on 2 m, bit 4 on 70 cm), and expander 7 is now written. The stock's: second -47.0 dBc on 2 m and -51.7 on 70 cm. Whether the V/UHF branch has a low-pass filter of its own is not known.

## Tests
On `734a319b2`: 0 failed, 22 new lines broken in turn and all caught. test_vubench runs the real carrier glue under the real switch: step 8's order on both bands, each BK4819 and expander write failing, an unkey with the BK4819 not answering. The counts now are in vu-bench-7.

## After the TX review (25 Dec 2026, commit c4b366f1e)
1. PA9's store (`Pmr171TxSwitch_Out`, bench image only): the port and the pin are loaded right before it. The pins check is unchanged. The brief puts the store at 0x08039b70 in `Pmr171VuBench_Tick`; the review and the code have it in `RadioManagement_SwitchTxRx`. That ELF is gone, and a partial link of ten files did not show the failure with the old store either. With the new one the check reads every PA9 and PB1 write in it.
2. An unkey whose first 0x30 = 0 never went out: `Pmr171TxCarrier_LeftTick` tries it again at each main loop turn (10 ms), then the unkey's other BK4819 writes, for 2 s (`VUB_LEFT_MS`). After that the screen says "CARRIER MAY STILL BE ON / TAKE THE SUPPLY OFF", again each 0.9 s, so no key press clears it. Every key-up on every band is refused (55) until a restart, also when a later try went through. The bound with a dead bus: about 0.4 s of the unkey's own tries, then 2 s, then no more tries but the next receive tune's. The carrier can stay on after that. Not known: the level that is left at the port with the PA off, and whether a restart stops it at once. A write that went out is not read back, so a chip that ignores it is not seen. The tries are in the main loop, not in SysTick, which can't use that bus.
3. `ch1_shift`: as above.
4. Tests, 0 failed: test_vubench 20,704 (made-up numbers 20,702, off 1,012), test_vub_cal 66 and 71, test_vub_meters (both), test_vub_txc, test_txrxswitch 815, test_txc_glue; ARM syntax 18 files.
5. The refusals go to `master` by a branch of their own, `vubench-refusals`.

## vu-bench-6 (25 Dec 2026)
- `3e713ef63`: the false SWR's mend from `vu-drive` (910bada6e), by hand because the patch did not apply, with the bench row's own counts a watt; its test in `test_meters` too. `pmr171_txlast` keeps mW and raw counts at the highest SWR and at the last result (words 46 to 51). The first 22 words and the magic are as before, so `run.py` reads it as it did; it does not print the new words.
- `2331c2eec`: `ch2_pct` and `gain`. A value that means nothing is refused with 42, not taken as 100 %. In this image only, the BK4819's gate lets 0x36 have any gain bits, 0xFF80 to 0xFFBF: a release allows only the stock's two, and would refuse a lower one. `vub_mark` is marked used. The brief's `dev_bias_mark` is not on this branch: `master` has it, without the attribute, in `pmr171_txswitch_glue.c`. Not changed.
- The brief wants both written before the PA comes on. In the code PA9 goes high before step 8, in the stock's order, with both DACs at 0; that is left as it was. 0x36 goes out before the carrier and the drive.
- The check for the mark was there already: `tools/test-vubench-refused.sh` looks for it in the built image, and the bench build runs it.
- Tests on `2331c2eec`, 0 failed: test_vubench 144,726 checks (made-up numbers 144,724, off 1,012), test_vub_txc, test_vub_meters (both), test_vub_cal 66 and 71, test_meters, test_meters_glue, test_bk4819, test_bk_glue, test_spur, test_swrsweep 952, test_txcarrier, test_txc_glue, test_txprotect, test_txrxswitch 815; the refusals on a made-up image, 17. ARM syntax since 77511782e, bench, plain, dev and receive only: 19 files, 0 errors each. Each new line broken in a copy, 17 breaks: all caught. Not run: any firmware build, the full suite, panelsim, a radio.

## vu-bench-7 (25 Dec 2026): the points of the bench's own review
1. The cache: it can happen. In the image of 57d63f343 `pmr171_vub_knobs` was at 0x24000874, in the AXI SRAM, which no MPU region covers, so it has the default map: cached, write-back. The timer, at 0x24000190, was on another line. But on the knobs' own line is `txc_fill_lvl`, which each key-up writes. A tool that writes around the cache could so be unseen or undone. Whether the bench's tool does is not known; rows 2 and 3 did take effect. `a84b64566`: the knobs, the timer, `pmr171_vub_check` and `pmr171_txlast` are in DTCM, 512 bytes at 0x2001F100 with a line in `keepram.h`. The last three had the same fault the other way round: old bytes read. Nothing loads that region, so `Pmr171VuBench_Start` sets it from main, before SysTick starts. Other images keep the record where it was. The record did not hold the bytes. Now its word 52 does, each as it was used. `tools/test-vubench-refused.sh` fails an image with one of the four outside that region, or whose main sets them too late. The image of 57d63f343 fails it.
2. Row 14 asks for 1 to 2 W.
3. Watt protection read the straight line only: true. It could act later, but only with a high Power meter scale: from 2200 % at a forward trim of 100, from 1100 % at 200, never at 20 (0.5 to 15 W, both bands, the two versions side by side). At 100 % the two are the same. `ebd4bf47d` puts the larger of the two back.
4. The sheet now says one restart before each row, none inside one.
5. `meters.h` says what refuses with 59. `3b33b9fe3`: 0x36's wider values pass only in a V/UHF key-up's check and its step 8; HF and the rest have the stock's 16. `a67ae2c84`: an include the ARM build needs.
6. The sheet's check with `gain` 08 is before every row and after every restart, always on 70 cm.
- Tests on `a67ae2c84`, 0 failed: test_vubench 232,575 (made-up numbers 232,576, off 1,012), test_vub_txc, test_vub_cal 67 and 72, test_vub_meters (both), test_fwrescue 759, and 12 other tests of the changed files. The refusals on a made-up image: 21.
- Each mend undone in a copy: 30 breaks, all caught. ARM syntax, bench, plain, dev and receive only: 21 files, 0 errors each. Not run: any firmware build, the full suite, a radio.

## Next
Build the bench image (the queue's `fw` line builds the release image only), fill in the sheet's two marks, a TX review of `a84b64566` to `a67ae2c84`, then rows 7 to 14.

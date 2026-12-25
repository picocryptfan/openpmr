# vu-bench: a bench-only image that may key 2 m and 70 cm

Briefs: `vu-bench` and `vu-bench-2` (25 Dec 2026). Branch `vu-bench`, from `batch-12a` at `b7e8a5950`. Bench only: never merged as it is, no pull request. No radio, no key-up. **Not finished: the switch and its holds are in, but nothing can build the image yet (no build target), and no TX review has been done. Nobody keys it before both.**

G is `uhsdr/mchf-eclipse/drivers/pmr171/`, RM is `uhsdr/mchf-eclipse/drivers/ui/radio_management.c`.

## Done
- `082fa2de5`, `23cca27f2`: `vu-pra` (#333) merged (the first job; its test list is in this file at `bad223c9e`).
- `c8afdae55`: `firmware/vubench/`, the glue behind `PMR171_VU_BENCH` (0 by default), and `firmware/test/test_vubench.c`. With the switch on, this commit did not pass the ARM syntax check (2 mistakes), and `test_fault` failed on it.
- `cf47eecdf`: both mended. The guard's block in `KeyOps` is again as `test_fault` reads it.

## The bench radio's variant: 2
The stock's own byte on Aram's radio read 2 on 16 Dec (`docs/reports/status-done-2026-12-23.md:506`), and Aram's 78 key-ups are marked variant 2 (`tools/watts/keyups-20dec.txt`). The "variant 1" in #333's comment of 22 Dec was the number given to a host program. The tables it asked (`vu_refs`, `vup_rows`) take any variant, so any number would have passed. The bench row takes model 6, variant 2 only.

## What the bench image does (switch on)
- Opens: FM at 144.010-147.990 and 430.010-449.990 MHz, on model 6, variant 2, when the unit's computed DAC values equal the stock's keyed ones for its range. The 10 kHz at each end is my choice: a 16 kHz wide FM signal then stays inside the band.
- Everything else on V/UHF: 57 as before, other modes 70. HF as before.
- While the coupling and the watt factor are 0 (not known): step 1 only, and a step raised while keyed raises no drive. 2 m is cut at 1 s, 70 cm at 3 s, counted from the switch to TX, so the RF is a little shorter.
- The cut is in SysTick: PB1, PA9 and both DACs low, again each ms until the main loop has unkeyed. The next V/UHF key-up waits 30 s, also after a start. PTT held during the wait starts it over. The refusal is 51 (busy).
- No move at all while keyed on V/UHF, so 146 to 160 MHz is refused too.
- The FM power loop is off on V/UHF. It sets register 0x36 from HF's watts, so with an unknown V/UHF reading it could have raised the PA level by itself. The stock's loop may run there, so 0x36 can differ from the stock's while keyed.
- With the numbers in (four macros in `vubench.c`): steps open, 2 m gets 3 s, and Watt protection uses the band's own factor under the 6 W cap.

## Lowering 2 m
The stock gave 11.3 W on 2 m at every setting. If ours does the same, step 1 is not low power, and with the factor known every 2 m key-up goes over the 6 W cap and trips. Two knobs, set over SWD in receive and taken at the key-up, can only lower:
- `pmr171_vub_knobs.pa_level` 0-7: register 0x36's level. 0-7 is the range the stock clamps to (`txc_fm_pa36`), and it writes level 0 on HF.
- `pmr171_vub_knobs.ch1_shift` 1 or 2: DAC channel 1 at 0x32 or 0x19 instead of 0x64. The stock's ramp passes both at each key-up (`txsw_drive_cal`). How long it stays there is not known.
- Expander 2: no row. Its bits 3 and 4 choose the 2 m or the 70 cm branch, and on 2 m the stock uses one setting only.

What either knob does to the watts is not known until Aram measures it.

## Harmonics (point 4, part done)
Our key-up sets PA9, the source code 7 (expander 6 bits 0-3, strobe expander 5 bit 14) and expander 2 bits 3 and 4 (bit 3 high up to 174 MHz, bit 4 above: `txsw_exp2_stock`). The expander 2 rule comes from reading the stock's code. No keyed read confirms it, so a difference from the stock can't be excluded. The stock's keyed expander 2 word on both bands settles it. Whether the low-pass code in `firmware/rfpath` acts on V/UHF was not read.

## Tests, on `cf47eecdf`
- test_vubench: 250 checks, 0 failed. With made-up meter numbers (test_vubench_fill): 245, 0. With the switch off (test_vubench_off): 995, 0, every whole MHz of 118-225 and 300-520 MHz refused with 57.
- 18 broken copies of the bench code: 17 caught. The one not caught takes out `rfp_board_known`; an unknown board has no bench row either, so it is refused all the same.
- Switch off: the 8 changed C files of the firmware give the same text as `bad223c9e` through the ARM preprocessor, and `vubench.c` is empty.
- test_fault 22/22 and test_txrxswitch 815 checks, 0 failed.
- ARM syntax, 18 files changed since `bad223c9e`: bench, plain and dev 0 errors; **receive only 1 error, not from this job**: `G/pmr171_oproto_glue.c:445` calls `Pmr171TxSwitch_VuModeRefused` with no declaration in that build. The call came with #333 (`582e94dbe`), and the same lines are on `vu-pra` at `2bf739e2c`, so #333 needs the mend. Not mended here.
- Run just before the guard's block moved, not again: test_txswitch, test_txswitch_fill, test_txc_glue, test_tuner_glue, test_txchain, test_unknown_board, test_eepromcal, test_pttrefuse and test_txprotect, each exit 0.
- Not run: panelsim, any firmware build, the full suite.
- No host test covers the bench lines in the calibration, meters, TX carrier and TX protection glue, or SysTick's call: syntax check only.

## Next
1. `firmware-pmr171-vubench` in `tools/build-uhsdr.sh`, modelled on `firmware-pmr171-unknown` (:311), with `-DPMR171_VU_BENCH=1 -DPMR171_VU_BENCH_IMAGE` added to its flags in place of the unknown-board one. Without the second define the build stops (`vubench.h`).
2. The text `PMR171 VUHF BENCH TEST IMAGE` (function `Pmr171VuBench_TestImage`) refused in `check-pmr171-layout.sh`, `make-update.py`, `publish-firmware.sh`, `release-files.sh`, `tester-zip.sh`, `pmr171/pmr171/fwupdate.py` and `app/src/stick.rs`, as the unknown-board text is. None refuses it yet. I suggest all of them do; whether Aram's bench needs `make-update.py` to take the file is for the coordinator to ask.
3. Host tests for the four glue files above, each failing without its line.
4. Panelsim, then the build through the queue. The low-pass question above. Aram's ADC3 counts into the four macros when they come.
5. The TX review, then the bench sheet (`~/.local/state/openpmr/vu-bench/rows.md`, a draft; its stop limits of 15 W and 5 A are my choices).

## For the TX review, in this order
1. `Pmr171VuBench_Tick` and `vub_refused` (G/pmr171_txswitch_glue.c): SysTick writes the pins and the DACs while the main loop may be running a key-up step.
2. The order in `KeyOps`: `vub_limit` and `vub_keyed` before `guard_keyed`. `Ran` clears `vub_keyed` after the unkey's steps.
3. RM: the pause's branch, after 57 and 70 and before 58. The start of `Pmr171TxProtect_Tick`: the unkey after a cut.
4. `DriveOps`: no drive once cut, and channel 1's knob. `VuFactor` and `CouplingHeld` (G/pmr171_eepromcal_glue.c).
5. `vub_row` (G/pmr171_meters_glue.c): the meters' row as a RAM copy, written again at each reading. While the factor is 0, an unknown reading passes for up to 5 s at step 1 (`txprotect.c`), so on V/UHF the cut ends the key-up before Watt protection can.
6. The loop's early return and the 0x36 level (G/pmr171_txcarrier_glue.c).

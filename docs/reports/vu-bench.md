# vu-bench: a bench-only image that may key 2 m and 70 cm

Briefs: `vu-bench`, `vu-bench-2` and `vu-bench-3` (25 Dec 2026). Branch `vu-bench`, from `batch-12a` at `b7e8a5950`. Bench only: never merged as it is, no pull request. No radio, no key-up. **Not ready to key: the image has a build target now, but on V/UHF it does not set the BK4819 to transmit (the first section below). It has not been built, and no TX review has been done.**

G is `uhsdr/mchf-eclipse/drivers/pmr171/`, RM is `uhsdr/mchf-eclipse/drivers/ui/radio_management.c`.

## Found by this job: no carrier on V/UHF
- `Pmr171TxCarrier_Key` (G/pmr171_txcarrier_glue.c:278) returns 0, "done", before its first write when `Pmr171TxSwitch_HfKeyed` is 0, and that is 1 on an HF path only (G/pmr171_txswitch_glue.c:289). So a V/UHF key-up puts PA9 and both DACs up, and none of step 8 is written: no TX frequency, no 0x36, no expander 7. `test_vubench` prints it for both bands, over the real switch glue. What the BK4819 and the Si5351 then do was not traced.
- The line is not the bench switch's: it is in this branch's first import, so #333 has it too, hidden because V/UHF is refused there.
- The likely mend, bench image only: let step 8 run when the latch is keyed on V/UHF at that very frequency. `txc_key` already has the FM sequence from 28 MHz up. Not done here: it turns RF on and was not in the brief.
- 0x36 will then be at level 0 whatever the unit's own level is: our key-up starts the FM power loop at 10 % (`TXC_FMPL_START`), where levels 0-7 all round to 0, and the bench image keeps the loop off. The stock uses 100 % there (`vu-trace.md`, section 2). So the first watts would not compare with the stock's 11.3 W, and **the `pa_level` knob does nothing as it is**. The earlier version of this report said it lowers the level. The level the bench should start from is for the coordinator to decide.

## Done by this job
- `f226a188c`: #333's own fault. `pmr171_txswitch_glue.h` was included in the TX images only, while `tx_policy` uses it in all. One file, to be taken to #333 as it is.
- `1671c497a`: `tools/build-uhsdr.sh firmware-pmr171-vubench`, with the release's flags and checks. The image is refused by `make-update.py`, `release-files.sh`, `publish-firmware.sh`, `tester-zip.sh`, the layout check, the computer program, the web page and the app. `tools/test-vubench-refused.sh` checks all but the app on a made-up image, and the build target runs it on the real one. `build-twice.sh` builds the release target only. The bench image goes on by probe.
- `bcd015880`: the start-up screen says "V/UHF bench: keys 2 m and 70 cm" in amber, and its version is "V/UHF bench" and the commit.
- `ebb3ba9cc`: the key-up stops at SysTick's cut (below).
- `543628c3c`: tests for the bench lines of the calibration, meters, TX protection and TX carrier glue.

## The cut from SysTick
The TX timer and the SWR trip have no path from SysTick. Both are decided and acted on in the main loop (`Pmr171TxProtect_Tick`, each 10 ms, with expander writes over I2C), so a cut that only asked would be as late as the loop is. `Pmr171VuBench_Tick` does both: it sets the flag that makes `Pmr171TxProtect_Tick` run the same unkey as theirs, and puts PB1, PA9 and both DACs low at once, as the outside tuner's 3 s cut already does (`Pmr171Tuner_OutTick1ms`). Each of its writes is one store to a set/reset or a DAC register, so it can't spoil a write it interrupts.

New: the key-up's own steps see the cut. The next step fails, the key-up unkeys itself and says "switch failed", and no step puts a pin or a DAC up after it. A store already on its way when SysTick came can leave one DAC up with the PA pins low, for at most a millisecond. The test cuts at all 26 places of the key-up on both bands, and at every place of the unkey.

In a real key-up the cut should not land among the steps (read in code): the stall guard also counts 1 s from the same moment, runs first in SysTick, and resets the radio when the main loop has not come round.

## What the bench image does (switch on)
- Opens: FM at 144.010-147.990 and 430.010-449.990 MHz, on model 6, variant 2, when the unit's computed DAC values equal the stock's keyed ones for its range. Everything else on V/UHF: 57 as before, other modes 70. HF as before.
- While the coupling and the watt factor are 0 (not known): step 1 only, and a step raised while keyed raises no drive. 2 m is cut at 1 s, 70 cm at 3 s. The next V/UHF key-up waits 30 s, also after a start; PTT held starts the wait over. The refusal is 51 (busy).
- No move at all while keyed on V/UHF, and no FM power loop there.
- With the numbers in (four macros in `vubench.c`): steps open, 2 m gets 3 s, and Watt protection uses the band's own factor under the 6 W cap. A 2 m output like the stock's 11.3 W would trip it at every key-up.
- `pmr171_vub_knobs.ch1_shift` 1 or 2, set over SWD in receive: DAC channel 1 at 0x32 or 0x19 on 2 m. What it does to the watts is not known.

## Harmonics (point 4)
What sets the V/UHF path at our key-up: PA9; source code 7 (expander 6 bits 0-3); expander 2 bit 3 up to 174 MHz or bit 4 above; expander 7 bits 0-9 from the frequency. The low-pass relays are HF's: above 108 MHz the stock leaves them as they were, and so do we (`lpf_for`, `RFP_LPF_LEAVE`). So no low-pass choice of ours acts on 2 m or 70 cm. Ours can still differ from the stock's in three ways:
1. Expander 7 bits 11, 12 and 15 are written by step 8, which does not run on V/UHF today.
2. Expander 2's rule comes from reading the stock's code. No keyed read confirms it.
3. The drive: 0x36 at level 0 against the stock's own level, which may change the harmonics as well as the watts.

Whether the V/UHF branch has a low-pass filter of its own is not known. The stock's expander 2 and 7 words, keyed on both bands, settle 1 and 2. The stock's own second harmonic was -47.0 dBc on 2 m and -52.0 dBc on 70 cm, so a match with the stock is no proof of a clean signal.

## Tests, on `543628c3c`
- test_vubench 4,230 checks (made-up meter numbers 4,225, switch off 995), test_vub_cal 66 and 71, test_vub_meters (both builds) and test_vub_txc: 0 failed.
- 16 bench lines of the glue broken in turn, 16 caught.
- test_txrxswitch 815, test_unknown_board 235,199, test_fault 22/22, test_txc_glue, test_meters_glue, test_vufactor, test_cplload_glue, test_tuneoff: 0 failed.
- ARM syntax since `cf47eecdf`, 13 files: bench, plain, dev and receive only, 0 errors each.
- Before the commit, on the files of `1671c497a`: test-vubench-refused 17, test_fwupdate_cli 54, dfu.test.js 42, release-files 14, make-update, 0 failed; 7 refusals taken out in turn, 7 caught. The app's refusal was compiled and run on its own with `rustc`; `cargo test` was not run.
- Not run: any firmware build, the full suite, panelsim (no scene of it draws the start-up screen, so the amber line has not been seen).

## Next
1. Decide the carrier and the 0x36 level (above), mend, and add a test that a V/UHF key-up writes step 8.
2. The build: `tools/build-uhsdr.sh firmware-pmr171-vubench`, or the queue line `sh ../vu-bench-3/vubench-build.sh`.
3. The TX review, in this order: the carrier mend; `Pmr171VuBench_Tick` and the stop in `Pmr171TxSwitch_Run`; `KeyOps`, where `vub_limit` and `vub_keyed` are set before `guard_keyed`; `vub_refused` and RM's pause branch; `DriveOps`, `VuFactor` and `CouplingHeld`; `vub_row`: while the factor is 0 an unknown reading passes for up to 5 s at step 1, so the cut ends the key-up before Watt protection can.
4. Aram's ADC3 counts into the four macros when they come. The bench sheet is `~/.local/state/openpmr/vu-bench/rows.md`.

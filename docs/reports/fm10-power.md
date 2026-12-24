# fm10-power: low power steps on 10 m FM give about 14.5 W (issue #15, 21 Dec 2026)

Study only: no code changed. Every lever that lowers 10 m FM below its floor either writes a BK4819 value the stock never writes, or moves 10 m FM off the stock's path, so each needs the owner's choice (and Aram's bench first). Options ranked below; a bench check written, not run.

## What Aram measured (20 Dec, his radio, image tx-readout-198 0b5748a4, 28.500 MHz FM, 12.0 V)
- Step 1: 14.7 W, step 5: 14.5 W, with P (`txc_fmpl_p`) at its floor 10 for the whole key-up and 0x36 at 0xFF90.
- Step 25: 14.7 W rising to 16.9 W as P went 11 to 100 in 2.4 s (0x36 0xFF90, 0xFF91 from about 1.0 s, 0xFF92 at P 100); its 20 W target not reached.
- USB on 10 m: 2.3 W at step 10 to 16.1 W at step 25. The high floor is the FM path's own.

## The FM path from 28 MHz (code)
- Which path: FM with 2.5 kHz deviation at or above 28 MHz (`txc_fm_hi`, `firmware/txcarrier/txcarrier.c:25-28`; edge `TXC_FM_HI_HZ`, `txcarrier.h:31`, V3.7.7's 0x0805f696). FM with the 5 kHz deviation flag, and every other mode, take the superhet path instead; the stock has the same flag test (`docs/reports/tx-carrier.md:5`, `ts+0x1e6` bit 1).
- Which chip: the BK4819 makes the carrier at the dial (`txcarrier.c:155`), no Si5351 write (`txcarrier.h:13`); its own FM output is one of the three TX sources at the path switch (`docs/hardware-reference.md:757`).
- What P drives: only 0x36's low 3 bits, `level x P / 100` truncated, 0-7 (`txc_fm_pa36`, `txcarrier.c:98-109`), level the band's FM PA level from the calibration (`Pmr171EepromCal_FmPaLevel`, `pmr171_txcarrier_glue.c:81`; ids 521-523/532-544, `txcarrier.h:20`). Rewritten per forward reading (`Pmr171TxCarrier_Reading`, glue `:275-297`). Aram's 0xFF92 at P 100 makes his 10 m level 2.
- 0x36's fields as our docs say: high byte the PA bias, 0xFF in every stock write (`docs/hardware-reference.md:365`); bit 7 the PA enable (`docs/reports/bk4819.md:13`); the rest a "6-bit gain", which the stock sets to 0x10 or 0x38 plus the 0-7 level (`bk4819.md:13`; `txc_fm_pa36` ORs 0x38 for models up to 3 in an ITU plan, else 0x10). `bk4819_tx_value_is_stock` takes only 0xFF90-0xFF97 and 0xFFB8-0xFFBF (`firmware/bk4819/bk4819.c:55-58`); the key-up refuses anything else (`txcarrier.c:220`).
- The loop: target step x 20 / 25 W (`txc_fmpl_target_w`, `txcarrier.c:30-33`), floor `TXC_FMPL_FLOOR` 10 (`txcarrier.h:43`; the stock's 0x08048b40), start 10 (`txcarrier.h:44`), cap max(10, 100 x step / 25) (`txc_fmpl_cap`, `txcarrier.c:77-85`).
- The HF PA's DACs on this path: the stock's per-band key-up values from the calibration (`txsw_drive_cal`, `firmware/txswitch/txswitch.h:212-217`), the same at every step (`docs/hardware-reference.md:541-546`: the HF input `ts+0x23` is a setup value, not the power step).

## Why the floor is about 14.5 W
- P 10 x any level 0-7 / 100 is 0 (`txcarrier.h:44`), so at the floor 0x36 is 0xFF90: PA bias 0xFF, enable, gain field 0x10, level 0. That is the lowest value `bk4819_tx_value_is_stock` allows (`bk4819.c:57`). At a step whose target is under the floor's watts, the loop reads over target and lowers P to 10 and holds it (`txcarrier.c:66-75`), as Aram saw at steps 1 and 5.
- So at the floor nothing the step reaches is left: the watts are the BK4819's lowest stock PA setting driving the HF PA chain at the band's fixed DAC values. No code value sets 14.5 W; it is that hardware's output at that drive (measured, above).
- The level bits move little on Aram's radio: 0 to 2 gave 14.7 to 16.9 W, about 0.6 dB, so the 0-7 level is a fine trim on a drive already near the top. That is also why step 25 stops short: P 100 reaches only his band level 2. Whether level 7 would reach 20 W there is not measured.
- Lowering the floor, or scaling P's range by step, changes nothing: 0x36 is already 0xFF90 at P 10 for every level.

## The stock on 10 m FM at low settings
- By code the stock does the same: the same loop and floor (0x08048a2e, 0x08048b40, `txcarrier.h:101-110`) and the same 0x36 formula (0x0805f2e8), so a low setting ends at 0xFF90 there too. Its watts on 10 m FM are not measured in any report: Aram's stock NFM table (#15, 16 Dec) stops at 15 m. Would settle it: stock V3.7.2 on his bench at 28.500 MHz FM at its 2 W setting.

## Options, ranked (none built)
1. Superhet path for 10 m FM at 2.5 kHz too (all steps, or the low steps only). The change is in `txc_fm_hi` (`txcarrier.c:25-28`). It writes only what the stock writes on that path, which the stock itself takes on 10 m for 5 kHz FM and for every other mode. Power then follows the step as on FM 40, 20 and 15 m (Aram, 16 Dec) and USB 10 m (2.3 W at step 10). Costs: it departs from the stock's 2.5 kHz rule on 10 m (why V3.7.7 moved the edge from 17 to 28 MHz is not known); the step-1 key-down burst on the BK4819 path (#15, 16 Dec) leaves 10 m with it; tune-fm28's refusal (#191) no longer applies there; whether the superhet path sends the sub-tone the BK4819 path sends (0x51/0x07) is not checked. Lowest risk of the four; needs the owner's choice. Bench row B below checks it with no code change, through the menu's FM deviation setting (`UK_MENU_FMDEV`, `pmr171_menu_glue.c:43`).
2. 0x36's PA bias byte below 0xFF by step. Keeps the BK4819 path. A value the stock never writes: needs the owner's OK and `bk4819_tx_value_is_stock` widened. Watts per bias value not known, likely per radio; needs a bench table first.
3. 0x36's gain field below 0x10 (0xFF80-0xFF8F). Also never written by the stock; its effect is not known.
4. The HF DACs held below their key-up values by step on 10 m FM. 0-250 values the stock passes through in its ramp (v/4, v/2), but never holds; which channel is bias and which drive is still open (`TXSW_K_DAC_ROLES`, `txswitch.h:24`); its effect on the RD06HHF1 and RD15HVF1 pair is not measured. Highest risk.

## Bench check for Aram (written, not run; his OK through the coordinator)
Same setup as 20 Dec: 28.500 MHz, the analyzer through the 39.86 dB attenuator, 12.0 V, short key-ups (2-3 s, 30 s apart). Stop on any trip, a brown-out, or the supply at its limit.
1. Row A, as built (FM deviation 2.5 kHz, image tx-readout-198): steps 1, 5, 10, 15, 20, 25. Per step: watts at key-down and at the end, P (`txc_fmpl_p`) and 0x36 at the end, as on 20 Dec.
2. Row B, option 1 with no code change (FM deviation set to 5 kHz in the menu): the same steps. Per step: watts, the drive and DAC word from `pmr171_txlast`. P and 0x36 should stay untouched (the loop is off on that path).
3. Row C, the stock (optional): V3.7.2 at its 2 W setting, FM 2.5 kHz, watts. Settles what the stock gives at a low setting.
Each row's readings go in their own file, checked written before the next row.

## Checks
No code changed: no build, no host test run.

## Docs made out of date
None.

## Next
The owner chooses an option (1 recommended, after row B); Aram runs rows A and B.

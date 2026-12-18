# cw-pitch: CW power follows the sidetone pitch (17 Dec 2026)

Brief `~/.local/state/openpmr/briefs/cw-pitch.md`. Read at base `07961821` (master). No code change, no host test, no build: the stage that cuts the carrier is analog and not in the code, and the fix the brief names would move the CW sidetone (point 3), which needs the owner's answer first. The brief allows this hand-back ("don't change the drive blind").

## The radio's answer (16 Dec 2026, tx-plan rows 14-15, from the brief)
40 m (from the plan, not a record), straight key, step 25: pitch 400 Hz 3.3 W, 1500 Hz 23 W (-8.4 dB in power between them, about 5.7 dB in drive: see section 2); step 5 at 1500 Hz 0 W (no sign of the pitch: FM at step 5 on 40 m also reads 0 W). FM at step 25 gives 14-27 W by band, about 23 W on 40 m (`docs/reports/power-run-16dec.md`).

## 1. Where the carrier sits now (read in code, high)
- CW transmits at zero IF: `RadioManagement_IsTxAtZeroIF` is true for CW (`uhsdr/mchf-eclipse/drivers/ui/radio_management.c:857-860`), so no translate in TX (`:891-894`), and the Si5351 gets no offset in CW (`firmware/txcarrier/txcarrier.c:303`).
- The DSP's CW carrier is the sidetone DDS itself: `TxProcessor_CW` (`uhsdr/mchf-eclipse/drivers/audio/tx_processor.c:895-928`, from the branch at `:1027`) runs `CwGen_Process`, whose DDS runs at the pitch (`drivers/audio/cw/cw_gen.c:727`). So the I/Q leaving the codec is a tone at the pitch, 300-1500 Hz from DC. FM leaves at the translate frequency, 12 kHz by default (`FREQ_IQ_CONV_MODE_DEFAULT`, `drivers/audio/audio_driver.h:530`), with CLK2 moved to match (`txcarrier.c:300-310`).
- The key-up gets the dial with XIT (`radio_management.c:1657`, `:1691`); the BK4819 goes to dial + TX IF + `txc_cw_offset` (`txcarrier.c:137-139`), and that offset is 0 in CW offset modes 0-5 (`:112-124`). By the exciter model (`txcarrier.h:58-62`) the carrier lands at dial + offset - q x baseband: in the default mode 0 (`CW_OFFSET_USB_TX`, `radio_management.h:284`) that is one pitch off the dial, on a side not measured; in the shift modes 6-8 on the dial. `pmr171_txpolicy_glue.c:79-84` states the same and calls the side an inference. If so, mode 0 breaks the owner's rule (a carrier on the dial) as it stands, and the 400 and 1500 Hz runs were also 1.1 kHz apart on the air. Not measured; row 1's second receiver settles it.

## 2. Which stage cuts a carrier near DC
Read in code, high: nothing between the CW generator and the codec depends on frequency. The CW branch has no filter (`tx_processor.c:895-928`); the final step is scalar gain and phase trims only (`:304-324`, CW on the trans-off pair `:314`, at most about 0.4 dB, `docs/reports/cw-drive.md`); there is no TX interpolation or decimation in this path; the codec's de-emphasis is off (`drivers/audio/codec/codec.c:51`).

Ruled out by reasoning from the code (inference, high):
- The Si5351 and TX IF placement: CLK2 doesn't change with the pitch in CW, so it can't make watts follow the pitch.
- The exciter's IF filter: CW's IF is TX IF plus or minus the pitch, FM's is TX IF exactly (the 9 Dec IF sweep found the pass at the unit's own IF, `docs/reports/txif-import.md`). A filter centred there would favour 400 Hz over 1500 Hz, the opposite of what was measured. An off-centre or narrow filter isn't ruled out: its shape is not known.

Left, not known: the analog chain from the codec's DAC to the exciter's I/Q mixer (the DAC's output coupling, the GS8554 stage and the analog switches, `docs/hardware-reference.md:732`, `:744`), which carries the I/Q at audio frequency. A high-pass anywhere there (a coupling capacitor, say) cuts a 400 Hz baseband carrier and passes FM's 12 kHz. That fits the pitch result, but no schematic or measurement names the part. Aram's review (#110, arithmetic on `power-steps-16dec.md` and `power-run-16dec.md`, not re-derived here) corrects two points I had as misfits:
- Step 5 at 0 W says nothing about the pitch: FM at step 5 on 40 m also reads 0 W on that meter (`power-steps-16dec.md`, 40 m steps 1-6 all 0).
- The band pattern fits a high-pass once watts are turned into drive. Taking the FM step that gives each band's CW watts, the CW drive is down about 3.6 dB on 160 m, 3.3 on 80 m, 3.2 on 40 m, 3.0 on 20 m and 2.7 on 17 m: a gap of about 3 to 4 dB on all five bands in the step table, so one high-pass in the baseband fits all of them. 40 m looks far worse in watts (0.40 of FM in `docs/reports/cw-drive-2.md`) only because its power is still climbing at step 25, while the other bands have flattened.
- The 8.4 dB between 400 and 1500 Hz is output power. 3.3 W on 40 m is FM step 13 (`power-steps-16dec.md`), so the drive difference is about 5.7 dB (Aram's figure). A first-order high-pass somewhere under 1 kHz would fit that roughly. This is a model, not a measurement: no part is named.

Side finding (read in code, high; corrected after Aram's review): only RTTY and PSK (and FreeDV where built) go out at zero IF with their tone as the baseband (`RadioManagement_IsTxAtZeroIF`, `radio_management.c:857-871`; `tx_processor.c:851`, `:878`, translate 0), so those get the same cut at a low tone, if the cut is the one above. Other digital modes such as FT8 run in USB, translated, and are not affected. My first text said "DIGI" for all of them, which was wrong.

## 3. The fix, and why it waits for an answer
Design, for a fresh job once the owner answers. Not built.
- CW off zero IF: `RadioManagement_IsTxAtZeroIF` false for CW on the PMR (`radio_management.c:860`), so CLK2 gets q x t as FM does (`txcarrier.c:303` drops `mode == TXC_CW`), and CW takes the trans-on trim pair (`tx_processor.c:314`).
- The DSP carrier at the translate frequency, whatever the pitch: in `TxProcessor_CW`, the CW envelope on a fixed carrier at -t (a second DDS, or `freq_shift` by -(t + pitch)), never the pitch.
- `txc_cw_offset` without the factor q (`txcarrier.c:124`): with no pitch in the baseband, the BK4819's offset alone places the carrier, RF = dial + offset on either exciter path. The host test that checks the negation on a mirrored path (`firmware/test/test_txcarrier.c:583-584`) then states the old model and would change with it.
- Host tests through `txc_key`: the carrier on the air (BK - CLK2/4 - q x baseband) on the dial (plus the offset the owner picks for modes 6-8) for pitches 300-1500 Hz on each HF band, plain and mirrored. Against master these fail in mode 0, where the carrier is a pitch off.

Why not built:
1. The sidetone. UHSDR sends CW at zero IF so the I channel itself is the audible sidetone (`radio_management.c:886-888`). The stock leaves the speaker amp on in CW and DIGI only (`docs/reports/cw-drive-2.md` finding 1), which fits the speaker playing the I channel in TX. If so, with CW at 12 kHz the speaker gets a keyed 12 kHz whistle and no sidetone at the pitch, and this codec has no spare channel for a separate tone. Whether the speaker plays the I channel in TX is not known (`docs/hardware-reference.md:239` marks it a guess). Row 2 settles it.
2. Modes 6-8: today they put the carrier on the dial by shifting the BK4819 by the pitch. With a pitch-free baseband, the same rule moves the carrier a pitch off the dial. Keep the shift or drop it: the owner's call (question 2).
3. The cause is located only as far as "after the DAC, before the IF". Moving CW to FM's baseband frequency avoids every stage FM passes, so it doesn't depend on which part it is. But it changes the drive, and the brief says not to do that blind.

## Questions for the owner (via the coordinator)
1. If row 2 shows the speaker plays the I channel in TX: move CW to the translate offset anyway, with the speaker amp cut in CW TX and no sidetone? Or keep zero IF with a fixed baseband offset of at least 1500 Hz, with the BK4819 moved so the carrier stays on the dial and the sidetone at that fixed offset instead of your pitch? Recommendation: wait for row 2.
2. CW offset modes 6-8: keep the carrier on the dial in every mode? Recommendation: yes (your rule: CW is a carrier on the dial). If you don't answer, the fix job keeps it on the dial.

## Radio rows (each key-up needs the owner's OK; 40 m, 7.030 MHz, CW, straight key, offset mode 0)
1. Steps 5 and 25, pitch 400, 750 and 1500 Hz, 3 s each: your watts, and a second receiver's reading of where the carrier lands (on 7.030 MHz, or which side and how far). Also `run.py diag`'s last key-up record each time.
2. During each key-down in row 1: does the speaker play a tone, and does it follow the pitch? If yes, the speaker hears the I channel (question 1).
3. Same as row 1 at step 25, pitch 750, offset mode 6 (CW-U shift): the second receiver's reading. By the model it lands on the dial.
4. If row 1's watts follow the pitch again: USB (translated) and RTTY or PSK (zero IF) at step 25, 3 s each, RTTY or PSK at a low tone and at 1500 Hz, USB with a single 400 Hz audio tone from the computer. Not DIGI with no codec: it doesn't go out at zero IF, and by Aram's reading of `tx_processor.c` it sends no computer audio, so it would read 0 W and seem to prove the cut. A scope on the codec's line-out and the mixer's I input at 400 and 1500 Hz would name the stage, for whoever has the radio open.
5. Put FM at the same steps beside every CW result, so the rows compare in drive and not only in watts.

What each result means (Aram's list):
- The same drop in dB on every band, already there at the codec's output or just after it: the baseband (a high-pass between the codec and the mixer).
- A change between CW-U and CW-L: the IF side.

## Checks
No code change, so no tests, no build. Owed by the fix job: the host tests above, then `tools/build-uhsdr.sh firmware-pmr171`.

## Next
The owner's answers to questions 1 and 2 and rows 1-3, then a fix job on this design.

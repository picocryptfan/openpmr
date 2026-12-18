# cw-fix: CW power at every pitch, and the carrier on the dial (17 Dec 2026)

Brief `~/.local/state/openpmr/briefs/cw-fix.md`. Base `0de59b68` (master). Design: `docs/reports/cw-pitch.md` (#110, on branch `cw-pitch`) section 3. Firmware not built (the coordinator queues it); no radio.

Where the brief and #110 differ: #110 says the fix waits for the owner's answer to its question 1 (the sidetone) and row 2; the brief says build it now. Built as the brief says; question 1 is still open (see Risk).

## What changed (commit ae3c1b3b, glue test ccb00f57)
1. CW goes out translated on the PMR-171: `RadioManagement_IsTxAtZeroIF` is false for CW under `PMR171_BOARD` (`radio_management.c`). So CW takes the trans-on I/Q trim pair as FM, and the TX tune frequency is built as FM's.
2. CW's baseband carrier sits at the translate frequency whatever the pitch: in `TxProcessor_CW`, after the sidetone copy, `Pmr171TxCarrier_CwEnvelope` (new, the glue) calls `txc_cw_envelope` (new, `firmware/txcarrier/txcarrier.c`): I = |I + jQ|, Q = 0, the CW generator's envelope on 0 Hz at the same level. Then UHSDR's own `FreqShift` by `AudioDriver_GetTranslateFreq()`, the call SSB makes, puts it at -translate, where FM and SSB's carrier go. Only when the translate frequency isn't 0 and CW isn't at zero IF.
3. CLK2 follows: `txc_si_offset` no longer leaves CW out (q x translate, as FM).
4. The carrier on the dial in every CW offset mode (the owner's yes, 17 Dec 2026 13:33 UTC): `txc_cw_offset` returns 0 in modes 0-8. Before, modes 6-8 moved the BK4819 by the pitch. The TX filter's signal (`Pmr171TxCarrier_CwOffset`, `radio_management.c:1855`) is then 0 too.
5. The audio block (`a_block`) still gets the tone at the pitch. Whether the PMR-171's speaker plays that block or the I channel in TX is not known (#110 question 1).

Why this is backed: #110 rules out every code stage and places the cut after the codec, "before the IF"; Aram's finding there is a 3 to 4 dB drive gap on all five bands, which one high-pass in the baseband fits. FM's 12 kHz passes. With this change CW leaves the codec at FM's frequency at every pitch, so whatever the analog stage is, it treats every pitch as it treats FM. No corner frequency or part is assumed.

## Tests (each failed before its fix)
- `firmware/test/test_txcarrier.c`, cw-fix block 1, carrier on the dial: through `txc_bk_hz` and `txc_si_offset`, the exciter model of `txcarrier.h` (IF = CLK2/4 + q x baseband, RF = BK4819 - IF), with CW's baseband at -translate: 864 cases (iq modes 1-4, pitches 400/750/1500, offset modes 0-8, CW-U/L, tune or not, plain or mirrored). On a730d39c (master's code): fails, 864 of 864 off the dial. On ae3c1b3b: passes.
- cw-fix block 2, the tone's level: the CW generator's I/Q (sin and cos of one amplitude, as `softdds_genIQSingleTone`; a 5 ms raised-cosine rise and fall; I and Q swapped for CW-L as `TxProcessor_CW` does) at 400, 750 and 1500 Hz through `txc_cw_envelope` in 32-sample blocks, read at 0 Hz, the frequency FreqShift moves to the translate offset. Tolerance: #110 gives no figure, so I chose 0.01 dB of the generator's own level. Master's baseband (the tone unchanged, a730d39c): 6 of 6 fail (-88 to -207 dB at 0 Hz). On ae3c1b3b: all within 0.01 dB.
- Changed tests that stated the old design: `test_txcarrier.c` CW's CLK2 offset 0 became -12000; the shift-mode offsets (+/-600, +/-750) became 0 for modes 6-9, every side, tune and path; the CW key-ups in modes 6-8 (14.2 and 7.03 MHz) now expect the BK4819 at dial + IF; the CW retune expects the dial. `test_txc_glue.c`: the zero-IF stub follows the PMR-171's function (CW not at zero IF) and CW's CLK2 offset is FM's (ccb00f57).
- Counts: `test_txcarrier` ok, `test_txc_glue` ok, `test_txsweep` 160374 checks 0 failures, `test_bandfollow` ok (txcarrier, txsweep and bandfollow on ae3c1b3b, the glue test on ccb00f57). Before the fix, `test_txcarrier` ran 7 failing checks on 5642b2f0 (a730d39c's code plus the report). The full suite was not run (merge-check queue).

## Choices I made (defaults)
- The envelope-then-FreqShift path, not a second DDS: the carrier's sign is SSB's by construction, and the level is kept at the DAC (the complex amplitude is unchanged).
- With translation off (`iq_freq_mode` 0) CW stays as on master: the tone at the pitch, no BK4819 shift. A DC carrier would hit the same cut. The carrier is then a pitch off the dial in every mode. Not the default mode.
- Tune in CW gets the same envelope: one carrier on the dial. If a two-tone tune signal is set, CW tune now sends its envelope as a carrier, not two tones.
- RTTY and PSK, which #110 says go out at zero IF too, are not changed: the brief covers CW only.
- CW typed text in a non-CW mode now goes out translated, on the dial. On master it went out untranslated while CLK2 had the mode's offset: an inference from the code, not measured.

## Risk, for the owner
- #110 question 1 is open: if the speaker plays the I channel in TX, CW key-down now gives a keyed whistle at the translate frequency (12 kHz by default) and no tone at the pitch. Radio row 2 below settles it.
- The drive changes: CW now reaches the exciter at FM's frequency, so CW's watts should rise towards FM's at the same step. The SWR trip and the power steps still hold. Not measured.

## Radio rows (block G of the sitting; each key-up needs the owner's OK; 40 m, 7.030 MHz, CW, straight key)
1. Offset mode 0, steps 5 and 25, pitch 400, 750 and 1500 Hz, 3 s each: the owner's watts and a second receiver's reading of the carrier (on 7.030.000 MHz?); `run.py diag`'s last key-up record each time. FM at steps 5 and 25 beside them.
2. During each key-down in row 1: does the speaker play a tone, at the pitch, at 12 kHz, or none?
3. Step 25, pitch 750, offset modes 6, 7 and 8: the second receiver's reading (on the dial in each).
4. Tune in CW at step 5: the second receiver's reading (on the dial).

## Docs made out of date
None found outside reports and briefs (`grep` for the shift modes and zero IF); `docs/reports/cw-pitch.md` section 3 is this design.

## Fix round 1 (18 Dec 2026, Aram's review of 3f692a1e; commit b9ee1229)
Merged origin/master first (805b13aa: 32 commits, docs only, no conflicts).
1. Point 1, transmit and receive apart in offset modes 0-5. The brief settles "on the dial" as Aram reads it: the carrier goes where the station heard at the pitch is, and the screen shows the carrier. The carrier stays on the dial (no change to the TX side); the receiver now shifts in every mode, as UHSDR's SHIFT modes 6-8 did: `txc_cw_rx_offset` (a pitch below the dial in CW-U, above it in CW-L), called by `RadioManagement_GetCWDialOffset` on the PMR-171. The screen adds `txc_cw_shown_offset` (0) in place of UHSDR's pitch in modes 3-5 (`ui_driver.c`). The spectrum centre, the scope labels and the CAT spectrum centre already add `GetCWDialOffset`, so they follow.
2. Point 2, sidetone: no radio in this job, so the speaker amp goes off in CW TX for now (`pmr171_txswitch_glue.c`: CW passes the voice modes' rule to `txsw_spk_key`; the unkey turns it back on). The stock keeps it on in CW; this goes back when #110's question 1 is read on the radio.
- Tests: `test_txcarrier` gains a block over offset modes 0-8, both sides, pitches 400, 750 and 1500 Hz, tune or not, plain or mirrored exciter, translate modes 1-4 (864 cases): the station heard, the carrier (the exciter model above) and the frequency shown agree in every case; the same block checks UHSDR's own rules disagree in modes 0-5 (heard) and 3-5 (shown), the cases this round fixes. `test_txc_glue` checks the glue's receive and shown offsets in modes 0-8, both sides. Both pass on b9ee1229, and `tools/build-uhsdr.sh firmware-pmr171` passes there, its checks included; the new functions did not exist before, so there is no failing run of these tests on 3f692a1e; the UHSDR-rule check stands in for it.
- The receive side is a model: that UHSDR's CW-U hears the receiver plus the pitch is read from `GetCWDialOffset`'s own sign in modes 6-8, not measured on this radio.
- Effect: modes 0-2, 3-5 and 6-8 now behave the same; only the side rule (USB, LSB, auto) differs between them. The menu still lists nine modes.
- Not changed, for the next review: (a) `cw_offset_shift_keep_signal` (radio_management.c, the mode switch) still moves the dial by the pitch only in modes 6-8; with every mode shifting, a switch from SSB to CW in modes 0-5 now moves the heard station by the pitch. (b) `Pmr171TxPolicy_CheckTx` still also checks the dial plus and minus the pitch and 750 Hz in CW, now stricter than needed at band edges. (c) Aram's smaller points: the phase trim (`AudioDriver_IQPhaseAdjust`) still takes the trans-off pair in CW TX, and no host test compiles `tx_processor.c`.
- Radio rows added (each key-up needs the owner's OK): 5. Mode 0, then mode 3: zero-beat a known carrier (heard at the pitch), read the screen, key 3 s at step 5; a second receiver reads our carrier on the known carrier's frequency, and the screen shows it. 6. Row 2 cannot be read while the amp is off in CW TX; reading it needs a build with the CW case back.

## Fix round 2 (18 Dec 2026, the loose ends of round 1; code 6b770a05, hidden-settings dadeb9a7)
No merge needed: origin/master had no commits past this branch's base.
1. CW offset row (id 173): hidden (`ST_M_NONE`), its store id kept, recorded in `development/hidden-settings.md`. Checked in code: the row writes only the offset part on CW's one side (modes 0, 3, 6); the carrier (`txc_cw_offset`), the receive shift (`txc_cw_rx_offset`) and the shown frequency (`txc_cw_shown_offset`) ignore the mode, `txc_in_t.cw_offset_mode` is read by nothing, the side is always the upper (`Pmr171ModeKey_CwStart`), and after item 3 the keep-signal switch ignores it too. No user-visible difference is left. `test_settings` (now 5 hidden rows, 173 among them) failed before (1 check).
2. TX policy: `Pmr171TxPolicy_CheckTx` checks the dial alone in CW, as other modes; the carrier goes out on the dial in every mode, tune included (`txc_cw_offset` returns 0; tune's tone goes through the same envelope). `test_txp_glue`'s CW block rewritten for 20 m band edges, US regional: 14.0003 and 14.3497 MHz key, 14.0001 and 14.3499 MHz refused (CW's 200 Hz span out), the sidetone and 750 Hz no longer checked; 3 checks failed before.
3. Keep-signal (`radio_management.c`, the mode switch): on the PMR-171 it acts in every offset mode, matching round 1. No host test covers it. Not checked: whether anything on the PMR-171 can turn `cw_offset_shift_keep_signal` on (no settings row; UHSDR's debug menu item).
4. Phase trim: `AudioDriver_IQPhaseAdjust` takes the trans-off pair in CW TX only when CW is at zero IF, the gain's rule; on the PMR-171 CW is never at zero IF, so both now take trans-on. Not changed, for the next review: DIGI at zero IF takes trans-off for the gain and trans-on for the phase, in UHSDR's code as before.
5. Host test of the CW block: `TxProcessor_CW`'s PMR-171 block moved to `Pmr171TxCarrier_CwTx` (glue), called from `tx_processor.c` in one line. `test_txc_glue` gains `t_cw_tx`: the envelope on 0 Hz and one shift to the translate frequency; untouched with no signal, at zero IF and at 0 Hz translate. It failed to compile before (the function did not exist). Limit: dropping the one call line in `tx_processor.c` still passes every host test.
- Tests on 6b770a05: `test_settings` (6433140 checks), `test_txp_glue`, `test_txc_glue`, `test_txcarrier`, `test_txpolicy`: 0 failed. Firmware build `firmware-pmr171`: not run; it waited behind a merge check from 06:20 UTC and was stopped at the job's call budget.
- Docs out of date: `docs/settings-app.md` line 82 still lists the CW offset row (173) as a store row on the page.

## Fix round 3 (18 Dec 2026, Aram's review of 8d13b4db; code 0a3c515f, changelog e6519460)
- Translation off in CW: picking CW with "Freq. translation" off turns it on at FREQ_IQ_CONV_MODE_DEFAULT, -12 kHz (`RadioManagement_SetDemodMode`, PMR171_BOARD): the firmware's default and the mode the TX IF sweep keyed. The row can't go off while in CW (`pmr171_uiapps_glue.c`, as AM, SAM and FM: it stops at +6 kHz). Backstop for any path that skips both (a CW mode loaded with translation off): `Pmr171TxCarrier_Refused` refuses a CW key-up with no CLK2 offset (`txc_cw_untranslated`, reason TXC_NK_IQ, the strip's "TX not known" text). Kept out of `txc_refused`: its plan tests key CW at offset 0 (tried, 6 failures).
- Tests: both agreement blocks in `test_txcarrier` loop translate modes 0-4; mode 0 must be refused, 1-4 must key and agree. Band edge: 7.000200 MHz, CW-L, 1500 Hz pitch: mode 0 refused, modes 1-4 the carrier on the dial. `test_txc_glue`: on the PMR-171 row (A 2, model 6) CW at translation off refused TXC_NK_IQ, at -12 kHz may key.
- Not host-reachable: `SetDemodMode` and the row setter (no host test builds radio_management.c's SetDemodMode or the uiapps glue); the refusal is.
- Sidetone: CHANGELOG says CW has none for now. Whether it comes back is @picocryptfan's call.
- Line out in CW TX (codec.c 614-620): muted only when "TX mutes line out" is set, because UHSDR exempts CW (`ts.dmod_mode != DEMOD_CW`, written for an untranslated CW). Off by default, so the codec's right output stays at its receive level in CW TX. What it carries then (the translated tone or nothing) is not known from the code read here; a listen on the handset jack during a CW key-up, or tracing the TX DAC routing, would settle it. Muting it in translated CW like the other modes would be a one-line change, not made (not asked).
- `Pmr171TxCarrier_CwTx` in `tx_processor.c`: no host test builds tx_processor.c (no Makefile rule names it; it needs UHSDR's whole audio driver), so removing the call still passes; only a firmware build and a key-up show it.
- Tests at 0a3c515f: test_txcarrier ok, test_txc_glue ok, test_txpolicy passed, test_settings 6433140 checks 0 failed, test_modeset_glue ok. test_uiapps 67746 checks, 1 failed (line 223, rows on a page: 273), twice; its build rule (uiapps, settings, fmapp, musicapp, rxpanel) has no file this round changed.
- Firmware build (round 2's and this one's): owed; a merge check held the machine at hand-back.

## Next
Build `firmware-pmr171` through `tools/build-uhsdr.sh` when no merge check runs; look into test_uiapps line 223 on master. The owner: rows 1 and 3-5, and whether CW gets a sidetone back.

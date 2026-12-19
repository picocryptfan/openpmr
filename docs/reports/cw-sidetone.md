# cw-sidetone: a sidetone at the CW pitch (19 Dec 2026)

Brief `~/.local/state/openpmr/briefs/cw-sidetone.md`. Read at base `0f2787e7` (branch `cw-fix`, #130). Stopped before any code: the brief and the code disagree in a way that changes the job. No code change, no host test, no build, no pull request.

## Where the brief and the code disagree

The brief asks for a sidetone at the pitch on the speaker and line out, with the 12 kHz baseband kept off them and the transmitted signal unchanged. In this firmware the speaker and the handset (line out) play the same codec outputs that carry the TX I/Q, so a tone at the pitch on them is a tone in the I/Q, and so on the air. That holds as far as the code and the hardware notes go; the last link (the speaker amp's input) is not yet read on the radio.

## Findings (from the code at `0f2787e7`)

1. TX output: one stereo stream to one codec. In TX, `TxProcessor_IqFinalProcessing` writes I to the left slot and Q to the right one (`uhsdr/mchf-eclipse/drivers/audio/tx_processor.c:347-348`). Nothing else goes out on it. Confidence: certain (code).
2. The codec's left output is the speaker, the right one the handset. Register 2 is the speaker volume (`codec.c:555-560`, "Reg 02: the speaker"), register 3 the handset, line out (`codec.c:609-620`). `docs/hardware-reference.md:239` ties the left slot to the left headphone output (the speaker), with one anchor. Confidence: high for the registers (code), one anchor for the slot to speaker route.
3. UHSDR's sidetone on this codec is the I channel itself. `Codec_TxSidetoneSetgain` (`codec.c:509-548`) turns `ts.cw_sidetone_gain` into the speaker volume (register 2) during TX in the modes `RadioManagement_UsesTxSidetone` names (CW among them, `radio_management.c:641-644`). It makes no tone; it sets how loud the speaker plays the I channel. That worked in UHSDR because CW went out at zero IF, with I a tone at the pitch (`docs/reports/cw-pitch.md`, finding on `CwGen_Process`).
4. Since #130, CW's I/Q is the envelope on a carrier at the translate frequency (`Pmr171TxCarrier_CwTx`, `tx_processor.c:923-933`): I and Q are a keyed tone at 12 kHz by default. So the speaker would play a 12 kHz whistle, which is why #130 turns the speaker amp off in CW TX (`pmr171_txswitch_glue.c:60-65`).
5. The tone at the pitch still exists in the DSP (`a_block`, `tx_processor.c:917-921`), but only USB audio can carry it (the `STREAM_TX_AUDIO_FILT` case). UHSDR's separate sidetone buffer (`TxProcessor_FillSideToneAudioBuffer`) is for the OVI40, which has a second codec for audio; this radio's codec has no spare channel (`docs/reports/cw-pitch.md`, question 1).
6. Line out in CW TX: `codec.c:614-620` mutes the handset in translated TX for every mode but CW (`ts.dmod_mode != DEMOD_CW`, written for UHSDR's untranslated CW). In #130's CW the handset therefore stays at its receive level, playing Q: the same keyed 12 kHz tone. The voice modes run with this mute while they transmit, so the handset output is not in the TX path.

So: adding a tone at the pitch to I or Q puts energy at the carrier frequency plus and minus the pitch, 12 kHz from the dial; leaving it out leaves the speaker with nothing at the pitch. Neither meets the brief's "nothing about the transmitted signal changes".

## Options for the owner (not built)

1. Keep the 12 kHz off the handset: mute line out in translated CW TX as in the voice modes (one condition in `codec.c:614-620`, PMR-171 only). No sidetone; CW TX is then silent on speaker and handset. Small, no change to the TX signal. Recommended now, whatever else is picked.
2. A sidetone at the pitch through the speaker means CW's I channel at the pitch again: back to zero IF, which brings back the problem #130 fixed (CW power followed the pitch, `docs/reports/cw-pitch.md`). Or cw-pitch's second option: zero IF at a fixed baseband offset of at least 1500 Hz, the sidetone then at that offset, not at the pitch setting. The owner's call; neither was asked here.
3. Another sound source to the speaker that isn't the codec's DAC: the DMR module's AIC3204 or the BK4819's tone generator, if either reaches the speaker amp. Not known; tracing the speaker amp's input on the board would settle it.
4. Read #110's question 1 on the radio first (the row below), so the choice rests on a reading, not on the code alone.

## Radio row for the owner's sitting (a key-up, the owner there)

It needs a test build with CW's case back in `spk_mode` (`pmr171_txswitch_glue.c:63`, `TXSW_MODE_CW`), so the amp stays on in CW TX; that build is not made. Radio audio stays muted outside this row.

1. CW, step 1 (lowest power), 40 m, into the antenna through the ATU; the CW pitch at 600 Hz; speaker volume low.
2. Sidetone level 0: key 2 s. Listen at the speaker and the handset jack.
3. Sidetone level 5 (UHSDR's 0 dB point, `codec.c:531`): key 2 s. Listen again.
4. Pass for question 1: a tone at the pitch on the speaker means the speaker does not play the I channel (findings 2 and 4 wrong; a sidetone job can go ahead). A high whistle (12 kHz) or silence means it does, or the route is elsewhere; then options 1 to 3 stand.

## Next

The owner picks from the options above; a fresh brief for the one picked. Nothing to merge from this branch but this report.

# audio-rec: record received audio into a RAM clip

Voice keyer design job 4, RX part (roadmap 40). Branch `audio-rec`, stacked on `keyer-tx` at 946cff68 (#165, itself on `keyer-core` #164). Written 19 Dec 2026.

## Done
- 105d54fe: the recorder.
  - `firmware/keyer/keyer_down.{c,h}`: a 48 to 8 kHz decimator, one output per 6 inputs through a 144-tap low-pass (a sinc cut at 3,400 Hz, Kaiser window, beta 5.65, sum 1). By its design figures: flat to 0.02 dB from 300 Hz to 2.7 kHz, -0.45 dB at 3 kHz, -6 dB at 3.4 kHz, at least 57 dB down from 4 kHz to 24 kHz. Its history is 1,152 B of RAM; the table is const.
  - `pmr171_keyer_glue.c`: `Pmr171Keyer_RecStart(slot)`, `_RecStop`, `_Recording`, `_RecWhy`, `_RecLost` and the tap `Pmr171Keyer_RxAudio`. The tap decimates in the audio interrupt into a 2,048-sample ring (256 ms, 4 KB). `Pmr171Keyer_Tick` drains the ring into the slot through the core's own `keyer_rec_put`, so the encoder is the same IMA ADPCM keyer-tx plays with `keyer_read` (4-bit, 8 kHz, first sample in the low nibble).
  - `audio_driver.c`: one call, where the RX paths meet (after demodulation, AGC and the RX EQ, before the mute and the volume), under the same `PMR171_CAT && PMR171_BOARD` guard as the FT8 tap.
- Tests: in `firmware/test/test_keyer_glue.c`, with the glue included whole, as for keyer-tx.

## Where the brief and the code differ
- The FT8 tap (`audio_driver.c`:2804) carries USB and LSB only, at the decimated rate (`ads.decimated_freq`, not 48 kHz), before the AGC. A recorder of what the user hears needs every mode at 48 kHz, so the tap sits about 50 lines further on, at "audio at AUDIO_SAMPLE_RATE in our adb.a_buffer[1]". It is still a copy only.

## Answers to the brief
1. keyer-tx's slots are IMA ADPCM, and keyer-core already had `keyer_rec_start/put/stop`. This job adds no new encoder.
2. Start and stop are code only. The cap is the clip area's free room (`keyer_free`, at most 16,000 B, 32,000 samples, 4 s). A full slot ends the recording, with `PMR171_KEYER_REC_FULL`. While recording, the core's `rec_on` marks the slot as being written. #165 already refuses then: `keyer_send` and `keyer_rec_start` return `KEYER_EBUSY` while `rec_on` is set (keyer.c:224, :139), and `Pmr171Keyer_Fill` too (tested).
3. Recording asks for no key-up and calls no TX function. It is refused while `ts.txrx_mode` is TX, while `ts.ptt_req` is set, or while a send's key-up or unkey runs. A TX that starts mid-recording ends it at the next tick (`PMR171_KEYER_REC_TX`). The tap also drops audio while in TX. Everything stays in the keyer glue's own static RAM (`clips[]`, the ring, the decimator), so the 256 KB mode arena is never touched: FT8 and the other arena users are unaffected. No flash is written.
4. In the receive-only image the recorder is stubbed out, as the rest of the keyer is (`RecStart` returns `KEYER_EBAD`).

## Defaults I chose
- The level: the tap scales by `LINE_OUT_SCALING_FACTOR` (10), so a clip holds the line out's level in int16 units. Whether received voice at that level sits well inside int16 (no clipping, enough bits) is not known until a radio run.
- Muted blocks (squelch, a filter switch) are recorded as silence, which keeps the clip's timing.
- When the ring is full (the main loop stalled for 256 ms), the newest samples are dropped and counted (`Pmr171Keyer_RecLost`).

## Tests (on 105d54fe)
- `make run-keyer`: 113 checks, 0 failed. `make run-keyer-glue`: 209 checks, 0 failed (each of the new checks was new, with no failing run before it). They cover:
  - the decimator: 300 Hz to 2.7 kHz within 0.1 dB; 3 kHz between -0.6 and -0.3 dB; 4, 4.5, 6, 9, 12 and 20 kHz at least 55 dB down, aliases included; 48,000 in gives 8,000 out;
  - the ADPCM round trip, decoded by the core's `keyer_adpcm_decode`, more than 20 dB SNR against the decimated reference on a 1 kHz tone, at the expected level;
  - the cap, a stop while recording, no send, fill or second recording while recording, refused while keyed or asked for or sending, TX mid-recording ending it, muted audio as silence, a ring overrun counted, and no key-up or unkey from any recording.
- `make check-keyer`: passed.

## Firmware builds
- On 105d54fe, `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`: both exit 0, with no error lines. The -rx image's layout, legacy, EEPROM and pins checks printed ok, and the flash guard passed 59 checks with 0 failed. The radio was not used.

## Next
- The TX tap beside #165's hook in `tx_processor.c`, after #165 merges. keyer-ui adds the screen. keyer-radio covers the radio rows, including the recorded level.

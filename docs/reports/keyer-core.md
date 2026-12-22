# keyer-core: the voice keyer's portable core (report)

Brief `keyer-core` (the coordinator, 19 Dec 2026), design job 1 of roadmap 40. Base origin/master 4ba3bc82, branch `keyer-core`. Code: 62efc0b9.

## Built (62efc0b9)
- `firmware/keyer/keyer.h`, `keyer.c`: portable C11, no HAL, no heap, no globals, no stdbool (UHSDR's own `bool`, as in keyslot).
- Codec: 4-bit IMA ADPCM, one shared step routine for the encoder and the decoder, so the decoder tracks the encoder's predictor exactly. One sample (`keyer_adpcm_enc1`, `_dec1`) or a block of bytes (`_encode`, `_decode`), first sample in the low nibble.
- Slots: `KEYER_SLOTS` (4) clips packed one after another in a buffer the caller gives, each an offset and a sample count. Recording replaces a slot's clip and appends at the end. `keyer_rec_put` takes samples until the buffer is full and returns how many it took. Clearing a slot moves the clips above it down (`memmove`).
- Sending: `keyer_send(slot, loop)` asks the glue's `key()` for a key-up. The core never keys. States: idle, playing, gap, stopped, with the reason: done, key, PTT, refused, TX timer, cap, or other (another TX source). `keyer_read` (audio path) decodes 8 kHz samples and gives silence when not playing. `keyer_poll(now_ms)` (main loop) unkeys a played-out clip, then goes to the gap, the cap or done. When a gap has run it makes a fresh `key()` request, which the glue may refuse; a refusal ends the loop. `keyer_stop(why)` unkeys if keyed and never keys again. `keyer_holding` is 1 from a granted key-up to its unkey, for the PTT handler's chain.
- A clip longer than the TX timer (`keyer_max_set`, 0 off) is refused before any key-up (the design's §1).
- Format in one place (`KEYER_RATE_HZ`, `KEYER_BITS`, `KEYER_BYTES`), loop numbers in one place (`KEYER_LOOP_*`), at the top of `keyer.h`.
- `firmware/Makefile`: `test`, `check`, `run-keyer`, `check-keyer`, `build/test_keyer` with `-Ikeyer` in the recipe (as keyslot does). Links `-lm` for the test tones.
- M7 build (`arm-none-eabi-gcc -Os -mcpu=cortex-m7`): 1,442 B of text, no data. Deepest stack is `keyer_read` at 40 B.

## Defaults chosen (the design's recommended answers, Q49-Q55 not yet answered)
- Clips in RAM, 8 kHz 4-bit ADPCM (4,000 B/s), any key or PTT stops a clip or a loop, the loop's cap at 10 with a 10 s gap.
- The cap counts sends with the first included: a cap of 10 sends the clip 10 times. "10 repeats" also reads as 1 + 10; the owner's answer settles it, and it is one comparison in `keyer_poll`.
- Clamps I picked: cap 1-99 sends, gap 1-120 s. They are one set of defines.
- `KEYER_WHY_OTHER` for another TX source starting is not in the brief's list. The design names that as a stop cause (§1, Stop), so it gets its own reason, not "refused".

## Brief and design differ
- The design puts the 8 to 48 kHz interpolator in this module. The brief's list does not, so it is left for `keyer-tx`, with its response test.

## Tests on 62efc0b9
- `test_keyer`: 97 checks, 0 failed. It did not build before this commit (no keyer module).
- Codec round trip, SNR after the first 100 samples (the step adapts first), bound 20 dB: 1 kHz at -12 dBFS 21.0 dB, 440 + 1800 Hz 21.8 dB, 700 Hz near full scale 26.5 dB. The decoder ends on the encoder's state. Silence stays within the smallest step. A full-scale square wave clamps without wrapping.
- Slots: slot 4 refused everywhere. An empty slot is refused before any key-up. A 100 B buffer takes 200 samples and then nothing. Odd lengths are recorded in two parts across a half byte. Clearing slot 0 moves slots 1 and 2, and they play back sample for sample as before. Re-recording replaces a clip. No send, clear or second recording is allowed while recording, and no recording or clear while sending.
- Each stop reason mid-clip: one unkey, the reason kept, silence after, a second stop changes nothing, no key-up for 60 s. A refusal at the first key-up: stopped, no unkey. TX-timer limit: 100 ms refused at 99, sent at 100 and with the limit off.
- Loop: the defaults and both clamps. Ten sends, each gap exactly 10 s (not at 9,999 ms, keyed at 10,000), across the clock's 32-bit wrap. Every send plays the same samples from the start. Stopped with "cap" after 10 key-ups and 10 unkeys, and nothing after. A cap of 1 sends once. The third key-up refused: stopped after 2 sends, never keyed again. Key, PTT or other during the gap: no extra unkey and no key-up for 59 s. A stop between the clip's end and the main loop's poll: one unkey.
- Mutation check (copies in the job folder, not committed). The tests catch each of these: the gap ending at `>` instead of `>=` (4 failed), a stop in the gap ignored (6), the cap off by one (3), the decoder not reset between sends (2).
- `make check`: exit 0, `check-keyer` included. No full suite and no firmware image, as the brief says.

## For keyer-tx (next)
- `keyer_read` runs in the audio interrupt and `keyer_stop` in the main loop. After a stop, one block already being read can still decode to its end. The glue sends silence once unkeyed, as FG:336 does.
- `key()` must return the result of the policy check and `Request_TxOn` at once. A later drop (protection, TX timer) comes back as `keyer_stop(KEYER_WHY_REFUSED or _TX_TIMER)`.
- Nothing here is on a radio. No dependencies, permissions or docs changed.

Next: `keyer-tx` (the glue, the hooks, the interpolator and `test_keyer_glue`), and `audio-rec`, which also waits only on this job.

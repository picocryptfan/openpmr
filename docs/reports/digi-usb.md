# Report: digi-usb, plain DIGI sends the computer's sound, never the microphone (25 Dec 2026)

Branch `digi-usb`, from `batch-12c` 8e7682f23. Tested on a computer only: no radio. The owner's yes of 25 Dec 2026 to the question in `digi-tx.md`.

## What changed (141595657)
One line in `uhsdr_board.h`, `TX_SOURCE_NOW`, says where TX takes its sound from: the user's "TX audio from", but USB audio when that is mic and the mode is DIGI with no codec of the radio's own. It is worked out each time and stored nowhere, so leaving DIGI brings the mic back at once.

| "TX audio from" | Plain DIGI before | Now |
|---|---|---|
| mic | the microphone | the computer's sound, as on USB audio |
| USB audio; USB I/Q; line in left, right | that source | the same |

Bluetooth is not a choice of that setting. Its PTT keys as CAT's does; its sound is analog and doesn't pass the processor's serial or I2S links (`stock-firmware.md`). Which codec input it uses is not known: with the setting on mic, nothing from any codec input goes out in plain DIGI now, so a Bluetooth microphone's sound doesn't either. To settle it: a Bluetooth mic on a radio, in USB, on mic and then on line in.

## Every place that reads the source
- **On the source in use now:** the TX processor (which samples, and the mic's gain and boost), the codec's key-up (input path, bias, its 10 ms wait, line gain, the mic gain turned while keyed), the mute times at the key-up (0 ms as on USB audio, 40 ms on mic), the USB buffer (takes packets while keyed), VOX.
- **On the user's choice, on purpose:** the settings row, its store, CAT's mic gain and the link's settings answers, so nothing shows as changed; the "Line in gain" row; narrow FM's path for a channel (`NarrowFmByChip` asks about FM, not the mode you are in).
- **No difference by reading:** the places that only ask for USB I/Q; our own sends and Olivia (USB and LSB only); auto tune (never starts in DIGI). No screen shows the source: the encoder box's text is kept but nothing draws it.
- **VOX** listens to the computer's sound only, in every mode. In plain DIGI it now does so on mic too. Going into DIGI with the computer already playing keys nothing before 3 s of quiet.
- **TX watchdogs:** the TX timer counts keyed time and has no input for the source (read), so it ends a silent over too. The no-power trip is for a steady carrier, on TUNE only.
- **No computer, or no program playing:** silence. New: after an over of 0.3 s or more in plain DIGI without one USB packet, "DIGI sends the PC's sound / No sound came over USB". It comes after the over, since the message line waits for receive. A program that plays silence gives no note.
- **Clicks and old blocks:** a key-up in DIGI right after a voice over on the mic, the computer silent, is 0 from the first sample. The voice over after DIGI has the same bits as before it.

## The two Lows of review-own-digi
`digi-tx.md` said a keyer clip is let through in DIGI: it can't start there; corrected (903a64d12). `test_digitx` now checks the peak from the first sample.

## Tests
On 50f733ae8, 0 failed in each: digisrc 226 checks, txrxswitch 1061, txrxswitch_dev 1887, unknown_board 244997, ambench 1400, and 26 more that read a changed file (spur, mutewait, pttwait, pttrefuse, pttstop_glue, txp_glue, chan_glue, save_result and others).
On 903a64d12, the same firmware code: digitx 1887, vox_glue, vox_glue_rx, digsend 4263, voicelim 1201, fdvair 56, fdvtail 8953, fmdev 3428, fmdec 738, txpeak 540, cwkeep 162208, cwstop 78, pttover 1939, pwrfloor_glue 1729700, tuner_glue 12703, send_glue 4003, keyer_glue 508, olivia_glue 401, and menuwalk, tune_glue, txc_glue, meters_glue, ft817mode, fault, wspr_glue. Not run: the full suite.
ARM syntax check since 8e7682f23, on the same code: plain, dev and rx, 163 files each, 0 with errors.

New: `test_digisrc` (the codec's registers and the mute times, code cut from the fork). `test_digitx` and `test_vox_glue` have new cases; `test_menuwalk`'s wanted text of `codec.c` follows the new name; `test_fmdev`'s stub has two fields more.
Broken copies, in a tree made for them, the copy itself passing; each caught by a test that ran and failed (exit 1):
the setting everywhere (6 failed in digisrc, 9 in vox_glue, 40 in digitx); FreeDV, RTTY and PSK31 taken too (10, 5); line in taken too (4, 13); the processor on the setting (40); the mic's gain on the computer's sound (40); the mic's bias (4), the mic gain while keyed (4), line gain (4) and mute times (2) by the setting; the USB buffer (2) and VOX (4) by the setting; no note (9), the note after every over (3) and after TUNE (9).
One copy changes nothing and passed: `Codec_SwitchTxRxMode` picking the mic's path by the setting, since the function it calls asks again.

## The review's four Lows, mended
The review (25 Dec) found nothing above Low. The note no longer covers VOX's own "VOX locked", and isn't shown when VOX keyed the over; both cases are in `test_vox_glue`, and each fails with its mend undone. VOX's help names DIGI on mic. The app's restore asks for a tick of its own when "TX audio from" goes from line in to mic with VOX on.

## Next
The two images (`fwrx digi-usb`), then the review. On a radio: "TX audio from" on mic, DIG-U, a tone from the computer at a low step, the microphone tapped; then PTT with no program playing, for the note.

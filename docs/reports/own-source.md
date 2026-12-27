# The radio's own digital sends, whatever "TX audio from" is set to

Branch `own-source`, from `batch-12d` b9f5653cb. Code 3a98e4746, the app's words e768d4e7c, docs d618fbf84, a WSPR test line 00eb4eee8. Mends from its TX review: e5cc78ccc, e98aeafba, f2dd6a3d4, two tests' builds 293b56782 and dee541409, docs 33359a67c. No radio, port or probe was used.

## What was wrong
FT8, FT4, JS8, WSPR, Olivia, SSTV and Feld Hell each asked for `ts.tx_audio_source == TX_AUDIO_DIG`. The setting starts on mic, so the radio refused all of them. FT8 was seen refused on the radio (ERROR 9); the others are by reading the code.

## What it does now
- `RadioManagement_SwitchTxRx` decides once for each key-up, just before `Codec_PrepareTx`: `pmr171_own_src` is 1 when one of our sends is keyed (`Pmr171Ft8_Holding`), or was stopped after it asked for TX, and 2 (`TX_SOURCE_PICTURE`) when an SSTV picture is armed in USB or LSB. It goes back to 0 at the end of the switch, once receive is back or when the key-up is refused. TUNE never sets it.
- The brief wanted it decided before the key-up is asked for. The switch is later than that but before anything reads the source, and an operator's PTT that ends a send before the switch then gives a voice key-up, not a silent one.
- `TX_SOURCE_NOW` is USB audio while it is 1 or 2. `TX_SOURCE_SET` is the old line: the user's choice, plain DIGI included. The setting, its row and its store are never written.
- USB I/Q works too. In an own send the source in use is USB audio, so the samples take the usual modulator and its peak limit, not the I/Q path; `test_digsend` finds them the same, sample for sample.
- If CAT, the link or VOX holds TX on after a send has ended, the rest of that key-up is silent, since the microphone was never opened in it. With the setting on USB audio the computer's sound goes out, as before.
- Changing the setting no longer ends a send. PTT, a key, a mode or sideband change still do.

## Mends from the TX review
1. A send stopped between its request and its key-up no longer opens the microphone (e5cc78ccc). The stop leaves its request up until the next tick, which unkeys; a key-up made of that request is now silent. If the mic's PTT, a program, the link, VOX or a KEYER clip asks in that time, the key-up is theirs. The tick after still asks for TX off, as it did before this branch: by reading, a program's PTT holds through it, and a mic PTT is cut and has to be pressed again. A press within 150 ms of the send's last tick is taken as its stop and keys nothing.
2. A KEYER clip goes out with a picture armed, and the picture stays armed (e98aeafba). This was the smaller change: one condition where the key-up is decided.
3. A picture armed during an over changes nothing in it, on any source, and waits for the next key-up (e98aeafba). The same holds after a picture that was sent in that over.
4. The manual, the changelog and `docs/protocol.md` say what takes an armed picture, its 60 s, and to press again to talk (33359a67c).
5. The silence after a send that a program holds on is a line in the manual. No note on the radio fits: the PTT's own says "let go, then press to talk", and a program holds this one.
6. The two old comment lines in `firmware/sstv/sstv_send.h` (f2dd6a3d4).

Found on the way: `test_unknown_board` had not built since 3a98e4746, because it includes `test_txrxswitch.c` without its last part. It builds again (293b56782). `test_spur` had not linked since the same commit and links again (dee541409).

## Each reader of the source, in an own send
| Reader | Now |
|---|---|
| `tx_processor.c` AudioBufferFill, Run | `TX_SOURCE_NOW`: the send's samples on the USB way |
| `tx_processor.c` `voice` (EQ, compressor) | the setting, unchanged: `tx_own` already keeps both off a send |
| `codec.c`, four places | `TX_SOURCE_NOW`: the microphone isn't opened or powered, the line gain stays 0 |
| `radio_management.c` mute times | `TX_SOURCE_NOW`: as USB audio |
| `usbd_audio_if.c` | `TX_SOURCE_NOW`: the computer's packets are taken and replaced |
| `pmr171_vox_glue.c`, three places | `TX_SOURCE_SET`: VOX hears the computer only if the user picked it |
| `audio_driver.c`, `audio_convolution.c` | the setting, unchanged: receive only |
| `pmr171_tuner_glue.c` | also `pmr171_own_src`: a picture on the operator's PTT starts no auto tune |
| `pmr171_txcarrier_glue.c` | also `pmr171_own_src`: never the BK4819's own FM from the microphone |
| `Pmr171Ft8_TxAudio` | `TX_SOURCE_NOW` |
| `Pmr171Ft8_Send`, its tick, and the JS8, SSTV, Olivia, WSPR and Hell mode checks | the source is no longer asked |

## Tests
After the mends, at dee541409, checks and failures: `test_send_glue` 4030, `--wspr` 3606516, `_rx` 1010, `_fdv` 4049; `test_digsend` part 3 1412; `test_dec_glue` 38; `test_txrxswitch` 1142; `test_unknown_board` 254795; `test_spur`: 0 failed.
- `test_send_glue --wspr` now decides the source at the switch, as the radio does, and tries 8 kinds of stop just before it: FT8's stop, a new send, a new station, the panel's stop, JS8's stop, WSPR's link gone, a panel key and WSPR's own stop, each with nobody else, a program's PTT and the mic's PTT. Without the mend the first 7 key up from the microphone; WSPR's own stop never did, since it is taken at the tick.
- `test_digsend` part 3 finds an over and a clip the same, sample for sample, with a picture armed and without. `test_dec_glue` runs the SSTV send's own code from arm to end.
- Each of 14 rules of the mends undone in a copy of 293b56782: all 14 caught, each by a test that ran and ended with 1.
- The other 66 tests that `make` ties to the changed files, or to files that read the source, and `test_digsend` parts 1, 2 and 4: 0 failed, `test_voicelim` and `test_fdvair` among them. They ran between e98aeafba and dee541409, where only tests and docs changed.
- `armsyn.sh` since acb191bca: 165 files, 0 errors, for the TX image and for the receive-only one, at 293b56782.
- Two checks in `test_send_glue` and one stub changed because the review reverses them: USB I/Q with a picture armed was silence and is now the computer's I/Q, and the source is no longer decided at the request.

Before the mends, built and run on 00eb4eee8, checks and failures:
- `test_digsend` parts 1 to 4: 198, 180, 1385, 2985; 0 failed. Ten senders by five sources are the same as with USB audio, the ended send is silent, the voice after it is unchanged. WSPR and Hell are not in that loop: `test_send_glue --wspr` (3062346, 0 failed) sends beacons on mic, and `test_hell_glue` checks Hell's key-ups.
- `test_digisrc` 346, 0 failed: the codec's writes, gain and mute times in a send, and in the voice key-up after it.
- `test_txrxswitch` 1130, 0 failed, on the real switch. `test_send_glue` 4024, `_rx` 1010, `_fdv` 4043, 0 failed, with FT8, JS8 and WSPR run on mic.
- `test_hell_glue` 390, `test_olivia_glue` 397 (each start on the next source), `test_acall_text` 13999 (on mic), `test_tuner_glue` 12804, `test_tuneoff` 1222, `test_digitx` 1887, `test_fdvtail` 8953, `test_fmdev` 3428, `test_txpeak` 540: 0 failed.
- `test_tune_glue`, `test_txc_glue`, `test_vox_glue`, `_rx`, `test_modekey_glue`, `test_wspr_glue`, `test_dec_glue`, `test_menuwalk`: passed.
- Web (wspr, demo, olivia, sstv, decoders): 41 passed, on the tree of e768d4e7c. `armsyn.sh` since b9f5653cb: 165 files, 0 errors, at d618fbf84.
- Each of 19 rules undone in a copy of the branch: all 19 caught, each by a test that ran and ended with 1. Two needed a second go: one change didn't compile, and the beacon's rule is only tested by `--wspr`, whose first two tries ended with 255 and no output (cause not known); the third gave 557 FAIL lines.

Checks turned over because the brief reverses what they asked: a refusal or a stop with the mic picked, in the tests of JS8's automatic reply, WSPR, Hell, Olivia and SSTV. They now check that the send goes out. In the WSPR test AM is refused in that line's place: without a line there, a later check (`wsprsend.h` 361, "said in -1 s") fails on b9f5653cb too, so it hangs on the test's clock, not on this change.

## Not run
The full host suite and the simulator. Of the web tests only `oproto` and `refusal-texts`, which read `docs/protocol.md`, were run again: the mends change nothing under `web/`.

## Look at first in a TX review
1. The three lines in `RadioManagement_SwitchTxRx`, and that nothing reads the source before them in a key-up.
2. `stopped_ask` in `pmr171_ft8_glue.c`: who else may be asking when a send was stopped before its key-up.
3. `Pmr171Ft8_OwnKeyUp` and `t_next` in `pmr171_dec_glue.c`: an armed picture takes the next key-up, a program's too, but not a KEYER clip's or the over it was armed in.
4. The silence after a send that another source holds on.

## Not proven without the radio
- That each mode goes out on the air with the setting on mic, at the level it has on USB audio.
- That the real codec's microphone sounds the same at the next PTT, and that no click or sound leaks in at the key-up.

## Next
The coordinator: the queued `fwrx` build (it makes the TX and the receive-only image), a review of the mends, then on the radio FT8_SEND and a voice key-up with the setting on mic.

# Report: app-rx-audio (A-6, receive half), 16 Dec 2026

Branch `app-rx-audio` from `flash-room-3` (4ac4c3b0, PR #64). Holds #64. No radio run: the radio rows are below.

## Done
| item | commit | tests |
|---|---|---|
| Firmware: `firmware/oproto/oprxaudio.[ch]`, the tap in `audio_driver.c`, SUBSCRIBE, pump and cap bit in `pmr171_oproto_glue.c` | 6baee27a, b315e105 | `test_oproto` `t_rxaudio`: 21 new checks |
| Web: `rxaudio-worklet.js`, `rxaudio.js`, `rxaudio-ui.js`, the Audio section of Receive, `link.js` emits `audio` | c8e70f3c | `web/test/rxaudio.test.js`: 8 tests |
| `docs/protocol.md`: AUDIO format 2, cap bit 8, the USB row, the 1.6 note | f5c7bea9 | |

No test failed before a fix: the tests are new with the code. `oproto.c` accepted only format 1 (`OPE_BAD_VALUE`); it now takes 2 too.

## Choices
- Rate: 12 kHz, 16-bit mono (format 2), 240 samples (20 ms) a frame, 491 B on the wire, 50 a second. Why: it covers 0-6 kHz, more than SSB, CW, FM voice and the digital modes' 200-3000 Hz use; it is the rate UHSDR's own DSP runs at and WSJT-X decodes at; and 48 kHz divides by 4, so the tap averages 4 samples. The cost of that average: -0.9 dB at 3 kHz, -3.7 dB at 6 kHz, and 6-12 kHz folds back (9 kHz at -10 dB), heard only on filter paths wider than 6 kHz (wide AM). 8 kHz needs a 6-sample average (-2 dB at 3 kHz) for 33 % fewer bytes; the link doesn't need them.
- Where: `adb.a_buffer[0]` just before the DMA copy (`audio_driver.c`, after the Koch and CW practice mixes): line level, after demodulation, AGC and the EQ, before the speaker volume. It is zero where the speaker is muted (squelch, the hop's retune, filter changes). The Koch and CW practice sidetones are in it; the key beep is not.
- Drops: a frame goes only when the CDC ring has room for it and 256 B (`OP_RESERVE`) for replies; else it is dropped and counted (`busy`). The ring holds 7 frames (140 ms, 3.9 KB of RAM); past that a frame is lost (`full`). The counter counts every frame made, so the app sees each gap.
- Bluetooth: no audio (SUBSCRIBED rate 0, no cap bit on that link). The cap bit is set per link and only in a build with the tap (`PMR171_NO_RX_AUDIO` leaves it out).
- Key-up: the tap is in the receive processor, called from the RX branch (`audio_driver.c:2997-3020`), so a key-up pauses the stream and the subscription stays: audio comes back at unkey with no new SUBSCRIBE. The app plays silence meanwhile (an underrun, ramped). Stopping it on key-up would cost a SUBSCRIBE round trip at each unkey for nothing.
- Protocol: no minor bump. The radio refused format 2 before, and a client checks cap bit 8, as JS8 came later in 1.2.
- Web defaults: volume 70 % (gain = volume squared, kept in localStorage), 80 ms buffered before play, a skip back to 80 ms past 400 ms (the two clocks drift), a gap up to 50 frames played as silence, longer as a new start; 4 ms ramps at every join. Format 1 frames are counted and not played.

## The interrupt's cost
Per 32-sample block (one audio interrupt, every 0.667 ms): about 440 instructions with the stream on (8 x 51 for each group of 4 samples, about 26 to enter and leave, 3 for the call through the glue), counted by tracing the Cortex-M7 `-O2` assembly of `oprxa_tap` with the build's flags; about 25 more once per 20 ms frame. Off: a load, a compare and a return, plus the call. Cycles and the real CPU load: not known until the radio row (DWT cycle counter).

## Is the link fast enough?
| link | rate | stream 5 | share |
|---|---|---|---|
| USB full speed, CDC (protocol §5) | at most 1.2 MB/s | 24 550 B/s | about 2 %; with 512-point spectrum at 30/s (16 KB/s), about 3.5 % |
| Bluetooth SPP | 11 520 B/s, streams kept under 8 000 | 24 550 B/s | 213 %: not carried |
The CDC ring is 2048 B (`usbd_cdc_if.c:85`), so a frame waits for 747 B free. What the radio's CDC really moves while the main loop is busy (FT8 decodes): not known until the radio row.

## Builds
- Build 1 (`firmware-pmr171`): rc=0, warnings 36, layout ok, bank 1 112 100 B free (#64 at 016a2de4: 112 708 B, the base here also holds master's merge). It ran while b315e105 was made, so which tap it compiled is not known; it counts for no commit.
- Build 2 on b315e105: `firmware-pmr171 rc=0 139s warnings=36 errors=0`; `layout: bank 1 805516 B used, 111988 B free; sectors 8-9 256991 B` (#64 at 016a2de4: 112 708 B).

## Tests on b315e105
`test_oproto`: 0 failed (124 good and 152 bad vectors). `node --test web/test/`: 310 of 310 (c8e70f3c; no web change after). `tools/layout-check.js`: pass in 152 cases of 19 views, 4 known failures (front panel keys on a phone), on c8e70f3c.

## Radio rows (receive only, the owner there)
1. Connect the app over USB, Receive, Play: SSB on a busy band plays; the radio's speaker and volume as before.
2. FM on a local repeater: plays, silent while squelched, no click at squelch open and close.
3. While it plays: change frequency and mode from the app; replies stay quick (PONG round trip as before).
4. FT8 on: decodes go on while audio plays; PONG's drop counts and the stream's gaps noted.
5. Bluetooth: Play says the link doesn't carry audio.
6. DWT cycle counter around `oprxa_tap` for the real cost per block.

## Carry-up onto 3155ab50 and the chain (carry-f, 22 Dec 2026)
- Merged base 3155ab50, then the approved heads of #264 (bye-simple, dbee61a9) and #78 (ctl-rx, 117d8eab); no other chain member conflicts. Merge commits, no rebase.
- Base: protocol.md's version line names both 1.6 additions (tuner memory, then AUDIO format 2 and stream 5); `test_oproto` builds `oprxaudio.c` with the base's `oproto.h` dependency; vectors.json keeps both sides' vectors (131 good); audio_driver.c keeps both declarations; oproto.test.js counts are 131 (ok 131 - 12) and 60 + 53 + 35 + 8.
- Base, a silent mis-merge: both sides changed the bad-vector count `60 + 8 + 35` to `+ 1` (a tuner vector and AUDIO format 3), so git kept one `+ 1`; set to `+ 2` (the web test failed with 105 against 104 before).
- #264: the uhsdr `SRC +=` line keeps both `usbq.c` and `oprxaudio.c`. #78: index.html keeps the Audio section (`rxa`) and then the Receive section (`rxctl`).
- Tests on the carry: test_oproto 0 failed, test_audiofx 0 failed, all 65 web test files pass. No firmware build here (queued on #96, which holds this head).

## Next
- The radio rows above, after #64 merges.

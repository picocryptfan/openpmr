# A sharper waterfall: the receiver's I/Q to the app (fall-hd, 28 and 29 Dec 2026)

Branch `fall-hd-app` (#483). It holds #477 (one drawing for every waterfall) and #480 (the radio's part). The commits have the details of each step.

## Decided: the I/Q itself, not a larger FFT in the radio
| | I/Q, 48 kHz (built) | 4,096-point FFT in the radio |
|---|---|---|
| Fineness | the app's choice, by zoom: 11.7 Hz a bin at 4,096 points, 5.9 at 8,192 | fixed at 11.7 Hz |
| Cable | 197,200 B/s, whatever the app draws | 82 KB/s at 20 rows a second, 197 KB/s at 48 |
| RAM | 21.9 KB ring, 2 KB more in the USB buffer | 32 KB for the samples alone, as floats |
| Main loop | copies and a checksum | a transform for each row, in one piece |

Only the USB cable carries it. Bluetooth (11,520 B/s), firmware from before it and a device linked to a radio at home keep the 512 points.

## The radio's part (`firmware/oproto/opiq.[ch]`, `pmr171_oproto_glue.c`)
- Message 0xDC on stream 7, second capability word bit 9. 224 pairs a frame, 214.3 frames a second, 920 bytes each. Each block of 32 samples has its own scale, up to 256 times.
- Taken after the I/Q correction and before the shift to the dial, so its middle is the local oscillator, 12 kHz off the dial. Each frame carries that frequency; the first of a run has it too, also after a tune while the stream was off (the review's mend).
- **While sending** none is made and none goes out; what waited is dropped, and one number is skipped so the client sees the break. What is in the USB buffer at the key-up, two frames at most, still leaves. A flash backup pauses it.
- **Replies first**: a frame goes only while 2,080 bytes stay free, after the receive audio: 1,631 at the worst in the test, and the largest reply is 1,032. The radio never waits for the client. With nobody reading, whole frames are lost and counted.
- The USB buffer went from 2,048 to 4,096 bytes, as a load leaves every 3 ms. The checksum works four bits at a time: the same result on every length from 0 to 1,100 at 8 addresses.
- Counted: frames sent, frames lost to a full ring, and the longest time the main loop stayed away. 107 ms or more with a loss is the main loop, less is the cable or the computer.
- RAM is in D1. The build of 405b18f67 left 67,276 bytes between the end of `.bss` and the top, which the stack has; how much the stack uses is not known.

## The app's part
- **`web/iq.js`**: each line of the screen's own pixels is worked out from the samples: Hann windows of 43 to 171 ms, each bin's power moved to the pitch and the moment it came from (reassignment: Kodera 1978, Auger and Flandrin 1995). Zoomed in, up to half of the picture is the plain look. It runs in a worker, and keeps 21.5 s of samples (4 MB) to work the picture out again after a zoom.
- **One owner of stream 7**: asked for while a picture is on the screen, let go 2 s after. The FT8, JS8, text and CW pages ask for the receive audio only when no I/Q comes in 2 s, and not at all on a device linked to a radio at home.
- **`web/fall.js`** lays such a line on the screen as it is and moves by whole pixels. **`web/zoom.js`**: 48 to 3 kHz by two fingers, the wheel or + and -; one finger or the mouse dragged sideways tunes.
- **Lost frames**: up to 4 in a row (19 ms) are filled from what was heard on both sides. So a signal that ended in the hole is drawn up to 19 ms too long, and the picture doesn't mark it. A longer hole stays one, with soft ends.
- **A processor too slow for it**: the picture skips to the present when it is 2 s behind (the review's mend; before, it fell 10 s behind and the lines then stopped).

## On the radio
28 Dec 2026, receive only (`tools/record-iq.py`, 60 s on 7.848 MHz): 12,854 frames, 2 lost, no bad checksum, 197,110 B/s. Free processor time 87.3 % during it; the longest audio block since the start 0.105 ms, of 0.667 there is.
- The two lost are next to each other, 58.74 s in: nothing left the ring for about 112 to 121 ms. What stopped it is not known; the new counters would tell.
- Not seen on a radio: the app's picture, the I/Q beside the sound and FT8, a key-up during it, the counters.

## Speed (laptop, i5-8365U, software drawing)
60 frames a second at 2x and 3x. The worker takes 3 to 6 % of a core, 36 % while a zoom is worked out again. A look: 0.34 ms at 4,096 points, 1.0 at 8,192. A phone, and memory over hours: not measured.

## Tests
- On 31f40f39e, C: `test_opiq` (27), `test_streams_glue` and its receive-only and no-audio twins, `test_usbq` (2,522): 0 failed. `test_oproto`, `test_helloack_rx` and `test_restart_glue` ran on the merge, before the counters.
- On 31f40f39e, web: the files of `web/test` in groups, 0 failed, but `activations.test.js` was not run. Python: `test_oproto.py`, `test_record_iq.py`: 34 passed. ARM syntax: 55 files, 0 errors.
- `js8-dash.test.js` had become weaker than before (any drawing passed). It now checks the signal's place and strength, the noise beside it, the number of rows in 3 s and that old rows stay.
- The review's mends, each with a test that failed before it: five lost frames in a row lit the whole line; a hole in the first moments left the waterfall dark; a slow processor; a drag cut short by losing control, after which the next drag jumped to the old frequency; a page with no picture that worked out another page's; the first frame's middle.
- Rust, run by the review on 98f13cf71: `cargo test --offline --locked -p openpmr-link --lib`, 206 passed, 0 failed, 4 ignored, `the_iq_stays_at_home` among them.
- Not run here: the firmware builds and the whole host suite (the merge check does).

## Still not sharp
- FT8 tones are tight at the page's 5 CSS pixels a second. At 3 kHz wide a voice's upper harmonics smear, and CW dots have short bars at their edges.
- Two strong signals 100 Hz apart, beside a lost frame: the filling can't tell them apart, and about 1.5 kHz around them lights up for a line.
- A frame lost in the same moment as a tune: up to 19 ms of a strong signal stand at the wrong frequency.

## Next
1. The two firmware builds, then one merge check for #477, #480 and #483.
2. On the radio, receive only: 40 m FT8 for 66 s, the I/Q beside the sound; each decoded signal's side and frequency in the picture. Then the FT8, JS8 and CW pages, the cable pulled and put back, Bluetooth.
3. With the owner's yes, one key-up during it: a frame's number skipped there, and none sent until it ends.

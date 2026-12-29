# SSTV: why the radio missed a picture the computer read (sstv-miss, 28 Dec 2026)

27 Dec, 14.230 MHz, Scottie 1. About 19:24Z the computer's build of our decoder read a whole picture from the radio's USB sound and the radio read none; 19:56Z the radio read one whole, 20:24Z 190 rows of one that faded. Counts and levels only: the recordings stay on the computer.

**Answer.** The cause at 19:24Z isn't proven and can't be from what was kept: the radio's own state wasn't read in that row. What stands out is that the decoder's opening (the leader and the VIS code before a picture) was much weaker than its picture lines, and the missed picture's had the least to spare of the three: the shortest leader count, lost first with the dial off, and level with 20:24Z's under added noise. That is mended (15300e795). What would settle the cause: the radio's own feed recorded beside the USB sound.

## How the radio feeds it (read, at 3c6cdac2e)
- 12 kHz blocks from the audio interrupt, after the demodulator and the decimation, before the audio filter, the noise reduction and the AGC (`audio_driver.c`, `Pmr171Dec_AudioTap`), into a ring of 8,192 samples (683 ms). The main loop drains it in pops of 256 samples, fed on in 128s.
- What can hold a start back: TX or a key-up on its way (nothing copied); a mode other than USB or LSB; a change of the sound's rate or of decoder (it starts afresh); the main loop held longer than 683 ms (whole blocks dropped); FT8, FT4, JS8 or WSPR holding the shared RAM. No squelch, no slot. The longest main-loop pass on record is 208 ms (the same figure after all 12 SSTV rows kept), and in the missed picture's row no SSTV line came, so no false picture was in the way.
- The level doesn't matter: only the phase from sample to sample is used.
- What the old start needed: 100 ms net of single milliseconds within 120 Hz of 1900 Hz (each bad one took 3 off), two in a row under 1500 Hz, then bits read against a fixed 1200 Hz. A crackle in the leader threw the whole count away, and nothing was looked for during a picture, so one cut off hid the next opening for 20 lines (8.6 s in Scottie 1).

## The three openings as kept (the sound's noise is already in them)
Noise pulls every tone towards the middle of the passband (1700 Hz). Bits at 1100 Hz must read under 1200:

| picture | leader over the rest | leader count (needs 100) | highest "1" bit | radio |
|---|---|---|---|---|
| 19:24Z | 3.9 to 4.5 dB | 148 | 1186 Hz | none |
| 19:56Z | 3.8 to 4.1 dB | 181 | 1182 Hz | whole |
| 20:24Z | 5.8 to 6.3 dB | 239 | 1183 Hz | 190 rows |

As kept, and from 48 different first samples, the old decoder takes all three. So the radio's feed at 19:24Z was either a little worse than its USB sound, or something else stopped it: not known which.

## Taken, old and new (30 tries each; 10 for the dial, 5 for the tone)
| case | 19:24Z | 19:56Z | 20:24Z |
|---|---|---|---|
| noise added 15 dB under the tone (in 3 kHz) | 24, now 30 | 28, now 30 | 25, now 30 |
| 12 dB | 15, now 30 | 24, now 30 | 15, now 30 |
| 10 dB | 5, now 30 | 15, now 30 | 6, now 30 |
| 6 dB | 0, now 30 | 1, now 30 | 0, now 26 |
| 3 dB | 0, now 26 | 0, now 26 | 0, now 18 |
| 0 dB | 0, now 6 | 0, now 12 | 0, now 3 |
| dial +30 Hz off, noise 15 dB | 0, now 10 | 7, now 10 | 4, now 10 |
| +50 to +100 Hz | 0, now 10 | 0, now 10 | 0, now 10 |
| -50 Hz | 0, now 10 | 0, now 10 | 8, now 10 |
| -75 Hz | 0, now 3 | 0, now 8 | 0, now 2 |
| -100 Hz (a tone at the filter's edge) | 0, now 0 | 0, now 0 | 0, now 0 |
| a steady tone at 1500 Hz, 10 dB under | 0, now 5 | 0, now 5 | 0, now 5 |
| at 2600 Hz, 10 dB over | 0, now 5 | 0, now 5 | 0, now 5 |
| a tone between 1500 and 2300 Hz as strong or stronger | 0, now 0 | 0, now 0 | 0, now 0 |

Levels from 60 dB under to 40 dB over: all taken, old and new. Tones at 400 and 3000 Hz up to 20 dB over: no effect, so what the audio filter would have cut there isn't the cause. Whole pictures with noise: at 8 dB the 19:24Z one comes in whole 4 times of 4 (old: never), at 3 dB 3 of 4.

## The mend (15300e795, `firmware/sstv/`)
Each millisecond the last half second is looked at whole: 190 ms of steady leader, start bit, 8 bits, stop bit. The bits are read against the start and stop bits, not a fixed frequency, and the leader's height above them must be about 7 times the bits' own. The best fit within 12 ms is taken; parity and the four known codes as before. It also looks during a picture, so the next one is caught when one is cut off.
- **False starts**: none, old or new, in 7.2 h of kept SSTV, RTTY and PSK31 sound and 7.4 h of nine other kinds; none with 32 of those files moved 80 Hz up or down.
- **Size**: `sstv_rx.c` 504 bytes more flash (the ARM compiler, that file alone); 976 bytes more RAM, in the shared mode RAM and only while SSTV is on. Time: about 5% more than the old decoder on the computer; not measured on the radio.
- **Tests** (`test_sstv`): `test_opening` and `test_cut_off`, 4 checks of which fail on the old decoder: at 6 dB it took 11 of 20, at 3 dB none, 90 Hz off 17 of 20, and 17 rows of the picture after a cut-off one. The 3 dB bound was first set at 14 of 20 without a measurement; 10 were taken, so it is 7. No older check was changed.

## The digital mode steps (1c7459bfd)
`test_digstep` runs the real menu row and the real DIGI key step, cut out of the fork: both pass over the number FreeDV had. It fails with either line taken out (9 and 5 failures).

## Tests run on 1c7459bfd's code
`test_sstv`, `test_decrx` (0 failures), `test_dec_glue` (38 checks, 0 failed), `test_digstep`. Not run: the full host suite, `job-checks.sh`, a firmware build, anything on the radio.

## Next
- On the radio: SSTV rows on 14.230 MHz with this build, USB, beside the computer's reading.
- Starting with no opening at all stays an idea for later (1.0 is frozen).
- `docs/reports/sstv.md` is older than this: its RAM figure and its "catch a new VIS during a picture" are out of date.

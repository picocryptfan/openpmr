# decoder-noise: the text decoders stay quiet when there is no signal

Code and tests: c1fb0707b, e256c5018. The brief names `rtty.c` and `psk.c`; the receive decoders are `firmware/decrx/rttyrx.c`, `pskrx.c` and `cwrx.c`, and only `rttyrx.c` changed.

## Characters a minute with no signal of that mode
29 kept recordings (4 to 21 minutes each), at the frequency each decoder listens on. The mean, and the worst recording in brackets. fldigi 4.2.06 as it installs, squelch on. No WeFax recording was kept.

| recordings | RTTY before | RTTY now | fldigi | PSK31 ours | fldigi | CW ours | fldigi | Olivia 8/250 ours | fldigi |
|---|---|---|---|---|---|---|---|---|---|
| FT8, 9 | 10.3 (30.7) | 0 | 0.6 (3.0) | 1.5 (3.7) | 4.9 (21.0) | 0.5 (1.9) | 1.1 (10.0) | 1.8 (2.8) | 0.4 (1.2) |
| FT4, 2 | 35.7 (71.3) | 0 | 3.0 (6.0) | 1.0 (2.0) | 1.9 (3.2) | 0.4 (0.5) | 0 | 1.0 (1.5) | 1.2 (1.7) |
| JS8, 6 | 7.1 (35.9) | 0 | 0.1 (0.1) | 0.4 (0.7) | 0.4 (1.3) | 0.8 (1.4) | 0 | 1.8 (2.7) | 0.1 (0.5) |
| WSPR, 2 | 0 | 0 | 0 | 1.3 (2.3) | 0.4 (0.8) | 1.5 (2.7) | 0 | 1.2 (1.7) | 1.0 (1.2) |
| RTTY, none readable, 5 | 69.9 (136.1) | 0 | 9.9 (32.1) | 4.6 (20.1) | 3.8 (16.6) | 0.6 (0.8) | 0.8 (2.6) | 1.1 (1.8) | 0.5 (1.9) |
| PSK31, NAVTEX, DSC, Olivia, 5 | 0 | 0 | 0 (0.2) | 0.5 (0.6) | 1.0 (1.8) | 0.4 (1.0) | 0 | 1.4 (2.8) | 0.2 (0.8) |
| **all** | **19.2** | **0.0** | **2.1** | **1.6** | **2.6** | **0.6** | **0.5** | **1.5** | **0.4** |

- RTTY at ten other places in the same sound: 14.3 before, 0.1 now; the worst 17.2, on a DSC signal, which is two tones 170 Hz apart as well.
- NAVTEX: ours printed nothing on 28 recordings, fldigi nothing on the 6 it was run on.
- PSK31, CW, Olivia and NAVTEX are unchanged: PSK31 and CW print no clear margin more than fldigi. Olivia prints about one character a minute more.
- The Olivia recording has a real PSK31 station in it, at 500 Hz. Ours read 113 characters a minute and fldigi 111, so our PSK31 is now proven on a real signal, in the computer build. It is left out of the PSK31 columns.

## RTTY: the cause and the mend
- The squelch asked only whether one tone was over the other on average. A carrier, an FT8 signal or a crash on one tone does that.
- Each character is now laid beside the waveform a clean one has, its edges too, since only a station's tones change where bits do. What is left over is about 0.03 clean, 0.25 at the weakest that is read and 0.45 for band sound. Characters wait until a run of them fits, then the whole run prints (`station()`). A clear signal has to fit better, which stops Morse. The levels between and beside the tones told much less apart, so they are not used.

## Weak signals and starts, before and after
- `decoder-compare-text`'s sweep, half length, 50 % / 90 %: steady -10.9 / -7.8 dB both; fading -9.1 / -2.0 before, -9.0 / -2.0 now.
- Eight other texts in 1 dB steps, 45.45/170 and 50/450, steady and fading: the share right is within 0.005 at every step above 50 % copy.
- Characters lost at the start of a call: 0 at +20 and 0 dB both; 0 (45/170) and 0.06 (50/450) at -5 dB both; at -8 dB 1.00 before and 1.12 now (45/170), 2.06 and 2.00 (50/450). The first one shows about 0.4 s after it ends, 0.7 s at -8 dB.
- An over of one letter with no idle after it prints at 0 dB and up. At -5 dB a lone K printed once in 20, 18 before.
- RAM 524 bytes more, flash 692 (the file alone, -O2). Time: 77 steps a character once it is printed, about 6 characters a second; no difference seen on the computer. Not measured on the radio.

## Tests, on e256c5018
`test_textrx`, `test_textglue` (0 failed), `test_rttytx` (100 checks, 0 failed). ARM syntax: 179 files, 0 errors, plain and receive-only. New in `test_textrx`, made-up sound only: carriers, FT8-like signals, crashes, a keyed carrier, two tones in turns, short overs, starts of calls. With the mend undone 5 of the 7 sounds fail; the two with steady carriers printed nothing before either.

## Open
1. PSK31 on a carrier keyed at random on its frequency prints 128 characters a minute, fldigi 18; on two tones taking turns 150 against 1.5. No kept recording shows it. In such a character the half turns are far weaker than the steady symbols (their ratio is near 0; 0.5 to 0.6 from a station), which a mend could use.
2. Two tones that take turns at random still make RTTY print about 41 a minute; fldigi 59.
3. Not tried on a radio, and no firmware image was built.

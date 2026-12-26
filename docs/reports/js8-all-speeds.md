# js8-all-speeds (26 Dec 2026): hear Normal, Fast, Turbo and Slow at once

Branch `js8-all-speeds`, from 748c18e67. No radio in this job; what was read on it earlier is marked "measured".

## Part 1: the numbers
**What the speeds share.** The engine keeps a slot not as a spectrogram but as the audio itself: complex baseband at 3 kHz, 8 bits each way, 6,000 B a second (`js8_modem.c`, `bb_row`). The filter and the rate are the same for every speed; only the length of a row that shares one scale differs (half a symbol). So one ring of it serves all four, and the time spent on the audio does not grow.

RAM by `js8_arena_want` on the computer, bytes (the arena is 262,128 between its guards):

| | slot | next slot's start | search (FFT, spectra, scores) | a candidate (channel, soft bits, LDPC) | all | slot ends at second |
|---|---|---|---|---|---|---|
| Normal | 89,760 | 67,200 | 40,520 | 20,628 | 221,320 | 0, 15, 30, 45 |
| Fast | 60,000 | 45,000 | 33,316 | 23,188 | 166,248 | 0, 10, 20 ... |
| Turbo | 36,000 | 27,000 | 28,116 | 30,020 | 127,360 | 0, 6, 12 ... |
| Slow | 179,520 | 23,040 | 37,656 | 21,964 | 261,688 | 0, 30 |

(The spectra and the channel use the same memory, so the two middle columns overlap.) Four engines side by side: 776,616 B, three times what there is.

**Time.** Slices as the radio cuts them (4 rows, 1 candidate, 8 LDPC passes), mean of 6 made-up slots a cell; host instructions with scalar code. Measured on the radio (24 Dec, image b13ca2b67, 400 MHz; interrupts included): the longest slice, 7.8 ms Normal, 12.2 Fast, 12.5 Turbo, 6.9 Slow (9.1 Normal over 584 slots). Slices times the longest is a ceiling, not an estimate:

| a slot of | noise | 4 frames | 25 frames | ceiling: noise, 4, 25 frames |
|---|---|---|---|---|
| Normal | 38 slices, 42 M | 123, 141 M | 546, 638 M | 0.3, 1.1, 5.0 s |
| Fast | 29, 30 M | 84, 91 M | 367, 391 M | 0.4, 1.0, 4.5 s |
| Turbo | 23, 26 M | 65, 75 M | 381, 455 M | 0.3, 0.8, 4.8 s |
| Slow | 102, 134 M | 274, 371 M | 719, 1004 M | 0.7, 1.9, 5.0 s |

- The audio to baseband: 5.5 M host instructions a second, the same for every speed, so once for all.
- The main loop is not short of time between slices: in receive it makes 7,000 to 10,000 passes a second with 88 to 89 % of the processor free (measured, 24 and 25 Dec, JS8 on).
- **Not known:** the true time of a whole decode on the radio, and which slice is the longest. A count of cycles by speed settles both (added in part 2 to `pmr171_js8diag`).

**What fits.** Time: with 4 frames in every speed, 30 s of audio cost at most 2 x 1.1 + 3 x 1.0 + 5 x 0.8 + 1.9 = 11.1 s of slices. With 25 frames in every speed at once the ceiling is 52 s in 30, so then the other speeds are cut short; the chosen one never is. RAM: the search's memory and the candidate's are never in use together, so one block of about 30 KB holds either, and the ring gets what is left, 33 to 34 s: Slow's 30 s and over 3 s to decode it in.

## The choices
| | RAM | time | loses |
|---|---|---|---|
| (a) all four | the whole arena, as Slow takes today | as above | in a very full band the other speeds' weakest frames |
| (b) the chosen one and Normal | fits by far | less | Fast, Turbo and Slow stations stay unheard |
| (c) all but Slow | no need of the shared block | a sixth less in quiet | Slow, the speed for the weakest signals |

**Recommended: (a)**, as JS8Call does it: its "multi-decoder" is on by default and takes Slow, Normal, Fast and Turbo (`mainwindow.cpp` 2056, 3360).

**The chosen speed never decodes worse:** its slots are cut into the same rows with the same scales; its decode goes first; another speed's decode under way ends at its next slice when the chosen slot is ready; and no other speed takes its frames out of audio that the chosen one still needs. The queue is by deadline, not shortest first: after the chosen one comes the slot whose audio the ring overwrites first (Slow at :00 and :30, with 3 s; Turbo has 27).

## What is seen and sent
- **Screen:** each heard line carries its speed's letter: N, F, T, S.
- **Sending stays on the chosen speed.** JS8Call does the same: an automatic reply takes the speed the program is set to, whatever speed the call came on (`processCommandActivity` and `enqueueMessage` never set one); it only offers "Jump to Fast speed" in the station's menu (970, 1217).
- **Automatic replies** go only to calls heard on the chosen speed. JS8Call answers the others too, on its own speed. That is transmitting, so it is asked, not assumed.
- **Link:** JS8_LIST and JS8_MSG each carry the submode already (`docs/protocol.md` 0x9A, 0x9B), so each speed's slot goes out as a list of its own and nothing changes in the format. JS8_TABLE has no room for it and stays as it is.
- **test.16's page** reads such lists and shows them with their speed (`web/js8-ui.js` 166). One thing suffers: its joiner forgets the messages under way when a list of another speed comes (`web/js8.js` 158), so a "?" for a word the radio lacks may stay in a message of several frames. So the radio sends another speed's list only when it holds a frame. The page's joiner gets a memory for each speed.
- **Setting:** no store id is free to take without asking. Proposed: a row "Hear all JS8 speeds" (off: today's engine as it is).

## Next
Part 2: the ring and the queue in `js8_modem.c`, the joiner by speed, the glue, the screen, the tests.

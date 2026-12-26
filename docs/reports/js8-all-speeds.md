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
- **Not known:** the true time of a whole decode on the radio, and which slice is the longest. A count of cycles by speed in `pmr171_js8diag` settles both (Next, 1).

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

## Part 2: built so far (the engine and the joiner; nothing on the radio uses them yet)
- **b3924ac37, the engine:** `js8_cfg.all`, off by default; off, the engine works as before and its tests pass unchanged. On, one ring holds 33.6 s (Normal chosen), 34.9 (Fast), 34.8 (Turbo) or 34.3 (Slow), in the arena as it is; the build stops if any of the four doesn't fit with 3 s past Slow's slot.
  - `js8_decode_step` gives one speed's list at a time (`js8_list_sub`, `js8_list_slot`, and `sub` in each frame); `js8_poll` says JS8_EV_DECODE while a slot waits. `js8_stats` counts each other speed's slots read, cut short and lost.
  - The queue differs from part 1 in one point: a slot's time is also over when the next one of its speed is whole. By the ring alone, Turbo's slots waited behind the others' and one in 15 was lost.
  - Code: 18,282 B, was 13,478 (ARM compiler, -O2).
- **3ae3c1e80, the joiner:** one `js8_join` for all speeds, each message in its own speed's slots: `sub` is set before a call.
- **Test `test_js8_all`** (new, 90 s bands with frames of all speeds, seen failing on the way on a lost Turbo slot and on a slot lost over TX):
  - Every speed chosen, 3 bands, TX in a slot, a clock that creeps, jumps or passes midnight, a start in mid-slot, a decode at under half the pace: each frame of the chosen speed is the same as alone, in text, dB, Hz and time.
  - Beside a chosen speed, against an engine of its own: Normal 265 frames of 270, Fast 155 of 153, Turbo 239 of 264, Slow 69 of 69. No false one. Turbo loses most: the other speeds are searched once, not up to three times, as their frames are not taken out of the audio.
  - No slot of any speed lost at 12 slices in 100 ms. The chosen slot's decode starts at most two steps after its end. The arena's guards and the blocks' ends hold.
- **Slices** (host instructions): the longest of another speed is 2.5 M, of a chosen Normal 2.8 M, Fast 2.8, Turbo 3.2, Slow 2.8, as alone. So a pass gets no longer than now; there are more of them with a slice. Going into another speed's tables: 0.2 M (once 1.1).

## Tests on the last code commit
3ae3c1e80: `test_js8` js8: 97670 checks, 0 failed; `test_js8_state` test_js8_state: 52 checks, 0 failed; `test_js8_all` js8 all speeds: 4089 checks, 0 failed; `test_js8run` js8run: 125 checks, 0 failed; `test_js8_compose` js8 compose: 166041 checks, 0 failed; `test_js8_words` js8 words: OK; `test_js8_ui` test_js8_ui: 92 checks, 0 failed; `test_send_glue` test_send_glue: 4030 checks, 0 failed. The full host suite was not run (the merge check does).

## Not known until the radio runs it
How long a whole decode takes there. To read, with JS8 Normal on 7.078 MHz for 10 minutes, all speeds on, then off: the longest slice (now 7.8 to 9.1 ms), free processor (now 88.4 %), slots read and lost for each speed (40 Normal, 60 Fast, 100 Turbo, 20 Slow, none lost), `cut` for each, and the cycles of the longest whole decode for each.

## Next (the first job stopped at its token budget)
1. `pmr171_js8_glue.c`: `c.all` from a variable of its own; `join.sub` from `js8_list_sub` before each `js8_join_*` call; `late` and `late_slot` for each speed; `js8_station` from every speed, but `heard()`'s automatic reply only for the chosen one; a list for each other speed, pushed only when it holds a frame, with `slot_of_day` by its speed; JS8_MSG's submode from `m.sub`; `pmr171_js8diag` with the counts above (`tools/swd/run.py diag` reads it).
2. `pmr171_js8_ui.c`: the lines of all speeds, each with its letter (`js8_rx.sub`); the strip keeps the chosen speed.
3. `web/js8.js`: the joiner's `open`, `slot` and `at` for each speed (line 158), and the demo.
4. The settings row, once it has an id (question 1). `test_send_glue`, `test_js8_ui` and the web tests for 1 to 4; `docs/protocol.md`; the changelog.
5. `armsyn.sh`, then the line `fw js8-all-speeds test_js8_all` in the build queue. No firmware image was built; whether 4.8 KB more fits the flash is not known.

## Questions for the owner
1. A new row "Hear all JS8 speeds": may it take store id 501, on by default? (Recommended: yes. Until then it can't be switched on the radio.)
2. Automatic replies only to calls heard on the chosen speed? (Recommended: yes; JS8Call answers those of other speeds too, on its own.)

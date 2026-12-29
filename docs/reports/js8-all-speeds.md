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

**What fits.** Time: with 4 frames in every speed, 30 s of audio cost at most 2 x 1.1 + 3 x 1.0 + 5 x 0.8 + 1.9 = 11.1 s of slices. With 25 frames in every speed at once the ceiling is 52 s in 30, so then the other speeds are cut short; the chosen one never is. RAM: the search's memory and the candidate's are never in use together, so one block of about 30 KB holds either, and the ring gets what is left, 33 to 34 s: Slow's 30 s and over 3 s to decode it in.

## The choices
| | RAM | time | loses |
|---|---|---|---|
| (a) all four | the whole arena, as Slow takes today | as above | in a very full band the other speeds' weakest frames |
| (b) the chosen one and Normal | fits by far | less | Fast, Turbo and Slow stations stay unheard |
| (c) all but Slow | no need of the shared block | a sixth less in quiet | Slow, the speed for the weakest signals |

**Recommended: (a)**, as JS8Call does it: its "multi-decoder" is on by default and takes Slow, Normal, Fast and Turbo (`mainwindow.cpp` 2056, 3360).

**The chosen speed never decodes worse:** its slots are cut into the same rows with the same scales; its decode goes first; another speed's decode under way ends at its next slice when the chosen slot is ready; and no other speed takes its frames out of audio that the chosen one still needs. The queue is by deadline, not shortest first: after the chosen one comes the slot whose audio the ring overwrites first (Slow at :00 and :30, with 3 s; Turbo has 27).

## Part 2: the engine and the joiner (first job)
- **b3924ac37**: `js8_cfg.all`. One ring holds 33.6 to 34.9 s, by the speed chosen, in the arena as it is. `js8_decode_step` gives one speed's list at a time (`js8_list_sub`, `js8_list_slot`). A slot's time is over when the ring comes round to it or the next one of its speed is whole.
- **3ae3c1e80**: one `js8_join` for all speeds, each message in its own speed's slots.
- `test_js8_all`: every speed chosen, 3 bands, TX, clocks that creep or jump: each frame of the chosen speed is the same as alone. Beside a chosen speed, against an engine of its own: Normal 265 frames of 270, Fast 155 of 153, Turbo 239 of 264, Slow 69 of 69. Turbo loses most: the others are searched once, not up to three times.
- Slices (host instructions): the longest of another speed 2.5 M; of a chosen one 2.8 to 3.2 M, as alone. On the radio they are longer: see the last section.

## Part 3: the radio (second job; cb0e32cba, 3a2fa8a62, docs ae230083c)
- **Setting:** row 501, 0 off, 1 on, on by default. Its name is **"All JS8 speeds"**: "Hear all JS8 speeds" is wider than a row's 180 px (`test_settings`). A change starts the engine anew at the next pass in RX, never while TX is on; the stations heard, the inbox and a send under way stay. Off is the engine as before.
- **Lists and messages:** `list` holds the last slot of each speed, the chosen one's first (30) and up to 30 of the others together. The chosen speed's JS8_LIST goes out after each slot, another's only with a frame in it; JS8_MSG names its own speed. A message heard on two speeds is two.
- **Automatic replies:** only for a message of the chosen speed. Two things hold that: the check itself, and `reply_due`, which counts the slot in the chosen speed's length. With the check taken out no test failed, because the second one still refused.
- **A new dial** (frequency, RIT or sideband; `js8_drop`): every slot held, filling or being read goes, the frames not joined yet and the list too. Stations heard, the inbox and messages already whole stay. TX is no new dial, so split and XIT drop nothing. With the row off a new dial does nothing, as before. A slot that began up to 160 ms before the change is still read: it is the new dial's but for that much.
- **Screen:** each row starts with its speed's letter, amber when it is not the chosen speed's. A frame's text is read from the word list once, not at each list, so a pass reads one slot's texts at most; opening the screen reads all of it, up to 60 (30 before).
- **Writing to a station heard on another speed:** its line reads "Heard Fast, goes Normal", in the text page and the ready answers; the list of who it goes to shows its letter. Nothing is asked. The clear audio offset is picked by how wide the other station's own speed is.
- **The app's page:** the joiner counts each speed's slots apart (30 places shared, as on the radio); a message of another speed says "on Fast", and picking its station says "Heard on Fast: it goes out on Turbo."; the demo sends one of another speed now and then. **Sleep:** AUTO-SLEEP darkens the screen only; the JS8 tick runs on (`ui_driver.c` 8773), so nothing was changed for it.
- **`run.py diag`:** `pmr171_js8diag` is 33 words, was 12: for each speed the slots read, cut short and lost, the longest slice and the longest whole decode in cycles. An image before this one still reads.
- **`tools/js8/listen.py` (#360): no change needed.** It takes only lists and messages whose submode is the one it set (its line 497), so its counts stay the chosen speed's. It keeps nothing of the others; to record them it would need one.

### Found on the way
- Found in review after 3a2fa8a62 and mended: the room for the other speeds' rows was counted with the chosen speed's among them. From 31 rows on, the next slot of a speed not on the list gave a copy of negative length: a crash in a full band. `test_js8_view` fills the list 20,000 times over; it fails on the code before.
- The 30 places for messages under way are shared by all speeds. When all are full, the message whose last frame is oldest goes, whatever its speed: in a band that full a chosen speed's message can be pushed out by another speed's. Changed on 29 Dec 2026: `js8-places.md`.
- With test.16's page and this firmware, a list of another speed with a frame in it makes that page forget the messages under way: a "?" may stay in one of several frames. A message of another speed that is given up on may come to the page without the list that ends it: the radio's own text stands, as before.

## Tests on 3a2fa8a62 or cb0e32cba (between them only `test_send_glue.c`'s dial and the simulator's frames differ)
- 3a2fa8a62, 0 failed in each: `test_send_glue` 4129 checks, `test_send_glue_rx` 1010 (it did not link on cb0e32cba), step back to this version 90 stores and 188 cut first saves. `stepb_t14` and `stepb_t15` were not run.
- cb0e32cba, 0 failed in each: `test_js8_all` 4169, `test_js8_ui` 103, `test_js8_compose` 166073, `test_js8` 97670, `test_js8_state` 52, `test_js8run` 125, `test_send_glue_fdv` 4148, `test_settings` 6447713, `test_digsend` 4775, `test_uiapps` 68992, `test_usbkbd` 476, `test_pwrwords` 53, `test_acall_glue` 305; `test_js8_words`, `test_menuwalk` and `test_chanui_keyed` pass; 146 store ids, 0 problems.
- cb0e32cba, web, 0 failed: js8 5, js8-dash 15, js8-joins 6, js8-words 8, settings 31, settings-table 4, oproto 23, pages 8, panel-keys 16, strip 24. `tools/swd/test_run.py -k diag`: 35 passed, run just before cb0e32cba on the same two files.
- Broken copies of the glue, `test_send_glue` run on each: 7 of 8 caught (a new dial that drops nothing or leaves the slots held, TX taken for a new dial, empty lists sent, a message under the wrong speed, all joined as the chosen speed, given up on by the wrong speed's slots). Not caught: the reply check, above. A ninth did not build. ARM syntax check on 3a2fa8a62: 174 files, 0 errors, TX and receive-only.
- **Not run:** panelsim (a merge check was running; its JS8 scenes, `setbeacon` and `setkoch` changed), the full host suite, the firmware build (queued), any radio.

## On the radio (4e9942075, 26 Dec 2026, 03:30 to 03:41Z)
Receive only, TX lock on, JS8 Normal on 7.078 MHz, an empty band: no frame on any speed, as on test.16 just before (a computer read none in the same sound either). `run.py diag` after 10.6 minutes; test.16's figures from the same evening beside it.

| | slots read | lost or cut short | longest slice | longest whole decode |
|---|---|---|---|---|
| Normal | 42 | 1, the one it was turned on in | 5.18 M cycles, 13 ms (test.16: 3.09 M, 7.7 ms) | 192 M, 0.48 s |
| Fast | 62 | 0 | 4.89 M, 12 ms | 146 M, 0.37 s |
| Turbo | 105 | 0 | 4.98 M, 12 ms | 127 M, 0.32 s |
| Slow | 20 | 0 | 5.25 M, 13 ms | 484 M, 1.2 s, of the 3 s it has |

- **A pass gets up to 5 ms longer than before**, not "no longer" as the computer's counts said. A likely cause, not measured: each change of speed makes the FFT's and the filter's tables again in one slice. No slice runs while TX is on.
- Free processor 85.1 % after it, as on test.16 in the same state; no audio block late or missed. The update and the settings (215 the same, 501 new) are in order.
- Not read yet: a band with stations on several speeds, a turn of the dial right after :00, the row off and on in mid-slot, and test.16's page beside the new one.

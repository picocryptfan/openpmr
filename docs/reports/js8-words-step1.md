# js8-words-step1: better words and every listed grid in the radio's JS8 list
Branch `js8-words-step1`, from #352 (51433cca) with #354's report and tool merged in. Tested on a computer only: no radio run. The image of #370, which holds this branch's code at 30ab7dff, builds and passes its layout check (4e317f38: 7,845 bytes free in sectors 8-9).

Lines and words with a "?", in 400 messages made up before the word choice was written (`js8_ham_lines.txt`) and in the 332 from before (`js8_corpus.txt`). Counted with `js8_pick.py --sets`:

| The radio keeps | Words | Bytes | New: lines | New: words | Old: lines | Old: words |
|---|---|---|---|---|---|---|
| #352: JS8Call's first 10,800 | 10,800 (624 of them grids) | 65,464 | 281, 70.2% | 12.0% | 179, 53.9% | 9.9% |
| Chosen by borrowed counts (this branch at edb238d2) | 14,100 and the grids | 64,413 | 153, 38.2% | 4.7% | 81, 24.4% | 3.6% |
| Our own words, first list (93d534d2) | 13,800 and the grids | 64,210 | 55, 13.8% | 1.6% | 88, 26.5% | 3.9% |
| **Now: more plain English and callsign endings** | 15,600 and the grids | 65,671 | 66, 16.5% | 1.9% | 42, 12.7% | 1.8% |
| The first list with the borrowed counts | 13,800 and the grids | 64,186 | 53, 13.2% | 1.5% | 78, 23.5% (old file) | 3.4% (old file) |

**The older lines' figures were a little wrong before.** 22 of the 332 lines in `js8_corpus_full.txt`, the file of what JS8Call sends, weren't what it sends. ce21e282 corrected them. The table is counted with the right file, but for the two marked figures, which were not counted again.

**What the new list trades:** of 200 callsigns drawn by rule (`js8_calls.txt`), 34 show a "?" (57 with the first list, 48 in #352), and more everyday English is in. For that, 11 more of the 400 lines have one.

**How the test's new figures were found:** not copied from the firmware. A separate program, written from JS8Call's own source (its word tables, search and packing) without reading the firmware's code, worked them out: words kept, their checksum, frames, bits and "?". All agree with the firmware, every frame. JS8Call's own code, compiled, sends all 732 lines as that program says.

The 17,868 grids go by rule and take 104 bytes more with the character table. `js8_msg.c` was 7,670 bytes at -Os in #352; its size now is not known until the build.

1. **Grids:** the rule is in C both ways. The test checks all 262,144 entries and all 32,400 grids against JS8Call's own table, RR73 and the 32 accented entries too. The generator stops the build if the list ever breaks the rule.
2. **Word choice:** `tools/js8/own_words.txt` was written for this project: about 11,000 words by subject, each subject with a weight set by judgement. `js8_pick.py` makes the usual forms by rule and keeps those JS8Call's list has. JS8Call's own order and made-up callsigns fill the rest. Nobody else's counts, list or text went into it, so the borrowed data and its credits are gone. A `tools/js8/word_weights.txt` of words and weights joins the ranking if it is there, for counts from real traffic later.
   **What the figures don't say:** the same author wrote the messages and the list, so real traffic may show more "?". The weights were not changed after the first count. The callsigns in the new lines end in a Q code. In the old lines 18 of the 48 words with a "?" are the made-up callsigns.
3. **Reads, counted:** a received word takes at most 975 steps of 16 indices and 156 letters. At edb238d2 it was 881 and 91, about 35,000 instructions from the compiled loops, 0.09 ms at one a cycle and 400 MHz; the instructions were not counted again. Flash waits aren't in that; the time on the radio is not known. Well under 2 ms, so no flash was traded for speed.
   A message: 83 typical characters read 4,181 letters (#352's own 84-character text: 50,225). The worst 159 characters a search found read 94,007 (#352: 878,602; the list at edb238d2: 81,399, about 11 ms by the same reckoning). The worst 111 characters found, the longest message #363's keypad can make, read 66,528. These are not proven maximums: the search ran 3 to 4 minutes from each start. `test_js8_words` still builds the text found on the older list, which reads 69,283 now, under its limit of 89,538; the new worst text is over that limit and is not in the test.
4. **While keyed:** a received word costs more than in #352, and the JS8 screen read every row again at each redraw. It now keeps the texts until new decodes come (`pmr171_js8_ui.c`, 4 bytes of RAM), so a redraw reads no words. A list first drawn while keyed now waits for RX (`test_js8_ui`): the rows already read stay up. Each frame is still unpacked twice in RX, once as it is decoded and once for the screen.
5. **Sending:** JS8Call's own code (`test/js8_hb_ref.sh`) reads the older 332 lines as the radio sends them, in Normal and Fast, the same as its own sending.
6. **review-352-2:** a character JS8 has no code for is refused with ERROR 3 before anything is touched, keyed or not (ac0cd064; 3 js8run and 5 send_glue checks failed before it). A text over 16 frames still stops with 2. `docs/protocol.md` says both, and that a send during another source's TX stops with 4 (57d5ed58).

7. **Accents:** the links and the screen's text are UTF-8, JS8's characters Latin-1. JS8_SEND's text is converted in, and JS8_MSG, JS8_TABLE's inbox, JS8_TX and the screen's lines out. A small accented letter goes as its capital. The radio's font has no accented letters, so its screen shows "?" for them.
8. **Refused sends** no longer restart the automatic replies' watchdog.

**Tests changed, with why:** `test_js8_words` now takes a small accented letter as its capital. two "doesn't build" cases used a bad character, which is now refused earlier; they use a text over 16 frames. `test_js8_words` pins the new list and figures.
**Not done:** README's word list line describes test.11, so it stays until the next build. Text from the radio's keypad: nothing sends JS8 from it yet; it would go through the same conversion.
**Next:** on the radio, receive only: time a word lookup and a list of decodes.

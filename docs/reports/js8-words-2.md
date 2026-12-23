# js8-words-2: fewer "?" in received JS8 messages
Brief: the coordinator's `js8-words-2`, with two additions of 23 Dec 2026 (the grid count; a USB stick and U23). Measured on the PC; no firmware change, no radio. Branch `js8-words-2` from 29b681573; tool and test in fedcc65e0. #352's sizes are from 60694c615.
**Answer.** In the flash #352's list takes (64 KB), lines with a "?" can go from 53.0% to 20.5%, and words from 9.6% to 2.9%. A third of that gain in lines comes from a rule for grids alone: 252 bytes of code and table. The full list needs about 1.1 MB in the best packing measured, so it can't go in the radio's flash; without a phone or computer, only a USB stick could hold it, and a stick left in at power-on starts the factory updater.
Corpus, as in `js8-words.md`: 332 made-up lines, 2,666 words. They are typical lines, not recorded traffic, so expect other figures on the air. `tools/js8/js8_pick.py` reads the frames JS8Call's full list sends; at 10,800 words it gives the same 176 lines and 256 "?" the radio's own code is pinned to.
## 1. Grids
- The list holds 17,869 four-character grids. 17,868 follow one rule: index = 10144 + 100 x field + square, over 179 letter pairs in A to Z order (AO, AP, BB ... RP). Checked on every one of the 262,144 entries, both ways, in Python and in C: 0 wrong. Exceptions: 10704 to 10735 (where BO60 to BO91 would be) hold 32 accented characters, and RR73 is an ordinary entry at 217.
- Size: 72 bytes for the pairs and 252 bytes with the code for both directions (one file compiled for the Cortex-M7 at -Os). It replaces the 624 grids now in the table.
- The other 14,531 of the 32,400 grids aren't in the list (BO60 to BO91 among them). JS8Call sends them in pieces, and the radio holds every piece: with the rule none of the 32,400 shows a "?" (53.2% do today).
## 2. Words against flash
#352's packing at 10,800 words is 65,464 bytes: 6.1 a word on average, and about 7.4 for each word added up to 20,000. "Sorted" is a new packing, not written in C yet: words in letter order, each group of 16 dropping the letters it shares with the word before, Huffman letter codes, and each word's own index (18 bits) beside it. Any set of words then works with no index map. A received index is found by reading that array through once.

| Words | List order, no grid rule: #352 bytes, lines, words with "?" | List order + grid rule: #352 bytes, lines, words | Chosen words + grid rule: sorted bytes, lines, words |
|---|---|---|---|
| 10,800 | 65,464, 53.0%, 9.6% | 64,921, 42.5%, 7.0% | 49,914, 28.6%, 4.4% |
| 12,000 | 74,014, 51.8%, 9.5% | 72,355, 38.9%, 6.4% | 55,345, 24.1%, 3.5% |
| 15,000 | 95,389, 46.7%, 8.4% | 91,008, 32.5%, 5.0% | 68,734, 19.9%, 2.8% |
| 20,000 | 133,518, 45.2%, 7.8% | 124,679, 25.6%, 3.8% | 90,111, 14.5%, 2.1% |
| 30,000 | 204,254, 38.6%, 6.3% | 188,968, 17.8%, 2.5% | 134,517, 9.9%, 1.3% |
| 40,000 | 272,855, 22.9%, 3.3% | 259,261, 11.7%, 1.6% | 179,066, 7.8%, 1.0% |

By kind, words of that kind with a "?" (numbers and mixed 0% throughout):

| Set | Callsigns | Grids | Abbreviations | Names | Words | Not in the list |
|---|---|---|---|---|---|---|
| Today, 10,800 | 15.9% | 96.6% | 0.9% | 19.2% | 9.4% | 0.4% |
| Chosen, 13,900 | 1.1% | 0% | 0.9% | 7.7% | 3.7% | 0.4% |
| Chosen, 33,400 | 0% | 0% | 0% | 3.2% | 1.6% | 0.2% |

- **The choice:** pieces ranked by how often JS8Call's encoder needs them, for each bit they take. Weights: 80% English word counts (333,333 words, norvig.com/ngrams), 6% first names (US Census 1990), 4% callsigns (every 3-letter suffix), 10% JS8Call's own order. (The radio's list uses neither the word counts nor the names since efe12704: `js8-words-step1.md`.) The corpus wasn't used to rank words. I added the 10% after seeing the corpus lose ham abbreviations without it (25.5% with a "?"); with it, odd and even lines agree (19.9% and 21.1%).
- **Index map:** keeping #352's packing for chosen words needs a map, and costs more than it gains: 78,526 bytes at 10,800, against 49,914 sorted.
- **Off the corpus:** first names (by how common) go from 53.8% with a "?" to 5.1% at 13,900 words, English words from 17.4% to 8.5%, and random 3-letter callsigns from 26.1% to 23.9%; at 22,300 words the callsigns reach 0%. Sending gets shorter too: the corpus's words take 51,276 bits today and 48,771 at 13,900 words (47,725 with the full list).
## 3. The app
- **The link already carries what's needed.** JS8_LIST (0x9A) holds each frame's 12 characters as heard and its 3 flag bits; JS8_MSG (0x9B) holds the joined text with "?". The app shows the 12 characters and doesn't decode them.
- **Smallest change, app only:** decode the data frames in the app with the full list, join them by offset (10 Hz) and slot as `js8_join_add` does, and use that text when it matches the radio's with each "?" standing for any text. No protocol or firmware change. The test reads all 332 lines back whole from the 12 characters.
- **Still "?" in the app:** messages whose frames came before the app connected, the inbox table (text only), and lines past one JS8_LIST payload in a busy slot.
- **Size:** 977,091 bytes with gzip (1,824,540 unpacked, no grids); the app's scripts are 879,180 bytes today. Load it when the JS8 page first opens. Build it from the submodule at release, never commit it.
- **Licence:** JS8Call is GPLv3 or later, as we are GPLv3. Credit JS8Call and the 2018 copyright line in `jsc_map.cpp` in the README's credits and the app's About, and beside any word file we hand out.
## 4. The full list with no phone or computer
**(a) A USB stick in the USB-A port** (receive only; sending keeps the flash list)
- File: 8,388,608 bytes as 32-byte records, so one 512-byte read a word if the file isn't fragmented; or 2,438,169 bytes as text and offsets, at two or more reads a word.
- Reads a message: with 13,900 words in flash, 0.23 on average and 3 at most in the corpus. With none in flash, 11.7 and 23. Time a read takes on the radio: not known.
- Code: ST's mass storage class and FatFs, read only, link to 5,752 bytes of flash and about 1.4 KB of RAM (compiled alone at -Os; the calling code isn't in it). The USB host core is already in the image, for the keyboard.
- **The catch:** with a stick in at power-on the factory bootloader goes to its updater with no key held (seen on the owner's radio, 5 Dec 2026, `docs/install.md`). With no `FW-NEW.bin` the code shows error 2; with one it reflashes. We don't change the bootloader, so the stick would go in after each power-on. It also takes the keyboard's port: the library has no hub support.
- No stick, or one pulled out: show "?" as now, never wait, and look again when a stick comes back. ST's read call waits in a loop for up to 10 s a sector on a stick that stalls, so it needs a short limit or a step-by-step version.
- The read must run in the main loop only: never in the audio interrupt, never while keyed (hold the lookup until receive).
**(b) A chip soldered at U23 (note only).** U23 is an empty 8-pad footprint on the Feb 2026 photo unit. Whether the test radio's is empty, and whether U23 connects to PG3 and PI2, is not known (`hardware-unknowns.md` row 58, `nor-flash.md`, #252). If it does, a chip of 4 MB would hold the 2.4 MB file.
## 5. Recommendation
| Step | What | Flash for the list | Lines with "?" | Words with "?" |
|---|---|---|---|---|
| Today, with #352 | 10,800 words | 65,464 | 53.0% | 9.6% |
| 1. Now, on #352 | grid rule, 13,900 chosen words, sorted packing | 63,853 + 252 | 20.5% | 2.9% |
| 2. After #6, then #300 (256 KB more) | 33,400 chosen words | 149,737 + 252 | 9.6% | 1.2% |
| 3. App linked | full list in the app | 0 | 0% | 0% |

- Step 1 leaves #352's 6.7 KB free (its own estimate from object sizes) for other work. About 1.3 KB is left inside #352's size for the new reader, whose code size is not known. The grid rule alone, on #352's packing, is the small first piece: 42.5% and 7.0%. Step 2 takes about a third of the new room. 44,700 words (199,847 bytes) reaches 6.9% and 0.9%.
- Step 3 needs nothing from steps 1 and 2 and can be done now. Its 0% holds for messages whose frames the app received.
- Stick: not recommended while a stick left in stops the radio starting. It is the only way found to have every word on the radio alone.
- Not known, for the step 1 job: the time to read the array through for each received word, and the licence of the word counts (the page puts its code under MIT and doesn't name one for the data). We would commit only a list of index numbers.

Tests: `python3 -I -m pytest tools/js8`, 9 passed on fedcc65e0. `tools/merge-check.sh` doesn't run this folder yet. Next: the owner's choice of steps; then a brief for step 1 (after #352 merges) and one for the app.

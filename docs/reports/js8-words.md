# js8-words: how often the capped word list shows "?"

Corpus `firmware/test/data/js8_corpus.txt`: 332 typical lines, 2666 words (callsigns 88, grids 58, numbers 154, mixed 12, abbreviations 106, names 156, ordinary words 1635, words not in the list 457: short common words such as THE, IS, IN, TO are not in JSC's list and go by letters, plus typos). Tool `tools/js8/js8_words.py` (run `tools/capped.sh python3 -I tools/js8/js8_words.py DIR`) builds `firmware/test/test_js8_words.c` against tables of each cap (the radio's real `js8_msg.c`, not a port) and checks every capped decode against the pieces JS8Call's list sent. Every line is sent as data text (see finding). Commits 5f5ac3e (corpus, probe, script), then the pinned test.

**Receive** (JS8Call sends with the full list, the radio shows "?"; per kind, words of that kind shown as "?"):

| cap | flash | lines with ? | words ? | callsign | grid | number | name | ordinary word |
|---|---|---|---|---|---|---|---|---|
| 3,000 | 23 KB | 86.7% | 24.8% | 69.3% | 98.3% | 0% | 42.9% | 28.9% |
| 10,800 (today) | 89 KB | 53.0% | 9.6% | 15.9% | 96.6% | 0% | 19.2% | 9.4% |
| 20,000 | 154 KB | 45.2% | 7.8% | 15.9% | 12.1% | 0% | 19.2% | 9.4% |
| 40,000 | 315 KB | 22.9% | 3.3% | 15.9% | 0% | 0% | 7.7% | 3.7% |

Abbreviations 0.9% and words not in the list 0.2-0.7% at every cap; mixed 0%. At 10,800 the 256 "?" are 60% ordinary words, 22% grids, 12% names, 5% callsigns. Flash is blob + index + sorted (16-bit indexes), all in bank 2.

**Send** (the radio at its cap vs JS8Call's full list, per line; the radio's own messages never decode with a "?"):

| cap | frames / bits, 332 lines | lines needing more frames | extra frames median, worst | extra bits median, mean, worst |
|---|---|---|---|---|
| full | 898 / 49,868 | | | |
| 3,000 | 993 / 58,548 | 29.8% | 0, 2 | 24, 26.1, 95 |
| 10,800 | 953 / 53,461 | 16.9% | 0, 1 | 2, 10.8, 78 |
| 20,000 | 944 / 52,905 | 14.2% | 0, 1 | 0, 9.1, 78 |
| 40,000 | 909 / 50,923 | 3.3% | 0, 1 | 0, 3.2, 59 |

Today the radio sends 6.1% more frames and 7.2% more bits than JS8Call. Test `build/test_js8_words` (in `make test`) pins cap 10,800, the corpus size, both send totals and the receive figure (176 lines, 256 "?"); it passes. A second test, `test_js8`, was not run.

Findings: (1) `js8_build` sends the first word of free text as a compound callsign (directed frame, command 31) in 318 of 332 lines ("Good morning ..." goes to "GOOD"), because `to_ok` accepts any `js8_an50_pack`. JS8Call needs a valid call or group. It costs a frame or two and hides the first word from JSC; not changed (outside the brief). (2) Grids are single words at large indexes, so 10,800 shows nearly every grid as "?". (3) The corpus has few distinct suffixes (ABC, XYZ), so the callsign figures are rough; they depend on which letter groups are words. Free flash in bank 2 was not checked here.

Next: pick 20,000 if bank 2 has 65 KB more than today. It fixes grids (97% to 12% "?"), which are what a ham needs to read, for 65 KB; ordinary words barely move (9.6% to 7.8% of words). 40,000 halves the lines with "?" but costs 226 KB more than today. If room is short, keep 10,800 and add a small table of grid words instead. Fix the first-word finding before reading the send figures as final. Check bank 2's free space (`docs/reports/flash-room.md`).

# t9-text-2: report

Brief `docs/briefs/t9-text-2.md`. Code and tests in 5694d35 on `t9-text-2`; checks ran on 5694d35.

## Space (item 1)
- New key `T9_KSPACE` (15): a space in every mode. In predictive it works like 0, and in
  multi-tap like 0's first tap. In digits mode, where 0 is a digit, NEXT is a space too, so
  NEXT gives a space without a key of its own. What's pending goes in first and is learned as
  before. The glue picks a key on each keypad for `T9_KSPACE` (a later job).
- Tests: 0 and `T9_KSPACE` in predictive, `T9_KSPACE` in multi-tap (ZZQ learned), `T9_KSPACE` and
  NEXT in digits, FT8's limit of 13 holding for spaces.

## English (item 2)
- Source: wordfreq 3.1.1 (Robyn Speer), `wordfreq/data/large_en.msgpack.gz` from the PyPI wheel
  (sha256 4b1c6ecf...b97473, the same as PyPI's digest). The data is CC BY-SA 4.0, which can go
  into a GPLv3 program (Creative Commons lists it as one-way compatible with GPLv3). The
  attribution is in `tools/t9/english.txt` and in `t9_english.c`'s header.
- `tools/t9/fetch_english.py` reads the file with `python3 -I` (its own small msgpack reader,
  standard library only) and writes `english.txt`: the first 10,000 words that pass, most
  common first. A word passes if it is lower case a-z only, 1 to 15 letters, and not on a
  37-word block list (slurs and the commonest swearing). Of the one-letter words, only a and i
  are kept. Words with an apostrophe are dropped: "don't" has no clean T9 form, and multi-tap
  can still type them.
- `tools/t9/gen_table.py` builds `firmware/t9/t9_english.c` from `english.txt` and the radio
  list in `t9_words.c`. `make t9-table` rebuilds it, and `make test` checks that a rebuild
  matches the committed file. 42 words are in both lists, so they stay radio words, which
  leaves 9,958 English words in the table.
- `t9_words.c` keeps the radio words only (273). From its old English part, 12 radio words that
  aren't in wordfreq's top 10,000 (COAX, KEYER, TUNER and others) and the single letters and
  digits move to the radio list. Every other old English word is in the new list.
- Words come out in upper case, like the rest of t9 and the CW, FT8 and ITA2 sets.

## Ranking (item 3)
- Learned words come first in every mode.
- CW, FT8 and RTTY (RTTY was my call: it's chat between hams too): the radio list in its order,
  then English in frequency order.
- JS8, APRS and free text merge the two lists. Radio word k (0 first) goes before English rank
  50 + 10k, or at its own English rank if that is earlier. So CQ, DE, TNX and 73 sit among the
  100 commonest English words, the last radio words near rank 2,800, and THE and AND keep their
  English places. NEXT still cycles every match (tested on 4663: GOOD, then HOME and the rest,
  then back to GOOD).
- Tested first words: free text 4663 GOOD, 46 IN, 27 AS, 843 THE, 9675 WORK; CW 46 GM, 27 CQ,
  869 TNX, 4663 GOOD; FT8 27 CQ; RTTY 46 GM; JS8 4663 GOOD; APRS 8447 THIS.

## Size (item 4), `make t9-size` on the M7 at -Os
- Flash 53,853 B: code 3,277, radio words and phrases 1,375, English table 49,201. The English
  letters take 5 bits each, with 0 ending a word, in frequency order. RAM is still 696 B per
  entry. Before this job, flash was 6,057 B.
- Each key press and each NEXT scans the whole list (about 10,200 words). I haven't timed it on
  the M7. My guess is a few milliseconds.

## Tests changed, and why
- The old tests expected radio words first in free text, which the brief changes. The rank
  table and the NEXT, refuse and phrase cases now run in CW, and the free-text phrase case
  presses NEXT until it reaches TNX. The stem case 84 to TH is now 753 to SKE, because UH is a
  word now. The radio-word count check went from over 400 to over 200, and English now has its
  own check (5,000 to 10,000 words).

## Checks on 5694d35
- `make -C firmware check test`: exit 0, no FAIL lines, `t9: all passed`, and the rebuilt table
  matches. 5 suites were skipped because they need the fork, which isn't checked out here.
- `make -C firmware t9-size`: the sizes above. No dependencies were added (Python standard
  library only).

## Docs now out of date
- In `docs/reports/t9-text.md`: the ranking line (29-30), the sizes and word count (44-45) and
  "Adding words" (46-47).

## Next
- The glue maps `T9_KSPACE` to a key on the panel and on the mic. Then time the scan on the radio.

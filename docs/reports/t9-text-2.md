# t9-text-2: report

Brief `docs/briefs/t9-text-2.md`. Code and tests in 5694d35 on `t9-text-2`; checks ran on 5694d35.

- Space: `T9_KSPACE` (15) is a space in every mode. In predictive it works like 0, in multi-tap
  like 0's first tap. In digits mode, where 0 is a digit, NEXT is a space too. What's pending
  goes in first and is learned as before. The glue picks a key on each keypad (a later job).
  Tested in each mode, and with FT8's limit of 13.
- Source: wordfreq 3.1.1 (Robyn Speer), `large_en.msgpack.gz` from the PyPI wheel (sha256
  4b1c6ecf...b97473, matching PyPI's digest). The data is CC BY-SA 4.0, one-way compatible with
  GPLv3 (Creative Commons). The attribution is in `tools/t9/english.txt` and `t9_english.c`.
- `tools/t9/fetch_english.py` (`python3 -I`, standard library only) writes `english.txt`: the
  first 10,000 words that pass, most common first. A word passes if it is a-z only, 1 to 15
  letters, and not on a 37-word block list (slurs, the commonest swearing). Of one-letter words
  only a and i are kept. Apostrophe words are dropped ("don't" has no clean T9 form; multi-tap
  can type them).
- `tools/t9/gen_table.py` builds `firmware/t9/t9_english.c` from `english.txt` and the radio
  list (`make t9-table`). `make test` checks that a rebuild matches the committed file. 42 words
  are in both lists and stay radio words, which leaves 9,958 English words.
- `t9_words.c` keeps only the radio words (273). From its old English part, 12 radio words that
  aren't in wordfreq's top 10,000 (COAX, KEYER, TUNER and others) and the single letters and
  digits join the radio list. Every other old English word is in the new list. Words come out
  in upper case, as before.
- Ranking: learned words first. CW, FT8 and RTTY (RTTY my call): the radio list in its order,
  then English by frequency. JS8, APRS and free text merge them. Radio word k (0 first) goes
  before English rank 50 + 10k, or at its own English rank if that's earlier. So CQ, DE, TNX
  and 73 sit among the 100 commonest words, the last radio word near rank 2,800, and THE keeps
  its place. NEXT still cycles every match (tested on 4663).
- Tested first words: free text 4663 GOOD, 46 IN, 27 AS, 843 THE; CW 46 GM, 27 CQ, 869 TNX,
  4663 GOOD; FT8 27 CQ; RTTY 46 GM; JS8 4663 GOOD; APRS 8447 THIS.
- Size (`make t9-size`, M7 -Os): flash 53,853 B (code 3,277, radio words and phrases 1,375,
  English 49,201: 5 bits a letter, 0 ends a word). It was 6,057 B. RAM is still 696 B per entry.
  Each key press scans about 10,200 words. That isn't timed on the M7 (my guess: a few ms).
- Tests changed: the old ones expected radio words first in free text, which the brief changes.
  The rank table and the NEXT, refuse and phrase cases now run in CW, and the free-text phrase
  case presses NEXT until it reaches TNX. The stem case 84 TH is now 753 SKE (UH is now a word).
  The radio count check went from over 400 to over 200, and English has its own check (5,000
  to 10,000).
- Checks on 5694d35: `make -C firmware check test` exit 0, no FAIL, `t9: all passed`, and the
  rebuild matches. 5 suites were skipped because they need the fork, not checked out here.
  `t9-size` gave the sizes above. No dependencies were added.
- Out of date: `docs/reports/t9-text.md` lines 29-30 (ranking), 44-45 (sizes) and 46-47 (adding words).
- Next: the glue maps `T9_KSPACE` on the panel and the mic. Then time the scan on the radio.

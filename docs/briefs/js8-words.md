# js8-words: how often the radio's capped JS8 word list shows "?"

Agent: pmr171-dev, Sonnet. Call budget 25. Host only: no radio, no build of the firmware image. Written 8 Dec 2026 02:58 UTC by the coordinator.

The radio keeps JSC's first 10,800 words (`tools/js8/gen_tables.py --words`, `firmware/js8/js8_tables.h`); JS8Call has 262,144. On the radio a received word past the cap shows "?" (`js8_jsc_decode`, `firmware/js8/js8_msg.c`); the app has the full list. The radio's sender only uses words inside its cap, so other stations always decode it, at some cost in length. The owner wants to know how much this matters.

Measure, with the host build of `firmware/js8` (both lists, as `test_js8` builds them) or a Python port checked against it on a few messages:
1. A corpus of at least 300 typical JS8 free-text lines (QSO chat, signal reports, names and QTHs, weather, rig and antenna talk, net check-ins), written by you, with callsigns (several prefixes and suffixes, portable and slash forms), grid squares, numbers, and some typos and abbreviations. Keep it in `firmware/test/data/js8_corpus.txt`.
2. For each line, as JS8Call would send it with the full list: decoded with the radio's cap, the share of lines with any "?", of words shown as "?", and which kinds (callsigns, grids, numbers, names, ordinary words).
3. For each line sent from the radio (cap 10,800) vs JS8Call (full list): bits and frames, the median and worst extra.
4. The same two tables for caps of 3,000, 20,000 and 40,000 words, with each cap's flash cost (blob + index + sorted, as gen_tables.py makes them).
Commit the corpus, any script (under `tools/js8/`) and a host test that pins today's cap figure. Report `docs/reports/js8-words.md`, at most 25 lines with the tables; Next: what cap you'd pick and why. Hand back at most 4 lines. Worktree `/home/user/Work/pmr171-wt/js8-words`, branch `js8-words`; commit and push after each step; every run through `tools/capped.sh`; leave `STATUS.md` alone.

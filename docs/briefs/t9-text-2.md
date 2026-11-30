# t9-text-2: a space in every mode, and everyday English beside the radio words

Agent: pmr171-dev, Opus high. Call budget 32, hard: about 4 for reading, 8 for the word list, 12 for the code and tests, the last 8 for the sizes, the checks and the report. Written 30 Nov 2026 04:35 UTC by the coordinator. Host only, master only.

## Why

The owner, 30 Nov 2026 about 04:25 UTC: "T9 will need to be able to do a space. And it should have English words not just radio jargon in the predictive text". `t9-text` (`docs/reports/t9-text.md`) has 624 radio words and phrases, 0 as space, and digits mode, where 0 is a digit.

## Read only

`docs/reports/t9-text.md`, `firmware/t9/` and `test/test_t9.c` (search, don't read the word table whole), `firmware/Makefile`'s t9 rules, `firmware/keys/keys.h` for the two keypads.

## What to do

1. Space: every mode has one, on both keypads (panel and hand mic), digits mode included (name the key), with a test per mode. A key run ending in space commits the word and learns it as now.
2. English: about 5,000 to 10,000 of the most common English words, in frequency order, from a source whose licence lets a GPLv3 program carry it (for example `wordfreq`'s data, CC BY-SA 4.0, with its attribution, or a public-domain list). Name the source, version and licence in the report and a header comment. Download into its own new empty folder under your job folder, read it with `python3 -I`, never run anything from it. If no source fits, stop and say so. Lower case, letters only (words with an apostrophe: your call, said in the report); a generator script in `tools/t9/` builds the packed table, so it can be rebuilt.
3. Ranking: learned words first. Then by mode: CW and FT8 put the radio words first, then English; JS8, APRS and free text merge both by frequency, with radio words placed where their use in those modes makes sense (say how). The next-word key still cycles every match.
4. Size: the list packed (key-sequence order or the like) in at most about 64 KB of flash on the M7 at -Os (`make t9-size`); RAM per entry stays near 696 B.
5. Tests: common key runs give the expected first word in each mode (4663 gives "good" in free text, 4-6 "GM" in CW), the space cases, the mode filters still hold, a rebuilt table matches the committed one.
6. Report: replace `docs/reports/t9-text.md`'s ranking and size lines, or add `docs/reports/t9-text-2.md` (at most 40 lines) with the source and licence, the sizes, the ranking rule, and the commit the checks ran on.

## Leave alone

No device calls, no fork changes, no key glue (a later job).

## Checks

On your final commit: `make -C firmware check test`, `make -C firmware t9-size`.

## Done when

Pushed on branch `t9-text-2` (worktree `~/Work/pmr171-wt/t9-text-2`) with the checks passing. Hand back at most 10 lines.

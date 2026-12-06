# flash-room-2: room in sectors 8-9 and bank 1 for the rest of the Settings app

Base: master 288d95c4, fork f192a583 (fork unchanged: the JS8 tables come from `tools/js8/gen_tables.py` here). This base had 9,836 B free in sectors 8-9, not the brief's 6,896 (Receive's rows not in it yet, guess), and 67,644 B in bank 1, already 120 B under the brief's 67,764 floor.

**Biggest objects** (full image, before, bytes). Sectors 8-9: `js8_jsc_blob` 66,802, `js8_jsc_off` 43,200, `pmr171_fwprog_blob` 22,248, `js8_jsc_sorted` 21,600, font 28b 12,847, font 53b 12,631, `st_table` 9,720, `ConfigEntryInfo` 8,376, `panels` 5,980, font 17b 4,846. Bank 1 data: newamp1 `codes1` and `codes0` 40,960 each, `FilterPathInfo` 4,224, `__pow_log_data` 4,168, `von_Hann_1024` 4,096, `twiddleCoef_512` 4,096, `gt_alpha5_root` 3,840, `hanning` 2,560, `__log_data` 2,192, `__exp_data` 2,160.

**Changed** (master only; behaviour the same):
- c046c87a: the JS8 word list's index is a 16-bit offset every 8 words plus a list of 64 KB segment starts (1 entry on the radio, 29 on the host's full list), not a 32-bit offset per word; `word_of()` skips at most 7 words. Sectors 8-9: 43,200 B out, 2,700 in, 40,500 saved; bank 1 code +45. Shown the same by a check comparing `word_of(i)` with a walk of the blob for every word of both lists (262,144 and the radio's 10,800): ok; `test_js8` 372 checks and `test_js8run` 88, 0 failed.
- 7b5d1dcd: `js8_gen` (957) and `js8_huff` (528) to sectors 8-9 (`JS8_BANK2`): read only by JS8 encode and the text codec; layout check 5 finds no handler reaching them. Bank 1 +1,485. The LDPC tables stay in bank 1 (the decoder's inner loop).

**Free, before to after.** Full (measured): bank 1 67,644 to 69,084 (+1,440); sectors 8-9 9,836 to 48,851 (+39,015). Rx (after measured, before derived from the same deltas, not built): bank 1 about 124,344 to 125,784; sectors 8-9 about 31,689 to 70,704.

**For the coordinator** (saving, cost, recommendation):
1. UHSDR fonts in sectors 8-9 (`GL_ASCII16x24` 4,560, `8x12_bold` 2,688, `12x12` 2,304, `8x12` 1,152, `8x8` 768: 11.5 KB): reached by id through UHSDR's font list, so a cut needs proof that no PMR-171 screen uses an id. When room runs out again.
2. UHSDR menu groups (`confGroup`, `powGroup`, `baseGroup`, `pmr171SetGroup`, `cwGroup` and more, about 6 KB): once the Settings app replaces the UHSDR menu.
3. newamp1 codebooks as int16: 40 KB of bank 1, but 700D's audio changes slightly (listen test). Only if bank 1 gets tight.
4. Dropping `js8_jsc_sorted` (21.6 KB) for a linear search: `jsc_find` runs once per candidate length at each position, tens of 67 KB scans per message. Don't.
5. Compressed help texts (a small decoder, CPU per help screen) and sectors 12-13 (STATUS item 29): not needed for the Settings app now; 48.9 KB is free for the remaining about 15 KB.

**Checks** on 7b5d1dcd: `firmware-pmr171` rc 0, warnings 37, bool order 0 failing, layout ok; `firmware-pmr171-rx` rc 0, warnings 37, layout ok; panelsim (`tools/capped.sh`) 74/74 scenes pass, no failure line. Docs out of date: `docs/reports/flash-room.md` names `js8_jsc_off` (history, left).

Next: none for this job; the coordinator picks from the list.

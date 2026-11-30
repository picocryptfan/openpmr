# t9-text: report

Branch `t9-text`, from master `3828d01`. Host only, no fork, no device. Two jobs: the first was
stopped by an interrupt after 365ae13; the second finished items 2-5.

## Commits

- f52fe7e docs: the mic keypad's facts in `docs/hardware-reference.md` ("Keys"), this report.
- 365ae13 `firmware/keys`: the mic's level bands (`keys_mic_decode`) and its mic-to-panel code
  table (`keys_pmr171_mic`, `keys_mic_raw`), with `test_mic` in `test_keys`.
- 5e68fdb `firmware/t9/` (t9.h, t9.c, t9_words.c), `test/test_t9.c`, Makefile (`test_t9`,
  `check`, `t9-size`).
- The docs commit with this report: roadmap 84 and the coverage rows (CW, FT8, JS8, APRS).

## Mic keypad (from the stock image, `0x0806db50`, `0x0806dc98`)

- Two ladders: input 10 (PC0) column, input 7 (PF8) row; 20 keys as row x 4 + column, two
  side keys when input 10 is under 500; mic codes 1-22, 23 none (high).
- A RAM table set from flash maps mic codes to panel codes; the bit joins the panel scan's
  key maps, so the codes, press and long press are the panel's, no repeat (high).
- Names: phone pad 1-9, `*` 0 `#`, A-D, P1-P4, UP, DWN (likely); A-D BAND, MODE, AF, RF;
  P1-P4 BW, MENU, left, right; `*` code 14 (TUNE), `#` code 11 (NR); digits 19-28 (likely).
- Not traced: the read's caller, how a mic bit is cleared.

## t9 (items 2-4), tested in `test_t9`

- Predictive on keys 1-9 (1: punctuation and prosigns `<AR>`, `<SK>` and the rest), 0 accepts
  and adds a space; NEXT cycles the matches, ACCEPT, DEL drops keys back to a run with a match,
  MODE cycles predictive, multi-tap, digits; PHRASE. Learned words rank first, then the list
  in order (TNX first on 869, CQ on 27, GM on 46, THE on 843). With no word of that length the
  entry shows the start of the first longer one (84 gives TH); a key no word starts is refused.
- Multi-tap: same key inside `mt_timeout_ms` (1000 ms) steps the letter; `t9_mt_expired` is a
  pure function of the times, wrap-safe. A word ended by space, ACCEPT or MODE is learned.
- Learned: 32 words, most used first; full, the last goes. Refused: under 2 or over 15
  characters, list words, any character on key 0. `learned_dirty` tells the glue to store it.
- Phrases (9): CQ, QRZ, RST, NAME, QTH, TNX, 73, TEST, NR; fields {CALL}, {GRID}, {RST},
  {NAME} from `t9_fields_t` (`t9_expand`: -1 too long or a field missing); {UTC} and {NR} pass
  through on CW only for `cwt_expand` (its fields have no RST or name, so ours fills those).
  A phrase that breaks the target's alphabet or limit is refused.
- Alphabets: CW is cwtext's Morse table plus `<>`; RTTY is ITA2's tables (`cwtext/ita2.c`);
  FT8 the 42-character free-text set, 13 at most; JS8 FT8's set with no 13 limit (likely: the
  conservative choice, JS8's own set not traced); APRS printable without `|`, `~`, `{`, 67 at
  most. `t9_left` counts what's left, pending included. `t9_set_alpha` drops what can't be sent.
- Sizes (M7 -Os, `make t9-size`): flash 6057 B (code 2735, word list and phrases 3322), RAM
  696 B per entry (`t9_t`). The word list is 624 words, 3020 B, well under 16 KB.
- Adding words: in `t9_words.c`, where they should rank; no 0 in a word (0 is space), so band
  names like 40M are out. `test_t9` checks repeats and that each word can be typed.

## What the glue needs

- Key events from both keypads (the panel scan and `keys_mic_raw`) mapped to the t9 keys: 0-9,
  and a choice of keys for NEXT, ACCEPT, DEL, MODE and PHRASE (`*` and `#` suggested).
- `t9_tick` every 50 ms or so; an entry box showing the text, the pending part marked, the
  mode and `t9_left`; `t9_set_alpha` per target; `t9_commit` before sending.
- The learned table (32 x 17 B and its count) kept in the settings store when dirty, never in
  flash sectors 0, 14, 15 or the EEPROM; loaded back by copying it in after `t9_init`.
- `fields`: own call, grid and name from the settings, the RST from the QSO.

## Checks on 5e68fdb

`make -C firmware check test` passed (t9 all passed; si5351, flash store, fault and chan glue
skipped: no `uhsdr/` in this worktree, no fork by the brief); `make -C firmware hamlib` 33 of
33; pytest in `pmr171/` 32 passed. The docs commit after it changes no code.

## Next

The coordinator merges `t9-text`, then writes the glue with the CW keyer glue.

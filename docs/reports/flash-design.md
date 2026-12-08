# flash-design: report

Brief `docs/briefs/flash-design.md`; design `docs/flash-design.md`; branch `flash-design` from master 08649cec. Design only: no code, no build, no tests run, no radio, no dependencies.
- Pick: option A, one combined store (CHS2) in sectors 12-13, the image into 1-11 (+256 KB in bank 2), landed as R1 (migration, image still in 1-9) before any release grows past sector 9; B (14-15, +512 KB) only when 512 KB of bank 2 is full, after the five proofs in §4.
- Finding (code, high): a store move alone gives bank 1 nothing: bank 1 is sectors 1-7, all used, and check 5 bars code from bank 2. So the pick adds a rule: main-loop-only code in bank 2 (`.bank2_text`, check 5 with a pointer allowlist, 8-11 cacheable).
- Finding (code, high): the two stores can't share two sectors as they are (about 5,100 words against 4,095 at 1000 channels), so A and B both need the packed store first.
- Finding: B leaves a first install from stock with nowhere to save settings until the app backs up 14-15; the stock rebuilding sector 14 gives defaults, not the user's data (stock-firmware doc, read from code).
- Brief against code: the brief says `docs/working.md` says why the 64 KB floor exists; it doesn't. My reading is in §5: keep 64 KB.
- Defaults I chose: a new ext refused under 64 free words (32 today); a bank-2 floor of 32 KB (guess at the size).
- Next: the coordinator briefs job 1, `store-v2` (§6).

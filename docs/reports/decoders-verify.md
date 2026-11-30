# decoders-verify: NavTex and DSC checked against the ITU texts

Texts (fetched to `build/specs/`, not committed): ITU-R M.476-5, M.625-4, M.540-2, M.493-16. All four were had; no other decoder was read.

## Differences found (all fixed in ca2116b)

NavTex (`firmware/navtex`):
1. Bit order. M.625-4 Table 1 note 3: bit position 1 (the table's first element) goes first. Our table held each word reversed (first element in bit 0 while we send bit 6 first), so 32 of 35 words decoded as other letters. Now the first element is bit 6.
2. Tone polarity. M.476-5 Table 1 note 1: B is the higher emitted frequency. We had B (binary 1) on the lower tone. Now B is centre + 85 Hz in USB; "invert" still swaps for LSB.
3. Phasing. M.476-5 2.2 and 3.2.1.2 (M.625-4 4.6): phasing signal 2 (RQ) goes in the DX slots, phasing signal 1 (alpha) in the RX slots. We had them swapped, which pushed slot parity the wrong way.
4. Figures case. M.476-5 Table 1: D is "who are you", F, G and H are unassigned. We printed $ ! & #. They now print nothing, as the bell (J) did.
- Same as the text: the 35 four-B words, ZCZC then B1 B2 B3B4 (M.540-2 Annex 2), NNNN.

DSC (`firmware/dsc`):
5. VHF polarity. M.493-16 1.1.1 and 1.4: Y is binary 1 and the lower tone (1 300 Hz), B is 0 and the higher (2 100 Hz). `packet/afsk.c` gives level 1 on the higher tone, so every VHF value came out as 127 minus itself and no real call would phase. The level is now inverted.
6. Format specifier twice. M.493-16 4.2: distress and all-ships calls need the format specifier seen twice. We took one copy. Now at least two of its four copies (DX and RX of both) must agree, or the call is dropped and counted as lost.
7. Phasing rule. M.493-16 3.3: two DX and one RX, two RX and one DX, or three RX. We locked only when the newest word was an RX symbol, so a sequence whose last good phasing word was a DX was missed. Now any phasing word with three matches, at least one of them RX, locks.
8. Unknown position and time. M.493-16 8.1.2 and 8.1.3: ten 9s means no position, 8888 no time. We showed "9999N 99999W". Now "position unknown" and "time unknown".
- Same as the text: HF values (Y = 1 = 1 615 Hz; only the comment had B and Y the wrong way round, now fixed), 7 bits LSB first then the count of B elements MSB first, DX 125 six times and RX 111 down to 104, ECC over one format specifier, the information and one EOS, quadrant digits NE 0, NW 1, SE 2, SW 3, format specifiers 102, 112, 114, 116, 120, 123.

## Tests added (ca2116b)

- NavTex: all 35 words against the M.476 tables written in B/Y by hand (fails on the old table: 32 words differ); the figures of 3, $ and #; the generator now sends B high and RQ in DX from the text.
- DSC: ten symbols against Table A1-1 by hand; the generator's VHF tones from 1.4 (failed before fix 5: 0 of 5 VHF calls); ECC over both format specifiers, and ECC without the EOS, refused; distress with its format specifier seen once refused, an individual call accepted; phasing from DX, RX, DX, DX only (HF and VHF); a distress in each quadrant decoded with its text (NE and SE on HF, NW and SW on VHF); position and time unknown text.
- Not run against the old code: the phasing test (fix 7) and the format-twice test (fix 6); both test paths the old code did not have.

## Only an off-air recording would confirm

- Which audio tone is B in practice on 518 kHz in USB (the text says higher; "invert" covers a wrong guess).
- VHF channel 70 audio through the radio's FM path (de-emphasis, level) with the inverted level.
- M.821 expansion messages after a distress alert (enhanced position): not decoded, ignored.

## Checks

On ca2116b: `make -C firmware check test` exit 0, 0 FAIL, 13 suites "all passed", 8 skipped (they need the fork at `../uhsdr`, absent in this worktree). `make decoders-table` exit 0: NavTex characters right 100 % at 0 dB, 88.1 % at -6 dB; DSC HF 100/100 at 0 dB, 59/100 at -6 dB; VHF 100/100 at +9 dB, 82/100 at +6 dB.

## Next

Coordinator merges; then decoders-glue.

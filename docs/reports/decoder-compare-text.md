# decoder-compare-text: CW, RTTY, PSK31, NAVTEX, Olivia, Hell and WeFax against fldigi (running record)

Brief `dec-cmp-text` (23 Dec 2026). fldigi 4.2.06 (Debian trixie), the unmodified program; its sound comes from files through a stand-in for libpulse-simple. Method, commands and SNR convention: `tools/decoder-compare/text/README.md`. Decoders as on `origin/master` 466a91fa9.

## Measured so far
PSK31, steady, 1500 characters: ours 50 % at -10 dB, 90 % at -6.2 dB (a 375-character run); fldigi as shipped 50 % at -12.6 dB, squelch off -15.1 dB.

## Traced so far (one change at a time to our source, the same audio, 2000 characters)
PSK31 share right at -14, -12, -10, -8, -6 dB: as it is .141 .268 .451 .694 .940; the AFC held still .506 .827 .968 .998 1.000; the AFC ten times slower .427 .767 .953 .996 .999; no squelch on characters .394 .523 .718 .879 .981; slower timing .128 .240 .421 .671 .940. The AFC's jitter is most of the gap.
NAVTEX, from reading both: fldigi adds the two copies' soft bits when neither word is valid, then turns over the least sure bit; ours keeps hard bits and takes one copy or the other.

## Next
`table.sh WORK MODE` for verify, psk31, rtty, cw, navtex, ol8-250 and the other pairs, hell, wefax, then `--noise` for each; the work folder is `~/Work/decoder-refs/text` (results in `out/*.jsonl`, runs go on where they stopped).

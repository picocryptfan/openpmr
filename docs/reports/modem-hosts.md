# modem-hosts: do the usual PC programs read the radio's own senders? (25 Dec 2026)

On a computer only: the radio wasn't used and no firmware was built. Branch `modem-hosts`, from `origin/batch-12a` (b7e8a5950). Tools: `tools/modem-hosts/` (`send.c` runs the firmware's own sender code into a 48 kHz sound file, `read.c` our decoders, `run.sh WORK MODE...` makes the table). The programs are Debian 13's fldigi 4.2.06 and QSSTV 9.5.8, unmodified, and codec2 1.2.0's own `freedv_rx`, built from `firmware/third_party/codec2`.

## In short
- **FreeDV 700D didn't work with other stations, on send or receive.** Our copy of codec2 put every carrier one place (55.6 Hz) too high. Found here; mended on 25 Dec 2026 on the branch `fdv-mend`, send and receive ([fdv-mend](fdv-mend.md)). The row below is from before the mend.
- **RTTY: the apostrophe went out as the bell.** Mended (a14439ae6), with a host test that failed 4 checks without it.
- RTTY, FreeDV 1600, all four SSTV modes and the Hellschreiber sender are read, in noise too. PSK31, PSK63 and PSK125 are too; their rows in noise and off frequency were run later ([fdv-mend](fdv-mend.md)).

## By mode
SNR in 2500 Hz against the mean power. "Open" is fldigi with its squelch off. Text: share of the letters right; noise printed before and after it isn't counted.

| Mode | Read by | Clean | 20 Hz off | 100 Hz off | In noise: ours / the PC program |
|---|---|---|---|---|---|
| RTTY 170 Hz, 45 baud, USB | fldigi | 100 % | open 100 %, as shipped 1 % (its squelch stays shut), ours 100 % | 15 %, ours 24 %; both 100 % once tuned | 0 dB 99 / 100 open, -4 dB 97 / 100, -6 dB 95 / 94, -8 dB 79 / 79 |
| RTTY on LSB (fldigi's Reverse on) | fldigi | 100 % | 1 %, open 100 %, ours 100 % | 0 %, open 10 %, ours 26 %; tuned 100 %, ours 100 % | 0 dB 99 / 100, -4 dB 99 / 100, -6 dB 96 / 96, -8 dB 83 / 82, -10 dB 61 / 53 open |
| RTTY, every shift (85 to 850), 45 and 50 baud | fldigi | 100 %, except 85 Hz at 50 baud: 45 % USB, 80 % LSB (ours 100 %) | not run | not run | not run |
| PSK31 | fldigi | whole text, ours too | 5 %, open 22 %, ours 100 % | 1 %, open 23 %, ours 15 %; all 100 % once tuned | -8 dB 100 / 100 open, -10 dB 98 / 100, -12 dB 88 / 93, -14 dB 69 / 72 |
| PSK63 | fldigi | whole text, ours too | 5 %, open 22 %, ours 100 % | 1 %, open 23 %, ours 2 %; all 100 % once tuned | -5 dB 100 / 100 open, -7 dB 98 / 99, -9 dB 88 / 93, -11 dB 67 / 68 |
| PSK125 | fldigi | whole text, ours too | 100 %, ours 100 % | 67 %, open 100 %, ours 20 %; all 100 % once tuned | -2 dB 100 / 100 open, -4 dB 97 / 99, -6 dB 86 / 90, -8 dB 64 / 59 |
| FreeDV 1600, bits wrong | freedv_rx | 0.8 %, ours 0.8 % | 1.9 %, ours 0.8 % | 0.9 %, ours 0.8 % | 6 dB 2.0 / 2.0 %, 4 dB 4.3 / 4.3, 2 dB 8.5 / 8.5, 0 dB 15 / 15 |
| **FreeDV 700D before the mend**, bits wrong | freedv_rx | **72 %, no frame right**; ours 1.5 % | **50 %**; ours 1.5 % | 49 %; ours 48 % | 2 dB 3.6 / 4.8 %, 0 dB 6.8 / 15, -2 dB 11 / 18, -4 dB 16 / 26 |
| SSTV Martin M1, PSNR | QSSTV | 32.0 dB, ours 31.1 | 27.4, ours 27.9 | no picture, ours none | 15 dB 25.6 / 26.6, 8 dB 20.1 / 21.0, 3 dB none / 12.0 |
| SSTV Scottie S1 | QSSTV | 31.5, ours 30.0 | 26.7, ours 27.1 | unusable, ours none | 15 dB 25.1 / 26.3, 8 dB 19.9 / 21.2, 3 dB none / 16.6 |
| SSTV Robot 36 | QSSTV | 22.7, ours 27.7 | 21.5, ours 22.6 | no picture, ours none | 15 dB 20.8 / 20.8, 8 dB 15.0 / 16.8, 3 dB none / none |
| SSTV PD120 | QSSTV | 25.4, ours 30.0 | 22.2, ours 23.2 | no picture, ours none | 15 dB 20.4 / 21.8, 8 dB 14.5 / 17.1, 3 dB none / 13.0 |
| Hellschreiber | fldigi, its window read by eye | whole text | whole text | whole text | 0 dB and -6 dB readable, -10 dB barely |

- The noise rows have three runs each for RTTY on USB, one for the rest. The levels don't reach the point where ours fails for FreeDV 1600 and Hellschreiber.
- RTTY both ways: a file sent for LSB and read as USB is not read by either, as it should be. 1, 1.5 and 2 stop bits at 170 Hz all read 100 %.
- PSK text held every printable ASCII character. fldigi and ours print a few letters of noise after the signal ends.
- FreeDV 1600 speech: the decoded sound is as like the original (0.94) from our sender as from codec2's own `freedv_tx`. Its error rates are the same within noise as `freedv_tx`'s.
- QSSTV's figures are with its DX sensitivity and slant correction. As it ships, it reads each clean picture with a slight lean (12.5 to 20.4 dB), and in 15 dB of noise it starts none. The lean's cause is not known; `test_sstv` holds our total time within 1 ms of the published one. A picture sent by QSSTV and read by QSSTV would settle it.
- 85 Hz at 50 baud is fldigi's own limit, not our signal: a textbook signal made without our code, into the same fldigi: USB, at 957 Hz: 34.0 %, our sender's 45.0 %; USB, at 958 Hz: 31.0 %, our sender's 43.0 %; LSB, at 957 Hz: 36.0 %, our sender's 83.0 %; LSB, at 958 Hz: 36.0 %, our sender's 80.0 %.

## FreeDV 700D: the cause and the mend
Applied since, both lines (5696525f9). Where the line came from is now known: codec2's own fault of March 2019, which it mended in April, after UHSDR took its copy ([fdv-mend](fdv-mend.md)).
- `uhsdr/mchf-eclipse/drivers/freedv/ofdm.c:304` and `:305` set the lowest carrier for send and receive. codec2 1.2.0 takes one more off (`firmware/third_party/codec2/src/ofdm.c:370`, `:371`). The line came with the fork's import, 15 Dec 2026.
- 60 s of test frames, bits wrong, scratch copy with both lines mended: ours to `freedv_rx` 0 of 87,282 (before: 62,664); `freedv_tx` to ours 0 of 92,504 (before: 29,358 of 61,504); ours to ours 0.
- The send's line alone would mend what others hear, but a mended radio is not read by one that isn't: 28,261 of 61,504 wrong. So both lines go together, and radios on older images won't hear newer ones in 700D.
- The mend: `- tval)` becomes `- tval) - 1.0f` on both lines. Its host test is `test_fdvair`.

## Written down, not changed
- FreeDV's send doesn't ask `Pmr171TxCarrier_InvertSb()`; SSB, RTTY and PSK do (`tx_processor.c:1183`, `:1210`, `:1399`). So FreeDV went out on the other sideband, 1600 too. Mended since (167011d20), with a host test.
- RTTY characters its table lacks (`% * + = < > @`) go out as a blank code.
- `docs/reports/tx-modes.md` (gaps 7 to 9) predates this.

## Not checked
What the radio does after the modulator (the TX audio filter, the I and Q, the PA). Any real radio. freedv-gui, MMTTY, MMSSTV. The text FreeDV sends beside the speech. Hellschreiber on the radio: its sender isn't wired to a mode yet.

## Tests, on a14439ae6
`test_rttytx` 100 checks, `test_pttover` 1,939, `test_fdv`: all passed. The full host suite and the firmware build were not run.

## Next
1. Done: PSK in noise, 20 Hz and 100 Hz off, `tools/modem-hosts/run.sh WORK psk` run alone. Three PSK runs started side by side ended because fldigi stopped answering; the cause is not traced. One alone read all three speeds.
2. Done: the 700D mend, both lines, with its host test ([fdv-mend](fdv-mend.md)).

# decoders-host: NavTex, DSC and Hellschreiber receive, host-tested

Brief `docs/briefs/decoders-host.md`, branch `decoders-host`, 30 Nov 2026. Portable C11, float32, no allocation, text or pixels out through callbacks. Written from our reading of the public specs (ITU-R M.476/M.625, M.493/M.541, the Feld Hell timing); nothing from fldigi or any other decoder. Tables and words written from memory are marked so in the source: check them against the specs and an off-air recording before the glue ships.

## Modules

- `firmware/fsk` (`6697b2a`): a two-tone energy FSK demodulator for 100 baud, 170 Hz shift: each tone mixed to 0 Hz, 4th order low pass at 0.7 x baud, the bit the sign of (B - Y)/(B + Y) summed over the bit, a crossing-led clock. `packet/afsk.c`'s discriminator was tried first for NavTex and gave 0 % right at -6 dB (an FM threshold in its 200 Hz band); this one gives 86 %.
- `firmware/navtex` (`6697b2a`): SITOR-B at 100 baud. Default centre 1000 Hz: 518 kHz in USB with the dial at 517.000 kHz; B (1) is the lower tone, `invert` for LSB. Locks to the 7-bit phase with the most valid 4B3Y words (a new phase only when the old one is gone: text gives a wrong one up to 0.75), learns the DX slots from the phasing words and matching copies, takes DX else RX else '*'. ZCZC B1B2B3B4 parsed (station, subject, number); NNNN ends a message, 10 s with no characters ends it incomplete. Test `test_navtex`: the table's 35 words, clean message, one copy of each character lost, no NNNN timed out, a minute of noise with no message, noise to the point of failure.
- `firmware/dsc` (`48e6795`): MF/HF 100 baud (B 1615, Y 1785 Hz, `fsk`, 12 kHz) and VHF channel 70 at 1200 baud (B 2100, Y 1300 Hz on FM audio, `packet/afsk.c` called and its level read raw, 48 kHz). 10-bit words checked; phasing (125 in DX, 111-104 in RX, three found) fixes the slot count; DX else RX; distress, all ships, individual, group and area parsed with MMSI, position, time, telecommands, frequency field and end-of-sequence; the ECC (XOR of the format specifier once and all to the EOS) refused and counted when wrong; `dsc_call_text` gives one line. Test `test_dsc`: every word and every one-bit error, each call type on HF and VHF, one copy lost, a bad ECC refused, a minute of noise with no call, noise.
- `firmware/hell` (`94cce6a`): Feld Hell at 245 pixels/s (122.5 baud), 14 pixels a column bottom first, magnitude scaled by a tracked peak to 0..255 into the caller's ring of columns and a callback; `slant_ppm` straightens a sender's clock error. Send: our own 5 x 7 font (`hell/font.inc`, ASCII 32-90), a column stream and its audio with 1 ms edges; no key-up. Test `test_hell`: font, column stream, a text sent and received back, noise, the sender 1 % fast and 1 % slow straightened by `slant_ppm` (and 8/45 upright without it).
- Makefile (`e6c2879`): suites in `test` and `check`, `decoders-table`, `decoders-size`.

## Tables (`make decoders-table`; SNR in 3 kHz, signal power 0.5)

| SNR dB | NavTex chars right (40 msgs of 74) | whole | DSC MF/HF calls right (100) | Hell chars right (45, test) |
|---|---|---|---|---|
| +6 | 100 % | 40/40 | 100 | 45 |
| 0 | 100 % | 40/40 | 100 | 45 |
| -3 | 100 % | 40/40 | 100 | |
| -6 | 87.0 % | 23/40 | 63 | 36 |
| -9 | 7.4 % | 0/40 | 0 | 3 |
| -12 | 0 % | 0/40 | 0 | 0 |

DSC VHF (1200 baud, SNR of the FM audio in 3 kHz): +18, +12, +9 dB 100/100; +6 dB 87; +3 dB 0. On FM the audio SNR is high above the FM threshold, so VHF reaches its cliff only on a signal already lost to the FM receiver.

## Sizes (`make decoders-size`, M7 -Os; code and const, RAM of one of each)

| module | code | RAM |
|---|---|---|
| fsk | 918 | in its user |
| navtex | 1553 | 248 (`navtex_rx`) |
| dsc | 2074 | 320 (`dsc_rx`) |
| hell | 1921 (font 295) | 144 rx, 60 tx |
| packet/afsk (VHF DSC, shared with packet) | 1930 | in `dsc_rx` |

8.4 KB of code in all, 772 bytes of RAM; no stack arrays past a few words.

## What the fork glue needs

1. Audio taps: the SSB path's 12 kHz audio to `navtex_feed`, `dsc_feed` (HF) and `hell_rx_feed`; the FM path's 48 kHz tap (the packet glue's) to a VHF `dsc_rx`. Float in; `navtex_feed_s16` for 16-bit.
2. A main-loop poll or the audio task's block hook: each feed is a short loop per sample, cheap at 12 kHz.
3. Outputs: the callbacks to a scrolling text pane (NavTex, DSC lines) and a Hell column strip on the screen, and to the link as the proposed DECODE message (`docs/protocol.md` 0x90).
4. Settings: NavTex centre and invert, DSC HF centre, Hell centre and slant, each a menu item.
5. Hell send: `hell_tx_render` into the TX audio path, behind the usual key-up rules.

## Checks on the final commit

On `e6c2879` (code; later commits are docs): `make -C firmware check test` exit 0, cores compile clean, `test_navtex`, `test_dsc`, `test_hell` all passed with every other suite; 8 fork-glue suites skipped (no `uhsdr/` in this worktree, as the brief's host-only job). `make hamlib` 33 of 33 passed (its 6 known answer differences). `decoders-table` and `decoders-size` exit 0.

## Next

The fork glue after `ft8-rx` merges; check the NavTex code table and phasing order, the DSC phasing and ECC rule, and the quadrant digits against the specs and off-air recordings; WeFax as its own job.

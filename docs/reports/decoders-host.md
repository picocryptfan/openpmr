# decoders-host: NavTex, DSC and Hellschreiber receive, host-tested

Brief `docs/briefs/decoders-host.md`. Branch `decoders-host`. Running record; final form at the end.

## Done

- `firmware/fsk`: a two-tone energy FSK demodulator (B and Y mixed to 0 Hz, 4th order low pass at 0.7 x baud, sign of (B - Y)/(B + Y) summed over each bit, a crossing-led bit clock). `packet/afsk.c`'s discriminator was tried first for NavTex: it failed at -6 dB (0 % right) where this one gives 86 %.
- `firmware/navtex`: SITOR-B at 100 baud, centre 1000 Hz (518 kHz in USB at 517.000 kHz dial), B the lower tone, `invert` for LSB.
- `firmware/dsc`: MF/HF 100 baud (1615/1785 Hz, `fsk`) and VHF 1200 baud (2100/1300 Hz on FM audio, `packet/afsk.c` read raw); phasing finds the slot count, DX copy else RX, ECC refused and counted; distress, all ships, individual, group, area parsed; `dsc_call_text` gives one line.
- `firmware/hell`: Feld Hell receive (245 pixels/s, 14 a column, peak-scaled 0..255 into the caller's ring and a callback, `slant_ppm`) and send (our own 5 x 7 font, a column stream and its audio).

## Next

`decoders-table` and `decoders-size` targets, then coverage, protocol, report.

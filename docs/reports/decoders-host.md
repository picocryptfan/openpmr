# decoders-host: NavTex, DSC and Hellschreiber receive, host-tested

Brief `docs/briefs/decoders-host.md`. Branch `decoders-host`. Running record; final form at the end.

## Done

- `firmware/fsk`: a two-tone energy FSK demodulator (B and Y mixed to 0 Hz, 4th order low pass at 0.7 x baud, sign of (B - Y)/(B + Y) summed over each bit, a crossing-led bit clock). `packet/afsk.c`'s discriminator was tried first for NavTex: it failed at -6 dB (0 % right) where this one gives 86 %.
- `firmware/navtex`: SITOR-B at 100 baud, centre 1000 Hz (518 kHz in USB at 517.000 kHz dial), B the lower tone, `invert` for LSB.

## Next

DSC (`firmware/dsc`), then Hell, then the tables, sizes and docs.

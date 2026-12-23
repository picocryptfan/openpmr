# APRS, SSTV, DSC and FreeDV: the radio's decoders against PC programs

One command makes one table:

    tools/decoder-compare/pkt/run.sh <work folder> aprs|sstv|dsc|freedv [quick]

It builds the radio's own receive code for this computer (`firmware/decrx`, driven as `pmr171_dec_glue.c` drives it), then runs the table in the container of PC programs, `localhost/decoder-refs`, with no network. Sound and pictures stay in the work folder. The noise is seeded, so a table made again on the same code gives the same counts. Two cells run at a time.

| Table | Ours against | Needs |
|---|---|---|
| `aprs` | Dire Wolf's `atest` (as it ships; `-P A+`; `-P AD+ -F 1`), multimon-ng | nothing more |
| `sstv` | QSSTV (as it ships; DX sensitivity with slant correction) | nothing more |
| `dsc` | gmdss-dsc (HF), vhf-dsc-decoder and intercept-rx (VHF) | their sources in `<work folder>/dsc-src/`, from GitHub: billlion/gmdss-dsc, tomastnc/vhf-dsc-decoder, ciphernaut/intercept-rx |
| `freedv` | codec2 1.2 | `DECODER_REFS=localhost/decoder-refs-pkt`: decoder-refs with `libcodec2-dev gcc libc6-dev python3-pil` added |

`aprs.py quick FM` runs only the conditions with "FM" in their name.

- SNR is in 2500 Hz against the signal's power while it is on. The FM rows give the carrier over the noise in 10 kHz, and go through the radio's own discriminator, de-emphasis and high pass (`chan.py`, `fm`).
- `half` is the level where half the frames or calls are right, on a straight line between two levels.
- QSSTV runs headless and reads the sound through ALSA's file device, faster than real time.
- Not modelled: the radio's main loop falling behind its 170 ms audio ring, and the radio's own input levels.

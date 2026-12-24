# The text and picture modes against fldigi

Our decoders (`firmware/decrx`, `navtex`, `olivia`, `hell`, `wefax`, built on the computer by `build.sh`) and the real fldigi from Debian's package, on the same audio. Results: `docs/reports/decoder-compare-text.md`.

One table: `tools/decoder-compare/text/table.sh WORK MODE [--quick]`, with WORK a folder outside the repository. It needs podman and the image `localhost/decoder-refs` (Debian trixie with fldigi, xvfb, python3-numpy, python3-scipy), and runs with no network, sound or screen. Lines go to `WORK/out/MODE.log`, every measured point to `WORK/out/MODE.jsonl`; run again, it goes on where it stopped. It waits, and holds its container still, while `tools/merge-check.sh` runs.

- MODE: `cw rtty psk31 navtex sitorb ol8-250 ol16-500 ol32-1000 ol4-250 ol64-2000 co8-250 co16-1000` (`run.py`), `hell wefax` (`hellfax.py`), `verify`.
- `--quick`: the steady condition, short text, 2 dB steps; to see that it works, not for figures. `--cond "fading,neighbour"`: only those. `--sets "shipped,sql off"`: only those fldigi settings. `--half`: half the text and 2 dB steps, good to about 0.5 dB, its points in `MODE-half.jsonl`. `--noise`: 30 minutes of noise alone, what each prints. `--seed N`: other text, noise and fading.
- `feed.c` stands in for libpulse-simple (LD_PRELOAD): the unmodified fldigi reads files as fast as it can and sends into one. It also leaves out FLTK's drawing, except for Hell (`FEED_DRAW=1`); `table.sh WORK verify` checks the text is the same either way.
- `fld.py` starts fldigi under Xvfb and drives it over XML-RPC. "shipped" is fldigi as installed (squelch on at 30), "sql off" the squelch button up.
- `sig.py`: the text, CW with uneven timing, fading (Watterson), noise. SNR is in 2500 Hz, against the key-down power for CW and Hell and the mean power for the rest. Both sides get 200 to 3000 Hz, ours at 12 kHz, fldigi at its modem's rate (8000 or 11025 Hz).
- `ours score SENT RECEIVED`: 1 - (edit distance / characters sent), upper case, runs of white space as one: extra characters count as errors.

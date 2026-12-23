# decoder-compare-pkt: APRS, SSTV, FreeDV and DSC against the PC programs (23 Dec 2026)

Running record. Tools: `tools/decoder-compare/pkt/` (its README has the one command per table). Ours is `firmware/decrx` from master 466a91fa9.
Programs: Dire Wolf 1.7, multimon-ng 1.3.1, QSSTV 9.5.8, codec2 1.2.0 (Debian trixie); gmdss-dsc, vhf-dsc-decoder and intercept-rx from GitHub.

## APRS, 1200 baud
The full table is not finished (Next). Until it is, the gap is Aram's on #187 (199 frames a cell, one noise seed, Dire Wolf 1.8.1): behind Dire Wolf as it ships by 0.5 dB on level tones, 0.7 dB with the high tone 6 dB down, 0.9 dB with it 6 dB up; behind `-P A+` by 0.8, 1.3 and 1.5 dB.

What causes it: three things Dire Wolf does and ours doesn't, each added to a copy of our demodulator outside the repository. 100 frames a cell from `bench_afsk`, 12 kHz, frames right; `half` in dB, SNR in 3 kHz (0.8 dB more in 2500 Hz).

| Added to ours | Level tones: 7 / 6 dB | half | High 6 dB down: 11 / 10 dB | half | High 6 dB up: 11 / 10 / 9 dB | half |
|---|---|---|---|---|---|---|
| nothing (master) | 61 / 18 | 6.7 | 48 / 8 | 11.1 | 60 / 33 / 4 | 10.6 |
| root-raised-cosine tone filter, 2.8 bits | 70 / 23 | 6.6 | 72 / 21 | 10.6 | 79 / 44 / 19 | 10.2 |
| band-pass before the tones, 8 bits long | 75 / 41 | 6.3 | 37 / 23 | 11.4 | 53 / 12 / 1 | 10.9 |
| RRC and 9 slicers, +-6 dB | 77 / 31 | 6.4 | 88 / 41 | 10.2 | 84 / 56 / 27 | 9.8 |
| all three | 90 / 58 | 5.8 | 90 / 68 (27 at 9) | 9.6 | 95 / 78 / 45 | 9.2 |

All three together gain 0.9 dB level and about 1.5 dB on uneven tones, the size of the gap to `-P A+`. The band-pass alone costs on uneven tones. No duplicate or false frame in any run. `test_packet` wasn't run on the copies.
WA8LMF's TNC test CD was not used: its page offers the download but states no licence.

## SSTV
Pilot only, one picture a cell: at 20 dB Martin M1 gave 27.0 dB PSNR here, 14.2 in QSSTV as it ships (the picture leans, and its slant correction is off by default) and 28.2 with DX sensitivity and slant correction. One picture settles nothing: Next.

## FreeDV
The radio's receiver is codec2's own (1600 and 700D), an older copy than Debian's 1.2.0, so only levels, rates and synchronizing can differ. The radio turns its I and Q into 16-bit samples with a fixed gain of 10 (`audio_driver.c`): whether a weak band leaves too few steps there is not known, and a recording of `fdv_demod_rb` on a quiet band would settle it.

## DSC
The harness is written, not run.

## Next
The held tables run from `~/Work/decoder-refs/jobs-pkt/gate.sh` (log `gate.log` beside it), only while no merge check runs. Results: `aprs-full.log`, `sstv-full.log`, `dsc-full.log`, `freedv-full.log` there. Then fill the tables above and rank the fixes.

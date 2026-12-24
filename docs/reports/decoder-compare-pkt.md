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

## Fixes, ranked (from the packet work only; the other modes have no result yet)
1. Packet: the band-pass, the RRC tone filters and 9 slicers together. Expected gain 0.9 dB on level tones, 1.5 dB on uneven ones (above). Cost, worked out and not measured on the radio: 197 multiply-adds a sample at 12 kHz (81 taps, and 4 filters of 29), 2.4 million a second; about 1.2 KB for the filters and 2.3 KB for six more slicers and deframers. Flash not known. It must pass `test_packet`, clean uneven tones included, which stopped an earlier try (`afsk-sens.md`).
2. Packet: the RRC filters and 9 slicers without the band-pass, if 1 fails there: 0.3 dB level, about 0.9 dB uneven.

## State
- Pilots only so far for SSTV, nothing for DSC and FreeDV against the PC programs, no false-decode run on noise yet, no Rayleigh, clock or tuning rows yet.
- The held tables wait in `~/Work/decoder-refs/jobs-pkt/gate.sh` (process group 391359, log `gate.log` beside it). It runs them 2 cells at a time, only while no merge check runs, and gives up 8 hours after 00:06 UTC on 24 Dec. The APRS table is a paused container, `98bdd5ef4b90`, started by `full.sh` (process group 254929), which runs SSTV after it.
- The DSC and FreeDV scripts have never finished a run, so their first logs (`dsc-q.log`, `freedv-q.log`) need reading before their full tables are trusted. The FreeDV tool alone was checked on a clean signal: 0 errors in 16,000 bits (1600) and 15,128 (700D).
- The trial demodulators are in `~/Work/decoder-refs/jobs-pkt/var/`, made by `var.py` and run by `var.sh`.

## Next
Read `gate.log`; fix and rerun what failed; fill the tables from `aprs-full.log`, `sstv-full.log`, `dsc-full.log` and `freedv-full.log`; trace the SSTV and DSC gaps; finish the ranked list.

# arq-burst-3 (3 Dec 2026 UTC)
Branch `arq-burst-3` from arq-burst-2 b05b1b7; fork and codec2 untouched. Item 1's change reverted, item 3 not finished (Next).
## 1. The plain run's reading check (3 bursts a level, ±1 dB)
- Tool (b460be5): `test_datac --spread N [F]`, the check over N noise seeds. 24 seeds of 3 bursts, corrected reading, sd (min..max): DATAC0 0/4/8 dB -0.59 sd 0.66 (-1.80..1.11), 4.18 sd 0.67 (3.44..5.83), 7.87 sd 0.49 (6.75..9.11): outside ±1 in 11 of 72, 9 of 24 seeds fail. DATAC13 sd 0.33-0.35, offset up to 0.31 (max error 0.89); DATAC3 sd 0.19-0.38, DATAC4 0.19-0.30, DATAC1 0.09-0.15: none outside. Single bursts (14 seeds, run stopped): DATAC0 sd 1.1-1.5, DATAC13 0.5-1.0 with a tail (10.63 at 8 dB).
- Choice (2ede939): DATAC0 8 bursts within 2 dB (its 0.6 dB offset at 0 dB plus 3 sd of 8 bursts, 0.4, is 1.8; signalling only, no step reads it), DATAC13 6 bursts. It failed on the plain run's own seed: DATAC13 6 of 6 heard, read 9.4 at 8 dB (more DATAC0 bursts moved the noise). Reverted (3ccef8e); no bound widened.
- On 3ccef8e: test_datac: 149 checks, 0 failed 
## 2. Rising and falling on MPP
- Tool (eaa8dfb): `ARQMODEM_MPP=1`, `make arqmodem-mpp` (own target): each over through test_datac's MPP channel (own generator, a fresh fade each over; noise as on AWGN). `make arqmodem` unchanged.
- AWGN / MPP, same seeds: 0 to 15 dB at 20 s, 4 KB: DATAC1 data overs 4 / 0 (step 2 only for the CLOSE), DATAC3 2 / 10, air 74.7+16.5 / 142.0+31.5 s, session 1.8 / 3.2 min, mean reading 11.7 / 7.6 dB, retries, CRC bad, collisions 0 / 0. 15 to 0 dB, 2 KB: first lower over 3.3 / 17.1 s after the fall, retries 0 / 3, CRC bad 0 / 2, collisions 0 / 0, air 73.6+18.9 / 99.1+21.1 s. 0 dB and 12 dB: the same overs, 0 retries. All whole; 0 of 10133 checks failed on MPP (PC 88.2 s).
- §2: no rule fails on MPP (no step lands where frames fail); the up margin (DATAC1 floor 5 + 3, read on DATAC3) costs 1.9x air on the rising case, since MPP reads about 4 dB low at 15 dB. A margin, tuned on air in job 6; §2 unchanged.
## 3. The postamble match on DATAC4
- Tool (f381d6c): `test_datac --post B SNR [--mpp]`, B bursts of 4 fresh payloads. AWGN 10 dB: 600 bursts, 2400 of 2400 heard, 0 cut short (1800 chances; the 1 in 270 estimate would give about 7). MPP 15 dB: 400 bursts, 299 of 1600 lost, 208 CRC bad, 208 cut short after the first frame; with the postamble end off (scratch build) 64 of 400 lost, 52 CRC bad, losses moved to first frames; UW end off 70 lost, 56 CRC bad. So the MPP loss is not the postamble match. Suspect the tool: each burst's window ends at its last sample, so a last frame decoded a block late is matched against the next burst's payloads (counted lost); the CRC-bad frames unexplained. No match change made.
## Checks
- `make arqmodem` (AWGN) on f381d6c: 0 of 7805 failed, PC 76.9 s (as before). `make -s check` on 2ede939: passed, 12 s (test_datac not in it). test_busy, run-arq* not run: nothing they build changed.
## Next
- Item 1: pick bursts and bounds by mode with DATAC13's single-burst tail counted (e.g. `--spread 24 6` per mode before the commit), check the plain seed, then commit.
- Item 3: fix `--post`'s window (feed the next gap before new payloads), recount on MPP at 6 and 15 dB; find the CRC-bad frames in 4-frame DATAC4 bursts on MPP (test_arqmodem's MPP run had 0 and 2).

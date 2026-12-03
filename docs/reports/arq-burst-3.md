# arq-burst-3 (3 Dec 2026 UTC)
Branch `arq-burst-3` from arq-burst-2 b05b1b7; fork and codec2 untouched.
## 1. The plain run's reading check (3 bursts a level, ±1 dB)
- Tool (b460be5): `test_datac --spread N [F]`, the check over N noise seeds. Pending: the 24-seed 3-burst run and a 60-seed single-burst run.
## 2. Rising and falling on MPP
- Tool (f381d6c's parent): `ARQMODEM_MPP=1`, `make arqmodem-mpp`: each over through test_datac's MPP channel (own generator, a fresh fade each over; noise as on AWGN). `make arqmodem` unchanged.
- AWGN / MPP, same code and seeds: 0 to 15 dB at 20 s, 4 KB: DATAC1 data overs 4 / 0 (step 2 only for the CLOSE), DATAC3 2 / 10, air 74.7+16.5 / 142.0+31.5 s, session 1.8 / 3.2 min, mean reading 11.7 / 7.6 dB, retries, CRC bad and collisions 0 / 0. 15 to 0 dB, 2 KB: first lower over 3.3 / 17.1 s after the fall, retries 0 / 3, CRC bad 0 / 2, air 73.6+18.9 / 99.1+21.1 s, collisions 0 / 0. 0 dB and 12 dB: the same overs, 0 retries. All whole; 0 of 10133 checks failed on MPP, PC 88.2 s.
## Next
- Item 1's choice, item 3's count, checks.

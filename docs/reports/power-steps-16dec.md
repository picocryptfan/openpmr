# Power per step, PMR-171, 16 Dec 2026

FM carrier, 5 s key-ups by the link, 15-30 s apart, on the txrows-followup image (TXL2); owner antenna via ATU, tuned per band with a 15 s carrier at step 15. Each cell: the owner's watt meter, then (our forward W from pmr171_txlast). "a→b" means the reading fell from a to b during the key-up.

| Step | 160m | 80m | 40m | 20m | 17m |
|---|---|---|---|---|---|
| 1 | 0 (0.01) | 0 (0.01) | 0 (0.01) | 0 (0.01) | 0 (0.01) |
| 2 | – (–) | – (–) | 0 (0.01) | – (–) | – (–) |
| 3 | 0.4 (0.01) | 0.1 (0.01) | 0 (0.01) | 0 (0.01) | 0 (0.01) |
| 4 | – (–) | – (–) | 0 (0.01) | – (–) | – (–) |
| 5 | 1.3 (0.11) | 0.5 (0.01) | 0 (0.01) | 0 (0.01) | 0 (0.01) |
| 6 | 2.1 (0.16) | 0.8 (0.08) | 0 (0.01) | 0 (0.01) | 0 (0.01) |
| 7 | 3.6 (0.23) | 1.7 (0.14) | 0.1 (0.01) | 0 (0.01) | 0 (0.01) |
| 8 | 5.2 (0.32) | 3.3 (0.22) | 0.3 (0.01) | 0 (0.01) | 0 (0.01) |
| 9 | 6.7 (0.42) | 5 (0.32) | 0.5 (0.05) | 0.2 (0.01) | 0.3 (0.01) |
| 10 | 8.3 (0.51) | 7.1 (0.45) | 0.7 (0.07) | 0.5 (0.05) | 0.7 (0.07) |
| 11 | 11 (0.64) | 9.2 (0.55) | 1.2 (0.10) | 1.1 (0.09) | 1.8 (0.14) |
| 12 | 12 (0.72) | 11 (0.66) | 1.8 (0.15) | 2 (0.15) | 3.6 (0.24) |
| 13 | 13 (0.79) | 13 (0.77) | 3.3 (0.22) | 3.6 (0.23) | 6.3 (0.40) |
| 14 | 14 (0.83) | 15 (0.88) | 4.3 (0.29) | 5.4 (0.34) | 9.4 (0.54) |
| 15 | 15 (0.87) | 17 (0.97) | 5.5 (0.36) | 9.1 (0.54) | 12 (0.71) |
| 16 | 15 (0.89) | 19 (1.06) | 6.8 (0.44) | 12 (0.70) | 15 (0.83) |
| 17 | 16 (0.91) | 20 (1.16) | 8.8 (0.54) | 14 (0.82) | 16 (0.94) |
| 18 | 16 (0.92) | 22 (1.22) | 11 (0.65) | 16 (0.93) | 18 (0.99) |
| 19 | 16 (0.94) | 23 (1.26) | 13 (0.78) | 18 (1.01) | 19 (1.05) |
| 20 | 16 (0.94) | 23 (1.29) | 16 (0.94) | 19 (1.07) | 20 (1.10) |
| 21 | 17 (0.96) | 24 (1.34) | 17 (1.03) | 20 (1.12) | 33→20 (1.12) |
| 22 | 17 (0.99) | 24 (1.36) | 20 (1.10) | 20 (1.13) | 22 (1.16) |
| 23 | 17 (0.99) | 25 (1.37) | 21 (1.17) | 21 (1.15) | 23→21 (1.17) |
| 24 | 18 (1.00) | 25 (1.39) | 22 (1.25) | 21 (1.19) | 23→21 (1.19) |
| 25 | 18 (1.02) | 25 (1.40) | 23 (1.30) | 22→21 (1.20) | 23→22 (1.20) |

Not measured: 10 m (step 1 gave 21 W: the step does not set the drive there; stopped), 12 m (antenna would not tune), 60, 30 and 15 m (antenna not matched). Steps 2 and 4 only on 40 m.

Findings
- Our forward meter reads about 1/15 to 1/20 of the owner's meter from step 10 up, and sits at its 0.01 W floor below; no single scale fits (40 m step 10: 10x; step 20: 17x).
- Steps 1-6 give 0 W on 40, 20 and 17 m; 160 and 80 m start at step 3. Power flattens above step 20 (160 m: 16-18 W; 80 m: 23-25 W).
- Supply sags under load: 13.2-13.3 V at rest, 12.4-12.7 V after 9 s keyed at step 15 (radio's own voltmeter, calibration unchecked). Readings that fell during a key-up (20 m step 25, 17 m steps 23-25) fit that, not proven.
- 17 m step 21 read 33 W falling to 20 W: a spike over the 20 W HF limit our meter could not see.
- 17 m step 17: TXPR_NO_SWR trip after 25 ms keyed (stall limit 250 ms); re-key fine. 40 m step 19: one link PTT gave no key-up. Causes not known.
- 10 m tune (owner keying): ours SWR 14.00 with no SWR trip, flags 0. 12 m: SWR trip at 3:1 fired on ours 5.30 while the owner's meter read 3.
- SWR from our meter is unreliable at these levels (read 1.0-2.6 with the antenna tuned).
- These are FM's watts, sent at 0.875 of a step's drive; CW sends 1.000 and SSB 1.037. So CW step s gives what FM step s / 0.875 gave: CW step 14 gives FM step 16's (12 W on 20 m), and CW step 13 on 17 m about 11.6 W (tune-range-2, 25 Dec 2026, a sum; no CW watts were read on this radio). The tune's steps are worked out this way (`firmware/tuner/tuner.c`, `firmware/test/test_tuner.c`).
- Open, a job of its own: the power floor (steps 8, 9, 14, 14 and 13) is still the same step in every mode, so with Low power off a CW or SSB key-up set lower goes out at about 12 W on 20 and 17 m. A floor by mode would settle it. To check the sum: one CW key-down on 20 m at step 12 into the matched antenna, against FM at step 14.
- 80 m has been under its drive cap since this table was read. Read again on 25 Dec 2026 in FM, 3.690 MHz: step 10 gave 0.13 W and step 12 0.25 W on our meter (forward counts 407 and 681). A tune there takes step 11, which has the drive of FM step 12.6 today and of FM step 9.1 in this table: about 5.3 W by the sum.

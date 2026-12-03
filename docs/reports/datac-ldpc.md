# datac-ldpc: our int16 LDPC decoder for the data modes (ARQ design job 2, first part)
Branch `datac-ldpc` (main), from master 21bb38d; the fork and codec2 unchanged. Decoder d9081c8, test 6daf64f.
## The decoder (d9081c8)
`firmware/datac/ldpc16.c`, `.h`: layered normalized min-sum, a parity-check row a layer, int16 messages (an LLR of 1.0 is 16). RAM: one C2V message an edge and one APP value a sent bit, from the caller (`ldpc16_work_bytes`), no malloc; about 280 B of stack. codec2's own `H_rows` const arrays read in place; the staircase parity part implied. The shortened modes' known bits (DATAC4, DATAC13) get no message and no APP, a sign only. Early stop when every check holds (checked before the first iteration too), cap `LDPC16_ITER_CAP` 50 (layered converges in about half flooding's iterations). API: `ldpc16_datac(mode)`, `ldpc16_work_bytes`, `ldpc16_decode(mode, float llr[], bits, work, cap, &iters)` returns 1 when parity holds. Normalized, not offset: rows hold 4 to 14 bits and min-sum overstates more on longer rows; the scale is set a code (14/16; 12/16 for the 1024 code), tuned on the test below.
## Against codec2 (test_ldpc16, 6daf64f; `make run-ldpc16` 4.7 s passes, `make ldpc16-table` ran on d9081c8's decoder)
Random payloads through codec2's `ldpc_encode_frame`, BPSK on AWGN (seeded), the same LLRs to codec2's `ldpc_decode_frame` (sum-product, cap 100) and ours (cap 50). Table: frames decoded codec2/ours (300 a point, DATAC1 60), mean iterations codec2/ours.

| mode (code) | Eb/N0 dB: decoded, iterations | 10 % FER codec2 / ours | loss |
|---|---|---|---|
| DATAC0 (128/256) | 1.6: 235/232, 40/17; 2.0: 266/258, 30/11; 2.2: 284/286, 29/7; 2.6: 295/295, 18/4 | 2.03 / 2.06 | 0.03 |
| DATAC1 (4096/8192) | 0.8: 5/5, 97/49; 1.0: 29/23, 85/45; 1.2: 50/48, 67/30; 1.4: 59/59, 50/17 | 1.24 / 1.26 | 0.01 |
| DATAC3 (1024/2048) | 0.8: 118/41, 80/46; 1.0: 213/125, 60/38; 1.2: 252/183, 49/30; 1.4: 293/259, 36/18; 1.8: 297/297, 29/9 | 1.25 / 1.45 | 0.20 |
| DATAC4 (448 of 1024) | 1.0: 221/92, 61/43; 1.4: 288/215, 44/30; 1.8: 299/283, 43/17; 2.2: 300/299, 34/11 | 1.16 / 1.69 | **0.53** |
| DATAC13 (128 of 256) | 1.6: 271/267, 43/13; 1.8: 267/269, 41/12; 2.0: 287/288, 34/8; 2.2: 295/295, 37/6 | 1.82 / 1.81 | -0.01 |
- **DATAC4 misses the 0.3 dB target (0.53 dB)**; the other four meet it. At its weak points ours runs near the cap; a scale by row degree (14 on rows under 12 bits) made DATAC3 and DATAC4 worse, and 10, 13 or 14 for the whole code no better. What may close it (untried): self-corrected min-sum (a sign bit an edge), a cap of 100 for this code, or a scale tuned for DATAC4 alone. So `run-ldpc16` is not in `make test` yet; the quick test's points sit above the waterfall and pass. Wrong frames passing parity: ours 1 of 300 at 1.6 and at 1.8 dB on DATAC13, none elsewhere; counted, not output as good (the frame's CRC16 also catches them). codec2's count is in the test since 6daf64f (0 on the quick points); the table ran before it.
## The radio's costs (estimates: `arm-none-eabi-gcc` 16.2 `-O2 -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard`, `objdump -d`, one cycle an instruction, 400 MHz; 1088 B of code)
Inner loop about 53 instructions an edge-iteration (32 gathering, 21 updating; register spills), 40 a row, the parity check 14 an edge. Average: at the Eb/N0 where codec2 decodes about 98 %.

| mode | edges | RAM ours / codec2 a frame (B) | cycles average (iterations) | cycles at cap 50 |
|---|---|---|---|---|
| DATAC0 | 894 | 2 300 / 24 792 | 0.24 M, 0.6 ms (4.4) | 2.6-3.1 M, 8 ms |
| DATAC1 | 25 474 | 67 332 / 730 664 | 26 M, 66 ms (17.3) | 76-90 M, 0.22 s (codec2 1.1 G) |
| DATAC3 | 8 923 | 21 942 / 233 756 | 6.3 M, 16 ms (12.1) | 26-31 M, 77 ms |
| DATAC4 | 6 619 | 16 182 / 233 756 | 5.3 M, 13 ms (13.3) | 20-25 M, 62 ms |
| DATAC13 | 1 023 | 2 814 / 44 524 | 0.42 M, 1 ms (6.2) | 3.2-4.0 M, 10 ms |
- A cycle an edge-iteration costs about what codec2's does (its 50 plus `phi0`); the saving is in iterations and RAM. A row-major repacked const table and separate data and parity loops should cut the 53 (guess). `firmware/datac` does not use it yet: `freedv_rawdatarx` gives no hook for the decoder.
## Next
1. DATAC4's loss (above), then `run-ldpc16` into `make test`. 2. `firmware/datac`'s receive on ours, through codec2's lower-level OFDM API (`ofdm_demod`, `symbols_to_llrs`, then ours), `test_datac`'s loopbacks passing.
2. The FFT acquisition and the lean receiver state wait on the owner's choice between our own receiver and a patched codec2 (STATUS Waiting on me 30e).

# datac-rx (job 2, second part; in progress)
- DATAC4 tries: self-corrected min-sum (b5b32db), scale 14/16: loss 0.08 dB (codec2 1.22, ours 1.29; the base on this sweep 0.44); with scale 16/16: 0.20. Full table for the other modes running.
- `firmware/datac` receives on ours by default (2b1ae6f); `-DDATAC_RX_CODEC2` builds codec2's path. `test_datac` 80 checks pass on both.
- Next: the full table, `make datac-rx`'s two-path figures, `run-ldpc16` into `make test` if under 5 s.

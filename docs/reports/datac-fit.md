# datac-fit: can codec2's data modes run on the radio (ARQ design, job 2's plan)

Brief `docs/briefs/datac-fit.md`, branch `datac-fit` from `datac-host` 7eba0e6; fork untouched (8379b3b8). No code changed; scratch driver and builds in the job folder. 3 Dec 2026.

## 1. Where the receive time goes (measured, PC, codec2 1.2.0 at `-O2 -pg`, gprof)
A scratch driver over `firmware/datac` fed 31 s of noise (3 x 10 s plus 1 s), then 31 s with bursts at about 11 dB SNR in 3 kHz; every burst decoded with a good CRC (DATAC0 24/24, 13 9/9, 3 6/6, 4 3/3, 1 6/6). CPU in ms a second of audio; shares from the flat profile (about 300-600 samples a run, so +-2 %).

| mode | noise ms/s | top functions, noise | bursts ms/s | bursts: acquisition / RX filter / demod / LDPC |
|---|---|---|---|---|
| DATAC0 | 200 | `ofdm_complex_dot_product` 92 %, `est_timing_and_freq` 8 % | 137 | 99 / 0 / 0 / 0 % |
| DATAC13 | 210 | dot product 86 %, est_timing 7 %, `quisk_ccfFilter` 6 % | 82 | 86 / 12 / 0 / 0 % |
| DATAC3 | 180 | dot product 94 %, est_timing 6 % | 71 | 95 / 2 / 2 / 1 % |
| DATAC4 | 199 | dot product 86 %, est_timing 7 %, `quisk_ccfFilter` 6 % | 109 | 86 / 11 / 1 / 1 % |
| DATAC1 | 189 | dot product 91 %, est_timing 6 %, filter 1 % | 53 | 81 / 3 / 9 / 5 % |

- Listening costs more than receiving: noise is the worst case, and 93-100 % of it is burst acquisition (`burst_acquisition_detector`, preamble and postamble), the same in every mode, since all five share an 880-sample frame (5 symbols of 16 ms + 6 ms). Each 110 ms block it correlates the 880-sample preamble at every 4th lag of an 880-lag window for 21 frequencies (+-50 Hz in 5 Hz steps), then a fine 5 x 7 grid, for the preamble and again for the postamble: 9 319 complex dot products of 880 samples a block (counted by gprof), 74.6 M complex multiply-adds a second, in the time domain. It also rebuilds the frequency-shifted preamble (880 `sinf`/`cosf` pairs) for each of the 28 frequencies, inlined in `est_timing_and_freq`.
- Demodulation (`dft`, a direct DFT a symbol) and LDPC (`SumProduct`, `phi0`, `init_c_v_nodes`) are small at this SNR: LDPC stops after about 2.5 iterations (135 861 `phi0` calls a DATAC1 frame). The RX band-pass filter (100-tap complex FIR, DATAC4 and DATAC13 only) is 6-12 %.

## 2. What it costs on the M7 (estimate)
Method: `ofdm.c`, `filter.c`, `mpdecode_core.c` compiled one at a time with `arm-none-eabi-gcc -O2 -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard`, inner loops' instructions counted from `objdump -d`, taken as about one cycle each (an estimate: the M7 dual-issues some loads, and FP latency stalls some), times the calls a second from item 1, at 400 MHz. The scalar complex multiply carries a NaN check (`vcmp`/`bvs`, C99 complex rules) unless built with `-fcx-limited-range`.

| part | inner loop | load | M7 cycles a second | of 400 MHz |
|---|---|---|---|---|
| acquisition dot products, scalar path | 17 insns a complex MAC | 74.6 M MAC/s | 1.27 G | 317 % |
| same, GCC's generic-vector path (codec2 without `__EMBEDDED__`) | 28 a MAC (spills) | 74.6 M | 2.09 G | 522 % |
| same, CMSIS-style dot product, best case | about 4 cycles a MAC (guess) | 74.6 M | 0.30 G | 75 % |
| preamble rebuild, `sinf`+`cosf` | 26 insns + 2 calls (about 160 cycles, guess) | 448 k pairs/s | 83 M | 21 % |
| RX filter (DATAC4, 13) | 21 insns a tap | 100 taps x 8000/s | 17 M | 4 % |
| demod `dft`, DATAC1 | 25 insns a carrier-sample | 29 x 128 x 45.5 symbols/s | 4.2 M | 1 % |
| LDPC DATAC1, a frame | about 50 insns an edge-iteration + 2 `phi0` | 36 864 edges (bound) | 2.5 it: about 30 M (75 ms); 100 it (codec2's limit, weak frames): about 1.1 G (2.8 s) | in the main loop |

- Fits: the RX filter, demodulation, LDPC at good SNR, and sending (7-54 ms a burst on the PC). Doesn't fit: acquisition, 3-5 times the whole CPU as compiled, and still about 95 % with a CMSIS dot product plus the preamble rebuild; it runs whenever the radio listens, so every mode fails the same way. LDPC at codec2's 100-iteration limit costs seconds a failed frame.
- FreeDV 700D on the radio: no CPU figure exists in `docs/reports/`, so no comparison.
- FFT acquisition instead (estimate): one 2048-point FFT of the window a block, then for each of 27 bin shifts (+-50 Hz in 3.9 Hz bins) a 2048-point multiply and inverse FFT, preamble and postamble: about 4.5 M cycles a block (CMSIS `arm_cfft_f32` 2048 at about 70 k cycles, a guess), 41 M a second, 10 %; at a 2 kHz complex baseband (the widest mode is 1.7 kHz wide), 512-point, about 2-3 %.

## Next
- Item 3 (RAM by caller, the radio's RAM), item 4 (the plan, `docs/arq-design.md` §4 rows 2 and 3, owner questions).

# datac-fit: can codec2's data modes run on the radio (ARQ design, job 2's plan)

Brief `docs/briefs/datac-fit.md`, branch `datac-fit` from `datac-host` 7eba0e6; fork untouched (8379b3b8); no code changed. Scratch driver over `firmware/datac` and builds in the job folder. 3 Dec 2026.

## 1. Profile (measured: PC, codec2 1.2.0 at `-O2 -pg`, gprof; 31 s of noise, then 31 s with bursts at about 11 dB in 3 kHz, every burst decoded)
| mode | noise ms/s | top functions, noise | bursts ms/s | bursts: acquisition / RX filter / demod / LDPC |
|---|---|---|---|---|
| DATAC0 | 200 | `ofdm_complex_dot_product` 92 %, `est_timing_and_freq` 8 % | 137 | 99 / 0 / 0 / 0 % |
| DATAC13 | 210 | dot product 86, est_timing 7, `quisk_ccfFilter` 6 % | 82 | 86 / 12 / 0 / 0 % |
| DATAC3 | 180 | dot product 94, est_timing 6 % | 71 | 95 / 2 / 2 / 1 % |
| DATAC4 | 199 | dot product 86, est_timing 7, filter 6 % | 109 | 86 / 11 / 1 / 1 % |
| DATAC1 | 189 | dot product 91, est_timing 6, filter 1 % | 53 | 81 / 3 / 9 / 5 % |

Listening costs more than receiving. 93-100 % of it is burst acquisition, the same in every mode (all share an 880-sample frame): each 110 ms block correlates the 880-sample preamble, in the time domain, at every 4th lag of 880 for 21 frequencies (+-50 Hz), then a 5 x 7 fine grid, for the preamble and again the postamble: 9 319 dot products a block (gprof's count), 74.6 M complex multiply-adds a second, plus 880 `sinf`/`cosf` pairs per frequency to shift the preamble. LDPC stops after about 2.5 iterations at this SNR. Shares are +-2 % (300-600 samples a run).

## 2. M7 cost (estimate)
Method: `ofdm.c`, `filter.c`, `mpdecode_core.c` compiled one at a time (`arm-none-eabi-gcc -O2 -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard`), inner-loop instructions counted in `objdump -d`, one cycle each (estimate), times item 1's calls a second, at 400 MHz. The complex multiplies carry a NaN branch (C99 rules) unless built with `-fcx-limited-range`.
- Acquisition: scalar loop 17 instructions a complex MAC, 1.27 G cycles/s, **317 %** of the CPU; GCC's generic-vector path (codec2 without `__EMBEDDED__`) 28, 522 %; a CMSIS-style dot product at about 4 cycles (guess) still 75 %, plus 83 M/s (21 %) for the preamble shifts (2 libm calls at about 80 cycles each, guess). **Doesn't fit, in any mode, whenever the radio listens.**
- Fit: RX filter (DATAC4, 13) 21 a tap, 100 taps, 17 M/s, 4 %; demod `dft` 25 a carrier-sample, DATAC1 4.2 M/s, 1 %; LDPC DATAC1 about 50 an edge-iteration plus 2 `phi0`, 36 864 edges: about 30 M (75 ms) a frame at 2.5 iterations, but about 1.1 G (2.8 s) at codec2's 100-iteration limit on a weak frame (main loop, not the audio interrupt).
- FFT acquisition instead: one 2048-point FFT a block, then 27 bin shifts (3.9 Hz bins) x (multiply + inverse FFT), preamble and postamble: about 41 M cycles/s, 10 % (CMSIS `arm_cfft_f32` 2048 at about 70 k cycles, guess); at a 2 kHz complex baseband, 512-point, 2-3 %.
- FreeDV 700D: no CPU figure in `docs/reports/`. The fork runs it from `UiDriver_TaskHandler_HighPrioTasks` (main loop), 160 ms frames through ring buffers, state from `freedv_open`'s malloc.

## 3. RAM (measured, host heap by caller; bytes)
| mode | at open | rxbuf (`ofdm_create`) | struct freedv | pre+postamble | LLR buffers | LDPC a frame, freed after (`init_c_v_nodes`, `run_ldpc_decoder`) |
|---|---|---|---|---|---|---|
| DATAC0 | 229 816 | 67 584 | 140 456 | 14 080 | under 2 k | 24 792 |
| DATAC13 | 330 240 | 166 144 | 140 456 | 14 080 | under 2 k | 44 524 |
| DATAC3 | 418 600 | 243 584 | 140 456 | 14 080 | 12 528 | 233 756 |
| DATAC4 | 541 488 | 370 304 | 140 456 | 14 080 | 6 016 | 233 756 |
| DATAC1 | 527 416 | 306 944 | 140 456 | 14 080 | 49 248 | 730 664 (12 288 mallocs) |
- Could live in flash: the preamble and postamble (generated at open), and the LDPC graph, which codec2 rebuilds every frame as 12-byte RAM records per edge (its H tables are already const).
- Scales with the mode: rxbuf (the whole burst window, 8 448-46 288 samples), LLR buffers, LDPC working set.
- codec2 being generous: 139 776 B of struct freedv is `MODEM_STATS` (a 320 x 51 scatter-plot buffer for GUIs) in every mode; rxbuf holds real 8 kHz audio as complex float (8 B a sample, 2 would do as int16); per-frame mallocs, which a take-and-release arena can't serve.
- The radio (last image, `build/uhsdr/fw-i40h7-pmr171-rx.elf`, 09:43 UTC): AXI SRAM 512 KiB = .data 3.8 + .bss 278.0 KiB, 230 KiB left for heap and stack; SRAM1-3 288 KiB = .dmamem 3.5 KiB, the 256 KiB arena, 28.5 KiB unused; DTCM 128 KiB, ITCM 64 KiB, SRAM4 64 KiB not in the linker script (unused, if nothing uses them by address: not checked). A data mode has the arena; it can't grow in place (SRAM3 ends it), but DTCM as a data-only second region touches no other mode: 384 KiB.

## 4. The plan (sizes in agent calls are guesses)
- Every mode needs a cheaper acquisition first (FFT correlation, codec2's fine search kept, checked against codec2's detector): 50-70 calls. With it, plus a lean receiver state (no `MODEM_STATS`, rxbuf as int16, no per-frame malloc, buffers from the arena): 60-90 calls (30-40 as a patch to a codec2 fork).
- **DATAC0, DATAC13** (signalling): run on the radio after those two; about 60-90 KB each (estimate).
- **DATAC3, DATAC4**: also need our int16 layered min-sum LDPC, index tables in flash, early stop, an iteration cap: 60-80 calls; about 120-150 KB (estimate).
- **DATAC1**: all three, its LDPC working set (about 40-100 KB) in DTCM: about 180-250 KB (estimate), the tightest. If it misses, DATAC1 runs in the app, the radio carrying audio over USB to a laptop (Bluetooth carries no audio, so not on a phone).
- `docs/arq-design.md` §4: rows 2 and 3 are now these two modem jobs (host, then radio); the ARQ rows are 4-8, unchanged but for their numbers.

## Owner questions
1. DATAC1 on the radio (DTCM as its second region) or stop at DATAC3? Recommend: on the radio, built last. If you say nothing: job 2 does DATAC0, 13, 3, 4 first and DATAC1 last.
2. The lean receiver as our own code with codec2 as the host reference, or a patch to a codec2 fork? Recommend: a codec2 fork patch (half the calls, codec2's tested demodulator kept, on-air match with FreeDATA by construction). If you say nothing: the fork patch.
3. Listening for sessions when idle costs two acquisitions (about 5-20 % of the CPU with FFT, estimate). Recommend: off by default until job 3 measures it. If you say nothing: off.

## Next
- Job 2 (`datac-lean`, host) per §4 row 2, starting with FFT acquisition; then job 3 on the radio measures cycles with the DWT counter. `docs/arq-design.md` §1's CPU and LDPC bullets are now out of date (left for the coordinator).

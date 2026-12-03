# flash-trim report

Written 3 Dec 2026 by the flash-trim job (pmr171-dev, Opus high).

1. What kept the tables: codec2's `codec2_fftr_alloc` (`drivers/freedv/codec2_fft.c`) calls CMSIS `arm_rfft_fast_init_f32(instance, nfft)` with the size at run time, so its switch kept every size's twiddle and bit-reversal tables, 32 to 4096 points. Its only linked caller asks for `FFT_ENC`/`FFT_DEC`, both 512 (`dct2.c` asks too, but isn't linked).
2. Change (fork ce9041f7, `#if defined(PMR171_BOARD) && !defined(USE_KISS_FFT)`): a local `codec2_rfft_fast_init_f32` sets the instance as the CMSIS one does for 512 points (`Sint` = `arm_cfft_sR_f32_len256`, `pTwiddleRFFT` = `twiddleCoef_rfft_512`), other sizes return `ARM_MATH_ARGUMENT_ERROR` as CMSIS does for a size it lacks; a `_Static_assert` stops the build if `FFT_ENC` or `FFT_DEC` changes. CMSIS itself and every direct `arm_cfft_f32` call are unchanged. The upstream build keeps the CMSIS init.
3. Bank 1 free, firmware-pmr171: 60088 B before (merge check 18), 127656 B after (+67568, target 98304 met); sectors 8-9 185300 B, unchanged. firmware-pmr171-rx: 93116 B before, 160660 B after (+67544); sectors 8-9 163700 B, unchanged.
4. FFT tables still in the full ELF, by name: `arm_cfft_sR_f32_len128/256/512`, `twiddleCoef_128/256/512`, `armBitRevIndexTable128/256/512`, `twiddleCoef_rfft_512`. Gone: the 16, 32, 64, 1024 and 2048 point tables and `twiddleCoef_rfft_32` to `_4096` but 512.
5. Item 2 (UHSDR code the PMR-171 never runs) not done: item 1 alone met the target.
6. Checks on fork ce9041f7: firmware-pmr171 rc=0 and firmware-pmr171-rx rc=0 (warnings 37, baseline 37, errors 0), both "layout ok" with check 5 passed; `both` passes (below).
7. Not covered: no device run, so the FreeDV 1600/700D audio path is checked by build and by the table names only (the instance fields are the same values the CMSIS init sets).

Checks: `both` on fork ce9041f7 with main 3be274f: bootloader rc=0 (warnings 5), firmware rc=0 (warnings 38, baseline 38), errors 0.

Next: merge `flash-trim` in both repositories and rerun merge check 18.

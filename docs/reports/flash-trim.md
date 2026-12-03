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

## flash-trim-2

Written 3 Dec 2026 by the flash-trim-2 job (pmr171-dev, Opus high). Fork 3655f251 (item 4), 6ede3da0 (item 7).
1. golay23 (budget §3 item 4), taken `NO_TABLES` under `PMR171_BOARD` (fork 3655f251); other boards keep the tables. Host unit test (`-DGOLAY23_UNITTEST`, all 2^23 words) passes for tables, `RUN_TIME_TABLES`, `NO_TABLES` and `NO_TABLES` via `-DPMR171_BOARD`. Host times (i5-8365U, -O2): decode with tables 60 ns, `NO_TABLES` mean 4.6 us, worst 14.9 us (word 0x00064f, 335 syndrome loops of 12 steps); encode 5 ns vs 47 ns.
2. CPU on the M7 at 480 MHz (guess from the loop count, not measured on the radio): worst decode 55-150 us, at most 0.4% of a 40 ms FreeDV 1600 frame; one decode per received frame, one encode per sent frame, no other caller. `RUN_TIME_TABLES` not taken: 24,576 B of .bss and 0.37 ms at init for the same flash (the memory map the brief names isn't in `docs/hardware-reference.md`; RAM not checked as not needed).
3. `ui_vkeybrd.c` (item 7) left out of the PMR-171 build (fork 6ede3da0), stubs in `ui_vkeybrd.h`: the layouts' touch actions point at an empty function, never NULL. Unreachable: `UiLcdHy28_TouchscreenInit` sets the panel absent and state `TP_DATASETS_PROCESSED` under `PMR171_BOARD`; `TouchscreenDetectPress` and `TouchscreenReadCoordinates` (the only setter of `TP_DATASETS_VALID`) are compiled out, so `HasProcessableCoordinates` is always false, no touch action runs, and only touch actions set `VirtualKeysShown_flag`.
4. Bytes: golay23 26,616 (full), vkeybrd 7,232 (full) and 6,700 (rx).
5. Left, not provable from code: `osc_si570.c` (`Osc_Init` probes it when the Si5351 probe fails, and the SI570 info row is in the menu walk); `uhsdr_hmc1023.c` (`hmc1023_init` and a menu row still run, only its CS writes are compiled out; 0.3 KiB); `ui_lcd_hy28.c` parts (display probe at run time; the busy file left for a job of its own).
6. Bank 1 free, firmware-pmr171: 68,852 B before (STATUS), 95,468 after item 4, 102,700 after both (+33,848). firmware-pmr171-rx: 146,712 after item 4, 153,412 after both; before not built (about 120,100 by the full image's item 4 gain, a guess). Sectors 8-9 unchanged (217,392 and 195,584).
7. Checks on fork 6ede3da0: both images rc=0, warnings 37 (as master), errors 0; eeprom, pins and bool-order ok; layout: `layout: bank 1 814804 B used, 102700 B free; sectors 8-9 217392 B`, `layout ok`. No device run: FreeDV 1600 checked on the host only.

Next: merge `flash-trim-2` in both repositories and rerun the merge check; Si570 and the hy28 display parts need a decision on run-time probes.

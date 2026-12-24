# cpu-idle report (18 Dec 2026)

Branch `feat-cpu-idle`, from master 3c85c3cc. Asked for by aramder: a way to measure how much processor time is left. Tried on aramder's radio on 18 Dec 2026 (local time), receive only: see Radio results.

## What it measures
- The main loop never waits: `mchfMain`'s `for (;;)` (`src/uhsdr_main.c`) calls `UiDriver_TaskHandler_MainTasks` back to back, with no WFI or idle point. So the loop takes every cycle the interrupts leave, and "idle" can't be read off a wait. What is measured instead:
  - The audio block handler, `MchfHw_Codec_HandleBlock` (`drivers/audio/codec/uhsdr_hw_i2s.c`), from the SAI2 receive DMA's half and full interrupts at priority 0 (`basesw/ovi40-h7/Src/dma.c`).
  - PendSV, `UiDriver_TaskHandler_HighPrioTasks`, at priority 15 (`stm32h7xx_hal_msp.c`), pended at the end of each audio block (`audio_driver.c`, `USE_PENDSV_FOR_HIGHPRIO_TASKS`). The audio interrupt preempts it, so the audio cycles added while PendSV ran come off its count.
  - Free: wall time less those two. The main loop and every other interrupt (SysTick, USB, the panel's SPI DMA, the PTT pins) share it.
  - The main loop's passes in each window and its longest pass since boot (interrupts inside the pass count toward it, as that is the delay a key or the knob sees).
  - Audio blocks that came late or were missed, and the longest gap between two blocks, since boot (issue #153, the rule @picocryptfan agreed there on 19 Dec 2026). See Late and missed audio blocks.
- Windows of `SystemCoreClock` cycles, 1 s. Core clock 400 MHz (PLL1 M8 N400 P2 from the 16 MHz HSE, `basesw/ovi40-h7/Src/main.c`; `docs/hardware-reference.md`, Clocks), not the 480 MHz rev V allows. The block stores the clock it used.
- Published in `pmr171_cpuload` (23 words, `firmware/cpuload/cpuload.h` `cpuload_t`): the last window's shares in hundredths of a percent, its cycle counts and entry counts, the peak shares since boot, the longest audio block, the longest PendSV and the longest pass. Words 19-22, added after the first 19, hold the audio block timing: the block's nominal period in cycles, the late count, the missed count and the longest gap in cycles. `run.py` tells the 19-word and 23-word layouts apart by the symbol's size.

## Late and missed audio blocks
- The rule: at each audio block's entry the hook takes the cycle gap since the last block's entry. A gap over 1.5 periods is late, and adds round(gap / period) - 1 to the missed count. The first block after the counter is armed has no stamp before it and is skipped. The counts saturate at 2^32 - 1. The longest gap is kept in cycles, like the block's other longest figures.
- The period: 32 samples a block (`IQ_BLOCK_SIZE`, `IQ_SAMPLE_RATE` 48000 over `IQ_INTERRUPT_FREQ` 1500, `hardware/uhsdr_board_config.h`), at the SAI's 48 kHz (`SAI_AUDIO_FREQUENCY_48K`, `drivers/pmr171/pmr171_sai.c`): 666.7 us. The main loop arms it once as `SystemCoreClock / 1500` rounded, 266,667 cycles at 400 MHz, with the late threshold at 400,000 cycles.
- Why the gap and not a repeated half: the SAI2 receive DMA (DMA2 stream 2, `DMA2_Stream2_IRQHandler`) raises its half and full transfer flags one period apart. `HAL_DMA_IRQHandler` (`stm32h7xx_hal_dma.c`) reads the flags once, then serves the half flag and the full flag in that order, in the same call. When the interrupt comes so late that both are set, `MchfHw_Codec_HandleBlock` runs twice back to back, `which` 1 then 0, so the halves still alternate and a repeated half never shows.
- How that case reads on the counter: one long gap (late, counted), then a gap of one handler run (at most about 41,400 cycles, the 103.5 us longest block measured below), then a gap of under a period to the next flag. Neither of the last two is over 1.5 periods, so the pair counts once. Example: the last block on time at 1 period, the next flag held off to 3.3 periods, gives late 1 and missed round(2.3) - 1 = 1; held off to 4.2 periods (gap 3.2), late 1 and missed 2.
- What missed means: a block whose deadline passed, even when the handler later ran for it, as its input half was then partly overwritten or its output half played stale. The count is to the nearest period, so an entry 0.5-1 period late, which loses no data, still counts 1.
- Limits: a gap of 2^32 cycles (10.7 s) or more aliases. The cycle counter stops while a debugger halts the core and the DMA does not, so blocks lost during a halt don't show. SWD reads by `diag` don't halt the core.
- Cost: the logic is in `firmware/cpuload/cpuload.h` (`cpuload_block`, `cpuload_block_late`, `cpuload_block_arm`), host-tested in `firmware/test/test_cpuload.c`; the hook passes the entry stamp it already takes. The usual path is 16 instructions in the built image (two branches taken at most, no division), estimated 15-25 cycles a block, about 0.01 % of 400 MHz at 1500 blocks a second. The late path adds one `udiv` and the rounding. Measured cost of the change, Arm GNU Toolchain 15.2.Rel1: see Checks.

## How
- DWT `CYCCNT`, enabled with `TRCENA`, as `Pmr171Expander_Init` and `Pmr171Ft8_Tick` already do; the first pass enables it again in case neither ran. SWD reads by the debug port don't halt the core, so the counter runs on through `diag`.
- The handlers add to running totals that only they write (`pmr171_cpuload_acc`; the audio block timing's period and threshold are set once by the main loop before the handler uses them). The main loop copies them once a window with interrupts held off for 13 loads, then takes differences, so the wrap of the totals and of `CYCCNT` (2^32 cycles, 10.7 s at 400 MHz) needs no handling beyond unsigned subtraction. A window or pass longer than 8 s by `HAL_GetTick` is dropped and counted, as the counter may have wrapped in it.
- Built in by default. `-DPMR171_CPULOAD=0` builds it out: the hooks are empty and there is no symbol, so `diag` prints no cpu lines.

## Accuracy and overhead (cycle figures estimated; one comparison measured on a radio)
- The audio figure covers `MchfHw_Codec_HandleBlock` only: the interrupt's entry, `HAL_DMA_IRQHandler` and the HAL's callback dispatch fall outside it and land in "free" (or in PendSV when they preempt it). Expected to be a few hundred cycles a block; a radio run can bound it by comparing the audio share with the audio block count.
- Other interrupts nested in PendSV count as PendSV.
- Per audio block: two `CYCCNT` reads, an add, a count and a compare, estimated 15-30 cycles. Per PendSV: three reads more, estimated 20-40 cycles. At 1500 blocks a second (`pmr171_diag.dim_ticks`, the `diag` line "about 1500 expected"), both together come to about 0.02 % of 400 MHz. Per main-loop pass: one `CYCCNT` read, one `HAL_GetTick` and a few compares, estimated 15-25 cycles; at the pass rates `diag` will show, the share follows from `passes` x that. The radio comparison (row 4 below) doesn't confirm this estimate: with the block built in, a pass took about 530 cycles more, code placement included. Once a second: the copy and three 64-bit divides, under 1000 cycles. Disassembly with Arm GNU Toolchain 15.2.Rel1 at -O2 (not the owner's pinned GCC 16.2.0, not a full build): PendSV's hook is 4 instructions on entry and 14-16 on exit, plus four more registers pushed, as `PendSV_Handler` no longer tail-calls; `pmr171_cpuload_glue.c` is 572 B of code and 152 B of RAM.

## How to read it
`tools/swd/run.py diag` (read only, as before) prints two lines after the others, and a third from an image with the 23-word block:

```
cpu: free 84.00 % in the last 1000.0 ms (window 42): audio handler 15.00 % in 1500 blocks, PendSV 1.00 % in 1500 entries; 23456 main-loop passes
cpu peaks since boot: audio 22.75 %, PendSV 1.50 %, both 24.10 %; longest audio block 130.0 us, longest PendSV 20.0 us, longest main-loop pass 100.0 ms
cpu audio blocks since boot: 3 late (a gap over 1.5 periods of 666.7 us), 5 missed; longest gap 2666.7 us
```

(Numbers from `test_diag_cpuload` and `test_diag_cpuload_blocks`, not a radio.) A saturated count reads "4294967295 or more". The audio block's deadline is its period, 666.7 us at 1500 blocks a second: the longest audio block plus the longest PendSV should stay well under it. Free time is what a new main-loop or PendSV feature can use; a falling pass count at the same free share means the main loop's own work grew.

## Radio results
aramder's PMR-171, 18 Dec 2026 (local time), receive only, HF port on a dummy load. Image: `firmware-pmr171` from 6233c9eb, built with Arm GNU Toolchain 15.2.Rel1, flashed and read over SWD with a J-Link. Pass rates are from the heartbeat's loop counter and ms tick, which both images of row 4 have.

| Scene | Free | Audio handler | Main-loop passes a second |
|---|---|---|---|
| FM, 14.200 MHz | 85.5 % | 14.5 % | about 17,350 |
| USB, 14.200 MHz | 88.9 % | 11.1 % | about 18,070 |
| USB, 14.074 MHz, FT8 screen on | 88.6 % | 11.4 % | about 20,400 |
| USB, scope span 48 kHz (the widest) | 89.0 % | 11.0 % | about 14,500 |

1. Idle on receive, FM and SSB: done. The lines move each read, the window count rises by about 1 a second, with about 1500 audio blocks a window. PendSV 0.01 %. Longest audio block 103.5 us of the 666.7 us period, longest PendSV 2.6 us.
2. FT8, then the widest scope: done, with a limit. The FT8 slot timer ran, but a dummy load gives the decoder no signals, so a busy band is not measured. The span was already 48 kHz before it was set, so the lower pass rate in the last line is not from the span.
3. Peaks: partly done. The longest pass was 152.7 ms, and "main loop: longest pass" read 152 ms. It rose from 34 ms to 83 ms when FT8 opened, and to 153 ms between the last FT8 read and the first one after FT8 closed. A band change over CAT (20 m to 40 m and back) didn't raise it. A band change from the BAND key and the menu opening were not confirmed.
4. Built with the measurement off, then on, each read after a fresh start, five reads of about 12 s:
   - FM: 17,757 passes a second off, 17,279 on, 2.7 % fewer. Taken as free cycles a pass, that is about 530 more, against the 15-25 estimated. That is the difference between two images, not the hook's own cost: they place their code differently, which can move the figure either way, and that effect was not separated. The off image was built with the default in `pmr171_cpuload_glue.h` set to 0.
   - USB: 18,596 to 23,990 off, about 18,064 on. The off reads are too scattered for a figure.

Still open: the drop to about 14,500 passes a second. It was there at the first read after FT8 closed; the radio's keys may have been used in between. A restart cleared it, and turning FT8 on and off over SWD alone didn't bring it back. Also owed: FT8 on a busy band, row 3 from the radio's keys, and what the per-pass cost is without the placement effect.

## Checks
Run on 18 Dec 2026 in WSL Ubuntu with Arm GNU Toolchain 15.2.Rel1, not the pinned Arch GCC 16.2.0 (`tools/toolchain.txt`), so sizes and warning counts may differ from the owner's build. Master 3c85c3cc was built the same way for the deltas.
- `firmware-pmr171`: rc 0, 33 warnings (master 33 with this toolchain; baseline 37 with the pinned one), layout ok, bank 1 free 110824 B (master 111848 B, 1024 B less).
- `firmware-pmr171-rx`: rc 0, 33 warnings (master 33), layout ok, bank 1 free 186816 B (master 188128 B, 1312 B less).
- The pin check first didn't run for either image (no `capstone`). It passed later on 18 Dec for `firmware-pmr171`, in a second build of 6233c9eb with the same compiler version (32 warnings). It is still owed for `firmware-pmr171-rx`. The EEPROM, NOR, legacy and bool-order checks passed.
- `make -C firmware check`: rc 0. `test`: 114 of its 116 runs passed with none failing, `test_cpuload` included. `test_datac` wasn't built, since codec2's host build needs `cmake`. `si5351` skips by its own rule.
- The panel simulator's build (`tools/panelsim/mainbuild.py`): ok, 0 fork and 0 own warnings. Its `check.py` needs `qemu-arm`, which isn't installed.

Late and missed audio blocks, run on 21 Dec 2026 in WSL Ubuntu with Arm GNU Toolchain 15.2.Rel1, against the branch before the change (e19899fb, after master was merged in) built the same way:
- `firmware-pmr171`: rc 0, 33 warnings (before 33), layout ok, pin check ok, EEPROM, legacy and bool-order checks ok. Bank 1 free 107992 B (before 108312 B, 320 B less). `.bss` 64 B more: `pmr171_cpuload_acc` 24 to 52 B, `pmr171_cpuload` 76 to 92 B. `MchfHw_Codec_HandleBlock` 116 B larger.
- `firmware-pmr171-rx`: rc 0, 33 warnings (before 33), layout ok, pin check with `--rx` ok, EEPROM, legacy and bool-order checks ok. Bank 1 free 184308 B (before 184184 B, 124 B more: LTO placed and inlined differently, `MchfHw_Codec_HandleBlock` is 56 B smaller in this image). `.bss` 72 B more.
- `firmware-pmr171` with `PMR171_CPULOAD` 0: rc 0, 33 warnings, layout ok, no `cpuload` symbol in the image.
- The pin check ran with `capstone` 5.0.7 unpacked from its PyPI wheel next to a wrapper that drops `-I`, as this WSL has no pip or venv.
- `test_cpuload`: ok, the new cases included (steady blocks, the 1.5-period edge, gaps of 2-6 periods, rounding, both halves in one call, the counter's wrap, saturation, the first-block skip, re-arming, the published words). Two deliberate faults in the rule each made it fail. `make -C firmware -k check test` (system gcc, not capped): rc 2 from three failures in files this change doesn't touch: `test_datac`'s codec2 build (no `cmake`), the osc guard (`check-legacy-symbols.sh` run by `sh`, which here is dash, refuses `set -o pipefail`) and `test_arq` (`-Werror=stringop-overflow` in `test_arq.c:410` with this gcc). The rest passed, none failing.
- `tools/swd/test_run.py` (pytest 9.2.0, Python 3.12.3, the tree on `/mnt/c`): 306 passed, 24 skipped, 4 failed. The 4 fail the same way on e19899fb: `test_watch_encoder_reversals_and_short_detents` and the three `test_reset_rows_refusals` cases (argparse's error text differs on this Python).

# cpu-idle report (18 Dec 2026)

Branch `feat-cpu-idle`, from master 3c85c3cc. Asked for by aramder: a way to measure how much processor time is left. Tried on aramder's radio on 18 Dec 2026 (local time), receive only: see Radio results.

## What it measures
- The main loop never waits: `mchfMain`'s `for (;;)` (`src/uhsdr_main.c`) calls `UiDriver_TaskHandler_MainTasks` back to back, with no WFI or idle point. So the loop takes every cycle the interrupts leave, and "idle" can't be read off a wait. What is measured instead:
  - The audio block handler, `MchfHw_Codec_HandleBlock` (`drivers/audio/codec/uhsdr_hw_i2s.c`), from the SAI2 receive DMA's half and full interrupts at priority 0 (`basesw/ovi40-h7/Src/dma.c`).
  - PendSV, `UiDriver_TaskHandler_HighPrioTasks`, at priority 15 (`stm32h7xx_hal_msp.c`), pended at the end of each audio block (`audio_driver.c`, `USE_PENDSV_FOR_HIGHPRIO_TASKS`). The audio interrupt preempts it, so the audio cycles added while PendSV ran come off its count.
  - Free: wall time less those two. The main loop and every other interrupt (SysTick, USB, the panel's SPI DMA, the PTT pins) share it.
  - The main loop's passes in each window and its longest pass since boot (interrupts inside the pass count toward it, as that is the delay a key or the knob sees).
- Windows of `SystemCoreClock` cycles, 1 s. Core clock 400 MHz (PLL1 M8 N400 P2 from the 16 MHz HSE, `basesw/ovi40-h7/Src/main.c`; `docs/hardware-reference.md`, Clocks), not the 480 MHz rev V allows. The block stores the clock it used.
- Published in `pmr171_cpuload` (19 words, `firmware/cpuload/cpuload.h` `cpuload_t`): the last window's shares in hundredths of a percent, its cycle counts and entry counts, the peak shares since boot, the longest audio block, the longest PendSV and the longest pass.

## How
- DWT `CYCCNT`, enabled with `TRCENA`, as `Pmr171Expander_Init` and `Pmr171Ft8_Tick` already do; the first pass enables it again in case neither ran. SWD reads by the debug port don't halt the core, so the counter runs on through `diag`.
- The handlers add to running totals that only they write (`pmr171_cpuload_acc`). The main loop copies them once a window with interrupts held off for six loads, then takes differences, so the wrap of the totals and of `CYCCNT` (2^32 cycles, 10.7 s at 400 MHz) needs no handling beyond unsigned subtraction. A window or pass longer than 8 s by `HAL_GetTick` is dropped and counted, as the counter may have wrapped in it.
- Built in by default. `-DPMR171_CPULOAD=0` builds it out: the hooks are empty and there is no symbol, so `diag` prints no cpu lines.

## Accuracy and overhead (cycle figures estimated; one comparison measured on a radio)
- The audio figure covers `MchfHw_Codec_HandleBlock` only: the interrupt's entry, `HAL_DMA_IRQHandler` and the HAL's callback dispatch fall outside it and land in "free" (or in PendSV when they preempt it). Expected to be a few hundred cycles a block; a radio run can bound it by comparing the audio share with the audio block count.
- Other interrupts nested in PendSV count as PendSV.
- Per audio block: two `CYCCNT` reads, an add, a count and a compare, estimated 15-30 cycles. Per PendSV: three reads more, estimated 20-40 cycles. At 1500 blocks a second (`pmr171_diag.dim_ticks`, the `diag` line "about 1500 expected"), both together come to about 0.02 % of 400 MHz. Per main-loop pass: one `CYCCNT` read, one `HAL_GetTick` and a few compares, estimated 15-25 cycles; at the pass rates `diag` will show, the share follows from `passes` x that. The radio comparison (row 4 below) doesn't confirm this estimate: with the block built in, a pass took about 530 cycles more, code placement included. Once a second: the copy and three 64-bit divides, under 1000 cycles. Disassembly with Arm GNU Toolchain 15.2.Rel1 at -O2 (not the owner's pinned GCC 16.2.0, not a full build): PendSV's hook is 4 instructions on entry and 14-16 on exit, plus four more registers pushed, as `PendSV_Handler` no longer tail-calls; `pmr171_cpuload_glue.c` is 572 B of code and 152 B of RAM.

## How to read it
`tools/swd/run.py diag` (read only, as before) prints two lines after the others:

```
cpu: free 84.00 % in the last 1000.0 ms (window 42): audio handler 15.00 % in 1500 blocks, PendSV 1.00 % in 1500 entries; 23456 main-loop passes
cpu peaks since boot: audio 22.75 %, PendSV 1.50 %, both 24.10 %; longest audio block 130.0 us, longest PendSV 20.0 us, longest main-loop pass 100.0 ms
```

(Numbers from `test_diag_cpuload`, not a radio.) The audio block's deadline is its period, 666.7 us at 1500 blocks a second: the longest audio block plus the longest PendSV should stay well under it. Free time is what a new main-loop or PendSV feature can use; a falling pass count at the same free share means the main loop's own work grew.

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

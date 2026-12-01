# panel-dma-review: is rx-panel-dma safe to flash

Agent: pmr171-dev, Opus xhigh (a review of a DMA on a bus the receiver chip shares, untried on hardware). Call budget 14, hard: about 10 for reading, the last 4 for the report. Written 1 Dec 2026 19:58 UTC by the coordinator. Review only, in the worktree `~/Work/pmr171-wt/rx-panel-dma` (branch `rx-panel-dma`, its own job finished): commit only your report there and push. No builds, no device calls.

## Why

`rx-panel-dma` (`docs/reports/rx-panel-dma.md`) sends the panel's pixel runs on SPI2 by DMA1 stream 4, switching SPI2 to transmit-only for each run, with no DMA interrupt: every other SPI2 user (the panel's commands and reads, touch, the BK4819) waits a run out first. It has not run on hardware. Image L will carry it to the owner, who tests on the radio: a bus left in the wrong mode or a select left low costs the screen, the tuning or the receiver chip.

## Read only

The report. The fork diff `git -C uhsdr diff 3d8b92de..70db70f5` and the main diff `git diff 1b86f58...94e16cf -- firmware/spidma firmware/test/test_spidma.c`. Then by search only: SPI2's set-up and every SPI2 user in what the rx image links (`hspi2`, `SPI2`, the `PMR171_BOOT_SPI2_*` selects), DMA1 stream 4 and DMAMUX1 channel 4 in every other user (`DMA1_Stream4`, `hdma_`, `DMAMUX1_Channel4`), the MPU and cache set-up for the buffers' region (`MPU_Config`, `SCB_EnableDCache`), the linker placement of the buffers.

## What to judge

1. The stream and request: free in the rx image (no other user of DMA1 stream 4 or DMAMUX1 channel 4), the right request number for SPI2_TX on the H743, the buffers in AXI SRAM and not DTCM, the cache cleaned over the whole run (address and length rounded to 32-byte lines).
2. The mode switch: SPI2 put back to full duplex (or whatever every other user expects) after each run, on success, on timeout and on a run that never starts; the end of a run detected only after the last bit leaves the wire (TXC or EOT, not just the DMA's count), before any select rises.
3. The bus wait: every SPI2 user waits, including any called from an interrupt (the BK4819 or touch from a timer or EXTI?): an interrupt-side caller waiting on a run that only the main loop finishes would hang. The 100 ms timeout counted and the bus left usable after it.
4. The fallback: a run that can't start goes out on 3d8b92de's polled path with the same bytes.
5. Verdict: safe to flash as it is, or the fixes needed first, each with its line.

## Report

`docs/reports/panel-dma-review.md`, at most 25 lines: each item with its evidence (file and line), the verdict. Commit it to `rx-panel-dma` and push. Hand back at most 5 lines.

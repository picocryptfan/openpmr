# rx-panel-dma: the panel's pixels by DMA, so the waterfall reaches 25 lines/s

Agent: pmr171-dev, Opus high (code that runs on the radio, a DMA on a bus other devices share). Call budget 45, hard (room for the checks run): about 8 for reading, 22 for code and tests, 6 for the checks, the last 9 for the plan and the report. Items are in priority order. Written 1 Dec 2026 19:30 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master`, fork `pmr171` 3d8b92de. `diag-problems` runs beside you on `tools/swd/run.py`'s `diag` summary: leave that to it.

## Why

Image J (fork aad08d02): screen, menus and tuning crawled. Its `diag`: 48156 SPI2 failures, error 0x04 (receive overrun). `rx-waterfall`'s 64-pixel polled transfers overran SPI2's 16-byte receive FIFO whenever the audio interrupt ran mid-transfer, and each failure waited out `SPI_TIMEOUT` (100 ms). The coordinator's fix 3d8b92de (`UiLcdHy28_Pmr171_SpiPixels` in `mchf-eclipse/drivers/ui/lcd/ui_lcd_hy28.c`) sends 8 pixels per polled HAL call: safe, but one HAL call per 16 bytes keeps the waterfall well under the 25 lines/s `rx-waterfall` aimed for (`docs/reports/rx-waterfall.md`, its table and Next 1). The owner on image I: the spectrum and waterfall "laggy and low resolution".

## Read only

`docs/reports/rx-waterfall.md`, `docs/briefs/rx-waterfall.md` items 4-5. In the fork: `ui_lcd_hy28.c` (the PMR-171 SPI path, `SPI_TIMEOUT`, the failure counter `diag` reads), SPI2's set-up (`MX_SPI2_Init` or ours), the DMA streams and DMAMUX requests already used (the audio's SAI, ADC, others: search `hdma_`, `DMA1_Stream`, `DMA2_Stream`), every other SPI2 user (the `PMR171_BOOT_SPI2_*` selects), whether the D-cache is on (`SCB_EnableDCache`), the linker script's RAM regions.

## What to do

1. **Pixels by DMA:** pixel runs (fills and the waterfall's lines) go out on SPI2 by DMA from a buffer DMA1 or DMA2 can reach (never DTCM; cache cleaned before each start if the D-cache is on), so no interrupt can overrun the FIFO: transmit-only for the run, or a receive stream that drains it. Double line buffer, so the next line is built while the last goes out. Every other SPI2 user and every panel command waits for a run in flight to finish (one bus owner at a time, with a timeout counted as a failure). The DMA interrupt's priority stays below the audio's. If the DMA can't start, fall back to 3d8b92de's polled path and count it. Host tests for whatever logic is host-testable (chunking, the buffer swap, the bus wait); panelsim stays 9/9.
2. **Measure:** a counter `diag` can read of lines drawn (or frames), so one read gives lines per second; say in the report what the code predicts at SPI2's clock.
3. If calls are left: `rx-waterfall` brief items 4 and 5 (the trace's smooth edges and centre line; the Spectrum panel's rows).
4. **Plan** in `docs/device-runs.md`: after the next flash (the owner's OK first), `diag` twice 10 s apart: SPI2 failures 0, the lines-per-second figure; the owner tunes, opens menus and watches the waterfall.
5. **Report** `docs/reports/rx-panel-dma.md`, at most 30 lines: the streams chosen and why they're free, each item with its commits and tests, the warnings, Next.

## Leave alone

No device calls. `uhsdr_flash.c` and the store, the band and key code, `tools/swd/run.py`. No TX path, `firmware/txpolicy/`, `firmware/expander/`. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid -w nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!` (that pid lives for the whole run; never find it with pgrep), then wait on it in one call: `timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running. Builds queue behind the coordinator's merge check: if still queued after two waits, hand back with the pid; the coordinator finishes them. Warnings within `tools/warnings-baseline`, the layout, EEPROM, pin and bool-order checks pass, panelsim 9/9.

## Done when

Branch `rx-panel-dma` is pushed in both repositories with the checks passing. Hand back at most 8 lines.

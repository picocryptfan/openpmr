# rx-waterfall-4: the waterfall stops after a few lines

Brief `docs/briefs/rx-waterfall-4.md`. Branch `rx-waterfall-4` in both repositories; no code change (out of calls), fork unchanged at c6e4d628.

## Result
Cause not found. The trace below rules the SPI2 and DMA layer out and narrows the rest to a read list; no fix and no host test yet.

## The trace (fork c6e4d628, from the code)
A line's path: the audio interrupt (`UiDriver` tick, ui_driver.c l.7544) counts `ts.waterfall.scheduler` down at 1500/s; `UiSpectrum_Redraw` (main loop) sets `Redraw_WATERFALL` when it reaches 0 with `FLAGS1_WFALL_ENABLED` and speed > 0; `UiSpectrum_RedrawSpectrum` steps `sd.state` 0-5 and in state 5 calls `UiSpectrum_DrawWaterfall`, which draws when `sd.wfall_line_update % vert_step_size == 0` and `SPECTRUM_DRAWS` (`!pmr171_data_only`), via `UiLcdHy28_BulkPixel_PutBuffer`, `UiLcdHy28_Pmr171_SpiPixels`, `spidma_pixels`, then `pmr171_diag.wf_lines++`.
Gates, each with the value that blocks:
- In `UiSpectrum_Redraw`: `Pmr171UiKeys_Covers()` true (uikeys `ready && (st.panel != 0 || UiApps up)`); `ts.txrx_mode` not RX; `ts.powering_down`; `ts.lcd_blanking_flag`.
- Scheduling: `ts.waterfall.scheduler` stuck non-zero, `ts.waterfall.speed` 0, `FLAGS1_WFALL_ENABLED` clear.
- `is_RedrawActive`: `ts.menu_mode`, `sd.enabled` 0, `ts.mem_disp`, `ts.SpectrumResize_flag`, `ts.VirtualKeysShown_flag` (state 3 then drops back to 0 each frame).
- In the draw: `vert_step_size` large, `pmr171_data_only` (`Pmr171UiModes_Up`) 1.
- Below the draw: SPI2 lock, busy flag, prescaler switch, `pmr171_dma.inflight`.
What the evidence rules out:
- The DMA layer: every `spidma_pixels` call either starts a run (`runs`) or counts a fallback, and every wait on a run in flight ends within `SPI_TIMEOUT` and counts a timeout. Runs stopped with 0 fallbacks and 0 timeouts, so `spidma_pixels` is no longer called: the stall is above it. `UiLcdHy28_Pmr171_SpiFor` only waits through `spidma_wait`, so the prescaler switch can't hold it either. The registers (stream off, NDTR 0, flags clear) agree.
- Counter wrap: `scheduler` is set from speed x 10 x repeat (at most a few hundred); `doubleLineStart` wraps by design. None found.
Guess, low confidence: about 150 commands a second is about 50 windows a second, too few for the trace at its frame rate, so the trace probably stopped too. That points to a gate both share (`Covers`, `txrx_mode`, `lcd_blanking_flag`, `is_RedrawActive`), not the waterfall's own scheduler. The run-to-run difference (23, 13, 12 lines, about 2-4 s after the spectrum starts) fits a timer started at boot; the key line's 5 s `UK_BAR_MS` is the nearest in the code, but `Pmr171MainView_SetKeyBar` only draws, so this is not shown.

## Read list
`docs/device-runs.md`, "Plan: rx-waterfall-4": the `ts.*` gates with their R3 addresses; the `sd.*`, diag and glue statics by name (gdb hung on them, addresses still to get).

## Checks
None run: no code changed, so `check.py` and `make check test` would test the base only.

## Next
1. Coordinator: run the read list on R3 while stopped (one runner call); the value outside its column is the gate.
2. Then a job (Opus high, about 25 calls): the fix for that gate with a host test, and the bounded wait the brief asks for: if no line is drawn within 2 s while RX and spectrum on, reset `sd.state`, `sd.RedrawType` and the scheduler and count it in a diag word (proposed: the high half of `pmr171_diag.wf_lines`; check the diag layout first).

# diag-dma: `diag` prints the panel DMA's counters and the waterfall's lines a second

Agent: pmr171-dev, Sonnet high (a host tool's output, tested on made-up reads). Call budget 12, hard: about 3 for reading, 6 for code and tests, the last 3 for the report. Written 1 Dec 2026 19:52 UTC by the coordinator. Main repository only, `tools/swd/`. Base: main `diag-problems` (1922ced); fork `rx-panel-dma` (70db70f5) to read the struct only. `rx-readback` changes `store_fail_line` beside you: leave that function alone.

## Why

`rx-panel-dma` added three words to `pmr171_diag` (`docs/reports/rx-panel-dma.md`): `lcd_dma` at +72 (runs sent by DMA), `lcd_dma_fb` at +76 (fallbacks to the polled path; timed-out runs in the high half) and `wf_lines` at +80 (waterfall lines drawn). `diag` doesn't print them, so image L's first read can't show whether the DMA works or how fast the waterfall runs.

## Read only

`docs/reports/rx-panel-dma.md`, `docs/reports/diag-problems.md`. `tools/swd/run.py`: `def diag`, how it reads `pmr171_diag` and its other counters, the problems list `diag-problems` added and `--since`. In the fork: the `pmr171_diag` struct (search `wf_lines`) to confirm the offsets and the high-half split.

## What to do

1. **Print them:** one line, e.g. `panel DMA: runs N, fallbacks N, timed out N, waterfall lines N`. Fallbacks and timed-out runs join the problems list (one entry each in the one place that lists the fields). An image without the words (an older build, the symbol too short) prints that they're absent and adds no problem.
2. **Lines a second:** with `--since FILE` and both reads holding `wf_lines`, print the lines a second from the two counts and the two reads' times (the earlier file's own time stamp). Tests on made-up values: none, a fallback, a timeout, the rate, an older image.
3. **Report** `docs/reports/diag-dma.md`, at most 10 lines: commits, tests, Next.

## Leave alone

No device calls: test on made-up text only. The fork, `firmware/`, `store_fail_line`. Commit nothing from `vendor/` or `swd/`.

## Checks

`timeout 590 python3 -m pytest -q tools/swd | tail -3`: all pass (the suite takes about 7 minutes on a loaded machine). No builds.

## Done when

Branch `diag-dma` is pushed with the tests passing. Hand back at most 4 lines.

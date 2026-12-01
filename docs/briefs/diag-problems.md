# diag-problems: `diag` ends with the problems it found

Agent: pmr171-dev, Sonnet high (a host tool's output, tested on saved reads). Call budget 16, hard: about 4 for reading, 8 for code and tests, the last 4 for the report. Written 1 Dec 2026 19:30 UTC by the coordinator. Main repository only, `tools/swd/`. `rx-panel-dma` runs beside you in the firmware: leave the fork alone.

## Why

Image J's first `diag` (17:56:47) already read "SPI2 failures 4"; nobody saw it among the other lines, and an hour later the screen crawled with 48156. The working guide's rule since today: a diagnostic tool ends with one line listing the non-zero error counters.

## Read only

`tools/swd/run.py`: the `diag` command and every line it prints (search `def diag`, `failures`, `store state`, `STORE_OK`, `error`), its tests in `tools/swd/` (search `diag`). Saved reads to test against: `~/Work/pmr171-re/swd/runs/*diag-image-j*.txt` and `*diag-image-i*.txt` (read only; never copy their values into the repository: build test inputs from made-up numbers).

## What to do

1. **The problems line:** `diag` ends with `problems: none`, or `problems:` then each fault it decoded, by name with its value: every failure or error counter that isn't zero, an error state (the store's 0x05, `Flash_Init` not 0, a refused write), a missing symbol, a read that failed. One place lists which fields count, so a new counter is added there once. Tests: none; one counter; several; a missing read.
2. **Compare:** `diag --since <earlier diag file>` adds, on the same line, each counter that was zero in the earlier file and isn't now, and each that rose. Test it.
3. **Report** `docs/reports/diag-problems.md`, at most 15 lines: commits, tests, which fields count, Next.

## Leave alone

No device calls: test on saved text only. The fork, `firmware/`. Commit nothing from `vendor/` or `swd/`.

## Checks

`timeout 300 python3 -m pytest -q tools/swd | tail -3`: all pass. No builds.

## Done when

Branch `diag-problems` is pushed with the tests passing. Hand back at most 5 lines.

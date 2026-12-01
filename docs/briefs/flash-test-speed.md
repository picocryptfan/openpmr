# flash-test-speed: the settings store's host test in seconds, every cut point kept

Agent: pmr171-dev, Sonnet high (a host test's speed, its coverage unchanged). Call budget 14, hard: about 3 for reading, 8 for code and timing, the last 3 for the report. Written 1 Dec 2026 20:22 UTC by the coordinator. Main repository only: `firmware/test/test_flash_store.c` and its stub. Base master 1d2a095, fork ed82f250 (read only). `ui-apps` runs beside you on the UI: leave it alone.

## Why

`build/test_flash_store` takes minutes of CPU: its two power-loss cases (`power_loss`, `case_power_loss_before` and `_torn`) cut the power at every flash step of a page transfer, and before each cut restore a 512 KB snapshot of sectors 10-13 and re-read every setting. Every check run on this shared machine (load about 25) waits on it, often 5 minutes or more.

## What to do

1. **Time it:** `time ./build/test_flash_store` once before (from `make -s -C firmware build/test_flash_store`), and the number of cut points each power-loss case walks.
2. **Faster, nothing dropped:** the same cut points and the same checks at each, cheaper per point: restore only what the last run changed (the stub already tracks programmed flash words in `programmed[]`; track erased sectors too), and anything else the timing shows (a profile with `perf` or `-pg` if needed). No stride or sampling, no case removed or weakened, the `alarm` limits left as they are or lowered. A short note in the test on how the restore works.
3. **Time it again**, and run `make -s -C firmware check test 2>&1 | tail -3`: all pass.
4. **Report** `docs/reports/flash-test-speed.md`, at most 10 lines: before and after, the cut points walked, commits, Next.

## Leave alone

No device calls. The fork, `uhsdr_flash.c`, every other test. Commit nothing from `vendor/` or `swd/`.

## Done when

Branch `flash-test-speed` is pushed with the tests passing. Hand back at most 4 lines.

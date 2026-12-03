# swd-verify: the read-only rows the install test needs (sectors 0, 14, 15) and the relay compare

Agent: pmr171-dev, Opus high (the tool that guards the radio's protected flash). Call budget 30, hard: about 5 for reading, 12 for item 1, 7 for item 2, 2 for item 3, the last 4 for the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 03:43 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/swd-verify`, branch `swd-verify` (main only), from master 183036c. Read `docs/test-record.md` lines 1-30 and 44 (rows A0, A8, B8 and their "to build" notes), `docs/device-runs.md` lines 30-80 (the guards and the row table). Search, don't read whole files: `tools/swd/run.py` for `verify-store` (its ops, how it reads, hashes and compares, `load_backup`, `save-store`'s copy), `READ_ROWS`, `FLASH_ROWS`, `READ_FORMS`, the `tune` and `diag` rows' records; `tools/swd/test_run.py` and `standin_openocd.py` for how `verify-store` is tested.

## What to do

1. **One read-only row for A8**, named `verify-protected`: sectors 0 (`0x08000000`, 128 KB), 14 and 15 read back, nothing written, each against the same range of the stock backup; sector 14 may instead match the newest `save-store` copy (as `verify-store` allows). Same guards as `verify-store` (level 0, the backup's recorded hash), only read commands that `READ_FORMS` already accepts, the summary prints match or differs per sector, the record keeps the hashes, exit 0 only when all three match. Tests in `test_run.py` with the stand-in: all match, sector 0 differs, sector 14 equal to a save copy, a short read, refused at level 1, no write command ever issued. The row in `docs/device-runs.md`'s table and in `docs/test-record.md` rows A0 and A8 (their "to build" for sector 0 done).
2. **B8's relay compare**, `tools/swd/relay-compare.py STOCK_RECORD OURS_RECORD`: from a stock `tune --label F` record and our `diag` record at the same frequency, expanders 3 and 4 (relay number, strobe, the pins row B8 names) side by side, and same or differs. A host test with made-up records (no values from this unit). If either record doesn't hold those fields today, say which and what the row would need, and stop the item.
3. **The serial EEPROM for A8** (writing only, no code): in the report, the ways to compare it before and after an install (the stock's RAM copy after a save, `eeprom-cache`; our firmware reporting it; anything else), each with what could go wrong, and one recommendation. Driving the radio's I2C from SWD is not to be built.

## Leave alone

Every write, reset and RAM row and their ops; `WRITE_OPS`; the backup's handling. No device, no real `openocd`, no probe: the stand-in only. No values from this unit. Other jobs work in `firmware/`, `web/` and `docs/release-checklist.md`. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/sv-*`.

## Checks

No build lock needed: `python3 -I tools/swd/test_run.py` (and your new test) in the foreground with a `timeout` above its length; all pass. Commit and push after each item (`git push -u origin swd-verify` the first time).

## Report

`docs/reports/swd-verify.md`, at most 20 lines: the row and its tests (by name, with counts), the compare script and its test, item 3's options and recommendation, test-record rows changed, Next. Branch pushed. Hand back at most 4 lines.

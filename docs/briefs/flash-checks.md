# flash-checks: runner rows for chanstore-reread's device checks before the first flash

Agent: pmr171-dev, Opus high (rows that halt and reset the radio). Call budget 30, hard: about 6 for reading, 16 for code and tests, the last 8 for docs and the report. Written 30 Nov 2026 01:55 UTC by the coordinator. Trace lane slot, master only, no device calls.

## Why

`chanstore-reread` (`docs/reports/chanstore-reread.md`, § Verdict and § Device checks) gives the first flash a go on four conditions, with five SWD checks. Device checks are runner rows (one call each), so they need rows. Check 1 already passes: every row's guards read `FLASH_OPTSR_CUR`, and the 01:49 UTC record shows `IWDG1_SW` 1 and `SWAP_BANK` 0.

## Read only

`docs/reports/chanstore-reread.md` § Device checks and § Chip facts; `tools/swd/run.py` by function (the guards near `OPTSR_CUR`, `verify-app`, the write rows' refusals) and `tools/swd/test_run.py`, `tools/swd/standin_openocd.py`; `docs/device-runs.md` by row.

## What to do

1. Guards: the summary also prints `IWDG1_SW` and `SWAP_BANK`. Every `--write` row refuses (exit 2) unless `IWDG1_SW` is 1 and `SWAP_BANK` is 0.
2. `verify-store`: read sectors 10-15 (`0x08140000`, `0xC0000` bytes), compare each sector with the same range of the backup. Exit 0 only when all six match with no read error. Print per sector match or differ, never bytes; the record keeps hashes only.
3. Checks 3, 4 and 5 as rows (your names), each exactly as the report gives it, each needing a `--reset` flag because it restarts the radio, each ending with the stock running. They write only the RAM and the core and peripheral registers the report names: never flash, option bytes or the serial EEPROM. Check 4 runs its first pass without the `0xCCCC` and stops if bit 26 is set. If a step is unclear, or could do more than the report says, leave that row out and say why.
4. Stand-in tests: each row's pass, its refusals and its exit codes; the new guard; the existing tests still pass.
5. Docs in their own commit: the rows in `docs/device-runs.md`, with which need the owner at the radio (any row that can leave the radio resetting until a power cycle).

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. No change to other rows except the guard.

## Checks

On your final commit: `~/Work/.venv/bin/python -m pytest -q tools/swd`, `pmr171` pytest, and each new row's `--help` with no probe.

## Done when

Branch `flash-checks` pushed, `docs/reports/flash-checks.md` (at most 40 lines) says each row, its refusals and the commit the tests ran on. Hand back at most 10 lines.

## After

The coordinator merges, runs `verify-store` at once, and the `--reset` rows with the owner at the radio just before the flash.

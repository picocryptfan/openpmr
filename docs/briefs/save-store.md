# save-store: a fresh local copy of sector 14 before the first flash

Agent: pmr171-dev, Sonnet medium (a small runner row with tests). Call budget 14, hard. Written 30 Nov 2026 02:12 UTC by the coordinator. Trace lane slot, master only, no device calls.

## Why

`verify-store` ran at 02:09 UTC (record `~/Work/pmr171-re/swd/runs/20261130T020930Z-verify-store.txt`): sectors 10-13 and 15 match the backup, sector 14 differs. Sector 14 is the stock's user store; the stock has saved to it since the backup of 27 Nov, and it read with no error, which is what chanstore-reread's condition c is for (`docs/reports/chanstore-reread.md` § Verdict). Our first boot imports the channels from it and never writes it, but the backup should hold the owner's current store before that.

## Read only

`tools/swd/run.py` by function (`verify-store`, the backup loader near `DEFAULT_BACKUP`, the record writer), `tools/swd/test_run.py`, `tools/swd/standin_openocd.py`, `docs/device-runs.md` (the `verify-store` row).

## What to do

1. Row `save-store`: read sector 14 twice (no halt), refuse (exit 3) if the two reads differ, else write it to a new folder `~/Work/pmr171-re/swd/store-<UTC stamp>/sector14.bin` with its SHA-256 beside it. Refuse if the folder exists. The record and the summary carry only the hash's first 16 hex digits and the path, never bytes. Nothing is ever written under the repository.
2. `verify-store`: for sector 14 only, a difference from the backup passes when the sector equals the newest `store-*/sector14.bin`, and the line says which copy it matched. Every other sector still has to match the backup.
3. Stand-in tests for both, the existing tests still pass.
4. Docs in their own commit: the rows in `docs/device-runs.md`.

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. No other row changes.

## Checks

On your final commit: `~/Work/.venv/bin/python -m pytest -q tools/swd`, `pmr171` pytest, `run.py save-store --help` with no probe.

## Done when

Branch `save-store` pushed, `docs/reports/save-store.md` (at most 25 lines) with the commit the tests ran on. Hand back at most 6 lines.

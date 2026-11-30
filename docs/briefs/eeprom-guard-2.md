# eeprom-guard-2: fix the store-byte guard that stopped device-run-1

Agent: pmr171-dev, Opus high (it decides what counts as a good copy of the unit's calibration). Call budget 22, hard. Written 30 Nov 2026 01:40 UTC by the coordinator. Building lane.

## Why

device-run-1 step 3 (`eeprom-cache`) refused with exit 2: the store byte at `0x2405D3A0 + 0x24E` read `0x00` before and after, and the guard wants `0xAA` (`docs/reports/device-run-1.md` on branch `device-run-1`). The guard came from `docs/reports/calib-format.md` (lines 40 and 53), which says the stock "runs from that cache" with the byte at `0xAA`.

UHSDR's own code says otherwise (`uhsdr/mchf-eclipse/misc/config_storage.c`, `drivers/ui/ui_configuration.c`, values in `hardware/uhsdr_board.h:595-599`): `0x00` is `CONFIGSTORE_IN_USE_I2C`, the steady state, where reads and writes go to the chip; `0xAA` (`RAMCACHE`) holds only during a bulk load or save, which copies the chip into the cache and ends by setting `0x00` again. So `0x00` on a running radio is likely normal (a guess until step 1 below checks the stock), and the cache then holds the chip's contents as of the last bulk load or save.

## Read only

- `tools/swd/run.py` (the `eeprom-cache` command and its constants near line 64; search, don't read the whole file) and its tests.
- `docs/device-runs.md` (the `eeprom-cache` row), `docs/reports/eeprom-guard.md`, `docs/reports/calib-format.md` lines 38-55.
- The stock analysis in `$STOCK_ANA_DIR`: the boot load at `0x0806e1a0` and the store's write paths.

## What to do

1. In the stock, check: after the boot load, is the byte set back to `0x00`? Do single-setting writes outside a bulk save go straight to the chip (so the cache can lag behind it)? Is the cache's byte 0 the EEPROM type and byte 1 the store byte at copy time, as in UHSDR? Write what you find in your own words, with addresses; no byte dumps.
2. Change the guard. Accept `0x00` or `0xAA`, the same value on both reads. Refuse with exit 2 for `0x05` (error), `0xFF` (flash store), anything else, or two different values. Also refuse with exit 2 unless the cache header matches what step 1 found: byte 0 is a type from the probe table at `0x080eb2a4`, and byte 1 is the expected store value. Keep exit 3 when the two cache reads differ. The summary prints the store byte and the header's type, never other values.
3. Tests: `0x00` and `0xAA` accepted; `0x05`, `0xFF` and `0x00` then `0xAA` refused; a bad header refused; a cache that changes gives exit 3. The existing tests still pass.
4. Docs, in their own commit: the `eeprom-cache` row in `docs/device-runs.md`, and a one-line correction under calib-format's store line (keep the old line; say what the device showed and what the byte means).

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. The coordinator re-runs the row. No other runner commands change.

## Checks

On your final commit: the runner's tests (`~/Work/.venv/bin/python -m pytest -q tools/swd/test_run.py`, which use `tools/swd/standin_openocd.py`, no probe), `pmr171` pytest, and a dry run of `run.py eeprom-cache --help` or equivalent that touches no probe.

## Done when

The guard and tests are pushed on branch `eeprom-guard-2`, and `docs/reports/eeprom-guard-2.md` (at most 40 lines) says what the stock does, what changed, and the commit the tests ran on. Hand back at most 12 lines.

## After

The coordinator merges, then re-runs `eeprom-cache`, `verify-app` and `gpio --label rx` as runner calls on the device-run-1 branch's records.

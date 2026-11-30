# save-poll: a runner row that catches the stock's settings save and keeps its RAM copy of the EEPROM

Agent: pmr171-dev, Opus high (it decides what counts as a good copy of the unit's calibration). Call budget 26, hard: about 6 for reading, 14 for code and tests, the last 6 for docs and the report. Written 30 Nov 2026 02:40 UTC by the coordinator. Trace lane slot; master only, no fork.

## Why

The stock fills its RAM copy of the serial EEPROM (`0x49A` bytes at `0x2405D994`) only during its bulk save (`docs/reports/eeprom-guard-2.md`). `save-trigger-2` (`docs/reports/save-trigger-2.md` § 4) found an owner action that runs one save and keeps the radio running: long-press MENU to open the menu, touch nothing, long-press MENU to leave it. The fallback is a normal power-off, which leaves about 1 s or more after the save. The row must already be polling when the owner presses.

## Read only

- `docs/reports/save-trigger-2.md` § 4, `docs/reports/save-trigger.md` § 4 (the store byte and the header to watch).
- `tools/swd/run.py`: the `eeprom-cache` row and its guard (`decode_eeprom`, the store byte at `0x2405D3A0 + 0x24E`, the header check against the probe table's types), the `encoder` row's "turn now" line, the `save-store` row's folder and hash handling, `check_ops` (what a read row may send). Search, don't read the whole file. Its tests and `tools/swd/standin_openocd.py`.

## What to do

1. A row `save-poll`, read only, never halting the core (`mdb`/`mdw`/`read_memory` and `dump_image` on the running target; no `halt`, `reset` or register reads). It runs the usual guards, prints "press now: long-press MENU, then long-press MENU again" (or "power off now" with `--power-off`), and polls the store byte and the copy's two header bytes in one openocd session, a TCL loop with a cap (default 120 s, `--cap`), logging each read with its time from openocd's clock.
2. It catches a save as the store byte reading `0xAA` at least once and then `0x00`. After that it reads the whole copy twice. It saves it only when both reads match and the header passes the `eeprom-cache` guard. The file is `~/Work/pmr171-re/swd/calib-<UTC>/eeprom-cache.bin` (the folder under `--store-dir`, as `save-store` does it), with a `.sha256` file next to it. It refuses if the folder exists. The summary prints only the path, the first 16 hash digits, the store byte and the header's type, never other values.
3. Exits: 0 saved; 2 refused (guard, header, a store byte other than `0x00`/`0xAA`); 3 the two copy reads differ; 4 no save seen within the cap (nothing pressed); with `--power-off`, "unable to connect" after a caught save ends the loop, and the last pair of matching reads taken after the byte returned to `0x00` is saved; with no such pair, exit 5.
4. Tests on the stand-in: each exit, the save sequence `0x00` → `0xAA` → `0x00`, a byte stuck at `0xAA` (exit 4), a header that fails, `check_ops` refusing a halt in this row. The existing tests still pass.
5. Docs, in their own commit: the row in `docs/device-runs.md` with the owner's steps, and device-run-1 step 3 pointing to it.
6. Report `docs/reports/save-poll.md` (at most 40 lines): what the row does, its exits, what the stand-in can't test, and the commit the tests ran on.

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. No other row changes.

## Checks

On your final commit: `~/Work/.venv/bin/python -m pytest -q tools/swd`, `pmr171` pytest, and `run.py save-poll --help` with no probe.

## Done when

The row, tests and docs are pushed on branch `save-poll` with the checks passing. Hand back at most 12 lines.

## After

The coordinator merges, then runs the row with the owner at the radio, who does the long presses when it says "press now".

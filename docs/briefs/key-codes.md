# key-codes: name the six panel keys whose codes are unknown, on the radio, in image G's session

Agent: pmr171-dev, Opus high (code that reads the radio). Call budget 25, hard: about 6 for reading, 12 for code and tests, the last 7 for the plan and the report. Written 1 Dec 2026 04:38 UTC by the coordinator. Worktrees `~/Work/pmr171-wt/key-codes` and its `uhsdr/`, branch `key-codes` in both, from master `ca206a6` and fork `08f63704` (main-view and ui-keys merged; image G is built from these).

## Why

`docs/reports/ui-keys.md`: codes 2, 5, 9, 12, 16, 29 and 30 have no names, so SPLIT, R/X, A/B, DSP, `.` and Power do nothing yet. The owner will press through the keys on image G anyway; naming these in the same session costs them a minute.

## Read only

`docs/reports/ui-keys.md`, `firmware/keys/` (`keys_map.c`), the fork's key glue (where a panel code becomes a key event), `tools/swd/run.py` by name (`diag_symbol`, `words_at`, the `diag` row) and its tests.

## What to do

1. Find where image G holds the last panel key code (a global the runner can read by its ELF symbol). If one exists: a runner row `keys` that reads it with `--elf` and prints the code and its name from the key table, or "unnamed"; host test. Read-only on the radio: no halt longer than the `diag` row's, no writes.
2. If none exists: the smallest fork change that keeps one (`volatile` last code and a press count), on branch `key-codes`, so it lands in the next image; the row as in item 1. Don't build; the coordinator does.
3. Plan: a step in `docs/device-runs.md` § "Plan: the keys on the main screen": the owner presses SPLIT, R/X, A/B, DSP, `.` and Power one at a time, the `keys` row after each; then the coordinator adds the names to `keys_map.c`.
4. Report `docs/reports/key-codes.md`, at most 20 lines.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, the drawing code. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

`make -C firmware check test` if `firmware/` changed; `~/Work/.venv/bin/python -m pytest -q tools/swd`. A fork change: hand back without building; say so.

## Done when

Branch `key-codes` pushed in both repositories. Hand back at most 6 lines.

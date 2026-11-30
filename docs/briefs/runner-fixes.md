# runner-fixes: the device runner's write rows never hang on a read or write into a running watchdog

Agent: pmr171-dev, Opus high (the rows that write the radio's flash and restore it). Call budget 30, hard: about 6 for reading, 14 for code and tests, the last 10 for docs, checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 07:52 UTC by the coordinator. Building lane, this repository only.

## Why

The restore is the radio's way back to the stock, so it must never stop on a diagnostic, and never write while a watchdog can cut a sector off. `docs/reports/boot-review-2.md` (§ 1, § 4, § 5) found three things to fix before release.

## Read only

- `docs/reports/boot-review-2.md` (all, 40 lines), `docs/reports/boot-fixes-2.md`, `docs/device-runs.md` § Reset rows and § Plan.
- `tools/swd/run.py` and `tools/swd/test_run.py`, open by function (`write_cmds`, `check_ops`, `write_before`, `run_dtcm`, `dtcm_cmds`, `RESET_ALLOWED`, the openocd failure message). `uhsdr/mchf-eclipse/basesw/ovi40-h7/Drivers/CMSIS/Device/ST/STM32H7xx/Include/stm32h743xx.h` for `RCC_RSR` bits only.

## What to do

1. **Reads apart from writes:** each write row reads the heartbeat and the DTCM words in an openocd session of its own, before the write session. If that session fails, the row prints one line saying so and goes on to the write; the write session holds only the halt, the refresh and the flash commands it has today. Tests: a failed read session still runs the write; the write session's commands are the same list as before minus the reads.
2. **No write after a watchdog reset:** the read session also reads `RCC_RSR` (`0x580244D0`). If its IWDG1 reset flag is set, the row writes nothing and says: power the radio off and on, then run the row again (a power-on clears the flag). A failed read of `RCC_RSR` counts as unknown: the row goes on, with a line saying so. Tests for set, clear and unknown.
3. **`dtcm-reset`:** a fourth test word at `0x2001FF0C`, never `0x31474457` ("WDG1"), compared after the reset like the other three; the tests' expected words and the row's text in `docs/device-runs.md` follow.
4. **The failure message:** a failed openocd session names the row to run next, by what it had started: nothing written yet (run the same row again), or an erase or write begun (`restore-store --write` for sectors 10-13, `restore-app --write` for 1-9). Tests for each.
5. **Report** `docs/reports/runner-fixes.md`, at most 35 lines: each item with its tests and commits, what a device run would confirm, Next. Update `docs/device-runs.md` where a row's text changes.

## Leave alone

- No device calls: no `openocd`, no runner commands against the probe. Check the runner with `bash -n` where it is a shell, and with the tests' stub openocd.
- The sectors each row writes, the bound checks, `IWDG_KICK` and the allowed `mww` list stay as they are, except to add the reads above to the read session's allowed list.
- No fork changes.

## Checks

On the final commit: `~/Work/.venv/bin/python -m pytest -q tools/swd`; `make -C firmware check test`.

## Done when

Branch `runner-fixes` is pushed, with the checks passing: worktree `~/Work/pmr171-wt/runner-fixes` from local `master` (`e7b8734` or later). Hand back at most 8 lines.

## After

The coordinator merges, then the next device session's step 1 shows the read session's lines.

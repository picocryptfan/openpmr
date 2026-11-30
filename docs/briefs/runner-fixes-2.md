# runner-fixes-2: runner-review's three fix-before-release items

Agent: pmr171-dev, Opus high (the tool that writes and restores the radio's flash). Call budget 25, hard: about 5 for reading, 12 for code and tests, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 08:56 UTC by the coordinator. Building lane, this repository only.

## Why

`docs/reports/runner-review.md` passed master's runner for the receive-only flash and found three items to fix before release (§ 2, § 5 and § 6). Read those three sections first.

## Read only

- `docs/reports/runner-review.md`, `docs/reports/runner-fixes.md`, `docs/device-runs.md` near line 72.
- `tools/swd/run.py` (`next_after_failure`, the read-back message near 1888, the write rows' read session) and its tests and stand-in, open by function.
- The recorded runs `~/Work/pmr171-re/swd/runs/20261130T0252*`, `*T0254*` and `*T0332*`/`*T0333*`, only for openocd's own lines around each write. Copy no addresses, values or hashes from them into anything committed.

## What to do

1. **`flash-boot-test` stops when its read session fails:** it writes nothing, exits 3 and says why in one line. `restore-app` and `restore-store` keep going, as now. Tests on the stand-in for each.
2. **The read-back message names the restore by sectors:** a `flash-boot-test` image reaching sector 10 or above names `restore-store` first, then `restore-app`, as `next_after_failure` does. Tests: an image in sectors 1-5, and one reaching sector 10.
3. **The stand-in prints "auto erase enabled"** where the recorded runs show it, before each "wrote" line. The runner still draws nothing from it. Tests stay green with it in.
4. **Docs:** `docs/device-runs.md` near line 72 says "nothing before its erase", which the records don't show: say what they do show. `docs/reports/runner-fixes.md` lines 9-10 say openocd never prints "auto erase enabled": correct them with a dated line (the coordinator's mistake, found by `runner-review`).
5. **Report** `docs/reports/runner-fixes-2.md`, at most 30 lines: each item with its tests and commits, Next.

## Leave alone

No device calls, no `openocd` against the probe. No change to which sectors any row may write, to the allowed command lists, or to the `IWDG1RSTF` stop. `docs/device-runs.md` § Plan is the coordinator's.

## Checks

`~/Work/.venv/bin/python -m pytest -q tools/swd` on the final commit: every test passes, the count above runner-review's 134.

## Done when

Branch `runner-fixes-2` is pushed, with the checks passing: worktree `~/Work/pmr171-wt/runner-fixes-2` from local `master` (the brief's commit or later). Hand back at most 8 lines.

# stock-addrs: `tools/rfswitch` and `tools/swd/test_run.py` read the right words on V3.7.7

Agent: pmr171-dev, Sonnet (a tool brought in line with the stock's builds, with host tests). Call budget 25, hard: 6 for reading, 12 for the code and tests, 7 for checks and the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377-4.md:26`: on V3.7.7 the expander objects start at `0x24000b24` (V3.7.2: `0x24000b20`), so `tools/rfswitch/rfswitch.py:178` and `tools/swd/test_run.py:118` read a word that isn't an expander first, label exp n-1 as exp n and miss exp 7; `test_run.py:116`'s `0x2405d988` is V3.7.2's ts (V3.7.7's is `0x2403e7a0`, stock-377). The next stock sitting runs V3.7.7.

## Start
Worktree `/home/user/Work/pmr171-wt/stock-addrs`, branch `stock-addrs` (main only). Read by search: those lines and their callers, `docs/reports/stock-377-3.md` row 1, where the stock's version string sits in flash (`docs/stock-firmware.md`, `tools/swd/`), and the tools' host tests.

## What to do
The stock addresses in one table keyed by the stock version (V3.7.2, V3.7.7), picked by reading the running image's version string over SWD, or by a `--stock` flag; an unknown version stops with a message, never a default. Host tests: each version picks its addresses, an unknown one refuses; each fails with its line taken out. No device run in this job.

## Leave alone
Firmware code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/sa-*`.

## Checks and report
`tools/capped.sh python3 -I -m pytest -q tools/swd` and the rfswitch tool's tests: all pass, with the counts. Report `docs/reports/stock-addrs.md`, at most 12 lines. Commit and push branch `stock-addrs`. Hand back at most 3 lines.

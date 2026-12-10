# storecheck-l3: `tools/swd/run.py store-check` reads the channel store's layout 3

Agent: pmr171-dev, Sonnet (a tool brought in line with the firmware, with host tests). Call budget 25, hard: 6 for reading, 12 for the code and tests, 7 for checks and the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
radio-check-6 (`git show origin/radio-check-6:docs/reports/radio-check-6.md`): after the radio's channel store moved to layout 3 (chan-capacity), `store-check` answered rc 3 "another layout", because `tools/swd/run.py:2682` knows only layout 2 (`CHS_LAYOUT = 2`). The firmware reads and writes the store fine; the tool can't judge it.

## Start
Worktree `/home/user/Work/pmr171-wt/storecheck-l3`, branch `storecheck-l3` (main only; based on chan-capacity). Read by search: `tools/swd/run.py` (`chs_header` and the store-check code near `:2670`-`:2760`), `firmware/chanstore/chanstore.c` and `.h` (layout 3: the chan+ext entry, tag 0xA5 type 3, 4 words, one CRC; how the firmware checks layout 2 and 3), `docs/reports/chan-capacity.md`, and store-check's host tests in `tools/swd/test_run.py`.

## What to do
`store-check` accepts layout 2 and layout 3 and judges each by the firmware's own checks (the chan+ext entries included), and names the layout in its verdict. Read only: no SWD write. Host tests on made-up sectors: a valid layout 3 store with chan+ext entries, a torn chan+ext entry, a layout 2 store (still valid), a layout 4 (another layout, rc 3). Each new check fails its test with its line taken out.

## Leave alone
Firmware code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/scl3-*`.

## Checks and report
`tools/capped.sh python3 -I -m pytest -q tools/swd`: all pass, with the count. Report `docs/reports/storecheck-l3.md`, at most 12 lines. Commit and push branch `storecheck-l3`. Hand back at most 3 lines.

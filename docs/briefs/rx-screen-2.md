# rx-screen-2: finish rx-screen's checks and builds

Agent: pmr171-dev, Opus high (fixes to code that runs on the radio, if the checks find any). Call budget 25, hard: about 4 for reading, 12 for checks and fixes, 5 for builds, the last 4 for the report. Written 30 Nov 2026 17:54 UTC by the coordinator. Building lane, both repositories.

## Why

`rx-screen` (`docs/reports/rx-screen.md` on branch `rx-screen`) ran out of calls before its checks. Its `firmware-pmr171-rx` build failed only because the worktree lacked its submodules; the coordinator has since run `git submodule update --init` there. It left the full `tools/swd` suite unrerun after a fix (7 failures before the fix), and panelsim at 2 of 5 scenes passing, without checking the base.

## What to do

1. **Checks:** in the `rx-screen` worktrees, run `make -C firmware check test`, `make -C firmware hamlib`, `~/Work/.venv/bin/python -m pytest -q` in `pmr171/` and in `tools/swd/`, and the panelsim check (find it in `tools/merge-check.sh`). For each failure, run the same check on the base (`git worktree add` a detached copy of `92c133e` under `/tmp`, removed after) to tell whether `rx-screen` caused it. Fix the ones it caused; name the others in the report.
2. **Builds:** `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass, and the pin check names any new pin touched.
3. **Report:** update the Checks part of `docs/reports/rx-screen.md` (it stays under 45 lines) with each result and commit.

## Leave alone

No device calls, no changes to what `rx-screen` set out to do (the diag words and the power-off step stay as they are unless a check fails on them), `build/flash/`. `audio-ear` runs meanwhile in the audio code.

## Done when

Branch `rx-screen` is pushed in both repositories with the checks passing (worktrees: main ~/Work/pmr171-wt/rx-screen, fork ~/Work/pmr171-wt/rx-screen/uhsdr). Hand back at most 6 lines.

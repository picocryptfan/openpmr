# bus-fixes: codec-review's five findings, fixed

Agent: pmr171-dev, Opus high. Call budget 40, hard: about 8 for the EEPROM check and its negative test, 6 for the dummy oscillator's path, 4 each for items 3 to 5, the last 14 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:21 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/codec-review.md`.

## Why

codec-review found codec-bus safe to flash as merged, with two fixes needed before the EEPROM check can be relied on or any interrupt code uses the bus, and three small ones. The soft I2C bus carries the serial EEPROM with this unit's calibration, so the check that no writer reaches it must not have a hole.

## Read only

- `docs/reports/codec-review.md` (all of it, 30 lines), `docs/reports/codec-bus.md` (§ the EEPROM check's name miss), `docs/reports/expander-bus.md` (the glue's delay and pin functions).
- `tools/check-pmr171-eeprom.sh` and how `firmware-pmr171` and its negative test run it.
- Fork, branch `pmr171`: `RadioManagement_SwitchTxRx_Possible` and its callers, the dummy oscillator's set-up, `Codec_RestartI2S`, `drivers/pmr171/pmr171_expander_glue.[ch]`, open by function.

## What to change

Worktree `~/Work/pmr171-wt/bus-fixes`, branch `bus-fixes` here, the fork at its `uhsdr/` on branch `bus-fixes` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `tools/check-pmr171-eeprom.sh` check 2: find a writer's name however the linker stores it, a name kept as the tail of a longer string included (read the symbol table through `nm` or an equivalent rather than whole strings, or match tails and then rule out the longer names by symbol). The check must still pass on today's `firmware-pmr171` and fail on the upstream image as it does now. Add a negative case that fails the check with a writer whose name is the tail of another symbol's (a small object built for the test is fine), run by the same target.
2. The dummy oscillator's interrupt-side TX/RX switching: under `PMR171_BOARD`, `RadioManagement_SwitchTxRx_Possible` (or the narrowest point that does it) keeps TX/RX switching out of interrupts, so no interrupt path reaches the bus. First check what else that function gates: normal PTT, CAT TX and the tx-protect hook must still switch from the main loop. Say what you checked.
3. `Codec_RestartI2S`: if either write is dropped because the bus is busy, the restart is retried from the main loop on a later pass, with a cap, so the codec is never left inactive.
4. The glue's delay loop gets a cap, sized well above the longest wait a working bus needs, and counts a hit where the NAKs are counted.
5. The glue's pin functions become `static` (or file-local), with nothing outside the glue calling them; the build shows nothing else needed them.

## Leave alone

No device, no `openocd`, no flashing. `firmware/softi2c/`'s EEPROM rule (no change to what it refuses), `firmware/txpolicy/`, the tx-protect code and every TX-side bit beyond item 2. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM (the new negative case included), full pin and SAI checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin bus-fixes` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/bus-fixes.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/bus-fixes.md` (at most 40 lines): commits in both repositories, each finding with its fix and test, what item 2's function also gates, the warnings, Next.

## After

The coordinator merges `bus-fixes` (fork first). Its diff joins tx-protect's in one Opus xhigh review before any image with either is flashed. Then the next item in `STATUS.md` § Pick up here.
